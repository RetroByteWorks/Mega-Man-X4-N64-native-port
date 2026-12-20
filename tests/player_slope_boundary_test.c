#include "player_simulation.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <assert.h>

#undef assert
static void test_assert_failed(const char *expression, int line)
{
    char message[192];
    int length = snprintf(message, sizeof(message),
                          "slope boundary assertion failed: %s (line %d)\n",
                          expression, line);
    write(2, message, (size_t)length);
    abort();
}
#define assert(expression) do { \
    if (!(expression)) { \
        test_assert_failed(#expression, __LINE__); \
    } \
} while (0)

#define STG0_HEADER_SIZE 128u
#define STG0_SECTION_DIRECTORY_OFFSET 0x40u
#define TEST_STAGE_PATH "filesystem/stages/ST00_00_X.stg"
#define TEST_PLAYER_WIDTH 48
#define TEST_PLAYER_HEIGHT 49

static uint8_t *test_stage_bytes;
static stage_asset_t test_stage;

static uint16_t read_be16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t read_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) |
           ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) |
           data[3];
}

static uint16_t read_le16(const uint8_t *data)
{
    return (uint16_t)(data[0] | ((uint16_t)data[1] << 8));
}

static uint32_t read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] |
           ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

static void load_test_stage(void)
{
    FILE *file = fopen(TEST_STAGE_PATH, "rb");
    long file_size;
    size_t read_size;
    uint32_t layer_offset;
    uint32_t block_offset;
    uint32_t descriptor_offset;

    assert(file != NULL);
    assert(fseek(file, 0, SEEK_END) == 0);
    file_size = ftell(file);
    assert(file_size > (long)STG0_HEADER_SIZE);
    assert(fseek(file, 0, SEEK_SET) == 0);

    test_stage_bytes = malloc((size_t)file_size);
    assert(test_stage_bytes != NULL);
    read_size = fread(test_stage_bytes, 1, (size_t)file_size, file);
    assert(fclose(file) == 0);
    assert(read_size == (size_t)file_size);
    assert(memcmp(test_stage_bytes, "STG0", 4) == 0);

    layer_offset = read_be32(test_stage_bytes +
                             STG0_SECTION_DIRECTORY_OFFSET + 0 * 8);
    block_offset = read_be32(test_stage_bytes +
                             STG0_SECTION_DIRECTORY_OFFSET + 2 * 8);
    descriptor_offset = read_be32(test_stage_bytes +
                                  STG0_SECTION_DIRECTORY_OFFSET + 3 * 8);
    test_stage = (stage_asset_t){
        .buffer = test_stage_bytes,
        .size = (uint32_t)file_size,
        .stage_index = read_be16(test_stage_bytes + 0x10),
        .substage = test_stage_bytes[0x12],
        .layer_count = test_stage_bytes[0x18],
        .layout_width = read_be16(test_stage_bytes + 0x14),
        .layout_height = read_be16(test_stage_bytes + 0x16),
        .block_side = test_stage_bytes[0x19],
        .tile_side = test_stage_bytes[0x1A],
        .block_count = read_be16(test_stage_bytes + 0x24),
        .descriptor_count = read_be16(test_stage_bytes + 0x22),
        .layer_maps = test_stage_bytes + layer_offset,
        .blocks = test_stage_bytes + block_offset,
        .descriptors = test_stage_bytes + descriptor_offset,
    };
}

static void unload_test_stage(void)
{
    free(test_stage_bytes);
    test_stage_bytes = NULL;
    memset(&test_stage, 0, sizeof(test_stage));
}

uint8_t stage_asset_layer_map(const stage_asset_t *asset, uint32_t layer,
                              uint32_t block_x, uint32_t block_y)
{
    return asset->layer_maps[layer * STG0_LAYOUT_WIDTH * STG0_LAYOUT_HEIGHT +
                             block_y * STG0_LAYOUT_WIDTH + block_x];
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset, uint32_t block,
                                uint32_t tile_x, uint32_t tile_y)
{
    size_t index = ((size_t)block * 16u * 16u) +
                   ((size_t)tile_y * 16u) + tile_x;
    return read_le16(asset->blocks + index * sizeof(uint16_t));
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset, uint32_t index)
{
    return read_le32(asset->descriptors + index * sizeof(uint32_t));
}

typedef struct {
    int x_fp;
    int y_fp;
    int vertical_velocity_fp;
    int grounded;
    int facing_left;
    AirAnimationState air_animation;
    int air_frame_index;
    int air_animation_ticks;
    int ground_dash_active;
    int ground_dash_direction;
    int ground_dash_started_with_direction;
    DashAnimationState dash_animation_state;
    int dash_animation_step;
    int dash_animation_ticks;
    int dash_animation_just_started;
    uint32_t last_dash_vblank_count;
    uint32_t ground_dash_dpad_activation_vblank_count;
    int ground_dash_velocity_fp;
    int ground_dash_ticks;
    int jump_wall_check_grace_ticks;
    WallMovementState wall_state;
    int wall_side;
    int wall_timer;
} test_player_t;

static player_simulation_state_t state_for(test_player_t *player)
{
    return (player_simulation_state_t){
        .player_x_fp = &player->x_fp,
        .player_y_fp = &player->y_fp,
        .vertical_velocity_fp = &player->vertical_velocity_fp,
        .grounded = &player->grounded,
        .facing_left = &player->facing_left,
        .air_animation = &player->air_animation,
        .air_frame_index = &player->air_frame_index,
        .air_animation_ticks = &player->air_animation_ticks,
        .ground_dash_active = &player->ground_dash_active,
        .ground_dash_direction = &player->ground_dash_direction,
        .ground_dash_started_with_direction =
            &player->ground_dash_started_with_direction,
        .dash_animation_state = &player->dash_animation_state,
        .dash_animation_step = &player->dash_animation_step,
        .dash_animation_ticks = &player->dash_animation_ticks,
        .dash_animation_just_started = &player->dash_animation_just_started,
        .last_dash_vblank_count = &player->last_dash_vblank_count,
        .ground_dash_dpad_activation_vblank_count =
            &player->ground_dash_dpad_activation_vblank_count,
        .ground_dash_velocity_fp = &player->ground_dash_velocity_fp,
        .ground_dash_ticks = &player->ground_dash_ticks,
        .jump_wall_check_grace_ticks = &player->jump_wall_check_grace_ticks,
        .wall_state = &player->wall_state,
        .wall_side = &player->wall_side,
        .wall_timer = &player->wall_timer,
    };
}

static player_simulation_config_t production_config(void)
{
    return (player_simulation_config_t){
        .jump_velocity_fp = -1488,
        .gravity_fp = 66,
        .jump_cut_strength_fp = 66,
        .max_fall_velocity_fp = 1664,
        .movement_speed = 2,
        .ground_dash_launch_velocity_fp = 1664,
        .ground_dash_deceleration_fp = 48,
        .ground_dash_min_velocity_fp = 1056,
        .ground_dash_duration_ticks = 30,
        .player_width = TEST_PLAYER_WIDTH,
        .player_height = TEST_PLAYER_HEIGHT,
        .player_world_max_x = STG0_LAYOUT_WIDTH * 16 * 16 - TEST_PLAYER_WIDTH,
        .ground_y_fp = 0,
    };
}

static void test_diagonal_row_boundary_preserves_ground_contact(void)
{
    const int initial_center_x = 3902;
    const int transition_center_x = 3904;
    const int failure_center_x = 3908;
    const int prior_surface_y = 463;
    stage_collision_bounds_t bounds;
    player_simulation_config_t config = production_config();
    player_simulation_input_t input;
    player_simulation_state_t state;
    test_player_t player = { 0 };
    int surface_y;
    uint8_t attribute;
    uint8_t current_row_attribute;
    uint8_t adjacent_row_attribute;

    stage_collision_bounds_for_character(CHARACTER_NORMAL_X, &bounds);
    player.x_fp = (initial_center_x - TEST_PLAYER_WIDTH / 2) * PHYSICS_ONE;
    player.y_fp = (prior_surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                   TEST_PLAYER_HEIGHT) * PHYSICS_ONE;
    player.grounded = 1;
    player.ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    player.wall_state = WALL_STATE_NONE;

    input = (player_simulation_input_t){
        .selected_character = CHARACTER_NORMAL_X,
        .move_right = 1,
        .moving = 1,
        .vblank_count = 1,
        .stage = &test_stage,
        .collision_bounds = &bounds,
        .collision_ready = 1,
    };
    state = state_for(&player);

    assert(stage_collision_find_ground(
        &test_stage, player.x_fp / PHYSICS_ONE, player.y_fp / PHYSICS_ONE,
        player.y_fp / PHYSICS_ONE, TEST_PLAYER_WIDTH, TEST_PLAYER_HEIGHT,
        &bounds, false, &surface_y, &attribute));
    assert(surface_y == prior_surface_y);
    assert(attribute == 8);
    assert(stage_collision_is_slope(5));

    current_row_attribute = stage_collision_attribute(
        &test_stage, transition_center_x, 448);
    adjacent_row_attribute = stage_collision_attribute(
        &test_stage, transition_center_x, 464);
    assert(current_row_attribute == 0);
    assert(adjacent_row_attribute == 5);

    player_simulation_tick(&state, &config, &input);
    assert(player.grounded);
    assert(player.x_fp / PHYSICS_ONE + TEST_PLAYER_WIDTH / 2 ==
           transition_center_x);
    assert(player.y_fp / PHYSICS_ONE ==
           464 + STAGE_COLLISION_VISUAL_FOOT_OFFSET - TEST_PLAYER_HEIGHT);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_NONE);

    player_simulation_tick(&state, &config, &input);
    assert(player.grounded);
    assert(player.x_fp / PHYSICS_ONE + TEST_PLAYER_WIDTH / 2 ==
           failure_center_x - 2);
    assert(player.y_fp / PHYSICS_ONE ==
           464 + STAGE_COLLISION_VISUAL_FOOT_OFFSET - TEST_PLAYER_HEIGHT);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_NONE);

    player_simulation_tick(&state, &config, &input);

    assert(player.x_fp / PHYSICS_ONE == failure_center_x -
           TEST_PLAYER_WIDTH / 2);
    assert(player.x_fp / PHYSICS_ONE + TEST_PLAYER_WIDTH / 2 ==
           failure_center_x);
    assert(player.y_fp / PHYSICS_ONE ==
           465 + STAGE_COLLISION_VISUAL_FOOT_OFFSET - TEST_PLAYER_HEIGHT);
    assert(player.grounded);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_NONE);
}

typedef struct {
    int direction;
    int center_before;
    int center_after;
    uint8_t horizontal_flags;
    int resolved_left;
    int actual_left;
    int support_found;
    int support_surface;
    uint8_t support_attribute;
    int selected_support_found;
    int selected_support_surface;
    uint8_t selected_support_attribute;
    int adjacent_candidate_found;
    int adjacent_candidate_surface;
    uint8_t adjacent_candidate_attribute;
    int neighboring_support_found;
    int neighboring_support_surface;
    int adjacent_support_delta;
    int neighboring_support_delta;
    int grounded_before;
    int grounded_after;
    AirAnimationState air_animation_before;
    AirAnimationState air_animation_after;
} actual_slope_trace_t;

static test_player_t actual_grounded_at(int center_x, int surface_y)
{
    test_player_t player = { 0 };
    player.x_fp = (center_x - TEST_PLAYER_WIDTH / 2) * PHYSICS_ONE;
    player.y_fp = (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                   TEST_PLAYER_HEIGHT) * PHYSICS_ONE;
    player.grounded = 1;
    player.ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    player.wall_state = WALL_STATE_NONE;
    return player;
}

static actual_slope_trace_t run_actual_direction_tick(test_player_t *player,
                                                       int direction,
                                                       int vblank)
{
    stage_collision_bounds_t bounds;
    player_simulation_config_t config = production_config();
    player_simulation_state_t state = state_for(player);
    player_simulation_input_t input = { 0 };
    actual_slope_trace_t trace = {
        .direction = direction,
        .center_before = player->x_fp / PHYSICS_ONE + TEST_PLAYER_WIDTH / 2,
        .grounded_before = player->grounded,
        .air_animation_before = player->air_animation,
    };
    int player_top = player->y_fp / PHYSICS_ONE;
    int candidate_left;
    int current_foot = player_top + TEST_PLAYER_HEIGHT -
                       STAGE_COLLISION_VISUAL_FOOT_OFFSET;
    int current_row = current_foot / 16;
    int center_x;
    int adjacent_row_y;
    int side_x;
    int side_left;
    int side_surface;
    uint8_t side_attribute;

    stage_collision_bounds_for_character(CHARACTER_NORMAL_X, &bounds);
    candidate_left = player->x_fp / PHYSICS_ONE + direction * 2;
    trace.resolved_left = candidate_left;
    trace.horizontal_flags = stage_collision_resolve_horizontal(
        &test_stage, &trace.resolved_left, player_top, TEST_PLAYER_WIDTH,
        TEST_PLAYER_HEIGHT, &bounds, direction * 2);

    trace.support_found = stage_collision_find_ground(
        &test_stage, trace.resolved_left, player_top, player_top,
        TEST_PLAYER_WIDTH, TEST_PLAYER_HEIGHT, &bounds, false,
        &trace.support_surface, &trace.support_attribute);

    center_x = trace.resolved_left + TEST_PLAYER_WIDTH / 2;
    adjacent_row_y = (current_row + 1) * 16;
    trace.adjacent_candidate_attribute = stage_collision_attribute(
        &test_stage, center_x, adjacent_row_y);
    if (stage_collision_is_ground(trace.adjacent_candidate_attribute) &&
        !stage_collision_is_slope(trace.adjacent_candidate_attribute)) {
        trace.adjacent_candidate_found = 1;
        trace.adjacent_candidate_surface = adjacent_row_y;
        trace.adjacent_support_delta = adjacent_row_y - current_foot;
    }

    side_x = center_x - bounds.half_width;
    side_left = side_x - TEST_PLAYER_WIDTH / 2;
    trace.neighboring_support_found = stage_collision_find_ground(
        &test_stage, side_left, player_top, player_top, TEST_PLAYER_WIDTH,
        TEST_PLAYER_HEIGHT, &bounds, false, &side_surface, &side_attribute);
    if (trace.neighboring_support_found) {
        int side_delta = side_surface - current_foot;
        trace.neighboring_support_delta = side_delta;
        if (side_delta >= -16 && side_delta <= 16) {
            trace.neighboring_support_surface = side_surface;
        } else {
            trace.neighboring_support_found = 0;
        }
    }

    input.selected_character = CHARACTER_NORMAL_X;
    input.move_left = direction < 0;
    input.move_right = direction > 0;
    input.moving = 1;
    input.vblank_count = (uint32_t)vblank;
    input.stage = &test_stage;
    input.collision_bounds = &bounds;
    input.collision_ready = 1;
    player_simulation_tick(&state, &config, &input);

    trace.actual_left = player->x_fp / PHYSICS_ONE;
    trace.center_after = trace.actual_left + TEST_PLAYER_WIDTH / 2;
    trace.grounded_after = player->grounded;
    trace.air_animation_after = player->air_animation;
    trace.selected_support_found = stage_collision_find_ground(
        &test_stage, trace.actual_left, player->y_fp / PHYSICS_ONE,
        player->y_fp / PHYSICS_ONE, TEST_PLAYER_WIDTH, TEST_PLAYER_HEIGHT,
        &bounds, false, &trace.selected_support_surface,
        &trace.selected_support_attribute);
    return trace;
}

static void print_actual_slope_trace(const actual_slope_trace_t *trace,
                                     int tick)
{
    printf("actual slope trace: tick=%d direction=%d center=%d->%d "
           "flags=0x%02x resolved_left=%d actual_left=%d "
           "support_pre=%d/%d attr=0x%02x support_post=%d/%d attr=0x%02x "
           "adjacent=%d/%d attr=0x%02x delta=%d "
           "neighbor=%d/%d delta=%d "
           "grounded=%d->%d air=%d->%d\n",
           tick, trace->direction, trace->center_before, trace->center_after,
           trace->horizontal_flags, trace->resolved_left, trace->actual_left,
           trace->support_found, trace->support_surface,
           trace->support_attribute, trace->selected_support_found,
           trace->selected_support_surface,
           trace->selected_support_attribute,
           trace->adjacent_candidate_found,
           trace->adjacent_candidate_surface,
           trace->adjacent_candidate_attribute,
           trace->adjacent_support_delta,
           trace->neighboring_support_found,
           trace->neighboring_support_surface,
           trace->neighboring_support_delta,
           trace->grounded_before,
           trace->grounded_after, trace->air_animation_before,
           trace->air_animation_after);
}

static void test_actual_descending_slope_to_flat_trace(void)
{
    test_player_t player = actual_grounded_at(4348, 575);
    int flat_support_seen = 0;

    for (int tick = 1; tick <= 8; tick++) {
        actual_slope_trace_t trace = run_actual_direction_tick(&player, 1,
                                                                tick);
        print_actual_slope_trace(&trace, tick);
        assert(trace.horizontal_flags == 0);
        assert(trace.actual_left == trace.resolved_left);
        assert(trace.grounded_after);
        assert(trace.air_animation_after == AIR_ANIMATION_NONE);
        assert(trace.selected_support_found);
        if (trace.selected_support_attribute == 0x38) {
            flat_support_seen = 1;
        }
    }

    assert(flat_support_seen);
    puts("descending slope-to-flat acceptance: PASS");
}

static void test_actual_reverse_slope_to_flat_trace(void)
{
    test_player_t player = actual_grounded_at(4360, 576);
    int first_divergence_tick = 0;

    for (int tick = 1; tick <= 12; tick++) {
        actual_slope_trace_t trace = run_actual_direction_tick(&player, -1,
                                                                tick);
        print_actual_slope_trace(&trace, tick);
        if (first_divergence_tick == 0 &&
            (trace.horizontal_flags != 0 ||
             trace.actual_left != trace.resolved_left ||
             !trace.grounded_after ||
             trace.air_animation_after != AIR_ANIMATION_NONE)) {
            first_divergence_tick = tick;
        }
    }

    if (first_divergence_tick == 0) {
        puts("reverse slope-to-flat: NOT REPRODUCED in packaged STG0_00 "
             "fixture");
    } else {
        printf("reverse slope-to-flat first divergence: tick=%d\n",
               first_divergence_tick);
    }
}

static void test_actual_upper_slope_to_flat_trace(void)
{
    /* Reverse traversal from the slope reaches the upper flat at X=3838. */
    test_player_t player = actual_grounded_at(3850, 450);
    int crossed_upper_boundary = 0;

    for (int tick = 1; tick <= 8; tick++) {
        actual_slope_trace_t trace = run_actual_direction_tick(&player, -1,
                                                                tick);
        print_actual_slope_trace(&trace, tick);
        assert(trace.horizontal_flags == 0);
        assert(trace.actual_left == trace.resolved_left);
        assert(trace.grounded_after);
        assert(trace.air_animation_after == AIR_ANIMATION_NONE);
        assert(trace.selected_support_found);
        if (trace.center_before >= 3840 && trace.center_after < 3840) {
            crossed_upper_boundary = 1;
            assert(trace.selected_support_attribute == 0x38);
        }
    }

    assert(crossed_upper_boundary);
    puts("upper slope-to-flat acceptance: PASS");
}

int main(void)
{
    load_test_stage();
    test_diagonal_row_boundary_preserves_ground_contact();
    test_actual_descending_slope_to_flat_trace();
    test_actual_reverse_slope_to_flat_trace();
    test_actual_upper_slope_to_flat_trace();
    unload_test_stage();
    puts("production diagonal slope boundary regression: PASS");
    return 0;
}
