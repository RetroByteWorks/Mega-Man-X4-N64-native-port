#include "player_simulation.h"
#include "player_simulation_scheduler.h"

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
                          "stage wall assertion failed: %s (line %d)\n",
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
#define TEST_WORLD_WIDTH (STG0_LAYOUT_WIDTH * 16 * 16)
#define TEST_WORLD_HEIGHT (STG0_LAYOUT_HEIGHT * 16 * 16)

static stage_asset_t test_stage;

static uint16_t read_be16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t read_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | data[3];
}

uint8_t stage_asset_layer_map(const stage_asset_t *asset, uint32_t layer,
                              uint32_t block_x, uint32_t block_y)
{
    return asset->layer_maps[layer * asset->layout_width * asset->layout_height +
                             block_y * asset->layout_width + block_x];
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset, uint32_t block,
                                uint32_t tile_x, uint32_t tile_y)
{
    const uint8_t *entry = asset->blocks +
        (block * 16u * 16u + tile_y * 16u + tile_x) * 2u;
    return (uint16_t)(entry[0] | ((uint16_t)entry[1] << 8));
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset, uint32_t index)
{
    const uint8_t *entry = asset->descriptors + index * 4u;
    return (uint32_t)entry[0] | ((uint32_t)entry[1] << 8) |
           ((uint32_t)entry[2] << 16) | ((uint32_t)entry[3] << 24);
}

static void load_st00(void)
{
    FILE *file = fopen("filesystem/stages/ST00_00_X.stg", "rb");
    assert(file != NULL);
    assert(fseek(file, 0, SEEK_END) == 0);
    long file_size = ftell(file);
    assert(file_size > 128);
    assert(fseek(file, 0, SEEK_SET) == 0);

    uint8_t *buffer = malloc((size_t)file_size);
    assert(buffer != NULL);
    assert(fread(buffer, 1, (size_t)file_size, file) == (size_t)file_size);
    fclose(file);

    assert(memcmp(buffer, "STG0", 4) == 0);
    assert(read_be16(buffer + 4) == 1 || read_be16(buffer + 4) == 2);
    assert(read_be16(buffer + 6) == 128);
    test_stage = (stage_asset_t){
        .buffer = buffer,
        .size = (uint32_t)file_size,
        .stage_index = read_be16(buffer + 0x10),
        .substage = buffer[0x12],
        .layer_count = buffer[0x18],
        .layout_width = read_be16(buffer + 0x14),
        .layout_height = read_be16(buffer + 0x16),
        .block_side = buffer[0x19],
        .tile_side = buffer[0x1A],
        .texture_page_count = buffer[0x1B],
        .texture_page_width = read_be16(buffer + 0x1C),
        .texture_page_height = read_be16(buffer + 0x1E),
        .palette_bank_count = read_be16(buffer + 0x20),
        .descriptor_count = read_be16(buffer + 0x22),
        .block_count = read_be16(buffer + 0x24),
    };
    const uint32_t section_offsets[STG0_SOURCE_SECTION_COUNT] = {
        read_be32(buffer + 0x40), read_be32(buffer + 0x48),
        read_be32(buffer + 0x50), read_be32(buffer + 0x58),
        read_be32(buffer + 0x60), read_be32(buffer + 0x68),
    };
    test_stage.layer_maps = buffer + section_offsets[0];
    test_stage.ordering = buffer + section_offsets[1];
    test_stage.blocks = buffer + section_offsets[2];
    test_stage.descriptors = buffer + section_offsets[3];
    test_stage.palette = buffer + section_offsets[4];
    test_stage.texture_ci4 = buffer + section_offsets[5];
    assert(test_stage.substage == 0);
    assert(test_stage.layout_width == STG0_LAYOUT_WIDTH);
    assert(test_stage.layout_height == STG0_LAYOUT_HEIGHT);
}

typedef struct {
    int player_left;
    int player_top;
    int surface_y;
} test_wall_candidate_t;

static int wall_is_climbable(int player_left, int player_top,
                             const stage_collision_bounds_t *bounds,
                             int side)
{
    uint8_t flags = stage_collision_sample_wall_contact(
        &test_stage, player_left, player_top, TEST_PLAYER_WIDTH,
        TEST_PLAYER_HEIGHT, bounds, side);
    return (flags & STAGE_COLLISION_CLIMBABLE_WALL) != 0;
}

static int find_candidate(int character, int side,
                          test_wall_candidate_t *candidate)
{
    stage_collision_bounds_t bounds;
    stage_collision_bounds_for_character(character, &bounds);

    for (int player_left = 0; player_left < 2048; player_left++) {
        for (int surface_y = 16; surface_y < 768; surface_y += 16) {
            int player_top = surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                             TEST_PLAYER_HEIGHT;
            int found_surface;
            uint8_t attribute;
            if (!stage_collision_find_ground(
                    &test_stage, player_left, player_top, player_top,
                    TEST_PLAYER_WIDTH, TEST_PLAYER_HEIGHT, &bounds, false,
                    &found_surface, &attribute) ||
                found_surface != surface_y ||
                !stage_collision_is_ground(attribute) ||
                !wall_is_climbable(player_left, player_top, &bounds, side)) {
                continue;
            }

            /* Reject a ledge position whose first production jump step
             * immediately collides with a low ceiling. That would test
             * ceiling handling instead of the wall grace period. */
            int ceiling_top = player_top;
            if (stage_collision_resolve_ceiling(
                    &test_stage, &ceiling_top, player_left,
                    TEST_PLAYER_WIDTH, TEST_PLAYER_HEIGHT, &bounds, -6) &
                STAGE_COLLISION_CEILING) {
                continue;
            }

            /* Keep a climbable contact through the original ten-update jump
             * grace period so this candidate tests timing, not wall absence. */
            int y_fp = player_top * PHYSICS_ONE;
            int velocity_fp = -1488;
            int valid = 1;
            for (int tick = 0; tick < 10; tick++) {
                if (!wall_is_climbable(player_left, y_fp / PHYSICS_ONE,
                                       &bounds, side)) {
                    valid = 0;
                    break;
                }
                y_fp += velocity_fp;
                velocity_fp += 66;
            }
            if (!valid) {
                continue;
            }
            candidate->player_left = player_left;
            candidate->player_top = player_top;
            candidate->surface_y = surface_y;
            return 1;
        }
    }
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

static joypad_buttons_t make_buttons(int a, int left, int right)
{
    joypad_buttons_t buttons = { 0 };
    buttons.a = a != 0;
    buttons.d_left = left != 0;
    buttons.d_right = right != 0;
    return buttons;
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
        .player_world_max_x = TEST_WORLD_WIDTH - TEST_PLAYER_WIDTH,
        .ground_y_fp = 0,
    };
}

static void scheduler_frame(test_player_t *player,
                            player_simulation_scheduler_t *scheduler,
                            int character, int side, int vblank,
                            joypad_buttons_t held,
                            joypad_buttons_t pressed,
                            joypad_buttons_t released)
{
    stage_collision_bounds_t bounds;
    stage_collision_bounds_for_character(character, &bounds);
    player_simulation_scheduler_capture(scheduler, pressed, released);
    uint32_t ticks = player_simulation_scheduler_update(
        scheduler, (uint32_t)vblank);
    for (uint32_t tick = 0; tick < ticks; tick++) {
        player_simulation_input_t input = {
            .selected_character = character,
            .move_left = side < 0 && held.d_left,
            .move_right = side > 0 && held.d_right,
            .moving = held.d_left || held.d_right,
            .held = held,
            .pressed = player_simulation_scheduler_pressed_for_tick(
                scheduler, tick),
            .released = player_simulation_scheduler_released_for_tick(
                scheduler, tick),
            .vblank_count = (uint32_t)vblank,
            .stage = &test_stage,
            .collision_bounds = &bounds,
            .collision_ready = 1,
        };
        player_simulation_config_t config = production_config();
        player_simulation_state_t state = state_for(player);
        player_simulation_tick(&state, &config, &input);
    }
    player_simulation_scheduler_consume(scheduler, ticks);
}

static void test_actual_stage_sequence(int character, int side)
{
    test_wall_candidate_t candidate;
    assert(find_candidate(character, side, &candidate));

    test_player_t player = {
        .x_fp = candidate.player_left * PHYSICS_ONE,
        .y_fp = candidate.player_top * PHYSICS_ONE,
        .grounded = 1,
        .wall_state = WALL_STATE_NONE,
    };
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 0);
    int dpad_left = side < 0;
    int dpad_right = side > 0;

    /* Continuous direction is present before, during, and after jump entry. */
    scheduler_frame(&player, &scheduler, character, side, 1,
                    make_buttons(1, dpad_left, dpad_right),
                    make_buttons(1, dpad_left, dpad_right), (joypad_buttons_t){ 0 });
    assert(!player.grounded);
    assert(player.wall_state == WALL_STATE_NONE);
    assert(player.vertical_velocity_fp == -1422);
    assert(player.jump_wall_check_grace_ticks == 10);

    for (int frame = 2; frame <= 11; frame++) {
        scheduler_frame(&player, &scheduler, character, side, frame,
                        make_buttons(0, dpad_left, dpad_right),
                        (joypad_buttons_t){ 0 },
                        frame == 2 ? make_buttons(1, 0, 0) :
                                     (joypad_buttons_t){ 0 });
        assert(player.wall_state == WALL_STATE_NONE);
    }
    assert(player.jump_wall_check_grace_ticks == 0);

    scheduler_frame(&player, &scheduler, character, side, 12,
                    make_buttons(0, dpad_left, dpad_right),
                    (joypad_buttons_t){ 0 }, (joypad_buttons_t){ 0 });
    assert(player.wall_state == WALL_STATE_CLING);
    assert(player.wall_side == side);

    scheduler_frame(&player, &scheduler, character, side, 13,
                    make_buttons(1, dpad_left, dpad_right),
                    make_buttons(1, dpad_left, dpad_right),
                    (joypad_buttons_t){ 0 });
    assert(player.wall_state == WALL_STATE_JUMP_PUSH);
    assert(player.ground_dash_velocity_fp == -side * 512);
    assert(player.facing_left == (side < 0));
}

static void test_no_automatic_wall_jump(int character, int side)
{
    test_wall_candidate_t candidate;
    assert(find_candidate(character, side, &candidate));

    test_player_t player = {
        .x_fp = candidate.player_left * PHYSICS_ONE,
        .y_fp = candidate.player_top * PHYSICS_ONE,
        .grounded = 1,
        .wall_state = WALL_STATE_NONE,
    };
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 0);
    int dpad_left = side < 0;
    int dpad_right = side > 0;

    /* One A edge starts the ordinary jump. A is released on the next
     * controller sample and is never pressed again for this sequence. */
    scheduler_frame(&player, &scheduler, character, side, 1,
                    make_buttons(1, dpad_left, dpad_right),
                    make_buttons(1, dpad_left, dpad_right),
                    (joypad_buttons_t){ 0 });
    scheduler_frame(&player, &scheduler, character, side, 2,
                    make_buttons(0, dpad_left, dpad_right),
                    (joypad_buttons_t){ 0 }, make_buttons(1, 0, 0));
    assert(player.wall_state == WALL_STATE_NONE);

    for (int frame = 3; frame <= 11; frame++) {
        scheduler_frame(&player, &scheduler, character, side, frame,
                        make_buttons(0, dpad_left, dpad_right),
                        (joypad_buttons_t){ 0 }, (joypad_buttons_t){ 0 });
        assert(player.wall_state == WALL_STATE_NONE);
    }

    scheduler_frame(&player, &scheduler, character, side, 12,
                    make_buttons(0, dpad_left, dpad_right),
                    (joypad_buttons_t){ 0 }, (joypad_buttons_t){ 0 });
    assert(player.wall_state == WALL_STATE_CLING);
    assert(player.ground_dash_velocity_fp == 0);
    assert(!player.ground_dash_active);
    assert(player.dash_animation_state == DASH_ANIMATION_NONE);

    /* Keep pushing toward the same real ST00 wall for at least 60 production
     * updates. Cling/slide/release/fall are valid PS1 outcomes; wall-jump
     * push/rise and its horizontal kick are not possible without a new A. */
    for (int frame = 13; frame <= 72; frame++) {
        scheduler_frame(&player, &scheduler, character, side, frame,
                        make_buttons(0, dpad_left, dpad_right),
                        (joypad_buttons_t){ 0 }, (joypad_buttons_t){ 0 });
        assert(player.wall_state != WALL_STATE_JUMP_PUSH);
        assert(player.wall_state != WALL_STATE_JUMP_RISE);
        assert(player.ground_dash_velocity_fp != -side * 512);
    }
}

int main(void)
{
    load_st00();
    for (int character = CHARACTER_NORMAL_X; character <= CHARACTER_ZERO;
         character++) {
        test_actual_stage_sequence(character, 1);
        test_actual_stage_sequence(character, -1);
        test_no_automatic_wall_jump(character, 1);
        test_no_automatic_wall_jump(character, -1);
    }
    free(test_stage.buffer);
    puts("actual ST00 production wall tests: PASS");
    return 0;
}
