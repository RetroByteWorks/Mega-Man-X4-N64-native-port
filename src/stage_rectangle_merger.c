#include "stage_rectangle_merger.h"

#include <string.h>

void stage_rectangle_merge_reset(
    stage_rectangle_merge_pending_t *pending)
{
    if (pending) {
        memset(pending, 0, sizeof(*pending));
    }
}

bool stage_rectangle_merge_try_append(
    stage_rectangle_merge_pending_t *pending,
    const stage_rectangle_merge_tile_t *tile)
{
    if (!pending || !pending->valid || !tile ||
        tile->resident_region_serial != pending->resident_region_serial ||
        tile->resident_tmem_pitch != pending->resident_tmem_pitch ||
        tile->page != pending->page ||
        tile->palette_bank != pending->palette_bank ||
        tile->layer != pending->layer ||
        tile->priority != pending->priority ||
        tile->ordering_lane != pending->ordering_lane ||
        tile->render_phase != pending->render_phase ||
        tile->semitransparent != pending->semitransparent) {
        return false;
    }

    if (tile->screen_x != pending->screen_x + pending->width ||
        tile->screen_y != pending->screen_y ||
        tile->source_u != pending->source_u + pending->width ||
        tile->source_v != pending->source_v) {
        return false;
    }

    pending->width = (uint16_t)(pending->width + 16u);
    return true;
}

void stage_rectangle_merge_begin(
    stage_rectangle_merge_pending_t *pending,
    const stage_rectangle_merge_tile_t *tile)
{
    if (!pending || !tile) {
        return;
    }
    *pending = (stage_rectangle_merge_pending_t){
        .valid = true,
        .screen_x = tile->screen_x,
        .screen_y = tile->screen_y,
        .source_u = tile->source_u,
        .source_v = tile->source_v,
        .width = 16,
        .page = tile->page,
        .palette_bank = tile->palette_bank,
        .layer = tile->layer,
        .priority = tile->priority,
        .ordering_lane = tile->ordering_lane,
        .render_phase = tile->render_phase,
        .semitransparent = tile->semitransparent,
        .resident_region_serial = tile->resident_region_serial,
        .resident_tmem_pitch = tile->resident_tmem_pitch,
    };
}

