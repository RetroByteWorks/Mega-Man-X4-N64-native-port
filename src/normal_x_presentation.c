#include "normal_x_presentation.h"

#include <stddef.h>

static const int normal_x_attack_jump_frames[] = { 34, 36, 38, 40 };
static const int normal_x_attack_jump_durations[] = { 2, 4, 6, 96 };
static const int normal_x_attack_fall_frames[] = { 42, 44, 46, 48 };
static const int normal_x_attack_fall_durations[] = { 4, 4, 4, 96 };
static const int normal_x_attack_land_frames[] = { 50, 52, 54, 54 };
static const int normal_x_attack_land_durations[] = { 3, 3, 2, 96 };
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
        state->attack_variant = wanted;
        if (wanted != NORMAL_X_ATTACK_VARIANT_DASH &&
            wanted != NORMAL_X_ATTACK_VARIANT_DASH_END) {
            state->attack_animation_step = 0;
            state->attack_animation_ticks = 0;
            state->last_attack_vblank_count = vblank_count;
        }
    } else if (state->attack_variant != NORMAL_X_ATTACK_VARIANT_NONE &&
               state->attack_variant != NORMAL_X_ATTACK_VARIANT_DASH &&
               state->attack_variant != NORMAL_X_ATTACK_VARIANT_DASH_END) {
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
