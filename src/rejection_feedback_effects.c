#include "rejection_feedback_effects.h"

#include <string.h>

/* D_8011B430: preserve the original six entries, including the duration-96
 * terminal entry.  The final relative_step=-1 entry is a destruction
 * sentinel; its duration is metadata and is not a visible hold. */
static const uint8_t rejection_frame_ids[REJECTION_FEEDBACK_ANIMATION_STEPS] = {
    0x0E, 0x0F, 0x10, 0x11, 0x12, 0x12,
};

static const uint8_t rejection_frame_durations[
    REJECTION_FEEDBACK_ANIMATION_STEPS] = { 1, 1, 1, 1, 1, 96 };

static const int8_t rejection_frame_relative_steps[
    REJECTION_FEEDBACK_ANIMATION_STEPS] = { 1, 1, 1, 1, 1, -1 };

static bool rejection_feedback_is_terminal_step(uint8_t step)
{
    return step < REJECTION_FEEDBACK_ANIMATION_STEPS &&
           rejection_frame_relative_steps[step] < 0;
}

void rejection_feedback_effects_init(
    rejection_feedback_effect_system_t *effects)
{
    if (effects) {
        memset(effects, 0, sizeof(*effects));
    }
}

bool rejection_feedback_effects_spawn(
    rejection_feedback_effect_system_t *effects, int16_t world_x,
    int16_t world_y, bool facing_left)
{
    if (!effects) {
        return false;
    }
    for (uint32_t index = 0; index < REJECTION_FEEDBACK_EFFECT_CAPACITY;
         index++) {
        rejection_feedback_effect_t *effect = &effects->instances[index];
        if (effect->active) {
            continue;
        }
        effects->next_serial++;
        *effect = (rejection_feedback_effect_t){
            .active = true,
            .facing_left = facing_left,
            .step = 0,
            .ticks_remaining = rejection_frame_durations[0],
            .world_x = world_x,
            .world_y = world_y,
            .serial = effects->next_serial,
        };
        return true;
    }
    effects->dropped_spawns++;
    return false;
}

void rejection_feedback_effects_update(
    rejection_feedback_effect_system_t *effects)
{
    if (!effects) {
        return;
    }
    for (uint32_t index = 0; index < REJECTION_FEEDBACK_EFFECT_CAPACITY;
         index++) {
        rejection_feedback_effect_t *effect = &effects->instances[index];
        if (!effect->active || effect->ticks_remaining == 0) {
            continue;
        }
        effect->ticks_remaining--;
        if (effect->ticks_remaining != 0) {
            continue;
        }
        effect->step++;
        if (effect->step >= REJECTION_FEEDBACK_ANIMATION_STEPS) {
            effect->active = false;
            continue;
        }
        /* The PS1 duration-96 entry is reached as the terminal
         * relative_step=-1 marker.  It remains visible for this interval and
         * is released on the following fixed update. */
        effect->ticks_remaining = rejection_feedback_is_terminal_step(effect->step)
            ? 1
            : rejection_frame_durations[effect->step];
    }
}

const rejection_feedback_effect_t *rejection_feedback_effect_instance(
    const rejection_feedback_effect_system_t *effects, int index)
{
    if (!effects || index < 0 || index >= REJECTION_FEEDBACK_EFFECT_CAPACITY) {
        return NULL;
    }
    return &effects->instances[index];
}

uint8_t rejection_feedback_frame_id(uint8_t step)
{
    return step < REJECTION_FEEDBACK_ANIMATION_STEPS
        ? rejection_frame_ids[step]
        : rejection_frame_ids[REJECTION_FEEDBACK_ANIMATION_STEPS - 1];
}

uint8_t rejection_feedback_frame_duration(uint8_t step)
{
    return step < REJECTION_FEEDBACK_ANIMATION_STEPS
        ? rejection_frame_durations[step]
        : 0;
}

size_t rejection_feedback_effects_build_render_list(
    const rejection_feedback_effect_system_t *effects,
    rejection_feedback_draw_item_t *items, size_t capacity)
{
    size_t count = 0;

    if (!effects || !items) {
        return 0;
    }
    for (uint32_t index = 0; index < REJECTION_FEEDBACK_EFFECT_CAPACITY;
         index++) {
        const rejection_feedback_effect_t *effect = &effects->instances[index];
        if (!effect->active || count >= capacity) {
            continue;
        }
        items[count++] = (rejection_feedback_draw_item_t){
            .frame_id = rejection_feedback_frame_id(effect->step),
            .step = effect->step,
            .instance_index = (uint16_t)index,
            .serial = effect->serial,
            .facing_left = effect->facing_left,
            .world_x = effect->world_x,
            .world_y = effect->world_y,
        };
    }
    return count;
}
