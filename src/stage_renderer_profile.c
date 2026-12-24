#include "stage_renderer_profile.h"

#include <string.h>

void stage_renderer_profile_reset(stage_renderer_profile_accumulator_t *profile)
{
    if (profile) {
        memset(profile, 0, sizeof(*profile));
    }
}

void stage_renderer_profile_accumulate(
    stage_renderer_profile_accumulator_t *profile,
    const stage_renderer_profile_frame_t *frame,
    uint32_t framebuffer_acquisition_us,
    uint32_t frame_processing_us)
{
    if (!profile || !frame) {
        return;
    }

    uint64_t measured_us = (uint64_t)frame->stage_prepare_us +
        framebuffer_acquisition_us;
    uint32_t remaining_cpu_us = frame_processing_us > measured_us
        ? (uint32_t)(frame_processing_us - measured_us) : 0u;

    profile->frame_count++;
    profile->frame_processing_us += frame_processing_us;
    profile->framebuffer_acquisition_us += framebuffer_acquisition_us;
    profile->remaining_cpu_us += remaining_cpu_us;
    profile->stage_prepare_us += frame->stage_prepare_us;
    profile->candidate_rebuilds += frame->candidate_rebuilds;
    profile->candidate_count += frame->candidate_count;
    profile->candidate_rebuild_us += frame->candidate_rebuild_us;
    profile->static_us += frame->static_us;
    profile->dynamic_us += frame->dynamic_us;
    profile->static_visible_tiles += frame->static_visible_tiles;
    profile->dynamic_visible_tiles += frame->dynamic_visible_tiles;
    profile->static_texture_uploads += frame->static_texture_uploads;
    profile->static_texture_upload_bytes += frame->static_texture_upload_bytes;
    profile->dynamic_texture_uploads += frame->dynamic_texture_uploads;
    profile->static_tlut_uploads += frame->static_tlut_uploads;
    profile->dynamic_tlut_uploads += frame->dynamic_tlut_uploads;
    profile->static_rectangles += frame->static_rectangles;
    profile->static_logical_texture_uploads +=
        frame->static_logical_texture_uploads;
    profile->static_logical_texture_upload_bytes +=
        frame->static_logical_texture_upload_bytes;
    profile->static_logical_tlut_uploads += frame->static_logical_tlut_uploads;
    profile->static_logical_rectangles += frame->static_logical_rectangles;
    profile->static_logical_texture_residency_hits +=
        frame->static_logical_texture_residency_hits;
    profile->static_logical_texture_source_changes +=
        frame->static_logical_texture_source_changes;
    profile->static_region_planner_invocations +=
        frame->static_region_planner_invocations;
    profile->static_region_lookahead_entries +=
        frame->static_region_lookahead_entries;
    profile->static_region_lookahead_clipping_calls +=
        frame->static_region_lookahead_clipping_calls;
    profile->static_traversal_prepare_us +=
        frame->static_traversal_prepare_us;
    profile->static_region_lookahead_us += frame->static_region_lookahead_us;
    profile->static_region_compatibility_us +=
        frame->static_region_compatibility_us;
    profile->static_texture_submission_us +=
        frame->static_texture_submission_us;
    profile->static_palette_submission_us +=
        frame->static_palette_submission_us;
    profile->static_rectangle_submission_us +=
        frame->static_rectangle_submission_us;
    profile->dynamic_rectangles += frame->dynamic_rectangles;
    profile->static_texture_residency_hits +=
        frame->static_texture_residency_hits;
    profile->dynamic_texture_residency_hits +=
        frame->dynamic_texture_residency_hits;
    profile->static_texture_source_changes +=
        frame->static_texture_source_changes;
    profile->dynamic_texture_source_changes +=
        frame->dynamic_texture_source_changes;
    profile->palette_cache_hits += frame->palette_cache_hits;
    profile->palette_cache_misses += frame->palette_cache_misses;
    profile->palette_rebindings += frame->palette_rebindings;
    profile->palette_fallback_uploads += frame->palette_fallback_uploads;
    profile->sync_wait_us += frame->sync_wait_us;
    profile->sync_wait_count += frame->sync_wait_count;

    if (frame_processing_us > profile->max_frame_processing_us) {
        profile->max_frame_processing_us = frame_processing_us;
    }
    if (framebuffer_acquisition_us > profile->max_framebuffer_acquisition_us) {
        profile->max_framebuffer_acquisition_us = framebuffer_acquisition_us;
    }
    if (remaining_cpu_us > profile->max_remaining_cpu_us) {
        profile->max_remaining_cpu_us = remaining_cpu_us;
    }
    if (frame->stage_prepare_us > profile->max_stage_prepare_us) {
        profile->max_stage_prepare_us = frame->stage_prepare_us;
    }
    if (frame->candidate_rebuilds != 0) {
        profile->frames_with_candidate_rebuilds++;
    }
}
