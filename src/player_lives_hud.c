#include "player_lives_hud.h"

bool player_lives_hud_frame_index(int lives, uint8_t *index_out)
{
    if (!index_out || lives < 0 || lives > 2) {
        return false;
    }
    *index_out = (uint8_t)lives;
    return true;
}

bool player_lives_hud_frame_geometry(uint8_t index, int *x_out, int *y_out,
                                     int *width_out, int *height_out)
{
    if (index >= PLAYER_LIVES_HUD_FRAME_COUNT || !x_out || !y_out ||
        !width_out || !height_out) {
        return false;
    }
    *x_out = PLAYER_LIVES_HUD_FRAME_X;
    *y_out = PLAYER_LIVES_HUD_FRAME_Y;
    *width_out = PLAYER_LIVES_HUD_FRAME_WIDTH;
    *height_out = PLAYER_LIVES_HUD_FRAME_HEIGHT;
    return true;
}

bool player_lives_hud_visible(const death_retry_lifecycle_t *lifecycle)
{
    uint8_t frame_index;

    return lifecycle && !lifecycle->game_over &&
           player_lives_hud_frame_index(lifecycle->lives, &frame_index);
}
