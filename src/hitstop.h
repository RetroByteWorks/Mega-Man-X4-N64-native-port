#ifndef MMX4_HITSTOP_H
#define MMX4_HITSTOP_H

#include <stdbool.h>
#include <stdint.h>

#define HITSTOP_FROZEN_TICKS 5u

/* This state belongs to the fixed-tick orchestration boundary.  It is not
 * consulted by individual actors and is the sole hitstop timer. */
typedef struct {
    bool pending_request;
    uint8_t countdown;
} hitstop_state_t;

void hitstop_init(hitstop_state_t *state);
void hitstop_request(hitstop_state_t *state);

/* Advance one owed simulation tick.  Return true when gameplay-owned systems
 * must be skipped for this tick. */
bool hitstop_begin_tick(hitstop_state_t *state);

bool hitstop_is_active(const hitstop_state_t *state);
uint8_t hitstop_countdown(const hitstop_state_t *state);

#endif
