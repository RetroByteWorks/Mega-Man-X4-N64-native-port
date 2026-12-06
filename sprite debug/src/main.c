#include <libdragon.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

enum {
    VIEW_X = 32,
    VIEW_Y = 48,
    VIEW_W = 256,
    VIEW_H = 160,
    TILE_W = 64,
    TILE_H = 32,
    ATLAS_COUNT = 2,
    PALETTE_COUNT = 77,
    FRAME_PIECE_COUNT = 10,
    BASE_PIECE_COUNT = 7,
    FRAME_TILE_BYTES = 128,
    FRAME_GFX_BYTES = 2176,
    FRAME_PIECE_BYTES = 4,
    FRAME_BUFFER_COUNT = BASE_PIECE_COUNT + FRAME_PIECE_COUNT,
    FRAME_ORIGIN_X = 160,
    FRAME_ORIGIN_Y = 128,
    FRAME_FACING_LEFT = 0,
    FRAME_FACING_RIGHT = 0x40,
    OVERLAY_CLUT_FIRST = 0x7840,
    OVERLAY_CLUT_LAST = 0x784F,
    OVERLAY_CLUT_DEFAULT = 0x7843,
};

typedef struct {
    const char *name;
    const char *asset_path;
    int width;
    int height;
    uint8_t *pixels;
    surface_t surface;
} atlas_t;

static atlas_t atlases[ATLAS_COUNT] = {
    {"TEX00 / atlas 0", "rom:/atlas0.ci4", 256, 880, NULL, {0}},
    {"TEX01 / atlas 1", "rom:/atlas1.ci4", 256, 256, NULL, {0}},
};
static uint16_t *clut_rgba5551;
static uint8_t *clut_stp;
static uint8_t *frame_gfx;
static uint8_t *base_pieces;
static uint8_t *frame_pieces;
static uint16_t *base_palette;
static uint8_t *base_palette_stp;
static uint16_t *frame_palette;
static uint8_t *frame_palette_stp;
/*
 * Texture uploads are queued for later RDP execution. Keep one aligned,
 * persistent source buffer per possible piece so a later piece cannot
 * overwrite the source data referenced by an earlier upload.
 */
static uint8_t frame_tile_pixels[FRAME_BUFFER_COUNT][FRAME_TILE_BYTES]
    __attribute__((aligned(8)));
static int selected_atlas;
static int selected_palette;
static uint16_t overlay_clut = OVERLAY_CLUT_DEFAULT;
/* Matches the PS1 player's default right-facing state (unk15 == 0x40). */
static uint8_t frame_facing = FRAME_FACING_RIGHT;
static int scroll_y;
static bool show_frame;

static int max_scroll_y(const atlas_t *atlas) {
    return atlas->height > VIEW_H ? atlas->height - VIEW_H : 0;
}

static void load_assets(void) {
    int size = 0;
    for (int i = 0; i < ATLAS_COUNT; i++) {
        atlases[i].pixels = asset_load(atlases[i].asset_path, &size);
        int expected = atlases[i].width * atlases[i].height / 2;
        if (!atlases[i].pixels || size != expected) {
            debugf("invalid %s: got %d expected %d\n", atlases[i].name, size, expected);
            abort();
        }
        atlases[i].surface = surface_make(
            atlases[i].pixels, FMT_CI4, atlases[i].width,
            atlases[i].height, atlases[i].width / 2);
    }

    clut_rgba5551 = asset_load("rom:/clut_rgba5551.bin", &size);
    if (!clut_rgba5551 || size != PALETTE_COUNT * 16 * sizeof(uint16_t)) {
        debugf("invalid RGBA5551 CLUT: %d bytes\n", size);
        abort();
    }
    clut_stp = asset_load("rom:/clut_stp.bin", &size);
    if (!clut_stp || size != PALETTE_COUNT * 16) {
        debugf("invalid STP sidecar: %d bytes\n", size);
        abort();
    }

    frame_gfx = asset_load("rom:/frame0_gfx.ci4", &size);
    if (!frame_gfx || size != FRAME_GFX_BYTES) {
        debugf("invalid frame graphics: got %d expected %d\n", size, FRAME_GFX_BYTES);
        abort();
    }
    frame_pieces = asset_load("rom:/frame0_pieces.bin", &size);
    if (!frame_pieces || size != FRAME_PIECE_COUNT * FRAME_PIECE_BYTES) {
        debugf("invalid frame pieces: got %d expected %d\n",
               size, FRAME_PIECE_COUNT * FRAME_PIECE_BYTES);
        abort();
    }
    base_pieces = asset_load("rom:/frame0_base_pieces.bin", &size);
    if (!base_pieces || size != BASE_PIECE_COUNT * FRAME_PIECE_BYTES) {
        debugf("invalid base pieces: got %d expected %d\n",
               size, BASE_PIECE_COUNT * FRAME_PIECE_BYTES);
        abort();
    }
    base_palette = asset_load("rom:/frame0_base_palette_rgba5551.bin", &size);
    if (!base_palette || size != 16 * (int)sizeof(uint16_t)) {
        debugf("invalid base palette: got %d expected %d\n",
               size, 16 * (int)sizeof(uint16_t));
        abort();
    }
    base_palette_stp = asset_load("rom:/frame0_base_palette_stp.bin", &size);
    if (!base_palette_stp || size != 16) {
        debugf("invalid base STP sidecar: got %d expected 16\n", size);
        abort();
    }
    frame_palette = asset_load("rom:/frame0_palette_rgba5551.bin", &size);
    if (!frame_palette || size != 16 * (int)sizeof(uint16_t)) {
        debugf("invalid frame palette: got %d expected %d\n", size, 16 * (int)sizeof(uint16_t));
        abort();
    }
    frame_palette_stp = asset_load("rom:/frame0_palette_stp.bin", &size);
    if (!frame_palette_stp || size != 16) {
        debugf("invalid frame STP sidecar: got %d expected 16\n", size);
        abort();
    }
}

static void upload_palette(uint16_t *palette) {
    rdpq_tex_upload_tlut(palette, 0, 16);
    rdpq_mode_tlut(TLUT_RGBA16);
}

static void select_atlas_palette(void) {
    upload_palette(clut_rgba5551 + selected_palette * 16);
}

static void draw_tile(const atlas_t *atlas, int sx, int sy, int dx, int dy) {
    rdpq_texparms_t parms = {.palette = 0};
    rdpq_tex_upload_sub(TILE0, &atlas->surface, &parms,
                        sx, sy, sx + TILE_W, sy + TILE_H);
    rdpq_texture_rectangle(TILE0, dx, dy, dx + TILE_W, dy + TILE_H, sx, sy);
}

static void draw_atlas(void) {
    atlas_t *atlas = &atlases[selected_atlas];
    select_atlas_palette();
    for (int row = 0; row < VIEW_H / TILE_H; row++) {
        for (int col = 0; col < VIEW_W / TILE_W; col++) {
            int source_y = scroll_y + row * TILE_H;
            if (source_y < atlas->height) {
                draw_tile(atlas, col * TILE_W, source_y,
                          VIEW_X + col * TILE_W, VIEW_Y + row * TILE_H);
            }
        }
    }
}

static uint8_t frame_pixel(int x, int y) {
    int row_stride;
    int base;
    int local_y;
    if (y < 16) {
        row_stride = 128;
        base = 0;
        local_y = y;
    } else {
        row_stride = 8;
        base = 2048;
        local_y = y - 16;
    }
    uint8_t packed = frame_gfx[base + local_y * row_stride + x / 2];
    return (x & 1) ? (packed & 0x0F) : (packed >> 4);
}

static void draw_frame_piece(const uint8_t *record, int buffer_slot) {
    uint8_t flags = record[0];
    /* record[1] is the frame-local texture byte; 0x500 is the PS1 page base. */
    int texture_byte = record[1];
    int texture_index = 0x500 + texture_byte + ((flags & 3) << 8);
    int u = (texture_index * 16) & 0xFF;
    int v = texture_index & 0xF0;
    int offset_x = (int)(int8_t)record[2];
    int offset_y = (int)(int8_t)record[3];
    bool flipped = frame_facing != FRAME_FACING_LEFT;
    bool reverse_texture = ((flags & 0x40) != 0) ^ flipped;
    uint8_t *tile_pixels = frame_tile_pixels[buffer_slot];
    for (int i = 0; i < FRAME_TILE_BYTES; i++)
        tile_pixels[i] = 0;

    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int source_x = reverse_texture ? 15 - x : x;
            uint8_t index = frame_pixel(u + source_x, v + y);
            int destination = y * 8 + x / 2;
            if (x & 1)
                tile_pixels[destination] |= index;
            else
                tile_pixels[destination] |= index << 4;
        }
    }

    surface_t tile = surface_make(tile_pixels, FMT_CI4, 16, 16, 8);
    rdpq_texparms_t parms = {.palette = 0};
    /* RDP texture loads read RDRAM through the physical address. */
    data_cache_hit_writeback(tile_pixels, FRAME_TILE_BYTES);
    rdpq_tex_upload_sub(TILE0, &tile, &parms, 0, 0, 16, 16);
    if (flipped)
        offset_x = -offset_x - 16;
    rdpq_texture_rectangle(TILE0,
                           FRAME_ORIGIN_X + offset_x,
                           FRAME_ORIGIN_Y + offset_y,
                           FRAME_ORIGIN_X + offset_x + 16,
                           FRAME_ORIGIN_Y + offset_y + 16,
                           0, 0);
}

static int overlay_palette_record(void) {
    /*
     * The runtime copies source record 1 to CLUT 0x7843 and source record 2
     * to CLUT 0x7844. Extend that verified source-bank relationship across
     * the requested debug sweep, wrapping only within the available 77 records.
     */
    int record = (int)overlay_clut - 0x7842;
    if (record < 0)
        record += PALETTE_COUNT;
    return record % PALETTE_COUNT;
}

static void draw_base_frame(void) {
    upload_palette(base_palette);
    for (int i = 0; i < BASE_PIECE_COUNT; i++) {
        draw_frame_piece(base_pieces + i * FRAME_PIECE_BYTES, i);
    }
}

static void draw_overlay_frame(void) {
    upload_palette(clut_rgba5551 + overlay_palette_record() * 16);
    for (int i = 0; i < FRAME_PIECE_COUNT; i++) {
        draw_frame_piece(frame_pieces + i * FRAME_PIECE_BYTES,
                         BASE_PIECE_COUNT + i);
    }
}

static void draw_composite_frame(void) {
    /* Wait before reusing tile sources from the previous displayed frame. */
    rspq_wait();
    draw_base_frame();
    draw_overlay_frame();
}

static void process_input(void) {
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
    if (pressed.start) {
        show_frame = !show_frame;
        scroll_y = 0;
    }
    if (show_frame) {
        if (pressed.l && overlay_clut > OVERLAY_CLUT_FIRST)
            overlay_clut--;
        if (pressed.r && overlay_clut < OVERLAY_CLUT_LAST)
            overlay_clut++;
        return;
    }
    if (pressed.a) {
        selected_atlas = (selected_atlas + 1) % ATLAS_COUNT;
        scroll_y = 0;
    }
    if (pressed.b) {
        selected_atlas = (selected_atlas + ATLAS_COUNT - 1) % ATLAS_COUNT;
        scroll_y = 0;
    }
    if (pressed.l && selected_palette > 0) selected_palette--;
    if (pressed.r && selected_palette + 1 < PALETTE_COUNT) selected_palette++;
    if (pressed.d_up && scroll_y >= TILE_H) scroll_y -= TILE_H;
    if (pressed.d_down) {
        int max_scroll = max_scroll_y(&atlases[selected_atlas]);
        if (scroll_y + TILE_H <= max_scroll) scroll_y += TILE_H;
        else if (scroll_y < max_scroll) scroll_y = max_scroll;
    }
}

static void draw_interface(void) {
    if (show_frame) {
        int palette_record = overlay_palette_record();
        rdpq_text_printf(NULL, 1, 8, 8, "MMX4 NORMAL X FRAME RECONSTRUCTION");
        rdpq_text_printf(NULL, 1, 8, 20,
                         "FRAME 0  BASE 7 + OVERLAY 10");
        rdpq_text_printf(NULL, 1, 8, 32,
                         "CLUT 0x%04X  PALREC %02d  STP0=%d",
                         overlay_clut, palette_record,
                         clut_stp[palette_record * 16]);
        rdpq_text_printf(NULL, 1, 8, 220,
                         "START atlas  L/R CLUT 7840-784F");
        return;
    }
    atlas_t *atlas = &atlases[selected_atlas];
    rdpq_text_printf(NULL, 1, 8, 8, "MMX4 CI4 ATLAS DEBUG");
    rdpq_text_printf(NULL, 1, 8, 20, "%s", atlas->name);
    rdpq_text_printf(NULL, 1, 8, 32,
                     "PAL %02d/76 STP0=%d SCROLL Y=%03d/%03d",
                     selected_palette, clut_stp[selected_palette * 16],
                     scroll_y, max_scroll_y(atlas));
    rdpq_text_printf(NULL, 1, 8, 220,
                     "START frame  A/B atlas  L/R palette  D-PAD scroll");
}

int main(void) {
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2,
                 GAMMA_NONE, FILTERS_RESAMPLE);
    rdpq_init();
    joypad_init();
    dfs_init(DFS_DEFAULT_LOCATION);
    rdpq_text_register_font(1, rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));
    load_assets();

    while (true) {
        joypad_poll();
        process_input();
        surface_t *display = display_get();
        rdpq_attach(display, NULL);
        rdpq_clear(RGBA32(8, 10, 18, 255));
        rdpq_set_mode_standard();
        rdpq_mode_alphacompare(1);
        if (show_frame) {
            draw_composite_frame();
        } else {
            draw_atlas();
        }
        draw_interface();
        rdpq_detach_show();
    }
    return 0;
}
