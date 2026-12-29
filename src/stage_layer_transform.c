#include "stage_layer_transform.h"

#include <limits.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    uint32_t cursor;
    uint32_t end;
    uint8_t layer_mask;
    uint8_t metrics_layer;
} stage_layer_transform_bucket_query_t;

typedef struct {
    stage_layer_transform_camera_t camera;
    uint8_t layer_mask;
    uint8_t metrics_layer;
} stage_layer_transform_query_group_t;

static int32_t fixed_mul_round(int32_t value, int32_t scale_fp)
{
    int64_t product = (int64_t)value * scale_fp;
    const int64_t half = (int64_t)1 << (STAGE_LAYER_TRANSFORM_FIXED_SHIFT - 1);

    product += product >= 0 ? half : -half;
    return (int32_t)(product / STAGE_LAYER_TRANSFORM_FIXED_ONE);
}

static int32_t transform_camera_coordinate(const stage_layer_transform_t *transform,
                                           int32_t camera,
                                           int32_t anchor,
                                           int32_t scale_fp,
                                           int32_t offset)
{
    if (!transform) {
        return camera;
    }
    if (scale_fp == STAGE_LAYER_TRANSFORM_FIXED_ONE && offset == 0) {
        return camera;
    }
    return anchor + fixed_mul_round(camera - anchor, scale_fp) + offset;
}

void stage_layer_transform_identity(stage_layer_transform_t *transform)
{
    if (!transform) {
        return;
    }
    *transform = (stage_layer_transform_t){
        .x_scale_fp = STAGE_LAYER_TRANSFORM_FIXED_ONE,
        .y_scale_fp = STAGE_LAYER_TRANSFORM_FIXED_ONE,
    };
}

bool stage_layer_transform_is_identity(const stage_layer_transform_t *transform)
{
    return transform && transform->x_scale_fp == STAGE_LAYER_TRANSFORM_FIXED_ONE &&
           transform->y_scale_fp == STAGE_LAYER_TRANSFORM_FIXED_ONE &&
           transform->anchor_x == 0 && transform->anchor_y == 0 &&
           transform->offset_x == 0 && transform->offset_y == 0;
}

bool stage_layer_transform_any_nonidentity(
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT])
{
    if (!transforms) {
        return false;
    }
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        if (!stage_layer_transform_is_identity(&transforms[layer])) {
            return true;
        }
    }
    return false;
}

int32_t stage_layer_transform_camera_x(
    const stage_layer_transform_t *transform, int32_t camera_x)
{
    return transform_camera_coordinate(transform, camera_x,
                                       transform ? transform->anchor_x : 0,
                                       transform ? transform->x_scale_fp :
                                           STAGE_LAYER_TRANSFORM_FIXED_ONE,
                                       transform ? transform->offset_x : 0);
}

static int32_t stage_layer_transform_camera_x_with_metrics(
    const stage_layer_transform_t *transform, int32_t camera_x,
    stage_layer_transform_metrics_t *metrics)
{
    if (metrics) {
        metrics->camera_x_calls++;
        if (transform && (transform->x_scale_fp !=
                              STAGE_LAYER_TRANSFORM_FIXED_ONE ||
                          transform->offset_x != 0)) {
            metrics->fixed_point_calculations++;
        }
    }
    return stage_layer_transform_camera_x(transform, camera_x);
}

int32_t stage_layer_transform_camera_y(
    const stage_layer_transform_t *transform, int32_t camera_y)
{
    return transform_camera_coordinate(transform, camera_y,
                                       transform ? transform->anchor_y : 0,
                                       transform ? transform->y_scale_fp :
                                           STAGE_LAYER_TRANSFORM_FIXED_ONE,
                                       transform ? transform->offset_y : 0);
}

void stage_layer_transform_effective_camera(
    const stage_layer_transform_t *transform,
    int32_t camera_x, int32_t camera_y,
    stage_layer_transform_camera_t *effective_camera)
{
    if (!effective_camera) {
        return;
    }
    effective_camera->x = stage_layer_transform_camera_x(transform, camera_x);
    effective_camera->y = stage_layer_transform_camera_y(transform, camera_y);
}

static int32_t floor_div_tile_coordinate(int64_t coordinate)
{
    int64_t quotient = coordinate / 16;
    if (coordinate % 16 < 0) {
        quotient--;
    }
    return (int32_t)quotient;
}

bool stage_layer_transform_visibility_bounds(
    const stage_layer_transform_camera_t *effective_camera,
    uint32_t viewport_width, uint32_t viewport_height,
    stage_layer_transform_visibility_bounds_t *bounds)
{
    if (!effective_camera || !bounds || viewport_width == 0 ||
        viewport_height == 0) {
        return false;
    }

    bounds->min_col = floor_div_tile_coordinate(effective_camera->x);
    bounds->max_col = floor_div_tile_coordinate(
        (int64_t)effective_camera->x + viewport_width - 1u);
    bounds->min_row = floor_div_tile_coordinate(effective_camera->y);
    bounds->max_row = floor_div_tile_coordinate(
        (int64_t)effective_camera->y + viewport_height - 1u);
    return bounds->min_col <= bounds->max_col &&
           bounds->min_row <= bounds->max_row;
}

static int32_t stage_layer_transform_camera_y_with_metrics(
    const stage_layer_transform_t *transform, int32_t camera_y,
    stage_layer_transform_metrics_t *metrics)
{
    if (metrics) {
        metrics->camera_y_calls++;
        if (transform && (transform->y_scale_fp !=
                              STAGE_LAYER_TRANSFORM_FIXED_ONE ||
                          transform->offset_y != 0)) {
            metrics->fixed_point_calculations++;
        }
    }
    return stage_layer_transform_camera_y(transform, camera_y);
}

bool stage_layer_transform_tile_screen_position_with_metrics(
    const stage_layer_transform_t *transform,
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    int16_t world_x, int16_t world_y,
    int *screen_x, int *screen_y,
    stage_layer_transform_metrics_t *metrics)
{
    int32_t layer_camera_x;
    int32_t layer_camera_y;

    if (!screen_x || !screen_y || viewport_width == 0 || viewport_height == 0) {
        return false;
    }
    layer_camera_x = stage_layer_transform_camera_x_with_metrics(
        transform, camera_x, metrics);
    layer_camera_y = stage_layer_transform_camera_y_with_metrics(
        transform, camera_y, metrics);
    *screen_x = (int)world_x - (int)layer_camera_x;
    *screen_y = (int)world_y - (int)layer_camera_y;
    return *screen_x + 16 > 0 && *screen_y + 16 > 0 &&
           *screen_x < (int)viewport_width &&
           *screen_y < (int)viewport_height;
}

bool stage_layer_transform_tile_screen_position(
    const stage_layer_transform_t *transform,
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    int16_t world_x, int16_t world_y,
    int *screen_x, int *screen_y)
{
    return stage_layer_transform_tile_screen_position_with_metrics(
        transform, camera_x, camera_y, viewport_width, viewport_height,
        world_x, world_y, screen_x, screen_y, NULL);
}

bool stage_layer_transform_tile_screen_position_from_camera(
    const stage_layer_transform_camera_t *effective_camera,
    uint32_t viewport_width, uint32_t viewport_height,
    int16_t world_x, int16_t world_y,
    int *screen_x, int *screen_y)
{
    if (!effective_camera || !screen_x || !screen_y || viewport_width == 0 ||
        viewport_height == 0) {
        return false;
    }
    *screen_x = (int)world_x - (int)effective_camera->x;
    *screen_y = (int)world_y - (int)effective_camera->y;
    return *screen_x + 16 > 0 && *screen_y + 16 > 0 &&
           *screen_x < (int)viewport_width &&
           *screen_y < (int)viewport_height;
}

static bool bucket_range(int32_t coordinate, uint32_t extent,
                         uint32_t bucket_size, uint32_t bucket_limit,
                         uint32_t *first, uint32_t *last)
{
    int64_t end;
    int64_t world_extent;

    if (!first || !last || extent == 0 || bucket_size == 0 || bucket_limit == 0) {
        return false;
    }
    world_extent = (int64_t)bucket_size * bucket_limit;
    end = (int64_t)coordinate + extent - 1;
    if (end < 0 || coordinate >= world_extent) {
        return false;
    }
    if (coordinate < 0) {
        coordinate = 0;
    }
    if (end >= world_extent) {
        end = world_extent - 1;
    }
    *first = (uint32_t)coordinate / bucket_size;
    *last = (uint32_t)end / bucket_size;
    return *first <= *last && *last < bucket_limit;
}

static bool read_tile(const stage_layer_transform_spatial_view_t *view,
                      uint32_t index, int16_t *world_x, int16_t *world_y,
                      uint8_t *layer)
{
    const uint8_t *record;

    if (!view || !world_x || !world_y || !layer || index >= view->tile_count ||
        !view->tile_bytes || view->tile_stride == 0) {
        return false;
    }
    record = view->tile_bytes + index * view->tile_stride;
    memcpy(world_x, record + view->world_x_offset, sizeof(*world_x));
    memcpy(world_y, record + view->world_y_offset, sizeof(*world_y));
    memcpy(layer, record + view->layer_offset, sizeof(*layer));
    return *layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
}

static void skip_wrong_layer(const stage_layer_transform_spatial_view_t *view,
                             stage_layer_transform_bucket_query_t *query,
                             stage_layer_transform_metrics_t *metrics)
{
    if (query->layer_mask ==
        ((1u << STAGE_LAYER_TRANSFORM_LAYER_COUNT) - 1u)) {
        return;
    }
    while (query->cursor < query->end) {
        uint16_t candidate = view->spatial_indices[query->cursor];
        int16_t world_x;
        int16_t world_y;
        uint8_t layer;
        if (!read_tile(view, candidate, &world_x, &world_y, &layer) ||
            (query->layer_mask & (uint8_t)(1u << layer)) != 0) {
            return;
        }
        if (metrics && query->metrics_layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT) {
            metrics->filtered_records[query->metrics_layer]++;
        }
        query->cursor++;
    }
}

static bool stage_layer_transform_collect_visible_internal(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    const stage_layer_transform_camera_t
        *effective_cameras,
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count,
    stage_layer_transform_metrics_t *metrics)
{
    stage_layer_transform_bucket_query_t queries[
        STAGE_LAYER_TRANSFORM_MAX_BUCKET_QUERIES];
    stage_layer_transform_camera_t layer_cameras[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    stage_layer_transform_query_group_t query_groups[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint32_t query_count = 0;
    uint32_t query_group_count = 0;
    uint32_t candidate_count = 0;
    const bool identity = !stage_layer_transform_any_nonidentity(transforms);
    const uint8_t all_layers_mask =
        (uint8_t)((1u << STAGE_LAYER_TRANSFORM_LAYER_COUNT) - 1u);

    if (!view || !transforms || !visible_count || !bucket_query_count ||
        (visible_capacity != 0 && !visible_candidates) ||
        (view->tile_count != 0 &&
         (!view->tile_bytes || !view->spatial_indices || !view->bucket_offsets)) ||
        view->bucket_size == 0 || view->bucket_count_x == 0 ||
        view->bucket_count_y == 0) {
        return false;
    }

    for (uint32_t layer = 0;
         layer < (identity ? 1u : STAGE_LAYER_TRANSFORM_LAYER_COUNT); layer++) {
        if (effective_cameras) {
            layer_cameras[layer] = effective_cameras[layer];
        } else {
            layer_cameras[layer].x = stage_layer_transform_camera_x_with_metrics(
                &transforms[layer], camera_x, metrics);
            layer_cameras[layer].y = stage_layer_transform_camera_y_with_metrics(
                &transforms[layer], camera_y, metrics);
        }
    }

    if (identity) {
        query_groups[query_group_count++] = (stage_layer_transform_query_group_t){
            .camera = layer_cameras[0],
            .layer_mask = all_layers_mask,
            .metrics_layer = 0,
        };
    } else if (layer_cameras[0].x == layer_cameras[1].x &&
               layer_cameras[0].y == layer_cameras[1].y) {
        uint8_t layer_mask = (uint8_t)((1u << 0) | (1u << 1));
        if (layer_cameras[0].x == layer_cameras[2].x &&
            layer_cameras[0].y == layer_cameras[2].y) {
            layer_mask |= (uint8_t)(1u << 2);
        }
        query_groups[query_group_count++] =
            (stage_layer_transform_query_group_t){
                .camera = layer_cameras[0],
                .layer_mask = layer_mask,
                .metrics_layer = 0,
            };
        if ((layer_mask & (uint8_t)(1u << 2)) == 0) {
            query_groups[query_group_count++] =
                (stage_layer_transform_query_group_t){
                    .camera = layer_cameras[2],
                    .layer_mask = (uint8_t)(1u << 2),
                    .metrics_layer = 2,
                };
        }
    } else {
        for (uint32_t layer = 0;
             layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT; layer++) {
            query_groups[query_group_count++] =
                (stage_layer_transform_query_group_t){
                    .camera = layer_cameras[layer],
                    .layer_mask = (uint8_t)(1u << layer),
                    .metrics_layer = (uint8_t)layer,
                };
        }
    }

    for (uint32_t group = 0; group < query_group_count; group++) {
        const stage_layer_transform_query_group_t *query_group =
            &query_groups[group];
        int32_t layer_camera_x = query_group->camera.x;
        int32_t layer_camera_y = query_group->camera.y;
        uint32_t bucket_x0;
        uint32_t bucket_x1;
        uint32_t bucket_y0;
        uint32_t bucket_y1;

        if (!bucket_range(layer_camera_x, viewport_width, view->bucket_size,
                          view->bucket_count_x, &bucket_x0, &bucket_x1) ||
            !bucket_range(layer_camera_y, viewport_height, view->bucket_size,
                          view->bucket_count_y, &bucket_y0, &bucket_y1)) {
            continue;
        }
        for (uint32_t bucket_y = bucket_y0; bucket_y <= bucket_y1; bucket_y++) {
            for (uint32_t bucket_x = bucket_x0; bucket_x <= bucket_x1;
                 bucket_x++) {
                uint32_t bucket = bucket_y * view->bucket_count_x + bucket_x;
                if (query_count >= STAGE_LAYER_TRANSFORM_MAX_BUCKET_QUERIES) {
                    return false;
                }
                queries[query_count++] = (stage_layer_transform_bucket_query_t){
                    .cursor = view->bucket_offsets[bucket],
                    .end = view->bucket_offsets[bucket + 1u],
                    .layer_mask = query_group->layer_mask,
                    .metrics_layer = query_group->metrics_layer,
                };
                if (metrics) {
                    metrics->bucket_queries[query_group->metrics_layer]++;
                }
                if (queries[query_count - 1u].end > view->spatial_index_count) {
                    return false;
                }
            }
        }
    }

    while (true) {
        uint32_t best_index = UINT32_MAX;

        for (uint32_t query_index = 0; query_index < query_count;
             query_index++) {
            stage_layer_transform_bucket_query_t *query = &queries[query_index];
            skip_wrong_layer(view, query, metrics);
            if (query->cursor < query->end) {
                uint16_t candidate = view->spatial_indices[query->cursor];
                if (candidate < best_index) {
                    best_index = candidate;
                }
            }
        }
        if (best_index == UINT32_MAX) {
            break;
        }

        for (uint32_t query_index = 0; query_index < query_count;
             query_index++) {
            stage_layer_transform_bucket_query_t *query = &queries[query_index];
            skip_wrong_layer(view, query, metrics);
            while (query->cursor < query->end &&
                   view->spatial_indices[query->cursor] == best_index) {
                query->cursor++;
            }
        }

        int16_t world_x;
        int16_t world_y;
        uint8_t layer;
        if (!read_tile(view, best_index, &world_x, &world_y, &layer)) {
            return false;
        }
        if (metrics) {
            metrics->merge_iterations++;
            metrics->candidate_screen_tests++;
        }
        int screen_x;
        int screen_y;
        bool candidate_visible;
        if (effective_cameras) {
            candidate_visible = stage_layer_transform_tile_screen_position_from_camera(
                &effective_cameras[layer], viewport_width, viewport_height,
                world_x, world_y, &screen_x, &screen_y);
        } else {
            candidate_visible = stage_layer_transform_tile_screen_position_with_metrics(
                &transforms[layer], camera_x, camera_y,
                viewport_width, viewport_height, world_x, world_y,
                &screen_x, &screen_y, metrics);
        }
        if (candidate_visible) {
            if (candidate_count >= visible_capacity || best_index > UINT16_MAX) {
                return false;
            }
            visible_candidates[candidate_count++] = (uint16_t)best_index;
            if (metrics) {
                metrics->candidate_visible++;
            }
        }
    }

    *visible_count = candidate_count;
    *bucket_query_count = query_count;
    return true;
}

bool stage_layer_transform_collect_visible_with_metrics(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count,
    stage_layer_transform_metrics_t *metrics)
{
    return stage_layer_transform_collect_visible_internal(
        view, transforms, NULL, camera_x, camera_y, viewport_width,
        viewport_height, visible_candidates, visible_capacity, visible_count,
        bucket_query_count, metrics);
}

bool stage_layer_transform_collect_visible(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count)
{
    return stage_layer_transform_collect_visible_with_metrics(
        view, transforms, camera_x, camera_y, viewport_width, viewport_height,
        visible_candidates, visible_capacity, visible_count,
        bucket_query_count, NULL);
}

bool stage_layer_transform_collect_visible_from_cameras_with_metrics(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    const stage_layer_transform_camera_t
        effective_cameras[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count,
    stage_layer_transform_metrics_t *metrics)
{
    if (!effective_cameras) {
        return false;
    }
    return stage_layer_transform_collect_visible_internal(
        view, transforms, effective_cameras, 0, 0, viewport_width,
        viewport_height, visible_candidates, visible_capacity, visible_count,
        bucket_query_count, metrics);
}

bool stage_layer_transform_collect_visible_from_cameras(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    const stage_layer_transform_camera_t
        effective_cameras[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count, uint32_t *bucket_query_count)
{
    return stage_layer_transform_collect_visible_from_cameras_with_metrics(
        view, transforms, effective_cameras, viewport_width, viewport_height,
        visible_candidates, visible_capacity, visible_count,
        bucket_query_count, NULL);
}
