#include <stddef.h>

#include "player_health.h"
#include "stage_collision.h"

/* The PS1 Unk_unk68 layout is { local_x, local_y, width, height }.  These
 * values are copied from player_common.c/player_animations.c and
 * player_animations_2.c, not from rendered sprite dimensions. */
static const combat_box_t player_x_hurtboxes[5] = {
    { 0, 0, 0, 0 },
    { -10, -17, 19, 38 },
    { -10, -17, 18, 32 },
    { -11, -14, 18, 34 },
    { -20, -8, 23, 28 },
};

static const combat_box_t player_zero_hurtboxes[6] = {
    { 0, 0, 0, 0 },
    { -10, -17, 21, 39 },
    { -10, -17, 21, 30 },
    { -8, -12, 18, 35 },
    { -14, -6, 26, 28 },
    { -18, -17, 21, 30 },
};

static bool player_health_is_supported_character(uint8_t character_id)
{
    return character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X ||
           character_id == PLAYER_HEALTH_CHARACTER_ZERO;
}

void player_health_init(player_health_state_t *state, uint8_t character_id)
{
    player_health_init_with_max(state, character_id,
                                PLAYER_HEALTH_STARTING_MAX_HP);
}

void player_health_init_with_max(player_health_state_t *state,
                                 uint8_t character_id, uint8_t max_hp)
{
    if (!state) {
        return;
    }
    if (!player_health_is_supported_character(character_id)) {
        character_id = PLAYER_HEALTH_CHARACTER_NORMAL_X;
    }
    if (max_hp == 0) {
        max_hp = PLAYER_HEALTH_STARTING_MAX_HP;
    }
    if (max_hp > PLAYER_HEALTH_ABSOLUTE_MAX_HP) {
        max_hp = PLAYER_HEALTH_ABSOLUTE_MAX_HP;
    }
    state->character_id = character_id;
    state->max_hp = max_hp;
    state->hp = max_hp;
    state->immunity_ticks = 0;
}

void player_health_reset(player_health_state_t *state)
{
    if (state) {
        state->hp = state->max_hp;
        state->immunity_ticks = 0;
    }
}

uint8_t player_health_current(const player_health_state_t *state)
{
    return state ? state->hp : 0;
}

uint8_t player_health_max(const player_health_state_t *state)
{
    return state ? state->max_hp : 0;
}

uint8_t player_health_character(const player_health_state_t *state)
{
    return state ? state->character_id : PLAYER_HEALTH_CHARACTER_NORMAL_X;
}

bool player_health_is_low(const player_health_state_t *state)
{
    return state && state->max_hp != 0 &&
           state->hp < (uint8_t)(state->max_hp / 3u);
}

bool player_health_restore_one(player_health_state_t *state)
{
    if (!state || state->hp == 0 || state->hp >= state->max_hp) {
        return false;
    }
    state->hp++;
    return true;
}

player_health_damage_result_t player_health_apply_damage(
    player_health_state_t *state, uint8_t damage)
{
    if (!state || damage == 0 || state->hp == 0) {
        return PLAYER_HEALTH_DAMAGE_NONE;
    }
    if (damage >= state->hp) {
        state->hp = 0;
        return PLAYER_HEALTH_DAMAGE_DEPLETED;
    }
    state->hp = (uint8_t)(state->hp - damage);
    return PLAYER_HEALTH_DAMAGE_APPLIED;
}

player_health_damage_result_t player_health_apply_contact_damage(
    player_health_state_t *state, uint8_t damage)
{
    player_health_damage_result_t result;

    if (!state || damage == 0 || state->hp == 0) {
        return PLAYER_HEALTH_DAMAGE_NONE;
    }
    if (state->immunity_ticks != 0) {
        return PLAYER_HEALTH_DAMAGE_IMMUNE;
    }
    result = player_health_apply_damage(state, damage);
    if (result == PLAYER_HEALTH_DAMAGE_APPLIED ||
        result == PLAYER_HEALTH_DAMAGE_DEPLETED) {
        state->immunity_ticks = PLAYER_HEALTH_CONTACT_INVINCIBILITY_TICKS;
    }
    return result;
}

void player_health_simulation_tick(player_health_state_t *state)
{
    if (state && state->immunity_ticks != 0) {
        state->immunity_ticks--;
    }
}

uint8_t player_health_immunity_ticks(const player_health_state_t *state)
{
    return state ? state->immunity_ticks : 0;
}

void player_health_combat_origin_offset(uint8_t character_id,
                                        int *offset_x_out,
                                        int *offset_y_out)
{
    int offset_x = 0;
    int offset_y = 0;

    /* PL01's verified PS1 canvas origin is (24,40) on the existing 64x64
     * Zero movement canvas.  Normal X already uses the player object origin
     * as its runtime position, so its adaptation remains (0,0). */
    if (character_id == PLAYER_HEALTH_CHARACTER_ZERO) {
        offset_x = 24;
        offset_y = 40;
    }
    if (offset_x_out) {
        *offset_x_out = offset_x;
    }
    if (offset_y_out) {
        *offset_y_out = offset_y;
    }
}

uint8_t player_health_hurtbox_descriptor_count(uint8_t character_id)
{
    if (character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X) {
        return (uint8_t)(sizeof(player_x_hurtboxes) /
                         sizeof(player_x_hurtboxes[0]));
    }
    if (character_id == PLAYER_HEALTH_CHARACTER_ZERO) {
        return (uint8_t)(sizeof(player_zero_hurtboxes) /
                         sizeof(player_zero_hurtboxes[0]));
    }
    return 0;
}

const combat_box_t *player_health_hurtbox_descriptor(
    uint8_t character_id, uint8_t descriptor_id)
{
    if (character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X &&
        descriptor_id < (uint8_t)(sizeof(player_x_hurtboxes) /
                                  sizeof(player_x_hurtboxes[0]))) {
        return &player_x_hurtboxes[descriptor_id];
    }
    if (character_id == PLAYER_HEALTH_CHARACTER_ZERO &&
        descriptor_id < (uint8_t)(sizeof(player_zero_hurtboxes) /
                                  sizeof(player_zero_hurtboxes[0]))) {
        return &player_zero_hurtboxes[descriptor_id];
    }
    return NULL;
}

const combat_box_t *player_health_default_hurtbox(uint8_t character_id)
{
    return player_health_hurtbox_descriptor(
        character_id, PLAYER_HURTBOX_DESCRIPTOR_1);
}

bool player_health_world_hurtbox(uint8_t character_id, uint8_t descriptor_id,
                                 int origin_x, int origin_y, bool facing_left,
                                 combat_box_t *world_box_out)
{
    const combat_box_t *local_box = player_health_hurtbox_descriptor(
        character_id, descriptor_id);
    if (!local_box || !world_box_out || local_box->width == 0 ||
        local_box->height == 0) {
        return false;
    }
    *world_box_out = combat_world_box(origin_x, origin_y, *local_box,
                                      facing_left);
    return true;
}

bool player_health_world_pickup_box(uint8_t character_id,
                                    int player_x, int player_y,
                                    int player_canvas_width,
                                    int player_canvas_height,
                                    bool collision_eligible,
                                    combat_box_t *world_box_out)
{
    int origin_x;
    int origin_y;
    int center_y;
    int half_width;
    const int half_height = 19;

    if (!collision_eligible || !world_box_out ||
        !player_health_is_supported_character(character_id)) {
        return false;
    }

    /* PS1 player_common.c assigns Unk_unk68 as center offset plus half
     * extents.  These are the active pickup-collision bounds for Normal X and
     * Zero, rather than the animation-specific hurtbox tables above. */
    if (character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X) {
        center_y = 2;
        half_width = 11;
    } else {
        center_y = 3;
        half_width = 10;
    }

    /* The N64 player coordinate is the top-left of the reusable canvas.  PS1
     * pickup collision receives the player object's origin: the canvas center
     * horizontally and the terrain-aligned collision foot vertically.  The
     * latter retains the established two-pixel visual foot bridge and removes
     * the active collision half-extent from the canvas bottom. */
    origin_x = player_x + player_canvas_width / 2;
    origin_y = player_y + player_canvas_height -
               STAGE_COLLISION_VISUAL_FOOT_OFFSET -
               (center_y + half_height);
    world_box_out->x = origin_x - half_width;
    world_box_out->y = origin_y + center_y - half_height;
    world_box_out->width = (uint16_t)(half_width * 2);
    world_box_out->height = (uint16_t)(half_height * 2);
    return true;
}
