#include <assert.h>
#include <stdint.h>

#include "combat_effects.h"
#include "stage_objects.h"

static void test_original_explosion_tables(void)
{
    static const uint8_t blast_ids[COMBAT_BLAST_ANIMATION_STEPS] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
        0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x11,
    };
    static const uint8_t blast_ticks[COMBAT_BLAST_ANIMATION_STEPS] = {
        1, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        2, 2, 2, 3, 3, 4, 5, 6, 0x60,
    };
    static const uint8_t variant0_ids[] = {
        0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,
    };
    static const uint8_t variant0_ticks[] = { 2, 2, 2, 3, 4, 5, 6 };
    static const uint8_t variant1_ids[] = {
        0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20,
    };
    static const uint8_t variant1_ticks[] = { 4, 4, 4, 5, 6, 7, 7, 7 };

    assert(combat_effects_frame_count(0) == 7);
    assert(combat_effects_frame_count(1) == 8);
    for (int frame = 0; frame < 7; frame++) {
        assert(combat_effects_frame_id(0, frame) == variant0_ids[frame]);
        assert(combat_effects_frame_duration(0, frame) == variant0_ticks[frame]);
    }
    for (int frame = 0; frame < 8; frame++) {
        assert(combat_effects_frame_id(1, frame) == variant1_ids[frame]);
        assert(combat_effects_frame_duration(1, frame) == variant1_ticks[frame]);
    }
    assert(combat_effects_frame_count(2) == 0);
    assert(combat_effects_frame_id(2, 0) == 0);
    for (int frame = 0; frame < COMBAT_BLAST_ANIMATION_STEPS; frame++) {
        assert(combat_effects_blast_frame_id((uint8_t)frame) == blast_ids[frame]);
        assert(combat_effects_blast_frame_duration((uint8_t)frame) ==
               blast_ticks[frame]);
    }
    assert(combat_effects_blast_frame_id(COMBAT_BLAST_ANIMATION_STEPS) == 0);
}

static void test_bounded_world_effect_pool(void)
{
    combat_effect_system_t effects;

    combat_effects_init(&effects);
    for (int index = 0; index < COMBAT_EFFECT_CAPACITY / 2; index++) {
        assert(combat_effects_spawn_explosion(&effects,
                                              (int16_t)(100 + index), 200,
                                              (uint8_t)(index & 1)));
    }
    assert(!combat_effects_spawn_explosion(&effects, 0, 0, 0));
    assert(effects.dropped_spawns == 1);
    assert(combat_effects_instance(&effects, -1) == NULL);
    assert(combat_effects_instance(&effects, COMBAT_EFFECT_CAPACITY) == NULL);
    for (int tick = 0; tick < 256; tick++) {
        combat_effects_update(&effects);
    }
    for (int index = 0; index < COMBAT_EFFECT_CAPACITY; index++) {
        assert(!combat_effects_instance(&effects, index)->active);
    }
}

static void test_production_render_path_submits_blast_then_smoke(void)
{
    combat_effect_system_t effects;
    combat_effect_draw_item_t items[COMBAT_EFFECT_CAPACITY];
    size_t count;

    combat_effects_init(&effects);
    assert(combat_effects_spawn_explosion(&effects, 123, 456, 1));
    count = combat_effects_build_render_list(
        &effects, items, COMBAT_EFFECT_CAPACITY);
    assert(count == 2);
    assert(items[0].kind == COMBAT_EFFECT_KIND_BLAST);
    assert(items[0].frame_id == 0x00);
    assert(items[0].world_x == 123 && items[0].world_y == 456);
    assert(items[1].kind == COMBAT_EFFECT_KIND_SMOKE);
    assert(items[1].frame_id == 0x19);
    assert(items[1].serial == items[0].serial);

    combat_effects_update(&effects);
    count = combat_effects_build_render_list(
        &effects, items, COMBAT_EFFECT_CAPACITY);
    assert(count == 2);
    assert(items[0].kind == COMBAT_EFFECT_KIND_BLAST);
    assert(items[0].frame_id == 0x01);
    assert(items[1].kind == COMBAT_EFFECT_KIND_SMOKE);
    assert(items[1].frame_id == 0x19);
}

static void test_destruction_event_is_world_space_and_bounded(void)
{
    stage_objects_t objects;
    stage_asset_t stage = { 0 };
    stage_visual_event_t event;
    combat_attack_t attack = {
        .x = 1736,
        .y = 408,
        .local_box = { -8, -8, 16, 16 },
        .weapon_id = 0x12,
        .token = 900,
        .consumes_on_hit = true,
    };

    stage_objects_init(&objects, 0);
    while (objects.cores[1].hurtbox.hp > 0) {
        attack.token++;
        assert(stage_objects_apply_attack(&objects, &stage, &attack));
    }
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);
    stage_objects_simulation_tick(&objects);
    stage_objects_update(&objects, &stage);
    assert(stage_objects_pop_visual_event(&objects, &event));
    assert(event.type == STAGE_VISUAL_EVENT_EXPLOSION);
    assert(event.variant < COMBAT_EXPLOSION_VARIANT_COUNT);
    assert(event.world_x >= objects.cores[1].world_x - 0x20);
    assert(event.world_x <= objects.cores[1].world_x + 0x20);
    assert(event.world_y >= objects.cores[1].world_y - 0x30);
    assert(event.world_y <= objects.cores[1].world_y + 0x30);
    assert(!stage_objects_pop_visual_event(&objects, &event));
}

static void test_consecutive_core_destruction_events(void)
{
    stage_objects_t objects;
    stage_asset_t stage = { 0 };
    stage_visual_event_t event;
    uint32_t token = 1000;
    int event_count = 0;

    stage_objects_init(&objects, 0);
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        while (objects.cores[index].hurtbox.hp > 0) {
            combat_attack_t attack = {
                .x = objects.cores[index].world_x,
                .y = objects.cores[index].world_y,
                .local_box = { -40, -100, 80, 200 },
                .weapon_id = 0x12,
                .token = token++,
                .consumes_on_hit = true,
            };
            assert(stage_objects_apply_attack(&objects, &stage, &attack));
        }
    }
    stage_objects_simulation_tick(&objects);
    stage_objects_update(&objects, &stage);
    while (stage_objects_pop_visual_event(&objects, &event)) {
        int core_index = event_count;
        int y_range = core_index == 0 ? 0x70 : 0x30;
        assert(event.type == STAGE_VISUAL_EVENT_EXPLOSION);
        assert(event.variant == (uint8_t)((event_count & 1) ^ 1));
        assert(event.world_x >= objects.cores[core_index].world_x - 0x20);
        assert(event.world_x <= objects.cores[core_index].world_x + 0x20);
        assert(event.world_y >= objects.cores[core_index].world_y - y_range);
        assert(event.world_y <= objects.cores[core_index].world_y + y_range);
        event_count++;
    }
    assert(event_count == ST00_DESTRUCTIBLE_CORE_COUNT);
}

int main(void)
{
    test_original_explosion_tables();
    test_bounded_world_effect_pool();
    test_production_render_path_submits_blast_then_smoke();
    test_destruction_event_is_world_space_and_bounded();
    test_consecutive_core_destruction_events();
    return 0;
}
