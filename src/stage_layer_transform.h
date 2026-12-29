#ifndef MMX4_STAGE_LAYER_TRANSFORM_H
#define MMX4_STAGE_LAYER_TRANSFORM_H

#include <stdbool.h>
#include <stdint.h>

#define STAGE_LAYER_TRANSFORM_LAYER_COUNT 3u
#define STAGE_LAYER_TRANSFORM_FIXED_SHIFT 16
#define STAGE_LAYER_TRANSFORM_FIXED_ONE (1 << STAGE_LAYER_TRANSFORM_FIXED_SHIFT)
#define STAGE_LAYER_TRANSFORM_MAX_BUCKET_QUERIES 32u

typedef struct {
    int32_t x_scale_fp;
    int32_t y_scale_fp;
    int32_t anchor_x;
    int32_t anchor_y;
    int32_t offset_x;
    int32_t offset_y;
} stage_layer_transform_t;

/* Effective camera coordinates are renderer-owned visual values.  They are
 * derived from the canonical camera and never replace stage coordinates. */
typedef struct {
    int32_t x;
    int32_t y;
} stage_layer_transform_camera_t;

/* Inclusive tile-grid bounds for the strict 16x16 viewport predicate.  The
 * bounds are derived from the effective camera, not the canonical camera, so
 * parallax layers retain their own visibility key. */
typedef struct {
    int32_t min_col;
    int32_t max_col;
    int32_t min_row;
    int32_t max_row;
} stage_layer_transform_visibility_bounds_t;

/* A strided view lets the renderer reuse stage_tile_metadata_t without
 * duplicating its canonical world coordinates or allocating scratch arrays. */
typedef struct {
    const uint8_t *tile_bytes;
    uint32_t tile_count;
    uint32_t tile_stride;
    uint16_t world_x_offset;
    uint16_t world_y_offset;
    uint16_t layer_offset;
    const uint16_t *spatial_indices;
    uint32_t spatial_index_count;
    const uint32_t *bucket_offsets;
    uint32_t bucket_count_x;
    uint32_t bucket_count_y;
    uint32_t bucket_size;
} stage_layer_transform_spatial_view_t;

/* Aggregate-only instrumentation for the bounded visibility path. */
typedef struct {
    uint32_t bucket_queries[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint32_t filtered_records[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint32_t merge_iterations;
    uint32_t candidate_screen_tests;
    uint32_t candidate_visible;
    uint32_t camera_x_calls;
    uint32_t camera_y_calls;
    uint32_t fixed_point_calculations;
} stage_layer_transform_metrics_t;

void stage_layer_transform_identity(stage_layer_transform_t *transform);

bool stage_layer_transform_is_identity(
    const stage_layer_transform_t *transform);

bool stage_layer_transform_any_nonidentity(
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT]);

int32_t stage_layer_transform_camera_x(
    const stage_layer_transform_t *transform, int32_t camera_x);

int32_t stage_layer_transform_camera_y(
    const stage_layer_transform_t *transform, int32_t camera_y);

void stage_layer_transform_effective_camera(
    const stage_layer_transform_t *transform,
    int32_t camera_x, int32_t camera_y,
    stage_layer_transform_camera_t *effective_camera);

/* Derive the exact inclusive tile-grid bounds implied by
 * stage_layer_transform_tile_screen_position_from_camera().  This is valid
 * for cached geometry whose world coordinates are 16-pixel aligned. */
bool stage_layer_transform_visibility_bounds(
    const stage_layer_transform_camera_t *effective_camera,
    uint32_t viewport_width, uint32_t viewport_height,
    stage_layer_transform_visibility_bounds_t *bounds);

bool stage_layer_transform_tile_screen_position(
    const stage_layer_transform_t *transform,
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    int16_t world_x, int16_t world_y,
    int *screen_x, int *screen_y);

bool stage_layer_transform_tile_screen_position_with_metrics(
    const stage_layer_transform_t *transform,
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    int16_t world_x, int16_t world_y,
    int *screen_x, int *screen_y,
    stage_layer_transform_metrics_t *metrics);

bool stage_layer_transform_tile_screen_position_from_camera(
    const stage_layer_transform_camera_t *effective_camera,
    uint32_t viewport_width, uint32_t viewport_height,
    int16_t world_x, int16_t world_y,
    int *screen_x, int *screen_y);

/* Collects canonical metadata indices in ascending metadata order.  Each
 * spatial bucket stream is filtered by its layer mask before the streams are
 * merged, so overlapping buckets remain deterministic and de-duplicated. */
bool stage_layer_transform_collect_visible(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count);

bool stage_layer_transform_collect_visible_with_metrics(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count,
    stage_layer_transform_metrics_t *metrics);

bool stage_layer_transform_collect_visible_from_cameras(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    const stage_layer_transform_camera_t
        effective_cameras[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count);

bool stage_layer_transform_collect_visible_from_cameras_with_metrics(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    const stage_layer_transform_camera_t
        effective_cameras[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count,
    stage_layer_transform_metrics_t *metrics);

#endif
