#include "stage_layer_transform.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int16_t world_x;
    int16_t world_y;
    uint8_t layer;
    uint8_t padding;
} fixture_tile_t;

static int failures;

static void expect_true(bool value, const char *message)
{
    if (!value) {
        fprintf(stderr, "FAIL: %s\n", message);
        failures++;
        return;
    }
    printf("PASS: %s\n", message);
}

static void expect_u32(uint32_t actual, uint32_t expected, const char *message)
{
    if (actual != expected) {
        fprintf(stderr, "FAIL: %s (actual=%u expected=%u)\n",
                message, (unsigned)actual, (unsigned)expected);
        failures++;
        return;
    }
    printf("PASS: %s\n", message);
}

static bool expect_candidates(const uint16_t *actual, uint32_t actual_count,
                              const uint16_t *expected, uint32_t expected_count,
                              const char *message)
{
    if (actual_count != expected_count ||
        memcmp(actual, expected, expected_count * sizeof(*expected)) != 0) {
        fprintf(stderr, "FAIL: %s\n", message);
        failures++;
        return false;
    }
    printf("PASS: %s\n", message);
    return true;
}

static bool collect_reference(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_camera_t
        effective_cameras[STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    uint32_t viewport_width, uint32_t viewport_height,
    uint16_t *visible_candidates, uint32_t visible_capacity,
    uint32_t *visible_count)
{
    if (!view || !effective_cameras || !visible_count ||
        (visible_capacity != 0 && !visible_candidates)) {
        return false;
    }

    *visible_count = 0;
    for (uint32_t index = 0; index < view->tile_count; index++) {
        const uint8_t *record = view->tile_bytes + index * view->tile_stride;
        int16_t world_x;
        int16_t world_y;
        uint8_t layer;
        int screen_x;
        int screen_y;

        memcpy(&world_x, record + view->world_x_offset, sizeof(world_x));
        memcpy(&world_y, record + view->world_y_offset, sizeof(world_y));
        memcpy(&layer, record + view->layer_offset, sizeof(layer));
        if (layer >= STAGE_LAYER_TRANSFORM_LAYER_COUNT) {
            return false;
        }
        if (!stage_layer_transform_tile_screen_position_from_camera(
                &effective_cameras[layer], viewport_width, viewport_height,
                world_x, world_y, &screen_x, &screen_y)) {
            continue;
        }
        if (*visible_count >= visible_capacity) {
            return false;
        }
        visible_candidates[(*visible_count)++] = (uint16_t)index;
    }
    return true;
}

static void expect_collection_matches_reference(
    const stage_layer_transform_spatial_view_t *view,
    const stage_layer_transform_t transforms[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    const stage_layer_transform_camera_t effective_cameras[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT],
    int32_t camera_x, int32_t camera_y,
    uint32_t viewport_width, uint32_t viewport_height,
    uint32_t expected_queries, const char *label)
{
    uint16_t actual[16];
    uint16_t reference[16];
    uint32_t actual_count;
    uint32_t reference_count;
    uint32_t actual_queries;
    stage_layer_transform_metrics_t metrics = { 0 };

    expect_true(collect_reference(
                    view, effective_cameras, viewport_width, viewport_height,
                    reference, sizeof(reference) / sizeof(reference[0]),
                    &reference_count),
                label);
    expect_true(stage_layer_transform_collect_visible_from_cameras_with_metrics(
                    view, transforms, effective_cameras, viewport_width,
                    viewport_height, actual,
                    sizeof(actual) / sizeof(actual[0]), &actual_count,
                    &actual_queries, &metrics),
                label);
    expect_candidates(actual, actual_count, reference, reference_count, label);
    expect_u32(actual_queries, expected_queries, label);

    expect_true(stage_layer_transform_collect_visible(
                    view, transforms, camera_x, camera_y, viewport_width,
                    viewport_height, actual,
                    sizeof(actual) / sizeof(actual[0]), &actual_count,
                    &actual_queries),
                label);
    expect_candidates(actual, actual_count, reference, reference_count, label);
    expect_u32(actual_queries, expected_queries, label);
}

int main(void)
{
    stage_layer_transform_t transforms[STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    fixture_tile_t tiles[] = {
        { 20, 20, 0, 0 },
        { 255, 20, 0, 0 },
        { 256, 20, 1, 0 },
        { 300, 20, 1, 0 },
        { 500, 20, 2, 0 },
        { 20, 255, 2, 0 },
        { 20, 256, 0, 0 },
        { 400, 300, 1, 0 },
        { 420, 20, 0, 0 },
    };
    /* Bucket 0 contains 0,1,5; bucket 1 contains 2,3,4,5,8;
     * bucket 2 contains 6; bucket 3 contains 7.  Candidate 5 is repeated
     * across buckets to exercise merge-time deduplication. */
    const uint16_t spatial_indices[] = { 0, 1, 5, 2, 3, 4, 5, 8, 6, 7 };
    const uint32_t bucket_offsets[] = { 0, 3, 8, 9, 10 };
    stage_layer_transform_spatial_view_t view = {
        .tile_bytes = (const uint8_t *)tiles,
        .tile_count = sizeof(tiles) / sizeof(tiles[0]),
        .tile_stride = sizeof(tiles[0]),
        .world_x_offset = offsetof(fixture_tile_t, world_x),
        .world_y_offset = offsetof(fixture_tile_t, world_y),
        .layer_offset = offsetof(fixture_tile_t, layer),
        .spatial_indices = spatial_indices,
        .spatial_index_count = sizeof(spatial_indices) / sizeof(spatial_indices[0]),
        .bucket_offsets = bucket_offsets,
        .bucket_count_x = 2,
        .bucket_count_y = 2,
        .bucket_size = 256,
    };
    stage_layer_transform_camera_t effective_cameras[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    int screen_x;
    int screen_y;

    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_identity(&transforms[layer]);
    }
    expect_true(!stage_layer_transform_any_nonidentity(transforms),
                "identity transform set is recognized");
    expect_true(stage_layer_transform_tile_screen_position(
                    &transforms[0], 400, 0, 320, 240, 420, 20,
                    &screen_x, &screen_y) && screen_x == 20 && screen_y == 20,
                "layer 0 identity screen coordinates are unchanged");
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &transforms[layer], 0, 0, &effective_cameras[layer]);
    }
    expect_collection_matches_reference(
        &view, transforms, effective_cameras, 0, 0, 320, 240, 2,
        "identity candidates preserve canonical order and deduplicate");

    /* Layer 1 is deliberately nonidentity but resolves to the same effective
     * camera as layer 0.  Layer 2 has a distinct parallax camera. */
    transforms[1].anchor_x = 1;
    transforms[1].anchor_y = 1;
    transforms[2].x_scale_fp = STAGE_LAYER_TRANSFORM_FIXED_ONE / 2;
    transforms[2].y_scale_fp = STAGE_LAYER_TRANSFORM_FIXED_ONE / 2;
    expect_true(stage_layer_transform_any_nonidentity(transforms),
                "nonidentity transform is detected");
    expect_true(stage_layer_transform_camera_x(&transforms[2], 400) == 200,
                "fixed-point layer camera transform is deterministic");
    expect_true(stage_layer_transform_camera_x(&transforms[2], -401) == -201,
                "fixed-point negative rounding is deterministic");
    expect_true(stage_layer_transform_tile_screen_position(
                    &transforms[2], 400, 0, 320, 240, 500, 20,
                    &screen_x, &screen_y) && screen_x == 300 && screen_y == 20,
                "nonidentity layer screen coordinates use transformed camera");
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &transforms[layer], 128, 0, &effective_cameras[layer]);
    }
    expect_collection_matches_reference(
        &view, transforms, effective_cameras, 128, 0, 320, 240, 4,
        "horizontal scrolling shares layer 0 and 1 bucket queries");
    expect_u32(effective_cameras[0].x, effective_cameras[1].x,
               "horizontal scrolling keeps matching effective cameras grouped");

    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &transforms[layer], 0, 128, &effective_cameras[layer]);
    }
    expect_collection_matches_reference(
        &view, transforms, effective_cameras, 0, 128, 320, 240, 8,
        "vertical scrolling preserves candidates across bucket boundaries");

    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &transforms[layer], 128, 128, &effective_cameras[layer]);
    }
    expect_collection_matches_reference(
        &view, transforms, effective_cameras, 128, 128, 320, 240, 8,
        "diagonal scrolling preserves canonical candidate ordering");

    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &transforms[layer], 256, 256, &effective_cameras[layer]);
    }
    expect_collection_matches_reference(
        &view, transforms, effective_cameras, 256, 256, 320, 240, 5,
        "exact spatial bucket boundaries remain clipped correctly");

    tiles[3].world_x = 500;
    tiles[2].layer = 0;
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &transforms[layer], 128, 0, &effective_cameras[layer]);
    }
    expect_collection_matches_reference(
        &view, transforms, effective_cameras, 128, 0, 320, 240, 4,
        "dynamic tile metadata changes stay in canonical order");
    tiles[3].world_x = 300;
    tiles[2].layer = 1;

    {
        const uint32_t invalid_offsets[] = { 0, 3, 11, 9, 10 };
        stage_layer_transform_spatial_view_t invalid_view = view;
        uint16_t candidates[16];
        uint32_t candidate_count;
        uint32_t query_count;
        invalid_view.bucket_offsets = invalid_offsets;
        expect_true(!stage_layer_transform_collect_visible_from_cameras(
                        &invalid_view, transforms, effective_cameras, 320, 240,
                        candidates, sizeof(candidates) / sizeof(candidates[0]),
                        &candidate_count, &query_count),
                    "invalid spatial index takes the renderer fallback path");
    }

    stage_layer_transform_effective_camera(
        &transforms[1], 400, 0, &effective_cameras[1]);
    expect_true(stage_layer_transform_tile_screen_position_from_camera(
                    &effective_cameras[1], 320, 240, 500, 20,
                    &screen_x, &screen_y) && screen_x == 100 && screen_y == 20,
                "cached layer screen coordinates match uncached transform");
    expect_true(!stage_layer_transform_tile_screen_position(
                    &transforms[0], 400, 0, 320, 240, 20, 300,
                    &screen_x, &screen_y),
                "identity culling excludes an offscreen tile");

    return failures == 0 ? 0 : 1;
}
