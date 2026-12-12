#include "combat_effects.h"

#include <string.h>

static const uint8_t explosion_frame_ids[COMBAT_EXPLOSION_VARIANT_COUNT]
                                        [COMBAT_EXPLOSION_MAX_FRAMES] = {
    { 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x00 },
    { 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20 },
};

static const uint8_t explosion_frame_durations[COMBAT_EXPLOSION_VARIANT_COUNT]
                                               [COMBAT_EXPLOSION_MAX_FRAMES] = {
    { 2, 2, 2, 3, 4, 5, 6, 0 },
    { 4, 4, 4, 5, 6, 7, 7, 7 },
};

/* visual_04_blast.c: the final frame 0x11 is held for 0x60 ticks. */
static const uint8_t blast_frame_ids[COMBAT_BLAST_ANIMATION_STEPS] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
    0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x11,
};

static const uint8_t blast_frame_durations[COMBAT_BLAST_ANIMATION_STEPS] = {
    1, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 3, 3, 4, 5, 6, 0x60,
};

static void initialize_instance(combat_effect_instance_t *instance,
                                combat_effect_kind_t kind,
                                uint8_t variant,
                                int16_t world_x, int16_t world_y,
                                uint32_t serial)
{
    *instance = (combat_effect_instance_t){
        .active = true,
        .kind = (uint8_t)kind,
        .variant = variant,
        .frame = 0,
        .ticks_remaining = kind == COMBAT_EFFECT_KIND_BLAST
            ? blast_frame_durations[0]
            : explosion_frame_durations[variant][0],
        .world_x = world_x,
        .world_y = world_y,
        .serial = serial,
    };
}

void combat_effects_init(combat_effect_system_t *effects)
{
    if (!effects) {
        return;
    }
    memset(effects, 0, sizeof(*effects));
    effects->next_serial = 1;
}

bool combat_effects_spawn_explosion(combat_effect_system_t *effects,
                                    int16_t world_x, int16_t world_y,
                                    uint8_t variant)
{
    int blast_index = -1;
    int smoke_index = -1;

    if (!effects || variant >= COMBAT_EXPLOSION_VARIANT_COUNT) {
        return false;
    }
    for (int index = 0; index < COMBAT_EFFECT_CAPACITY; index++) {
        if (effects->instances[index].active) {
            continue;
        }
        if (blast_index < 0) {
            blast_index = index;
        } else {
            smoke_index = index;
            break;
        }
    }
    if (blast_index < 0 || smoke_index < 0) {
        effects->dropped_spawns++;
        return false;
    }

    uint32_t serial = effects->next_serial++;
    initialize_instance(&effects->instances[blast_index],
                        COMBAT_EFFECT_KIND_BLAST, variant,
                        world_x, world_y, serial);
    initialize_instance(&effects->instances[smoke_index],
                        COMBAT_EFFECT_KIND_SMOKE, variant,
                        world_x, world_y, serial);
    return true;
}

void combat_effects_update(combat_effect_system_t *effects)
{
    if (!effects) {
        return;
    }
    for (int index = 0; index < COMBAT_EFFECT_CAPACITY; index++) {
        combat_effect_instance_t *instance = &effects->instances[index];
        uint8_t frame_count;
        if (!instance->active) {
            continue;
        }
        if (instance->ticks_remaining > 1) {
            instance->ticks_remaining--;
            continue;
        }
        frame_count = instance->kind == COMBAT_EFFECT_KIND_BLAST
            ? COMBAT_BLAST_ANIMATION_STEPS
            : combat_effects_frame_count(instance->variant);
        if ((uint8_t)(instance->frame + 1u) >= frame_count) {
            instance->active = false;
            continue;
        }
        instance->frame++;
        instance->ticks_remaining = instance->kind == COMBAT_EFFECT_KIND_BLAST
            ? combat_effects_blast_frame_duration(instance->frame)
            : combat_effects_frame_duration(instance->variant,
                                            instance->frame);
    }
}

const combat_effect_instance_t *combat_effects_instance(
    const combat_effect_system_t *effects, int index)
{
    if (!effects || index < 0 || index >= COMBAT_EFFECT_CAPACITY) {
        return NULL;
    }
    return &effects->instances[index];
}

uint8_t combat_effects_frame_count(uint8_t variant)
{
    return variant < COMBAT_EXPLOSION_VARIANT_COUNT
        ? (variant == 0 ? 7 : 8) : 0;
}

uint8_t combat_effects_frame_id(uint8_t variant, uint8_t frame)
{
    if (variant >= COMBAT_EXPLOSION_VARIANT_COUNT ||
        frame >= combat_effects_frame_count(variant)) {
        return 0;
    }
    return explosion_frame_ids[variant][frame];
}

uint8_t combat_effects_frame_duration(uint8_t variant, uint8_t frame)
{
    if (variant >= COMBAT_EXPLOSION_VARIANT_COUNT ||
        frame >= combat_effects_frame_count(variant)) {
        return 0;
    }
    return explosion_frame_durations[variant][frame];
}

uint8_t combat_effects_blast_frame_id(uint8_t frame)
{
    return frame < COMBAT_BLAST_ANIMATION_STEPS
        ? blast_frame_ids[frame] : 0;
}

uint8_t combat_effects_blast_frame_duration(uint8_t frame)
{
    return frame < COMBAT_BLAST_ANIMATION_STEPS
        ? blast_frame_durations[frame] : 0;
}

size_t combat_effects_build_render_list(
    const combat_effect_system_t *effects,
    combat_effect_draw_item_t *items, size_t capacity)
{
    size_t count = 0;

    if (!effects || !items || capacity == 0) {
        return 0;
    }
    /* The PS1 visual pass submits blast objects before later smoke objects. */
    for (uint8_t kind = COMBAT_EFFECT_KIND_BLAST;
         kind <= COMBAT_EFFECT_KIND_SMOKE; kind++) {
        for (size_t index = 0; index < COMBAT_EFFECT_CAPACITY; index++) {
            const combat_effect_instance_t *instance = &effects->instances[index];
            if (!instance->active || instance->kind != kind) {
                continue;
            }
            if (count >= capacity) {
                return count;
            }
            items[count++] = (combat_effect_draw_item_t){
                .kind = kind,
                .variant = instance->variant,
                .frame_id = kind == COMBAT_EFFECT_KIND_BLAST
                    ? combat_effects_blast_frame_id(instance->frame)
                    : combat_effects_frame_id(instance->variant,
                                              instance->frame),
                .instance_index = (uint16_t)index,
                .serial = instance->serial,
                .world_x = instance->world_x,
                .world_y = instance->world_y,
            };
        }
    }
    return count;
}
