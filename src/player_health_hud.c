#include "player_health_hud.h"

static const int player_health_hud_frame_x[PLAYER_HEALTH_HUD_FRAME_COUNT] = {
    8, 8, 8, 8, 8, 8, 8, 8, 8,
};

static const int player_health_hud_frame_y[PLAYER_HEALTH_HUD_FRAME_COUNT] = {
    39, 37, 35, 33, 31, 29, 27, 25, 23,
};

static const int player_health_hud_frame_width[PLAYER_HEALTH_HUD_FRAME_COUNT] = {
    48, 48, 48, 48, 48, 48, 48, 48, 48,
};

static const int player_health_hud_frame_height[PLAYER_HEALTH_HUD_FRAME_COUNT] = {
    64, 66, 68, 70, 72, 74, 76, 78, 80,
};

bool player_health_hud_geometry(
    const player_health_state_t *health,
    player_health_hud_geometry_t *geometry_out)
{
    uint8_t max_hp;
    uint8_t current_hp;

    if (!health || !geometry_out) {
        return false;
    }
    max_hp = player_health_max(health);
    current_hp = player_health_current(health);
    if (max_hp == 0) {
        return false;
    }
    if (current_hp > max_hp) {
        current_hp = max_hp;
    }

    geometry_out->x0 = PLAYER_HEALTH_HUD_X;
    geometry_out->x1 = PLAYER_HEALTH_HUD_X + PLAYER_HEALTH_HUD_WIDTH;
    geometry_out->max_top = PLAYER_HEALTH_HUD_BOTTOM - max_hp;
    geometry_out->filled_top = PLAYER_HEALTH_HUD_BOTTOM - current_hp;
    geometry_out->bottom = PLAYER_HEALTH_HUD_BOTTOM;
    geometry_out->max_hp = max_hp;
    geometry_out->current_hp = current_hp;
    geometry_out->filled_height = current_hp;
    geometry_out->empty_height = (uint8_t)(max_hp - current_hp);
    geometry_out->fill_color = current_hp < (uint8_t)(max_hp / 3u)
        ? PLAYER_HEALTH_HUD_COLOR_LOW
        : PLAYER_HEALTH_HUD_COLOR_NORMAL;
    return true;
}

bool player_health_hud_frame_index(uint8_t max_hp, uint8_t *index_out)
{
    uint8_t index;

    if (!index_out || max_hp < PLAYER_HEALTH_STARTING_MAX_HP) {
        return false;
    }
    index = (uint8_t)((max_hp - PLAYER_HEALTH_STARTING_MAX_HP) / 2u);
    if (index >= PLAYER_HEALTH_HUD_FRAME_COUNT) {
        index = PLAYER_HEALTH_HUD_FRAME_COUNT - 1u;
    }
    *index_out = index;
    return true;
}

bool player_health_hud_frame_geometry(uint8_t index, int *x_out, int *y_out,
                                      int *width_out, int *height_out)
{
    if (index >= PLAYER_HEALTH_HUD_FRAME_COUNT || !x_out || !y_out ||
        !width_out || !height_out) {
        return false;
    }
    *x_out = player_health_hud_frame_x[index];
    *y_out = player_health_hud_frame_y[index];
    *width_out = player_health_hud_frame_width[index];
    *height_out = player_health_hud_frame_height[index];
    return true;
}
