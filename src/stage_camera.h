#ifndef MMX4_STAGE_CAMERA_H
#define MMX4_STAGE_CAMERA_H

#include <stdint.h>

#define STAGE_CAMERA_VIEWPORT_WIDTH 320
#define STAGE_CAMERA_VIEWPORT_HEIGHT 240
#define STAGE_CAMERA_WORLD_Y 256
#define STAGE_CAMERA_FOLLOW_SCREEN_X 160
#define STAGE_CAMERA_WORLD_WIDTH 8192
#define STAGE_CAMERA_CORE_RELEASE_X 0x11C0
#define STAGE_CAMERA_BOUND_STEP 2
#define STAGE_CAMERA_VERTICAL_DEADBAND_TOP 96
#define STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM 192

typedef struct {
    int16_t x_min;
    int16_t x_max;
    int16_t y_min;
    int16_t y_max;
    int16_t target_min_x;
    int16_t target_max_x;
} stage_camera_trigger_t;

typedef struct {
    int16_t world_x;
    int16_t world_y;
    int16_t min_x;
    int16_t max_x;
    int16_t min_y;
    int16_t max_y;
    int16_t target_min_x;
    int16_t target_max_x;
    uint16_t viewport_width;
    uint16_t viewport_height;
    uint8_t substage;
    uint8_t checkpoint;
    uint8_t trigger_mask;
} stage_camera_t;

/* Initialize the original checkpoint-0 camera for the selected ST00 section. */
void stage_camera_init(stage_camera_t *camera, int substage);

/* Follow the player, process checkpoint/trigger regions, ease horizontal
 * bounds, and keep vertical movement inside the fixed stage envelope. */
void stage_camera_update(stage_camera_t *camera,
                         int player_center_world_x,
                         int player_world_y);

/* Apply the one-shot ST00_00 upper-bound release written by the large
 * destructible core.  Ordinary tracking and vertical bounds are unchanged. */
void stage_camera_release_after_core(stage_camera_t *camera);

int stage_camera_world_to_screen_x(const stage_camera_t *camera, int world_x);
int stage_camera_world_to_screen_y(const stage_camera_t *camera, int world_y);

#endif
