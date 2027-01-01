#ifndef MMX4_STAGE_PALETTE_ANIMATOR_H
#define MMX4_STAGE_PALETTE_ANIMATOR_H

#include <stdbool.h>
#include <stdint.h>

#include "stage_renderer.h"

#ifndef STAGE_PALETTE_ANIMATION_DIAGNOSTICS
#define STAGE_PALETTE_ANIMATION_DIAGNOSTICS 0
#endif

#define STAGE_PALETTE_ANIMATOR_COUNT 10u
#define STAGE_PALETTE_ANIMATION_FRAME_BYTES 32u
#define STAGE_PALETTE_ANIMATION_FRAME_COUNT 91u
#define STAGE_PALETTE_ANIMATION_RESOURCE_BYTES 2912u

typedef struct {
    uint8_t first_frame;
    uint8_t last_frame;
    uint8_t target_bank;
    uint8_t timer_value;
} stage_palette_animator_definition_t;

typedef struct {
    uint8_t frame;
    uint8_t timer;
} stage_palette_animator_state_t;

typedef struct {
    stage_renderer_t *renderer;
    uint8_t *resource;
    uint32_t resource_size;
    stage_palette_animator_state_t states[STAGE_PALETTE_ANIMATOR_COUNT];
    bool initialized;
} stage_palette_animator_t;

/* Load and initialize the original ST00_00 animator frames from DFS. */
bool stage_palette_animator_init(stage_palette_animator_t *animator,
                                 stage_renderer_t *renderer);

/* Advance each animator once; call once per simulation tick. */
void stage_palette_animator_update(stage_palette_animator_t *animator);

/* Restore initial animation cursors and palette contents without unloading
 * the immutable animation resource. */
void stage_palette_animator_reset(stage_palette_animator_t *animator);

/* Release the raw SP_ARC_30 resource. */
void stage_palette_animator_shutdown(stage_palette_animator_t *animator);

#endif
