#include "stage_objects.h"

#include <string.h>

#include "gameplay_clock_trace.h"
#include "zero_saber_runtime_diagnostic.h"

typedef struct {
    uint8_t object_id;
    uint8_t subtype;
    int16_t world_x;
    int16_t world_y;
} core_spawn_record_t;

/* stage_object_records.c records 0..3 for item 0x04.  The following item
 * 0x08 record at (4848,544) is deliberately not part of this table. */
static const core_spawn_record_t core_spawn_records[
    ST00_DESTRUCTIBLE_CORE_COUNT] = {
    { 0x04, 0, 0x0CC0, 0x0168 },
    { 0x04, 1, 0x06C8, 0x0198 },
    { 0x04, 2, 0x08C8, 0x0198 },
    { 0x04, 3, 0x0AC8, 0x0198 },
};

static const combat_box_t core_boxes[ST00_DESTRUCTIBLE_CORE_COUNT] = {
    { -24, -88, 24, 160 },
    { -24, -40, 24, 80 }, { -24, -40, 24, 80 },
    { -24, -40, 24, 80 },
};

static const uint8_t rubble_animation_frames[14] = {
    4, 5, 6, 7, 14, 15, 16, 17, 12, 13, 8, 9, 10, 11,
};

/* D_80108504's currently implemented per-target weapon damage entries. */
static const uint8_t core_damage_by_weapon[32] = {
    [0x00] = 3,
    [0x09] = 5,
    [0x12] = 15,
    [0x18] = 4,
    [0x19] = 6,
    [0x1A] = 4,
    [0x1B] = 4,
    [0x1C] = 4,
};

static uint32_t stage_effect_random(stage_objects_t *objects)
{
    uint32_t value;

    if (objects->effect_random_state == 0) {
        objects->effect_random_state = 0x4D595DFDu;
    }
    value = objects->effect_random_state;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    objects->effect_random_state = value;
    return value;
}

static void stage_objects_push_visual_event(stage_objects_t *objects,
                                            stage_visual_event_type_t type,
                                            uint8_t variant,
                                            int16_t world_x,
                                            int16_t world_y)
{
    uint8_t next_tail;

    if (!objects) {
        return;
    }
    next_tail = (uint8_t)((objects->visual_event_tail + 1u) %
                          STAGE_VISUAL_EVENT_CAPACITY);
    if (next_tail == objects->visual_event_head) {
        /* A full queue must not stall gameplay.  The original object pools
         * also drop a visual spawn when no misc slot is available. */
        return;
    }
    objects->visual_events[objects->visual_event_tail] = (stage_visual_event_t){
        .type = type,
        .variant = variant,
        .facing_left = false,
        .world_x = world_x,
        .world_y = world_y,
        .token = 0,
    };
    objects->visual_event_tail = next_tail;
}

static void stage_objects_push_rejection_event(
    stage_objects_t *objects, const combat_attack_t *attack,
    const stage_destructible_core_t *core)
{
    int16_t collision_x;
    int16_t collision_y;
    uint8_t next_tail;

    if (!objects || !attack || !core ||
        !combat_attack_collision_point(attack, &core->hurtbox,
                                       &collision_x, &collision_y)) {
        return;
    }
    next_tail = (uint8_t)((objects->visual_event_tail + 1u) %
                          STAGE_VISUAL_EVENT_CAPACITY);
    if (next_tail == objects->visual_event_head) {
        return;
    }
    objects->visual_events[objects->visual_event_tail] =
        (stage_visual_event_t){
            .type = STAGE_VISUAL_EVENT_CORE_REJECTION,
            .variant = 0,
            /* stage_zero_saber_build_combat_attack retains the historical
             * generic combat-facing convention, so invert it at this PS1
             * visual boundary. */
            .facing_left = !attack->facing_left,
            .world_x = collision_x,
            .world_y = collision_y,
            .token = attack->token,
        };
    objects->visual_event_tail = next_tail;
}

static void stage_objects_record_palette_write(
    stage_objects_t *objects, stage_destructible_core_t *core)
{
    objects->palette_write_state = core->palette_write_selector != 0
        ? STAGE_PALETTE_WRITE_NORMAL
        : STAGE_PALETTE_WRITE_FLASH;
    objects->palette_write_serial++;
    core->palette_write_selector ^= 1u;
}

void stage_objects_init(stage_objects_t *objects, int checkpoint)
{
    if (!objects) {
        return;
    }
    memset(objects, 0, sizeof(*objects));
    objects->palette_write_state = STAGE_PALETTE_WRITE_NORMAL;
    objects->palette_write_serial = 0;
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        stage_destructible_core_t *core = &objects->cores[index];
        core->subtype = core_spawn_records[index].subtype;
        core->object_id = core_spawn_records[index].object_id;
        core->tile_effect_id = (uint8_t)index;
        core->progression_index = (uint8_t)index;
        core->world_x = core_spawn_records[index].world_x;
        core->world_y = core_spawn_records[index].world_y;
        core->hurtbox = (combat_hurtbox_t){
            .x = core->world_x, .y = core->world_y,
            .local_box = core_boxes[index],
            .hp = index == 0 ? 0x50 : 0x20,
            .max_hp = index == 0 ? 0x50 : 0x20,
            .damage_by_weapon = core_damage_by_weapon,
            .damage_table_count = sizeof(core_damage_by_weapon),
        };
        core->health_bar_max = 100;
        core->health_bar_fill = 100;
        core->animation_frame = rubble_animation_frames[0];
        if (checkpoint >= 2 && index == 0) {
            core->state = STAGE_CORE_FINISHING;
            core->destruction_timer = 0;
            objects->progression_flags[index] = 1;
            objects->dragon_exit_requested = true;
        }
    }
    objects->effect_random_state = 0x4D595DFDu;
}

static void core_destroy(stage_objects_t *objects, stage_asset_t *stage,
                          stage_destructible_core_t *core)
{
    core->state = STAGE_CORE_DESTROYED;
    core->destruction_timer = core->subtype == 0 ? 0x50 : 0x1E;
    objects->progression_flags[core->progression_index] = 1;
    if (core->subtype == 0) {
        objects->dragon_exit_requested = true;
    }
    if (stage) {
        stage_asset_apply_tile_effect(stage, core->tile_effect_id);
    }
    objects->pending_tile_effects |=
        (uint8_t)(1u << core->tile_effect_id);
    objects->terrain_revision++;
}

combat_contact_outcome_t stage_objects_apply_attack_outcome(
    stage_objects_t *objects, stage_asset_t *stage,
    const combat_attack_t *attack)
{
    combat_contact_outcome_t aggregate = {
        .result = COMBAT_HIT_NONE,
        .collision_kind = 0,
        .hitstop_requested = false,
    };

    if (!objects || !attack) {
        return aggregate;
    }
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        stage_destructible_core_t *core = &objects->cores[index];
        int damage;
        combat_contact_outcome_t outcome;
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
        int diagnostic_hp_before = core->hurtbox.hp;
        uint32_t last_hit_token_before = core->hurtbox.last_hit_token;
        bool had_last_hit_token = core->hurtbox.has_last_hit_token;
#endif
        if (core->state != STAGE_CORE_INTACT) {
            continue;
        }
        damage = combat_target_damage(&core->hurtbox, attack);
#if !ZERO_SABER_RUNTIME_DIAGNOSTIC
        (void)damage;
#endif
        if (!combat_attack_intersects(attack, &core->hurtbox)) {
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
            zero_saber_runtime_diagnostic_target(
                "core", (uint32_t)index, attack, &core->hurtbox, damage,
                COMBAT_HIT_NONE, diagnostic_hp_before, core->hurtbox.hp,
                had_last_hit_token, last_hit_token_before);
#endif
            continue;
        }
#if GAMEPLAY_CLOCK_TRACE
        int state_before = core->state;
#endif
        outcome = combat_apply_target_contact(&core->hurtbox, attack);
        bool prior_hitstop_request = aggregate.hitstop_requested;
        aggregate = outcome;
        aggregate.hitstop_requested = prior_hitstop_request ||
                                      outcome.hitstop_requested;
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
        zero_saber_runtime_diagnostic_target(
            "core", (uint32_t)index, attack, &core->hurtbox, damage,
            outcome.result,
            diagnostic_hp_before, core->hurtbox.hp, had_last_hit_token,
            last_hit_token_before);
#endif
        if (outcome.result == COMBAT_HIT_IMMUNE &&
            outcome.collision_kind == -1) {
            stage_objects_push_rejection_event(objects, attack, core);
            continue;
        }
        if (outcome.result == COMBAT_HIT_NONE ||
            outcome.result == COMBAT_HIT_REJECTED ||
            outcome.result == COMBAT_HIT_IMMUNE) {
            continue;
        }
        /* The PS1 routine writes the flash palette on the impact frame and
         * once more on the following frame.  The main loop advances object
         * clocks before drawing, so retain the newly-started flash for this
         * frame and let stage_objects_update consume it on the next pass. */
        core->feedback_ticks = STAGE_DAMAGE_FLASH_FRAMES;
        core->flash_started_this_frame = true;
        core->flash_palette_phase = 0;
        core->health_bar_fill = (uint8_t)((core->hurtbox.hp * 100) /
                                          core->hurtbox.max_hp);
        /* Defer the health evaluation to the item update.  The PS1 compares
         * accumulated health once per update, rather than writing once per
         * accepted attack. */
        core->palette_write_pending = true;
        if (outcome.result == COMBAT_HIT_DESTROYED) {
            core_destroy(objects, stage, core);
        }
#if GAMEPLAY_CLOCK_TRACE
        gameplay_clock_trace_core_attack(
            (uint32_t)index, attack->token, damage, outcome.result, hp_before,
            core->hurtbox.hp, state_before, core->state,
            core->destruction_timer);
#endif
        if (attack->consumes_on_hit) {
            return aggregate;
        }
    }
    return aggregate;
}

bool stage_objects_apply_attack(stage_objects_t *objects,
                                stage_asset_t *stage,
                                const combat_attack_t *attack)
{
    combat_contact_outcome_t outcome = stage_objects_apply_attack_outcome(
        objects, stage, attack);
    return outcome.result == COMBAT_HIT_ACCEPTED ||
           outcome.result == COMBAT_HIT_DESTROYED;
}

void stage_objects_simulation_tick(stage_objects_t *objects)
{
    uint32_t effect_frame_counter;

    if (!objects) {
        return;
    }
    /* The PS1 uses the global WEAPON_FRAME_COUNTER for destruction feedback.
     * Advance its equivalent once per fixed simulation tick, rather than once
     * per rendered outer frame. */
    effect_frame_counter = objects->effect_frame_counter++;
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        stage_destructible_core_t *core = &objects->cores[index];
        if (core->state != STAGE_CORE_DESTROYED) {
            continue;
        }
        if (core->destruction_timer > 0) {
            core->destruction_timer--;
            if ((effect_frame_counter & 3u) == 0) {
                uint32_t random_x = stage_effect_random(objects);
                uint32_t random_y = stage_effect_random(objects);
                int x_offset = (int)(random_x & 0x20u);
                int y_range = core->subtype == 0 ? 0x70 : 0x30;
                int y_offset = (int)(random_y & (uint32_t)y_range);
                if (stage_effect_random(objects) & 1u) {
                    x_offset = -x_offset;
                }
                if (stage_effect_random(objects) & 1u) {
                    y_offset = -y_offset;
                }
                stage_objects_push_visual_event(
                    objects, STAGE_VISUAL_EVENT_EXPLOSION,
                    (uint8_t)((objects->explosion_variant_toggle++ & 1u) ^ 1u),
                    (int16_t)(core->world_x + x_offset),
                    (int16_t)(core->world_y + y_offset));
            }
            core->animation_frame = rubble_animation_frames[
                core->destruction_events % 14u];
            core->destruction_events += 1;
            if ((effect_frame_counter & 3u) == 0) {
                core->debris_events++;
            }
            if ((effect_frame_counter & 15u) == 0) {
                core->sound_events++;
            }
        } else {
            core->state = STAGE_CORE_FINISHING;
            if (core->subtype == 0) {
                objects->background_object_relocated = true;
            }
        }
    }
}

void stage_objects_update(stage_objects_t *objects, stage_asset_t *stage)
{
    (void)stage;
    if (!objects) {
        return;
    }
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        stage_destructible_core_t *core = &objects->cores[index];
        if (core->palette_write_pending) {
            core->palette_write_pending = false;
            /* The PS1 excludes zero-health damage from this comparison, but
             * still writes NORMAL when the selector is already in FLASH. */
            if (core->hurtbox.hp != 0 ||
                core->palette_write_selector != 0) {
                stage_objects_record_palette_write(objects, core);
            }
            /* Leave flash_started_this_frame set until the existing feedback
             * clock clears it below.  That preserves silhouette timing. */
        } else if (core->state == STAGE_CORE_FINISHING &&
                   core->palette_write_selector != 0) {
            /* The PS1 restores the shared palette in its finishing state,
             * after the destruction animation has completed. */
            stage_objects_record_palette_write(objects, core);
        } else if (!core->flash_started_this_frame &&
                   core->state == STAGE_CORE_INTACT &&
                   core->palette_write_selector != 0) {
            /* The next item update performs the PS1 restoration write. */
            stage_objects_record_palette_write(objects, core);
        }
        if (core->feedback_ticks != 0) {
            if (core->flash_started_this_frame) {
                core->flash_started_this_frame = false;
            } else {
                core->feedback_ticks--;
                if (core->feedback_ticks != 0) {
                    core->flash_palette_phase ^= 1u;
                }
            }
        }
    }
}

stage_palette_write_state_t stage_objects_palette_write_state(
    const stage_objects_t *objects)
{
    return objects ? objects->palette_write_state
                   : STAGE_PALETTE_WRITE_NORMAL;
}

uint32_t stage_objects_palette_write_serial(const stage_objects_t *objects)
{
    return objects ? objects->palette_write_serial : 0;
}

const stage_destructible_core_t *stage_objects_core(
    const stage_objects_t *objects, int index)
{
    if (!objects || index < 0 || index >= ST00_DESTRUCTIBLE_CORE_COUNT) {
        return NULL;
    }
    return &objects->cores[index];
}

uint8_t stage_objects_pending_tile_effects(const stage_objects_t *objects)
{
    return objects ? objects->pending_tile_effects : 0;
}

void stage_objects_clear_tile_effects(stage_objects_t *objects,
                                      uint8_t effect_mask)
{
    if (objects) {
        objects->pending_tile_effects &= (uint8_t)~effect_mask;
    }
}

bool stage_objects_pop_visual_event(stage_objects_t *objects,
                                    stage_visual_event_t *event)
{
    if (!objects || !event || objects->visual_event_head ==
        objects->visual_event_tail) {
        return false;
    }
    *event = objects->visual_events[objects->visual_event_head];
    objects->visual_event_head = (uint8_t)((objects->visual_event_head + 1u) %
                                           STAGE_VISUAL_EVENT_CAPACITY);
    return true;
}

bool stage_objects_take_background_relocation(stage_objects_t *objects)
{
    if (!objects || !objects->background_object_relocated) {
        return false;
    }
    objects->background_object_relocated = false;
    return true;
}

/* The PS1 saber weapon animations use the event byte, not the sequential
 * runtime step, as their combat key.  This preserves inactive startup/settle
 * frames in 0x71, 0x72, 0x73, and 0x74. */
static const combat_box_t zero_saber_boxes[33] = {
    { 0, 0, 0, 0 },
    { -23, -43, 0x1F, 0x1F }, { -57, -43, 0x33, 0x36 },
    { -60, -39, 0x28, 0x3A }, { -59, -16, 0x26, 0x24 },
    { -57, 5, 0x25, 0x10 }, { -48, -9, 0x1E, 0x11 },
    { -66, -8, 0x49, 0x11 }, { -67, -6, 0x69, 0x13 },
    { 18, -6, 0x20, 0x14 }, { 20, -6, 0x1E, 0x0F },
    { -13, -41, 0x2C, 0x1D }, { -81, -44, 0x5B, 0x3E },
    { -83, -44, 0x4B, 0x4E }, { -83, -34, 0x4C, 0x44 },
    { -83, -8, 0x4C, 0x29 }, { -50, 6, 0x28, 0x1B },
    { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
    { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
    /* PS1 weapon_24_zero_saber.c events 25-32: jump/fall slash. */
    { -44, -32, 0x2B, 0x26 }, { -64, -30, 0x4E, 0x34 },
    { -74, -26, 0x6A, 0x3E }, { 8, -14, 0x18, 0x22 },
    { -44, -36, 0x2B, 0x26 }, { -64, -34, 0x4E, 0x34 },
    { -74, -30, 0x6A, 0x3E }, { 8, -18, 0x18, 0x22 },
};

static const uint8_t zero_saber_events[5][13] = {
    { 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 6, 7, 8, 9, 10, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 11, 12, 13, 14, 15, 16, 0, 0, 0, 0, 0 },
    { 0, 0, 25, 26, 27, 28, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 0, 29, 30, 31, 32, 0, 0, 0, 0, 0, 0, 0 },
};

bool stage_zero_saber_attack_for_step(
    int animation_index, int weapon_step, uint32_t slash_instance,
    stage_zero_saber_attack_t *attack)
{
    uint8_t saber_event;

    if (animation_index < 0 || animation_index >= 5 || weapon_step < 0 ||
        weapon_step >= 13) {
        return false;
    }
    saber_event = zero_saber_events[animation_index][weapon_step];
    if (saber_event == 0) {
        return false;
    }
    if (!attack) {
        return true;
    }
    attack->local_box = zero_saber_boxes[saber_event];
    attack->event = saber_event;
    attack->weapon_id = (uint8_t)(0x18 + animation_index);
    /* PS1 IDs 0x18/0x19 use combo+1 for the hit window; IDs 0x1A and above
     * use the event byte.  The high portion is the independent slash
     * instance, preventing a later slash from reusing a prior target token. */
    attack->token = (slash_instance << 8) |
        (animation_index < 2 ? (uint8_t)(animation_index + 1) : saber_event);
    return true;
}

bool stage_zero_saber_build_combat_attack(
    int player_x, int player_y, bool facing_left,
    int animation_index, int weapon_step, uint32_t slash_instance,
    combat_attack_t *attack)
{
    stage_zero_saber_attack_t saber;

    if (!attack || !stage_zero_saber_attack_for_step(
            animation_index, weapon_step, slash_instance, &saber)) {
        return false;
    }
    *attack = (combat_attack_t){
        .x = player_x,
        .y = player_y,
        .local_box = saber.local_box,
        /* combat_box_at's existing convention is retained for X; normalize
         * Zero's true-left state exactly once at this boundary. */
        .facing_left = !facing_left,
        .token = saber.token,
        .weapon_id = saber.weapon_id,
        .damage = 0,
        .consumes_on_hit = false,
    };
    return true;
}

combat_box_t stage_zero_saber_hitbox(int animation_index, int weapon_step,
                                     bool *active)
{
    combat_box_t box = { 0, 0, 0, 0 };
    stage_zero_saber_attack_t attack;
    bool is_active = stage_zero_saber_attack_for_step(
        animation_index, weapon_step, 0, &attack);
    if (is_active) {
        box = attack.local_box;
    }
    if (active) {
        *active = is_active;
    }
    return box;
}

bool stage_objects_apply_zero_saber_attack(
    stage_objects_t *objects, stage_asset_t *stage,
    int player_x, int player_y, bool facing_left,
    int animation_index, int weapon_step, uint32_t slash_instance)
{
    combat_contact_outcome_t outcome =
        stage_objects_apply_zero_saber_attack_outcome(
            objects, stage, player_x, player_y, facing_left, animation_index,
            weapon_step, slash_instance);
    return outcome.result == COMBAT_HIT_ACCEPTED ||
           outcome.result == COMBAT_HIT_DESTROYED;
}

combat_contact_outcome_t stage_objects_apply_zero_saber_attack_outcome(
    stage_objects_t *objects, stage_asset_t *stage,
    int player_x, int player_y, bool facing_left,
    int animation_index, int weapon_step, uint32_t slash_instance)
{
    combat_attack_t attack;
    if (!stage_zero_saber_build_combat_attack(
            player_x, player_y, facing_left, animation_index, weapon_step,
            slash_instance, &attack)) {
        return (combat_contact_outcome_t){
            .result = COMBAT_HIT_NONE,
        };
    }
    return stage_objects_apply_attack_outcome(objects, stage, &attack);
}
