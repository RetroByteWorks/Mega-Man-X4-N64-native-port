#include "stage_camera.h"
#include "stage_objects.h"

#include <assert.h>
#include <stddef.h>

bool stage_asset_apply_tile_effect(stage_asset_t *asset, uint8_t effect_id)
{
    (void)asset;
    (void)effect_id;
    return true;
}

static combat_attack_t core_attack(int core_index, uint32_t token)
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
        .weapon_id = 0x09,
        .consumes_on_hit = true,
    };
}

static void destroy_core(stage_objects_t *objects, int core_index,
                         int hit_count)
{
    for (int hit = 0; hit < hit_count; hit++) {
        combat_attack_t attack = core_attack(core_index,
                                             (uint32_t)hit + 1u);
        assert(stage_objects_apply_attack(objects, NULL, &attack));
    }
    for (int frame = 0; frame < 0x52; frame++) {
        stage_objects_simulation_tick(objects);
        stage_objects_update(objects, NULL);
    }
}

static void test_large_core_release_event(void)
{
    stage_objects_t objects;
    stage_camera_t camera;

    stage_objects_init(&objects, 0);
    stage_camera_init(&camera, 0);
    assert(camera.max_x == 2976);
    assert(camera.target_max_x == 2976);

    destroy_core(&objects, 0, 6);
    assert(objects.cores[0].state == STAGE_CORE_FINISHING);
    assert(objects.background_object_relocated);
    assert(camera.max_x == 2976);

    assert(stage_objects_take_background_relocation(&objects));
    stage_camera_release_after_core(&camera);
    assert(camera.max_x == STAGE_CAMERA_CORE_RELEASE_X);
    assert(camera.target_max_x == STAGE_CAMERA_CORE_RELEASE_X);
    assert(camera.min_x == 0);
    assert(camera.target_min_x == 0);
    assert(camera.min_y == 0);
    assert(camera.max_y == 1808);
    assert(!objects.background_object_relocated);
    assert(!stage_objects_take_background_relocation(&objects));

    stage_camera_update(&camera, 3200, 401);
    assert(camera.world_x > 2976);
}

static void test_smaller_core_does_not_release_camera(void)
{
    stage_objects_t objects;
    stage_camera_t camera;

    stage_objects_init(&objects, 0);
    stage_camera_init(&camera, 0);
    destroy_core(&objects, 1, 3);
    assert(objects.cores[1].state == STAGE_CORE_FINISHING);
    assert(!objects.background_object_relocated);
    assert(camera.max_x == 2976);
    assert(camera.target_max_x == 2976);
}

static void test_stage_reset_restores_camera_and_event_state(void)
{
    stage_objects_t objects;
    stage_camera_t camera;

    stage_objects_init(&objects, 0);
    stage_camera_init(&camera, 0);
    objects.background_object_relocated = true;
    assert(stage_objects_take_background_relocation(&objects));
    stage_camera_release_after_core(&camera);
    assert(camera.max_x == STAGE_CAMERA_CORE_RELEASE_X);

    stage_objects_init(&objects, 0);
    stage_camera_init(&camera, 0);
    assert(!objects.background_object_relocated);
    assert(camera.max_x == 2976);
    assert(camera.target_max_x == 2976);
    assert(camera.trigger_mask == 0);
}

int main(void)
{
    test_large_core_release_event();
    test_smaller_core_does_not_release_camera();
    test_stage_reset_restores_camera_and_event_state();
    return 0;
}
