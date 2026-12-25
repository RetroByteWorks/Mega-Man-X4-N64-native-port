#include "stage_searchlight.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

extern unsigned host_rdpq_mode_push_count;
extern unsigned host_rdpq_mode_pop_count;
extern unsigned host_rdpq_mode_stack_depth;
extern unsigned host_rdpq_triangle_count;

static void reset_host_render_trace(void)
{
    host_rdpq_mode_push_count = 0;
    host_rdpq_mode_pop_count = 0;
    host_rdpq_mode_stack_depth = 0;
    host_rdpq_triangle_count = 0;
}

static void test_initial_activation_and_transforms(void)
{
    stage_searchlight_t searchlight;

    stage_searchlight_init(&searchlight);
    assert(searchlight.initialized);
    assert(searchlight.beams[2].active);
    assert(searchlight.beams[3].active);
    assert(searchlight.beams[7].active);

    stage_searchlight_set_camera(&searchlight, 41, 257);
    assert(searchlight.render_camera_x[0] == 41);
    assert(searchlight.render_camera_x[2] == 21);
    assert(searchlight.render_camera_y[0] == 257);
    assert(searchlight.render_camera_y[2] == 257);
}

static void test_simulation_advances_once_and_draw_is_read_only(void)
{
    stage_searchlight_t searchlight;
    int32_t before;

    stage_searchlight_init(&searchlight);
    searchlight.beams[3].active = 1;
    searchlight.beams[3].top_x_fp = 0;
    searchlight.beams[3].velocity_fp = 0x10000;
    searchlight.beams[3].base_speed_fp = 0x10000;
    searchlight.beams[3].acceleration_fp = 0;
    searchlight.beams[3].movement_state = 0;
    searchlight.beams[3].direction = 0;
    searchlight.beams[3].pause_timer = 0;

    before = searchlight.beams[3].top_x_fp;
    stage_searchlight_simulation_tick(&searchlight, 40, 256);
    assert(searchlight.beams[3].top_x_fp == before + 0x10000);

    before = searchlight.beams[3].top_x_fp;
    stage_searchlight_draw_lane(
        &searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_9);
    assert(searchlight.beams[3].top_x_fp == before);
}

static void assert_lane_draw(uint32_t active_index,
                             stage_searchlight_ordering_lane_t lane,
                             unsigned expected_triangles)
{
    static const int16_t camera_x[] = {
        1072, 2457, 0, 488, 1476, 2186, 3422, 256, 1472, 2270, 3392,
    };
    stage_searchlight_t searchlight;

    stage_searchlight_init(&searchlight);
    stage_searchlight_set_camera(&searchlight, camera_x[active_index], 255);
    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        searchlight.beams[index].active = index == active_index;
    }

    reset_host_render_trace();
    stage_searchlight_draw_lane(&searchlight, lane);
    assert(host_rdpq_mode_push_count == 1);
    assert(host_rdpq_mode_pop_count == 1);
    assert(host_rdpq_mode_stack_depth == 0);
    assert(host_rdpq_triangle_count == expected_triangles);
}

static void test_draw_lanes_are_disjoint_and_scoped(void)
{
    stage_searchlight_t searchlight;
    static const int16_t camera_x[] = {
        1072, 2457, 0, 488, 1476, 2186, 3422, 256, 1472, 2270, 3392,
    };

    stage_searchlight_init(&searchlight);

    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        stage_searchlight_set_camera(&searchlight, camera_x[index], 255);
        for (uint32_t other = 0; other < STAGE_SEARCHLIGHT_COUNT; other++) {
            searchlight.beams[other].active = other == index;
        }

        reset_host_render_trace();
        stage_searchlight_draw_lane(
            &searchlight,
            index < 2u ? STAGE_SEARCHLIGHT_ORDERING_SLOT_3
                       : (index < 7u ? STAGE_SEARCHLIGHT_ORDERING_SLOT_9
                                     : STAGE_SEARCHLIGHT_ORDERING_SLOT_10));
        assert(host_rdpq_mode_push_count == 1);
        assert(host_rdpq_mode_pop_count == 1);
        assert(host_rdpq_mode_stack_depth == 0);
        assert(host_rdpq_triangle_count == 2u);
    }

    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        stage_searchlight_set_camera(&searchlight, camera_x[index], 255);
        searchlight.beams[index].active = 1;
    }
    reset_host_render_trace();
    stage_searchlight_draw_lane(
        &searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_10);
    stage_searchlight_draw_lane(
        &searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_9);
    stage_searchlight_draw_lane(
        &searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_3);
    /* Visibility is camera-dependent; the three scoped calls are the
     * exactly-once lane submission contract, while the single-record checks
     * above prove the record partition and triangle count. */
    assert(host_rdpq_mode_push_count == 3);
    assert(host_rdpq_mode_pop_count == 3);
    assert(host_rdpq_mode_stack_depth == 0);
}

static void test_empty_lane_is_a_scoped_noop(void)
{
    stage_searchlight_t searchlight;

    stage_searchlight_init(&searchlight);
    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        searchlight.beams[index].active = index < 2u;
    }
    reset_host_render_trace();
    stage_searchlight_draw_lane(
        &searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_9);
    assert(host_rdpq_triangle_count == 0);
    assert(host_rdpq_mode_push_count == 1);
    assert(host_rdpq_mode_pop_count == 1);
    assert(host_rdpq_mode_stack_depth == 0);
}

static void test_pause_and_reversal_state(void)
{
    stage_searchlight_t searchlight;
    stage_searchlight_beam_state_t *beam;

    stage_searchlight_init(&searchlight);
    beam = &searchlight.beams[3];
    beam->active = 1;
    beam->top_x_fp = (0x30) << 16;
    beam->velocity_fp = 0x10000;
    beam->base_speed_fp = 0x10000;
    beam->acceleration_fp = 0;
    beam->movement_state = 1;
    beam->direction = 0;
    beam->pause_timer = 0;

    stage_searchlight_simulation_tick(&searchlight, 40, 256);
    assert((beam->top_x_fp >> 16) == 0x30);
    assert(beam->movement_state == 2);
    assert(beam->velocity_fp == 0);
    assert(beam->direction == 1);
    assert(beam->pause_timer <= 7);

    if (beam->pause_timer != 0) {
        int32_t paused_position = beam->top_x_fp;
        uint8_t paused_timer = beam->pause_timer;
        stage_searchlight_simulation_tick(&searchlight, 40, 256);
        assert(beam->top_x_fp == paused_position);
        assert(beam->pause_timer == (uint8_t)(paused_timer - 1));
    }
}

static void test_camera_history_updates_only_on_simulation_ticks(void)
{
    stage_searchlight_t searchlight;

    stage_searchlight_init(&searchlight);
    assert(searchlight.simulation_camera_x[2] == 20);
    assert(searchlight.previous_simulation_camera_x[2] == 20);
    stage_searchlight_set_camera(&searchlight, 100, 300);
    assert(searchlight.simulation_camera_x[2] == 20);
    stage_searchlight_simulation_tick(&searchlight, 100, 300);
    assert(searchlight.previous_simulation_camera_x[2] == 20);
    assert(searchlight.simulation_camera_x[2] == 50);
    assert(searchlight.simulation_camera_y[2] == 300);
}

int main(void)
{
    test_initial_activation_and_transforms();
    test_simulation_advances_once_and_draw_is_read_only();
    test_pause_and_reversal_state();
    test_camera_history_updates_only_on_simulation_ticks();
    assert_lane_draw(0, STAGE_SEARCHLIGHT_ORDERING_SLOT_3, 2);
    assert_lane_draw(2, STAGE_SEARCHLIGHT_ORDERING_SLOT_9, 2);
    assert_lane_draw(7, STAGE_SEARCHLIGHT_ORDERING_SLOT_10, 2);
    assert_lane_draw(0, STAGE_SEARCHLIGHT_ORDERING_SLOT_9, 0);
    assert_lane_draw(2, STAGE_SEARCHLIGHT_ORDERING_SLOT_10, 0);
    test_draw_lanes_are_disjoint_and_scoped();
    test_empty_lane_is_a_scoped_noop();
    return 0;
}
