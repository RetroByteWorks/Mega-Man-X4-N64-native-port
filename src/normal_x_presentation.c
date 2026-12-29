#include "normal_x_presentation.h"

#include <stddef.h>

#ifndef NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
#define NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS 0
#endif

#if NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
#include <libdragon.h>

static uint32_t normal_x_jump_shoot_diag_last_simulation_tick;
static uint32_t normal_x_jump_shoot_diag_last_simulation_vblank;

static void normal_x_jump_shoot_diag_cursor_reset(
    const char *reason, const char *source,
    NormalXAttackVariant previous_variant, NormalXAttackVariant next_variant,
    int previous_step, int previous_ticks)
{
    debugf("JUMP_SHOOT_TRACE event=cursor_reset reason=%s source=%s "
           "simulation_tick=%u simulation_vblank=%u previous_variant=%d "
           "next_variant=%d previous_step=%d previous_ticks=%d\n",
           reason, source,
           (unsigned)normal_x_jump_shoot_diag_last_simulation_tick,
           (unsigned)normal_x_jump_shoot_diag_last_simulation_vblank,
           (int)previous_variant, (int)next_variant,
           previous_step, previous_ticks);
}
#endif

static const int normal_x_attack_jump_frames[] = { 34, 36, 38, 40 };
static const int normal_x_attack_jump_durations[] = { 2, 4, 6, 96 };
static const int normal_x_attack_fall_frames[] = { 42, 44, 46, 48 };
static const int normal_x_attack_fall_durations[] = { 4, 4, 4, 96 };
static const int normal_x_attack_land_frames[] = { 50, 52, 54, 54 };
static const int normal_x_attack_land_durations[] = { 3, 3, 2, 96 };

/* These Y origins are scoped to the 0x7A/0x7B presentation variants.  The
 * shared frame-origin table in main.c remains the fallback for every other
 * Normal X attack consumer, including the landing, dash and non-airborne
 * shooting paths. */
static const int normal_x_airborne_attack_frame_ids[] = {
    34, 36, 38, 40, 42, 44, 46, 48,
};
static const int normal_x_airborne_attack_origins_y[] = {
    48, 60, 62, 52, 61, 51, 61, 55,
};

int normal_x_presentation_airborne_attack_origin_y(int source_frame_id)
{
    for (size_t index = 0;
         index < sizeof(normal_x_airborne_attack_frame_ids) /
                    sizeof(normal_x_airborne_attack_frame_ids[0]);
         index++) {
        if (normal_x_airborne_attack_frame_ids[index] == source_frame_id) {
            return normal_x_airborne_attack_origins_y[index];
        }
    }
    return -1;
}

/* PS1 0x0A -> 0x7A and 0x0B -> 0x7B use explicit frame-index mappings.
 * They are numerically identical today, but are kept as separate contracts so
 * a table-layout change cannot silently make the cursors interchangeable. */
static const int normal_x_jump_to_attack_step[] = { 0, 1, 2, 3 };
static const int normal_x_fall_to_attack_step[] = { 0, 1, 2, 3 };
static const int normal_x_jump_durations[] = { 2, 4, 6, 96 };
static const int normal_x_fall_durations[] = { 4, 4, 4, 96 };
static const int normal_x_attack_dash_frames[] = {
    2, 4, 68, 70, 70, 72, 76, 74, 72, 76, 74,
};
static const int normal_x_attack_dash_durations[] = {
    1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
};
static const int normal_x_attack_dash_end_frames[] = { 78, 80, 82, 84, 84 };
static const int normal_x_attack_dash_end_durations[] = { 3, 2, 7, 5, 96 };

void normal_x_presentation_attack_variant_sequence(
    NormalXAttackVariant variant, const int **frames, const int **durations,
    int *count)
{
    switch (variant) {
    case NORMAL_X_ATTACK_VARIANT_JUMP:
        *frames = normal_x_attack_jump_frames;
        *durations = normal_x_attack_jump_durations;
        *count = (int)(sizeof(normal_x_attack_jump_frames) /
                       sizeof(normal_x_attack_jump_frames[0]));
        break;
    case NORMAL_X_ATTACK_VARIANT_FALL:
        *frames = normal_x_attack_fall_frames;
        *durations = normal_x_attack_fall_durations;
        *count = (int)(sizeof(normal_x_attack_fall_frames) /
                       sizeof(normal_x_attack_fall_frames[0]));
        break;
    case NORMAL_X_ATTACK_VARIANT_LAND:
        *frames = normal_x_attack_land_frames;
        *durations = normal_x_attack_land_durations;
        *count = (int)(sizeof(normal_x_attack_land_frames) /
                       sizeof(normal_x_attack_land_frames[0]));
        break;
    case NORMAL_X_ATTACK_VARIANT_DASH:
        *frames = normal_x_attack_dash_frames;
        *durations = normal_x_attack_dash_durations;
        *count = (int)(sizeof(normal_x_attack_dash_frames) /
                       sizeof(normal_x_attack_dash_frames[0]));
        break;
    case NORMAL_X_ATTACK_VARIANT_DASH_END:
        *frames = normal_x_attack_dash_end_frames;
        *durations = normal_x_attack_dash_end_durations;
        *count = (int)(sizeof(normal_x_attack_dash_end_frames) /
                       sizeof(normal_x_attack_dash_end_frames[0]));
        break;
    default:
        *frames = NULL;
        *durations = NULL;
        *count = 0;
        break;
    }
}

void normal_x_presentation_init(normal_x_presentation_state_t *state,
                                uint32_t vblank_count)
{
    if (!state) return;
    *state = (normal_x_presentation_state_t){
        .last_walk_vblank_count = vblank_count,
        .attack_variant = NORMAL_X_ATTACK_VARIANT_NONE,
        .last_attack_vblank_count = vblank_count,
    };
#if NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
    normal_x_jump_shoot_diag_cursor_reset(
        "state_initialization", "normal_x_presentation.c:init",
        NORMAL_X_ATTACK_VARIANT_NONE, NORMAL_X_ATTACK_VARIANT_NONE, 0, 0);
#endif
}

void normal_x_presentation_reset_walk(normal_x_presentation_state_t *state,
                                      uint32_t vblank_count)
{
    if (!state) return;
    state->walk_frame_index = 0;
    state->walk_animation_step = 0;
    state->walk_animation_ticks = 0;
    state->last_walk_vblank_count = vblank_count;
    state->was_walking_state = 0;
    state->walking_state = 0;
    state->entering_walking_state = 0;
}

void normal_x_presentation_begin_frame(
    normal_x_presentation_state_t *state,
    int grounded, int moving, int horizontal_position_moved,
    uint32_t simulation_ticks,
    int dash_animation, int ground_dash_active, int dash_animation_active,
    int batch_dash_stepped, int normal_x_selected, int shoot_active,
    int walk_shoot_active,
    int shoot_just_started, int air_animation_is_jump,
    int normal_x_just_landed, uint32_t vblank_count)
{
    if (!state) return;

    int walking_candidate = grounded && moving && !dash_animation;
    if (simulation_ticks == 0) {
        /* A render-only iteration cannot prove that movement stopped. Keep
         * the existing state, while still honoring grounded/input/dash exits. */
        state->walking_state = walking_candidate && state->was_walking_state;
    } else {
        /* Fixed-point movement distinguishes subpixel progress from a blocked
         * move that left the player at the same position. */
        state->walking_state = walking_candidate && horizontal_position_moved;
    }
    state->entering_walking_state =
        state->walking_state && !state->was_walking_state;
    if (state->entering_walking_state) {
        state->walk_animation_step = 0;
        state->walk_frame_index = 0;
        state->walk_animation_ticks = 0;
    }
    state->was_walking_state = state->walking_state;

    NormalXAttackVariant wanted = NORMAL_X_ATTACK_VARIANT_NONE;
    if (normal_x_selected && shoot_active && (!shoot_just_started ||
                         state->attack_variant != NORMAL_X_ATTACK_VARIANT_NONE)) {
        if (!grounded) {
            wanted = air_animation_is_jump
                ? NORMAL_X_ATTACK_VARIANT_JUMP
                : NORMAL_X_ATTACK_VARIANT_FALL;
        } else if (dash_animation_active) {
            wanted = NORMAL_X_ATTACK_VARIANT_DASH_END;
        } else if (ground_dash_active || dash_animation || batch_dash_stepped) {
            wanted = NORMAL_X_ATTACK_VARIANT_DASH;
        } else if (!walk_shoot_active || !moving) {
            /* PS1 enters shooting-walk directly when horizontal input is
             * active at landing. Once that owner exists, LAND must not take
             * precedence over it on later grounded frames. */
            if (normal_x_just_landed ||
                state->attack_variant == NORMAL_X_ATTACK_VARIANT_LAND) {
                wanted = NORMAL_X_ATTACK_VARIANT_LAND;
            }
        }
    }

    if (wanted != state->attack_variant) {
#if NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
        const char *reason = !shoot_active
            ? "shoot_pose_inactive_or_expired"
            : grounded
                ? "left_airborne_state"
                : dash_animation_active || ground_dash_active ||
                  batch_dash_stepped
                    ? "airborne_shooting_overridden_by_dash"
                    : "presentation_variant_transition";
        normal_x_jump_shoot_diag_cursor_reset(
            reason, "normal_x_presentation.c:begin_frame/wanted_transition",
            state->attack_variant, wanted, state->attack_animation_step,
            state->attack_animation_ticks);
#endif
        state->attack_variant = wanted;
        if (wanted != NORMAL_X_ATTACK_VARIANT_JUMP &&
            wanted != NORMAL_X_ATTACK_VARIANT_FALL) {
            state->airborne_attack_simulation_owned = 0;
        }
        if (wanted != NORMAL_X_ATTACK_VARIANT_DASH &&
            wanted != NORMAL_X_ATTACK_VARIANT_DASH_END) {
            state->attack_animation_step = 0;
            state->attack_animation_ticks = 0;
            state->last_attack_vblank_count = vblank_count;
        }
    } else if (state->attack_variant != NORMAL_X_ATTACK_VARIANT_NONE &&
               state->attack_variant != NORMAL_X_ATTACK_VARIANT_DASH &&
               state->attack_variant != NORMAL_X_ATTACK_VARIANT_DASH_END) {
        if (state->airborne_attack_simulation_owned &&
            (state->attack_variant == NORMAL_X_ATTACK_VARIANT_JUMP ||
             state->attack_variant == NORMAL_X_ATTACK_VARIANT_FALL)) {
            /* The fixed simulation loop has already advanced this cursor once
             * per simulation tick.  Do not add VBlank-based advancement when a
             * render follows several simulation ticks in the same frame. */
            state->last_attack_vblank_count = vblank_count;
            return;
        }
        const int *frames;
        const int *durations;
        int count;
        normal_x_presentation_attack_variant_sequence(
            state->attack_variant, &frames, &durations, &count);
        (void)frames;
        uint32_t elapsed_vblanks = vblank_count - state->last_attack_vblank_count;
        state->last_attack_vblank_count = vblank_count;
        while (elapsed_vblanks-- > 0 && count > 0) {
            if (durations[state->attack_animation_step] >= 96) break;
            state->attack_animation_ticks++;
            if (state->attack_animation_ticks <
                durations[state->attack_animation_step]) continue;
            state->attack_animation_ticks = 0;
            state->attack_animation_step++;
            if (state->attack_animation_step >= count) {
                if (state->attack_variant == NORMAL_X_ATTACK_VARIANT_DASH)
                    state->attack_animation_step = 8;
                else
                    state->attack_animation_step = count - 1;
            }
        }
    }
}

static int normal_x_airborne_attack_step(
    NormalXAttackVariant variant, int ordinary_animation_step)
{
    if (ordinary_animation_step < 0 || ordinary_animation_step >= 4) {
        return -1;
    }
    return variant == NORMAL_X_ATTACK_VARIANT_JUMP
        ? normal_x_jump_to_attack_step[ordinary_animation_step]
        : normal_x_fall_to_attack_step[ordinary_animation_step];
}

static int normal_x_airborne_ordinary_duration(
    NormalXAttackVariant variant, int ordinary_animation_step)
{
    if (ordinary_animation_step < 0 || ordinary_animation_step >= 4) {
        return 0;
    }
    return variant == NORMAL_X_ATTACK_VARIANT_JUMP
        ? normal_x_jump_durations[ordinary_animation_step]
        : normal_x_fall_durations[ordinary_animation_step];
}

static void normal_x_presentation_advance_airborne_attack(
    normal_x_presentation_state_t *state)
{
    const int *frames;
    const int *durations;
    int count;
    normal_x_presentation_attack_variant_sequence(
        state->attack_variant, &frames, &durations, &count);
    (void)frames;
    if (!durations || count <= 0 || state->attack_animation_step < 0 ||
        state->attack_animation_step >= count ||
        durations[state->attack_animation_step] >= 96) {
        return;
    }
    state->attack_animation_ticks++;
    if (state->attack_animation_ticks <
        durations[state->attack_animation_step]) {
        return;
    }
    state->attack_animation_ticks = 0;
    state->attack_animation_step++;
    if (state->attack_animation_step >= count) {
        state->attack_animation_step = count - 1;
    }
}

void normal_x_presentation_sync_airborne_shooting_tick(
    normal_x_presentation_state_t *state,
    int airborne, int air_animation_is_jump,
    int ordinary_animation_step, int ordinary_animation_ticks,
    int shoot_active, int shoot_just_started,
    uint32_t simulation_tick, uint32_t simulation_vblank_count)
{
    if (!state) return;
#if !NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
    (void)simulation_tick;
    (void)simulation_vblank_count;
#endif
#if NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
    normal_x_jump_shoot_diag_last_simulation_tick = simulation_tick;
    normal_x_jump_shoot_diag_last_simulation_vblank =
        simulation_vblank_count;
#endif
    if (!shoot_active || !airborne) {
        state->airborne_attack_simulation_owned = 0;
        return;
    }

    NormalXAttackVariant wanted = air_animation_is_jump
        ? NORMAL_X_ATTACK_VARIANT_JUMP
        : NORMAL_X_ATTACK_VARIANT_FALL;

    if (state->attack_variant != wanted) {
#if NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
        normal_x_jump_shoot_diag_cursor_reset(
            shoot_just_started
                ? "accepted_shot_airborne_variant_initialization"
                : "airborne_phase_variant_transition",
            "normal_x_presentation.c:sync_airborne_shooting_tick/variant_change",
            state->attack_variant, wanted, state->attack_animation_step,
            state->attack_animation_ticks);
#endif
        int attack_step = normal_x_airborne_attack_step(
            wanted, ordinary_animation_step);
        if (attack_step < 0) {
            attack_step = 0;
        }
        state->attack_variant = wanted;
        state->attack_animation_step = attack_step;

        /* func_80038568() copies the remaining duration of the ordinary
         * airborne step into the selected shooting step.  Convert that
         * remaining duration into the local elapsed-ticks representation. */
        int ordinary_duration = normal_x_airborne_ordinary_duration(
            wanted, ordinary_animation_step);
        int remaining = ordinary_duration - ordinary_animation_ticks;
        if (remaining < 1) remaining = 1;
        const int *frames;
        const int *durations;
        int count;
        normal_x_presentation_attack_variant_sequence(
            wanted, &frames, &durations, &count);
        (void)frames;
        if (!durations || attack_step >= count) {
            state->attack_animation_step = 0;
            state->attack_animation_ticks = 0;
        } else {
            int attack_duration = durations[attack_step];
            state->attack_animation_ticks = attack_duration - remaining;
            if (state->attack_animation_ticks < 0) {
                state->attack_animation_ticks = 0;
            } else if (state->attack_animation_ticks >= attack_duration) {
                state->attack_animation_ticks = attack_duration - 1;
            }
        }
        state->last_attack_vblank_count = 0;
    } else if (!shoot_just_started) {
        normal_x_presentation_advance_airborne_attack(state);
#if NORMAL_X_JUMP_SHOOT_RUNTIME_DIAGNOSTICS
    } else {
        debugf("JUMP_SHOOT_TRACE event=repeated_shot_cursor_preserved "
               "source=normal_x_presentation.c:sync_airborne_shooting_tick "
               "simulation_tick=%u simulation_vblank=%u variant=%d step=%d "
               "ticks=%d\n",
               (unsigned)simulation_tick, (unsigned)simulation_vblank_count,
               (int)state->attack_variant, state->attack_animation_step,
               state->attack_animation_ticks);
#endif
    }

    /* A repeated shot on the same 0x7A/0x7B variant leaves the cursor alone,
     * matching the PS1 `unk17 == attack_frame` early return. */
    state->airborne_attack_simulation_owned = 1;
}

void normal_x_presentation_advance_walking(
    normal_x_presentation_state_t *state, int walk_shoot_active,
    const int *walk_frame_sequence, const int *walk_frame_durations,
    uint32_t vblank_count)
{
    if (!state || !walk_frame_sequence || !walk_frame_durations) return;
    if (state->walking_state && !walk_shoot_active) {
        if (state->entering_walking_state) {
            state->last_walk_vblank_count = vblank_count;
        } else {
            uint32_t elapsed_vblanks =
                vblank_count - state->last_walk_vblank_count;
            if (elapsed_vblanks > 0) {
                state->last_walk_vblank_count = vblank_count;
                while (elapsed_vblanks-- > 0) {
                    state->walk_animation_ticks++;
                    if (state->walk_animation_ticks >=
                        walk_frame_durations[state->walk_animation_step]) {
                        state->walk_animation_ticks = 0;
                        if (state->walk_animation_step <
                            NORMAL_X_PRESENTATION_WALK_START_STEP_COUNT) {
                            state->walk_animation_step++;
                        } else {
                            state->walk_animation_step =
                                NORMAL_X_PRESENTATION_WALK_START_STEP_COUNT +
                                ((state->walk_animation_step -
                                  NORMAL_X_PRESENTATION_WALK_START_STEP_COUNT +
                                  1) % NORMAL_X_PRESENTATION_WALK_LOOP_STEP_COUNT);
                        }
                        state->walk_frame_index =
                            walk_frame_sequence[state->walk_animation_step];
                    }
                }
            }
        }
    } else if (!walk_shoot_active) {
        state->last_walk_vblank_count = vblank_count;
    }
}
