#ifndef MMX4_STAGE_RENDERER_PROFILE_H
#define MMX4_STAGE_RENDERER_PROFILE_H

#include <stdint.h>

/* One completed display frame assembled from the pre- and post-player stage
 * phases.  These are CPU-side counters; they do not represent RDP command
 * words or RDP execution time. */
typedef struct {
    uint32_t stage_prepare_us;
    uint32_t candidate_rebuilds;
    uint32_t candidate_count;
    uint32_t candidate_rebuild_us;
    uint32_t static_us;
    uint32_t dynamic_us;
    uint32_t static_visible_tiles;
    uint32_t dynamic_visible_tiles;
    uint32_t static_texture_uploads;
    uint32_t static_texture_upload_bytes;
    uint32_t dynamic_texture_uploads;
    uint32_t static_tlut_uploads;
    uint32_t dynamic_tlut_uploads;
    uint32_t static_rectangles;
    uint32_t static_logical_texture_uploads;
    uint32_t static_logical_texture_upload_bytes;
    uint32_t static_logical_tlut_uploads;
    uint32_t static_logical_rectangles;
    uint32_t static_logical_texture_residency_hits;
    uint32_t static_logical_texture_source_changes;
    uint32_t static_region_planner_invocations;
    uint32_t static_region_lookahead_entries;
    uint32_t static_region_lookahead_clipping_calls;
    /* Aggregate CPU timings. Submission timings include time spent inside
     * libdragon queue/upload calls and may include queue backpressure; they do
     * not measure RDP execution. */
    uint32_t static_traversal_prepare_us;
    uint32_t static_region_lookahead_us;
    uint32_t static_region_compatibility_us;
    uint32_t static_texture_submission_us;
    uint32_t static_palette_submission_us;
    uint32_t static_rectangle_submission_us;
    uint32_t dynamic_rectangles;
    uint32_t static_texture_residency_hits;
    uint32_t dynamic_texture_residency_hits;
    uint32_t static_texture_source_changes;
    uint32_t dynamic_texture_source_changes;
    uint32_t palette_cache_hits;
    uint32_t palette_cache_misses;
    uint32_t palette_rebindings;
    uint32_t palette_fallback_uploads;
    uint32_t sync_wait_us;
    uint32_t sync_wait_count;
} stage_renderer_profile_frame_t;

typedef struct {
    uint32_t frame_count;
    uint64_t frame_processing_us;
    uint64_t framebuffer_acquisition_us;
    uint64_t remaining_cpu_us;
    uint64_t stage_prepare_us;
    uint64_t candidate_rebuilds;
    uint64_t candidate_count;
    uint64_t candidate_rebuild_us;
    uint64_t static_us;
    uint64_t dynamic_us;
    uint64_t static_visible_tiles;
    uint64_t dynamic_visible_tiles;
    uint64_t static_texture_uploads;
    uint64_t static_texture_upload_bytes;
    uint64_t dynamic_texture_uploads;
    uint64_t static_tlut_uploads;
    uint64_t dynamic_tlut_uploads;
    uint64_t static_rectangles;
    uint64_t static_logical_texture_uploads;
    uint64_t static_logical_texture_upload_bytes;
    uint64_t static_logical_tlut_uploads;
    uint64_t static_logical_rectangles;
    uint64_t static_logical_texture_residency_hits;
    uint64_t static_logical_texture_source_changes;
    uint64_t static_region_planner_invocations;
    uint64_t static_region_lookahead_entries;
    uint64_t static_region_lookahead_clipping_calls;
    uint64_t static_traversal_prepare_us;
    uint64_t static_region_lookahead_us;
    uint64_t static_region_compatibility_us;
    uint64_t static_texture_submission_us;
    uint64_t static_palette_submission_us;
    uint64_t static_rectangle_submission_us;
    uint64_t dynamic_rectangles;
    uint64_t static_texture_residency_hits;
    uint64_t dynamic_texture_residency_hits;
    uint64_t static_texture_source_changes;
    uint64_t dynamic_texture_source_changes;
    uint64_t palette_cache_hits;
    uint64_t palette_cache_misses;
    uint64_t palette_rebindings;
    uint64_t palette_fallback_uploads;
    uint64_t sync_wait_us;
    uint64_t sync_wait_count;
    uint32_t max_frame_processing_us;
    uint32_t max_framebuffer_acquisition_us;
    uint32_t max_remaining_cpu_us;
    uint32_t max_stage_prepare_us;
    uint32_t frames_with_candidate_rebuilds;
} stage_renderer_profile_accumulator_t;

void stage_renderer_profile_reset(stage_renderer_profile_accumulator_t *profile);

void stage_renderer_profile_accumulate(
    stage_renderer_profile_accumulator_t *profile,
    const stage_renderer_profile_frame_t *frame,
    uint32_t framebuffer_acquisition_us,
    uint32_t frame_processing_us);

#endif
