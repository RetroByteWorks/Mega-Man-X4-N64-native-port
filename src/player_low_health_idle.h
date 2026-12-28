#ifndef MMX4_PLAYER_LOW_HEALTH_IDLE_H
#define MMX4_PLAYER_LOW_HEALTH_IDLE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const uint16_t *frame_ids;
    const uint8_t *durations;
    uint8_t step_count;
    int8_t loop_relative_step;
    const uint16_t *unique_frame_ids;
    uint8_t unique_frame_count;
} player_low_health_idle_profile_t;

typedef struct {
    uint8_t step;
    uint8_t ticks;
    bool active;
} player_low_health_idle_cursor_t;

const player_low_health_idle_profile_t *player_low_health_idle_profile(
    uint8_t character_id);
int player_low_health_idle_frame_bank_index(uint8_t character_id,
                                            uint16_t frame_id);
void player_low_health_idle_cursor_reset(
    player_low_health_idle_cursor_t *cursor);
void player_low_health_idle_cursor_advance(
    player_low_health_idle_cursor_t *cursor,
    const player_low_health_idle_profile_t *profile);
uint16_t player_low_health_idle_cursor_frame(
    const player_low_health_idle_cursor_t *cursor,
    const player_low_health_idle_profile_t *profile);
bool player_low_health_idle_origin(uint8_t character_id, uint16_t frame_id,
                                   int *origin_x_out, int *origin_y_out);
int player_low_health_idle_mirrored_origin_x(uint8_t character_id,
                                             uint16_t frame_id, int width,
                                             bool flip_x);

#endif
