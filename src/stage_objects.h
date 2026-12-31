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

/* The PS1 writes one shared stage palette.  This is the last modeled palette
 * value, not a per-core rendering flag. */
typedef enum {
    STAGE_PALETTE_WRITE_NORMAL = 0,
    STAGE_PALETTE_WRITE_FLASH = 1,
} stage_palette_write_state_t;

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
    /* Equivalent to the PS1 core selector: zero makes the next write flash;
     * one makes the next write restore the normal palette. */
    uint8_t palette_write_selector;
    /* A health change is evaluated once by the next item update.  The exact
     * mapping from this reconstructed order to PS1 item slots remains
     * unverified. */
    bool palette_write_pending;
    uint32_t destruction_events;
    uint32_t debris_events;
    uint32_t sound_events;
} stage_destructible_core_t;

typedef enum {
    STAGE_VISUAL_EVENT_EXPLOSION = 1,
    STAGE_VISUAL_EVENT_CORE_REJECTION = 2,
} stage_visual_event_type_t;

typedef struct {
    stage_visual_event_type_t type;
    uint8_t variant;
    bool facing_left;
    int16_t world_x;
    int16_t world_y;
    uint32_t token;
} stage_visual_event_t;

typedef struct {
    stage_destructible_core_t cores[ST00_DESTRUCTIBLE_CORE_COUNT];
    uint8_t progression_flags[ST00_DESTRUCTIBLE_CORE_COUNT];
    bool dragon_exit_requested;
    bool background_object_relocated;
    uint32_t terrain_revision;
    uint8_t pending_tile_effects;
    stage_palette_write_state_t palette_write_state;
    uint32_t palette_write_serial;
    stage_visual_event_t visual_events[STAGE_VISUAL_EVENT_CAPACITY];
    uint8_t visual_event_head;
    uint8_t visual_event_tail;
    uint8_t explosion_variant_toggle;
    uint32_t effect_random_state;
    uint32_t effect_frame_counter;
} stage_objects_t;

void stage_objects_init(stage_objects_t *objects, int checkpoint);

/* Advance destruction timers and their PS1-paced visual events once per
 * fixed simulation tick.  Palette writes remain owned by stage_objects_update
 * at the existing outer-frame boundary. */
void stage_objects_simulation_tick(stage_objects_t *objects);

void stage_objects_update(stage_objects_t *objects, stage_asset_t *stage);

/* Return the contact classification and hitstop request from the first fixed
 * combat boundary.  The bool wrapper below remains for projectile callers. */
combat_contact_outcome_t stage_objects_apply_attack_outcome(
    stage_objects_t *objects, stage_asset_t *stage,
    const combat_attack_t *attack);

/* Return true when an accepted projectile hit consumes the projectile. */
bool stage_objects_apply_attack(stage_objects_t *objects,
                                stage_asset_t *stage,
                                const combat_attack_t *attack);

/* Return the persistent shared palette state and its change serial.  A
 * consumer can retain the serial to distinguish a new modeled palette write
 * from a frame where the previous state simply persists. */
stage_palette_write_state_t stage_objects_palette_write_state(
    const stage_objects_t *objects);
uint32_t stage_objects_palette_write_serial(const stage_objects_t *objects);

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

/* Consume the one-shot camera-boundary relocation raised when the large
 * subtype-0 core completes its destruction sequence. */
bool stage_objects_take_background_relocation(stage_objects_t *objects);

/* Original active Zero saber event IDs and hit boxes. */
combat_box_t stage_zero_saber_hitbox(int animation_index, int weapon_step,
                                     bool *active);

typedef struct {
    combat_box_t local_box;
    uint8_t event;
    uint8_t weapon_id;
    uint32_t token;
} stage_zero_saber_attack_t;

bool stage_zero_saber_attack_for_step(
    int animation_index, int weapon_step, uint32_t slash_instance,
    stage_zero_saber_attack_t *attack);

/* Build the shared combat descriptor once at the Zero Saber boundary.  The
 * player-facing bool uses Zero's true-left convention; the generic combat
 * helper retains its existing convention for X and other callers. */
bool stage_zero_saber_build_combat_attack(
    int player_x, int player_y, bool facing_left,
    int animation_index, int weapon_step, uint32_t slash_instance,
    combat_attack_t *attack);

/* Build and submit one PS1-authentic ground/air-saber attack.  The caller owns
 * slash_instance and increments it only when a new saber object/slash starts;
 * the event value remains the PS1 per-window repeat-hit key. */
bool stage_objects_apply_zero_saber_attack(
    stage_objects_t *objects, stage_asset_t *stage,
    int player_x, int player_y, bool facing_left,
    int animation_index, int weapon_step, uint32_t slash_instance);

combat_contact_outcome_t stage_objects_apply_zero_saber_attack_outcome(
    stage_objects_t *objects, stage_asset_t *stage,
    int player_x, int player_y, bool facing_left,
    int animation_index, int weapon_step, uint32_t slash_instance);

#endif
