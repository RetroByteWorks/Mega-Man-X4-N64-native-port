#ifndef MMX4_PLAYER_SIMULATION_SCHEDULER_H
#define MMX4_PLAYER_SIMULATION_SCHEDULER_H

#include <stdint.h>

#include <joypad.h>

#define PLAYER_SIM_MAX_CATCH_UP_TICKS 4u

typedef struct {
    joypad_buttons_t pending_pressed;
    joypad_buttons_t pending_released;
    uint32_t last_vblank;
    uint32_t tick_debt;
} player_simulation_scheduler_t;

void player_simulation_scheduler_init(player_simulation_scheduler_t *scheduler,
                                      uint32_t vblank_count);

void player_simulation_scheduler_capture(
    player_simulation_scheduler_t *scheduler,
    joypad_buttons_t pressed, joypad_buttons_t released);

uint32_t player_simulation_scheduler_update(
    player_simulation_scheduler_t *scheduler, uint32_t vblank_count);

joypad_buttons_t player_simulation_scheduler_pressed_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index);

joypad_buttons_t player_simulation_scheduler_released_for_tick(
    const player_simulation_scheduler_t *scheduler, uint32_t tick_index);

void player_simulation_scheduler_consume(
    player_simulation_scheduler_t *scheduler, uint32_t simulation_ticks);

#endif
