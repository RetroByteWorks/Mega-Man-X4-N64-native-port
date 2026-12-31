#include "combat.h"

static combat_box_t combat_box_at(int origin_x, int origin_y,
                                  combat_box_t local_box, bool facing_left)
{
    combat_box_t world = local_box;
    world.x = (int16_t)(origin_x + (facing_left
        ? -local_box.x - (int)local_box.width
        : local_box.x));
    world.y = (int16_t)(origin_y + local_box.y);
    return world;
}

combat_box_t combat_world_box(int origin_x, int origin_y,
                              combat_box_t local_box, bool facing_left)
{
    return combat_box_at(origin_x, origin_y, local_box, facing_left);
}

bool combat_boxes_overlap(combat_box_t left, combat_box_t right)
{
    return left.x < right.x + (int)right.width &&
           right.x < left.x + (int)left.width &&
           left.y < right.y + (int)right.height &&
           right.y < left.y + (int)left.height;
}

bool combat_attack_intersects(const combat_attack_t *attack,
                              const combat_hurtbox_t *target)
{
    if (!attack || !target || attack->local_box.width == 0 ||
        attack->local_box.height == 0 || target->local_box.width == 0 ||
        target->local_box.height == 0) {
        return false;
    }
    return combat_boxes_overlap(
        combat_box_at(attack->x, attack->y, attack->local_box,
                      attack->facing_left),
        combat_box_at(target->x, target->y, target->local_box, false));
}

bool combat_attack_collision_point(const combat_attack_t *attack,
                                   const combat_hurtbox_t *target,
                                   int16_t *x, int16_t *y)
{
    combat_box_t attack_box;
    combat_box_t target_box;
    int left;
    int right;
    int top;
    int bottom;

    if (!attack || !target || !x || !y) {
        return false;
    }
    attack_box = combat_box_at(attack->x, attack->y, attack->local_box,
                               attack->facing_left);
    target_box = combat_box_at(target->x, target->y, target->local_box,
                               false);
    left = attack_box.x > target_box.x ? attack_box.x : target_box.x;
    right = attack_box.x + (int)attack_box.width <
                target_box.x + (int)target_box.width
            ? attack_box.x + (int)attack_box.width
            : target_box.x + (int)target_box.width;
    top = attack_box.y > target_box.y ? attack_box.y : target_box.y;
    bottom = attack_box.y + (int)attack_box.height <
                 target_box.y + (int)target_box.height
             ? attack_box.y + (int)attack_box.height
             : target_box.y + (int)target_box.height;
    if (left >= right || top >= bottom) {
        return false;
    }
    *x = (int16_t)(left + (right - left) / 2);
    *y = (int16_t)(top + (bottom - top) / 2);
    return true;
}

combat_hit_result_t combat_apply_hit(combat_hurtbox_t *target,
                                     const combat_attack_t *attack,
                                     int damage)
{
    if (!target || !attack || damage <= 0 || !combat_attack_intersects(
            attack, target)) {
        return COMBAT_HIT_NONE;
    }
    if (target->has_last_hit_token && target->last_hit_token == attack->token) {
        return COMBAT_HIT_REJECTED;
    }
    target->last_hit_token = attack->token;
    target->has_last_hit_token = true;
    if (target->hp <= 0) {
        return COMBAT_HIT_REJECTED;
    }
    target->hp -= damage;
    if (target->hp <= 0) {
        target->hp = 0;
        return COMBAT_HIT_DESTROYED;
    }
    return COMBAT_HIT_ACCEPTED;
}

int combat_target_damage(const combat_hurtbox_t *target,
                         const combat_attack_t *attack)
{
    if (!attack) {
        return 0;
    }
    if (target && target->damage_by_weapon &&
        attack->weapon_id < target->damage_table_count) {
        return target->damage_by_weapon[attack->weapon_id];
    }
    return attack->damage;
}

combat_hit_result_t combat_apply_target_hit(combat_hurtbox_t *target,
                                            const combat_attack_t *attack)
{
    return combat_apply_target_hit_outcome(target, attack).result;
}

bool combat_weapon_hitstop_eligible(uint8_t weapon_id)
{
    /* Phase 5E currently implements only the three Zero saber IDs that the
     * PS1 hitstop switch classifies in this port. */
    return weapon_id >= 0x1A && weapon_id <= 0x1C;
}

static int8_t combat_collision_kind(const combat_hurtbox_t *target,
                                    const combat_attack_t *attack)
{
    if (target && attack && target->collision_kind_by_weapon &&
        attack->weapon_id < target->collision_kind_table_count) {
        return target->collision_kind_by_weapon[attack->weapon_id];
    }
    return 0;
}

combat_contact_outcome_t combat_apply_target_hit_outcome(
    combat_hurtbox_t *target, const combat_attack_t *attack)
{
    combat_contact_outcome_t outcome = {
        .result = COMBAT_HIT_NONE,
        .collision_kind = 0,
        .hitstop_requested = false,
    };

    if (!target || !attack || !combat_attack_intersects(attack, target)) {
        return outcome;
    }
    outcome.collision_kind = combat_collision_kind(target, attack);
    if (target->has_last_hit_token &&
        target->last_hit_token == attack->token) {
        outcome.result = COMBAT_HIT_REJECTED;
        return outcome;
    }
    target->last_hit_token = attack->token;
    target->has_last_hit_token = true;
    if (outcome.collision_kind == 2) {
        outcome.result = COMBAT_HIT_REJECTED;
        return outcome;
    }
    outcome.hitstop_requested = outcome.collision_kind == -1 &&
        combat_weapon_hitstop_eligible(attack->weapon_id);
    if (target->hp <= 0) {
        outcome.result = COMBAT_HIT_REJECTED;
        outcome.hitstop_requested = false;
        return outcome;
    }
    int damage = combat_target_damage(target, attack);
    if (damage <= 0 || outcome.collision_kind == -1) {
        outcome.result = COMBAT_HIT_IMMUNE;
        return outcome;
    }
    target->hp -= damage;
    if (target->hp <= 0) {
        target->hp = 0;
        outcome.result = COMBAT_HIT_DESTROYED;
    } else {
        outcome.result = COMBAT_HIT_ACCEPTED;
    }
    if (combat_weapon_hitstop_eligible(attack->weapon_id)) {
        outcome.hitstop_requested = true;
    }
    return outcome;
}

combat_contact_outcome_t combat_apply_target_contact(
    combat_hurtbox_t *target, const combat_attack_t *attack)
{
    return combat_apply_target_hit_outcome(target, attack);
}
