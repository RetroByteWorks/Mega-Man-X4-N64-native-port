#include "hitstop.h"

void hitstop_init(hitstop_state_t *state)
{
    if (state) {
        *state = (hitstop_state_t){ 0 };
    }
}

void hitstop_request(hitstop_state_t *state)
{
    if (state) {
        state->pending_request = true;
    }
}

bool hitstop_begin_tick(hitstop_state_t *state)
{
    if (!state) {
        return false;
    }
    if (state->countdown != 0) {
        state->countdown--;
        return state->countdown != 0;
    }
    if (state->pending_request) {
        state->pending_request = false;
        state->countdown = HITSTOP_FROZEN_TICKS;
        return true;
    }
    return false;
}

bool hitstop_is_active(const hitstop_state_t *state)
{
    return state && state->countdown != 0;
}

uint8_t hitstop_countdown(const hitstop_state_t *state)
{
    return state ? state->countdown : 0;
}
