#ifndef MMX4_COMBAT_EFFECTS_H
#define MMX4_COMBAT_EFFECTS_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#define COMBAT_EFFECT_CAPACITY 96
#define COMBAT_EXPLOSION_VARIANT_COUNT 2
#define COMBAT_EXPLOSION_MAX_FRAMES 8
#define COMBAT_BLAST_FRAME_COUNT 18
#define COMBAT_BLAST_ANIMATION_STEPS 19

typedef enum {
    COMBAT_EFFECT_KIND_BLAST = 0,
    COMBAT_EFFECT_KIND_SMOKE = 1,
} combat_effect_kind_t;

typedef struct {
    bool active;
    uint8_t kind;
    uint8_t variant;
    uint8_t frame;
    uint8_t ticks_remaining;
    int16_t world_x;
    int16_t world_y;
    uint32_t serial;
} combat_effect_instance_t;

typedef struct {
    uint8_t kind;
    uint8_t variant;
    uint8_t frame_id;
    uint16_t instance_index;
    uint32_t serial;
    int16_t world_x;
    int16_t world_y;
} combat_effect_draw_item_t;

typedef struct {
    combat_effect_instance_t instances[COMBAT_EFFECT_CAPACITY];
    uint32_t next_serial;
    uint32_t dropped_spawns;
} combat_effect_system_t;

void combat_effects_init(combat_effect_system_t *effects);

/* One destruction spawns independent PS1 blast and smoke visual objects. */
bool combat_effects_spawn_explosion(combat_effect_system_t *effects,
                                    int16_t world_x, int16_t world_y,
                                    uint8_t variant);

void combat_effects_update(combat_effect_system_t *effects);

const combat_effect_instance_t *combat_effects_instance(
    const combat_effect_system_t *effects, int index);

uint8_t combat_effects_frame_count(uint8_t variant);
uint8_t combat_effects_frame_id(uint8_t variant, uint8_t frame);
uint8_t combat_effects_frame_duration(uint8_t variant, uint8_t frame);

uint8_t combat_effects_blast_frame_id(uint8_t frame);
uint8_t combat_effects_blast_frame_duration(uint8_t frame);

size_t combat_effects_build_render_list(
    const combat_effect_system_t *effects,
    combat_effect_draw_item_t *items, size_t capacity);

#endif
