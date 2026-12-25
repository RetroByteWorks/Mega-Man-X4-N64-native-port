#include "combat.h"
#include "stage_objects.h"

#include <assert.h>
#include <string.h>

bool stage_asset_apply_tile_effect(stage_asset_t *asset, uint8_t effect_id)
{
    (void)asset;
    (void)effect_id;
    return true;
}

static void test_boxes_and_tokens(void)
{
    combat_hurtbox_t target = {
        .x = 100, .y = 100, .local_box = { -24, -40, 24, 80 },
        .hp = 0x20, .max_hp = 0x20,
    };
    combat_attack_t attack = {
        .x = 90, .y = 100, .local_box = { -13, -7, 0x1D, 0x0D },
        .token = 1, .weapon_id = 0, .damage = 3, .consumes_on_hit = true,
    };
    assert(combat_attack_intersects(&attack, &target));
    assert(combat_apply_hit(&target, &attack, 3) == COMBAT_HIT_ACCEPTED);
    assert(target.hp == 0x1D);
    assert(combat_apply_hit(&target, &attack, 3) == COMBAT_HIT_REJECTED);
    attack.token = 2;
    assert(combat_apply_hit(&target, &attack, 3) == COMBAT_HIT_ACCEPTED);
}

static void test_core_data_and_damage(void)
{
    stage_objects_t objects;
    combat_attack_t attack = {
        .x = 1736, .y = 408, .local_box = { -13, -7, 0x1D, 0x0D },
        .token = 10, .weapon_id = 9, .consumes_on_hit = true,
    };
    stage_objects_init(&objects, 0);
    assert(objects.cores[0].world_x == 3264 && objects.cores[0].world_y == 360);
    assert(objects.cores[0].hurtbox.local_box.height == 160);
    assert(objects.cores[0].hurtbox.max_hp == 0x50);
    assert(objects.cores[1].hurtbox.max_hp == 0x20);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[1].hurtbox.hp == 0x11);
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);
    assert(objects.cores[1].flash_started_this_frame);
    stage_objects_update(&objects, NULL);
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);
    assert(!objects.cores[1].flash_started_this_frame);
    stage_objects_update(&objects, NULL);
    assert(objects.cores[1].feedback_ticks == 1);
    assert(objects.cores[1].flash_palette_phase == 1);
    /* A later accepted hit restarts the complete flash instead of inheriting
     * the previous phase or expiring on the next update. */
    attack.token++;
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);
    assert(objects.cores[1].flash_palette_phase == 0);
    assert(objects.cores[1].flash_started_this_frame);
    stage_objects_update(&objects, NULL);
    stage_objects_update(&objects, NULL);
    assert(objects.cores[1].feedback_ticks == 1);
    assert(objects.cores[1].flash_palette_phase == 1);
    stage_objects_update(&objects, NULL);
    assert(objects.cores[1].feedback_ticks == 0);
    attack.weapon_id = 0x18;
    attack.token++;
    assert(!stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[1].hurtbox.hp == 2);
    attack.x = 2248;
    attack.y = 408;
    attack.weapon_id = 0x12;
    attack.token = 20;
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[2].hurtbox.hp == 0x18);
    /* Full-charge damage is one accepted hit, not a per-frame multi-hit. */
    assert(!stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[2].hurtbox.hp == 0x18);
}

static void test_zero_events(void)
{
    bool active;
    combat_box_t box = stage_zero_saber_hitbox(0, 0, &active);
    assert(active && box.width == 0x1F && box.height == 0x1F);
    box = stage_zero_saber_hitbox(0, 5, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(1, 0, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(1, 1, &active);
    assert(active && box.x == -48 && box.y == -9);
    box = stage_zero_saber_hitbox(1, 5, &active);
    assert(active && box.x == 20 && box.y == -6);
    box = stage_zero_saber_hitbox(1, 6, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(2, 1, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(2, 2, &active);
    assert(active && box.x == -13 && box.y == -41);
    box = stage_zero_saber_hitbox(2, 7, &active);
    assert(active && box.x == -50 && box.y == 6);
    box = stage_zero_saber_hitbox(2, 8, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(3, 1, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(3, 2, &active);
    assert(active && box.x == -44 && box.y == -32 &&
           box.width == 0x2B && box.height == 0x26);
    box = stage_zero_saber_hitbox(3, 6, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(4, 2, &active);
    assert(active && box.x == -44 && box.y == -36);
    box = stage_zero_saber_hitbox(4, 6, &active);
    assert(!active && box.width == 0);
}

static void test_zero_saber_combat_descriptor(void)
{
    stage_zero_saber_attack_t slash;
    combat_hurtbox_t target;
    combat_attack_t attack;
    uint8_t damage_by_weapon[32] = { 0 };

    assert(stage_zero_saber_attack_for_step(0, 0, 4, &slash));
    assert(slash.event == 1 && slash.weapon_id == 0x18);
    assert(slash.token == ((uint32_t)4 << 8 | 1));
    assert(stage_zero_saber_attack_for_step(1, 1, 4, &slash));
    assert(slash.event == 6 && slash.token == ((uint32_t)4 << 8 | 2));
    assert(stage_zero_saber_attack_for_step(2, 2, 4, &slash));
    assert(slash.event == 11 && slash.weapon_id == 0x1A);
    assert(slash.token == ((uint32_t)4 << 8 | 11));
    assert(stage_zero_saber_attack_for_step(3, 2, 4, &slash));
    assert(slash.event == 25 && slash.weapon_id == 0x1B);
    assert(slash.token == ((uint32_t)4 << 8 | 25));
    assert(stage_zero_saber_attack_for_step(4, 2, 4, &slash));
    assert(slash.event == 29 && slash.weapon_id == 0x1C);
    assert(slash.token == ((uint32_t)4 << 8 | 29));

    attack = (combat_attack_t){
        .x = 100, .y = 100, .local_box = slash.local_box,
        .token = slash.token, .weapon_id = slash.weapon_id,
    };
    target = (combat_hurtbox_t){
        .x = 30, .y = 60, .local_box = { 0, 0, 120, 120 },
        .hp = 20, .max_hp = 20,
    };
    damage_by_weapon[0x1C] = 7;
    target.damage_by_weapon = damage_by_weapon;
    target.damage_table_count = sizeof(damage_by_weapon);
    assert(combat_target_damage(&target, &attack) == 7);
    assert(combat_apply_target_hit(&target, &attack) == COMBAT_HIT_ACCEPTED);
    assert(target.hp == 13);
    assert(combat_apply_target_hit(&target, &attack) == COMBAT_HIT_REJECTED);

    /* A later slash gets a new instance token even when it uses the same
     * animation/event, while a separate target receives the same hit. */
    assert(stage_zero_saber_attack_for_step(4, 2, 5, &slash));
    attack.token = slash.token;
    assert(combat_apply_target_hit(&target, &attack) == COMBAT_HIT_ACCEPTED);
    assert(target.hp == 6);
    target.x = 30;
    target.y = 60;
    target.hp = 20;
    target.has_last_hit_token = false;
    assert(combat_apply_target_hit(&target, &attack) == COMBAT_HIT_ACCEPTED);
    assert(target.hp == 13);

    /* The same fixed-tick attack is harmless on repeated simulation ticks. */
    assert(combat_apply_target_hit(&target, &attack) == COMBAT_HIT_REJECTED);

    /* A target-specific zero entry is immune without changing the attack. */
    damage_by_weapon[0x1C] = 0;
    target.has_last_hit_token = false;
    target.hp = 20;
    assert(combat_apply_target_hit(&target, &attack) == COMBAT_HIT_NONE);

    /* The canonical local box mirrors around the player origin. */
    combat_box_t right = combat_world_box(100, 100, slash.local_box, false);
    combat_box_t left = combat_world_box(100, 100, slash.local_box, true);
    assert(right.x == 56 && right.y == 64);
    assert(left.x == 101 && left.y == 64);
    assert(right.width == left.width && right.height == left.height);
}

int main(void)
{
    test_boxes_and_tokens();
    test_core_data_and_damage();
    test_zero_events();
    test_zero_saber_combat_descriptor();
    return 0;
}
