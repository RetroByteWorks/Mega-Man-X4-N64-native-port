#include "stage_objects.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool stage_asset_apply_tile_effect(stage_asset_t *asset, uint8_t effect_id)
{
    (void)asset;
    (void)effect_id;
    return true;
}

static combat_attack_t lethal_attack(uint32_t token, int x, int y)
{
    return (combat_attack_t){
        .x = x,
        .y = y,
        .local_box = { -10, -6, 0x12, 0x0B },
        .token = token,
        .weapon_id = 0x00,
        .consumes_on_hit = true,
    };
}

static void arm_core_for_lethal_hit(stage_objects_t *objects, int index)
{
    objects->cores[index].hurtbox.hp = 3;
}

static unsigned visual_event_count(const stage_objects_t *objects)
{
    stage_objects_t copy = *objects;
    stage_visual_event_t event;
    unsigned count = 0;
    while (stage_objects_pop_visual_event(&copy, &event)) {
        count++;
    }
    return count;
}

static stage_objects_t run_destruction_ticks(unsigned ticks_per_render,
                                             unsigned simulation_ticks)
{
    stage_objects_t objects;
    combat_attack_t attack;
    stage_objects_init(&objects, 0);
    arm_core_for_lethal_hit(&objects, 1);
    attack = lethal_attack(23, objects.cores[1].world_x,
                           objects.cores[1].world_y);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    stage_objects_update(&objects, NULL);

    for (unsigned tick = 0; tick < simulation_ticks; tick++) {
        stage_objects_simulation_tick(&objects);
        if (((tick + 1u) % ticks_per_render) == 0) {
            stage_objects_update(&objects, NULL);
        }
    }
    return objects;
}

static void test_fixed_clock_is_render_rate_independent(void)
{
    stage_objects_t one_tick_render = run_destruction_ticks(1, 12);
    stage_objects_t four_tick_render = run_destruction_ticks(4, 12);
    const stage_destructible_core_t *one = &one_tick_render.cores[1];
    const stage_destructible_core_t *four = &four_tick_render.cores[1];

    assert(one->state == STAGE_CORE_DESTROYED);
    assert(four->state == STAGE_CORE_DESTROYED);
    assert(one->destruction_timer == 18);
    assert(four->destruction_timer == 18);
    assert(one->destruction_events == four->destruction_events);
    assert(one->debris_events == four->debris_events);
    assert(one->sound_events == four->sound_events);
    assert(one_tick_render.effect_frame_counter ==
           four_tick_render.effect_frame_counter);
    assert(visual_event_count(&one_tick_render) ==
           visual_event_count(&four_tick_render));
}

static void test_lethal_entry_is_not_consumed_by_outer_update(void)
{
    stage_objects_t objects;
    combat_attack_t attack;
    stage_visual_event_t event;
    stage_objects_init(&objects, 0);
    arm_core_for_lethal_hit(&objects, 1);
    attack = lethal_attack(23, objects.cores[1].world_x,
                           objects.cores[1].world_y);

    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    assert(objects.cores[1].hurtbox.hp == 0);
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);
    assert(objects.cores[1].destruction_timer == 0x1E);
    assert(!stage_objects_apply_attack(&objects, NULL, &attack));
    stage_objects_update(&objects, NULL);
    assert(objects.cores[1].destruction_timer == 0x1E);
    assert(objects.cores[1].destruction_events == 0);
    assert(!stage_objects_pop_visual_event(&objects, &event));

    stage_objects_simulation_tick(&objects);
    assert(objects.cores[1].destruction_timer == 0x1D);
    assert(objects.cores[1].destruction_events == 1);
    assert(stage_objects_pop_visual_event(&objects, &event));
    assert(event.type == STAGE_VISUAL_EVENT_EXPLOSION);
}

static void test_destruction_completion_and_camera_event(void)
{
    stage_objects_t objects;
    combat_attack_t attack;
    stage_objects_init(&objects, 0);
    arm_core_for_lethal_hit(&objects, 1);
    attack = lethal_attack(31, objects.cores[1].world_x,
                           objects.cores[1].world_y);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    stage_objects_update(&objects, NULL);

    for (unsigned tick = 0; tick < 30; tick++) {
        stage_objects_simulation_tick(&objects);
    }
    assert(objects.cores[1].destruction_timer == 0);
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);
    stage_objects_simulation_tick(&objects);
    assert(objects.cores[1].state == STAGE_CORE_FINISHING);

    stage_objects_init(&objects, 0);
    arm_core_for_lethal_hit(&objects, 0);
    attack = lethal_attack(32, objects.cores[0].world_x,
                           objects.cores[0].world_y);
    assert(stage_objects_apply_attack(&objects, NULL, &attack));
    for (unsigned tick = 0; tick < 80; tick++) {
        stage_objects_simulation_tick(&objects);
    }
    assert(objects.cores[0].destruction_timer == 0);
    assert(objects.cores[0].state == STAGE_CORE_DESTROYED);
    stage_objects_simulation_tick(&objects);
    assert(objects.cores[0].state == STAGE_CORE_FINISHING);
    assert(stage_objects_take_background_relocation(&objects));
    assert(!stage_objects_take_background_relocation(&objects));
}

int main(void)
{
    test_fixed_clock_is_render_rate_independent();
    test_lethal_entry_is_not_consumed_by_outer_update();
    test_destruction_completion_and_camera_event();
    return 0;
}
