#include "player_simulation_scheduler.h"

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

void player_simulation_scheduler_capture(
    player_simulation_scheduler_t *scheduler,
    joypad_buttons_t pressed, joypad_buttons_t released)
{
    if (!scheduler) {
        return;
    }
    scheduler->pending_pressed.raw |= pressed.raw;
    scheduler->pending_released.raw |= released.raw;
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

void player_simulation_scheduler_consume(
    player_simulation_scheduler_t *scheduler, uint32_t simulation_ticks)
{
    if (!scheduler || simulation_ticks == 0) {
        return;
    }
    scheduler->tick_debt -= simulation_ticks;
    scheduler->pending_pressed.raw = 0;
    scheduler->pending_released.raw = 0;
}
