#include "zero_saber.h"

const int zero_saber_animation_ids[ZERO_SABER_ANIMATION_COUNT] = {
    0x58, 0x59, 0x5A, 0x5B, 0x5C,
};

const int zero_saber_player_step_counts[ZERO_SABER_ANIMATION_COUNT] = {
    18, 17, 19, 10, 10,
};

const int zero_saber_weapon_animation_ids[ZERO_SABER_ANIMATION_COUNT] = {
    0x70, 0x71, 0x72, 0x73, 0x74,
};

const int zero_saber_weapon_step_counts[ZERO_SABER_ANIMATION_COUNT] = {
    10, 12, 13, 9, 9,
};

/* PL01 D_8011A898, D_8011A8E0, and D_8011A924. */
static const int zero_saber_58_durations[18] = {
    1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 4, 2, 2, 2, 4, 6, 4, 96,
};
static const uint8_t zero_saber_58_events[18] = {
    0, 0, 0x80, 0, 0, 0, 0, 0x20, 0x20, 0x20, 0x20, 0,
    0x40, 0x40, 0x40, 0x40, 0x40, 0x40,
};
static const int zero_saber_59_durations[17] = {
    2, 1, 2, 2, 1, 2, 2, 2, 2, 3, 4, 2, 2, 4, 6, 4, 96,
};
static const uint8_t zero_saber_59_events[17] = {
    0, 0, 0, 0, 0, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0,
    0x40, 0x40, 0x40, 0x40, 0x40,
};
static const int zero_saber_5a_durations[19] = {
    1, 1, 1, 1, 2, 1, 1, 1, 2, 2, 3, 4, 6, 4, 2, 4, 6, 4, 96,
};
static const uint8_t zero_saber_5a_events[19] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x40, 0x40, 0x40,
    0x40, 0x40, 0x40,
};
static const int zero_saber_5b_durations[10] = {
    1, 1, 1, 1, 1, 1, 1, 2, 4, 96,
};
static const uint8_t zero_saber_5b_events[10] = {
    0x80, 1, 2, 3, 4, 5, 6, 7, 72, 73,
};
static const int zero_saber_5c_durations[10] = {
    1, 1, 1, 1, 1, 1, 1, 2, 4, 96,
};
static const uint8_t zero_saber_5c_events[10] = {
    0x80, 1, 2, 3, 4, 5, 6, 7, 72, 73,
};

static const int zero_saber_weapon_70_durations[10] = {
    1, 1, 1, 1, 2, 2, 2, 3, 4, 96,
};
static const int zero_saber_weapon_71_durations[12] = {
    2, 1, 2, 2, 1, 2, 2, 2, 2, 3, 4, 96,
};
static const int zero_saber_weapon_72_durations[13] = {
    1, 1, 1, 1, 2, 1, 1, 1, 2, 2, 3, 4, 96,
};
static const int zero_saber_weapon_73_durations[9] = {
    1, 1, 1, 1, 1, 1, 1, 2, 96,
};
static const int zero_saber_weapon_74_durations[9] = {
    1, 1, 1, 1, 1, 1, 1, 2, 96,
};

void zero_saber_player_timing(int animation_index, const int **durations,
                              const uint8_t **events, int *count)
{
    switch (animation_index) {
    case 0:
        *durations = zero_saber_58_durations;
        *events = zero_saber_58_events;
        *count = 18;
        break;
    case 1:
        *durations = zero_saber_59_durations;
        *events = zero_saber_59_events;
        *count = 17;
        break;
    case 2:
        *durations = zero_saber_5a_durations;
        *events = zero_saber_5a_events;
        *count = 19;
        break;
    case 3:
        *durations = zero_saber_5b_durations;
        *events = zero_saber_5b_events;
        *count = 10;
        break;
    default:
        *durations = zero_saber_5c_durations;
        *events = zero_saber_5c_events;
        *count = 10;
        break;
    }
}

void zero_saber_weapon_timing(int animation_index, const int **durations,
                              int *count)
{
    switch (animation_index) {
    case 0:
        *durations = zero_saber_weapon_70_durations;
        *count = 10;
        break;
    case 1:
        *durations = zero_saber_weapon_71_durations;
        *count = 12;
        break;
    case 2:
        *durations = zero_saber_weapon_72_durations;
        *count = 13;
        break;
    case 3:
        *durations = zero_saber_weapon_73_durations;
        *count = 9;
        break;
    default:
        *durations = zero_saber_weapon_74_durations;
        *count = 9;
        break;
    }
}

void zero_saber_state_init(zero_saber_state_t *state,
                           uint32_t initial_vblank_count)
{
    *state = (zero_saber_state_t){
        .active = 0,
        .airborne = 0,
        .animation_index = 0,
        .step = 0,
        .ticks = 0,
        .just_started = 0,
        .last_vblank_count = initial_vblank_count,
        .weapon_active = 0,
        .weapon_animation_index = 0,
        .weapon_step = 0,
        .weapon_ticks = 0,
        .weapon_just_started = 0,
        .last_weapon_vblank_count = initial_vblank_count,
        .slash_instance = 0,
    };
}

void zero_saber_begin_grounded(zero_saber_state_t *state,
                               uint32_t vblank_count)
{
    zero_saber_next_slash_instance(state);
    state->active = 1;
    state->airborne = 0;
    state->animation_index = 0;
    state->step = 0;
    state->ticks = 0;
    state->just_started = 1;
    state->last_vblank_count = vblank_count;
}

void zero_saber_begin_airborne(zero_saber_state_t *state,
                               uint32_t vblank_count)
{
    zero_saber_next_slash_instance(state);
    state->active = 1;
    state->airborne = 1;
    state->animation_index = 3;
    state->step = 0;
    state->ticks = 0;
    state->just_started = 1;
    state->last_vblank_count = vblank_count;
}

void zero_saber_cancel_grounded(zero_saber_state_t *state)
{
    state->active = 0;
    state->airborne = 0;
    state->weapon_active = 0;
}

static void zero_saber_activate_weapon_at(zero_saber_state_t *state,
                                          int animation_index, int step,
                                          int initial_duration)
{
    const int *durations;
    int count;

    zero_saber_weapon_timing(animation_index, &durations, &count);
    (void)durations;
    if (step < 0) {
        step = 0;
    } else if (step >= count) {
        step = count - 1;
    }
    if (initial_duration < 1) {
        initial_duration = 1;
    }
    state->weapon_active = 1;
    state->weapon_animation_index = animation_index;
    state->weapon_step = step;
    /* PS1 initializes the weapon frame duration from the selected player
     * landing frame.  The cursor's first presentation is reserved by
     * weapon_just_started, so seed the counter one tick before that duration
     * expires. */
    state->weapon_ticks = initial_duration - 1;
    state->weapon_just_started = 1;
}

void zero_saber_activate_weapon(zero_saber_state_t *state,
                                int animation_index)
{
    zero_saber_activate_weapon_at(state, animation_index, 0, 1);
}

void zero_saber_begin_landing(zero_saber_state_t *state)
{
    const int *fall_durations;
    const uint8_t *fall_events;
    const int *landing_durations;
    const uint8_t *landing_events;
    int fall_event_count;
    int landing_event_count;
    uint8_t landing_event;
    int landing_step;

    zero_saber_player_timing(3, &fall_durations, &fall_events,
                             &fall_event_count);
    (void)fall_durations;
    landing_event = fall_events[state->step < fall_event_count
                                    ? state->step : fall_event_count - 1];
    landing_step = landing_event & 0x1F;
    state->airborne = 0;
    state->animation_index = 4;
    zero_saber_player_timing(4, &landing_durations, &landing_events,
                             &landing_event_count);
    (void)landing_events;
    if (landing_step >= landing_event_count) {
        landing_step = landing_event_count - 1;
    }
    if (landing_step >= zero_saber_weapon_step_counts[4]) {
        /* An active 0x5B Saber reaches only steps 0..8 before the terminal
         * step deactivates it.  Keep malformed/direct callers in bounds. */
        landing_step = zero_saber_weapon_step_counts[4] - 1;
    }
    state->step = landing_step;
    zero_saber_activate_weapon_at(state, 4, landing_step,
                                  landing_durations[landing_step]);
    zero_saber_next_slash_instance(state);
}

void zero_saber_next_slash_instance(zero_saber_state_t *state)
{
    state->slash_instance++;
}

zero_saber_cursor_result_t zero_saber_advance_cursors(
    zero_saber_state_t *state, uint32_t vblank_count, int pressed_b,
    int moving, int dash_animation)
{
    zero_saber_cursor_result_t result = { 0 };

    if (!state->active) {
        return result;
    }

    const int *durations;
    const uint8_t *events;
    int sequence_count;
    if (state->just_started) {
        state->last_vblank_count = vblank_count;
        state->just_started = 0;
    } else {
        uint32_t elapsed_vblanks = vblank_count - state->last_vblank_count;
        state->last_vblank_count = vblank_count;
        zero_saber_player_timing(state->animation_index, &durations,
                                 &events, &sequence_count);
        while (elapsed_vblanks-- > 0 && state->active) {
            state->ticks++;
            if (state->ticks >= durations[state->step]) {
                state->ticks = 0;
                state->step++;
                if (state->step >= sequence_count - 1) {
                    state->active = 0;
                    state->airborne = 0;
                    state->weapon_active = 0;
                    result.completed = 1;
                    result.recovery_animation_id =
                        moving && !dash_animation ? 0x07 : 0;
                    result.recovery_animation_step = 0;
                    result.recovery_animation_ticks = 0;
                    result.recovery_idle_step = 0;
                    result.recovery_idle_ticks = 0;
                    result.recovery_last_idle_vblank_count = vblank_count;
                    result.recovery_sets_walk_frame =
                        result.recovery_animation_id == 0x07;
                    break;
                }
            }
        }
    }

    if (state->active) {
        zero_saber_player_timing(state->animation_index, &durations,
                                 &events, &sequence_count);
        if ((events[state->step] & 0x80) && !state->weapon_active) {
            zero_saber_activate_weapon(state, state->animation_index);
            state->last_weapon_vblank_count = vblank_count;
        }
        if (pressed_b && (events[state->step] & 0x20) &&
            state->animation_index < 2) {
            zero_saber_next_slash_instance(state);
            state->animation_index++;
            state->step = 0;
            state->ticks = 0;
            state->just_started = 1;
            state->last_vblank_count = vblank_count;
            zero_saber_activate_weapon(state, state->animation_index);
            state->last_weapon_vblank_count = vblank_count;
        }
    }

    if (state->weapon_active) {
        const int *weapon_durations;
        int weapon_count;
        if (state->weapon_just_started) {
            state->last_weapon_vblank_count = vblank_count;
            state->weapon_just_started = 0;
        } else {
            uint32_t elapsed_vblanks =
                vblank_count - state->last_weapon_vblank_count;
            state->last_weapon_vblank_count = vblank_count;
            zero_saber_weapon_timing(state->weapon_animation_index,
                                     &weapon_durations, &weapon_count);
            while (elapsed_vblanks-- > 0 && state->weapon_active) {
                state->weapon_ticks++;
                if (state->weapon_ticks >=
                    weapon_durations[state->weapon_step]) {
                    state->weapon_ticks = 0;
                    state->weapon_step++;
                    if (state->weapon_step >= weapon_count - 1) {
                        state->weapon_active = 0;
                    }
                }
            }
        }
    }
    return result;
}

zero_saber_cursor_result_t zero_saber_advance_simulation_tick(
    zero_saber_state_t *state, int pressed_b, int moving, int dash_animation)
{
    if (!state || !state->active) {
        return (zero_saber_cursor_result_t){ 0 };
    }

    /* Keep the existing cursor implementation authoritative, but provide a
     * simulation-owned clock boundary.  Each executed player tick consumes
     * exactly one Saber timeline tick; presentation cadence never enters this
     * path.  just_started still reserves the initial tick exactly as before. */
    return zero_saber_advance_cursors(
        state, state->last_vblank_count + 1u, pressed_b, moving,
        dash_animation);
}

int zero_saber_weapon_is_active(const zero_saber_state_t *state)
{
    return state->weapon_active;
}

int zero_saber_attack_weapon_animation_index(const zero_saber_state_t *state)
{
    return state->weapon_animation_index;
}

int zero_saber_attack_weapon_step(const zero_saber_state_t *state)
{
    return state->weapon_step;
}

uint32_t zero_saber_attack_slash_instance(const zero_saber_state_t *state)
{
    return state->slash_instance;
}
