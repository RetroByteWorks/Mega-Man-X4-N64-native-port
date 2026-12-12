#ifndef MMX4_STAGE_OBJECTS_H
#define MMX4_STAGE_OBJECTS_H

#include <stdbool.h>
#include <stdint.h>

#include "combat.h"
#include "stage_loader.h"

#define ST00_DESTRUCTIBLE_CORE_COUNT 4
#define STAGE_VISUAL_EVENT_CAPACITY 64
#define STAGE_DAMAGE_FLASH_FRAMES 2

typedef enum {
    STAGE_CORE_INTACT = 0,
    STAGE_CORE_DESTROYED = 1,
    STAGE_CORE_FINISHING = 2,
} stage_core_state_t;

typedef struct {
    uint8_t subtype;
    uint8_t object_id;
    uint8_t tile_effect_id;
    uint8_t progression_index;
    int16_t world_x;
    int16_t world_y;
    combat_hurtbox_t hurtbox;
    stage_core_state_t state;
    int destruction_timer;
    uint8_t health_bar_fill;
    uint8_t health_bar_max;
    uint8_t animation_frame;
    uint32_t feedback_ticks;
    uint8_t flash_palette_phase;
    bool flash_started_this_frame;
    uint32_t destruction_events;
    uint32_t debris_events;
    uint32_t sound_events;
} stage_destructible_core_t;

typedef enum {
    STAGE_VISUAL_EVENT_EXPLOSION = 1,
} stage_visual_event_type_t;

typedef struct {
    stage_visual_event_type_t type;
    uint8_t variant;
    int16_t world_x;
    int16_t world_y;
} stage_visual_event_t;

typedef struct {
    stage_destructible_core_t cores[ST00_DESTRUCTIBLE_CORE_COUNT];
    uint8_t progression_flags[ST00_DESTRUCTIBLE_CORE_COUNT];
    bool dragon_exit_requested;
    bool background_object_relocated;
    uint32_t terrain_revision;
    uint8_t pending_tile_effects;
    stage_visual_event_t visual_events[STAGE_VISUAL_EVENT_CAPACITY];
    uint8_t visual_event_head;
    uint8_t visual_event_tail;
    uint8_t explosion_variant_toggle;
    uint32_t effect_random_state;
    uint32_t effect_frame_counter;
} stage_objects_t;

void stage_objects_init(stage_objects_t *objects, int checkpoint);
void stage_objects_update(stage_objects_t *objects, stage_asset_t *stage);

/* Return true when an accepted projectile hit consumes the projectile. */
bool stage_objects_apply_attack(stage_objects_t *objects,
                                stage_asset_t *stage,
                                const combat_attack_t *attack);

const stage_destructible_core_t *stage_objects_core(
    const stage_objects_t *objects, int index);

/* Destruction changes collision immediately; rendering consumes this mask at
 * a frame-safe point after the display surface is attached. */
uint8_t stage_objects_pending_tile_effects(const stage_objects_t *objects);
void stage_objects_clear_tile_effects(stage_objects_t *objects,
                                      uint8_t effect_mask);

/* Consume renderer-independent destruction feedback at the frame boundary. */
bool stage_objects_pop_visual_event(stage_objects_t *objects,
                                    stage_visual_event_t *event);

/* Original active Zero saber event IDs and hit boxes. */
combat_box_t stage_zero_saber_hitbox(int animation_index, int weapon_step,
                                     bool *active);

#endif
