#include "player_lives_hud_runtime.h"

#include <stdio.h>

#include "sprite_ownership.h"

void player_lives_hud_runtime_init(
    player_lives_hud_runtime_t *runtime, uint8_t health_character)
{
    if (!runtime) {
        return;
    }
    *runtime = (player_lives_hud_runtime_t){ 0 };

    const char *root = health_character == PLAYER_HEALTH_CHARACTER_ZERO
        ? "rom:/hud/player_lives/zero"
        : "rom:/hud/player_lives";
    for (uint8_t frame_index = 0;
         frame_index < PLAYER_LIVES_HUD_FRAME_COUNT; frame_index++) {
        char path[64];
        int frame_x;
        int frame_y;
        int frame_width;
        int frame_height;

        snprintf(path, sizeof(path), "%s/frame_%02X.sprite", root,
                 PLAYER_LIVES_HUD_FIRST_FRAME + frame_index);
        runtime->frame_sprites[frame_index] = sprite_load(path);
        if (!player_lives_hud_frame_geometry(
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

void player_lives_hud_runtime_draw(
    const player_lives_hud_runtime_t *runtime,
    const death_retry_lifecycle_t *lifecycle)
{
    uint8_t frame_index;
    int frame_x;
    int frame_y;
    int frame_width;
    int frame_height;

    if (!runtime || !player_lives_hud_visible(lifecycle) ||
        !player_lives_hud_frame_index(lifecycle->lives, &frame_index) ||
        !player_lives_hud_frame_geometry(frame_index, &frame_x, &frame_y,
                                         &frame_width, &frame_height) ||
        !runtime->frame_sprites[frame_index] ||
        runtime->frame_sprites[frame_index]->width != frame_width ||
        runtime->frame_sprites[frame_index]->height != frame_height) {
        return;
    }

    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    rdpq_sprite_blit(runtime->frame_sprites[frame_index],
                     frame_x, frame_y, NULL);
    rdpq_set_mode_standard();
}

void player_lives_hud_runtime_cleanup(player_lives_hud_runtime_t *runtime)
{
    if (!runtime) {
        return;
    }
    for (uint8_t frame_index = 0;
         frame_index < PLAYER_LIVES_HUD_FRAME_COUNT; frame_index++) {
        sprite_free_and_clear(&runtime->frame_sprites[frame_index]);
    }
}
