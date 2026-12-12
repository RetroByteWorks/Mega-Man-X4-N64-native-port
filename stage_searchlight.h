#ifndef MMX4_STAGE_SEARCHLIGHT_H
#define MMX4_STAGE_SEARCHLIGHT_H

#include <stdbool.h>
#include <stdint.h>

/* The first searchlight pass is intentionally fixed to the ST00_00 opening
 * camera.  These origins match the initial PS1 background-object positions;
 * keep them public so the later parallax/camera pass can replace them. */
#define STAGE_SEARCHLIGHT_VIEWPORT_WIDTH 320u
#define STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT 240u
#define STAGE_SEARCHLIGHT_DEFAULT_ORIGIN_X 20
#define STAGE_SEARCHLIGHT_DEFAULT_ORIGIN_Y 256

typedef struct {
    int16_t origin_x;
    int16_t origin_y;
    uint8_t visible_count;
    bool diagnostics_logged;
    bool initialized;
} stage_searchlight_t;

void stage_searchlight_init(stage_searchlight_t *searchlight);

/* Preserve the fixed approximation's initial offset while moving it with the
 * shared stage camera once the player begins scrolling. */
void stage_searchlight_set_camera(stage_searchlight_t *searchlight,
                                  int16_t camera_world_x,
                                  int16_t camera_world_y);

/* Draw the fixed ST00_00 searchlights after the tiled background and before
 * the player render queue. */
void stage_searchlight_draw(stage_searchlight_t *searchlight);

#endif
