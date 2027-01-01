#ifndef MMX4_PLAYER_SIMULATION_SCHEDULER_H
#define MMX4_PLAYER_SIMULATION_SCHEDULER_H

#include <stdint.h>

#include <joypad.h>

#define PLAYER_SIM_MAX_CATCH_UP_TICKS 4u
#define PLAYER_SIM_B_EVENT_QUEUE_CAPACITY 8u

typedef enum {
    PLAYER_SIM_B_EVENT_NONE = 0,
    PLAYER_SIM_B_EVENT_PRESS,
    PLAYER_SIM_B_EVENT_RELEASE,
    PLAYER_SIM_B_EVENT_HELD_STATE,
} player_simulation_b_event_kind_t;

typedef struct {
    player_simulation_b_event_kind_t kind;
    uint8_t held;
    uint8_t event_count;
    uint8_t events[PLAYER_SIM_B_EVENT_QUEUE_CAPACITY];
} player_simulation_b_input_t;

typedef struct {
    uint32_t tick;
    player_simulation_b_event_kind_t kind;
    uint8_t held;
} player_simulation_b_event_t;

typedef struct {
    joypad_buttons_t pending_pressed;
    joypad_buttons_t pending_released;
    uint32_t last_vblank;
    uint32_t tick_debt;
    uint32_t simulation_tick_serial;
    uint8_t b_simulation_held;
    uint8_t b_sampled_held;
    uint8_t b_event_head;
    uint8_t b_event_count;
    uint8_t b_event_recovery_pending;
    uint32_t b_event_overflow_count;
    player_simulation_b_event_t b_events[PLAYER_SIM_B_EVENT_QUEUE_CAPACITY];
} player_simulation_scheduler_t;

void player_simulation_scheduler_init(player_simulation_scheduler_t *scheduler,
                                      uint32_t vblank_count);

/* Safe only between fixed-tick batches. */
void player_simulation_scheduler_reset_at_batch_boundary(
    player_simulation_scheduler_t *scheduler, uint32_t vblank_count);

void player_simulation_scheduler_capture(
    player_simulation_scheduler_t *scheduler,
    joypad_buttons_t pressed, joypad_buttons_t released);

/* Capture the same generic edges as above and retain the sampled B state for
 * the fixed-tick B-event contract.  Call after update() so the event is
 * assigned after any already-owed catch-up ticks.  Existing callers may
 * continue using the three-argument wrapper when they do not have a held-B
 * snapshot. */
void player_simulation_scheduler_capture_with_held_b(
    player_simulation_scheduler_t *scheduler,
    joypad_buttons_t pressed, joypad_buttons_t released, int held_b);

uint32_t player_simulation_scheduler_update(
    player_simulation_scheduler_t *scheduler, uint32_t vblank_count);

joypad_buttons_t player_simulation_scheduler_pressed_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index);

joypad_buttons_t player_simulation_scheduler_released_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index);

player_simulation_b_input_t player_simulation_scheduler_b_input_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index);

uint32_t player_simulation_scheduler_b_event_overflow_count(
    const player_simulation_scheduler_t *scheduler);

void player_simulation_scheduler_consume(
    player_simulation_scheduler_t *scheduler, uint32_t simulation_ticks);

#endif
