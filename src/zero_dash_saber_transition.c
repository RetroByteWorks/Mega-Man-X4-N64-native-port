#include "zero_dash_saber_transition.h"

void zero_dash_saber_clear_presentation(
    zero_dash_saber_state_t *state, uint32_t vblank_count)
{
    if (!state) {
        return;
    }

    *state->zero_dash_animation_id = 0;
    *state->zero_dash_animation_step = 0;
    *state->zero_dash_animation_ticks = 0;
    *state->zero_dash_animation_just_started = 0;
    *state->last_zero_dash_vblank_count = vblank_count;
}

void zero_dash_saber_cancel_ground_dash(
    zero_dash_saber_state_t *state, uint32_t vblank_count)
{
    if (!state) {
        return;
    }

    *state->zero_saber_active = 1;
    *state->zero_saber_airborne = 0;
    *state->ground_dash_active = 0;
    *state->ground_dash_started_with_direction = 0;
    *state->ground_dash_velocity_fp = 0;
    *state->ground_dash_ticks = 0;
    *state->dash_animation_state = DASH_ANIMATION_NONE;
    *state->dash_animation_step = 0;
    *state->dash_animation_ticks = 0;
    *state->dash_animation_just_started = 0;
    *state->last_dash_vblank_count = vblank_count;
    *state->ground_dash_dpad_activation_vblank_count = UINT32_MAX;

    zero_dash_saber_clear_presentation(state, vblank_count);
}
