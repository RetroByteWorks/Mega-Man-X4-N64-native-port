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
    return combat_apply_hit(target, attack, combat_target_damage(target,
                                                                  attack));
}
