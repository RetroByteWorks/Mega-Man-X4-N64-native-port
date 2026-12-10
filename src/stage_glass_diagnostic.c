#include "stage_glass_diagnostic.h"

#if STAGE_GLASS_BLEND_DIAGNOSTIC

#include <stdint.h>

#define GLASS_DIAGNOSTIC_DESCRIPTOR_INDEX 127u
#define GLASS_DIAGNOSTIC_DESCRIPTOR 0x007F0700u
#define GLASS_DIAGNOSTIC_PALETTE_BANK 0x47u
#define GLASS_DIAGNOSTIC_TILE_ENTRY_SEMITRANSPARENT 0x4000u
#define GLASS_DIAGNOSTIC_PAGE 0u
#define GLASS_DIAGNOSTIC_U 240u
#define GLASS_DIAGNOSTIC_V 112u
#define GLASS_DIAGNOSTIC_REGION_WIDTH 320
#define GLASS_DIAGNOSTIC_REGION_HEIGHT 80
#define GLASS_DIAGNOSTIC_TILE_SCALE 4
#define GLASS_DIAGNOSTIC_TILE_X 16
#define GLASS_DIAGNOSTIC_CPU_TILE_X 224
#define GLASS_DIAGNOSTIC_LABEL_X 8
#define GLASS_DIAGNOSTIC_LABEL_OFFSET_Y 2
#define GLASS_DIAGNOSTIC_TILE_OFFSET_Y 16
#define GLASS_DIAGNOSTIC_FONT_ID 1

typedef struct {
    const char *name;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} glass_diagnostic_background_t;

static const glass_diagnostic_background_t backgrounds[] = {
    { "black", 0, 0, 0 },
    { "bright-blue", 0, 0, 31 },
    { "white", 31, 31, 31 },
};

static const char *background_labels[] = {
    "BLACK BACKGROUND",
    "BRIGHT BLUE BACKGROUND",
    "WHITE BACKGROUND",
};

typedef struct {
    uint8_t x;
    uint8_t y;
    uint8_t expected_index;
} glass_diagnostic_sample_t;

typedef struct {
    uint16_t actual_words[2];
    uint8_t actual_rgb[2][3];
} glass_diagnostic_result_t;

/* These positions are nonzero texels in the actual descriptor 0x007F0700
 * source tile.  They intentionally cover both visible palette indices. */
static const glass_diagnostic_sample_t samples[] = {
    { 15, 11, 1 },
    { 14, 14, 2 },
};

static uint16_t read_framebuffer_word(const surface_t *display, int x, int y)
{
    const volatile uint16_t *pixels = (const volatile uint16_t *)
        display->buffer;
    return pixels[(y * display->stride) / 2 + x];
}

static void decode_rgb555(uint16_t word, uint8_t *red, uint8_t *green,
                          uint8_t *blue)
{
    *red = (uint8_t)((word >> 11) & 0x1F);
    *green = (uint8_t)((word >> 6) & 0x1F);
    *blue = (uint8_t)((word >> 1) & 0x1F);
}

/* Model the RDP's RGBA16 additive path in the same domains used by the
 * hardware: RGB555 values are expanded to the low 8-bit fixed-point range,
 * the opaque RGBA16 alpha contributes 255/256 after blender quantization,
 * the channel sum wraps modulo 256, and the result is quantized back to
 * RGB555. */
static uint8_t n64_additive_component(uint8_t source_rgb555,
                                      uint8_t background_rgb555)
{
    uint16_t source_rgb8 = (uint16_t)source_rgb555 << 3;
    uint16_t background_rgb8 = (uint16_t)background_rgb555 << 3;
    uint16_t source_term = (source_rgb8 * 255u) >> 8;
    uint16_t wrapped = (source_term + background_rgb8) & 0xFFu;

    return (uint8_t)(wrapped >> 3);
}

static void n64_additive_expected_rgb(
    int source_red, int source_green, int source_blue,
    const glass_diagnostic_background_t *background,
    uint8_t *red, uint8_t *green, uint8_t *blue)
{
    *red = n64_additive_component((uint8_t)source_red, background->red);
    *green = n64_additive_component((uint8_t)source_green, background->green);
    *blue = n64_additive_component((uint8_t)source_blue, background->blue);
}

static uint8_t source_index_at(const uint8_t *page, uint8_t x, uint8_t y)
{
    uint8_t packed = page[(GLASS_DIAGNOSTIC_V + y) * 128u +
                          (GLASS_DIAGNOSTIC_U + x) / 2u];
    return (x & 1u) == 0 ? (uint8_t)(packed >> 4) : (uint8_t)(packed & 0x0F);
}

#if STAGE_GLASS_CPU_DIAGNOSTIC

static void decode_ps1_rgb555(uint16_t word, uint8_t *red, uint8_t *green,
                              uint8_t *blue)
{
    *red = (uint8_t)(word & 0x1F);
    *green = (uint8_t)((word >> 5) & 0x1F);
    *blue = (uint8_t)((word >> 10) & 0x1F);
}

static uint16_t cpu_abr1_blend_rgb555(uint16_t destination,
                                      uint8_t foreground_red,
                                      uint8_t foreground_green,
                                      uint8_t foreground_blue)
{
    const uint8_t destination_red = (uint8_t)((destination >> 11) & 0x1F);
    const uint8_t destination_green = (uint8_t)((destination >> 6) & 0x1F);
    const uint8_t destination_blue = (uint8_t)((destination >> 1) & 0x1F);
    const uint8_t red = destination_red + foreground_red > 31
        ? 31 : destination_red + foreground_red;
    const uint8_t green = destination_green + foreground_green > 31
        ? 31 : destination_green + foreground_green;
    const uint8_t blue = destination_blue + foreground_blue > 31
        ? 31 : destination_blue + foreground_blue;

    /* Keep the destination alpha bit. The PS1 ABR operation changes RGB;
     * alpha is not part of the diagnostic's color reference operation. */
    return (uint16_t)((red << 11) | (green << 6) | (blue << 1) |
                      (destination & 1));
}

static uint16_t cpu_opaque_rgb555(uint16_t destination, uint8_t red,
                                  uint8_t green, uint8_t blue)
{
    return (uint16_t)((red << 11) | (green << 6) | (blue << 1) |
                      (destination & 1));
}

static void cpu_blend_tile(const stage_renderer_t *renderer, surface_t *display,
                           const glass_diagnostic_background_t *background,
                           const uint8_t *page_data, uint32_t test_index,
                           int draw_x, int draw_y, bool semitransparent,
                           bool log_results)
{
    const uint32_t row_bytes = (uint32_t)display->stride * display->height;
    volatile uint16_t *pixels;
    uint16_t sample_destination[sizeof(samples) / sizeof(samples[0])] = { 0 };

    /* The RDP has completed the background pass at this point. Invalidate
     * before CPU reads, then write back after CPU modifies the framebuffer. */
    data_cache_hit_invalidate(display->buffer, row_bytes);
    pixels = (volatile uint16_t *)display->buffer;

    for (int y = 0; y < 16 * GLASS_DIAGNOSTIC_TILE_SCALE; y++) {
        for (int x = 0; x < 16 * GLASS_DIAGNOSTIC_TILE_SCALE; x++) {
            const uint8_t source_x = (uint8_t)(x / GLASS_DIAGNOSTIC_TILE_SCALE);
            const uint8_t source_y = (uint8_t)(y / GLASS_DIAGNOSTIC_TILE_SCALE);
            const uint8_t index = source_index_at(page_data, source_x,
                                                  source_y);
            const uint16_t ps1_word = stage_asset_palette_word(
                renderer->asset, GLASS_DIAGNOSTIC_PALETTE_BANK, index);
            uint8_t source_red;
            uint8_t source_green;
            uint8_t source_blue;
            uint16_t destination;
            uint16_t result;

            /* CI4 index zero is the transparent texel. A semitransparent
             * primitive uses ABR 1 only for STP-set CLUT entries; an STP-clear
             * nonzero entry remains an opaque foreground texel. */
            if (index == 0) {
                continue;
            }

            destination = pixels[((draw_y + y) * display->stride) / 2u +
                                 draw_x + x];
            decode_ps1_rgb555(ps1_word, &source_red, &source_green,
                              &source_blue);
            if (semitransparent && (ps1_word & 0x8000u)) {
                result = cpu_abr1_blend_rgb555(destination, source_red,
                                                source_green, source_blue);
            } else {
                result = cpu_opaque_rgb555(destination, source_red,
                                           source_green, source_blue);
            }
            if (log_results) {
                for (uint32_t sample_index = 0;
                     sample_index < sizeof(samples) / sizeof(samples[0]);
                     sample_index++) {
                    if (samples[sample_index].x == source_x &&
                        samples[sample_index].y == source_y) {
                        sample_destination[sample_index] = destination;
                    }
                }
            }
            pixels[((draw_y + y) * display->stride) / 2u + draw_x + x] =
                result;
        }
    }

    data_cache_hit_writeback(display->buffer, row_bytes);

    if (log_results) {
        /* Verify the values after the CPU writeback, rather than comparing
         * only against the value held in the CPU register. */
        data_cache_hit_invalidate(display->buffer, row_bytes);
        for (uint32_t sample_index = 0;
             sample_index < sizeof(samples) / sizeof(samples[0]);
             sample_index++) {
            const glass_diagnostic_sample_t *sample = &samples[sample_index];
            const uint8_t index = source_index_at(page_data, sample->x,
                                                  sample->y);
            const uint16_t ps1_word = stage_asset_palette_word(
                renderer->asset, GLASS_DIAGNOSTIC_PALETTE_BANK, index);
            uint8_t source_red;
            uint8_t source_green;
            uint8_t source_blue;
            uint8_t background_red;
            uint8_t background_green;
            uint8_t background_blue;
            uint8_t actual_red;
            uint8_t actual_green;
            uint8_t actual_blue;
            uint8_t expected_red;
            uint8_t expected_green;
            uint8_t expected_blue;
            const uint16_t destination = sample_destination[sample_index];
            const uint16_t actual = pixels[
                ((draw_y + sample->y * GLASS_DIAGNOSTIC_TILE_SCALE) *
                 display->stride) / 2u + draw_x +
                sample->x * GLASS_DIAGNOSTIC_TILE_SCALE];
            uint16_t expected;

            decode_ps1_rgb555(ps1_word, &source_red, &source_green,
                              &source_blue);
            expected = (GLASS_DIAGNOSTIC_TILE_ENTRY_SEMITRANSPARENT &&
                        (ps1_word & 0x8000u))
                ? cpu_abr1_blend_rgb555(destination, source_red,
                                        source_green, source_blue)
                : cpu_opaque_rgb555(destination, source_red, source_green,
                                    source_blue);
            decode_rgb555(destination, &background_red,
                          &background_green, &background_blue);
            decode_rgb555(expected, &expected_red, &expected_green,
                          &expected_blue);
            decode_rgb555(actual, &actual_red,
                          &actual_green, &actual_blue);
            debugf("glass CPU diagnostic: test=%u bg=%s sample=(%u,%u) "
                   "index=%u stp=%u background=(%u,%u,%u) "
                   "foreground=(%u,%u,%u) expected=%04X/(%u,%u,%u) "
                   "actual=%04X/(%u,%u,%u) match=%s\n",
                   (unsigned)test_index, background->name,
                   (unsigned)sample->x, (unsigned)sample->y,
                   (unsigned)index, (unsigned)((ps1_word >> 15) & 1),
                   (unsigned)background_red, (unsigned)background_green,
                   (unsigned)background_blue,
                   (unsigned)source_red, (unsigned)source_green,
                   (unsigned)source_blue, (unsigned)expected,
                   (unsigned)expected_red, (unsigned)expected_green,
                   (unsigned)expected_blue, (unsigned)actual,
                   (unsigned)actual_red, (unsigned)actual_green,
                   (unsigned)actual_blue,
                   expected == actual ? "yes" : "no");
        }
    }
}

#endif

static const char *actual_match_name(uint8_t actual_red, uint8_t actual_green,
                                     uint8_t actual_blue, int source_red,
                                     int source_green, int source_blue,
                                     const glass_diagnostic_background_t *background)
{
    uint8_t expected_red;
    uint8_t expected_green;
    uint8_t expected_blue;

    n64_additive_expected_rgb(source_red, source_green, source_blue,
                              background, &expected_red, &expected_green,
                              &expected_blue);
    if (actual_red == expected_red && actual_green == expected_green &&
        actual_blue == expected_blue) {
        return "n64-additive";
    }
    return "neither";
}

static void draw_glass_tile(const stage_renderer_t *renderer, int draw_x,
                            int draw_y)
{
    const uint8_t *page_data = stage_asset_texture_page(
        renderer->asset, GLASS_DIAGNOSTIC_PAGE);
    surface_t page_surface = surface_make(
        (void *)page_data, FMT_CI4, STG0_TEXTURE_PAGE_WIDTH,
        STG0_TEXTURE_PAGE_HEIGHT, STG0_TEXTURE_PAGE_WIDTH / 2u);

    /* This is intentionally the same indexed state used by the production
     * 0x4000 tile path. */
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_POINT);
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    rdpq_mode_blender(RDPQ_BLENDER_ADDITIVE);
    rdpq_tex_upload_tlut((uint16_t *)renderer->tlut_banks[
                              GLASS_DIAGNOSTIC_PALETTE_BANK], 0, 16);
    rdpq_tex_upload_sub(TILE0, &page_surface, &(rdpq_texparms_t){
        .palette = 0,
    }, GLASS_DIAGNOSTIC_U, GLASS_DIAGNOSTIC_V,
       GLASS_DIAGNOSTIC_U + 16, GLASS_DIAGNOSTIC_V + 16);
    rdpq_texture_rectangle_scaled(
        TILE0, draw_x, draw_y,
        draw_x + 16 * GLASS_DIAGNOSTIC_TILE_SCALE,
        draw_y + 16 * GLASS_DIAGNOSTIC_TILE_SCALE,
        GLASS_DIAGNOSTIC_U, GLASS_DIAGNOSTIC_V,
        GLASS_DIAGNOSTIC_U + 16, GLASS_DIAGNOSTIC_V + 16);
}

static void report_test(const stage_renderer_t *renderer, surface_t *display,
                        const glass_diagnostic_background_t *background,
                        const uint8_t *page_data, uint32_t test_index,
                        int draw_x, int draw_y,
                        glass_diagnostic_result_t *result)
{
    const uint16_t *palette = renderer->tlut_banks[
        GLASS_DIAGNOSTIC_PALETTE_BANK];

    data_cache_hit_invalidate(
        display->buffer, (unsigned long)display->stride * display->height);

    for (uint32_t sample_index = 0;
         sample_index < sizeof(samples) / sizeof(samples[0]);
         sample_index++) {
        const glass_diagnostic_sample_t *sample = &samples[sample_index];
        const uint8_t index = source_index_at(page_data, sample->x, sample->y);
        uint8_t source_red;
        uint8_t source_green;
        uint8_t source_blue;
        uint8_t actual_red;
        uint8_t actual_green;
        uint8_t actual_blue;
        uint8_t expected_red;
        uint8_t expected_green;
        uint8_t expected_blue;
        const uint16_t actual_word = read_framebuffer_word(
            display, draw_x + sample->x * GLASS_DIAGNOSTIC_TILE_SCALE,
            draw_y + sample->y * GLASS_DIAGNOSTIC_TILE_SCALE);

        decode_rgb555(palette[index], &source_red, &source_green,
                      &source_blue);
        decode_rgb555(actual_word, &actual_red, &actual_green, &actual_blue);
        n64_additive_expected_rgb(source_red, source_green, source_blue,
                                  background, &expected_red, &expected_green,
                                  &expected_blue);
        result->actual_words[sample_index] = actual_word;
        result->actual_rgb[sample_index][0] = actual_red;
        result->actual_rgb[sample_index][1] = actual_green;
        result->actual_rgb[sample_index][2] = actual_blue;

        debugf("glass blend diagnostic: test=%u bg=%s sample=(%u,%u) "
               "index=%u expected_index=%u source=(%u,%u,%u) "
               "expected=(%u,%u,%u) "
               "actual_word=%04X actual=(%u,%u,%u) match=%s\n",
               (unsigned)test_index, background->name,
               (unsigned)sample->x, (unsigned)sample->y,
               (unsigned)index, (unsigned)sample->expected_index,
               (unsigned)source_red, (unsigned)source_green,
               (unsigned)source_blue,
               (unsigned)expected_red, (unsigned)expected_green,
               (unsigned)expected_blue,
               (unsigned)actual_word, (unsigned)actual_red,
               (unsigned)actual_green, (unsigned)actual_blue,
               actual_match_name(actual_red, actual_green, actual_blue,
                                 source_red, source_green, source_blue,
                                 background));
    }
}

void stage_glass_blend_diagnostic_run(stage_renderer_t *renderer,
                                      surface_t *display)
{
    const uint8_t *page_data;
    static bool logged_setup;
    static bool logged_results;
#if STAGE_GLASS_CPU_DIAGNOSTIC
    static bool logged_cpu_results;
#endif
    static bool font_registered;
    static glass_diagnostic_result_t results[
        sizeof(backgrounds) / sizeof(backgrounds[0])];

    if (!display || !display->buffer) {
        debugf("glass blend diagnostic: unavailable\n");
        return;
    }

    /* The normal frame path enters this function with the display surface
     * attached.  Detach it before any validation or test work so every return
     * path below leaves the attachment stack balanced. */
    if (rdpq_is_attached()) {
        rdpq_detach_wait();
    }

    if (!renderer || !renderer->initialized || !renderer->asset) {
        debugf("glass blend diagnostic: unavailable\n");
        return;
    }

    page_data = stage_asset_texture_page(
        renderer->asset, GLASS_DIAGNOSTIC_PAGE);
    if (!page_data || stage_asset_descriptor(
            renderer->asset, GLASS_DIAGNOSTIC_DESCRIPTOR_INDEX) !=
            GLASS_DIAGNOSTIC_DESCRIPTOR) {
        debugf("glass blend diagnostic: descriptor or page mismatch\n");
        return;
    }

    if (!logged_setup) {
        debugf("glass blend diagnostic: descriptor=%08X bank=%02X "
               "page=%u uv=(%u,%u) samples=%u\n",
               GLASS_DIAGNOSTIC_DESCRIPTOR,
               GLASS_DIAGNOSTIC_PALETTE_BANK,
               GLASS_DIAGNOSTIC_PAGE, GLASS_DIAGNOSTIC_U,
               GLASS_DIAGNOSTIC_V,
               (unsigned)(sizeof(samples) / sizeof(samples[0])));
        logged_setup = true;
    }

    if (!font_registered) {
        rdpq_text_register_font(
            GLASS_DIAGNOSTIC_FONT_ID,
            rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));
        font_registered = true;
    }

    rdpq_attach(display, NULL);
    for (uint32_t index = 0;
         index < sizeof(backgrounds) / sizeof(backgrounds[0]); index++) {
        const glass_diagnostic_background_t *background = &backgrounds[index];
        const int region_y = (int)index * GLASS_DIAGNOSTIC_REGION_HEIGHT;
        const int tile_y = region_y + GLASS_DIAGNOSTIC_TILE_OFFSET_Y;

        /* Use a fill rectangle rather than rdpq_clear: rdpq_clear affects the
         * entire attached framebuffer, which previously hid the first two
         * tests behind the final white test. */
        rdpq_set_mode_fill(RGBA32(background->red << 3,
                                  background->green << 3,
                                  background->blue << 3, 255));
        rdpq_fill_rectangle(0, region_y, GLASS_DIAGNOSTIC_REGION_WIDTH,
                            region_y + GLASS_DIAGNOSTIC_REGION_HEIGHT);
        draw_glass_tile(renderer, GLASS_DIAGNOSTIC_TILE_X, tile_y);

        /* Draw the label on a small opaque strip so it remains readable on
         * every test color. */
        rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
        rdpq_fill_rectangle(0, region_y, GLASS_DIAGNOSTIC_REGION_WIDTH,
                            region_y + 16);
        rdpq_text_print(NULL, GLASS_DIAGNOSTIC_FONT_ID,
                        GLASS_DIAGNOSTIC_LABEL_X,
                        region_y + GLASS_DIAGNOSTIC_LABEL_OFFSET_Y,
                        background_labels[index]);
    }

    rdpq_detach_wait();
    if (!logged_results) {
        for (uint32_t index = 0;
             index < sizeof(backgrounds) / sizeof(backgrounds[0]); index++) {
            const int region_y = (int)index * GLASS_DIAGNOSTIC_REGION_HEIGHT;
            report_test(renderer, display, &backgrounds[index], page_data,
                        index, GLASS_DIAGNOSTIC_TILE_X,
                        region_y + GLASS_DIAGNOSTIC_TILE_OFFSET_Y,
                        &results[index]);
        }
    }
    logged_results = true;

#if STAGE_GLASS_CPU_DIAGNOSTIC
    /* The CPU reference uses the untouched flat background to the right of
     * the RDP-additive sample. This keeps both results visible in the same
     * three test regions without changing the production blend path. */
    for (uint32_t index = 0;
         index < sizeof(backgrounds) / sizeof(backgrounds[0]); index++) {
        const int region_y = (int)index * GLASS_DIAGNOSTIC_REGION_HEIGHT;
        cpu_blend_tile(renderer, display, &backgrounds[index], page_data,
                       index, GLASS_DIAGNOSTIC_CPU_TILE_X,
                       region_y + GLASS_DIAGNOSTIC_TILE_OFFSET_Y,
                       GLASS_DIAGNOSTIC_TILE_ENTRY_SEMITRANSPARENT != 0,
                       !logged_cpu_results);
    }
    logged_cpu_results = true;
#endif

    /* Keep the captured words visible in the diagnostic surface.  The
     * framebuffer readback above remains the source of truth; this overlay is
     * diagnostic-only and is intentionally outside the production renderer. */
    rdpq_attach(display, NULL);
    rdpq_set_mode_standard();
    for (uint32_t index = 0;
         index < sizeof(backgrounds) / sizeof(backgrounds[0]); index++) {
        const int region_y = (int)index * GLASS_DIAGNOSTIC_REGION_HEIGHT;
        const glass_diagnostic_result_t *result = &results[index];
        rdpq_text_printf(NULL, GLASS_DIAGNOSTIC_FONT_ID, 160, region_y + 70,
                         "%02u,%02u,%02u/%02u,%02u,%02u",
                         (unsigned)result->actual_rgb[0][0],
                         (unsigned)result->actual_rgb[0][1],
                         (unsigned)result->actual_rgb[0][2],
                         (unsigned)result->actual_rgb[1][0],
                         (unsigned)result->actual_rgb[1][1],
                         (unsigned)result->actual_rgb[1][2]);
    }
    rdpq_detach_wait();
}

#endif
