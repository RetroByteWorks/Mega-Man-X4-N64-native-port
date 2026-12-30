#ifndef MMX4_REJECTION_FEEDBACK_EFFECTS_H
#define MMX4_REJECTION_FEEDBACK_EFFECTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define REJECTION_FEEDBACK_EFFECT_CAPACITY 16
#define REJECTION_FEEDBACK_FRAME_COUNT 5
#define REJECTION_FEEDBACK_ANIMATION_STEPS 6

typedef struct {
    bool active;
    bool facing_left;
    uint8_t step;
    uint8_t ticks_remaining;
    int16_t world_x;
    int16_t world_y;
    uint32_t serial;
} rejection_feedback_effect_t;

typedef struct {
    uint8_t frame_id;
    uint8_t step;
    uint16_t instance_index;
    uint32_t serial;
    bool facing_left;
    int16_t world_x;
    int16_t world_y;
} rejection_feedback_draw_item_t;

typedef struct {
    rejection_feedback_effect_t instances[
        REJECTION_FEEDBACK_EFFECT_CAPACITY];
    uint32_t next_serial;
    uint32_t dropped_spawns;
} rejection_feedback_effect_system_t;

void rejection_feedback_effects_init(
    rejection_feedback_effect_system_t *effects);
bool rejection_feedback_effects_spawn(
    rejection_feedback_effect_system_t *effects, int16_t world_x,
    int16_t world_y, bool facing_left);
void rejection_feedback_effects_update(
    rejection_feedback_effect_system_t *effects);
const rejection_feedback_effect_t *rejection_feedback_effect_instance(
    const rejection_feedback_effect_system_t *effects, int index);
uint8_t rejection_feedback_frame_id(uint8_t step);
uint8_t rejection_feedback_frame_duration(uint8_t step);
size_t rejection_feedback_effects_build_render_list(
    const rejection_feedback_effect_system_t *effects,
    rejection_feedback_draw_item_t *items, size_t capacity);

#endif
