#include "player_simulation_scheduler.h"

#include <stdbool.h>

static uint32_t b_event_assignment_tick(
    const player_simulation_scheduler_t *scheduler)
{
    /* All samples captured before the next simulation advance belong to the
     * same first not-yet-consumed tick.  The event order is retained in the
     * FIFO instead of being stretched across artificial ticks. */
    return scheduler->simulation_tick_serial + scheduler->tick_debt;
}

static bool queue_b_event(player_simulation_scheduler_t *scheduler,
                          player_simulation_b_event_kind_t kind,
                          uint8_t held)
{
    if (scheduler->b_event_count >= PLAYER_SIM_B_EVENT_QUEUE_CAPACITY) {
        /* The newest event is rejected.  The caller must resynchronize from
         * the latest sampled held state rather than reconstruct this edge. */
        scheduler->b_event_overflow_count++;
        return false;
    }

    uint8_t tail = (uint8_t)((scheduler->b_event_head +
                              scheduler->b_event_count) %
                             PLAYER_SIM_B_EVENT_QUEUE_CAPACITY);
    scheduler->b_events[tail] = (player_simulation_b_event_t){
        .tick = b_event_assignment_tick(scheduler),
        .kind = kind,
        .held = held,
    };
    scheduler->b_event_count++;
    return true;
}

static void clear_b_events(player_simulation_scheduler_t *scheduler)
{
    scheduler->b_event_head = 0;
    scheduler->b_event_count = 0;
}

static void resynchronize_b_state(player_simulation_scheduler_t *scheduler,
                                  uint8_t held)
{
    /* Accepted events preceding the overflow are stale as a batch: retaining
     * them could undo the authoritative sampled state after recovery. */
    clear_b_events(scheduler);
    (void)queue_b_event(scheduler, PLAYER_SIM_B_EVENT_HELD_STATE, held);
    scheduler->b_event_recovery_pending = 1;
}

void player_simulation_scheduler_init(player_simulation_scheduler_t *scheduler,
                                      uint32_t vblank_count)
{
    if (!scheduler) {
        return;
    }
    *scheduler = (player_simulation_scheduler_t){
        .last_vblank = vblank_count,
    };
}

void player_simulation_scheduler_reset_at_batch_boundary(
    player_simulation_scheduler_t *scheduler, uint32_t vblank_count)
{
    player_simulation_scheduler_init(scheduler, vblank_count);
}

void player_simulation_scheduler_capture(
    player_simulation_scheduler_t *scheduler,
    joypad_buttons_t pressed, joypad_buttons_t released)
{
    int held_b = scheduler && scheduler->b_sampled_held;
    if (pressed.b) {
        held_b = 1;
    } else if (released.b) {
        held_b = 0;
    }
    player_simulation_scheduler_capture_with_held_b(
        scheduler, pressed, released, held_b);
}

void player_simulation_scheduler_capture_with_held_b(
    player_simulation_scheduler_t *scheduler,
    joypad_buttons_t pressed, joypad_buttons_t released, int held_b)
{
    if (!scheduler) {
        return;
    }
    scheduler->pending_pressed.raw |= pressed.raw;
    scheduler->pending_released.raw |= released.raw;

    uint8_t sampled_held = held_b != 0;
    if (scheduler->b_event_recovery_pending) {
        /* Do not let the remainder of the overrun burst reintroduce stale
         * edges after the authoritative sampled-state recovery record. */
        clear_b_events(scheduler);
        (void)queue_b_event(scheduler, PLAYER_SIM_B_EVENT_HELD_STATE,
                            sampled_held);
        scheduler->b_sampled_held = sampled_held;
        return;
    }
    bool overflowed = false;
    if (pressed.b && !queue_b_event(scheduler,
                                    PLAYER_SIM_B_EVENT_PRESS, 1)) {
        overflowed = true;
    }
    if (released.b && !queue_b_event(scheduler,
                                     PLAYER_SIM_B_EVENT_RELEASE, 0)) {
        overflowed = true;
    }
    if (!pressed.b && !released.b &&
        sampled_held != scheduler->b_sampled_held) {
        if (!queue_b_event(scheduler, PLAYER_SIM_B_EVENT_HELD_STATE,
                           sampled_held)) {
            overflowed = true;
        }
    }
    if (overflowed) {
        resynchronize_b_state(scheduler, sampled_held);
    }
    scheduler->b_sampled_held = sampled_held;
}

uint32_t player_simulation_scheduler_update(
    player_simulation_scheduler_t *scheduler, uint32_t vblank_count)
{
    if (!scheduler) {
        return 0;
    }

    uint32_t elapsed = vblank_count - scheduler->last_vblank;
    scheduler->last_vblank = vblank_count;
    if (elapsed > PLAYER_SIM_MAX_CATCH_UP_TICKS - scheduler->tick_debt) {
        scheduler->tick_debt = PLAYER_SIM_MAX_CATCH_UP_TICKS;
    } else {
        scheduler->tick_debt += elapsed;
    }
    return scheduler->tick_debt;
}

joypad_buttons_t player_simulation_scheduler_pressed_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index)
{
    if (!scheduler || tick_index != 0) {
        return (joypad_buttons_t){ 0 };
    }
    return scheduler->pending_pressed;
}

joypad_buttons_t player_simulation_scheduler_released_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index)
{
    if (!scheduler || tick_index != 0) {
        return (joypad_buttons_t){ 0 };
    }
    return scheduler->pending_released;
}

player_simulation_b_input_t player_simulation_scheduler_b_input_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index)
{
    player_simulation_b_input_t input = {
        .kind = PLAYER_SIM_B_EVENT_NONE,
        .held = scheduler ? scheduler->b_simulation_held : 0,
        .event_count = 0,
    };
    if (!scheduler || tick_index >= scheduler->tick_debt) {
        return input;
    }

    uint32_t target_tick = scheduler->simulation_tick_serial + tick_index;
    for (uint8_t i = 0; i < scheduler->b_event_count; i++) {
        uint8_t index = (uint8_t)((scheduler->b_event_head + i) %
                                  PLAYER_SIM_B_EVENT_QUEUE_CAPACITY);
        const player_simulation_b_event_t *event =
            &scheduler->b_events[index];
        if (event->tick > target_tick) {
            break;
        }
        input.held = event->held;
        if (event->tick == target_tick) {
            if (input.event_count == 0) {
                input.kind = event->kind;
            }
            if (input.event_count < PLAYER_SIM_B_EVENT_QUEUE_CAPACITY) {
                input.events[input.event_count++] = (uint8_t)event->kind;
            }
        }
    }
    return input;
}

uint32_t player_simulation_scheduler_b_event_overflow_count(
    const player_simulation_scheduler_t *scheduler)
{
    return scheduler ? scheduler->b_event_overflow_count : 0;
}

void player_simulation_scheduler_consume(
    player_simulation_scheduler_t *scheduler, uint32_t simulation_ticks)
{
    if (!scheduler || simulation_ticks == 0) {
        return;
    }
    scheduler->tick_debt -= simulation_ticks;
    uint32_t consumed_end = scheduler->simulation_tick_serial +
                            simulation_ticks;
    while (scheduler->b_event_count != 0 &&
           scheduler->b_events[scheduler->b_event_head].tick < consumed_end) {
        scheduler->b_simulation_held =
            scheduler->b_events[scheduler->b_event_head].held;
        scheduler->b_event_head = (uint8_t)((scheduler->b_event_head + 1u) %
                                            PLAYER_SIM_B_EVENT_QUEUE_CAPACITY);
        scheduler->b_event_count--;
    }
    scheduler->simulation_tick_serial = consumed_end;
    if (scheduler->b_event_recovery_pending && scheduler->b_event_count == 0)
        scheduler->b_event_recovery_pending = 0;
    scheduler->pending_pressed.raw = 0;
    scheduler->pending_released.raw = 0;
}
