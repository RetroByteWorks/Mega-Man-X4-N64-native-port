#include "stage_rectangle_merger.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

static stage_rectangle_merge_tile_t tile_at(
    int screen_x, int screen_y, uint16_t source_u, uint16_t source_v)
{
    return (stage_rectangle_merge_tile_t){
        .screen_x = screen_x,
        .screen_y = screen_y,
        .source_u = source_u,
        .source_v = source_v,
        .page = 2,
        .palette_bank = 5,
        .layer = 1,
        .priority = 3,
        .ordering_lane = 4,
        .render_phase = 0,
        .semitransparent = 0,
        .resident_region_serial = 7,
        .resident_tmem_pitch = 32,
    };
}

static void assert_rejected(
    stage_rectangle_merge_pending_t *pending,
    const stage_rectangle_merge_tile_t *tile)
{
    assert(!stage_rectangle_merge_try_append(pending, tile));
}

/* Reference the pre-change two-call behavior independently so the optimized
 * operation is checked for both acceptance and emitted-stream equivalence. */
static bool reference_try_append(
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
        tile->semitransparent != pending->semitransparent ||
        tile->screen_x != pending->screen_x + pending->width ||
        tile->screen_y != pending->screen_y ||
        tile->source_u != pending->source_u + pending->width ||
        tile->source_v != pending->source_v) {
        return false;
    }
    pending->width = (uint16_t)(pending->width + 16u);
    return true;
}

static void assert_pending_equal(
    const stage_rectangle_merge_pending_t *left,
    const stage_rectangle_merge_pending_t *right)
{
    assert(left->valid == right->valid);
    assert(left->screen_x == right->screen_x);
    assert(left->screen_y == right->screen_y);
    assert(left->source_u == right->source_u);
    assert(left->source_v == right->source_v);
    assert(left->width == right->width);
    assert(left->page == right->page);
    assert(left->palette_bank == right->palette_bank);
    assert(left->layer == right->layer);
    assert(left->priority == right->priority);
    assert(left->ordering_lane == right->ordering_lane);
    assert(left->render_phase == right->render_phase);
    assert(left->semitransparent == right->semitransparent);
    assert(left->resident_region_serial == right->resident_region_serial);
    assert(left->resident_tmem_pitch == right->resident_tmem_pitch);
}

static void test_horizontal_continuity_and_expansion(void)
{
    const stage_rectangle_merge_tile_t source[] = {
        tile_at(16, -8, 32, 48),
        tile_at(32, -8, 48, 48),
        tile_at(48, -8, 64, 48),
    };
    stage_rectangle_merge_pending_t pending;
    stage_rectangle_merge_reset(&pending);
    stage_rectangle_merge_begin(&pending, &source[0]);
    assert(pending.valid);
    assert(pending.width == 16);
    assert(stage_rectangle_merge_try_append(&pending, &source[1]));
    assert(stage_rectangle_merge_try_append(&pending, &source[2]));
    assert(pending.screen_x == 16);
    assert(pending.screen_y == -8);
    assert(pending.source_u == 32);
    assert(pending.source_v == 48);
    assert(pending.width == 48);

    /* Expanding the emitted rectangle must reproduce the original ordered
     * tile stream, including source coordinates and render state. */
    for (unsigned i = 0; i < 3; i++) {
        stage_rectangle_merge_tile_t expanded = source[0];
        expanded.screen_x = pending.screen_x + (int)i * 16;
        expanded.screen_y = pending.screen_y;
        expanded.source_u = pending.source_u + (uint16_t)i * 16u;
        expanded.source_v = pending.source_v;
        expanded.resident_region_serial = pending.resident_region_serial;
        expanded.resident_tmem_pitch = pending.resident_tmem_pitch;
        assert(expanded.screen_x == source[i].screen_x);
        assert(expanded.screen_y == source[i].screen_y);
        assert(expanded.source_u == source[i].source_u);
        assert(expanded.source_v == source[i].source_v);
        assert(expanded.page == source[i].page);
        assert(expanded.palette_bank == source[i].palette_bank);
        assert(expanded.layer == source[i].layer);
        assert(expanded.priority == source[i].priority);
        assert(expanded.ordering_lane == source[i].ordering_lane);
        assert(expanded.render_phase == source[i].render_phase);
        assert(expanded.semitransparent == source[i].semitransparent);
        assert(expanded.resident_region_serial == source[i].resident_region_serial);
        assert(expanded.resident_tmem_pitch == source[i].resident_tmem_pitch);
    }
}

static void test_rejection_boundaries(void)
{
    stage_rectangle_merge_pending_t pending;
    stage_rectangle_merge_tile_t candidate = tile_at(16, 0, 16, 0);

    stage_rectangle_merge_reset(&pending);
    assert_rejected(&pending, &candidate);
    const stage_rectangle_merge_tile_t first = tile_at(0, 0, 0, 0);
    stage_rectangle_merge_begin(&pending, &first);

    candidate = tile_at(17, 0, 16, 0);
    assert_rejected(&pending, &candidate); /* screen-space gap */
    candidate = tile_at(16, 1, 16, 0);
    assert_rejected(&pending, &candidate); /* vertical adjacency */
    candidate = tile_at(16, 0, 17, 0);
    assert_rejected(&pending, &candidate); /* source U discontinuity */
    candidate = tile_at(16, 0, 16, 1);
    assert_rejected(&pending, &candidate); /* source V discontinuity */

    candidate = tile_at(16, 0, 16, 0);
    candidate.page++;
    assert_rejected(&pending, &candidate);
    candidate.page--;
    candidate.palette_bank++;
    assert_rejected(&pending, &candidate);
    candidate.palette_bank--;
    candidate.layer++;
    assert_rejected(&pending, &candidate); /* layer transform/parallax */
    candidate.layer--;
    candidate.priority++;
    assert_rejected(&pending, &candidate);
    candidate.priority--;
    candidate.ordering_lane++;
    assert_rejected(&pending, &candidate); /* original submission order */
    candidate.ordering_lane--;
    candidate.render_phase = 1;
    assert_rejected(&pending, &candidate); /* player phase transition */
    candidate.render_phase = 0;
    candidate.semitransparent = 1;
    assert_rejected(&pending, &candidate); /* blend/transparency state */
    candidate.semitransparent = 0;
    candidate.resident_region_serial++;
    assert_rejected(&pending, &candidate);
    candidate.resident_region_serial--;
    candidate.resident_tmem_pitch += 16;
    assert_rejected(&pending, &candidate);

    /* Viewport clipping is left to libdragon: an unclipped negative origin is
     * still mergeable when the exact screen/source continuity is preserved. */
    stage_rectangle_merge_reset(&pending);
    const stage_rectangle_merge_tile_t clipped_first =
        tile_at(-16, 12, 0, 16);
    stage_rectangle_merge_begin(&pending, &clipped_first);
    candidate = tile_at(0, 12, 16, 16);
    assert(stage_rectangle_merge_try_append(&pending, &candidate));

    /* A submission gap caused by an override, dynamic tile, or any other
     * skipped candidate is represented by a non-contiguous next tile and must
     * remain an individual rectangle. */
    candidate = tile_at(32, 12, 32, 16);
    assert_rejected(&pending, &candidate);
}

static void test_prechange_stream_equivalence(void)
{
    const stage_rectangle_merge_tile_t stream[] = {
        tile_at(0, 0, 0, 0),
        tile_at(16, 0, 16, 0),
        tile_at(32, 0, 32, 0),
        tile_at(64, 0, 64, 0),
        tile_at(80, 0, 80, 0),
        tile_at(96, 0, 96, 0),
        tile_at(112, 0, 112, 0),
    };
    stage_rectangle_merge_tile_t changed = stream[5];
    changed.palette_bank++;

    stage_rectangle_merge_tile_t full_stream[sizeof(stream) / sizeof(stream[0])];
    for (unsigned i = 0; i < sizeof(stream) / sizeof(stream[0]); i++) {
        full_stream[i] = stream[i];
    }
    full_stream[5] = changed;

    stage_rectangle_merge_pending_t old_pending;
    stage_rectangle_merge_pending_t new_pending;
    stage_rectangle_merge_reset(&old_pending);
    stage_rectangle_merge_reset(&new_pending);
    stage_rectangle_merge_begin(&old_pending, &full_stream[0]);
    stage_rectangle_merge_begin(&new_pending, &full_stream[0]);

    stage_rectangle_merge_pending_t old_emitted[8];
    stage_rectangle_merge_pending_t new_emitted[8];
    unsigned old_count = 0;
    unsigned new_count = 0;
    for (unsigned i = 1; i < sizeof(full_stream) / sizeof(full_stream[0]); i++) {
        bool old_appended = reference_try_append(&old_pending, &full_stream[i]);
        bool new_appended = stage_rectangle_merge_try_append(
            &new_pending, &full_stream[i]);
        assert(old_appended == new_appended);
        if (!old_appended) {
            old_emitted[old_count++] = old_pending;
            stage_rectangle_merge_begin(&old_pending, &full_stream[i]);
        }
        if (!new_appended) {
            new_emitted[new_count++] = new_pending;
            stage_rectangle_merge_begin(&new_pending, &full_stream[i]);
        }
        assert_pending_equal(&old_pending, &new_pending);
    }
    old_emitted[old_count++] = old_pending;
    new_emitted[new_count++] = new_pending;
    assert(old_count == new_count);
    for (unsigned i = 0; i < old_count; i++) {
        assert_pending_equal(&old_emitted[i], &new_emitted[i]);
    }
}

int main(void)
{
    test_horizontal_continuity_and_expansion();
    test_rejection_boundaries();
    test_prechange_stream_equivalence();
    return 0;
}
