#include "player_death_sequence.h"

#include <string.h>

#include "player_damage_reaction.h"

#define DEATH_FIXED_ONE 65536
#define DEATH_WAIT_TICKS 8u
#define DEATH_ORB_PATTERN_TICKS 0x12u
#define DEATH_END_TICKS 0x14u

static const uint8_t death_orb_directions[4][8] = {
    { 0x00, 0x04, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x1C },
    { 0x02, 0x06, 0x0A, 0x0E, 0x12, 0x16, 0x1A, 0x1E },
    { 0x01, 0x05, 0x09, 0x0D, 0x11, 0x15, 0x19, 0x1D },
    { 0x03, 0x07, 0x0B, 0x0F, 0x13, 0x17, 0x1B, 0x1F },
};

static const int32_t death_x_velocity[9] = {
    0, 0x31F1, 0x61F7, 0x8E39, 0xB505,
    0xD4DB, 0xEC83, 0xFB14, 0x10000,
};
static const int32_t death_y_velocity[9] = {
    0x10000, 0xFB14, 0xEC83, 0xD4DB, 0xB505,
    0x8E39, 0x61F7, 0x31F1, 0,
};
static const uint8_t death_orb_frames[4] = { 1, 3, 2, 3 };

static bool supported_character(uint8_t character_id)
{
    return character_id == 0 || character_id == 2;
}

static void velocity_from_angle(player_death_orb_t *orb, uint8_t angle)
{
    int index;
    int x_sign;
    int y_sign;

    if (angle < 0x10) {
        y_sign = 1;
        if (angle < 8) {
            index = 8 - angle;
            x_sign = 1;
        } else {
            index = angle - 8;
            x_sign = -1;
        }
    } else {
        y_sign = -1;
        if (angle < 0x18) {
            index = 0x18 - angle;
            x_sign = -1;
        } else {
            index = angle - 0x18;
            x_sign = 1;
        }
    }
    orb->x_velocity_fp = death_x_velocity[index] * x_sign;
    orb->y_velocity_fp = death_y_velocity[index] * y_sign;
}

static void initialize_orb(player_death_sequence_state_t *state,
                           uint8_t direction)
{
    for (uint16_t index = 0; index < PLAYER_DEATH_ORB_CAPACITY; index++) {
        player_death_orb_t *orb = &state->orbs[index];
        int32_t x_velocity;
        int32_t y_velocity;

        if (orb->active) {
            continue;
        }
        *orb = (player_death_orb_t){
            .active = true,
            .direction = direction,
            .animation = (direction & 0x80) ? 7 : 6,
            .x_fp = (int32_t)state->origin_x * DEATH_FIXED_ONE,
            .y_fp = (int32_t)state->origin_y * DEATH_FIXED_ONE,
        };
        velocity_from_angle(orb, direction & 0x7F);
        x_velocity = orb->x_velocity_fp;
        y_velocity = orb->y_velocity_fp;
        if (direction & 0x80) {
            orb->x_velocity_fp = x_velocity * 8;
            orb->y_velocity_fp = y_velocity * 8;
        } else {
            orb->x_velocity_fp = x_velocity +
                (x_velocity / 2) * death_orb_frames[direction & 3];
            orb->y_velocity_fp = y_velocity +
                (y_velocity / 2) * death_orb_frames[direction & 3];
        }
        /* func_800CAE38 calls move_object during initialization before the
         * misc pool reaches death_orb_fly on the next update. */
        orb->x_fp += orb->x_velocity_fp;
        orb->y_fp -= orb->y_velocity_fp;
        state->spawned_orbs++;
        return;
    }
    state->dropped_orbs++;
}

static void spawn_pattern(player_death_sequence_state_t *state,
                          uint8_t pattern)
{
    for (uint8_t index = 0; index < 8; index++) {
        initialize_orb(state, death_orb_directions[pattern][index]);
    }
}

static void tick_orb_animation(player_death_orb_t *orb)
{
    uint8_t count = orb->animation == 6 ? 5 : 4;
    uint8_t duration = orb->animation == 6
        ? (uint8_t[]){ 2, 2, 2, 2, 2 }[orb->animation_step]
        : (uint8_t[]){ 3, 3, 3, 3 }[orb->animation_step];

    orb->animation_ticks++;
    if (orb->animation_ticks >= duration) {
        orb->animation_ticks = 0;
        if (++orb->animation_step >= count) {
            orb->animation_step = (uint8_t)(count - 1);
        }
    }
}

static void tick_orbs(player_death_sequence_state_t *state)
{
    for (uint16_t index = 0; index < PLAYER_DEATH_ORB_CAPACITY; index++) {
        player_death_orb_t *orb = &state->orbs[index];
        if (!orb->active) {
            continue;
        }
        orb->x_fp += orb->x_velocity_fp;
        orb->y_fp -= orb->y_velocity_fp;
        tick_orb_animation(orb);
    }
}

static void tick_player_animation(player_death_sequence_state_t *state)
{
    uint8_t duration = player_damage_reaction_duration_at(
        state->character_id, 1, state->player_animation_step);
    uint8_t count = player_damage_reaction_step_count(
        state->character_id, 1);
    if (duration == 0 || count == 0) {
        return;
    }
    state->player_animation_ticks++;
    if (state->player_animation_ticks >= duration) {
        int next = (int)state->player_animation_step +
            player_damage_reaction_relative_step_at(
                state->character_id, 1, state->player_animation_step);
        state->player_animation_ticks = 0;
        if (next < 0 || next >= count) {
            next = count - 1;
        }
        state->player_animation_step = (uint8_t)next;
    }
}

void player_death_sequence_init(player_death_sequence_state_t *state)
{
    if (state) {
        memset(state, 0, sizeof(*state));
    }
}

bool player_death_sequence_begin(player_death_sequence_state_t *state,
                                 uint8_t character_id, int origin_x,
                                 int origin_y)
{
    if (!state || !supported_character(character_id) || state->active ||
        state->completed) {
        return false;
    }
    player_death_sequence_init(state);
    state->active = true;
    state->player_visible = true;
    state->character_id = character_id;
    state->phase = PLAYER_DEATH_PHASE_START;
    state->phase_timer = 0;
    state->origin_x = (int16_t)origin_x;
    state->origin_y = (int16_t)origin_y;
    return true;
}

void player_death_sequence_tick(player_death_sequence_state_t *state)
{
    if (!state || (!state->active && !state->completed)) {
        return;
    }
    tick_orbs(state);
    if (!state->active) {
        return;
    }
    switch ((player_death_phase_t)state->phase) {
    case PLAYER_DEATH_PHASE_START:
        state->phase = PLAYER_DEATH_PHASE_WAIT;
        state->phase_timer = DEATH_WAIT_TICKS;
        break;
    case PLAYER_DEATH_PHASE_WAIT:
        tick_player_animation(state);
        if (--state->phase_timer == 0) {
            state->player_visible = false;
            state->phase = PLAYER_DEATH_PHASE_EXPLODE;
            state->phase_timer = 0;
            state->orb_pattern = 0;
        }
        break;
    case PLAYER_DEATH_PHASE_EXPLODE:
        if ((state->phase_timer & 3u) == 0) {
            for (uint8_t index = 0; index < 4; index++) {
                /* The source uses get_random() & 0x1F.  The deterministic
                 * N64 effect keeps the four source fast-orb directions in a
                 * fixed sequence; no gameplay RNG is consumed by effects. */
                initialize_orb(state, (uint8_t)(0x80u | (index * 8u)));
            }
        }
        if (state->orb_pattern != 3) {
            if (state->phase_timer == 0) {
                spawn_pattern(state, state->orb_pattern);
                if (state->orb_pattern == 2) {
                    spawn_pattern(state, 3);
                }
                state->phase_timer = DEATH_ORB_PATTERN_TICKS;
                state->orb_pattern++;
            } else {
                state->phase_timer--;
            }
        } else {
            state->phase_timer = DEATH_END_TICKS;
            state->phase = PLAYER_DEATH_PHASE_END;
        }
        break;
    case PLAYER_DEATH_PHASE_END:
        if (state->phase_timer != 0) {
            state->phase_timer--;
        } else {
            state->phase = PLAYER_DEATH_PHASE_COMPLETE;
            state->completed = true;
            state->player_visible = false;
        }
        break;
    case PLAYER_DEATH_PHASE_COMPLETE:
    default:
        break;
    }
}

bool player_death_sequence_is_active(const player_death_sequence_state_t *state)
{
    return state && state->active;
}

bool player_death_sequence_player_visible(
    const player_death_sequence_state_t *state)
{
    return state && state->active && state->player_visible;
}

bool player_death_sequence_completed(
    const player_death_sequence_state_t *state)
{
    return state && state->completed;
}

bool player_death_sequence_take_completed(
    player_death_sequence_state_t *state)
{
    bool completed = state && state->completed;
    if (state) {
        state->completed = false;
    }
    return completed;
}

uint8_t player_death_sequence_player_frame_id(
    const player_death_sequence_state_t *state)
{
    return state ? player_damage_reaction_frame_id_at(
        state->character_id, 1, state->player_animation_step) : 0;
}

uint8_t player_death_sequence_phase(
    const player_death_sequence_state_t *state)
{
    return state ? state->phase : PLAYER_DEATH_PHASE_COMPLETE;
}

size_t player_death_sequence_build_render_list(
    const player_death_sequence_state_t *state,
    player_death_orb_draw_item_t *items, size_t capacity)
{
    size_t count = 0;
    if (!state || !items || capacity == 0) {
        return 0;
    }
    for (uint16_t index = 0; index < PLAYER_DEATH_ORB_CAPACITY; index++) {
        const player_death_orb_t *orb = &state->orbs[index];
        if (!orb->active || count >= capacity) {
            continue;
        }
        items[count++] = (player_death_orb_draw_item_t){
            .frame_id = (uint8_t)(PLAYER_DEATH_ORB_FRAME_FIRST +
                                  (orb->animation == 6
                                      ? orb->animation_step
                                      : 5u + orb->animation_step)),
            .orb_index = index,
            .world_x = (int16_t)(orb->x_fp / DEATH_FIXED_ONE),
            .world_y = (int16_t)(orb->y_fp / DEATH_FIXED_ONE),
        };
    }
    return count;
}
