#ifndef MMX4_PLAYER_HEALTH_H
#define MMX4_PLAYER_HEALTH_H

#include <stdbool.h>
#include <stdint.h>

#include "combat.h"

/* These IDs match the existing Character enum without importing the player
 * simulation module into the health owner. */
#define PLAYER_HEALTH_CHARACTER_NORMAL_X 0u
#define PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR 1u
#define PLAYER_HEALTH_CHARACTER_ZERO 2u

/* engine_state_0 starts a new PS1 game at 0x20 HP.  Eight heart-tank
 * increments of two reach the verified 0x30 maximum used by the direct-stage
 * boot paths. */
#define PLAYER_HEALTH_STARTING_MAX_HP 0x20u
#define PLAYER_HEALTH_ABSOLUTE_MAX_HP 0x30u
#define PLAYER_HEALTH_CONTACT_INVINCIBILITY_TICKS 0x4Bu

typedef struct {
    uint8_t character_id;
    uint8_t hp;
    uint8_t max_hp;
    uint8_t immunity_ticks;
} player_health_state_t;

typedef enum {
    PLAYER_HEALTH_DAMAGE_NONE = 0,
    PLAYER_HEALTH_DAMAGE_APPLIED,
    PLAYER_HEALTH_DAMAGE_DEPLETED,
    PLAYER_HEALTH_DAMAGE_IMMUNE,
} player_health_damage_result_t;

/* The IDs are the source descriptor slots selected by the PS1 per-frame
 * animation tables.  They intentionally remain opaque here; animation-state
 * ownership belongs outside this G1 module. */
typedef enum {
    PLAYER_HURTBOX_DESCRIPTOR_NONE = 0,
    PLAYER_HURTBOX_DESCRIPTOR_1 = 1,
    PLAYER_HURTBOX_DESCRIPTOR_2 = 2,
    PLAYER_HURTBOX_DESCRIPTOR_3 = 3,
    PLAYER_HURTBOX_DESCRIPTOR_4 = 4,
    PLAYER_HURTBOX_DESCRIPTOR_5 = 5,
} player_hurtbox_descriptor_id_t;

void player_health_init(player_health_state_t *state, uint8_t character_id);
void player_health_init_with_max(player_health_state_t *state,
                                 uint8_t character_id, uint8_t max_hp);
void player_health_reset(player_health_state_t *state);

uint8_t player_health_current(const player_health_state_t *state);
uint8_t player_health_max(const player_health_state_t *state);
uint8_t player_health_character(const player_health_state_t *state);
bool player_health_is_low(const player_health_state_t *state);
bool player_health_restore_one(player_health_state_t *state);

player_health_damage_result_t player_health_apply_damage(
    player_health_state_t *state, uint8_t damage);
player_health_damage_result_t player_health_apply_contact_damage(
    player_health_state_t *state, uint8_t damage);
void player_health_simulation_tick(player_health_state_t *state);
uint8_t player_health_immunity_ticks(const player_health_state_t *state);

/* The runtime player position is the top-left of the character canvas, while
 * the PS1 collision descriptors are relative to the player object's origin.
 * Keep that platform adaptation explicit so rendered canvas dimensions never
 * become hurtbox geometry. */
void player_health_combat_origin_offset(uint8_t character_id,
                                        int *offset_x_out,
                                        int *offset_y_out);

uint8_t player_health_hurtbox_descriptor_count(uint8_t character_id);
const combat_box_t *player_health_hurtbox_descriptor(
    uint8_t character_id, uint8_t descriptor_id);
const combat_box_t *player_health_default_hurtbox(uint8_t character_id);

bool player_health_world_hurtbox(uint8_t character_id, uint8_t descriptor_id,
                                 int origin_x, int origin_y, bool facing_left,
                                 combat_box_t *world_box_out);

/* Pickup collection uses the PS1 player's active collision bounds, not the
 * animation hurtbox descriptor used by generic combat.  The runtime player
 * position is the top-left of the character canvas; convert it to the PS1
 * object origin using the same center/terrain anchor used by rendering and
 * terrain collision, then return an N64 AABB. */
bool player_health_world_pickup_box(uint8_t character_id,
                                    int player_x, int player_y,
                                    int player_canvas_width,
                                    int player_canvas_height,
                                    bool collision_eligible,
                                    combat_box_t *world_box_out);

#endif
