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
    box = stage_zero_saber_hitbox(1, 5, &active);
    assert(!active && box.width == 0);
    box = stage_zero_saber_hitbox(2, 5, &active);
    assert(active && box.x == -50 && box.y == 6);
}

int main(void)
{
    test_boxes_and_tokens();
    test_core_data_and_damage();
    test_zero_events();
    return 0;
}
