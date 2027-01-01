#ifndef MMX4_STAGE_RENDERER_H
#define MMX4_STAGE_RENDERER_H

#include <stdbool.h>
#include <stdint.h>

#include <libdragon.h>

#include "stage_loader.h"
#include "stage_layer_transform.h"
#include "stage_palette_source.h"
#include "stage_renderer_profile.h"
#include "stage_renderer_integrity.h"

/* The renderer keeps the stage origin in world coordinates. */
#define STAGE_RENDERER_VIEWPORT_WIDTH 320u
#define STAGE_RENDERER_VIEWPORT_HEIGHT 240u
#define STAGE_RENDERER_DEFAULT_WORLD_X 0
#define STAGE_RENDERER_DEFAULT_WORLD_Y 256

#ifndef STAGE_CHUNK_CACHE_EXPERIMENTAL
#define STAGE_CHUNK_CACHE_EXPERIMENTAL 0
#endif

#ifndef STAGE_RUNTIME_DIAGNOSTICS
#define STAGE_RUNTIME_DIAGNOSTICS 0
#endif

#ifndef STAGE_CHUNK_COMPOSITION_ENABLED
#define STAGE_CHUNK_COMPOSITION_ENABLED 1
#endif

#ifndef STAGE_GLASS_SPAN_CPU_DIAGNOSTIC
#define STAGE_GLASS_SPAN_CPU_DIAGNOSTIC 0
#endif

#ifndef STAGE_GLASS_BLEND_DIAGNOSTIC
#define STAGE_GLASS_BLEND_DIAGNOSTIC 0
#endif

#if STAGE_GLASS_BLEND_DIAGNOSTIC
typedef enum {
    STAGE_GLASS_BLEND_MODE_HALF_ADDITIVE = 0,
    STAGE_GLASS_BLEND_MODE_FULL_ADDITIVE,
    STAGE_GLASS_BLEND_MODE_STANDARD_ALPHA,
    STAGE_GLASS_BLEND_MODE_COMBINER_AVERAGE,
    STAGE_GLASS_BLEND_MODE_CPU_SATURATED,
    STAGE_GLASS_BLEND_MODE_COUNT,
} stage_glass_blend_mode_t;
#endif

#ifndef STAGE_RENDERER_OFFLINE_CACHE
#define STAGE_RENDERER_OFFLINE_CACHE 1
#endif

#ifndef STAGE_RENDERER_CACHE_COMPARE
#define STAGE_RENDERER_CACHE_COMPARE 0
#endif

#ifndef STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER
#define STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER 1
#endif

#ifndef STAGE_RENDERER_MEMORY_DIAGNOSTICS
#define STAGE_RENDERER_MEMORY_DIAGNOSTICS 0
#endif

#ifndef STAGE_RENDERER_FRAME_PROFILING
#define STAGE_RENDERER_FRAME_PROFILING 1
#endif

#ifndef STAGE_RENDERER_FRAME_PROFILING_LOG
#define STAGE_RENDERER_FRAME_PROFILING_LOG 1
#endif

#ifndef STAGE_RENDERER_DETAILED_PROFILING
#define STAGE_RENDERER_DETAILED_PROFILING 0
#endif

#ifndef STAGE_RENDERER_BENCHMARK
#define STAGE_RENDERER_BENCHMARK 0
#endif

#ifndef STAGE_RECTANGLE_MERGING
#define STAGE_RECTANGLE_MERGING 0
#endif

#ifndef STAGE_RENDERER_DIAGNOSTIC_PATH
#define STAGE_RENDERER_DIAGNOSTIC_PATH 0
#endif

#ifndef STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
#define STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC 0
#endif

#ifndef STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
#define STAGE_RENDERER_INTEGRITY_DIAGNOSTIC 0
#endif

#ifndef STAGE_CORE_OVERRIDE_TLUT_ISOLATION_DIAGNOSTIC
#define STAGE_CORE_OVERRIDE_TLUT_ISOLATION_DIAGNOSTIC 0
#endif

#ifndef STAGE_GLASS_BLEND_DIAGNOSTIC
#define STAGE_GLASS_BLEND_DIAGNOSTIC 0
#endif

#ifndef STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF
#define STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF 0
#endif

/* Baseline glass selection is independent of the optional diagnostic overlay. */
#ifndef STAGE_GLASS_BLEND_HALF_STRENGTH
#define STAGE_GLASS_BLEND_HALF_STRENGTH 0
#endif

typedef enum {
    STAGE_RENDERER_STATIC_ISOLATION_MODE_A = 0,
    STAGE_RENDERER_STATIC_ISOLATION_MODE_B,
    STAGE_RENDERER_STATIC_ISOLATION_MODE_C,
} stage_renderer_static_isolation_mode_t;

#define STAGE_CHUNK_CACHE_SIZE 256u
#define STAGE_CHUNK_COMPOSE_TILE_BUDGET 32u

/* ST00_00's four PS1 mutable regions contain at most 50 + 3*54 entries.
 * The pool is part of the renderer object so combat never allocates. */
#define STAGE_TILE_EFFECT_COUNT 4u
#define STAGE_DYNAMIC_EFFECT_TILE_CAPACITY 212u

#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
typedef struct stage_glass_span_cache_entry_s
    stage_glass_span_cache_entry_t;
#endif
/* ST00_00 uses two resident records: the current visible opaque chunk and a
 * forward neighbor when one is available. */
#define STAGE_CHUNK_CACHE_RDRAM_BYTES \
    (STAGE_CHUNK_CACHE_SIZE * STAGE_CHUNK_CACHE_SIZE * 2u)
#define STAGE_CHUNK_CACHE_MAX_RESIDENT 2u

#define STAGE_SPATIAL_BUCKET_SIZE 256u
#define STAGE_SPATIAL_BUCKET_COUNT_X STG0_LAYOUT_WIDTH
#define STAGE_SPATIAL_BUCKET_COUNT_Y STG0_LAYOUT_HEIGHT
#define STAGE_SPATIAL_BUCKET_COUNT \
    (STAGE_SPATIAL_BUCKET_COUNT_X * STAGE_SPATIAL_BUCKET_COUNT_Y)

typedef struct {
    int16_t world_x;
    int16_t world_y;
    uint16_t width;
    uint16_t height;
    /* Renderer-only visual transforms.  Stage metadata and gameplay remain
     * in canonical world coordinates. */
    stage_layer_transform_t layer_transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
} stage_renderer_config_t;

typedef enum {
    STAGE_RENDER_PHASE_PRE_PLAYER = 0,
    STAGE_RENDER_PHASE_POST_PLAYER = 1,
} stage_render_phase_t;

/* A bounded hook at an already ordered OT-lane boundary.  It is called at
 * most once per requested lane, never once per tile. */
typedef void (*stage_renderer_lane_boundary_callback_t)(
    uint8_t ordering_lane, void *context);

/* A visible indexed object region to be redrawn as a silhouette.  The region
 * is clipped to the object's artwork bounds; palette index zero remains
 * transparent, so this never paints a bounding rectangle over unrelated stage
 * graphics. */
typedef struct {
    int16_t world_x;
    int16_t world_y;
    uint16_t width;
    uint16_t height;
    uint8_t layer;
} stage_flash_target_t;

typedef struct stage_tile_metadata_s {
    int16_t world_x;
    int16_t world_y;
    uint16_t descriptor_index;
    uint8_t priority;
    uint8_t ordering_lane;
    uint8_t layer;
    uint8_t back_layer;
    stage_render_phase_t render_phase;
    uint8_t semitransparent;
    uint8_t page;
    uint8_t palette_bank;
    uint8_t u;
    uint8_t v;
    uint32_t sequence;
} stage_tile_metadata_t;

typedef enum {
    STAGE_CHUNK_EMPTY,
    STAGE_CHUNK_COMPOSING,
    STAGE_CHUNK_READY,
} stage_chunk_state_t;

typedef struct {
    surface_t surface;
    int16_t world_x;
    int16_t world_y;

    uint16_t tile_count;
    uint16_t semitransparent_count;
    uint16_t palette_uploads;
    uint16_t texture_uploads;
    uint32_t compose_us;

    /* Resumable composition state.  The metadata array is already sorted in
     * final draw order, so this cursor is the next metadata entry to inspect. */
    uint32_t compose_metadata_index;
    uint16_t compose_tiles_in_step;
    uint32_t compose_step_count;
    bool compose_clear_issued;
    bool compose_rdp_pending;

    uint32_t last_used_frame;
    stage_chunk_state_t state;
} stage_chunk_record_t;

typedef struct {
    stage_chunk_record_t *records;
    uint16_t count;
    uint16_t capacity;
    uint16_t max_resident;
    uint32_t use_serial;
} stage_chunk_cache_t;

typedef struct {
    uint16_t tile_count;
    uint16_t semitransparent_count;
    bool animated_palette;
    bool has_post_player_tiles;
} stage_chunk_summary_t;

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0 && \
    STAGE_RUNTIME_DIAGNOSTICS
typedef struct {
    uint32_t working_set_us;
    uint32_t compose_enqueue_us;
    uint32_t compose_metadata_inspected;
    uint32_t compose_tiles;
    uint32_t compose_sync_us;
    uint32_t compose_cache_us;
    uint32_t compose_steps;
    uint32_t forward_summary_checks;
    uint32_t cache_admission_failures;
    uint32_t mixed_chunk_admissions;
    uint32_t empty_chunk_rejections;
    uint32_t fallback_us;
    uint32_t cached_draw_us;
    uint32_t fallback_visible_tiles;
    uint32_t fallback_texture_uploads;
    uint32_t fallback_palette_uploads;
    uint32_t fallback_draw_commands;
    uint16_t visible_ready_chunks;
    int16_t compose_chunk_x;
    int16_t compose_chunk_y;
    uint32_t compose_cursor;
    bool composition_occurred;
    bool final_sync_occurred;
    bool chunk_completed;
    bool compose_active;
    bool compose_chunk_valid;
} stage_renderer_frame_diagnostics_t;
#endif

typedef struct {
    const stage_asset_t *asset;
    stage_renderer_config_t config;
    stage_tile_metadata_t *cached_tiles;
    uint32_t cached_tile_count;

    /* Fixed, targeted replacement metadata for applied ST00_00 tile effects.
     * It contains no RDP-owned memory and is rebuilt without allocation. */
    stage_tile_metadata_t dynamic_effect_tiles[
        STAGE_DYNAMIC_EFFECT_TILE_CAPACITY];
    uint16_t dynamic_effect_tile_count;
    uint8_t applied_tile_effects;
    bool dynamic_effects_active;

    /* Metadata indices are stored in final draw order inside each bucket. */
    uint16_t *spatial_indices;
    uint32_t spatial_index_count;
    uint32_t spatial_bucket_offsets[STAGE_SPATIAL_BUCKET_COUNT + 1u];
    bool spatial_index_ready;

    /* One ordered, de-duplicated exact-visible candidate list shared by both
     * draw paths. */
    uint16_t *visible_candidates;
    uint32_t visible_candidate_count;
    uint32_t visible_candidate_capacity;
    uint32_t visible_bucket_query_count;
    stage_layer_transform_visibility_bounds_t
        visible_candidates_bounds[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint32_t visible_candidates_viewport_width;
    uint32_t visible_candidates_viewport_height;
    uint32_t visible_candidates_transform_revision;
    bool visible_candidates_valid;

    /* Visual-only transforms.  Canonical metadata and world-space gameplay
     * coordinates remain in stage_tile_metadata_t and stage_asset_t. */
    stage_layer_transform_t layer_transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint32_t layer_transform_revision;
    bool layer_transforms_nonidentity;
    stage_layer_transform_camera_t
        effective_layer_cameras[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    int16_t effective_layer_camera_source_x;
    int16_t effective_layer_camera_source_y;
    uint32_t effective_layer_camera_transform_revision;
    bool effective_layer_cameras_valid;

    /* Mutable active copy of the static STG0 palette.  The original STG0
     * palette remains untouched in stage_asset_t::palette. */
    uint16_t tlut_banks[STG0_PALETTE_BANK_COUNT][16]
        __attribute__((aligned(8)));
    /* Immutable PS1 core palette variants.  These are not selected by the
     * production draw path until the palette-state integration is approved. */
    stage_palette_source_t palette_sources;
    stage_palette_source_selection_t palette_selection;
    uint16_t visible_tile_count;
    uint16_t semitransparent_tile_count;
    uint16_t used_palette_count;
    uint16_t invalid_reference_count;
    /* Configurable source attenuation retained for non-ST00_00 assets and
     * controlled comparisons.  The production ST00_00 experiment selects
     * fixed-opacity alpha blending for its semitransparent tile entries. */
    bool glass_blend_half_strength;
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    stage_glass_blend_mode_t glass_blend_mode;
    uint8_t glass_blend_opacity;
    uint8_t glass_source_brightness;
    uint8_t glass_source_tint_index;
#endif
#if STAGE_RENDERER_FRAME_PROFILING
    /* Collect both stage phases into one display-frame summary. */
    stage_renderer_profile_frame_t profile_pending;
    stage_renderer_profile_accumulator_t profile;
    bool profile_pending_frame_ready;
#endif
#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
    stage_renderer_static_isolation_mode_t static_isolation_mode;
#endif

#if STAGE_RUNTIME_DIAGNOSTICS
    /* Aggregate transform-path counters; no per-tile timestamps. */
    uint32_t transform_profile_rebuilds;
    uint64_t transform_profile_rebuild_us;
    uint64_t transform_profile_bucket_queries[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint64_t transform_profile_filtered_records[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint64_t transform_profile_merge_iterations;
    uint64_t transform_profile_candidate_screen_tests;
    uint64_t transform_profile_candidate_visible;
    uint64_t transform_profile_camera_x_calls;
    uint64_t transform_profile_camera_y_calls;
    uint64_t transform_profile_fixed_point_calculations;
    uint64_t transform_profile_draw_screen_calls;
    uint64_t transform_profile_draw_fixed_point_calculations;
#endif
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
    /* Diagnostic-only CI4 masks and nontransparent scanline spans. */
    stage_glass_span_cache_entry_t *glass_span_cache;
    uint16_t glass_span_cache_count;
#endif
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    /* Fixed two-slot record pool for the current experiment. */
    stage_chunk_cache_t chunk_cache;
    bool chunk_cache_bypassed;
    stage_chunk_summary_t chunk_summaries[STAGE_SPATIAL_BUCKET_COUNT];
    bool chunk_summaries_ready;
    uint32_t stats_frame_count;
    uint64_t stats_frame_us;
    uint32_t stats_cached_uploads;
    uint32_t stats_cached_draws;
    uint32_t stats_reference_uploads;
    uint32_t stats_reference_palette_uploads;
    uint32_t stats_reference_draws;
#if STAGE_RUNTIME_DIAGNOSTICS
    uint64_t stats_frame_duration_us;
    uint64_t stats_cached_scan_us;
    uint64_t stats_reference_pass_us;
    uint64_t stats_palette_cache_hits;
    uint64_t stats_palette_cache_misses;
    uint64_t stats_palette_tlut_uploads;
    uint64_t stats_palette_rebindings;
    uint32_t stats_palette_fallbacks;
    uint8_t stats_palette_fallback_reason;
    uint64_t stats_visible_candidate_count;
    uint64_t stats_bucket_query_count;
    uint32_t stats_cached_visible_tiles;
    uint32_t stats_reference_visible_tiles;
    uint32_t stats_indexed_frames;
    uint32_t stats_full_scan_frames;
    uint32_t stats_chunk_evictions;
    uint32_t stats_chunk_recompositions;
    uint32_t stats_chunk_compose_steps;
    uint32_t stats_chunk_compose_tiles;
    uint32_t stats_chunk_compose_final_syncs;
    uint32_t stats_chunk_completions;
    uint64_t stats_working_set_us;
    uint64_t stats_compose_enqueue_us;
    uint64_t stats_compose_metadata_inspected;
    uint64_t stats_compose_tiles;
    uint64_t stats_compose_sync_us;
    uint64_t stats_compose_cache_us;
    uint64_t stats_fallback_us;
    uint64_t stats_cached_draw_us;
    uint64_t stats_forward_summary_checks;
    uint64_t stats_cache_admission_failures;
    uint64_t stats_mixed_chunk_admissions;
    uint64_t stats_empty_chunk_rejections;
    uint32_t stats_frames_with_composition;
    uint32_t stats_frames_with_final_sync;
    uint32_t stats_frames_with_completion;
    uint32_t stats_max_frame_duration_us;
    uint32_t stats_max_draw_us;
    uint32_t stats_max_working_set_us;
    uint32_t stats_max_compose_us;
    uint32_t stats_max_fallback_us;
    uint32_t stats_max_cached_draw_us;
    uint32_t stats_slow_frames;
    uint8_t slow_frame_report_cooldown;
    stage_renderer_frame_diagnostics_t frame_diag;
    int16_t stats_camera_first_x;
    int16_t stats_camera_last_x;
    int16_t stats_camera_min_x;
    int16_t stats_camera_max_x;
    uint8_t stats_region;
    bool stats_region_valid;
    uint32_t diag_chunk_compose_count;
#endif
#endif
    bool initialized;
} stage_renderer_t;

void stage_renderer_config_default(stage_renderer_config_t *config);

/* Build sorted background metadata from a validated STG0 asset. */
bool stage_renderer_init(stage_renderer_t *renderer,
                         const stage_asset_t *asset,
                         const stage_renderer_config_t *config);

/* Move the world-space camera origin used by the cached background metadata. */
bool stage_renderer_set_camera(stage_renderer_t *renderer,
                               int16_t world_x, int16_t world_y);

/* Set a renderer-only visual transform. Layer 0 is permanently identity. */
bool stage_renderer_set_layer_transform(
    stage_renderer_t *renderer, uint32_t layer,
    const stage_layer_transform_t *transform);

bool stage_renderer_refresh(stage_renderer_t *renderer);

/* Synchronize already-applied stage tile overlays into the fixed replacement
 * metadata pool.  Call only while the current frame is safely attached. */
bool stage_renderer_sync_tile_effects(stage_renderer_t *renderer,
                                      uint8_t effect_mask);

/* Drop mutable dynamic-tile metadata and visibility/residency decisions after
 * a retry restores the stage overlay.  Static metadata and immutable assets
 * remain resident; this is not a full cache rebuild or a synchronization wait. */
void stage_renderer_reset_tile_effects(stage_renderer_t *renderer);

/* Replace one active bank from a PS1 little-endian BGR555+STP frame. */
bool stage_renderer_set_active_palette_bank_ps1(stage_renderer_t *renderer,
                                                uint8_t palette_bank,
                                                const uint16_t *ps1_words);

/* Return an immutable renderer-owned source when the requested bank/variant
 * has one; otherwise return the existing mutable bank. */
const uint16_t *stage_renderer_palette_source(
    const stage_renderer_t *renderer, uint8_t palette_bank,
    stage_palette_source_variant_t variant, uint8_t animation_frame);

const uint16_t *stage_renderer_active_palette_source(
    const stage_renderer_t *renderer, uint8_t palette_bank);

bool stage_renderer_consume_palette_write(
    stage_renderer_t *renderer, uint32_t serial,
    stage_palette_source_variant_t variant);

void stage_renderer_set_bank120_animation_frame(
    stage_renderer_t *renderer, uint8_t animation_frame);

/* Preconvert the finite bank-120 animation before any draw can queue its
 * source.  The operation is immutable and one-time-only. */
bool stage_renderer_prepare_bank120_animation(
    stage_renderer_t *renderer, const uint8_t *resource,
    uint32_t resource_size, uint8_t first_frame, uint8_t last_frame);

/* Queue one side of the PS1 player ordering boundary for the current frame. */
void stage_renderer_draw_phase(stage_renderer_t *renderer,
                               stage_render_phase_t phase);

/* Draw one phase with optional callbacks at descending ordering-lane
 * boundaries.  The static terrain traversal remains one pass; the callback
 * is not a per-tile submission hook. */
void stage_renderer_draw_phase_with_lane_boundaries(
    stage_renderer_t *renderer, stage_render_phase_t phase,
    stage_renderer_lane_boundary_callback_t callback, void *context);

/* Redraw one indexed object's visible pixels as a solid white silhouette.
 * This is intentionally separate from stage_renderer_draw_phase(): it does
 * not rebuild cached metadata, mutate the stage palette, or redraw the stage.
 * The target bounds are caller-supplied so the same pass can be reused for
 * future stage targets. */
void stage_renderer_draw_silhouette_target(
    stage_renderer_t *renderer, const stage_flash_target_t *target);

/* Queue the complete background for legacy callers.  The two phases are
 * emitted consecutively because this entry point has no player insertion
 * point; gameplay uses stage_renderer_draw_phase() around player rendering. */
void stage_renderer_draw(stage_renderer_t *renderer);

#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING || \
    STAGE_RENDERER_DIAGNOSTIC_PATH
/* Diagnostic-only draw entry point carrying the display lifecycle duration. */
void stage_renderer_draw_diagnostic(stage_renderer_t *renderer,
                                    uint32_t frame_duration_us);

void stage_renderer_draw_phase_diagnostic(stage_renderer_t *renderer,
                                          stage_render_phase_t phase,
                                          uint32_t frame_duration_us);

void stage_renderer_draw_phase_diagnostic_with_lane_boundaries(
    stage_renderer_t *renderer, stage_render_phase_t phase,
    uint32_t frame_duration_us,
    stage_renderer_lane_boundary_callback_t callback, void *context);
#endif

/* Release cached background metadata and clear the renderer handle. */
void stage_renderer_shutdown(stage_renderer_t *renderer);

/* Select the diagnostic glass source scale.  This only affects verified
 * semitransparent tile descriptors; ordinary terrain remains unchanged. */
void stage_renderer_set_glass_blend_half_strength(stage_renderer_t *renderer,
                                                   bool half_strength);
bool stage_renderer_get_glass_blend_half_strength(
    const stage_renderer_t *renderer);
const char *stage_renderer_glass_blend_variant_name(
    const stage_renderer_t *renderer);

#if STAGE_GLASS_BLEND_DIAGNOSTIC
void stage_renderer_set_glass_blend_mode(
    stage_renderer_t *renderer, stage_glass_blend_mode_t mode);
stage_glass_blend_mode_t stage_renderer_get_glass_blend_mode(
    const stage_renderer_t *renderer);
const char *stage_renderer_glass_blend_mode_name(
    stage_glass_blend_mode_t mode);
void stage_renderer_set_glass_blend_opacity(
    stage_renderer_t *renderer, uint8_t opacity);
uint8_t stage_renderer_get_glass_blend_opacity(
    const stage_renderer_t *renderer);
void stage_renderer_adjust_glass_source_brightness(
    stage_renderer_t *renderer, int8_t delta);
void stage_renderer_cycle_glass_source_tint(
    stage_renderer_t *renderer, int8_t delta);
uint8_t stage_renderer_get_glass_source_brightness(
    const stage_renderer_t *renderer);
const char *stage_renderer_get_glass_source_tint_name(
    const stage_renderer_t *renderer);
bool stage_renderer_glass_cpu_reference_available(
    const stage_renderer_t *renderer);
#endif

#if STAGE_RENDERER_FRAME_PROFILING
/* Complete the current frame after rdpq_detach_show().  The processing
 * interval includes the framebuffer acquisition; the helper reports the
 * non-overlapping remainder as CPU work outside those measured intervals. */
void stage_renderer_profile_record_frame_timing(
    stage_renderer_t *renderer,
    uint32_t framebuffer_acquisition_us,
    uint32_t frame_processing_us);

#if STAGE_RENDERER_BENCHMARK
/* True only after the final benchmark profile window has been reported. */
bool stage_renderer_benchmark_measurements_complete(
    const stage_renderer_t *renderer);
#endif
#endif

#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
void stage_renderer_set_static_isolation_mode(
    stage_renderer_t *renderer,
    stage_renderer_static_isolation_mode_t mode);

stage_renderer_static_isolation_mode_t stage_renderer_get_static_isolation_mode(
    const stage_renderer_t *renderer);
#endif

#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
void stage_renderer_integrity_bind(uintptr_t renderer_address,
                                   const uint32_t *prefix_canary,
                                   uint32_t prefix_words,
                                   const uint32_t *suffix_canary,
                                   uint32_t suffix_words);
void stage_renderer_integrity_checkpoint(
    const stage_renderer_t *renderer,
    stage_renderer_integrity_checkpoint_t checkpoint);
void stage_renderer_integrity_report_deferred(void);
#endif

#endif
