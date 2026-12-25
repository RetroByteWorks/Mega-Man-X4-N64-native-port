#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

#include "normal_x_presentation.h"
#include "normal_x_shooting.h"
#include "player_simulation.h"
#include "player_simulation_scheduler.h"

bool stage_objects_apply_attack(stage_objects_t *objects, stage_asset_t *stage,
                                const combat_attack_t *attack)
{
    (void)objects;
    (void)stage;
    (void)attack;
    return false;
}

static const int walk_sequence[NORMAL_X_PRESENTATION_WALK_STEP_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
};

/* This is the production table passed by main.c, not a second animation
 * implementation. Keeping the fixture explicit makes its provenance visible
 * in the test output. */
static const int walk_durations[NORMAL_X_PRESENTATION_WALK_STEP_COUNT] = {
    2, 2, 2, 2, 2, 3, 2, 2, 3, 2, 2, 2, 3, 2, 2, 3,
};

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void present_state(normal_x_presentation_state_t *presentation,
                          int grounded, int moving,
                          int horizontal_position_moved,
                          uint32_t simulation_ticks, int dash_animation,
                          uint32_t vblank)
{
    normal_x_presentation_begin_frame(
        presentation, grounded, moving, horizontal_position_moved,
        simulation_ticks, dash_animation, 0, 0, 0, 1, 0, 0, 0, 0, 0,
        vblank);
    normal_x_presentation_advance_walking(
        presentation, 0, walk_sequence, walk_durations, vblank);
}

static player_simulation_b_input_t b_edge(uint8_t kind)
{
    player_simulation_b_input_t input = {0};
    input.kind = (player_simulation_b_event_kind_t)kind;
    input.events[0] = kind;
    input.event_count = 1;
    input.held = kind == PLAYER_SIM_B_EVENT_PRESS;
    return input;
}

static void shooting_tick_with_movement(normal_x_shooting_state_t *state,
                                        player_simulation_b_input_t input,
                                        int grounded, int moving)
{
    normal_x_shooting_tick(state, input,
                           100 * PHYSICS_ONE, 100 * PHYSICS_ONE,
                           0, grounded, moving, 0, 1,
                           NULL, NULL, false, 0);
}

static void shooting_tick(normal_x_shooting_state_t *state,
                          player_simulation_b_input_t input, int grounded)
{
    shooting_tick_with_movement(state, input, grounded, 1);
}

static void test_walking_render_partitions(void)
{
    normal_x_presentation_state_t presentation;
    normal_x_presentation_init(&presentation, 0);

    /* One simulation tick starts movement. */
    present_state(&presentation, 1, 1, 1, 1, 0, 0);
    require(presentation.walking_state && presentation.entering_walking_state,
            "walking did not enter after a moving simulation batch");
    int frame_before_zero_tick = presentation.walk_frame_index;

    /* A render-only iteration preserves the existing walking state and lets
     * the VBlank-owned cursor continue independently of simulation progress. */
    present_state(&presentation, 1, 1, 0, 0, 0, 1);
    require(presentation.walking_state && !presentation.entering_walking_state,
            "walking stopped during a zero-tick render iteration");
    present_state(&presentation, 1, 1, 0, 0, 0, 2);
    require(presentation.walking_state &&
                (presentation.walk_frame_index != frame_before_zero_tick ||
                 presentation.walk_animation_step != 0),
            "walking cursor did not remain presentation-owned across zero ticks");

    /* A later one-tick and multiple-tick batch continues without a reset. */
    present_state(&presentation, 1, 1, 1, 1, 0, 2);
    require(presentation.walking_state && !presentation.entering_walking_state,
            "walking reset after a zero-tick render iteration");
    present_state(&presentation, 1, 1, 1, 2, 0, 4);
    require(presentation.walking_state && !presentation.entering_walking_state,
            "walking did not continue across a multiple-tick batch");

    printf("walking partitions: zero_tick_preserved=1 cursor=%d step=%d\n",
           presentation.walk_frame_index,
           presentation.walk_animation_step);
}

static void test_walking_transitions(void)
{
    normal_x_presentation_state_t presentation;
    normal_x_presentation_init(&presentation, 10);

    present_state(&presentation, 1, 1, 1, 1, 0, 10);
    present_state(&presentation, 1, 1, 1, 1, 0, 12);
    require(presentation.walk_animation_step != 0,
            "walking cursor did not advance during VBlank elapsed time");

    /* Subpixel movement remains walking even if the integer pixel is stable. */
    present_state(&presentation, 1, 1, 1, 1, 0, 13);
    require(presentation.walking_state,
            "subpixel movement incorrectly stopped walking");

    /* Stopping, blocked movement, jumping and dash are genuine exits. */
    present_state(&presentation, 1, 0, 0, 1, 0, 14);
    require(!presentation.walking_state,
            "walking remained active after movement input stopped");
    present_state(&presentation, 1, 1, 0, 1, 0, 15);
    require(!presentation.walking_state,
            "blocked movement incorrectly entered walking");
    present_state(&presentation, 0, 1, 0, 1, 0, 16);
    require(!presentation.walking_state,
            "jumping incorrectly retained grounded walking");
    present_state(&presentation, 1, 1, 1, 1, 1, 17);
    require(!presentation.walking_state,
            "dash incorrectly retained ordinary walking");
    present_state(&presentation, 1, 1, 1, 1, 0, 18);
    require(presentation.entering_walking_state &&
                presentation.walk_animation_step == 0 &&
                presentation.walk_frame_index == 0,
            "walking cursor did not reset after a genuine exit and re-entry");
    printf("walking transitions: subpixel=1 stop=1 blocked=1 jump=1 dash=1\n");
}

static void test_walking_cursor_reset_without_integer_motion(void)
{
    normal_x_presentation_state_t presentation;
    normal_x_presentation_init(&presentation, 10);

    present_state(&presentation, 1, 1, 1, 1, 0, 10);
    present_state(&presentation, 1, 1, 1, 1, 0, 11);
    require(presentation.walking_state,
            "walking stopped merely because integer position was unchanged");
    present_state(&presentation, 1, 0, 0, 1, 0, 12);
    require(!presentation.walking_state,
            "walking did not stop on the actual movement transition");
    present_state(&presentation, 1, 1, 1, 1, 0, 13);
    require(presentation.entering_walking_state &&
                presentation.walk_animation_step == 0 &&
                presentation.walk_frame_index == 0,
            "walking cursor did not reset on re-entry");
    printf("walking cursor reset: step=%d frame=%d\n",
           presentation.walk_animation_step, presentation.walk_frame_index);
}

static void present_attack_state(normal_x_presentation_state_t *presentation,
                                 normal_x_shooting_state_t *shooting,
                                 int grounded, int moving, int just_landed,
                                 uint32_t vblank)
{
    normal_x_presentation_begin_frame(
        presentation, grounded, moving, moving, 1, 0, 0, 0, 0, 1,
        shooting->shoot_active, shooting->walk_shoot_active,
        shooting->shoot_just_started, grounded ? 0 : 1, just_landed, vblank);
}

static void prepare_airborne_shot(normal_x_shooting_state_t *shooting,
                                  int charge_ticks, int expected_limit)
{
    normal_x_shooting_init(shooting);
    shooting_tick(shooting, b_edge(PLAYER_SIM_B_EVENT_PRESS), 0);
    for (int tick = 0; tick < charge_ticks; tick++) {
        shooting_tick(shooting, (player_simulation_b_input_t){0}, 0);
    }
    shooting_tick(shooting, b_edge(PLAYER_SIM_B_EVENT_RELEASE), 0);
    require(shooting->shoot_active,
            "landing fixture did not leave a shot pose active");
    require(shooting->shoot_pose_limit == expected_limit,
            "landing fixture selected the wrong shooting duration");
}

static void test_landing_attack_ownership(int charge_ticks, int expected_limit,
                                          const char *charge_name)
{
    normal_x_shooting_state_t shooting;
    normal_x_presentation_state_t moving_presentation;
    normal_x_presentation_state_t stationary_presentation;
    prepare_airborne_shot(&shooting, charge_ticks, expected_limit);

    normal_x_presentation_init(&moving_presentation, 0);
    normal_x_presentation_init(&stationary_presentation, 0);

    /* Consume the firing boundary and one airborne simulation tick before
     * landing, matching the production order. */
    present_attack_state(&moving_presentation, &shooting, 0, 1, 0, 0);
    shooting_tick(&shooting, (player_simulation_b_input_t){0}, 0);
    require(shooting.shoot_active,
            "landing fixture expired before the landing transition");

    int pose_ticks_before_landing = shooting.shoot_pose_ticks;
    int pose_limit_before_landing = shooting.shoot_pose_limit;
    shooting_tick_with_movement(&shooting,
                                (player_simulation_b_input_t){0}, 1, 1);
    require(shooting.shoot_pose_ticks == pose_ticks_before_landing + 1,
            "moving landing reset or extended the shooting timer");
    require(shooting.shoot_pose_limit == pose_limit_before_landing,
            "moving landing changed the shooting duration");
    require(shooting.walk_shoot_active && shooting.walk_shoot_starting,
            "moving landing did not enter the existing walk-shoot owner");

    present_attack_state(&moving_presentation, &shooting, 1, 1, 1, 1);
    require(moving_presentation.attack_variant ==
                NORMAL_X_ATTACK_VARIANT_NONE,
            "moving landing retained LAND ownership over walk-shoot");
    int walk_start_step = shooting.walk_shoot_start_step;
    int walk_start_ticks = shooting.walk_shoot_ticks;

    shooting_tick_with_movement(&shooting,
                                (player_simulation_b_input_t){0}, 1, 1);
    present_attack_state(&moving_presentation, &shooting, 1, 1, 0, 2);
    require(moving_presentation.attack_variant ==
                NORMAL_X_ATTACK_VARIANT_NONE,
            "LAND ownership returned after moving walk-shoot transition");
    require(shooting.walk_shoot_start_step >= walk_start_step &&
                shooting.walk_shoot_ticks > walk_start_ticks,
            "moving landing reset the walk-shoot cursor");

    int expected_remaining = shooting.shoot_pose_limit -
                             shooting.shoot_pose_ticks;
    int elapsed_after_landing = 1;
    while (shooting.shoot_active) {
        shooting_tick_with_movement(&shooting,
                                    (player_simulation_b_input_t){0}, 1, 1);
        present_attack_state(&moving_presentation, &shooting, 1, 1, 0,
                             (uint32_t)(2 + elapsed_after_landing));
        if (shooting.shoot_active) {
            require(moving_presentation.attack_variant ==
                        NORMAL_X_ATTACK_VARIANT_NONE,
                    "moving walk-shoot lost ownership before timer expiry");
        }
        elapsed_after_landing++;
    }
    require(elapsed_after_landing == expected_remaining + 1,
            "moving landing did not preserve the expected remaining duration");
    require(moving_presentation.attack_variant ==
                NORMAL_X_ATTACK_VARIANT_NONE,
            "moving landing did not clear presentation ownership at expiry");

    /* A stationary landing with the same charge retains the PS1 LAND pose. */
    prepare_airborne_shot(&shooting, charge_ticks, expected_limit);
    present_attack_state(&stationary_presentation, &shooting, 0, 1, 0, 0);
    shooting_tick(&shooting, (player_simulation_b_input_t){0}, 0);
    int stationary_pose_before = shooting.shoot_pose_ticks;
    shooting_tick_with_movement(&shooting,
                                (player_simulation_b_input_t){0}, 1, 0);
    require(shooting.shoot_pose_ticks == stationary_pose_before + 1,
            "stationary landing reset or extended the shooting timer");
    require(!shooting.walk_shoot_active,
            "stationary landing entered walk-shoot unexpectedly");
    present_attack_state(&stationary_presentation, &shooting, 1, 0, 1, 1);
    require(stationary_presentation.attack_variant ==
                NORMAL_X_ATTACK_VARIANT_LAND,
            "stationary landing did not retain LAND ownership");
    printf("landing ownership: charge=%s moving_walk_shoot=1 stationary_land=1\n",
           charge_name);
}

static void test_airborne_pose_recovery(int charge_ticks, int expected_limit,
                                        NormalXBusterEffect expected_effect)
{
    normal_x_shooting_state_t shooting;
    normal_x_presentation_state_t presentation;
    normal_x_shooting_init(&shooting);
    normal_x_presentation_init(&presentation, 0);

    shooting_tick(&shooting, b_edge(PLAYER_SIM_B_EVENT_PRESS), 0);
    require(shooting.shoot_active && shooting.shoot_just_started,
            "airborne shot did not activate its shared timer");
    normal_x_presentation_begin_frame(
        &presentation, 0, 1, 1, 1, 0, 0, 0, 0, 1,
        shooting.shoot_active, 0, shooting.shoot_just_started, 1, 0, 0);
    require(presentation.attack_variant == NORMAL_X_ATTACK_VARIANT_NONE,
            "new airborne shot skipped its start-frame ownership boundary");

    for (int tick = 0; tick < charge_ticks; tick++) {
        shooting_tick(&shooting, (player_simulation_b_input_t){0}, 0);
    }
    shooting_tick(&shooting, b_edge(PLAYER_SIM_B_EVENT_RELEASE), 0);
    require(shooting.shoot_pose_limit == expected_limit,
            "airborne charge selected the wrong recovery duration");
    int effect_found = 0;
    for (int index = 0; index < NORMAL_X_PROJECTILE_COUNT; index++) {
        if (shooting.projectiles[index].effect == expected_effect) {
            effect_found = 1;
        }
    }
    require(effect_found, "airborne charge selected the wrong projectile effect");

    uint32_t vblank = 1;
    if (shooting.shoot_just_started) {
        normal_x_presentation_begin_frame(
            &presentation, 0, 1, 1, 1, 0, 0, 0, 0, 1,
            shooting.shoot_active, 0, shooting.shoot_just_started, 1, 0,
            vblank++);
        require(presentation.attack_variant == NORMAL_X_ATTACK_VARIANT_NONE,
                "charged airborne shot skipped its start-frame boundary");
        shooting_tick(&shooting, (player_simulation_b_input_t){0}, 0);
    }
    int active_frames = 0;
    while (shooting.shoot_active && active_frames < 100) {
        normal_x_presentation_begin_frame(
            &presentation, 0, 1, 1, 1, 0, 0, 0, 0, 1,
            shooting.shoot_active, 0, shooting.shoot_just_started, 1, 0,
            vblank++);
        require(presentation.attack_variant == NORMAL_X_ATTACK_VARIANT_JUMP,
                "airborne attack pose did not own recovery while timer active");
        shooting_tick(&shooting, (player_simulation_b_input_t){0}, 0);
        active_frames++;
    }
    require(!shooting.shoot_active && active_frames < 100,
            "airborne attack timer did not expire deterministically");
    normal_x_presentation_begin_frame(
            &presentation, 0, 1, 1, 1, 0, 0, 0, 0, 1,
        shooting.shoot_active, 0, shooting.shoot_just_started, 1, 0, vblank);
    require(presentation.attack_variant == NORMAL_X_ATTACK_VARIANT_NONE,
            "airborne attack pose did not clear at timer expiration");
    printf("airborne recovery: charge=%d pose_limit=%d active_ticks=%d\n",
           charge_ticks, expected_limit, active_frames);
}

static uint64_t monotonic_ns(void)
{
    struct timeval now;
    gettimeofday(&now, NULL);
    return (uint64_t)now.tv_sec * 1000000000ull +
           (uint64_t)now.tv_usec * 1000ull;
}

static void test_scheduler_timing(void)
{
    const uint32_t normal_frames = 60;
    player_simulation_scheduler_t normal;
    player_simulation_scheduler_init(&normal, 0);
    uint64_t wall_start = monotonic_ns();
    uint32_t normal_ticks = 0;
    for (uint32_t frame = 1; frame <= normal_frames; frame++) {
        uint32_t ticks = player_simulation_scheduler_update(&normal, frame);
        normal_ticks += ticks;
        player_simulation_scheduler_consume(&normal, ticks);
    }
    uint64_t normal_wall_ns = monotonic_ns() - wall_start;

    player_simulation_scheduler_t overloaded;
    player_simulation_scheduler_init(&overloaded, 0);
    wall_start = monotonic_ns();
    uint32_t overloaded_ticks = 0;
    for (uint32_t frame = 1; frame <= normal_frames; frame++) {
        uint32_t ticks = player_simulation_scheduler_update(&overloaded,
                                                            frame * 8u);
        overloaded_ticks += ticks;
        player_simulation_scheduler_consume(&overloaded, ticks);
    }
    uint64_t overloaded_wall_ns = monotonic_ns() - wall_start;

    /* 60 VBlanks per second is the simulation's clock contract. The host
     * duration is reported as measured test-process time, not gameplay time. */
    require(normal_ticks == 60, "normal scheduler did not preserve VBlank ticks");
    require(overloaded_ticks == 240,
            "overloaded scheduler did not enforce its four-tick cap");
    printf("scheduler timing: normal sim_us=%u virtual_wall_us=%u host_wall_us=%llu; "
           "overloaded sim_us=%u virtual_wall_us=%u host_wall_us=%llu\n",
           normal_ticks * 16667u, normal_frames * 16667u,
           (unsigned long long)(normal_wall_ns / 1000ull),
           overloaded_ticks * 16667u, normal_frames * 8u * 16667u,
           (unsigned long long)(overloaded_wall_ns / 1000ull));
}

int main(void)
{
    test_walking_render_partitions();
    test_walking_transitions();
    test_walking_cursor_reset_without_integer_motion();
    test_landing_attack_ownership(0, NORMAL_X_SHOOT_POSE_TICKS, "low");
    test_landing_attack_ownership(NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS,
                                  NORMAL_X_PARTIAL_SHOOT_POSE_TICKS,
                                  "partial");
    test_landing_attack_ownership(NORMAL_X_BUSTER_CHARGE_MAX_TICKS,
                                  NORMAL_X_FULL_SHOOT_POSE_TICKS,
                                  "full");
    test_airborne_pose_recovery(0, NORMAL_X_SHOOT_POSE_TICKS,
                                NORMAL_X_BUSTER_EFFECT_LOW);
    test_airborne_pose_recovery(NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS,
                                NORMAL_X_PARTIAL_SHOOT_POSE_TICKS,
                                NORMAL_X_BUSTER_EFFECT_MID);
    test_airborne_pose_recovery(NORMAL_X_BUSTER_CHARGE_MAX_TICKS,
                                NORMAL_X_FULL_SHOOT_POSE_TICKS,
                                NORMAL_X_BUSTER_EFFECT_FULL);
    test_scheduler_timing();
    return EXIT_SUCCESS;
}
