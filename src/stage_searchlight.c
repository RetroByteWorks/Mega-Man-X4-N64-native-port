#include "stage_searchlight.h"

#include "stage_layer_transform.h"

#include <libdragon.h>

#ifndef STAGE_SEARCHLIGHT_MOVEMENT
#define STAGE_SEARCHLIGHT_MOVEMENT 1
#endif

#ifndef STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC
#define STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC 0
#endif

#define STAGE_SEARCHLIGHT_EFFECT_ID 7u
#define STAGE_SEARCHLIGHT_QUAD_ID 0u
#define STAGE_SEARCHLIGHT_ALPHA 128u
#define STAGE_SEARCHLIGHT_FIXED_SHIFT 16
#define STAGE_SEARCHLIGHT_FIXED_ONE (1 << STAGE_SEARCHLIGHT_FIXED_SHIFT)
#define STAGE_SEARCHLIGHT_MARGIN 0x20
#define STAGE_SEARCHLIGHT_RNG_SEED 0x534C3037u

typedef struct {
    uint8_t type;
    uint8_t bg_offset;
    int16_t x;
    int16_t y;
} stage_searchlight_spawner_t;

typedef struct {
    int16_t vertices[8];
    uint16_t extent;
} stage_searchlight_shape_t;

/* Original ST00_00 table, excluding the PS1 0xFF sentinel. */
static const stage_searchlight_spawner_t st00_searchlight_spawners[
    STAGE_SEARCHLIGHT_COUNT] = {
    { 0, 0, 1072, 512 },
    { 0, 0, 2457, 512 },
    { 2, 2,    0, 512 },
    { 3, 2,  245, 512 },
    { 2, 2, 738, 512 },
    { 2, 2, 1093, 512 },
    { 3, 2, 1712, 512 },
    { 4, 2,  128, 336 },
    { 4, 2,  736, 336 },
    { 5, 2, 1136, 336 },
    { 4, 2, 1696, 336 },
};

/* Original quad_00_search_light.c shape data, in vertex order 0, 1, 2, 3. */
static const stage_searchlight_shape_t st00_searchlight_shapes[6] = {
    { {    0, -0x100,  0x80, -0x100,  0x28, 0, 0, 0 }, 0x60 },
    { { -0x80, -0x100,    0, -0x100,  0x28, 0, 0, 0 }, 0x60 },
    { {    0, -0x100,  0x50, -0x100,  0x10, 0, 0, 0 }, 0x80 },
    { { -0x50, -0x100,    0, -0x100,  0x10, 0, 0, 0 }, 0x80 },
    { {    0,  -0x50, 0x10,  -0x50,   0x2, 0, 0, 0 }, 0x30 },
    { {  -0x10, -0x50,   0,  -0x50,   0x2, 0, 0, 0 }, 0x30 },
};

/* Original non-Saturn PS1 direct color words. */
static const uint16_t st00_searchlight_colors[3] = {
    0x33FF, 0x179E, 0x0E9C,
};

static const int32_t searchlight_speeds[3] = {
    0x28000, 0x20000, 0x10000,
};

#if STAGE_SEARCHLIGHT_MOVEMENT
static const int32_t searchlight_accels[3] = {
    0x2000, 0x1000, 0x0400,
};
#endif

static uint8_t expand_5_to_8(uint8_t value)
{
    return (uint8_t)(value * 8u + (value >> 2));
}

static color_t searchlight_color(uint16_t ps1_word)
{
    uint8_t red = (uint8_t)(ps1_word & 0x1Fu);
    uint8_t green = (uint8_t)((ps1_word >> 5) & 0x1Fu);
    uint8_t blue = (uint8_t)((ps1_word >> 10) & 0x1Fu);

    return RGBA32(expand_5_to_8(red), expand_5_to_8(green),
                  expand_5_to_8(blue), STAGE_SEARCHLIGHT_ALPHA);
}

static int32_t searchlight_layer_camera_x(uint8_t bg_offset, int32_t camera_x)
{
    stage_layer_transform_t transform;

    stage_layer_transform_identity(&transform);
    if (bg_offset == 2) {
        transform.x_scale_fp = STAGE_LAYER_TRANSFORM_FIXED_ONE / 2;
    }
    return stage_layer_transform_camera_x(&transform, camera_x);
}

static void searchlight_effective_camera(uint8_t bg_offset,
                                         int32_t camera_x, int32_t camera_y,
                                         int32_t *effective_x,
                                         int32_t *effective_y)
{
    if (effective_x) {
        *effective_x = searchlight_layer_camera_x(bg_offset, camera_x);
    }
    if (effective_y) {
        *effective_y = camera_y;
    }
}

static int32_t searchlight_fixed_hi(int32_t value)
{
    return value >> STAGE_SEARCHLIGHT_FIXED_SHIFT;
}

static uint32_t searchlight_random(stage_searchlight_t *searchlight)
{
    uint32_t value = searchlight->random_state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    searchlight->random_state = value;
    return value;
}

static void searchlight_reset_beam(stage_searchlight_t *searchlight,
                                   uint32_t index)
{
    const stage_searchlight_spawner_t *spawner =
        &st00_searchlight_spawners[index];
    const stage_searchlight_shape_t *shape =
        &st00_searchlight_shapes[spawner->type];
    stage_searchlight_beam_state_t *beam = &searchlight->beams[index];
    int32_t speed = searchlight_speeds[spawner->type >> 1];

    if ((searchlight_random(searchlight) & 3u) == 0) {
        speed += 0x4000;
    }

    *beam = (stage_searchlight_beam_state_t){
        .top_x_fp = (int32_t)shape->vertices[0] * STAGE_SEARCHLIGHT_FIXED_ONE,
        .velocity_fp = speed,
        .base_speed_fp = speed,
        .active = 1,
    };
}

#if STAGE_SEARCHLIGHT_MOVEMENT
static bool searchlight_on_screen(int value, int extent, int viewport)
{
    /* Matches the PS1 ON_SCREEN_X/Y unsigned comparison. */
    uint16_t left = (uint16_t)(value + extent);
    uint16_t right = (uint16_t)(extent + extent + viewport);
    return left < right;
}

static bool searchlight_visible_at(const stage_searchlight_t *searchlight,
                                   uint32_t index,
                                   const int32_t camera_x[3],
                                   const int32_t camera_y[3])
{
    const stage_searchlight_spawner_t *spawner =
        &st00_searchlight_spawners[index];
    const stage_searchlight_shape_t *shape =
        &st00_searchlight_shapes[spawner->type];
    const stage_searchlight_beam_state_t *beam =
        &searchlight->beams[index];
    int top_x = searchlight_fixed_hi(beam->top_x_fp);
    int width = shape->vertices[2] - shape->vertices[0];
    int height = shape->vertices[7] - shape->vertices[1];
    int x = (int)spawner->x - (int)camera_x[spawner->bg_offset];
    int y = (int)spawner->y - (int)camera_y[spawner->bg_offset];
    int x2 = x + top_x + (width >> 1);
    int y2 = y + shape->vertices[1] + (height >> 1);

    if (width < 0) {
        width = -width;
    }
    if (height < 0) {
        height = -height;
    }

    return (searchlight_on_screen(x, width,
                                 STAGE_SEARCHLIGHT_VIEWPORT_WIDTH) &&
            searchlight_on_screen(y, height,
                                 STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT)) ||
           (searchlight_on_screen(x2, width,
                                 STAGE_SEARCHLIGHT_VIEWPORT_WIDTH) &&
            searchlight_on_screen(y2, height,
                                 STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT));
}

static bool searchlight_inside_rect(const stage_searchlight_spawner_t *spawner,
                                    int32_t x_min, int32_t x_max,
                                    int32_t y_min, int32_t y_max,
                                    uint8_t bg_offset)
{
    return spawner->bg_offset == bg_offset &&
           spawner->x > x_min && spawner->x < x_max &&
           spawner->y > y_min && spawner->y < y_max;
}

static void searchlight_activate_in_rect(stage_searchlight_t *searchlight,
                                         uint8_t bg_offset,
                                         int32_t x_min, int32_t x_max,
                                         int32_t y_min, int32_t y_max)
{
    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        if (!searchlight->beams[index].active &&
            searchlight_inside_rect(&st00_searchlight_spawners[index],
                                    x_min, x_max, y_min, y_max, bg_offset)) {
            searchlight_reset_beam(searchlight, index);
        }
    }
}

static void searchlight_activate_initial(stage_searchlight_t *searchlight,
                                         const int32_t camera_x[3],
                                         const int32_t camera_y[3])
{
    for (uint8_t bg_offset = 0; bg_offset <= 2; bg_offset += 2) {
        searchlight_activate_in_rect(
            searchlight, bg_offset,
            camera_x[bg_offset] - 0x30, camera_x[bg_offset] + 0x170,
            camera_y[bg_offset] - 0x30, camera_y[bg_offset] + 0x120);
    }
}

static void searchlight_activate_edges(stage_searchlight_t *searchlight,
                                       const int32_t previous_x[3],
                                       const int32_t previous_y[3],
                                       const int32_t current_x[3],
                                       const int32_t current_y[3])
{
    for (uint8_t bg_offset = 0; bg_offset <= 2; bg_offset += 2) {
        int32_t x = current_x[bg_offset];
        int32_t y = current_y[bg_offset];

        if (previous_x[bg_offset] < x) {
            searchlight_activate_in_rect(searchlight, bg_offset,
                                         x + 0x130, x + 0x190,
                                         y - 0x50, y + 0x140);
        } else if (previous_x[bg_offset] > x) {
            searchlight_activate_in_rect(searchlight, bg_offset,
                                         x - 0x50, x - 0x10,
                                         y - 0x50, y + 0x140);
        }
        if (previous_y[bg_offset] < y) {
            searchlight_activate_in_rect(searchlight, bg_offset,
                                         x - 0x50, x + 0x190,
                                         y + 0x100, y + 0x140);
        } else if (previous_y[bg_offset] > y) {
            searchlight_activate_in_rect(searchlight, bg_offset,
                                         x - 0x50, x + 0x190,
                                         y - 0x50, y - 0x10);
        }
    }
}

static void searchlight_update_beam(stage_searchlight_t *searchlight,
                                    uint32_t index)
{
    const stage_searchlight_spawner_t *spawner =
        &st00_searchlight_spawners[index];
    const stage_searchlight_shape_t *shape =
        &st00_searchlight_shapes[spawner->type];
    stage_searchlight_beam_state_t *beam = &searchlight->beams[index];
    int32_t origin = shape->vertices[0];
    int32_t extent = shape->extent;
    int32_t margin = STAGE_SEARCHLIGHT_MARGIN;
    uint8_t direction = beam->direction;

    if (beam->pause_timer != 0) {
        beam->pause_timer--;
        return;
    }

    /* The original also advances unused x/y accumulators before applying
     * velocity. Only the resulting upper-edge movement is observable here. */
    beam->velocity_fp += beam->acceleration_fp;
    beam->top_x_fp += beam->velocity_fp;

    switch (beam->movement_state) {
    case 0:
        if (!direction && searchlight_fixed_hi(beam->top_x_fp) >=
                extent + origin - margin) {
            beam->acceleration_fp = -searchlight_accels[spawner->type >> 1];
            beam->movement_state = 1;
        } else if (direction && searchlight_fixed_hi(beam->top_x_fp) <=
                   origin + margin - extent) {
            beam->acceleration_fp = searchlight_accels[spawner->type >> 1];
            beam->movement_state = 1;
        }
        break;
    case 1:
        if (!direction) {
            if (beam->velocity_fp <= 0x7FFF) {
                beam->velocity_fp = 0x8000;
                beam->acceleration_fp = 0;
            }
            if (searchlight_fixed_hi(beam->top_x_fp) >= origin + extent) {
                beam->movement_state = 2;
                beam->acceleration_fp = 0;
                beam->velocity_fp = 0;
                beam->top_x_fp = (origin + extent) *
                    STAGE_SEARCHLIGHT_FIXED_ONE;
                beam->pause_timer = (uint8_t)(searchlight_random(searchlight) & 7u);
                beam->direction ^= 1u;
            }
        } else {
            if (beam->velocity_fp >= -0x7FFF) {
                beam->velocity_fp = -0x8000;
                beam->acceleration_fp = 0;
            }
            if (searchlight_fixed_hi(beam->top_x_fp) <= origin - extent) {
                beam->movement_state = 2;
                beam->acceleration_fp = 0;
                beam->velocity_fp = 0;
                beam->top_x_fp = (origin - extent) *
                    STAGE_SEARCHLIGHT_FIXED_ONE;
                beam->pause_timer = (uint8_t)(searchlight_random(searchlight) & 7u);
                beam->direction ^= 1u;
            }
        }
        break;
    case 2:
        beam->acceleration_fp = beam->direction
            ? -searchlight_accels[spawner->type >> 1]
            : searchlight_accels[spawner->type >> 1];
        beam->movement_state = 3;
        beam->base_speed_fp = -beam->base_speed_fp;
        break;
    case 3:
        if ((!direction && searchlight_fixed_hi(beam->top_x_fp) >=
                 origin + margin - extent) ||
            (direction && searchlight_fixed_hi(beam->top_x_fp) <=
                 extent + origin - margin)) {
            beam->acceleration_fp = 0;
            beam->movement_state = 0;
            beam->velocity_fp = beam->base_speed_fp;
        }
        break;
    default:
        beam->movement_state = 0;
        beam->acceleration_fp = 0;
        break;
    }
}
#endif

void stage_searchlight_init(stage_searchlight_t *searchlight)
{
    if (!searchlight) {
        return;
    }

    *searchlight = (stage_searchlight_t){
        .random_state = STAGE_SEARCHLIGHT_RNG_SEED,
        .initialized = true,
    };
    stage_searchlight_set_camera(searchlight,
                                 STAGE_SEARCHLIGHT_DEFAULT_CAMERA_X,
                                 STAGE_SEARCHLIGHT_DEFAULT_CAMERA_Y);
    for (uint8_t bg_offset = 0; bg_offset < 3; bg_offset++) {
        searchlight->simulation_camera_x[bg_offset] =
            searchlight->render_camera_x[bg_offset];
        searchlight->simulation_camera_y[bg_offset] =
            searchlight->render_camera_y[bg_offset];
        searchlight->previous_simulation_camera_x[bg_offset] =
            searchlight->simulation_camera_x[bg_offset];
        searchlight->previous_simulation_camera_y[bg_offset] =
            searchlight->simulation_camera_y[bg_offset];
    }
#if STAGE_SEARCHLIGHT_MOVEMENT
    searchlight_activate_initial(searchlight,
                                 searchlight->simulation_camera_x,
                                 searchlight->simulation_camera_y);
#else
    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        searchlight_reset_beam(searchlight, index);
    }
#endif

    debugf("stage searchlight: %s ST00_00 effect=%u quad=%u count=%u "
           "ordering=provisional\n",
#if STAGE_SEARCHLIGHT_MOVEMENT
           "moving",
#else
           "control",
#endif
           STAGE_SEARCHLIGHT_EFFECT_ID, STAGE_SEARCHLIGHT_QUAD_ID,
           STAGE_SEARCHLIGHT_COUNT);
}

void stage_searchlight_set_camera(stage_searchlight_t *searchlight,
                                  int16_t camera_world_x,
                                  int16_t camera_world_y)
{
    if (!searchlight) {
        return;
    }
    for (uint8_t bg_offset = 0; bg_offset < 3; bg_offset++) {
        searchlight_effective_camera(
            bg_offset, camera_world_x, camera_world_y,
            &searchlight->render_camera_x[bg_offset],
            &searchlight->render_camera_y[bg_offset]);
    }
}

void stage_searchlight_simulation_tick(stage_searchlight_t *searchlight,
                                       int16_t camera_world_x,
                                       int16_t camera_world_y)
{
    if (!searchlight || !searchlight->initialized) {
        return;
    }

    int32_t current_x[3];
    int32_t current_y[3];
    for (uint8_t bg_offset = 0; bg_offset < 3; bg_offset++) {
        searchlight_effective_camera(
            bg_offset, camera_world_x, camera_world_y,
            &current_x[bg_offset], &current_y[bg_offset]);
    }

#if STAGE_SEARCHLIGHT_MOVEMENT
    searchlight_activate_edges(
        searchlight, searchlight->previous_simulation_camera_x,
        searchlight->previous_simulation_camera_y, current_x, current_y);
    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        if (!searchlight->beams[index].active) {
            continue;
        }
        searchlight_update_beam(searchlight, index);
        if (!searchlight_visible_at(searchlight, index, current_x, current_y)) {
            searchlight->beams[index].active = 0;
            searchlight->beams[index].movement_state = 0;
            searchlight->beams[index].acceleration_fp = 0;
        }
    }
#else
    (void)current_x;
    (void)current_y;
#endif

    for (uint8_t bg_offset = 0; bg_offset < 3; bg_offset++) {
        searchlight->previous_simulation_camera_x[bg_offset] =
            searchlight->simulation_camera_x[bg_offset];
        searchlight->previous_simulation_camera_y[bg_offset] =
            searchlight->simulation_camera_y[bg_offset];
        searchlight->simulation_camera_x[bg_offset] = current_x[bg_offset];
        searchlight->simulation_camera_y[bg_offset] = current_y[bg_offset];
    }
}

static bool searchlight_intersects_viewport(const stage_searchlight_t *renderer,
                                            uint32_t index)
{
    const stage_searchlight_spawner_t *spawner =
        &st00_searchlight_spawners[index];
    const stage_searchlight_shape_t *shape =
        &st00_searchlight_shapes[spawner->type];
    const stage_searchlight_beam_state_t *beam = &renderer->beams[index];
    int delta = searchlight_fixed_hi(beam->top_x_fp) - shape->vertices[0];
    int left = (int)spawner->x - (int)renderer->render_camera_x[spawner->bg_offset];
    int top = (int)spawner->y - (int)renderer->render_camera_y[spawner->bg_offset];
    int min_x = left + shape->vertices[0] + delta;
    int max_x = left + shape->vertices[2] + delta;
    int min_y = top + shape->vertices[1];
    int max_y = top + shape->vertices[5];

    if (min_x > max_x) {
        int swap = min_x;
        min_x = max_x;
        max_x = swap;
    }
    if (min_y > max_y) {
        int swap = min_y;
        min_y = max_y;
        max_y = swap;
    }
    return max_x > 0 && min_x < (int)STAGE_SEARCHLIGHT_VIEWPORT_WIDTH &&
           max_y > 0 && min_y < (int)STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT;
}

static void draw_searchlight_quad(const stage_searchlight_t *renderer,
                                  uint32_t index, color_t color)
{
    const stage_searchlight_spawner_t *spawner =
        &st00_searchlight_spawners[index];
    const stage_searchlight_shape_t *shape =
        &st00_searchlight_shapes[spawner->type];
    const stage_searchlight_beam_state_t *beam = &renderer->beams[index];
    int delta = searchlight_fixed_hi(beam->top_x_fp) - shape->vertices[0];
    int origin_x = (int)spawner->x -
                   (int)renderer->render_camera_x[spawner->bg_offset];
    int origin_y = (int)spawner->y -
                   (int)renderer->render_camera_y[spawner->bg_offset];
    float vertex0[2] = {
        (float)(origin_x + shape->vertices[0] + delta),
        (float)(origin_y + shape->vertices[1]),
    };
    float vertex1[2] = {
        (float)(origin_x + shape->vertices[2] + delta),
        (float)(origin_y + shape->vertices[3]),
    };
    float vertex2[2] = {
        (float)(origin_x + shape->vertices[4]),
        (float)(origin_y + shape->vertices[5]),
    };
    float vertex3[2] = {
        (float)(origin_x + shape->vertices[6]),
        (float)(origin_y + shape->vertices[7]),
    };

    /*
     * The PS1 POLY_F4 fields are A=0, B=1, C=3, D=2: the top edge is
     * A-B and the bottom edge is C-D.  Split that perimeter along A-D.
     * The previous A-B-C / A-C-D split put both triangles on the same side
     * of A-C, so their interiors overlapped and blended twice.
     */
    rdpq_set_prim_color(color);
    rdpq_triangle(&TRIFMT_FILL, vertex0, vertex1, vertex2);
    rdpq_triangle(&TRIFMT_FILL, vertex0, vertex2, vertex3);
}

static stage_searchlight_ordering_lane_t searchlight_ordering_lane(
    uint32_t index)
{
    if (index < 2u) {
        return STAGE_SEARCHLIGHT_ORDERING_SLOT_3;
    }
    if (index < 7u) {
        return STAGE_SEARCHLIGHT_ORDERING_SLOT_9;
    }
    return STAGE_SEARCHLIGHT_ORDERING_SLOT_10;
}

void stage_searchlight_draw_lane(
    const stage_searchlight_t *searchlight,
    stage_searchlight_ordering_lane_t lane)
{
    if (!searchlight || !searchlight->initialized) {
        return;
    }

    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_alphacompare(0);

    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        if (searchlight_ordering_lane(index) != lane) {
            continue;
        }
        if (!searchlight->beams[index].active ||
            !searchlight_intersects_viewport(searchlight, index)) {
            continue;
        }
        const stage_searchlight_spawner_t *spawner =
            &st00_searchlight_spawners[index];
        draw_searchlight_quad(
            searchlight, index,
            searchlight_color(st00_searchlight_colors[spawner->type >> 1]));
    }

    rdpq_mode_pop();
}

void stage_searchlight_draw_group(
    const stage_searchlight_t *searchlight,
    stage_searchlight_draw_group_t group)
{
    if (group == STAGE_SEARCHLIGHT_GROUP_FOREGROUND) {
        stage_searchlight_draw_lane(
            searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_3);
        return;
    }

    /* Compatibility wrapper for callers that still request the broad
     * background group.  Gameplay uses lane boundaries instead, so this
     * wrapper is not part of the production stage submission path. */
    stage_searchlight_draw_lane(
        searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_10);
    stage_searchlight_draw_lane(
        searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_9);
}

void stage_searchlight_draw_background(const stage_searchlight_t *searchlight)
{
    stage_searchlight_draw_group(
        searchlight, STAGE_SEARCHLIGHT_GROUP_BACKGROUND);
}

void stage_searchlight_draw_foreground(const stage_searchlight_t *searchlight)
{
    stage_searchlight_draw_group(
        searchlight, STAGE_SEARCHLIGHT_GROUP_FOREGROUND);
}

void stage_searchlight_draw_record_id_diagnostic(
    const stage_searchlight_t *searchlight)
{
#if STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC
    if (!searchlight || !searchlight->initialized) {
        return;
    }

    for (uint32_t index = 0; index < STAGE_SEARCHLIGHT_COUNT; index++) {
        if (!searchlight->beams[index].active ||
            !searchlight_intersects_viewport(searchlight, index)) {
            continue;
        }

        const stage_searchlight_spawner_t *spawner =
            &st00_searchlight_spawners[index];
        int x = (int)spawner->x -
                (int)searchlight->render_camera_x[spawner->bg_offset];
        int y = (int)spawner->y -
                (int)searchlight->render_camera_y[spawner->bg_offset] - 10;

        /* Keep an off-screen anchor label visible without changing the beam
         * projection or its draw path. The label remains near the anchor. */
        if (x < 0) {
            x = 0;
        } else if (x > (int)STAGE_SEARCHLIGHT_VIEWPORT_WIDTH - 80) {
            x = (int)STAGE_SEARCHLIGHT_VIEWPORT_WIDTH - 80;
        }
        if (y < 0) {
            y = 0;
        } else if (y > (int)STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT - 10) {
            y = (int)STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT - 10;
        }

        rdpq_text_printf(NULL, STAGE_SEARCHLIGHT_RECORD_ID_FONT, x, y,
                         "SL%u T%u B%u", (unsigned)index,
                         (unsigned)spawner->type,
                         (unsigned)spawner->bg_offset);
    }
#else
    (void)searchlight;
#endif
}
