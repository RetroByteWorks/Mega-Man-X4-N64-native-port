#ifndef MMX4_PLAYER_LIVES_HUD_H
#define MMX4_PLAYER_LIVES_HUD_H

#include <stdbool.h>
#include <stdint.h>

#include "death_retry_lifecycle.h"

/* PS1 func_80025188(1, engine_obj.player_lives + 0x3B), with
 * D_800F30F4[1] = (0x27, 0x58).  The packaged sprite is the descriptor
 * bounds cropped to 16x16, so its screen-space origin is (39 - 8, 88 - 8). */
#define PLAYER_LIVES_HUD_FIRST_FRAME 0x3B
#define PLAYER_LIVES_HUD_LAST_FRAME 0x3D
#define PLAYER_LIVES_HUD_FRAME_COUNT 3
#define PLAYER_LIVES_HUD_ORIGIN_X 0x27
#define PLAYER_LIVES_HUD_ORIGIN_Y 0x58
#define PLAYER_LIVES_HUD_FRAME_X 31
#define PLAYER_LIVES_HUD_FRAME_Y 80
#define PLAYER_LIVES_HUD_FRAME_WIDTH 16
#define PLAYER_LIVES_HUD_FRAME_HEIGHT 16

bool player_lives_hud_frame_index(int lives, uint8_t *index_out);
bool player_lives_hud_frame_geometry(uint8_t index, int *x_out, int *y_out,
                                     int *width_out, int *height_out);
bool player_lives_hud_visible(const death_retry_lifecycle_t *lifecycle);

#endif
