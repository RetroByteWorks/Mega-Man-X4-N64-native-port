#ifndef MMX4_PLAYER_HEALTH_HUD_H
#define MMX4_PLAYER_HEALTH_HUD_H

#include <stdbool.h>
#include <stdint.h>

#include "player_health.h"

/* PS1 D_800F3124[0] and func_80025588 geometry.  The player gauge is a
 * screen-space primitive, not a world sprite. */
#define PLAYER_HEALTH_HUD_X 0x16
#define PLAYER_HEALTH_HUD_WIDTH 6
#define PLAYER_HEALTH_HUD_BOTTOM 0x4F
#define PLAYER_HEALTH_HUD_FRAME_COUNT 9

typedef enum {
    PLAYER_HEALTH_HUD_COLOR_NORMAL = 0,
    PLAYER_HEALTH_HUD_COLOR_LOW = 1,
    PLAYER_HEALTH_HUD_COLOR_DRAIN = 2,
} player_health_hud_color_t;

typedef struct {
    int x0;
    int x1;
    int max_top;
    int filled_top;
    int bottom;
    uint8_t max_hp;
    uint8_t current_hp;
    uint8_t filled_height;
    uint8_t empty_height;
    player_health_hud_color_t fill_color;
} player_health_hud_geometry_t;

bool player_health_hud_geometry(
    const player_health_state_t *health,
    player_health_hud_geometry_t *geometry_out);

/* The PS1 selects frames 0x45..0x4D with
 * (max_hp - 0x20) / 2.  These helpers keep the source descriptor geometry
 * independent from the runtime sprite loader. */
bool player_health_hud_frame_index(uint8_t max_hp, uint8_t *index_out);
bool player_health_hud_frame_geometry(uint8_t index, int *x_out, int *y_out,
                                      int *width_out, int *height_out);

#endif
