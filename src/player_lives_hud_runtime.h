#ifndef MMX4_PLAYER_LIVES_HUD_RUNTIME_H
#define MMX4_PLAYER_LIVES_HUD_RUNTIME_H

#include <stdint.h>

#include <libdragon.h>

#include "death_retry_lifecycle.h"
#include "player_health.h"
#include "player_lives_hud.h"

typedef struct {
    sprite_t *frame_sprites[PLAYER_LIVES_HUD_FRAME_COUNT];
} player_lives_hud_runtime_t;

void player_lives_hud_runtime_init(
    player_lives_hud_runtime_t *runtime, uint8_t health_character);
void player_lives_hud_runtime_draw(
    const player_lives_hud_runtime_t *runtime,
    const death_retry_lifecycle_t *lifecycle);
void player_lives_hud_runtime_cleanup(player_lives_hud_runtime_t *runtime);

#endif
