#include <libdragon.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

#include "normal_x_ci4_frame0.h"

enum {
    FRAME0_GFX_BYTES = 2176,
    FRAME0_PIECE_BYTES = 4,
    FRAME0_BASE_PIECE_COUNT = 7,
    FRAME0_OVERLAY_PIECE_COUNT = 10,
    FRAME0_PIECE_COUNT = FRAME0_BASE_PIECE_COUNT + FRAME0_OVERLAY_PIECE_COUNT,
    FRAME0_TILE_BYTES = 128,
    FRAME0_PALETTE_BYTES = 16 * sizeof(uint16_t),

    /* The verified descriptor origin is 23 pixels above the player's ground. */
    FRAME0_GROUND_OFFSET_Y = 23,

    /* PS1 CLUT addresses represented by the two uploaded palette records. */
    FRAME0_BASE_CLUT = 0x7800,
    FRAME0_OVERLAY_CLUT = 0x7843,
    FULL_CHARGE_FRAME_COUNT = 7,
    FULL_CHARGE_GROUND_OFFSET_Y = 23,
};

static const int full_charge_frame_ids[FULL_CHARGE_FRAME_COUNT] = {
    85, 86, 88, 89, 90, 91, 92,
};
static const int full_charge_tile_counts[FULL_CHARGE_FRAME_COUNT] = {
    19, 19, 18, 18, 18, 17, 17,
};
static const int full_charge_piece_counts[FULL_CHARGE_FRAME_COUNT] = {
    11, 11, 9, 9, 10, 10, 10,
};

static uint8_t *frame0_gfx;
static uint8_t *frame0_base_pieces;
static uint8_t *frame0_overlay_pieces;
static uint16_t *frame0_base_palette;
static uint16_t *frame0_overlay_palette;
static bool frame0_ready;
static uint8_t *full_charge_gfx[FULL_CHARGE_FRAME_COUNT];
static uint8_t *full_charge_pieces[FULL_CHARGE_FRAME_COUNT];
static uint16_t *full_charge_palette;
static bool full_charge_ready;

/*
 * rdpq texture uploads are deferred. Each descriptor gets a persistent tile
 * source so a later descriptor cannot overwrite an earlier queued upload.
 */
static uint8_t frame0_tile_pixels[FRAME0_PIECE_COUNT][FRAME0_TILE_BYTES]
    __attribute__((aligned(8)));

static void *load_asset(const char *path, int expected_size)
{
    int size = 0;
    void *asset = asset_load(path, &size);
    if (!asset || size != expected_size) {
        debugf("Normal X CI4: invalid %s (%d, expected %d)\n",
               path, size, expected_size);
        return NULL;
    }
    return asset;
}

bool normal_x_ci4_frame0_init(void)
{
    frame0_gfx = load_asset("rom:/normal_x_ci4/frame0_gfx.ci4",
                            FRAME0_GFX_BYTES);
    frame0_base_pieces = load_asset("rom:/normal_x_ci4/frame0_base_pieces.bin",
                                    FRAME0_BASE_PIECE_COUNT * FRAME0_PIECE_BYTES);
    frame0_overlay_pieces = load_asset("rom:/normal_x_ci4/frame0_pieces.bin",
                                       FRAME0_OVERLAY_PIECE_COUNT * FRAME0_PIECE_BYTES);
    frame0_base_palette = load_asset(
        "rom:/normal_x_ci4/frame0_base_palette_rgba5551.bin",
        FRAME0_PALETTE_BYTES);
    frame0_overlay_palette = load_asset(
        "rom:/normal_x_ci4/frame0_palette_rgba5551.bin",
        FRAME0_PALETTE_BYTES);

    frame0_ready = frame0_gfx && frame0_base_pieces && frame0_overlay_pieces &&
                   frame0_base_palette && frame0_overlay_palette;

    full_charge_palette = load_asset(
        "rom:/normal_x_ci4_full_charge/full_charge_palette_rgba5551.bin",
        FRAME0_PALETTE_BYTES);
    full_charge_ready = full_charge_palette != NULL;
    for (int i = 0; i < FULL_CHARGE_FRAME_COUNT; i++) {
        char gfx_path[96];
        char pieces_path[96];
        int frame_id = full_charge_frame_ids[i];
        snprintf(gfx_path, sizeof(gfx_path),
                 "rom:/normal_x_ci4_full_charge/frame_%03d_gfx.ci4",
                 frame_id);
        snprintf(pieces_path, sizeof(pieces_path),
                 "rom:/normal_x_ci4_full_charge/frame_%03d_pieces.bin",
                 frame_id);
        full_charge_gfx[i] = load_asset(
            gfx_path, full_charge_tile_counts[i] * FRAME0_TILE_BYTES);
        full_charge_pieces[i] = load_asset(
            pieces_path, full_charge_piece_counts[i] * FRAME0_PIECE_BYTES);
        if (!full_charge_gfx[i] || !full_charge_pieces[i]) {
            full_charge_ready = false;
        }
    }
    return frame0_ready;
}

static uint8_t ci4_pixel(const uint8_t *gfx, int tile_count, int x, int y)
{
    int row_stride;
    int base;
    int local_y;

    if (y < 16) {
        row_stride = 128;
        base = 0;
        local_y = y;
    } else {
        row_stride = (tile_count - 16) * 8;
        base = 2048;
        local_y = y - 16;
    }

    uint8_t packed = gfx[base + local_y * row_stride + x / 2];
    return (x & 1) ? (packed & 0x0F) : (packed >> 4);
}

static uint8_t frame0_pixel(int x, int y)
{
    return ci4_pixel(frame0_gfx, 17, x, y);
}

static void upload_palette(uint16_t *palette)
{
    /* The RDP TLUT API addresses the local uploaded palette at slot zero. */
    rdpq_tex_upload_tlut(palette, 0, 16);
    rdpq_mode_tlut(TLUT_RGBA16);
}

static uint16_t *palette_for_clut(int clut_address)
{
    if (clut_address == FRAME0_BASE_CLUT) {
        return frame0_base_palette;
    }
    if (clut_address == FRAME0_OVERLAY_CLUT) {
        return frame0_overlay_palette;
    }
    return NULL;
}

static void draw_piece(const uint8_t *record, int buffer_slot,
                       int origin_x, int origin_y, bool facing_left)
{
    uint8_t flags = record[0];
    int texture_index = 0x500 + record[1] + ((flags & 3) << 8);
    int source_u = (texture_index * 16) & 0xFF;
    int source_v = texture_index & 0xF0;
    int offset_x = (int)(int8_t)record[2];
    int offset_y = (int)(int8_t)record[3];
    bool flipped = !facing_left;
    bool reverse_texture = ((flags & 0x40) != 0) ^ flipped;
    uint8_t *tile_pixels = frame0_tile_pixels[buffer_slot];

    for (int i = 0; i < FRAME0_TILE_BYTES; i++) {
        tile_pixels[i] = 0;
    }

    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int source_x = reverse_texture ? 15 - x : x;
            uint8_t index = frame0_pixel(source_u + source_x, source_v + y);
            int destination = y * 8 + x / 2;
            if (x & 1) {
                tile_pixels[destination] |= index;
            } else {
                tile_pixels[destination] |= index << 4;
            }
        }
    }

    surface_t tile = surface_make(tile_pixels, FMT_CI4, 16, 16, 8);
    rdpq_texparms_t parms = { .palette = 0 };

    data_cache_hit_writeback(tile_pixels, FRAME0_TILE_BYTES);
    rdpq_tex_upload_sub(TILE0, &tile, &parms, 0, 0, 16, 16);

    if (flipped) {
        offset_x = -offset_x - 16;
    }
    rdpq_texture_rectangle(TILE0,
                           origin_x + offset_x,
                           origin_y + offset_y,
                           origin_x + offset_x + 16,
                           origin_y + offset_y + 16,
                           0, 0);
}

static void draw_full_charge_piece(const uint8_t *gfx, int tile_count,
                                   const uint8_t *record, int buffer_slot,
                                   int origin_x, int origin_y,
                                   bool facing_left)
{
    uint8_t flags = record[0];
    /* record[1] is a frame-local texture byte; 0x500 is the PS1 page base. */
    int texture_index = 0x500 + record[1] + ((flags & 3) << 8);
    int source_u = (texture_index * 16) & 0xFF;
    int source_v = texture_index & 0xF0;
    int offset_x = (int)(int8_t)record[2];
    int offset_y = (int)(int8_t)record[3];
    bool flipped = !facing_left;
    bool reverse_texture = ((flags & 0x40) != 0) ^ flipped;
    uint8_t *tile_pixels = frame0_tile_pixels[buffer_slot];

    for (int i = 0; i < FRAME0_TILE_BYTES; i++) {
        tile_pixels[i] = 0;
    }

    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int source_x = reverse_texture ? 15 - x : x;
            uint8_t index = ci4_pixel(gfx, tile_count,
                                      source_u + source_x, source_v + y);
            int destination = y * 8 + x / 2;
            if (x & 1) {
                tile_pixels[destination] |= index;
            } else {
                tile_pixels[destination] |= index << 4;
            }
        }
    }

    surface_t tile = surface_make(tile_pixels, FMT_CI4, 16, 16, 8);
    rdpq_texparms_t parms = { .palette = 0 };

    data_cache_hit_writeback(tile_pixels, FRAME0_TILE_BYTES);
    rdpq_tex_upload_sub(TILE0, &tile, &parms, 0, 0, 16, 16);

    if (flipped) {
        offset_x = -offset_x - 16;
    }
    rdpq_texture_rectangle(TILE0,
                           origin_x + offset_x,
                           origin_y + offset_y,
                           origin_x + offset_x + 16,
                           origin_y + offset_y + 16,
                           0, 0);
}

static void draw_piece_set(const uint8_t *pieces, int piece_count,
                           int buffer_offset, int origin_x, int origin_y,
                           bool facing_left)
{
    for (int i = 0; i < piece_count; i++) {
        draw_piece(pieces + i * FRAME0_PIECE_BYTES,
                   buffer_offset + i, origin_x, origin_y, facing_left);
    }
}

bool normal_x_ci4_frame0_draw(int player_center_x, int player_ground_y,
                              bool facing_left)
{
    if (!frame0_ready) {
        return false;
    }

    /* Do not refill persistent tile sources while the previous frame uses them. */
    rspq_wait();

    int origin_x = player_center_x;
    int origin_y = player_ground_y - FRAME0_GROUND_OFFSET_Y;

    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);

    /* Base records are the seven-piece CLUT 0x7800 player body. */
    upload_palette(palette_for_clut(FRAME0_BASE_CLUT));
    draw_piece_set(frame0_base_pieces, FRAME0_BASE_PIECE_COUNT, 0,
                   origin_x, origin_y, facing_left);

    /* Overlay records are already packed in verified order 8 -> 5 -> 7 -> 6. */
    upload_palette(palette_for_clut(FRAME0_OVERLAY_CLUT));
    draw_piece_set(frame0_overlay_pieces, FRAME0_OVERLAY_PIECE_COUNT,
                   FRAME0_BASE_PIECE_COUNT, origin_x, origin_y, facing_left);

    /* CI4 changes TLUT state; leave the standard RGBA32 path ready to follow. */
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_NONE);
    rdpq_mode_alphacompare(1);
    return true;
}

bool normal_x_ci4_full_charge_draw(int step, int player_center_x,
                                   int player_ground_y, bool facing_left)
{
    if (!full_charge_ready || step < 0 || step >= FULL_CHARGE_FRAME_COUNT) {
        return false;
    }

    /* Do not refill persistent tile sources while the previous frame uses them. */
    rspq_wait();

    int origin_x = player_center_x;
    int origin_y = player_ground_y - FULL_CHARGE_GROUND_OFFSET_Y;

    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);
    upload_palette(full_charge_palette);

    for (int i = 0; i < full_charge_piece_counts[step]; i++) {
        draw_full_charge_piece(
            full_charge_gfx[step], full_charge_tile_counts[step],
            full_charge_pieces[step] + i * FRAME0_PIECE_BYTES,
            i, origin_x, origin_y, facing_left);
    }

    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_NONE);
    rdpq_mode_alphacompare(1);
    return true;
}
