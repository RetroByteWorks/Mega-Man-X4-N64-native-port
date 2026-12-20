#include "player_simulation.h"

#include <assert.h>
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
                          "slope assertion failed: %s (line %d)\n",
                          expression, line);
    write(2, message, (size_t)length);
    abort();
}
#define assert(expression) do { \
    if (!(expression)) { \
        test_assert_failed(#expression, __LINE__); \
    } \
} while (0)

#define TEST_PLAYER_WIDTH 48
#define TEST_PLAYER_HEIGHT 49
#define TEST_BLOCK_TILES (16 * 16)

static uint8_t test_layer_maps[STG0_LAYER_COUNT * STG0_LAYOUT_WIDTH *
                               STG0_LAYOUT_HEIGHT];
static uint16_t test_blocks[2 * TEST_BLOCK_TILES];
static uint32_t test_descriptors[16];
static stage_asset_t test_stage;

uint8_t stage_asset_layer_map(const stage_asset_t *asset, uint32_t layer,
                              uint32_t block_x, uint32_t block_y)
{
    return asset->layer_maps[layer * STG0_LAYOUT_WIDTH * STG0_LAYOUT_HEIGHT +
                             block_y * STG0_LAYOUT_WIDTH + block_x];
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset, uint32_t block,
                                uint32_t tile_x, uint32_t tile_y)
{
    const uint16_t *blocks = (const uint16_t *)asset->blocks;
    return blocks[block * TEST_BLOCK_TILES + tile_y * 16u + tile_x];
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset, uint32_t index)
{
    return ((const uint32_t *)asset->descriptors)[index];
}

static void set_tile_descriptor(int tile_x, int tile_y, uint16_t descriptor)
{
    assert(tile_x >= 0 && tile_x < 16);
    assert(tile_y >= 0 && tile_y < 16);
    test_blocks[TEST_BLOCK_TILES + tile_y * 16 + tile_x] = descriptor;
}

static void set_tile_attribute(int tile_x, int tile_y, uint8_t attribute)
{
    set_tile_descriptor(tile_x, tile_y, attribute == 0x21 ? 13 : attribute);
}

static void setup_stage(void)
{
    memset(test_layer_maps, 1, sizeof(test_layer_maps));
    memset(test_blocks, 0, sizeof(test_blocks));
    memset(test_descriptors, 0, sizeof(test_descriptors));
    for (int attribute = 1; attribute <= 12; attribute++) {
        test_descriptors[attribute] = (uint32_t)attribute;
    }
    test_descriptors[13] = 0x21;
    for (int tile_y = 0; tile_y < 16; tile_y++) {
        for (int tile_x = 0; tile_x < 16; tile_x++) {
            set_tile_descriptor(tile_x, tile_y, 0);
        }
    }
    test_stage = (stage_asset_t){
        .layer_maps = test_layer_maps,
        .blocks = (const uint8_t *)test_blocks,
        .descriptors = (const uint8_t *)test_descriptors,
        .layout_width = STG0_LAYOUT_WIDTH,
        .layout_height = STG0_LAYOUT_HEIGHT,
        .block_side = 16,
        .tile_side = 16,
        .layer_count = STG0_LAYER_COUNT,
        .block_count = 2,
        .descriptor_count = 16,
    };
}

static void set_slope_segment(int first_tile_x, const uint8_t *attributes)
{
    for (int index = 0; index < 4; index++) {
        set_tile_attribute(first_tile_x + index, 6, attributes[index]);
    }
}

static void set_flat_tile(int tile_x)
{
    set_tile_attribute(tile_x, 6, 0x21);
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

static joypad_buttons_t right_held(void)
{
    joypad_buttons_t buttons = { 0 };
    buttons.d_right = 1;
    return buttons;
}

static void run_tick(test_player_t *player, int vblank)
{
    stage_collision_bounds_t bounds;
    stage_collision_bounds_for_character(CHARACTER_NORMAL_X, &bounds);
    player_simulation_input_t input = {
        .selected_character = CHARACTER_NORMAL_X,
        .move_right = 1,
        .moving = 1,
        .held = right_held(),
        .vblank_count = (uint32_t)vblank,
        .stage = &test_stage,
        .collision_bounds = &bounds,
        .collision_ready = 1,
    };
    player_simulation_config_t config = production_config();
    player_simulation_state_t state = state_for(player);
    player_simulation_tick(&state, &config, &input);
}

static test_player_t grounded_at(int player_left, int surface_y)
{
    test_player_t player = { 0 };
    player.x_fp = player_left * PHYSICS_ONE;
    player.y_fp = (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                   TEST_PLAYER_HEIGHT) * PHYSICS_ONE;
    player.grounded = 1;
    player.ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    player.wall_state = WALL_STATE_NONE;
    return player;
}

static void test_uphill_and_downhill_traversal(void)
{
    static const uint8_t uphill[] = { 1, 2, 3, 4 };
    static const uint8_t downhill[] = { 5, 6, 7, 8 };
    test_player_t player;

    setup_stage();
    set_slope_segment(2, uphill);
    /* Center x=42 on attribute 1 has surface y=109. */
    player = grounded_at(18, 109);
    run_tick(&player, 1);
    assert(player.grounded);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_NONE);
    assert(player.y_fp / PHYSICS_ONE == 61);

    setup_stage();
    set_slope_segment(2, downhill);
    /* Center x=42 on attribute 5 has surface y=98; x advances to y=99. */
    player = grounded_at(18, 98);
    run_tick(&player, 1);
    assert(player.grounded);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_NONE);
    assert(player.y_fp / PHYSICS_ONE == 52);
}

static void test_slope_flat_transitions(void)
{
    static const uint8_t uphill[] = { 1, 2, 3, 4 };
    static const uint8_t downhill[] = { 5, 6, 7, 8 };
    test_player_t player;

    setup_stage();
    set_slope_segment(2, uphill);
    set_flat_tile(6);
    player = grounded_at(68, 96);
    for (int tick = 1; tick <= 3; tick++) {
        run_tick(&player, tick);
        assert(player.grounded);
        assert(player.vertical_velocity_fp == 0);
        assert(player.air_animation == AIR_ANIMATION_NONE);
    }

    setup_stage();
    set_slope_segment(2, downhill);
    set_flat_tile(6);
    player = grounded_at(68, 111);
    for (int tick = 1; tick <= 3; tick++) {
        run_tick(&player, tick);
        assert(player.grounded);
        assert(player.vertical_velocity_fp == 0);
        assert(player.air_animation == AIR_ANIMATION_NONE);
    }
}

static void test_walking_off_ledge_enters_airborne_state(void)
{
    test_player_t player;

    setup_stage();
    set_flat_tile(2);
    player = grounded_at(18, 96);
    for (int tick = 1; tick <= 20 && player.grounded; tick++) {
        run_tick(&player, tick);
    }
    assert(!player.grounded);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_FALL);
}

static void test_adjacent_unrelated_slope_does_not_capture_player(void)
{
    test_player_t player;

    setup_stage();
    /* There is no current-row support. The lower slope is directly below the
     * center probe but has no neighboring current-row terrain continuity. */
    set_tile_attribute(2, 7, 5);
    player = grounded_at(18, 96);
    run_tick(&player, 1);
    assert(!player.grounded);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_FALL);
}

static void test_adjacent_unrelated_flat_does_not_capture_player(void)
{
    test_player_t player;

    setup_stage();
    /* A lower flat is within the old support distance, but there is no
     * current-row support continuity. Distance alone must not make it a step.
     */
    set_tile_attribute(2, 7, 0x21);
    player = grounded_at(18, 96);
    run_tick(&player, 1);
    assert(!player.grounded);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_FALL);
}

static void test_airborne_landing_remains_valid(void)
{
    test_player_t player;

    setup_stage();
    set_flat_tile(2);
    player = (test_player_t){
        .x_fp = 16 * PHYSICS_ONE,
        .y_fp = 49 * PHYSICS_ONE,
        .vertical_velocity_fp = PHYSICS_ONE,
        .grounded = 0,
        .air_animation = AIR_ANIMATION_FALL,
        .ground_dash_dpad_activation_vblank_count = UINT32_MAX,
        .wall_state = WALL_STATE_NONE,
    };
    run_tick(&player, 1);
    assert(player.grounded);
    assert(player.y_fp / PHYSICS_ONE == 49);
    assert(player.vertical_velocity_fp == 0);
    assert(player.air_animation == AIR_ANIMATION_NONE);
}

int main(void)
{
    test_uphill_and_downhill_traversal();
    test_slope_flat_transitions();
    test_walking_off_ledge_enters_airborne_state();
    test_adjacent_unrelated_slope_does_not_capture_player();
    test_adjacent_unrelated_flat_does_not_capture_player();
    test_airborne_landing_remains_valid();
    puts("production slope traversal tests: PASS");
    return 0;
}
