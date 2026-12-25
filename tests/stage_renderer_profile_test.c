#include <assert.h>
#include <stdint.h>

#include "stage_renderer_profile.h"

static void test_aggregation_and_maxima(void)
{
    stage_renderer_profile_accumulator_t profile;
    stage_renderer_profile_frame_t first = {
        .stage_prepare_us = 120,
        .candidate_rebuilds = 1,
        .candidate_count = 42,
        .candidate_rebuild_us = 7,
        .static_us = 80,
        .dynamic_us = 10,
        .static_visible_tiles = 12,
        .dynamic_visible_tiles = 2,
        .static_texture_uploads = 9,
        .dynamic_texture_uploads = 1,
        .static_tlut_uploads = 3,
        .dynamic_tlut_uploads = 2,
        .static_rectangles = 12,
        .static_logical_texture_uploads = 9,
        .static_logical_tlut_uploads = 3,
        .static_logical_rectangles = 12,
        .static_logical_texture_residency_hits = 4,
        .static_logical_texture_source_changes = 8,
        .dynamic_rectangles = 2,
        .static_texture_residency_hits = 4,
        .dynamic_texture_residency_hits = 1,
        .static_texture_source_changes = 8,
        .dynamic_texture_source_changes = 1,
        .palette_cache_hits = 5,
        .palette_cache_misses = 2,
        .palette_rebindings = 3,
        .palette_fallback_uploads = 1,
        .sync_wait_us = 0,
        .sync_wait_count = 0,
    };
    stage_renderer_profile_frame_t second = {
        .stage_prepare_us = 200,
        .candidate_count = 10,
        .static_us = 150,
        .dynamic_us = 20,
        .static_tlut_uploads = 4,
        .dynamic_tlut_uploads = 3,
    };

    stage_renderer_profile_reset(&profile);
    stage_renderer_profile_accumulate(&profile, &first, 30, 200);
    stage_renderer_profile_accumulate(&profile, &second, 50, 400);

    assert(profile.frame_count == 2);
    assert(profile.frame_processing_us == 600);
    assert(profile.framebuffer_acquisition_us == 80);
    assert(profile.remaining_cpu_us == 200);
    assert(profile.stage_prepare_us == 320);
    assert(profile.max_frame_processing_us == 400);
    assert(profile.max_framebuffer_acquisition_us == 50);
    assert(profile.max_remaining_cpu_us == 150);
    assert(profile.max_stage_prepare_us == 200);
    assert(profile.candidate_rebuilds == 1);
    assert(profile.candidate_count == 52);
    assert(profile.candidate_rebuild_us == 7);
    assert(profile.static_us == 230);
    assert(profile.dynamic_us == 30);
    assert(profile.static_tlut_uploads == 7);
    assert(profile.dynamic_tlut_uploads == 5);
    assert(profile.static_logical_texture_uploads == 9);
    assert(profile.static_logical_tlut_uploads == 3);
    assert(profile.static_logical_rectangles == 12);
    assert(profile.static_logical_texture_residency_hits == 4);
    assert(profile.static_logical_texture_source_changes == 8);
    assert(profile.frames_with_candidate_rebuilds == 1);
    assert(profile.static_texture_residency_hits == 4);
    assert(profile.dynamic_texture_residency_hits == 1);
    assert(profile.palette_cache_hits == 5);
    assert(profile.palette_cache_misses == 2);
    assert(profile.palette_rebindings == 3);
    assert(profile.palette_fallback_uploads == 1);
}

static void test_remaining_time_clamps_without_double_counting(void)
{
    stage_renderer_profile_accumulator_t profile;
    stage_renderer_profile_frame_t frame = { .stage_prepare_us = 100 };

    stage_renderer_profile_reset(&profile);
    stage_renderer_profile_accumulate(&profile, &frame, 60, 120);
    stage_renderer_profile_accumulate(&profile, &frame, 60, 140);

    assert(profile.remaining_cpu_us == 0);
    assert(profile.max_remaining_cpu_us == 0);
}

static void test_reset(void)
{
    stage_renderer_profile_accumulator_t profile = {
        .frame_count = 4,
        .max_stage_prepare_us = 99,
        .dynamic_tlut_uploads = 8,
    };

    stage_renderer_profile_reset(&profile);
    assert(profile.frame_count == 0);
    assert(profile.max_stage_prepare_us == 0);
    assert(profile.dynamic_tlut_uploads == 0);
}

int main(void)
{
    test_aggregation_and_maxima();
    test_remaining_time_clamps_without_double_counting();
    test_reset();
    return 0;
}
