#ifndef MMX4_STAGE_ENEMY_FRAMEBUFFER_DIAGNOSTIC_H
#define MMX4_STAGE_ENEMY_FRAMEBUFFER_DIAGNOSTIC_H

#include <stdbool.h>

#include <libdragon.h>

#include "render_queue.h"
#include "stage_camera.h"
#include "stage_enemy_static.h"

void stage_enemy_framebuffer_diagnostic_begin_frame(
    surface_t *display_surface, const stage_enemy_static_t *enemy,
    int camera_world_x, int camera_world_y);

void stage_enemy_framebuffer_diagnostic_enemy_emitted(
    const render_queue_item_t *item);

bool stage_enemy_framebuffer_diagnostic_skip_post_player(void);

void stage_enemy_framebuffer_diagnostic_end_frame(void);

bool stage_enemy_framebuffer_diagnostic_freeze_environment(void);

void stage_enemy_framebuffer_diagnostic_freeze_scene(
    stage_camera_t *camera, int *player_x_fp, int *player_y_fp,
    int16_t *previous_camera_x, int16_t *previous_camera_y,
    int16_t *current_camera_x, int16_t *current_camera_y,
    bool *camera_interpolation_valid);

#endif
