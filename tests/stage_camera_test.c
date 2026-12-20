#include "stage_camera.h"

#include <assert.h>

static void test_initial_standing_position_is_stable(void)
{
    stage_camera_t camera;

    stage_camera_init(&camera, 0);
    stage_camera_update(&camera, 160, 401);
    assert(camera.world_y == STAGE_CAMERA_WORLD_Y);

    stage_camera_init(&camera, 1);
    stage_camera_update(&camera, 160, 417);
    assert(camera.world_y == STAGE_CAMERA_WORLD_Y);
}

static void test_deadband_boundaries(void)
{
    stage_camera_t camera;

    stage_camera_init(&camera, 0);
    stage_camera_update(&camera, 160, 256 +
                       STAGE_CAMERA_VERTICAL_DEADBAND_TOP);
    assert(camera.world_y == STAGE_CAMERA_WORLD_Y);
    stage_camera_update(&camera, 160, 256 +
                       STAGE_CAMERA_VERTICAL_DEADBAND_TOP - 1);
    assert(camera.world_y == STAGE_CAMERA_WORLD_Y - 1);

    stage_camera_init(&camera, 0);
    stage_camera_update(&camera, 160, 256 +
                       STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM);
    assert(camera.world_y == STAGE_CAMERA_WORLD_Y);
    stage_camera_update(&camera, 160, 256 +
                       STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM + 1);
    assert(camera.world_y == STAGE_CAMERA_WORLD_Y + 1);
}

static void test_fixed_vertical_bounds(void)
{
    stage_camera_t camera;

    stage_camera_init(&camera, 0);
    assert(camera.min_y == 0);
    assert(camera.max_y == 1808);

    stage_camera_update(&camera, 160, -100);
    assert(camera.world_y == camera.min_y);
    stage_camera_update(&camera, 160, 3000);
    assert(camera.world_y == camera.max_y);
}

static void test_vertical_follow_preserves_horizontal_camera_state(void)
{
    stage_camera_t camera;
    int initial_x;

    stage_camera_init(&camera, 0);
    stage_camera_update(&camera, 400, 401);
    initial_x = camera.world_x;
    stage_camera_update(&camera, 400, 449);
    assert(camera.world_x == initial_x);
    assert(camera.world_y == 257);
}

static void test_world_to_screen_y_uses_camera_origin(void)
{
    stage_camera_t camera;

    stage_camera_init(&camera, 0);
    stage_camera_update(&camera, 160, 449);
    assert(stage_camera_world_to_screen_y(&camera, 449) == 192);
}

int main(void)
{
    test_initial_standing_position_is_stable();
    test_deadband_boundaries();
    test_fixed_vertical_bounds();
    test_vertical_follow_preserves_horizontal_camera_state();
    test_world_to_screen_y_uses_camera_origin();
    return 0;
}
