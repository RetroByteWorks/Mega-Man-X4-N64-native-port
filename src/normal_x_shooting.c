#include "normal_x_shooting.h"

#include <stddef.h>

#include "player_simulation.h"

typedef struct {
    int left_x;
    int right_x;
    int y;
} NormalXBusterMuzzleOffset;

static const NormalXBusterMuzzleOffset muzzle_offsets[] = {
    { 4, 43, 17 }, { 3, 43, 17 }, { 4, 43, 17 },
    { 5, 42, 15 }, { 7, 40, 17 },
};

static const int art_front_right[] = { 2, 1, 1, 1 };
static const int art_front_left[] = { 29, 30, 30, 30 };
static const int full_front_right[] = { 4, 3, 3 };
static const int full_front_left[] = { 59, 60, 60 };

static const NormalXBusterMuzzleOffset *muzzle_offset(int step)
{
    if (step < 0) step = 0;
    if (step >= (int)(sizeof(muzzle_offsets) / sizeof(muzzle_offsets[0]))) {
        step = (int)(sizeof(muzzle_offsets) / sizeof(muzzle_offsets[0])) - 1;
    }
    return &muzzle_offsets[step];
}

static NormalXBusterEffect effect_for_charge(int charge_ticks)
{
    if (charge_ticks >= NORMAL_X_BUSTER_CHARGE_MAX_TICKS) {
        return NORMAL_X_BUSTER_EFFECT_FULL;
    }
    if (charge_ticks >= NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS) {
        return NORMAL_X_BUSTER_EFFECT_MID;
    }
    return NORMAL_X_BUSTER_EFFECT_LOW;
}

static int speed_fp(NormalXBusterEffect effect)
{
    switch (effect) {
    case NORMAL_X_BUSTER_EFFECT_FULL: return 10 * PHYSICS_ONE;
    case NORMAL_X_BUSTER_EFFECT_MID: return 8 * PHYSICS_ONE;
    default: return 27 * PHYSICS_ONE / 4; /* 6.75 pixels/tick */
    }
}

static int projectile_front_x(const NormalXBusterProjectile *projectile)
{
    int frame = projectile->animation_frame;
    if (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL) {
        if (frame < 0) frame = 0;
        if (frame >= NORMAL_X_FULL_BUSTER_FRAME_COUNT) {
            frame = NORMAL_X_FULL_BUSTER_FRAME_COUNT - 1;
        }
        return projectile->facing_left ? full_front_left[frame]
                                       : full_front_right[frame];
    }
    if (frame < 0) frame = 0;
    if (frame >= NORMAL_X_BUSTER_FRAME_COUNT) {
        frame = NORMAL_X_BUSTER_FRAME_COUNT - 1;
    }
    return projectile->facing_left ? art_front_left[frame]
                                   : art_front_right[frame];
}

static void place_at_muzzle(NormalXBusterProjectile *projectile,
                            int player_x_fp, int player_y_fp)
{
    projectile->x_fp = player_x_fp +
        (projectile->muzzle_x - projectile_front_x(projectile)) * PHYSICS_ONE;
    projectile->y_fp = player_y_fp +
        (projectile->muzzle_y - 19) * PHYSICS_ONE;
}

static combat_box_t combat_box(NormalXBusterEffect effect)
{
    switch (effect) {
    case NORMAL_X_BUSTER_EFFECT_MID: return (combat_box_t){-13, -7, 0x1D, 0x0D};
    case NORMAL_X_BUSTER_EFFECT_FULL: return (combat_box_t){-34, -19, 0x40, 0x24};
    default: return (combat_box_t){-10, -6, 0x12, 0x0B};
    }
}

static uint8_t weapon_id(NormalXBusterEffect effect)
{
    switch (effect) {
    case NORMAL_X_BUSTER_EFFECT_MID: return 9;
    case NORMAL_X_BUSTER_EFFECT_FULL: return 0x12;
    default: return 0;
    }
}

bool normal_x_shooting_projectile_attack(
    const NormalXBusterProjectile *projectile, combat_attack_t *attack)
{
    int origin_x;
    int origin_y;

    if (!projectile || !attack || !projectile->active ||
        !projectile->launched) {
        return false;
    }
    origin_x = projectile->x_fp / PHYSICS_ONE +
        (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL ? 32 : 16);
    origin_y = projectile->y_fp / PHYSICS_ONE +
        (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL ? 16 : 19);
    *attack = (combat_attack_t){
        .x = origin_x,
        .y = origin_y,
        .local_box = combat_box(projectile->effect),
        .facing_left = projectile->facing_left != 0,
        .token = projectile->combat_token,
        .weapon_id = weapon_id(projectile->effect),
        .consumes_on_hit = true,
    };
    return true;
}

static int spawn(normal_x_shooting_state_t *state,
                 int player_x_fp, int player_y_fp, int shoot_step,
                 int facing_left, int walking, int charge_ticks)
{
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
        NormalXBusterProjectile *projectile = &state->projectiles[i];
        if (projectile->active) continue;
        const NormalXBusterMuzzleOffset *offset = muzzle_offset(shoot_step);
        projectile->active = 1;
        projectile->launched = 0;
        projectile->launch_ticks = 0;
        projectile->animation_frame = 0;
        projectile->animation_ticks = 0;
        projectile->effect_ticks = 0;
        projectile->effect = effect_for_charge(charge_ticks);
        projectile->combat_token = state->next_combat_token++;
        if (state->next_combat_token == 0) state->next_combat_token = 1;
        projectile->facing_left = facing_left;
        projectile->muzzle_x = facing_left ? offset->left_x : offset->right_x;
        projectile->muzzle_y = walking ? 12 : offset->y;
        projectile->effect_x_fp = player_x_fp + projectile->muzzle_x * PHYSICS_ONE;
        projectile->effect_y_fp = player_y_fp + projectile->muzzle_y * PHYSICS_ONE;
        projectile->velocity_x_fp = facing_left ? -speed_fp(projectile->effect)
                                                : speed_fp(projectile->effect);
        place_at_muzzle(projectile, player_x_fp, player_y_fp);
        return 1;
    }
    return 0;
}

static void advance_projectiles(normal_x_shooting_state_t *state,
                                int player_x_fp, int player_y_fp,
                                int camera_world_x,
                                stage_objects_t *objects, stage_asset_t *stage,
                                bool collision_ready)
{
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
        NormalXBusterProjectile *projectile = &state->projectiles[i];
        if (!projectile->active) continue;

        if (!projectile->launched) {
            projectile->launch_ticks++;
            projectile->effect_ticks++;
            if (projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW) {
                projectile->animation_frame = projectile->launch_ticks < 2 ? 0
                    : projectile->launch_ticks < 3 ? 1 : 2;
            } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID) {
                projectile->animation_frame = projectile->launch_ticks <
                    NORMAL_X_MID_BUSTER_FRAME_COUNT
                    ? projectile->launch_ticks : NORMAL_X_MID_BUSTER_FRAME_COUNT - 1;
            } else {
                projectile->animation_frame = projectile->launch_ticks / 2;
                if (projectile->animation_frame >= NORMAL_X_FULL_BUSTER_FRAME_COUNT)
                    projectile->animation_frame = NORMAL_X_FULL_BUSTER_FRAME_COUNT - 1;
            }
            if (projectile->launch_ticks >= NORMAL_X_PROJECTILE_LAUNCH_TICKS)
                projectile->launched = 1;
            place_at_muzzle(projectile, player_x_fp, player_y_fp);
            continue;
        }

        projectile->effect_ticks++;
        if (projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW) {
            projectile->animation_frame = 3;
        } else {
            int frame_ticks = projectile->effect == NORMAL_X_BUSTER_EFFECT_MID
                ? NORMAL_X_MID_PROJECTILE_FRAME_TICKS
                : NORMAL_X_FULL_PROJECTILE_FRAME_TICKS;
            int frame_count = projectile->effect == NORMAL_X_BUSTER_EFFECT_MID
                ? NORMAL_X_MID_BUSTER_FRAME_COUNT : NORMAL_X_FULL_BUSTER_FRAME_COUNT;
            projectile->animation_ticks++;
            projectile->animation_frame =
                (projectile->animation_ticks / frame_ticks) % frame_count;
        }
        projectile->x_fp += projectile->velocity_x_fp;

        if (collision_ready && objects && stage) {
            combat_attack_t attack = {
                0
            };
            (void)normal_x_shooting_projectile_attack(projectile, &attack);
            if (stage_objects_apply_attack(objects, stage, &attack)) {
                projectile->active = 0;
                continue;
            }
        }

        int screen_x = projectile->x_fp / PHYSICS_ONE - camera_world_x;
        if (screen_x + NORMAL_X_BUSTER_FRAME_WIDTH < 0 || screen_x > 320)
            projectile->active = 0;
    }
}

static void start_pose(normal_x_shooting_state_t *state, int charge_ticks)
{
    state->shoot_active = 1;
    state->shoot_step = 0;
    state->shoot_ticks = 0;
    state->shoot_pose_ticks = 0;
    state->shoot_pose_limit = charge_ticks >= NORMAL_X_BUSTER_CHARGE_MAX_TICKS
        ? NORMAL_X_FULL_SHOOT_POSE_TICKS
        : charge_ticks >= NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS
            ? NORMAL_X_PARTIAL_SHOOT_POSE_TICKS : NORMAL_X_SHOOT_POSE_TICKS;
    state->shoot_just_started = 1;
    state->shoot_charge_ticks = charge_ticks;
}

static void advance_pose(normal_x_shooting_state_t *state)
{
    if (!state->shoot_active) return;
    state->shoot_pose_ticks++;
    if (state->shoot_pose_ticks >= state->shoot_pose_limit) {
        state->shoot_active = 0;
        state->shoot_step = 0;
        state->shoot_ticks = 0;
        state->shoot_pose_ticks = 0;
        state->shoot_charge_ticks = 0;
        state->walk_shoot_active = 0;
        state->walk_shoot_starting = 0;
        state->walk_shoot_start_step = 0;
        state->walk_shoot_loop_step = 0;
        state->walk_shoot_ticks = 0;
        return;
    }
    state->shoot_ticks++;
    if (state->shoot_charge_ticks >= NORMAL_X_BUSTER_CHARGE_MAX_TICKS) {
        static const int durations[] = {2, 5, 3, 8, 7, 5, 96};
        if (state->shoot_ticks >= durations[state->shoot_step]) {
            state->shoot_ticks = 0;
            if (state->shoot_step < 6) state->shoot_step++;
        }
    } else if (state->shoot_charge_ticks >= NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS) {
        static const int durations[] = {2, 3, 12, 4, 96};
        if (state->shoot_ticks >= durations[state->shoot_step]) {
            state->shoot_ticks = 0;
            if (state->shoot_step < 4) state->shoot_step++;
        }
    } else if (state->shoot_ticks >= 20) {
        state->shoot_ticks = 0;
    }
}

static void advance_walk_pose(normal_x_shooting_state_t *state,
                              int grounded, int moving, int dash,
                              int available)
{
    if (!state->walk_shoot_active) return;
    if (!state->shoot_active || !grounded || !moving || dash || !available)
        return;

    const int *durations = state->walk_shoot_starting
        ? (const int[]){3, 3, 96} : (const int[]){2,2,2,3,2,2,3,2,2,2,3,2,2,2};
    int count = state->walk_shoot_starting ? 3 : 14;
    int step = state->walk_shoot_starting ? state->walk_shoot_start_step
                                          : state->walk_shoot_loop_step;
    state->walk_shoot_ticks++;
    if (state->walk_shoot_ticks < durations[step]) return;
    state->walk_shoot_ticks = 0;
    if (state->walk_shoot_starting) {
        if (state->walk_shoot_start_step < count - 2) state->walk_shoot_start_step++;
        else { state->walk_shoot_starting = 0; state->walk_shoot_loop_step = 0; }
    } else {
        state->walk_shoot_loop_step = (state->walk_shoot_loop_step + 1) % count;
    }
}

static int try_fire(normal_x_shooting_state_t *state, int charge_ticks,
                    int player_x_fp, int player_y_fp, int facing_left,
                    int moving)
{
    if (state->shoot_cooldown_ticks != 0) return 0;
    NormalXBusterEffect effect = effect_for_charge(charge_ticks);
    if (!spawn(state, player_x_fp, player_y_fp, state->shoot_step,
               facing_left, moving, charge_ticks)) return 0;
    state->shoot_cooldown_ticks = effect == NORMAL_X_BUSTER_EFFECT_LOW ? 6 : 15;
    start_pose(state, charge_ticks);
    return 1;
}

void normal_x_shooting_init(normal_x_shooting_state_t *state)
{
    *state = (normal_x_shooting_state_t){0};
    state->shoot_pose_limit = NORMAL_X_SHOOT_POSE_TICKS;
    state->next_combat_token = 1;
}

void normal_x_shooting_tick(
    normal_x_shooting_state_t *state, player_simulation_b_input_t b_input,
    int player_x_fp, int player_y_fp, int facing_left, int grounded, int moving,
    int ground_dash_active, int walk_shoot_available,
    stage_objects_t *objects, stage_asset_t *stage, bool collision_ready,
    int camera_world_x)
{
    /* A newly fired pose remains marked only for its firing simulation tick.
     * The animation owner consumes this to preserve the PS1 ordering where
     * player_check_shoot() returns before func_80038568() switches tables. */
    state->shoot_just_started = 0;
    if (state->shoot_cooldown_ticks > 0) state->shoot_cooldown_ticks--;
    advance_projectiles(state, player_x_fp, player_y_fp, camera_world_x,
                        objects, stage, collision_ready);
    advance_pose(state);
    advance_walk_pose(state, grounded, moving, ground_dash_active,
                      walk_shoot_available);

    /* Charge belongs to the previously committed held state. The event list
     * is then applied in order, so a same-tick tap never gains a fake tick. */
    if (state->b_held && state->charging_buster &&
        state->charge_ticks < NORMAL_X_BUSTER_CHARGE_MAX_TICKS)
        state->charge_ticks++;

    if (b_input.event_count == 0) {
        if (b_input.kind == PLAYER_SIM_B_EVENT_HELD_STATE)
            state->b_held = b_input.held != 0;
    }
    for (uint8_t i = 0; i < b_input.event_count; i++) {
        switch ((player_simulation_b_event_kind_t)b_input.events[i]) {
        case PLAYER_SIM_B_EVENT_PRESS:
            state->b_held = 1;
            if (!state->charging_buster) {
                state->charging_buster = 1;
                state->charge_ticks = 0;
            }
            (void)try_fire(state, 0, player_x_fp, player_y_fp, facing_left,
                           moving);
            break;
        case PLAYER_SIM_B_EVENT_RELEASE:
            state->b_held = 0;
            if (state->charging_buster) {
                int charge = state->charge_ticks;
                state->charging_buster = 0;
                state->charge_ticks = 0;
                if (charge >= NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS) {
                    if (!try_fire(state, charge, player_x_fp, player_y_fp,
                                  facing_left, moving)) {
                        state->shoot_release_pending = 1;
                        state->pending_shot_charge_ticks = charge;
                    }
                }
            }
            break;
        case PLAYER_SIM_B_EVENT_HELD_STATE:
            state->b_held = b_input.held != 0;
            break;
        default: break;
        }
    }

    if (state->shoot_release_pending && !state->b_held) {
        if (try_fire(state, state->pending_shot_charge_ticks,
                     player_x_fp, player_y_fp, facing_left, moving)) {
            state->shoot_release_pending = 0;
            state->pending_shot_charge_ticks = 0;
        }
    }

    /* The walk-shoot animation is a presentation of the successful-shot
     * attack timer, never of the held or charging state. */
    if (state->shoot_active && grounded && moving && !ground_dash_active &&
        walk_shoot_available) {
        if (!state->walk_shoot_active) {
            state->walk_shoot_active = 1;
            state->walk_shoot_starting = 1;
            state->walk_shoot_start_step = 0;
            state->walk_shoot_loop_step = 0;
            state->walk_shoot_ticks = 0;
        }
    }
}
