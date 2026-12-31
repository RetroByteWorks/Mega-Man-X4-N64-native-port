#include "stage_ready_render.h"

#include <string.h>

#ifndef STAGE_READY_RUNTIME_DIAGNOSTIC
#define STAGE_READY_RUNTIME_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_RUNTIME_DIAGNOSTIC_RENDER_LINE_LIMIT
#define STAGE_READY_RUNTIME_DIAGNOSTIC_RENDER_LINE_LIMIT 4096u
#endif

#ifndef STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC
#define STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC
#define STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC
#define STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
#define STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC 0
#endif

#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
#define READY_PRODUCTION_DIAG_CASE_TICKS 960u
#define READY_PRODUCTION_DIAG_SYNC_TICKS 480u
#define READY_PRODUCTION_DIAG_PALETTE_DWELL 30u
#define READY_PRODUCTION_DIAG_ROI_X 61
#define READY_PRODUCTION_DIAG_ROI_Y 104
#define READY_PRODUCTION_DIAG_ROI_WIDTH 192
#define READY_PRODUCTION_DIAG_ROI_HEIGHT 32

static surface_t *ready_production_diag_surface;
static uint32_t ready_production_diag_outer_frame;
static uint32_t ready_production_diag_case_frame;
static uint8_t ready_production_diag_case;
static uint8_t ready_production_diag_palette;
static uint8_t ready_production_diag_logged_case = 0xFFu;
static uint8_t ready_production_diag_logged_palette = 0xFFu;
static bool ready_production_diag_sync_enabled;
static sprite_t *ready_production_diag_shadow;
static sprite_t *ready_production_diag_blue;
static int ready_production_diag_x;
static int ready_production_diag_y;
static uint16_t ready_production_diag_pixels[
    READY_PRODUCTION_DIAG_ROI_WIDTH * READY_PRODUCTION_DIAG_ROI_HEIGHT];
static uint16_t ready_production_diag_after_blue[
    READY_PRODUCTION_DIAG_ROI_WIDTH * READY_PRODUCTION_DIAG_ROI_HEIGHT];
static bool ready_production_diag_after_blue_valid;
static uint32_t ready_production_diag_after_blue_outer_frame;
static bool ready_production_diag_ready_submitted;
static uint32_t ready_production_diag_raw_snapshots;

static const char *ready_production_diag_case_name(void)
{
    static const char *const names[4] = {"A", "B", "C", "D"};
    return names[ready_production_diag_case & 3u];
}

static bool ready_production_diag_capture_enabled(void)
{
    uint32_t phase_frame = ready_production_diag_case_frame %
        READY_PRODUCTION_DIAG_SYNC_TICKS;
    return phase_frame < 4u ||
        (phase_frame % READY_PRODUCTION_DIAG_PALETTE_DWELL) == 0u;
}

static bool ready_production_diag_raw_capture_enabled(void)
{
    uint32_t phase_frame = ready_production_diag_case_frame %
        READY_PRODUCTION_DIAG_SYNC_TICKS;
    return phase_frame == 0u && ready_production_diag_raw_snapshots < 48u;
}

static void ready_production_diag_capture_pixels(void)
{
    const uint8_t *base = (const uint8_t *)ready_production_diag_surface->buffer;
    for (int y = 0; y < READY_PRODUCTION_DIAG_ROI_HEIGHT; y++) {
        const uint16_t *row = (const uint16_t *)(base +
            (READY_PRODUCTION_DIAG_ROI_Y + y) *
            ready_production_diag_surface->stride);
        for (int x = 0; x < READY_PRODUCTION_DIAG_ROI_WIDTH; x++) {
            ready_production_diag_pixels[
                y * READY_PRODUCTION_DIAG_ROI_WIDTH + x] =
                row[READY_PRODUCTION_DIAG_ROI_X + x];
        }
    }
}

static uint32_t ready_production_diag_roi_hash(void)
{
    uint32_t hash = 2166136261u;
    for (uint32_t index = 0; index <
         READY_PRODUCTION_DIAG_ROI_WIDTH * READY_PRODUCTION_DIAG_ROI_HEIGHT;
         index++) {
            uint16_t pixel = ready_production_diag_pixels[index];
            hash ^= pixel & 0xFFu;
            hash *= 16777619u;
            hash ^= pixel >> 8;
            hash *= 16777619u;
    }
    return hash;
}

static uint8_t ready_production_diag_sprite_index(
    sprite_t *sprite, int x, int y)
{
    surface_t pixels;
    const uint8_t *row;
    if (!sprite || x < 0 || y < 0 || x >= sprite->width ||
        y >= sprite->height) {
        return 0;
    }
    pixels = sprite_get_pixels(sprite);
    row = (const uint8_t *)pixels.buffer + y * pixels.stride;
    return (x & 1) ? (row[x / 2] & 0x0Fu) : (row[x / 2] >> 4);
}

static uint16_t ready_production_diag_expected_pixel(
    int x, int y, bool shadow_only, bool *opaque, bool *blue_pixel)
{
    int local_x = x - ready_production_diag_x;
    int local_y = y - ready_production_diag_y;
    uint8_t blue_index = ready_production_diag_sprite_index(
        ready_production_diag_blue, local_x, local_y);
    uint8_t shadow_index = ready_production_diag_sprite_index(
        ready_production_diag_shadow, local_x, local_y);
    uint8_t index = shadow_only ? shadow_index :
        (blue_index != 0 ? blue_index : shadow_index);
    sprite_t *source = shadow_only || blue_index == 0
        ? ready_production_diag_shadow : ready_production_diag_blue;
    uint16_t *palette = source ? sprite_get_palette(source) : NULL;

    *blue_pixel = !shadow_only && blue_index != 0;
    *opaque = index != 0 && palette != NULL && (palette[index] & 1u) != 0;
    return *opaque ? palette[index] : 0;
}

static bool ready_production_diag_is_blue(uint16_t pixel)
{
    uint32_t red = pixel & 0x1Fu;
    uint32_t green = (pixel >> 5) & 0x1Fu;
    uint32_t blue = (pixel >> 10) & 0x1Fu;
    return blue > red && blue > green;
}

static bool ready_production_diag_is_orange(uint16_t pixel)
{
    uint32_t red = pixel & 0x1Fu;
    uint32_t green = (pixel >> 5) & 0x1Fu;
    uint32_t blue = (pixel >> 10) & 0x1Fu;
    return red > blue && green > blue && red >= green;
}

static void ready_production_diag_compare_pixels(const char *boundary)
{
    bool shadow_only = strcmp(boundary, "after_shadow") == 0;
    uint32_t expected_opaque = 0;
    uint32_t expected_blue = 0;
    uint32_t actual_blue = 0;
    uint32_t actual_orange = 0;
    uint32_t mismatches = 0;
    uint32_t opaque_changed = 0;
    uint32_t background_changed = 0;
    int first_x = -1;
    int first_y = -1;
    uint16_t first_expected = 0;
    uint16_t first_actual = 0;

    for (int y = 0; y < READY_PRODUCTION_DIAG_ROI_HEIGHT; y++) {
        for (int x = 0; x < READY_PRODUCTION_DIAG_ROI_WIDTH; x++) {
            uint32_t index = (uint32_t)y * READY_PRODUCTION_DIAG_ROI_WIDTH + x;
            bool opaque;
            bool blue_pixel;
            uint16_t expected = ready_production_diag_expected_pixel(
                READY_PRODUCTION_DIAG_ROI_X + x,
                READY_PRODUCTION_DIAG_ROI_Y + y,
                shadow_only, &opaque, &blue_pixel);
            uint16_t actual = ready_production_diag_pixels[index];
            if (!opaque) {
                continue;
            }
            expected_opaque++;
            if (blue_pixel) {
                expected_blue++;
            }
            if (ready_production_diag_is_blue(actual)) {
                actual_blue++;
            }
            if (ready_production_diag_is_orange(actual)) {
                actual_orange++;
            }
            if (actual != expected) {
                mismatches++;
                if (first_x < 0) {
                    first_x = x;
                    first_y = y;
                    first_expected = expected;
                    first_actual = actual;
                }
            }
            if (ready_production_diag_after_blue_valid &&
                ready_production_diag_after_blue_outer_frame ==
                    ready_production_diag_outer_frame &&
                strcmp(boundary, "after_blue") != 0 &&
                strcmp(boundary, "after_shadow") != 0 &&
                actual != ready_production_diag_after_blue[index]) {
                opaque_changed++;
            }
        }
    }
    if (ready_production_diag_after_blue_valid &&
        ready_production_diag_after_blue_outer_frame ==
            ready_production_diag_outer_frame &&
        strcmp(boundary, "after_blue") != 0) {
        for (uint32_t index = 0; index <
             READY_PRODUCTION_DIAG_ROI_WIDTH * READY_PRODUCTION_DIAG_ROI_HEIGHT;
             index++) {
            int x = (int)(index % READY_PRODUCTION_DIAG_ROI_WIDTH);
            int y = (int)(index / READY_PRODUCTION_DIAG_ROI_WIDTH);
            bool opaque;
            bool blue_pixel;
            (void)ready_production_diag_expected_pixel(
                READY_PRODUCTION_DIAG_ROI_X + x,
                READY_PRODUCTION_DIAG_ROI_Y + y,
                false, &opaque, &blue_pixel);
            if (!opaque && ready_production_diag_pixels[index] !=
                    ready_production_diag_after_blue[index]) {
                background_changed++;
            }
        }
    }
    debugf("readyprod: pixels boundary=%s case=%s sync=%s expected_opaque=%u "
           "expected_blue=%u actual_blue=%u actual_orange=%u mismatches=%u "
           "first=(%d,%d) expected=%04X actual=%04X opaque_changed=%u "
           "background_changed=%u blend=src_rgb*alpha+memory_rgb*(1-alpha) "
           "coverage=full_for_alpha1 dither=not_required_for_alpha1\n",
           boundary, ready_production_diag_case_name(),
           ready_production_diag_sync_enabled ? "on" : "off",
           (unsigned)expected_opaque, (unsigned)expected_blue,
           (unsigned)actual_blue, (unsigned)actual_orange,
           (unsigned)mismatches, first_x, first_y,
           first_expected, first_actual, (unsigned)opaque_changed,
           (unsigned)background_changed);
}

static void ready_production_diag_log_palette(const char *role,
                                              sprite_t *sprite)
{
    uint16_t *palette = sprite ? sprite_get_palette(sprite) : NULL;
    if (!palette) {
        debugf("readyprod: palette role=%s unavailable\n", role);
        return;
    }
    debugf("readyprod: palette case=%s entry=%u role=%s words="
           "%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X," 
           "%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X\n",
           ready_production_diag_case_name(),
           (unsigned)ready_production_diag_palette, role,
           palette[0], palette[1], palette[2], palette[3],
           palette[4], palette[5], palette[6], palette[7],
           palette[8], palette[9], palette[10], palette[11],
           palette[12], palette[13], palette[14], palette[15]);
}
#endif

#if STAGE_READY_RUNTIME_DIAGNOSTIC
static uint32_t stage_ready_render_diag_outer_frame;
static bool stage_ready_render_diag_enabled;
static uint32_t stage_ready_render_diag_lines;

static bool stage_ready_render_diag_take_line(void)
{
    if (stage_ready_render_diag_lines >=
        STAGE_READY_RUNTIME_DIAGNOSTIC_RENDER_LINE_LIMIT) {
        return false;
    }
    stage_ready_render_diag_lines++;
    return true;
}

static void stage_ready_render_diag_state(const char *boundary)
{
    if (stage_ready_render_diag_enabled && stage_ready_render_diag_take_line()) {
        debugf("readydiag: rdp outer=%u boundary=%s\n",
               (unsigned)stage_ready_render_diag_outer_frame, boundary);
    }
}
#endif

static const uint16_t stage_ready_blue_palettes[13][16] = {
    {0x0000,0x5D75,0x3B2D,0x18E5,0xD40F,0x0CFF,0x257B,0x3E37,0x5EF5,0x7F6D,0x8FAD,0xAFED,0xD7F1,0xFFF5,0xFFFF,0xAE7B},
    {0x0000,0x3323,0x1A61,0x1095,0xD40F,0x0B2B,0x13A7,0x23E5,0x3CA3,0x54DD,0x5CDD,0x751D,0x8D1F,0xA521,0xA56B,0xAE7B},
    {0x0000,0x0913,0x1095,0x0847,0xD40F,0x0957,0x09D5,0x11D3,0x1A51,0x2A8F,0x2A4D,0x3A4F,0x4A8F,0x528D,0x52D7,0xAE7B},
    {0x0000,0xFF21,0xFF67,0xFFAF,0xD40F,0x5D7F,0x75BB,0x8E37,0xAEF5,0xCF77,0xDFBB,0xFFFF,0xFFFF,0xFFFF,0xFFFF,0xAE7B},
    {0x0000,0xFF21,0xFF67,0xFFAF,0xD40F,0x4477,0x54B5,0x6533,0x7DF3,0x9675,0xA6B9,0xBF3F,0xC73D,0xCF7D,0xD7BB,0xAE7B},
    {0x0000,0xFF21,0xFF67,0xFFAF,0xD40F,0x2BB1,0x3BF1,0x4471,0x5531,0x65B5,0x6DF9,0x867F,0x8EBD,0x9EFB,0xAF79,0xAE7B},
    {0x0000,0xFF21,0xFF67,0xFFAF,0xD40F,0x12E9,0x1B2B,0x23AD,0x2C2F,0x34B5,0x3539,0x45BF,0x55FB,0x6E79,0x8737,0xAE7B},
    {0x0000,0xFFB1,0xFFB5,0xFFF9,0xD40F,0x0223,0x0267,0x02EB,0x036F,0x03F5,0x0479,0x0CFF,0x257B,0x3E37,0x5EF5,0xAE7B},
    {0x0000,0xCFBF,0xC6FF,0xC63F,0xD40F,0x0267,0x02EB,0x036F,0x03F5,0x0479,0x0CFF,0x257B,0x3E37,0x5EF5,0x7F6D,0xAE7B},
    {0x0000,0xB77F,0x8D7D,0x6B7B,0xD40F,0x02EB,0x036F,0x03F5,0x0479,0x0CFF,0x257B,0x3E37,0x5EF5,0x7F6D,0x8FAD,0xAE7B},
    {0x0000,0x96BB,0x6C77,0x4A73,0xD40F,0x03F5,0x0479,0x0CFF,0x257B,0x3E37,0x5EF5,0x7F6D,0x8FAD,0xAFED,0xD7F1,0xAE7B},
    {0x0000,0x75F7,0x53B1,0x31AB,0xD40F,0x0479,0x0CFF,0x257B,0x3E37,0x5EF5,0x7F6D,0x8FAD,0xAFED,0xD7F1,0xFFF5,0xAE7B},
    {0x0000,0x5D75,0x3B2D,0x18E5,0xD40F,0x0CFF,0x257B,0x3E37,0x5EF5,0x7F6D,0x8FAD,0xAFED,0xD7F1,0xFFF5,0xFFFF,0xAE7B},
};

static const uint16_t stage_ready_shadow_black_palette[16] = {
    0x0000, 0x0001, 0x0001, 0x0001,
    0x0001, 0x0001, 0x0001, 0x0001,
    0x0001, 0x0001, 0x0001, 0x0001,
    0x0001, 0x0001, 0x0001, 0x0001,
};

static const uint8_t stage_ready_ps1_layers[STAGE_READY_PS1_LAYER_COUNT] = {
    0x13, 0x12, 0x11, 0x10,
};

const uint8_t *stage_ready_ps1_layer_order(void)
{
    return stage_ready_ps1_layers;
}

const uint16_t *stage_ready_blue_palette(uint8_t palette_position)
{
    return palette_position < 13
        ? stage_ready_blue_palettes[palette_position] : NULL;
}

void stage_ready_set_blue_palette(sprite_t *const *sprites,
                                  uint8_t palette_position)
{
    const uint16_t *source = stage_ready_blue_palette(palette_position);
    if (!sprites || !source) {
        return;
    }
    for (uint32_t index = 0; index < STAGE_READY_BLUE_SPRITE_COUNT; index++) {
        if (sprites[index]) {
            uint16_t *palette = sprite_get_palette(sprites[index]);
            if (palette) {
                memcpy(palette, source, 16u * sizeof(*palette));
                data_cache_hit_writeback(palette, 16u * sizeof(*palette));
            }
        }
    }
}

void stage_ready_set_shadow_palette(sprite_t *const *sprites,
                                    uint8_t palette_position, bool black)
{
    const uint16_t *source = black
        ? stage_ready_shadow_black_palette
        : stage_ready_blue_palette(palette_position);
    if (!sprites || !source) {
        return;
    }
    for (uint32_t index = 0; index < STAGE_READY_BLUE_SPRITE_COUNT; index++) {
        if (sprites[index]) {
            uint16_t *palette = sprite_get_palette(sprites[index]);
            if (palette) {
                memcpy(palette, source, 16u * sizeof(*palette));
                data_cache_hit_writeback(palette, 16u * sizeof(*palette));
            }
        }
    }
}

static void stage_ready_render_shaded_quad(const int vertices[4][2])
{
    static const float shade[4][4] = {
        {1.0f, 1.0f, 1.0f, 0.5f},
        {1.0f, 1.0f, 1.0f, 0.5f},
        {0.0f, 0.0f, 1.0f, 0.5f},
        {0.0f, 0.0f, 1.0f, 0.5f},
    };
    float v0[6] = {(float)vertices[0][0], (float)vertices[0][1],
                   shade[0][0], shade[0][1], shade[0][2], shade[0][3]};
    float v1[6] = {(float)vertices[1][0], (float)vertices[1][1],
                   shade[1][0], shade[1][1], shade[1][2], shade[1][3]};
    float v2[6] = {(float)vertices[2][0], (float)vertices[2][1],
                   shade[2][0], shade[2][1], shade[2][2], shade[2][3]};
    float v3[6] = {(float)vertices[3][0], (float)vertices[3][1],
                   shade[3][0], shade[3][1], shade[3][2], shade[3][3]};

    rdpq_triangle(&TRIFMT_SHADE, v0, v1, v2);
    rdpq_triangle(&TRIFMT_SHADE, v0, v2, v3);
}

void stage_ready_render_draw_ready_quad(const int vertices[4][2])
{
    if (vertices) {
        stage_ready_render_shaded_quad(vertices);
    }
}

void stage_ready_render_draw_sweep(int x)
{
    const int vertices[4][2] = {
        {x, 112}, {x + 320, 112},
        {x + 320, 116}, {x, 116},
    };
    stage_ready_render_shaded_quad(vertices);
}

#if STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC
static const char *stage_ready_isolation_case_name(uint8_t isolation_case)
{
    switch (isolation_case) {
    case 0: return "individual_black_original_palette";
    case 1: return "blue_shadow_black_original_palette";
    case 2: return "animated_palette_black";
    default: return "existing_stage_sequence_overlay";
    }
}

static void stage_ready_isolation_log_sprite(
    uint8_t isolation_case, const char *role, uint8_t frame,
    const sprite_t *sprite, int x, int y, bool palette_writeback)
{
    if (!sprite) {
        debugf("readyiso: submit case=%u role=%s frame=%u sprite=NULL\n",
               (unsigned)isolation_case, role, (unsigned)frame);
        return;
    }
    tex_format_t format = sprite_get_format((sprite_t *)sprite);
    surface_t pixels = sprite_get_pixels((sprite_t *)sprite);
    uint32_t bits = TEX_FORMAT_BITDEPTH(format);
    uint32_t palette_bytes = format == FMT_CI4 ? 32u :
        (format == FMT_CI8 ? 512u : 0u);
    const uint16_t *palette = sprite_get_palette((sprite_t *)sprite);
    debugf("readyiso: submit case=%u role=%s frame=%u src=(0,0,%u,%u) "
           "dst=(%d,%d) scale=(1,1) format=%s bits=%u stride=%u "
           "pixels=%p palette=%p palette_bytes=%u palette0=%04X "
           "tlut=RGBA16 tile=TILE0 upload=rdpq_sprite_blit "
           "blender=MULTIPLY alpha_compare=1 palette_writeback=%u\n",
           (unsigned)isolation_case, role, (unsigned)frame,
           (unsigned)sprite->width, (unsigned)sprite->height, x, y,
           tex_format_name(format), (unsigned)bits, (unsigned)pixels.stride,
           pixels.buffer, (const void *)palette, (unsigned)palette_bytes,
           palette ? palette[0] : 0u, palette_writeback ? 1u : 0u);
    rdpq_sprite_blit((sprite_t *)sprite, (float)x, (float)y, NULL);
}

static void stage_ready_isolation_writeback_palette(
    sprite_t *const *sprites, bool enabled)
{
    if (!enabled || !sprites) {
        return;
    }
    for (uint32_t index = 0; index < STAGE_READY_BLUE_SPRITE_COUNT; index++) {
        if (sprites[index]) {
            uint16_t *palette = sprite_get_palette(sprites[index]);
            if (palette) {
                data_cache_hit_writeback(palette, 16u * sizeof(*palette));
            }
        }
    }
}
#endif

void stage_ready_render_isolation_draw(
    sprite_t *const *blue_sprites, sprite_t *const *shadow_sprites,
    uint32_t outer_frame)
{
#if STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC
    if (!blue_sprites || !shadow_sprites) {
        return;
    }

    uint8_t isolation_case = (uint8_t)((outer_frame / 120u) % 4u);
    uint32_t case_tick = outer_frame % 120u;
    uint8_t palette_position = isolation_case == 2
        ? (uint8_t)((case_tick / 5u) % 13u) : 0u;
    bool palette_writeback = isolation_case == 2 && case_tick >= 60u;
    static uint8_t last_case = 0xFFu;
    static uint8_t last_palette_writeback = 0xFFu;
    if (last_case != isolation_case ||
        last_palette_writeback != (uint8_t)palette_writeback) {
        debugf("readyiso: case=%u name=%s outer=%u palette_position=%u "
               "palette_writeback=%u clear_black=%u state="
               "standard/TLUT_RGBA16/TEX/MULTIPLY/alpha1\n",
               (unsigned)isolation_case,
               stage_ready_isolation_case_name(isolation_case),
               (unsigned)outer_frame, (unsigned)palette_position,
               palette_writeback ? 1u : 0u, isolation_case < 3 ? 1u : 0u);
        last_case = isolation_case;
        last_palette_writeback = (uint8_t)palette_writeback;
    }

    stage_ready_render_begin_geometry();
    if (isolation_case < 3) {
        rdpq_clear(RGBA32(0, 0, 0, 255));
    }
    stage_ready_set_blue_palette(blue_sprites, palette_position);
    stage_ready_isolation_writeback_palette(blue_sprites, palette_writeback);
    stage_ready_render_begin_sprites();

    if (isolation_case == 0 || isolation_case == 2) {
        static const int positions[4][2] = {
            {64, 8}, {120, 56}, {128, 104}, {96, 152},
        };
        for (uint8_t frame = 0; frame < 4; frame++) {
            stage_ready_isolation_log_sprite(
                isolation_case, "blue", frame, blue_sprites[frame],
                positions[frame][0], positions[frame][1], palette_writeback);
        }
    } else if (isolation_case == 1) {
        static const int positions[4][2] = {
            {0, 8}, {16, 64}, {32, 120}, {64, 176},
        };
        for (uint8_t frame = 0; frame < 4; frame++) {
            stage_ready_isolation_log_sprite(
                isolation_case, "blue", frame, blue_sprites[frame],
                positions[frame][0], positions[frame][1], false);
            stage_ready_isolation_log_sprite(
                isolation_case, "shadow", frame, shadow_sprites[frame],
                positions[frame][0] + 160, positions[frame][1], false);
        }
    } else {
        stage_ready_isolation_log_sprite(
            isolation_case, "blue", 0, blue_sprites[0], 64, 8, false);
        stage_ready_isolation_log_sprite(
            isolation_case, "shadow", 0, shadow_sprites[0], 64, 56, false);
        stage_ready_isolation_log_sprite(
            isolation_case, "blue", 1, blue_sprites[1], 120, 104, false);
        stage_ready_isolation_log_sprite(
            isolation_case, "shadow", 1, shadow_sprites[1], 120, 140, false);
    }

    stage_ready_render_end_sprites();
    stage_ready_render_end_geometry();
#else
    (void)blue_sprites;
    (void)shadow_sprites;
    (void)outer_frame;
#endif
}

#if STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC
static void stage_ready_packaging_log_sprite(
    const char *label, sprite_t *sprite, int x, int y)
{
    if (!sprite) {
        debugf("readypack: submit label=%s sprite=NULL\n", label);
        return;
    }
    tex_format_t format = sprite_get_format(sprite);
    surface_t pixels = sprite_get_pixels(sprite);
    const uint16_t *palette = sprite_get_palette(sprite);
    debugf("readypack: submit label=%s sprite=%p pixels=%p pixel_offset=%u "
           "wh=%ux%u stride=%u format=%s flags=%02X slices=%ux%u "
           "palette=%p palette0=%04X dst=(%d,%d) scale=(1,1) "
           "src=(0,0,%u,%u) upload=rdpq_sprite_blit tlut=RGBA16 "
           "tile=TILE0 blender=MULTIPLY alpha_compare=1\n",
           label, (void *)sprite, pixels.buffer,
           pixels.buffer == (void *)((uint8_t *)sprite + 8u) ? 8u : 0u,
           (unsigned)sprite->width, (unsigned)sprite->height,
           (unsigned)pixels.stride, tex_format_name(format),
           (unsigned)sprite->flags, (unsigned)sprite->hslices,
           (unsigned)sprite->vslices, (const void *)palette,
           palette ? palette[0] : 0u, x, y,
           (unsigned)sprite->width, (unsigned)sprite->height);
    rdpq_sprite_blit(sprite, (float)x, (float)y, NULL);
}
#endif

void stage_ready_render_packaging_draw(
    sprite_t *const *custom_ready, sprite_t *const *standard_ready,
    sprite_t *known_good_gameplay, uint32_t outer_frame)
{
#if STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC
    static bool first_frame = true;
    if (first_frame) {
        debugf("readypack: case=custom_vs_standard_vs_known_good outer=%u "
               "clear_black=1 identical_state=standard/TLUT_RGBA16/TEX/"
               "MULTIPLY/alpha1 native_dimensions=1 independent_decoder=1\n",
               (unsigned)outer_frame);
        first_frame = false;
    }
    stage_ready_render_begin_geometry();
    rdpq_clear(RGBA32(0, 0, 0, 255));
    stage_ready_render_begin_sprites();
    static const int custom_y[4] = {4, 48, 92, 136};
    static const int standard_y[4] = {4, 48, 92, 136};
    for (uint8_t frame = 0; frame < 4; frame++) {
        stage_ready_packaging_log_sprite("custom_ready", custom_ready[frame],
                                         0, custom_y[frame]);
        stage_ready_packaging_log_sprite("standard_mksprite_ci4",
                                         standard_ready[frame],
                                         128, standard_y[frame]);
    }
    stage_ready_packaging_log_sprite("zero_frame247_known_good_ci4",
                                     known_good_gameplay, 256, 176);
    stage_ready_render_end_sprites();
    stage_ready_render_end_geometry();
#else
    (void)custom_ready;
    (void)standard_ready;
    (void)known_good_gameplay;
    (void)outer_frame;
#endif
}

#if STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC
static bool stage_ready_palette_isolation_initialized;

static void stage_ready_palette_isolation_log_palette(
    const char *role, uint8_t frame, sprite_t *sprite, int x, int y,
    bool writeback, bool submit, bool log_details)
{
    if (!sprite) {
        if (log_details) {
            debugf("readyviso: submit role=%s frame=%u sprite=NULL\n",
                   role, (unsigned)frame);
        }
        return;
    }
    tex_format_t format = sprite_get_format(sprite);
    surface_t pixels = sprite_get_pixels(sprite);
    uint16_t *palette = sprite_get_palette(sprite);
    if (writeback && palette && (format == FMT_CI4 || format == FMT_CI8)) {
        data_cache_hit_writeback(palette, format == FMT_CI4 ? 32u : 512u);
    }
    if (log_details) {
        debugf("readyviso: submit role=%s frame=%u dst=(%d,%d) "
               "wh=%ux%u format=%s stride=%u pixels=%p palette=%p "
               "palette_position=0 palette_index=0 cache_writeback=%s "
               "submitted=%u tlut_mode=RGBA16 "
               "tlut_upload=rdpq_sprite_blit_auto tile=TILE0 "
               "reference=phase6q_decoded_indices\n",
               role, (unsigned)frame, x, y,
               (unsigned)sprite->width, (unsigned)sprite->height,
               tex_format_name(format), (unsigned)pixels.stride,
               pixels.buffer, (void *)palette,
               writeback ? "once" : "none_after_init", submit ? 1u : 0u);
        if (palette && format == FMT_CI4) {
            debugf("readyviso: palette_words role=%s frame=%u "
                   "%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,"
                   "%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X\n",
                   role, (unsigned)frame,
                   palette[0], palette[1], palette[2], palette[3],
                   palette[4], palette[5], palette[6], palette[7],
                   palette[8], palette[9], palette[10], palette[11],
                   palette[12], palette[13], palette[14], palette[15]);
        }
    }
    if (submit) {
        rdpq_sprite_blit(sprite, (float)x, (float)y, NULL);
    }
}

static void stage_ready_palette_isolation_initialize(
    sprite_t *const *blue_sprites, sprite_t *const *shadow_sprites)
{
    if (stage_ready_palette_isolation_initialized) {
        return;
    }
    stage_ready_set_blue_palette(blue_sprites, 0);
    debugf("readyviso: initialize composition=static_frame0 "
           "blue_palette=0 shadow_palette=verified cache_writeback=once\n");
    stage_ready_palette_isolation_log_palette(
        "shadow", 0, shadow_sprites[0], 64, 80, true, false, true);
    stage_ready_palette_isolation_log_palette(
        "blue", 0, blue_sprites[0], 64, 80, true, false, true);
    stage_ready_palette_isolation_initialized = true;
}
#endif

void stage_ready_render_palette_isolation_draw(
    sprite_t *const *blue_sprites, sprite_t *const *shadow_sprites,
    uint32_t outer_frame)
{
#if STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC
    if (!blue_sprites || !shadow_sprites) {
        return;
    }
    stage_ready_render_begin_geometry();
    rdpq_clear(RGBA32(0, 0, 0, 255));
    stage_ready_palette_isolation_initialize(blue_sprites, shadow_sprites);
    stage_ready_render_begin_sprites();
    if (outer_frame == 0) {
        debugf("readyviso: static_case=shadow_then_blue outer=%u "
               "clear_black=1 state=standard/TLUT_RGBA16/TEX/"
               "MULTIPLY/alpha1 source=phase6q independent_ps1_decode\n",
               (unsigned)outer_frame);
        debugf("readyviso: ps1_ot execution_order=0x13->0x12->0x11->0x10 "
               "source=func_80024260_D_80173C6C_3_4_5_6 "
               "draw=DrawOTag_ordering_table_end\n");
    }
    stage_ready_palette_isolation_log_palette(
        "shadow", 0, shadow_sprites[0], 64, 80, false, true,
        outer_frame == 0);
    stage_ready_palette_isolation_log_palette(
        "blue", 0, blue_sprites[0], 64, 80, false, true,
        outer_frame == 0);
    stage_ready_render_end_sprites();
    if ((outer_frame % 60u) == 0u) {
        debugf("readyviso: frame_checkpoint outer=%u clear_black=1 "
               "submission=shadow_then_blue display_submission=caller_"
               "rdpq_detach_show identical=1\n", (unsigned)outer_frame);
    }
    stage_ready_render_end_geometry();
#else
    (void)blue_sprites;
    (void)shadow_sprites;
    (void)outer_frame;
#endif
}

void stage_ready_production_render_diag_begin_frame(
    void *display_surface, uint32_t outer_frame)
{
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
    ready_production_diag_surface = (surface_t *)display_surface;
    ready_production_diag_outer_frame = outer_frame;
    ready_production_diag_case = (uint8_t)((outer_frame /
        READY_PRODUCTION_DIAG_CASE_TICKS) & 3u);
    ready_production_diag_case_frame = outer_frame %
        READY_PRODUCTION_DIAG_CASE_TICKS;
    ready_production_diag_ready_submitted = false;
    ready_production_diag_sync_enabled =
        ready_production_diag_case_frame < READY_PRODUCTION_DIAG_SYNC_TICKS;
    if (ready_production_diag_case == 1u ||
        ready_production_diag_case == 3u) {
        uint32_t phase_frame = ready_production_diag_case_frame %
            READY_PRODUCTION_DIAG_SYNC_TICKS;
        uint32_t palette_tick = phase_frame /
            READY_PRODUCTION_DIAG_PALETTE_DWELL;
        ready_production_diag_palette = palette_tick < 13u
            ? (uint8_t)palette_tick : 12u;
    } else {
        ready_production_diag_palette = 0;
    }
    if (ready_production_diag_case_frame == 0u ||
        ready_production_diag_case_frame == READY_PRODUCTION_DIAG_SYNC_TICKS) {
        debugf("readyprod: case=%s outer=%u mode=%s sync=%s palette=%u dwell=%u "
               "composition=frame0 shadow_then_blue coords=(61,104) "
               "roi=192x32 raw_capture=case_sync_boundary\n",
               ready_production_diag_case_name(),
               (unsigned)outer_frame,
               ready_production_diag_case == 2u ||
                       ready_production_diag_case == 3u
                   ? "suppress_subsequent" : "normal_subsequent",
               ready_production_diag_sync_enabled ? "on" : "off",
               (unsigned)ready_production_diag_palette,
               READY_PRODUCTION_DIAG_PALETTE_DWELL);
    }
#else
    (void)display_surface;
    (void)outer_frame;
#endif
}

bool stage_ready_production_render_diag_active(void)
{
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
    return ready_production_diag_surface != NULL;
#else
    return false;
#endif
}

bool stage_ready_production_render_diag_suppress_subsequent(void)
{
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
    return ready_production_diag_case == 2u ||
        ready_production_diag_case == 3u;
#else
    return false;
#endif
}

uint8_t stage_ready_production_render_diag_palette_position(void)
{
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
    return ready_production_diag_palette;
#else
    return 0;
#endif
}

void stage_ready_production_render_diag_submission(
    sprite_t *shadow, sprite_t *blue, int x, int y)
{
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
    ready_production_diag_shadow = shadow;
    ready_production_diag_blue = blue;
    ready_production_diag_x = x;
    ready_production_diag_y = y;
    ready_production_diag_ready_submitted = shadow != NULL && blue != NULL;
#else
    (void)shadow;
    (void)blue;
    (void)x;
    (void)y;
#endif
}

void stage_ready_production_render_diag_boundary(const char *boundary)
{
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
    if (!ready_production_diag_surface || !ready_production_diag_capture_enabled()) {
        return;
    }
    if (ready_production_diag_sync_enabled) {
        rdpq_sync_full(NULL, NULL);
        rspq_wait();
    }
    data_cache_hit_invalidate(ready_production_diag_surface->buffer,
        (unsigned long)ready_production_diag_surface->stride *
        ready_production_diag_surface->height);
    ready_production_diag_capture_pixels();
    bool raw_capture = ready_production_diag_raw_capture_enabled();
    if (raw_capture) {
        ready_production_diag_raw_snapshots++;
    }
    debugf("readyprod: boundary=%s case=%s outer=%u case_frame=%u "
           "palette=%u sprite=shadow_then_blue shadow=%p blue=%p "
           "coords=(%d,%d) state=standard/tlut_rgba16/tex/"
           "multiply/alpha1/tile0 roi_hash=%08X sync=%s raw=%u suppressed=%u\n",
           boundary, ready_production_diag_case_name(),
           (unsigned)ready_production_diag_outer_frame,
           (unsigned)ready_production_diag_case_frame,
           (unsigned)ready_production_diag_palette,
           (void *)ready_production_diag_shadow,
           (void *)ready_production_diag_blue,
           ready_production_diag_x, ready_production_diag_y,
           (unsigned)ready_production_diag_roi_hash(),
           ready_production_diag_sync_enabled ? "on" : "off",
           raw_capture ? 1u : 0u,
           stage_ready_production_render_diag_suppress_subsequent() ? 1u : 0u);
    if (ready_production_diag_ready_submitted) {
        ready_production_diag_compare_pixels(boundary);
    } else {
        debugf("readyprod: pixels boundary=%s case=%s sync=%s "
               "ready_present=0 comparison=skipped\n",
               boundary, ready_production_diag_case_name(),
               ready_production_diag_sync_enabled ? "on" : "off");
    }
    if (strcmp(boundary, "after_blue") == 0) {
        memcpy(ready_production_diag_after_blue,
               ready_production_diag_pixels,
               sizeof(ready_production_diag_after_blue));
        ready_production_diag_after_blue_valid = true;
        ready_production_diag_after_blue_outer_frame =
            ready_production_diag_outer_frame;
    }
    if (ready_production_diag_case != ready_production_diag_logged_case ||
        ready_production_diag_palette != ready_production_diag_logged_palette) {
        ready_production_diag_log_palette("shadow", ready_production_diag_shadow);
        ready_production_diag_log_palette("blue", ready_production_diag_blue);
        ready_production_diag_logged_case = ready_production_diag_case;
        ready_production_diag_logged_palette = ready_production_diag_palette;
    }
#else
    (void)boundary;
#endif
}

void stage_ready_render_begin_geometry(void)
{
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_state("geometry_begin");
#endif
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_alphacompare(0);
}

void stage_ready_render_begin_sprites(void)
{
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_state("sprites_begin standard tlut=RGBA16 combiner=TEX blender=MULTIPLY alpha=1");
#endif
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_alphacompare(1);
}

void stage_ready_render_end_sprites(void)
{
    rdpq_mode_pop();
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_state("sprites_end");
#endif
}

void stage_ready_render_begin_fade(void)
{
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_state("fade_begin standard tlut=NONE combiner=FLAT blender=MULTIPLY alpha=0");
#endif
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_NONE);
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_alphacompare(0);
}

void stage_ready_render_end_fade(void)
{
    rdpq_mode_pop();
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_state("fade_end");
#endif
}

void stage_ready_render_end_geometry(void)
{
    rdpq_mode_pop();
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_state("geometry_end restored_previous_state");
#endif
}

void stage_ready_render_diag_frame(uint32_t outer_frame, bool enabled)
{
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    stage_ready_render_diag_outer_frame = outer_frame;
    stage_ready_render_diag_enabled = enabled;
#else
    (void)outer_frame;
    (void)enabled;
#endif
}
