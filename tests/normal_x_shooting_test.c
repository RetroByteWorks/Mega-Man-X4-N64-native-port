#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "normal_x_shooting.h"
#include "player_simulation.h"

#undef assert
#define assert(expression) do { if (!(expression)) __builtin_trap(); } while (0)

bool stage_objects_apply_attack(stage_objects_t *objects, stage_asset_t *stage,
                                const combat_attack_t *attack)
{
    (void)objects; (void)stage; (void)attack;
    return false;
}

static player_simulation_b_input_t edge(uint8_t a, uint8_t b)
{
    player_simulation_b_input_t input = {0};
    input.event_count = b ? 2 : 1;
    input.events[0] = a;
    if (b) input.events[1] = b;
    input.kind = (player_simulation_b_event_kind_t)a;
    input.held = b == PLAYER_SIM_B_EVENT_PRESS;
    return input;
}

static void tick(normal_x_shooting_state_t *state,
                 player_simulation_b_input_t input)
{
    normal_x_shooting_tick(state, input, 100 * PHYSICS_ONE, 100 * PHYSICS_ONE,
                           0, 1, 0, 0, 1, NULL, NULL, false, 0);
}

static void tick_state(normal_x_shooting_state_t *state,
                       player_simulation_b_input_t input,
                       int grounded, int moving, int dash)
{
    normal_x_shooting_tick(state, input, 100 * PHYSICS_ONE, 100 * PHYSICS_ONE,
                           0, grounded, moving, dash, 1,
                           NULL, NULL, false, 0);
}

static void test_press_release_same_tick(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, PLAYER_SIM_B_EVENT_RELEASE));
    assert(state.projectiles[0].active);
    assert(!state.charging_buster);
    assert(state.projectiles[0].effect == NORMAL_X_BUSTER_EFFECT_LOW);
}

static void test_thresholds_and_velocity(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0));
    for (int i = 0; i < 25; i++) tick(&state, (player_simulation_b_input_t){0});
    tick(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0));
    assert(state.projectiles[1].effect == NORMAL_X_BUSTER_EFFECT_MID);
    assert(state.projectiles[1].velocity_x_fp == 8 * PHYSICS_ONE);

    normal_x_shooting_init(&state);
    tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0));
    for (int i = 0; i < 90; i++) tick(&state, (player_simulation_b_input_t){0});
    tick(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0));
    int full_index = -1;
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++)
        if (state.projectiles[i].effect == NORMAL_X_BUSTER_EFFECT_FULL)
            full_index = i;
    assert(full_index >= 0);
    assert(state.projectiles[full_index].velocity_x_fp == 10 * PHYSICS_ONE);
    assert(state.shoot_pose_limit == 35);
}

static void test_launch_and_shared_budget(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0));
    int x = state.projectiles[0].x_fp;
    for (int i = 0; i < 4; i++) {
        tick(&state, (player_simulation_b_input_t){0});
    }
    assert(state.projectiles[0].launched);
    x = state.projectiles[0].x_fp;
    tick(&state, (player_simulation_b_input_t){0});
    assert(state.projectiles[0].x_fp == x + 27 * PHYSICS_ONE / 4);

    normal_x_shooting_init(&state);
    for (int i = 0; i < 4; i++) {
        tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, PLAYER_SIM_B_EVENT_RELEASE));
        state.shoot_cooldown_ticks = 0;
    }
    assert(state.projectiles[0].active && state.projectiles[1].active &&
           state.projectiles[2].active);
}

static void test_walking_hold_expires_with_attack_timer(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 1, 1, 0);
    assert(state.projectiles[0].active);
    assert(state.shoot_active);
    assert(state.walk_shoot_active);
    for (int i = 0; i < NORMAL_X_SHOOT_POSE_TICKS - 1; i++) {
        tick_state(&state, (player_simulation_b_input_t){0}, 1, 1, 0);
        assert(state.shoot_active);
        assert(state.walk_shoot_active);
    }
    tick_state(&state, (player_simulation_b_input_t){0}, 1, 1, 0);
    assert(!state.shoot_active);
    assert(!state.walk_shoot_active);
    assert(state.b_held);
}

static void test_partial_and_full_shots_while_walking(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 1, 1, 0);
    for (int i = 0; i < NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS; i++)
        tick_state(&state, (player_simulation_b_input_t){0}, 1, 1, 0);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0), 1, 1, 0);
    assert(state.projectiles[1].effect == NORMAL_X_BUSTER_EFFECT_MID);
    assert(state.shoot_pose_limit == NORMAL_X_PARTIAL_SHOOT_POSE_TICKS);
    assert(state.walk_shoot_active);

    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 1, 1, 0);
    for (int i = 0; i < NORMAL_X_BUSTER_CHARGE_MAX_TICKS; i++)
        tick_state(&state, (player_simulation_b_input_t){0}, 1, 1, 0);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0), 1, 1, 0);
    int full_index = -1;
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++)
        if (state.projectiles[i].effect == NORMAL_X_BUSTER_EFFECT_FULL)
            full_index = i;
    assert(full_index >= 0);
    assert(state.shoot_pose_limit == NORMAL_X_FULL_SHOOT_POSE_TICKS);
    assert(state.walk_shoot_active);

    /* Charge thresholds remain independent of dash presentation state. */
    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 1, 1, 1);
    for (int i = 0; i < NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS; i++)
        tick_state(&state, (player_simulation_b_input_t){0}, 1, 1, 1);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0), 1, 1, 1);
    assert(state.projectiles[1].effect == NORMAL_X_BUSTER_EFFECT_MID);
    assert(state.shoot_pose_limit == NORMAL_X_PARTIAL_SHOOT_POSE_TICKS);

    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 1, 1, 1);
    for (int i = 0; i < NORMAL_X_BUSTER_CHARGE_MAX_TICKS; i++)
        tick_state(&state, (player_simulation_b_input_t){0}, 1, 1, 1);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0), 1, 1, 1);
    full_index = -1;
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++)
        if (state.projectiles[i].effect == NORMAL_X_BUSTER_EFFECT_FULL)
            full_index = i;
    assert(full_index >= 0);
    assert(state.shoot_pose_limit == NORMAL_X_FULL_SHOOT_POSE_TICKS);
}

static void test_air_dash_and_landing_shots(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 0, 1, 0);
    assert(state.projectiles[0].active);
    assert(state.shoot_active);
    assert(!state.walk_shoot_active);

    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 1, 1, 1);
    assert(state.projectiles[0].active);
    assert(state.shoot_active);
    assert(!state.walk_shoot_active);

    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 0, 1, 1);
    assert(state.projectiles[0].active);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0), 0, 1, 1);
    assert(!state.shoot_release_pending);
    assert(state.projectiles[0].active);
}

static void test_airborne_charge_release_and_boundaries(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0), 0, 1, 0);
    for (int i = 0; i < NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS; i++)
        tick_state(&state, (player_simulation_b_input_t){0}, 0, 1, 0);
    tick_state(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0), 0, 1, 0);
    assert(state.projectiles[1].effect == NORMAL_X_BUSTER_EFFECT_MID);
    assert(!state.shoot_release_pending);

    for (int i = 0; i < NORMAL_X_PARTIAL_SHOOT_POSE_TICKS - 1; i++)
        tick_state(&state, (player_simulation_b_input_t){0}, 0, 1, 0);
    assert(state.shoot_active);
    tick_state(&state, (player_simulation_b_input_t){0}, 0, 1, 0);
    assert(!state.shoot_active);
}

static void test_rejected_spawn_does_not_restart_attack(void)
{
    normal_x_shooting_state_t state;
    normal_x_shooting_init(&state);
    tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0));
    assert(state.shoot_active);
    state.shoot_cooldown_ticks = 2;
    tick(&state, edge(PLAYER_SIM_B_EVENT_PRESS, 0));
    assert(state.shoot_active);
    assert(state.shoot_pose_ticks == 1);
    assert(state.projectiles[1].active == 0);

    state.shoot_cooldown_ticks = 0;
    state.projectiles[1].active = 1;
    state.projectiles[2].active = 1;
    tick(&state, edge(PLAYER_SIM_B_EVENT_RELEASE, 0));
    assert(state.projectiles[0].active);
    assert(state.projectiles[1].active);
    assert(state.projectiles[2].active);
}

static void test_scheduler_partitions(void)
{
    const uint32_t partitions[][4] = {{1,1,1,1}, {2,2,0,0}, {3,1,0,0}, {0,4,0,0}};
    int reference_x = -1;
    for (unsigned case_index = 0; case_index < 4; case_index++) {
        player_simulation_scheduler_t scheduler;
        normal_x_shooting_state_t state;
        player_simulation_scheduler_init(&scheduler, 0);
        normal_x_shooting_init(&state);
        joypad_buttons_t pressed = {0};
        pressed.b = 1;
        player_simulation_scheduler_update(&scheduler, 0);
        player_simulation_scheduler_capture_with_held_b(&scheduler, pressed,
                                                        (joypad_buttons_t){0}, 1);
        uint32_t vblank = 0;
        for (unsigned part = 0; part < 4; part++) {
            vblank += partitions[case_index][part];
            uint32_t ticks = player_simulation_scheduler_update(&scheduler, vblank);
            for (uint32_t i = 0; i < ticks; i++) {
                player_simulation_b_input_t input =
                    player_simulation_scheduler_b_input_for_tick(&scheduler, i);
                tick(&state, input);
            }
            player_simulation_scheduler_consume(&scheduler, ticks);
        }
        assert(state.projectiles[0].active);
        if (reference_x < 0) reference_x = state.projectiles[0].x_fp;
        assert(state.projectiles[0].x_fp == reference_x);
    }
}

static void test_overflow_recovery_is_not_a_press(void)
{
    player_simulation_scheduler_t scheduler;
    normal_x_shooting_state_t state;
    player_simulation_scheduler_init(&scheduler, 100);
    for (uint32_t i = 0; i < PLAYER_SIM_B_EVENT_QUEUE_CAPACITY + 2u; i++) {
        joypad_buttons_t held = {0};
        joypad_buttons_t pressed = {0};
        joypad_buttons_t released = {0};
        held.b = (i & 1u) != 0;
        pressed.b = held.b;
        released.b = !held.b;
        player_simulation_scheduler_update(&scheduler, 100);
        player_simulation_scheduler_capture_with_held_b(
            &scheduler, pressed, released, held.b);
    }
    player_simulation_scheduler_capture_with_held_b(
        &scheduler, (joypad_buttons_t){0}, (joypad_buttons_t){0}, 0);
    player_simulation_scheduler_update(&scheduler, 101);
    normal_x_shooting_init(&state);
    player_simulation_b_input_t input =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    assert(input.kind == PLAYER_SIM_B_EVENT_HELD_STATE);
    assert(input.event_count >= 1);
    assert(!input.held);
    for (uint8_t i = 0; i < input.event_count; i++)
        assert(input.events[i] == PLAYER_SIM_B_EVENT_HELD_STATE);
    tick(&state, input);
    assert(!state.projectiles[0].active);
}

int main(void)
{
    test_press_release_same_tick();
    test_thresholds_and_velocity();
    test_launch_and_shared_budget();
    test_walking_hold_expires_with_attack_timer();
    test_partial_and_full_shots_while_walking();
    test_air_dash_and_landing_shots();
    test_airborne_charge_release_and_boundaries();
    test_rejected_spawn_does_not_restart_attack();
    test_scheduler_partitions();
    test_overflow_recovery_is_not_a_press();
    return 0;
}
