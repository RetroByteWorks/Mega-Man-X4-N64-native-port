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
    int16_t target_min_y;
    int16_t target_max_y;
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
    /* Active and target vertical bounds mirror PS1 unk22/unk20 and
     * unk2A/unk28.  min_y/max_y remain the outer STG0 safety envelope. */
    int16_t active_min_y;
    int16_t active_max_y;
    int16_t target_min_y;
    int16_t target_max_y;
    int16_t player_checkpoint_y;
    int16_t player_reference_y;
    int16_t previous_player_world_y;
    uint16_t viewport_width;
    uint16_t viewport_height;
    uint8_t substage;
    uint8_t checkpoint;
    uint8_t trigger_mask;
    uint8_t player_reference_valid;
} stage_camera_t;

/* Initialize the original checkpoint-0 camera for the selected ST00 section. */
void stage_camera_init(stage_camera_t *camera, int substage);

/* Set the settled N64 physics Y used to convert the canvas top-left into the
 * PS1 player-origin coordinate.  This must be called after player spawn. */
void stage_camera_set_player_reference(stage_camera_t *camera,
                                       int settled_player_world_y);

/* Rebuild the active camera state for a PS1 retry checkpoint.  Live
 * checkpoint activation intentionally does not call this function. */
void stage_camera_reconstruct_checkpoint(stage_camera_t *camera,
                                         uint8_t checkpoint);

/* Return the PS1 player-origin X for a retry checkpoint. */
int stage_camera_checkpoint_player_x(const stage_camera_t *camera,
                                     uint8_t checkpoint);

/* Convert an N64 physics/canvas top-left Y into the PS1 player-origin Y. */
int stage_camera_player_origin_y(const stage_camera_t *camera,
                                int player_world_y);

/* Follow the player, process checkpoint/trigger regions, ease horizontal and
 * PS1 vertical bounds, and apply the vertical deadband plus active-bound
 * clamp inside the fixed STG0 envelope. */
void stage_camera_update(stage_camera_t *camera,
                         int player_center_world_x,
                         int player_world_y);

/* Apply the one-shot ST00_00 upper-bound release written by the large
 * destructible core.  Ordinary tracking and vertical bounds are unchanged. */
void stage_camera_release_after_core(stage_camera_t *camera);

int stage_camera_world_to_screen_x(const stage_camera_t *camera, int world_x);
int stage_camera_world_to_screen_y(const stage_camera_t *camera, int world_y);

#endif
