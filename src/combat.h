#ifndef MMX4_COMBAT_H
#define MMX4_COMBAT_H

#include <stdbool.h>
#include <stdint.h>

/* Combat coordinates are integer world pixels.  Camera coordinates never
 * enter this layer.  The box is the original PS1 origin-plus-extent form. */
typedef struct {
    int16_t x;
    int16_t y;
    uint16_t width;
    uint16_t height;
} combat_box_t;

typedef struct {
    int x;
    int y;
    combat_box_t local_box;
    bool facing_left;
    uint32_t token;
    uint8_t weapon_id;
    uint8_t damage;
    bool consumes_on_hit;
} combat_attack_t;

typedef struct {
    int x;
    int y;
    combat_box_t local_box;
    int hp;
    int max_hp;
    /* PS1 collision tables are owned by each target.  The entry at the
     * weapon ID is the damage dealt to this target; an absent table falls
     * back to combat_attack_t.damage for simple synthetic/future targets. */
    const uint8_t *damage_by_weapon;
    uint8_t damage_table_count;
    /* Optional PS1 collision-kind bytes, indexed by the same weapon ID as the
     * damage table.  The original tables use signed bytes: -1 is an immune
     * contact that still participates in hitstop classification, 2 is an
     * explicit rejection, and 0 is ordinary damage processing. */
    const int8_t *collision_kind_by_weapon;
    uint8_t collision_kind_table_count;
    uint32_t last_hit_token;
    bool has_last_hit_token;
} combat_hurtbox_t;

typedef enum {
    COMBAT_HIT_NONE = 0,
    COMBAT_HIT_REJECTED = 1,
    COMBAT_HIT_ACCEPTED = 2,
    COMBAT_HIT_DESTROYED = 3,
    COMBAT_HIT_IMMUNE = 4,
} combat_hit_result_t;

typedef struct {
    combat_hit_result_t result;
    int8_t collision_kind;
    bool hitstop_requested;
} combat_contact_outcome_t;

combat_box_t combat_world_box(int origin_x, int origin_y,
                              combat_box_t local_box, bool facing_left);
bool combat_boxes_overlap(combat_box_t left, combat_box_t right);
bool combat_attack_intersects(const combat_attack_t *attack,
                              const combat_hurtbox_t *target);
bool combat_attack_collision_point(const combat_attack_t *attack,
                                   const combat_hurtbox_t *target,
                                   int16_t *x, int16_t *y);

/* A token is the PS1 weapon-instance/event token.  Reusing the same token
 * cannot damage one target twice, but a later saber event may use a new token.
 * The target's damage profile is deliberately supplied by the caller. */
combat_hit_result_t combat_apply_hit(combat_hurtbox_t *target,
                                     const combat_attack_t *attack,
                                     int damage);

int combat_target_damage(const combat_hurtbox_t *target,
                         const combat_attack_t *attack);
combat_hit_result_t combat_apply_target_hit(combat_hurtbox_t *target,
                                            const combat_attack_t *attack);
combat_contact_outcome_t combat_apply_target_hit_outcome(
    combat_hurtbox_t *target, const combat_attack_t *attack);
combat_contact_outcome_t combat_apply_target_contact(
    combat_hurtbox_t *target, const combat_attack_t *attack);

bool combat_weapon_hitstop_eligible(uint8_t weapon_id);

#endif
