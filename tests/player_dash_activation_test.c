#include "player_simulation.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#undef assert
static void test_assert_failed(const char *expression, int line)
{
    char message[192];
    int length = snprintf(message, sizeof(message),
                          "dash activation assertion failed: %s (line %d)\n",
                          expression, line);
    write(2, message, (size_t)length);
    abort();
}
#define assert(expression) do { \
    if (!(expression)) { \
        test_assert_failed(#expression, __LINE__); \
    } \
} while (0)

uint8_t stage_asset_layer_map(const stage_asset_t *asset, uint32_t layer,
                              uint32_t block_x, uint32_t block_y)
{
    (void)asset;
    (void)layer;
    (void)block_x;
    (void)block_y;
    return 0;
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset, uint32_t block,
                                uint32_t tile_x, uint32_t tile_y)
{
    (void)asset;
    (void)block;
    (void)tile_x;
    (void)tile_y;
    return 0;
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset, uint32_t index)
{
    (void)asset;
    (void)index;
    return 0;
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
    int air_dash_momentum_direction;
    int jump_wall_check_grace_ticks;
    WallMovementState wall_state;
    int wall_side;
    int wall_timer;
} test_player_t;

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
        .air_dash_momentum_direction = &player->air_dash_momentum_direction,
        .jump_wall_check_grace_ticks = &player->jump_wall_check_grace_ticks,
        .wall_state = &player->wall_state,
        .wall_side = &player->wall_side,
        .wall_timer = &player->wall_timer,
    };
}

static joypad_buttons_t make_buttons(int held_z, int pressed_z)
{
    joypad_buttons_t value = { 0 };
    value.z = held_z != 0;
    if (pressed_z) {
        value.z = 1;
    }
    return value;
}

static player_simulation_input_t make_input(
    int move_left, int move_right, int held_z, int pressed_z,
    int dpad_dash_requested, int dpad_dash_direction, uint32_t vblank_count)
{
    return (player_simulation_input_t){
        .selected_character = CHARACTER_NORMAL_X,
        .facing_left = 0,
        .zero_saber_active = 0,
        .move_left = move_left,
        .move_right = move_right,
        .moving = move_left || move_right,
        .dpad_dash_requested = dpad_dash_requested,
        .dpad_dash_direction = dpad_dash_direction,
        .zero_dpad_dash_requested = 0,
        .zero_dpad_dash_direction = 0,
        .held = make_buttons(held_z, pressed_z),
        .pressed = make_buttons(0, pressed_z),
        .released = (joypad_buttons_t){ 0 },
        .vblank_count = vblank_count,
        .camera = NULL,
        .stage = NULL,
        .collision_bounds = NULL,
        .collision_ready = 0,
    };
}

static player_simulation_input_t make_zero_input(
    int move_left, int move_right, int held_z, int pressed_z,
    int dpad_dash_requested, int dpad_dash_direction, uint32_t vblank_count)
{
    player_simulation_input_t input = make_input(
        move_left, move_right, held_z, pressed_z,
        dpad_dash_requested, dpad_dash_direction, vblank_count);
    input.selected_character = CHARACTER_ZERO;
    return input;
}

static test_player_t new_grounded_player(void)
{
    return (test_player_t){
        .x_fp = 100 * PHYSICS_ONE,
        .y_fp = 200 * PHYSICS_ONE,
        .grounded = 1,
        .ground_dash_dpad_activation_vblank_count = UINT32_MAX,
        .wall_state = WALL_STATE_NONE,
    };
}

static void run_tick(test_player_t *player,
                     player_simulation_input_t input)
{
    player_simulation_state_t state = state_for(player);
    player_simulation_config_t config = test_config();
    player_simulation_tick(&state, &config, &input);
}

static void test_single_tick_then_real_release(void)
{
    test_player_t player = new_grounded_player();

    run_tick(&player, make_input(0, 0, 0, 0, 1, 1, 318));
    assert(player.ground_dash_active);
    assert(player.ground_dash_direction == 1);
    assert(player.ground_dash_dpad_activation_vblank_count == 318);

    run_tick(&player, make_input(0, 1, 0, 0, 0, 0, 319));
    assert(player.ground_dash_active);
    assert(player.ground_dash_dpad_activation_vblank_count == UINT32_MAX);

    run_tick(&player, make_input(0, 0, 0, 0, 0, 0, 320));
    assert(!player.ground_dash_active);
    assert(player.dash_animation_state == DASH_ANIMATION_END);
    assert(player.ground_dash_dpad_activation_vblank_count == UINT32_MAX);
}

static void test_multi_tick_same_vblank_and_stale_marker_expiry(void)
{
    test_player_t player = new_grounded_player();

    run_tick(&player, make_input(0, 0, 0, 0, 1, -1, 428));
    assert(player.ground_dash_active);
    assert(player.ground_dash_direction == -1);

    /* Production tick 1/2 receives no replayed request but shares the same
     * held snapshot and VBlank as tick 0/2. */
    run_tick(&player, make_input(0, 0, 0, 0, 0, 0, 428));
    assert(player.ground_dash_active);
    assert(player.ground_dash_dpad_activation_vblank_count == 428);

    /* The marker must not survive into a later input sample. */
    run_tick(&player, make_input(0, 0, 0, 0, 0, 0, 429));
    assert(!player.ground_dash_active);
    assert(player.ground_dash_dpad_activation_vblank_count == UINT32_MAX);
}

static void test_direct_z_behavior_has_no_dpad_marker(void)
{
    test_player_t player = new_grounded_player();

    run_tick(&player, make_input(0, 0, 1, 1, 0, 0, 500));
    assert(player.ground_dash_active);
    assert(player.ground_dash_dpad_activation_vblank_count == UINT32_MAX);

    run_tick(&player, make_input(0, 0, 0, 0, 0, 0, 501));
    assert(!player.ground_dash_active);
    assert(player.dash_animation_state == DASH_ANIMATION_END);
}

static void test_wall_blocked_request_does_not_replay(void)
{
    test_player_t player = new_grounded_player();
    player.wall_state = WALL_STATE_CLING;
    player.wall_side = 1;
    player.wall_timer = 8;

    run_tick(&player, make_input(0, 0, 0, 0, 1, 1, 600));
    assert(!player.ground_dash_active);
    assert(player.ground_dash_dpad_activation_vblank_count == UINT32_MAX);

    run_tick(&player, make_input(0, 0, 0, 0, 0, 0, 600));
    assert(!player.ground_dash_active);
    assert(player.ground_dash_dpad_activation_vblank_count == UINT32_MAX);
}

static void test_normal_x_shared_cursor_and_dash_jump_ownership(void)
{
    test_player_t player = new_grounded_player();

    run_tick(&player, make_input(0, 1, 1, 1, 0, 0, 700));
    assert(player.ground_dash_active);
    assert(player.dash_animation_state == DASH_ANIMATION_START);
    assert(player.dash_animation_step == 0);

    run_tick(&player, make_input(0, 1, 1, 0, 0, 0, 701));
    assert(player.dash_animation_step == 1);
    run_tick(&player, make_input(0, 1, 1, 0, 0, 0, 702));
    assert(player.dash_animation_step == 2);
    run_tick(&player, make_input(0, 1, 1, 0, 0, 0, 703));
    assert(player.dash_animation_step == 2);
    run_tick(&player, make_input(0, 1, 1, 0, 0, 0, 704));
    assert(player.dash_animation_state == DASH_ANIMATION_LOOP);
    assert(player.dash_animation_step == 3);

    int x_before_jump = player.x_fp;
    player_simulation_input_t jump =
        make_input(0, 1, 1, 0, 0, 0, 705);
    jump.held.a = 1;
    jump.pressed.a = 1;
    run_tick(&player, jump);
    assert(!player.ground_dash_active);
    assert(player.dash_animation_state == DASH_ANIMATION_NONE);
    assert(player.air_animation == AIR_ANIMATION_JUMP);
    assert(player.air_dash_momentum_direction == 1);
    assert(player.x_fp == x_before_jump + 1056);
}

static void test_normal_x_dash_end_negative_sentinel(void)
{
    test_player_t player = new_grounded_player();

    run_tick(&player, make_input(0, 1, 1, 1, 0, 0, 800));
    player.ground_dash_ticks = 1;
    run_tick(&player, make_input(0, 1, 1, 0, 0, 0, 801));
    assert(!player.ground_dash_active);
    assert(player.dash_animation_state == DASH_ANIMATION_END);
    assert(player.dash_animation_step == 0);

    for (int tick = 0; tick < 17; tick++) {
        run_tick(&player, make_input(0, 0, 0, 0, 0, 0,
                                     (uint32_t)(802 + tick)));
    }
    assert(player.dash_animation_state == DASH_ANIMATION_NONE);
    assert(player.dash_animation_step == 0);
}

static void test_zero_dash_jump_restores_momentum(void)
{
    test_player_t player = new_grounded_player();

    run_tick(&player, make_zero_input(0, 1, 1, 1, 0, 0, 900));
    assert(player.ground_dash_active);
    int x_before_jump = player.x_fp;
    player_simulation_input_t jump = make_zero_input(0, 1, 1, 0, 0, 0, 901);
    jump.held.a = 1;
    jump.pressed.a = 1;
    run_tick(&player, jump);
    assert(!player.ground_dash_active);
    assert(player.air_animation == AIR_ANIMATION_JUMP);
    assert(player.air_dash_momentum_direction == 1);
    assert(player.x_fp == x_before_jump + 1056);
}

int main(void)
{
    test_single_tick_then_real_release();
    test_multi_tick_same_vblank_and_stale_marker_expiry();
    test_direct_z_behavior_has_no_dpad_marker();
    test_wall_blocked_request_does_not_replay();
    test_normal_x_shared_cursor_and_dash_jump_ownership();
    test_normal_x_dash_end_negative_sentinel();
    test_zero_dash_jump_restores_momentum();
    return 0;
}
