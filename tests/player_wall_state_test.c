#include "player_simulation.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#undef assert
static void test_assert_failed(const char *expression, int line)
{
    char message[160];
    int length = snprintf(message, sizeof(message),
                          "assertion failed: %s (line %d)\n",
                          expression, line);
    write(2, message, (size_t)length);
    abort();
}
#define assert(expression) do { \
    if (!(expression)) { \
        test_assert_failed(#expression, __LINE__); \
    } \
} while (0)

static uint8_t test_layer_maps[STG0_LAYER_COUNT * STG0_LAYOUT_WIDTH *
                               STG0_LAYOUT_HEIGHT];
static uint16_t test_blocks[2 * 16 * 16];
static uint32_t test_descriptors[4];
static stage_asset_t test_asset;

uint8_t stage_asset_layer_map(const stage_asset_t *asset, uint32_t layer,
                              uint32_t block_x, uint32_t block_y)
{
    const uint8_t *maps = asset->layer_maps;
    return maps[layer * STG0_LAYOUT_WIDTH * STG0_LAYOUT_HEIGHT +
               block_y * STG0_LAYOUT_WIDTH + block_x];
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset, uint32_t block,
                                uint32_t tile_x, uint32_t tile_y)
{
    const uint16_t *blocks = (const uint16_t *)asset->blocks;
    return blocks[block * 16u * 16u + tile_y * 16u + tile_x];
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset, uint32_t index)
{
    const uint32_t *descriptors = (const uint32_t *)asset->descriptors;
    return descriptors[index];
}

static void set_wall(int tile_x, uint8_t descriptor)
{
    for (int tile_y = 0; tile_y < 16; tile_y++) {
        test_blocks[256 + tile_y * 16 + tile_x] = descriptor;
    }
}

static void setup_asset(void)
{
    memset(test_layer_maps, 1, sizeof(test_layer_maps));
    memset(test_blocks, 0, sizeof(test_blocks));
    memset(test_descriptors, 0, sizeof(test_descriptors));
    test_descriptors[1] = 0x38;
    test_descriptors[2] = 0x39;
    test_asset = (stage_asset_t){
        .layer_maps = test_layer_maps,
        .blocks = (const uint8_t *)test_blocks,
        .descriptors = (const uint8_t *)test_descriptors,
        .block_count = 2,
        .descriptor_count = 4,
    };
}

static player_simulation_config_t test_config(void)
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
        .player_width = 24,
        .player_height = 40,
        .player_world_max_x = 300,
        .ground_y_fp = 200 * PHYSICS_ONE,
    };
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
        .jump_wall_check_grace_ticks =
            &player->jump_wall_check_grace_ticks,
        .wall_state = &player->wall_state,
        .wall_side = &player->wall_side,
        .wall_timer = &player->wall_timer,
    };
}

static joypad_buttons_t buttons(int a)
{
    joypad_buttons_t value = { 0 };
    value.a = a != 0;
    return value;
}

static void run_tick(test_player_t *player, int character, int move_left,
                     int move_right, int held_a, int pressed_a,
                     int released_a, int frame)
{
    stage_collision_bounds_t bounds;
    stage_collision_bounds_for_character(character, &bounds);
    player_simulation_input_t input = {
        .selected_character = character,
        .move_left = move_left,
        .move_right = move_right,
        .moving = move_left || move_right,
        .held = buttons(held_a),
        .pressed = buttons(pressed_a),
        .released = buttons(released_a),
        .vblank_count = (uint32_t)frame,
        .stage = &test_asset,
        .collision_bounds = &bounds,
        .collision_ready = 1,
    };
    player_simulation_config_t config = test_config();
    player_simulation_state_t state = state_for(player);
    player_simulation_tick_result_t result = player_simulation_tick(
        &state, &config, &input);
    (void)result;
    char trace[192];
    int trace_length = snprintf(
        trace, sizeof(trace),
        "frame %d: x=%d y=%d v=%d grounded=%d wall=%d side=%d timer=%d\n",
        frame, player->x_fp / PHYSICS_ONE, player->y_fp / PHYSICS_ONE,
        player->vertical_velocity_fp, player->grounded,
        player->wall_state, player->wall_side, player->wall_timer);
    write(1, trace, (size_t)trace_length);
}

static void test_sequence(int character, int wall_side)
{
    const int wall_tile_x = wall_side > 0 ? 8 : 4;
    const int start_x = wall_side > 0 ? 90 : 95;
    const int move_left = wall_side < 0;
    const int move_right = wall_side > 0;
    test_player_t player = {
        .x_fp = start_x * PHYSICS_ONE,
        .y_fp = 100 * PHYSICS_ONE,
        .grounded = 1,
        .facing_left = wall_side > 0,
        .wall_state = WALL_STATE_NONE,
    };

    set_wall(wall_tile_x, 1);
    const char *side_name = wall_side > 0 ? "right" : "left";
    char header[64];
    int header_length = snprintf(header, sizeof(header),
                                 "character %d, %s wall\n",
                                 character, side_name);
    write(1, header, (size_t)header_length);

    run_tick(&player, character, move_left, move_right, 1, 1, 0, 0);
    assert(!player.grounded);
    assert(player.wall_state == WALL_STATE_NONE);
    assert(player.vertical_velocity_fp == -1422);

    run_tick(&player, character, move_left, move_right, 1, 0, 0, 1);
    run_tick(&player, character, move_left, move_right, 1, 0, 0, 2);
    run_tick(&player, character, move_left, move_right, 0, 0, 1, 3);
    int contact_frame = 4;
    while (player.wall_state == WALL_STATE_NONE && contact_frame < 16) {
        run_tick(&player, character, move_left, move_right, 0, 0, 0,
                 contact_frame++);
    }
    assert(player.wall_state == WALL_STATE_CLING);
    assert(player.wall_side == wall_side);
    assert(player.facing_left == (wall_side < 0));

    run_tick(&player, character, move_left, move_right, 1, 1, 0,
             contact_frame);
    assert(player.wall_state == WALL_STATE_JUMP_PUSH);
    assert(player.wall_side == wall_side);
    assert(player.facing_left == (wall_side < 0));
    assert(player.ground_dash_velocity_fp == -wall_side * 512);
    assert(player.vertical_velocity_fp == -1374);

    run_tick(&player, character, move_left, move_right, 1, 0, 0,
             contact_frame + 1);
    assert(player.wall_state == WALL_STATE_JUMP_PUSH);
}

static void test_ground_jump_priority_at_wall(int character, int wall_side)
{
    const int wall_tile_x = wall_side > 0 ? 8 : 4;
    const int start_x = wall_side > 0 ? 105 : 79;
    const int move_left = wall_side < 0;
    const int move_right = wall_side > 0;
    test_player_t player = {
        .x_fp = start_x * PHYSICS_ONE,
        .y_fp = 100 * PHYSICS_ONE,
        .grounded = 1,
        .wall_state = WALL_STATE_NONE,
    };
    set_wall(wall_tile_x, 1);

    /* The first A edge is consumed by the ground jump even when the first
     * horizontal sweep also reports a climbable wall. */
    run_tick(&player, character, move_left, move_right, 1, 1, 0, 0);
    assert(!player.grounded);
    assert(player.wall_state == WALL_STATE_NONE);
    assert(player.vertical_velocity_fp == -1422);

    /* PS1 suppresses wall-state activation for ten jump updates while the
     * physical horizontal collision still resolves against the wall. */
    for (int frame = 1; frame <= 10; frame++) {
        run_tick(&player, character, move_left, move_right, 0, 0,
                 frame == 1, frame);
        assert(player.wall_state == WALL_STATE_NONE);
    }
    run_tick(&player, character, move_left, move_right, 0, 0, 1, 11);
    assert(player.wall_state == WALL_STATE_CLING);
}

static void test_slide_activation(int character, int wall_side)
{
    const int wall_tile_x = wall_side > 0 ? 8 : 4;
    const int start_x = wall_side > 0 ? 90 : 95;
    const int move_left = wall_side < 0;
    const int move_right = wall_side > 0;
    test_player_t player = {
        .x_fp = start_x * PHYSICS_ONE,
        .y_fp = 100 * PHYSICS_ONE,
        .grounded = 1,
        .wall_state = WALL_STATE_NONE,
    };
    set_wall(wall_tile_x, 1);

    run_tick(&player, character, move_left, move_right, 1, 1, 0, 0);
    int frame = 1;
    while (player.wall_state == WALL_STATE_NONE && frame < 16) {
        int current_frame = frame++;
        run_tick(&player, character, move_left, move_right, 0, 0,
                 current_frame == 1, current_frame);
    }
    assert(player.wall_state == WALL_STATE_CLING);

    while (player.wall_state == WALL_STATE_CLING && frame < 32) {
        run_tick(&player, character, move_left, move_right, 0, 0, 0,
                 frame++);
    }
    assert(player.wall_state == WALL_STATE_SLIDE);
}

static void test_non_climbable_wall_rejection(void)
{
    stage_collision_bounds_t bounds;
    stage_collision_bounds_for_character(CHARACTER_NORMAL_X, &bounds);
    set_wall(8, 2);
    uint8_t flags = stage_collision_sample_wall_contact(
        &test_asset, 105, 100, 24, 40, &bounds, 1);
    assert((flags & STAGE_COLLISION_RIGHT_WALL) != 0);
    assert((flags & STAGE_COLLISION_CLIMBABLE_WALL) == 0);
}

static void test_non_climbable_production_sequence(int character, int wall_side)
{
    const int wall_tile_x = wall_side > 0 ? 8 : 4;
    const int start_x = wall_side > 0 ? 90 : 95;
    const int move_left = wall_side < 0;
    const int move_right = wall_side > 0;
    test_player_t player = {
        .x_fp = start_x * PHYSICS_ONE,
        .y_fp = 100 * PHYSICS_ONE,
        .grounded = 1,
        .wall_state = WALL_STATE_NONE,
    };
    set_wall(wall_tile_x, 2);

    run_tick(&player, character, move_left, move_right, 1, 1, 0, 0);
    int frame = 1;
    while (frame < 16) {
        int current_frame = frame++;
        run_tick(&player, character, move_left, move_right, 0, 0,
                 current_frame == 1, current_frame);
    }
    assert(player.wall_state == WALL_STATE_NONE);
    run_tick(&player, character, move_left, move_right, 1, 1, 0, frame);
    assert(player.wall_state == WALL_STATE_NONE);
}

int main(void)
{
    setup_asset();
    for (int character = CHARACTER_NORMAL_X; character <= CHARACTER_ZERO;
         character++) {
        test_sequence(character, 1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_sequence(character, -1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_ground_jump_priority_at_wall(character, 1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_ground_jump_priority_at_wall(character, -1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_slide_activation(character, 1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_slide_activation(character, -1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_non_climbable_production_sequence(character, 1);
        memset(test_blocks, 0, sizeof(test_blocks));
        test_non_climbable_production_sequence(character, -1);
        memset(test_blocks, 0, sizeof(test_blocks));
    }
    test_non_climbable_wall_rejection();
    puts("production player wall state host tests: PASS");
    return 0;
}
