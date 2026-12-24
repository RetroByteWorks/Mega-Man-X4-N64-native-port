#ifndef MMX4_STAGE_RECTANGLE_MERGER_H
#define MMX4_STAGE_RECTANGLE_MERGER_H

#include <stdbool.h>
#include <stdint.h>

/* One tile as it is about to be emitted by the ordered CI4 stage path. */
typedef struct {
    int screen_x;
    int screen_y;
    uint16_t source_u;
    uint16_t source_v;
    uint8_t page;
    uint8_t palette_bank;
    uint8_t layer;
    uint8_t priority;
    uint8_t ordering_lane;
    uint8_t render_phase;
    uint8_t semitransparent;
    uint32_t resident_region_serial;
    uint16_t resident_tmem_pitch;
} stage_rectangle_merge_tile_t;

/* The accumulator represents one horizontal 1:1 rectangle.  It deliberately
 * carries no tile array, cache, allocator-owned storage, or traversal state. */
typedef struct {
    bool valid;
    int screen_x;
    int screen_y;
    uint16_t source_u;
    uint16_t source_v;
    uint16_t width;
    uint8_t page;
    uint8_t palette_bank;
    uint8_t layer;
    uint8_t priority;
    uint8_t ordering_lane;
    uint8_t render_phase;
    uint8_t semitransparent;
    uint32_t resident_region_serial;
    uint16_t resident_tmem_pitch;
} stage_rectangle_merge_pending_t;

void stage_rectangle_merge_reset(
    stage_rectangle_merge_pending_t *pending);

bool stage_rectangle_merge_try_append(
    stage_rectangle_merge_pending_t *pending,
    const stage_rectangle_merge_tile_t *tile);

void stage_rectangle_merge_begin(
    stage_rectangle_merge_pending_t *pending,
    const stage_rectangle_merge_tile_t *tile);

#endif
