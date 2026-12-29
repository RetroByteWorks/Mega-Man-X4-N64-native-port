#ifndef MMX4_PLAYER_HEALTH_HUD_RUNTIME_H
#define MMX4_PLAYER_HEALTH_HUD_RUNTIME_H

#include <stdint.h>

#include <libdragon.h>

#include "player_health.h"
#include "player_health_hud.h"

typedef struct {
    sprite_t *frame_sprites[PLAYER_HEALTH_HUD_FRAME_COUNT];
} player_health_hud_runtime_t;

void player_health_hud_runtime_init(
    player_health_hud_runtime_t *runtime, uint8_t health_character);
void player_health_hud_runtime_draw(
    const player_health_hud_runtime_t *runtime,
    const player_health_state_t *health);
void player_health_hud_runtime_cleanup(player_health_hud_runtime_t *runtime);

#endif
