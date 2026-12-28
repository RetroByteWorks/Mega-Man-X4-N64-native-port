#ifndef MMX4_PLAYER_DEATH_SEQUENCE_H
#define MMX4_PLAYER_DEATH_SEQUENCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLAYER_DEATH_ORB_CAPACITY 64u
#define PLAYER_DEATH_ORB_FRAME_FIRST 0x69u
#define PLAYER_DEATH_ORB_FRAME_LAST 0x71u

typedef enum {
    PLAYER_DEATH_PHASE_START = 0,
    PLAYER_DEATH_PHASE_WAIT,
    PLAYER_DEATH_PHASE_EXPLODE,
    PLAYER_DEATH_PHASE_END,
    PLAYER_DEATH_PHASE_COMPLETE,
} player_death_phase_t;

typedef struct {
    bool active;
    uint8_t direction;
    uint8_t animation;
    uint8_t animation_step;
    uint8_t animation_ticks;
    int32_t x_fp;
    int32_t y_fp;
    int32_t x_velocity_fp;
    int32_t y_velocity_fp;
} player_death_orb_t;

typedef struct {
    bool active;
    bool completed;
    bool player_visible;
    uint8_t character_id;
    uint8_t phase;
    uint8_t player_animation_step;
    uint8_t player_animation_ticks;
    uint8_t orb_pattern;
    uint16_t phase_timer;
    int16_t origin_x;
    int16_t origin_y;
    player_death_orb_t orbs[PLAYER_DEATH_ORB_CAPACITY];
    uint32_t spawned_orbs;
    uint32_t dropped_orbs;
} player_death_sequence_state_t;

typedef struct {
    uint8_t frame_id;
    uint16_t orb_index;
    int16_t world_x;
    int16_t world_y;
} player_death_orb_draw_item_t;

void player_death_sequence_init(player_death_sequence_state_t *state);
bool player_death_sequence_begin(player_death_sequence_state_t *state,
                                 uint8_t character_id, int origin_x,
                                 int origin_y);
void player_death_sequence_tick(player_death_sequence_state_t *state);

bool player_death_sequence_is_active(
    const player_death_sequence_state_t *state);
bool player_death_sequence_player_visible(
    const player_death_sequence_state_t *state);
bool player_death_sequence_completed(
    const player_death_sequence_state_t *state);
bool player_death_sequence_take_completed(
    player_death_sequence_state_t *state);
uint8_t player_death_sequence_player_frame_id(
    const player_death_sequence_state_t *state);
uint8_t player_death_sequence_phase(
    const player_death_sequence_state_t *state);
size_t player_death_sequence_build_render_list(
    const player_death_sequence_state_t *state,
    player_death_orb_draw_item_t *items, size_t capacity);

#endif
