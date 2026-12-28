#include <stddef.h>

#include "player_low_health_idle.h"

#include "player_health.h"

static const uint16_t x_frame_ids[] = {
    122, 120, 124, 123, 121, 125,
};
static const uint16_t x_sequence[] = {
    122, 120, 122, 124, 122, 120, 122, 124,
    123, 121, 123, 125, 123, 121, 123, 125,
};
static const uint8_t x_durations[] = {
    12, 14, 12, 14, 12, 14, 12, 14,
    12, 14, 12, 14, 12, 14, 12, 14,
};

static const uint16_t zero_frame_ids[] = {
    149, 150, 151, 152, 153, 154,
};
static const uint16_t zero_sequence[] = {
    149, 151, 150, 152, 153, 149, 151, 150, 152, 154,
};
static const uint8_t zero_durations[] = {
    12, 14, 12, 6, 8, 12, 14, 12, 6, 8,
};

static const player_low_health_idle_profile_t x_profile = {
    x_sequence, x_durations, 16, -15, x_frame_ids, 6,
};
static const player_low_health_idle_profile_t zero_profile = {
    zero_sequence, zero_durations, 10, -9, zero_frame_ids, 6,
};

const player_low_health_idle_profile_t *player_low_health_idle_profile(
    uint8_t character_id)
{
    if (character_id == PLAYER_HEALTH_CHARACTER_ZERO) {
        return &zero_profile;
    }
    if (character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X ||
        character_id == PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR) {
        return &x_profile;
    }
    return NULL;
}

int player_low_health_idle_frame_bank_index(uint8_t character_id,
                                            uint16_t frame_id)
{
    const player_low_health_idle_profile_t *profile =
        player_low_health_idle_profile(character_id);
    if (!profile) {
        return -1;
    }
    for (uint8_t index = 0; index < profile->unique_frame_count; index++) {
        if (profile->unique_frame_ids[index] == frame_id) {
            return index;
        }
    }
    return -1;
}

void player_low_health_idle_cursor_reset(
    player_low_health_idle_cursor_t *cursor)
{
    if (cursor) {
        cursor->step = 0;
        cursor->ticks = 0;
        cursor->active = true;
    }
}

void player_low_health_idle_cursor_advance(
    player_low_health_idle_cursor_t *cursor,
    const player_low_health_idle_profile_t *profile)
{
    int next_step;

    if (!cursor || !profile || profile->step_count == 0 || !cursor->active) {
        return;
    }
    cursor->ticks++;
    if (cursor->ticks < profile->durations[cursor->step]) {
        return;
    }
    cursor->ticks = 0;
    next_step = cursor->step + 1u >= profile->step_count
        ? (int)cursor->step + profile->loop_relative_step
        : (int)cursor->step + 1;
    if (next_step < 0 || next_step >= profile->step_count) {
        next_step = 0;
    }
    cursor->step = (uint8_t)next_step;
}

uint16_t player_low_health_idle_cursor_frame(
    const player_low_health_idle_cursor_t *cursor,
    const player_low_health_idle_profile_t *profile)
{
    if (!cursor || !profile || cursor->step >= profile->step_count) {
        return 0;
    }
    return profile->frame_ids[cursor->step];
}

bool player_low_health_idle_origin(uint8_t character_id, uint16_t frame_id,
                                   int *origin_x_out, int *origin_y_out)
{
    int origin_x = 0;
    int origin_y = 0;

    if (character_id == PLAYER_HEALTH_CHARACTER_ZERO) {
        if (player_low_health_idle_frame_bank_index(character_id, frame_id) < 0) {
            return false;
        }
        /* The approved low-idle raster is 56x48. Convert its PS1
         * descriptor-top-left origin to the N64 normal-idle 64x64 canvas
         * anchor; do not reuse the descriptor's y origin as a ground pivot. */
        origin_x = 28;
        origin_y = 48;
    } else if (character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X ||
               character_id == PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR) {
        if (frame_id != 120 && frame_id != 121 && frame_id != 122 &&
            frame_id != 123 && frame_id != 124 && frame_id != 125) {
            return false;
        }
        /* PS1 descriptor origins are top-left canvas coordinates. The N64
         * player anchor is the character center/ground point, so low-idle
         * origins are character-specific and use the native raster bottom. */
        origin_x = character_id == PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR
            ? 19 : 24;
        if (character_id == PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR) {
            origin_y = frame_id == 120 || frame_id == 121 ? 45
                      : frame_id == 122 || frame_id == 123 ? 47 : 48;
        } else {
            origin_y = 48;
        }
    } else {
        return false;
    }
    if (origin_x_out) {
        *origin_x_out = origin_x;
    }
    if (origin_y_out) {
        *origin_y_out = origin_y;
    }
    return true;
}

int player_low_health_idle_mirrored_origin_x(uint8_t character_id,
                                             uint16_t frame_id, int width,
                                             bool flip_x)
{
    int origin_x;

    if (!player_low_health_idle_origin(character_id, frame_id, &origin_x,
                                       NULL)) {
        return 0;
    }
    return flip_x ? width - origin_x : origin_x;
}
