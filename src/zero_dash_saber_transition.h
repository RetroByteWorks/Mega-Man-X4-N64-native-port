#ifndef MMX4_ZERO_DASH_SABER_TRANSITION_H
#define MMX4_ZERO_DASH_SABER_TRANSITION_H

#include <stdint.h>

#include "player_simulation.h"

typedef struct {
    int *zero_saber_active;
    int *zero_saber_airborne;
    int *ground_dash_active;
    int *ground_dash_started_with_direction;
    int *ground_dash_velocity_fp;
    int *ground_dash_ticks;
    DashAnimationState *dash_animation_state;
    int *dash_animation_step;
    int *dash_animation_ticks;
    int *dash_animation_just_started;
    uint32_t *last_dash_vblank_count;
    uint32_t *ground_dash_dpad_activation_vblank_count;
    int *zero_dash_animation_id;
    int *zero_dash_animation_step;
    int *zero_dash_animation_ticks;
    int *zero_dash_animation_just_started;
    uint32_t *last_zero_dash_vblank_count;
} zero_dash_saber_state_t;

/* Clear Zero's independent ground-dash presentation cursor after a forced
 * movement interruption.  The VBlank timestamp is rebased so the next
 * presentation update cannot consume elapsed time from the old dash. */
void zero_dash_saber_clear_presentation(
    zero_dash_saber_state_t *state, uint32_t vblank_count);

/* Transfer grounded dash ownership to the grounded Zero Saber state. */
void zero_dash_saber_cancel_ground_dash(
    zero_dash_saber_state_t *state, uint32_t vblank_count);

#endif
