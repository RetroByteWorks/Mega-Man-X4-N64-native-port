#include "stage_objects.h"

#include <assert.h>
#include <stdio.h>

bool stage_asset_apply_tile_effect(stage_asset_t *asset, uint8_t effect_id)
{
    (void)asset;
    (void)effect_id;
    return true;
}

static combat_attack_t core_attack(int core_index, uint32_t token,
                                   uint8_t weapon_id)
{
    static const int core_x[ST00_DESTRUCTIBLE_CORE_COUNT] = {
        0x0CC0, 0x06C8, 0x08C8, 0x0AC8,
    };
    static const int core_y[ST00_DESTRUCTIBLE_CORE_COUNT] = {
        0x0168, 0x0198, 0x0198, 0x0198,
    };
    return (combat_attack_t){
        .x = core_x[core_index],
        .y = core_y[core_index],
        .local_box = { -13, -7, 0x1D, 0x0D },
        .token = token,
        .weapon_id = weapon_id,
        .consumes_on_hit = true,
    };
}

static void assert_state(const stage_objects_t *objects,
                         stage_palette_write_state_t state,
                         uint32_t serial)
{
    assert(stage_objects_palette_write_state(objects) == state);
    assert(stage_objects_palette_write_serial(objects) == serial);
}

static void test_initial_and_persistent_normal_state(void)
{
    stage_objects_t objects;

    stage_objects_init(&objects, 0);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 0);
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 0);
}

static void test_damage_and_subsequent_restoration(void)
{
    stage_objects_t objects;
    combat_attack_t attack = core_attack(1, 1, 0x09);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 0);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);
}

static void test_repeated_damage_follows_selector(void)
{
    stage_objects_t objects;
    combat_attack_t attack = core_attack(1, 1, 0x09);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    /* The selector is now one.  The next accepted hit writes NORMAL, not an
     * assumed second FLASH value. */
    attack.token++;
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);
}

static void test_accumulated_damage_writes_once_from_both_selectors(void)
{
    stage_objects_t objects;
    combat_attack_t first = core_attack(1, 1, 0x09);
    combat_attack_t second = core_attack(1, 2, 0x09);
    combat_attack_t third = core_attack(1, 3, 0x00);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &first));
    assert(stage_objects_apply_attack(&objects, NULL, &second));
    assert(objects.cores[1].hurtbox.hp == 2);
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);
    assert(objects.cores[1].flash_started_this_frame);
    assert(objects.cores[1].flash_palette_phase == 0);
    assert(objects.terrain_revision == 0);
    assert(stage_objects_pending_tile_effects(&objects) == 0);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);
    assert(!objects.cores[1].flash_started_this_frame);
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);

    stage_objects_init(&objects, 0);
    first = core_attack(1, 4, 0x00);
    assert(stage_objects_apply_attack(&objects, NULL, &first));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    /* The selector is now one.  Two more accepted attacks still produce one
     * NORMAL write when the item update evaluates the accumulated damage. */
    third = core_attack(1, 5, 0x00);
    assert(stage_objects_apply_attack(&objects, NULL, &third));
    third.token++;
    assert(stage_objects_apply_attack(&objects, NULL, &third));
    assert(objects.cores[1].hurtbox.hp == 23);
    assert(objects.cores[1].state == STAGE_CORE_INTACT);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);
    assert(!objects.cores[1].flash_started_this_frame);
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);
    assert(objects.cores[1].flash_palette_phase == 0);
}

static void test_initial_lethal_damage_does_not_write_palette(void)
{
    stage_objects_t objects;
    combat_attack_t attack = core_attack(1, 1, 0x12);

    stage_objects_init(&objects, 0);
    objects.cores[1].hurtbox.hp = 8;
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[1].hurtbox.hp == 0);
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);
    assert(objects.terrain_revision == 1);
    assert(stage_objects_pending_tile_effects(&objects) == (1u << 1));

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 0);
    assert(objects.cores[1].destruction_timer == 0x1E);
    assert(!objects.cores[1].flash_started_this_frame);

    while (objects.cores[1].state == STAGE_CORE_DESTROYED) {
        stage_objects_simulation_tick(&objects);
        stage_objects_update(&objects, NULL);
    }
    assert(objects.cores[1].state == STAGE_CORE_FINISHING);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 0);
}

static void test_lethal_damage_during_pending_restoration(void)
{
    stage_objects_t objects;
    combat_attack_t first = core_attack(1, 1, 0x09);
    combat_attack_t lethal_a = core_attack(1, 2, 0x09);
    combat_attack_t lethal_b = core_attack(1, 3, 0x09);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &first));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    /* The two attacks accumulate to lethal damage before the pending NORMAL
     * restoration is evaluated. */
    assert(stage_objects_apply_attack(&objects, NULL, &lethal_a));
    assert(stage_objects_apply_attack(&objects, NULL, &lethal_b));
    assert(objects.cores[1].hurtbox.hp == 0);
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);
    assert(objects.cores[1].destruction_timer == 0x1E);

    while (objects.cores[1].state == STAGE_CORE_DESTROYED) {
        stage_objects_simulation_tick(&objects);
        stage_objects_update(&objects, NULL);
    }
    assert(objects.cores[1].state == STAGE_CORE_FINISHING);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);
}

static void test_mixed_writes_use_core_order(void)
{
    stage_objects_t objects;
    combat_attack_t core0 = core_attack(0, 1, 0x09);
    combat_attack_t core1 = core_attack(1, 2, 0x09);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &core0));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    /* Core 0 restores, then core 1 receives damage. */
    assert(stage_objects_apply_attack(&objects, NULL, &core1));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 3);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &core1));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    /* Core 0 writes FLASH first; core 1 then writes NORMAL. */
    assert(stage_objects_apply_attack(&objects, NULL, &core0));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 3);
}

static void test_destruction_restores_at_finishing_state(void)
{
    stage_objects_t objects;
    combat_attack_t first = core_attack(1, 1, 0x00);
    combat_attack_t lethal = core_attack(1, 2, 0x12);

    stage_objects_init(&objects, 0);
    objects.cores[1].hurtbox.hp = 11;
    assert(stage_objects_apply_attack(&objects, NULL, &first));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    assert(stage_objects_apply_attack(&objects, NULL, &lethal));
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);

    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);

    while (objects.cores[1].state == STAGE_CORE_DESTROYED) {
        stage_objects_simulation_tick(&objects);
        stage_objects_update(&objects, NULL);
    }
    assert(objects.cores[1].state == STAGE_CORE_FINISHING);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 2);
}

static void prepare_core_for_finishing(stage_objects_t *objects,
                                       int core_index, uint32_t token)
{
    combat_attack_t first = core_attack(core_index, token, 0x00);
    combat_attack_t lethal = core_attack(core_index, token + 1, 0x12);

    /* Reach a real pending-restoration state before the lethal hit. */
    objects->cores[core_index].hurtbox.hp = 11;
    assert(stage_objects_apply_attack(objects, NULL, &first));
    stage_objects_update(objects, NULL);
    assert_state(objects, STAGE_PALETTE_WRITE_FLASH, 1);

    assert(stage_objects_apply_attack(objects, NULL, &lethal));
    assert(objects->cores[core_index].state == STAGE_CORE_DESTROYED);
    stage_objects_update(objects, NULL);
    assert_state(objects, STAGE_PALETTE_WRITE_NORMAL, 2);
    while (objects->cores[core_index].destruction_timer > 0) {
        stage_objects_simulation_tick(objects);
        stage_objects_update(objects, NULL);
    }
    assert(objects->cores[core_index].state == STAGE_CORE_DESTROYED);
    assert(objects->cores[core_index].destruction_timer == 0);
    stage_objects_simulation_tick(objects);
    stage_objects_update(objects, NULL);
    assert(objects->cores[core_index].state == STAGE_CORE_FINISHING);
}

static void test_finishing_and_damage_follow_core_order(void)
{
    stage_objects_t objects;
    combat_attack_t damage_core0 = core_attack(0, 10, 0x09);
    combat_attack_t damage_core1 = core_attack(1, 11, 0x09);

    /* Core 0 damage is processed before core 1 reaches finishing.  The
     * earlier lethal update already wrote NORMAL, so finishing must not write
     * a second restoration. */
    stage_objects_init(&objects, 0);
    prepare_core_for_finishing(&objects, 1, 1);
    assert(stage_objects_apply_attack(&objects, NULL, &damage_core0));
    assert(objects.cores[0].hurtbox.hp == 65);
    stage_objects_update(&objects, NULL);
    assert(objects.cores[1].state == STAGE_CORE_FINISHING);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 3);
    assert(objects.terrain_revision == 1);
    assert(stage_objects_pending_tile_effects(&objects) == (1u << 1));
    assert(!objects.cores[0].flash_started_this_frame);
    assert(objects.cores[0].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);

    /* Core 0 reaches finishing before core 1 damage.  The final write is the
     * damage write, and the finishing transition remains side-effect free. */
    stage_objects_init(&objects, 0);
    prepare_core_for_finishing(&objects, 0, 2);
    assert(stage_objects_apply_attack(&objects, NULL, &damage_core1));
    assert(objects.cores[1].hurtbox.hp == 17);
    stage_objects_update(&objects, NULL);
    assert(objects.cores[0].state == STAGE_CORE_FINISHING);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 3);
    assert(objects.terrain_revision == 1);
    assert(stage_objects_pending_tile_effects(&objects) == 1u);
    assert(!objects.cores[1].flash_started_this_frame);
    assert(objects.cores[1].feedback_ticks == STAGE_DAMAGE_FLASH_FRAMES);
}

static void test_stage_reset(void)
{
    stage_objects_t objects;
    combat_attack_t attack = core_attack(1, 1, 0x09);

    stage_objects_init(&objects, 0);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    stage_objects_update(&objects, NULL);
    assert_state(&objects, STAGE_PALETTE_WRITE_FLASH, 1);

    stage_objects_init(&objects, 0);
    assert_state(&objects, STAGE_PALETTE_WRITE_NORMAL, 0);
}

int main(void)
{
    test_initial_and_persistent_normal_state();
    test_damage_and_subsequent_restoration();
    test_repeated_damage_follows_selector();
    test_accumulated_damage_writes_once_from_both_selectors();
    test_initial_lethal_damage_does_not_write_palette();
    test_lethal_damage_during_pending_restoration();
    test_mixed_writes_use_core_order();
    test_destruction_restores_at_finishing_state();
    test_finishing_and_damage_follow_core_order();
    test_stage_reset();
    puts("stage palette write host tests: PASS");
    return 0;
}
