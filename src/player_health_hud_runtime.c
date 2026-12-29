#include "player_health_hud_runtime.h"

#include <stdio.h>

#include "sprite_ownership.h"

static color_t player_health_hud_runtime_color(
    player_health_hud_color_t color)
{
    switch (color) {
    case PLAYER_HEALTH_HUD_COLOR_LOW:
        /* PS1 D_800F312C[1] = 0x33BF, expanded from RGB555. */
        return RGBA32(255, 235, 99, 255);
    case PLAYER_HEALTH_HUD_COLOR_DRAIN:
        /* PS1 D_800F312C[2] = 0x0898, expanded from RGB555. */
        return RGBA32(197, 33, 16, 255);
    case PLAYER_HEALTH_HUD_COLOR_NORMAL:
    default:
        /* PS1 D_800F312C[0] = 0x2341, expanded from RGB555. */
        return RGBA32(8, 212, 66, 255);
    }
}

void player_health_hud_runtime_init(
    player_health_hud_runtime_t *runtime, uint8_t health_character)
{
    if (!runtime) {
        return;
    }
    *runtime = (player_health_hud_runtime_t){ 0 };

    const char *root = health_character == PLAYER_HEALTH_CHARACTER_ZERO
        ? "rom:/hud/player_health/zero"
        : "rom:/hud/player_health";
    for (uint8_t frame_index = 0;
         frame_index < PLAYER_HEALTH_HUD_FRAME_COUNT; frame_index++) {
        char path[64];
        int frame_x;
        int frame_y;
        int frame_width;
        int frame_height;

        snprintf(path, sizeof(path), "%s/frame_%02X.sprite", root,
                 0x45u + frame_index);
        runtime->frame_sprites[frame_index] = sprite_load(path);
        if (!player_health_hud_frame_geometry(
                frame_index, &frame_x, &frame_y, &frame_width, &frame_height) ||
            !runtime->frame_sprites[frame_index] ||
            runtime->frame_sprites[frame_index]->width != frame_width ||
            runtime->frame_sprites[frame_index]->height != frame_height) {
            sprite_free_and_clear(&runtime->frame_sprites[frame_index]);
        }
        (void)frame_x;
        (void)frame_y;
    }
}

void player_health_hud_runtime_draw(
    const player_health_hud_runtime_t *runtime,
    const player_health_state_t *health)
{
    player_health_hud_geometry_t geometry;
    uint8_t frame_index;
    int frame_x;
    int frame_y;
    int frame_width;
    int frame_height;

    if (!runtime || !player_health_hud_geometry(health, &geometry)) {
        return;
    }

    /* The composed CI4 sprite has descriptor bounds cropped out, so its draw
     * origin is the exact source screen-space bounds. Submit it before the
     * solid meter fill to preserve the existing layering. */
    if (player_health_hud_frame_index(geometry.max_hp, &frame_index) &&
        player_health_hud_frame_geometry(frame_index, &frame_x, &frame_y,
                                         &frame_width, &frame_height) &&
        runtime->frame_sprites[frame_index] &&
        runtime->frame_sprites[frame_index]->width == frame_width &&
        runtime->frame_sprites[frame_index]->height == frame_height) {
        rdpq_set_mode_standard();
        rdpq_mode_tlut(TLUT_RGBA16);
        rdpq_mode_alphacompare(1);
        rdpq_sprite_blit(runtime->frame_sprites[frame_index],
                         frame_x, frame_y, NULL);
    }

    if (geometry.filled_height != 0) {
        rdpq_set_mode_fill(player_health_hud_runtime_color(
            geometry.fill_color));
        rdpq_fill_rectangle(geometry.x0, geometry.filled_top,
                            geometry.x1, geometry.bottom);
    }
    rdpq_set_mode_standard();
}

void player_health_hud_runtime_cleanup(player_health_hud_runtime_t *runtime)
{
    if (!runtime) {
        return;
    }
    for (uint8_t frame_index = 0;
         frame_index < PLAYER_HEALTH_HUD_FRAME_COUNT; frame_index++) {
        sprite_free_and_clear(&runtime->frame_sprites[frame_index]);
    }
}
