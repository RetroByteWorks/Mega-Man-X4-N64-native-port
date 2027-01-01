#include <libdragon.h>
#include <stdio.h>
#include <stdint.h>
#include "sprite_ownership.h"
#include "../output/fourth_armor_new_atlas/fourth_armor_atlas_frames.h"
#include "../output/fourth_armor_pl00_component_atlas_native_20261203/fourth_armor_pl00_component_atlas.h"
#include "fourth_armor_full_frame_assets.h"
#include "normal_x_ci4_frame0.h"
#include "render_queue.h"
#include "stage_camera.h"
#include "stage_collision.h"
#include "stage_loader.h"
#include "combat.h"
#include "combat_effects.h"
#include "rejection_feedback_effects.h"
#include "rejection_feedback_audio.h"
#include "player_health.h"
#include "player_low_health_idle.h"
#include "player_health_hud_runtime.h"
#include "player_lives_hud_runtime.h"
#include "player_damage_reaction.h"
#include "player_death_sequence.h"
#include "death_retry_lifecycle.h"
#include "gameplay_clock_trace.h"
#include "stage_objects.h"
#include "health_pickups.h"
#include "stage_enemy_static.h"
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
#include "stage_enemy_framebuffer_diagnostic.h"
#endif
#include "stage_renderer.h"
#include "stage_core_override_diagnostic.h"
#include "stage_renderer_benchmark.h"
#include "hardware_budget_diagnostic.h"
#include "stage_palette_animator.h"
#include "stage_searchlight.h"
#include "stage_glass_diagnostic.h"
#include "title_screen.h"
#include "character_select.h"
#include "player_wall_logic.h"
#include "player_simulation.h"
#include "player_simulation_scheduler.h"
#include "hitstop.h"
#include "stage_entry_controller.h"
#include "stage_ready_presentation.h"
#include "stage_ready_render.h"
#include "stage_entry_beam_in.h"
#include "zero_dash_saber_transition.h"
#include "zero_saber.h"
#include "zero_saber_runtime_diagnostic.h"
#include "normal_x_shooting.h"
#include "normal_x_presentation.h"
#include "directional_input.h"
#include "wall_animation_runtime.h"

/* Keep stage loading compiled but inactive until runtime rendering is ready. */
#ifndef STAGE_LOADING_ENABLED
#define STAGE_LOADING_ENABLED 0
#endif

#ifndef STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
#define STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC 0
#endif

/* The PS1 refill sound implementation remains loaded and callable, but its
 * source mapping is not yet verified for the N64 audio path.  Keep playback
 * muted until that audit is complete. */
#ifndef HEALTH_PICKUP_REFILL_SOUND_ENABLED
#define HEALTH_PICKUP_REFILL_SOUND_ENABLED 0
#endif

/* Set to 1 only for temporary ISViewer pickup collision tracing.  The
 * diagnostic observes the production collection call and never changes its
 * collision, lifecycle, or healing decisions. */
#ifndef HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
#define HEALTH_PICKUP_RUNTIME_DIAGNOSTICS 0
#endif

#ifndef STAGE_READY_PRESENTATION_ENABLED
#define STAGE_READY_PRESENTATION_ENABLED 0
#endif

#ifndef STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC
#define STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC
#define STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC 0
#endif
#ifndef STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC
#define STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC
#define STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC 0
#endif

/* The immutable palette path is the active validation mechanism.  Keep the
 * old silhouette implementation compiled for rollback, but do not submit it
 * alongside the palette-based flash. */
#ifndef STAGE_CORE_PALETTE_SILHOUETTE_ENABLED
#define STAGE_CORE_PALETTE_SILHOUETTE_ENABLED 0
#endif

#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
#define STAGE_RENDERER_INTEGRITY_GUARD_WORDS 4u
typedef struct {
    uint32_t prefix[STAGE_RENDERER_INTEGRITY_GUARD_WORDS];
    stage_renderer_t renderer;
    uint32_t suffix[STAGE_RENDERER_INTEGRITY_GUARD_WORDS];
} stage_renderer_integrity_storage_t;
#define ST00_RENDERER_HANDLE st00_renderer
#else
#define ST00_RENDERER_HANDLE (&st00_renderer)
#endif

#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0
static void stage_draw_st00_sky(void)
{
    /*
     * PS1 func_80026720() emits a direct-color TILE at (0, 0) with a
     * 320x96 extent and setRGB0(sprt, 8, 0x18, 0x31).  libdragon's
     * RGBA32/color_t path uses the same 8-bit channel range, so preserve
     * those direct-color values without routing the sky through stage data
     * or a palette.
     */
    rdpq_mode_push();
    rdpq_set_mode_fill(RGBA32(8, 0x18, 0x31, 255));
    rdpq_fill_rectangle(0, 0, 320, 96);
    rdpq_mode_pop();
}
#endif

static uint8_t player_health_character_for_selection(Character character)
{
    return character == CHARACTER_ZERO
        ? PLAYER_HEALTH_CHARACTER_ZERO
        : PLAYER_HEALTH_CHARACTER_NORMAL_X;
}

static void death_retry_draw_game_over(void)
{
    surface_t *display = display_get();
    rdpq_attach(display, NULL);
    rdpq_clear(RGBA32(0, 0, 0, 255));
    if (title_screen_debug_font_available()) {
        rdpq_set_mode_standard();
        rdpq_text_print(NULL, 1, 124, 100, "GAME OVER");
        rdpq_text_print(NULL, 1, 68, 132, "PRESS START TO RESTART");
    }
    rdpq_detach_show();
}

/* Equivalent of PS1 player_enter_land_or_fall() for the existing N64
 * simulation-owned state.  The caller has already run the reaction's terrain
 * step, so grounded is the authoritative post-collision result. */
static void player_damage_reaction_enter_land_or_fall(
    bool grounded, int *vertical_velocity_fp,
    AirAnimationState *air_animation, int *air_frame_index,
    int *air_animation_ticks, WallMovementState *wall_state,
    int *wall_side, int *wall_timer)
{
    if (vertical_velocity_fp) {
        *vertical_velocity_fp = 0;
    }
    if (wall_state) {
        *wall_state = WALL_STATE_NONE;
    }
    if (wall_side) {
        *wall_side = 0;
    }
    if (wall_timer) {
        *wall_timer = 0;
    }
    if (air_frame_index) {
        *air_frame_index = 0;
    }
    if (air_animation_ticks) {
        *air_animation_ticks = 0;
    }
    if (air_animation) {
        *air_animation = grounded ? AIR_ANIMATION_NONE : AIR_ANIMATION_FALL;
    }
}

#if G6_PLAYER_DAMAGE_DIAGNOSTICS
static void g6_damage_log_contact(
    uint8_t character_id, uint32_t enemy_index, const combat_box_t *hurtbox,
    const combat_attack_t *attack, bool intersects, const char *reason,
    const player_health_state_t *health);
#endif

static bool stage_apply_train_soldier_contact_damage(
    const stage_enemy_static_pool_t *pool, int player_x, int player_y,
    bool player_facing_left, uint8_t player_character,
    player_health_state_t *health, bool *hit_facing_out)
{
    const combat_box_t *local_box;
    combat_box_t player_world_box;
    combat_hurtbox_t player_hurtbox;
    int combat_origin_offset_x;
    int combat_origin_offset_y;

    if (hit_facing_out) {
        *hit_facing_out = false;
    }
    if (!pool || !health || player_health_current(health) == 0) {
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        debugf("g6-damage-contact: character=%u enemy=%u intersection=0 "
               "reason=hp_zero_or_invalid hp=%u immunity=%u\n",
               (unsigned)player_character, 0u,
               (unsigned)player_health_current(health),
               (unsigned)player_health_immunity_ticks(health));
#endif
        return false;
    }
    /* player_x/player_y are the top-left of the runtime canvas.  The PS1
     * hurtbox descriptors use the player object origin; Zero's source canvas
     * origin is (24,40), while Normal X retains the existing (0,0) contract.
     */
    player_health_combat_origin_offset(
        player_character, &combat_origin_offset_x, &combat_origin_offset_y);
    player_x += combat_origin_offset_x;
    player_y += combat_origin_offset_y;
    local_box = player_health_default_hurtbox(player_character);
    if (!local_box || !player_health_world_hurtbox(
            player_character, PLAYER_HURTBOX_DESCRIPTOR_1,
            player_x, player_y, player_facing_left, &player_world_box)) {
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        debugf("g6-damage-contact: character=%u enemy=%u intersection=0 "
               "reason=hurtbox_unavailable player_origin=(%d,%d)\n",
               (unsigned)player_character, 0u, player_x, player_y);
#endif
        return false;
    }
    player_hurtbox = (combat_hurtbox_t){
        .x = player_world_box.x,
        .y = player_world_box.y,
        .local_box = { 0, 0, player_world_box.width,
                       player_world_box.height },
        .hp = player_health_current(health),
        .max_hp = player_health_max(health),
    };
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        combat_attack_t contact_attack;
        player_health_damage_result_t result;
        uint8_t previous_hp;

        bool has_contact_attack =
            stage_enemy_static_pool_contact_attack_at(
                pool, index, &contact_attack);
        if (!has_contact_attack ||
            !combat_attack_intersects(&contact_attack, &player_hurtbox)) {
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
            if (has_contact_attack) {
                g6_damage_log_contact(player_character, index, &player_world_box,
                                      &contact_attack, false,
                                      "geometry_no_intersection", health);
            }
#endif
            continue;
        }
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        g6_damage_log_contact(player_character, index, &player_world_box,
                              &contact_attack, true, "intersection", health);
#endif
        previous_hp = player_health_current(health);
        result = player_health_apply_contact_damage(
            health, STAGE_TRAIN_SOLDIER_CONTACT_DAMAGE);
        if (result == PLAYER_HEALTH_DAMAGE_APPLIED ||
            result == PLAYER_HEALTH_DAMAGE_DEPLETED) {
            if (hit_facing_out) {
                *hit_facing_out = contact_attack.facing_left;
            }
            debugf("player-contact-damage: enemy=%u previous_hp=%u damage=%u "
                   "remaining_hp=%u immunity_ticks=%u\n",
                   (unsigned)index, (unsigned)previous_hp,
                   (unsigned)STAGE_TRAIN_SOLDIER_CONTACT_DAMAGE,
                   (unsigned)player_health_current(health),
                   (unsigned)player_health_immunity_ticks(health));
            player_hurtbox.hp = player_health_current(health);
            return true;
        }
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        g6_damage_log_contact(player_character, index, &player_world_box,
                              &contact_attack, true,
                              result == PLAYER_HEALTH_DAMAGE_IMMUNE
                                  ? "immunity_rejected" : "damage_rejected",
                              health);
#endif
    }
    return false;
}

#if HEALTH_PICKUPS_ENABLED
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
static uint32_t health_pickup_diag_tick;

static int health_pickup_diag_abs(int value)
{
    return value < 0 ? -value : value;
}

static uint32_t health_pickup_diag_active_mask(
    const health_pickup_pool_t *pool)
{
    uint32_t mask = 0;
    for (size_t i = 0; pool && i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        if (pool->items[i].active) {
            mask |= 1u << i;
        }
    }
    return mask;
}

static const char *health_pickup_diag_phase(
    const stage_entry_controller_t *stage_entry)
{
    switch (stage_entry_controller_phase(stage_entry)) {
    case STAGE_ENTRY_READY:
        return "ready";
    case STAGE_ENTRY_READY_COMPLETE:
        return "ready_complete";
    case STAGE_ENTRY_BEAM_IN:
        return "beam_in";
    case STAGE_ENTRY_LANDING:
        return "landing";
    case STAGE_ENTRY_ACTIVE:
        return "active";
    case STAGE_ENTRY_INACTIVE:
    default:
        return "inactive";
    }
}

static void health_pickup_diag_log_probe(
    const health_pickup_pool_t *pool, uint8_t character_id,
    int player_x, int player_y, int32_t player_x_fp, int32_t player_y_fp,
    int player_width, int player_height,
    int camera_world_x, int camera_world_y,
    bool player_collision_eligible,
    const stage_entry_controller_t *stage_entry,
    const player_health_state_t *health,
    bool collection_result, bool collection_call_reached,
    uint8_t hp_before, uint32_t active_before, bool refill_before)
{
    combat_box_t diagnostic_player_box;
    int anchor_x;
    int anchor_y;
    bool player_box_valid = player_health_world_pickup_box(
        character_id, player_x, player_y, player_width, player_height, true,
        &diagnostic_player_box);
    bool any_nearby = false;
    bool any_overlap = false;
    uint32_t active_after = 0;

    player_health_combat_origin_offset(character_id, &anchor_x, &anchor_y);

    for (size_t i = 0; pool && i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        const health_pickup_t *item = &pool->items[i];
        combat_box_t item_box;
        int item_x;
        int item_y;
        if (!item->active || !health_pickup_world_box(item, &item_box)) {
            continue;
        }
        item_x = item->x_fp / 256;
        item_y = item->y_fp / 256;
        if (health_pickup_diag_abs(item_x - player_x) > 160 ||
            health_pickup_diag_abs(item_y - player_y) > 128) {
            continue;
        }
        any_nearby = true;
        if (player_box_valid && combat_boxes_overlap(
                diagnostic_player_box, item_box)) {
            any_overlap = true;
        }
    }
    if (!any_nearby) {
        return;
    }
    for (size_t i = 0; pool && i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        if (pool->items[i].active) {
            active_after |= 1u << i;
        }
    }
    bool should_log = (health_pickup_diag_tick % 15u) == 0u ||
                      collection_result || active_before != active_after;
    for (size_t i = 0; pool && i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        const health_pickup_t *item = &pool->items[i];
        combat_box_t item_box;
        int item_x;
        int item_y;
        bool overlap;
        if (!item->active || !health_pickup_world_box(item, &item_box)) {
            continue;
        }
        item_x = item->x_fp / 256;
        item_y = item->y_fp / 256;
        if (health_pickup_diag_abs(item_x - player_x) > 160 ||
            health_pickup_diag_abs(item_y - player_y) > 128) {
            continue;
        }
        overlap = player_box_valid && combat_boxes_overlap(
            diagnostic_player_box, item_box);
        if (should_log) {
            debugf("health-pickup-diag: player=(%d,%d) fp=(%ld,%ld) "
                   "camera=(%d,%d) screen=(%d,%d) character=%u "
                   "anchor=(%d,%d) "
                   "eligible=%u entry=%s phase=%u player_box_valid=%u "
                   "player_aabb=(%d,%d,%u,%u) hp=%u/%u refill=%u "
                   "call_reached=%u pickup_index=%u world=(%d,%d) "
                   "fp=(%ld,%ld) subtype=%u source=%u active=%u "
                   "pickup_aabb=(%d,%d,%u,%u) overlap=%u\n",
                   player_x, player_y, (long)player_x_fp, (long)player_y_fp,
                   camera_world_x, camera_world_y,
                   player_x - camera_world_x, player_y - camera_world_y,
                   (unsigned)character_id,
                   anchor_x, anchor_y,
                   player_collision_eligible ? 1u : 0u,
                   health_pickup_diag_phase(stage_entry),
                   (unsigned)stage_entry_controller_phase(stage_entry),
                   player_box_valid ? 1u : 0u,
                   (int)diagnostic_player_box.x, (int)diagnostic_player_box.y,
                   (unsigned)diagnostic_player_box.width,
                   (unsigned)diagnostic_player_box.height,
                   health ? (unsigned)player_health_current(health) : 0u,
                   health ? (unsigned)player_health_max(health) : 0u,
                   refill_before ? 1u : 0u,
                   collection_call_reached ? 1u : 0u,
                   (unsigned)i, item_x, item_y, (long)item->x_fp,
                   (long)item->y_fp, (unsigned)item->subtype,
                   (unsigned)item->source, item->active ? 1u : 0u,
                   (int)item_box.x, (int)item_box.y,
                   (unsigned)item_box.width, (unsigned)item_box.height,
                   overlap ? 1u : 0u);
        }
    }
    if (should_log || collection_result || active_before != active_after) {
        const char *reason = "production_rejection";
        if (!player_collision_eligible) {
            reason = "player_collision_ineligible";
        } else if (refill_before) {
            reason = "refill_active";
        } else if (!health || player_health_current(health) == 0) {
            reason = "player_hp_zero";
        } else if (!any_overlap) {
            reason = "no_strict_overlap";
        } else if (health && player_health_current(health) >=
                   player_health_max(health)) {
            reason = "full_health_consumed";
        }
        debugf("health-pickup-diag: collection result=%u reason=%s "
               "hp_before=%u hp_after=%u active_before=0x%08lX "
               "active_after=0x%08lX refill_before=%u refill_after=%u\n",
               collection_result ? 1u : 0u, reason, (unsigned)hp_before,
               health ? (unsigned)player_health_current(health) : 0u,
               (unsigned long)active_before, (unsigned long)active_after,
               refill_before ? 1u : 0u,
               pool && health_pickup_pool_refill_active(pool) ? 1u : 0u);
    }
}
#endif

static bool stage_try_collect_health_pickup(
    health_pickup_pool_t *pool, uint8_t selected_character,
    int player_x, int player_y, bool facing_left,
    int player_width, int player_height,
    bool player_collision_eligible,
    int32_t player_x_fp, int32_t player_y_fp,
    int camera_world_x, int camera_world_y,
    const stage_entry_controller_t *stage_entry,
    player_health_state_t *health)
{
    combat_box_t player_box;
    bool result;
    uint8_t character_id = player_health_character_for_selection(
        selected_character);

    (void)facing_left;
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
    health_pickup_diag_tick++;
#else
    (void)player_x_fp;
    (void)player_y_fp;
    (void)camera_world_x;
    (void)camera_world_y;
    (void)stage_entry;
#endif
    if (!player_health_world_pickup_box(
            character_id, player_x, player_y,
            player_width, player_height,
            player_collision_eligible, &player_box)) {
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
        health_pickup_diag_log_probe(
            pool, character_id, player_x, player_y, player_x_fp, player_y_fp,
            player_width, player_height,
            camera_world_x, camera_world_y, player_collision_eligible,
            stage_entry, health, false, false,
            health ? player_health_current(health) : 0u,
            health_pickup_diag_active_mask(pool),
            health_pickup_pool_refill_active(pool));
#endif
        return false;
    }
    {
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
        uint32_t active_before = 0;
        uint8_t hp_before = health ? player_health_current(health) : 0u;
        bool refill_before = health_pickup_pool_refill_active(pool);
        for (size_t i = 0; pool && i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
            if (pool->items[i].active) {
                active_before |= 1u << i;
            }
        }
#endif
        result = health_pickup_pool_try_collect(pool, health, player_box);
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
        health_pickup_diag_log_probe(
            pool, character_id, player_x, player_y, player_x_fp, player_y_fp,
            player_width, player_height,
            camera_world_x, camera_world_y, player_collision_eligible,
            stage_entry, health, result, true, hp_before, active_before,
            refill_before);
#endif
    }
    return result;
}
#endif

static void stage_spawn_train_soldier_drop(
    health_pickup_pool_t *pool,
    stage_enemy_static_attack_outcome_t outcome)
{
#if HEALTH_PICKUPS_ENABLED
    if (!pool || !outcome.destroyed) {
        return;
    }
    for (size_t i = 0; i < outcome.destroyed_count; i++) {
        (void)health_pickup_spawn_enemy_drop(
            pool, STAGE_TRAIN_SOLDIER_OBJECT_ID,
            HEALTH_PICKUP_TRAIN_SOLDIER_DROP_TABLE,
            health_pickup_pool_next_drop_roll(pool),
            outcome.destroyed_world_x[i] * PHYSICS_ONE,
            outcome.destroyed_world_y[i] * PHYSICS_ONE);
    }
#else
    (void)pool;
    (void)outcome;
#endif
}

#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0
static void stage_configure_st00_visual_layers(stage_renderer_config_t *config)
{
    if (!config) {
        return;
    }

    stage_layer_transform_identity(&config->layer_transforms[0]);
    stage_layer_transform_identity(&config->layer_transforms[1]);
    stage_layer_transform_identity(&config->layer_transforms[2]);
    config->layer_transforms[2].x_scale_fp =
        STAGE_LAYER_TRANSFORM_FIXED_ONE / 2;
}

/*
 * The PS1 puts the three searchlight lanes at OT slots 10, 9, and 3.  The
 * terrain renderer owns the single ordered traversal, so it calls back only
 * at the two pre-player lane boundaries.  The post-player slot-3 lane is
 * submitted explicitly after that phase.  No searchlight state is changed by
 * the callback; it is only a submission boundary adapter.
 */
static void stage_draw_st00_searchlight_lane(uint8_t ordering_lane,
                                             void *context)
{
    stage_searchlight_draw_lane(
        (const stage_searchlight_t *)context,
        (stage_searchlight_ordering_lane_t)ordering_lane);
}
#endif

/*
 * ST00 stage startup placement.  The stage renderer remains a fixed viewport;
 * the constants provide the initial visual anchor while the runtime collision
 * module confirms the same surface from the loaded layer-0 descriptors.
 * The source checkpoint's X coordinate is treated as the sprite center; the
 * physics coordinate below remains the existing left edge.
 */
#if STAGE_LOADING_ENABLED
#if STAGE_SUBSTAGE == 1
/* PS1 ST00_01 checkpoint 0: x=144; level-layer 0x38 floor begins at Y=464. */
#define ST00_STAGE_VISUAL_PLAYER_WORLD_X 144
#define ST00_STAGE_PLATFORM_WORLD_Y 464
#else
/* PS1 ST00_00 checkpoint 0: x=200; level-layer 0x38 floor begins at Y=448. */
#define ST00_STAGE_VISUAL_PLAYER_WORLD_X 200
#define ST00_STAGE_PLATFORM_WORLD_Y 448
#endif
/*
 * The original level layer's flat solid tile begins two pixels above the
 * shared N64 exclusive sprite-bottom anchor.  This is the same source
 * probe/artwork bridge established for ST00_00 and keeps the existing physics
 * bounds and character-specific sprite origins unchanged.
 */
#define ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y \
    (ST00_STAGE_PLATFORM_WORLD_Y + 2)
#else
/* Character-only prototype mode has no stage viewport to convert through. */
#define ST00_STAGE_PROTOTYPE_PLAYER_SCREEN_X 120
#endif

/* Set to 1 only for the isolated bucket-ordering overlay test. */
#ifndef PLAYER_RENDER_QUEUE_BUCKET_TEST
#define PLAYER_RENDER_QUEUE_BUCKET_TEST 0
#endif

/* Set to 0 to restore fixed-order Normal X rendering for comparison. */
#ifndef PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED
#define PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED 0
#endif

/* Set to 0 to restore fixed-order Fourth Armor standard rendering. */
#ifndef PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED
#define PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED 0
#endif

/*
 * Isolated Fourth Armor component-crop diagnostic.
 *
 * 0 keeps the normal renderer unchanged. 1 submits only the first component
 * of PL00 pose 0 through the queue. 2 draws that same crop immediately using
 * the existing crop helper.  This is intentionally a diagnostic switch, not a
 * production rendering option.
 */
#ifndef FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
#define FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE 0
#endif

#ifndef FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_POSE_COMPONENT
#define FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_POSE_COMPONENT 0
#endif

/* Set to 0 to compare the retained modular idle path with full-frame output. */
#ifndef FOURTH_ARMOR_FULL_FRAME_RENDERING
#define FOURTH_ARMOR_FULL_FRAME_RENDERING 1
#endif

/* Set to 1 only for targeted Fourth Armor shooting-path log diagnostics. */
#ifndef FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
#define FOURTH_ARMOR_SHOOTING_DIAGNOSTIC 0
#endif

/* Set to 1 for one-time ISViewer diagnostics of the production core-effect
 * load/spawn/draw path.  It does not alter the default render path. */
#ifndef STAGE_EFFECT_RUNTIME_DIAGNOSTICS
#define STAGE_EFFECT_RUNTIME_DIAGNOSTICS 0
#endif

/* Set to 1 for event-based ISViewer tracing of Normal X's existing D-pad
 * double-tap dash path.  This observes the path without changing it. */
#ifndef NORMAL_X_DASH_INPUT_DIAGNOSTICS
#define NORMAL_X_DASH_INPUT_DIAGNOSTICS 0
#endif

/* Set to 1 for bounded ISViewer tracing of the G6 player-damage production
 * path.  This observes state/resource selection and contact rejection without
 * changing simulation, collision, health, or rendering decisions. */
#ifndef G6_PLAYER_DAMAGE_DIAGNOSTICS
#define G6_PLAYER_DAMAGE_DIAGNOSTICS 0
#endif

#if G6_PLAYER_DAMAGE_DIAGNOSTICS
static sprite_t *g6_hurt_trace_sprite;
static uint8_t g6_hurt_trace_character;
static uint8_t g6_hurt_trace_hurt_type;
static uint8_t g6_hurt_trace_step;
static uint8_t g6_hurt_trace_frame;
static bool g6_hurt_trace_active;
static uint32_t g6_hurt_trace_submission_count;
static bool g6_hurt_trace_last_report_valid;
static uint8_t g6_hurt_trace_last_character;
static uint8_t g6_hurt_trace_last_hurt_type;
static uint8_t g6_hurt_trace_last_step;
static uint8_t g6_hurt_trace_last_frame;
static sprite_t *g6_hurt_trace_last_sprite;

static void g6_damage_asset_path(char *path, size_t path_size,
                                 uint8_t character, uint8_t hurt_type,
                                 uint8_t step)
{
    const char *root = character == PLAYER_HEALTH_CHARACTER_ZERO
        ? "Zero" : "X/Normal X";
    snprintf(path, path_size,
             "rom:/%s/damage/animation_%02x/step_%02u.sprite",
             root, (unsigned)player_damage_reaction_animation_id(
                 character, hurt_type), (unsigned)step);
}

static bool g6_damage_trace_key_is_new(void)
{
    return !g6_hurt_trace_last_report_valid ||
           g6_hurt_trace_last_character != g6_hurt_trace_character ||
           g6_hurt_trace_last_hurt_type != g6_hurt_trace_hurt_type ||
           g6_hurt_trace_last_step != g6_hurt_trace_step ||
           g6_hurt_trace_last_frame != g6_hurt_trace_frame ||
           g6_hurt_trace_last_sprite != g6_hurt_trace_sprite;
}

static void g6_damage_trace_mark_reported(void)
{
    g6_hurt_trace_last_report_valid = true;
    g6_hurt_trace_last_character = g6_hurt_trace_character;
    g6_hurt_trace_last_hurt_type = g6_hurt_trace_hurt_type;
    g6_hurt_trace_last_step = g6_hurt_trace_step;
    g6_hurt_trace_last_frame = g6_hurt_trace_frame;
    g6_hurt_trace_last_sprite = g6_hurt_trace_sprite;
}

static void g6_damage_log_hurt_transition(
    Character selected_character, const player_damage_reaction_state_t *reaction,
    bool death_active)
{
    static bool valid;
    static bool last_active;
    static uint8_t last_selected;
    bool active = reaction && reaction->active;

    if (valid && last_active == active &&
        last_selected == (uint8_t)selected_character) {
        return;
    }
    valid = true;
    last_active = active;
    last_selected = (uint8_t)selected_character;
    debugf("g6-hurt-transition: selected=%u player_state=%s "
           "reaction_character=%u hurt_animation=0x%02X "
           "frame_index=%u resolved_frame=0x%02X "
           "ps1_reference_animation=0x21 ps1_reference_frame=0x6A "
           "death_active=%u\n",
           (unsigned)selected_character,
           active ? "hurt" : (death_active ? "death" : "normal"),
           reaction ? (unsigned)reaction->character_id : 0xFFu,
           active ? (unsigned)reaction->animation_id : 0u,
           active ? (unsigned)reaction->animation_step : 0xFFu,
           active ? (unsigned)player_damage_reaction_frame_id(reaction) : 0xFFu,
           death_active ? 1u : 0u);
}

static void g6_damage_trace_prepare(
    Character selected_character, const player_damage_reaction_state_t *reaction,
    sprite_t *sprite)
{
    g6_hurt_trace_active = reaction && reaction->active &&
        selected_character == CHARACTER_NORMAL_X;
    g6_hurt_trace_sprite = g6_hurt_trace_active ? sprite : NULL;
    g6_hurt_trace_character = reaction ? reaction->character_id : 0xFFu;
    g6_hurt_trace_hurt_type = reaction ? reaction->hurt_type : 0u;
    g6_hurt_trace_step = reaction ? reaction->animation_step : 0xFFu;
    g6_hurt_trace_frame = g6_hurt_trace_active
        ? player_damage_reaction_frame_id(reaction) : 0xFFu;
    g6_hurt_trace_submission_count = 0;
}

static void g6_damage_log_hurt_submission(
    sprite_t *sprite, const char *renderer, const char *command,
    bool fallback)
{
    char path[112];
    tex_format_t format;
    bool new_key;

    if (!g6_hurt_trace_active || !sprite || sprite != g6_hurt_trace_sprite) {
        return;
    }
    new_key = g6_damage_trace_key_is_new();
    g6_hurt_trace_submission_count++;
    if (!new_key && g6_hurt_trace_submission_count == 1) {
        return;
    }
    g6_damage_asset_path(path, sizeof(path), g6_hurt_trace_character,
                         g6_hurt_trace_hurt_type, g6_hurt_trace_step);
    format = sprite_get_format(sprite);
    debugf("g6-hurt-submit: selected=%u reaction_character=%u "
           "hurt_animation=0x%02X frame_index=%u resolved_frame=0x%02X "
           "asset_path=%s sprite=%p dimensions=%ux%u format=%s "
           "palette_colors=%d palette_index=%u tlut=%s renderer=%s "
           "command=%s fallback=%u duplicate=%u\n",
           (unsigned)CHARACTER_NORMAL_X,
           (unsigned)g6_hurt_trace_character,
           (unsigned)player_damage_reaction_animation_id(
               g6_hurt_trace_character, g6_hurt_trace_hurt_type),
           (unsigned)g6_hurt_trace_step, (unsigned)g6_hurt_trace_frame,
           path, (void *)sprite, (unsigned)sprite->width,
           (unsigned)sprite->height, tex_format_name(format),
           sprite_get_palette_used_colors(sprite), 0u,
           (format == FMT_CI4 || format == FMT_CI8) ? "auto_sprite_blit" : "none",
           renderer ? renderer : "unknown", command ? command : "unknown",
           fallback ? 1u : 0u,
           g6_hurt_trace_submission_count > 1 ? 1u : 0u);
    g6_damage_trace_mark_reported();
}

static void g6_damage_log_hurt_no_submission(void)
{
    if (!g6_hurt_trace_active || !g6_hurt_trace_sprite ||
        !g6_damage_trace_key_is_new()) {
        return;
    }
    debugf("g6-hurt-submit: selected=%u reaction_character=%u "
           "hurt_animation=0x%02X frame_index=%u resolved_frame=0x%02X "
           "asset_path=unsubmitted sprite=%p renderer=none command=none "
           "fallback=0 duplicate=0\n",
           (unsigned)CHARACTER_NORMAL_X, (unsigned)g6_hurt_trace_character,
           (unsigned)player_damage_reaction_animation_id(
               g6_hurt_trace_character, g6_hurt_trace_hurt_type),
           (unsigned)g6_hurt_trace_step, (unsigned)g6_hurt_trace_frame,
           (void *)g6_hurt_trace_sprite);
    g6_damage_trace_mark_reported();
}

static void g6_damage_log_presentation(
    Character selected_character, const player_damage_reaction_state_t *reaction,
    bool death_active, bool death_rendering, uint8_t frame_id,
    uint8_t hurt_type, uint8_t step, const char *branch, sprite_t *sprite)
{
    static bool valid;
    static uint8_t last_selected;
    static uint8_t last_reaction_character;
    static uint8_t last_hurt_type;
    static uint8_t last_step;
    static uint8_t last_frame;
    static uint8_t last_branch;
    static uint16_t last_width;
    static uint16_t last_height;
    uint8_t branch_id = branch && branch[0] == 'd' && branch[1] == 'e' ? 1u :
                        branch && branch[0] == 'd' && branch[1] == 'a' ? 2u :
                        branch && branch[0] == 'h' ? 3u : 0u;
    uint8_t reaction_character = reaction ? reaction->character_id : 0xFFu;
    uint16_t width = sprite ? sprite->width : 0u;
    uint16_t height = sprite ? sprite->height : 0u;
    if (valid && last_selected == (uint8_t)selected_character &&
        last_reaction_character == reaction_character &&
        last_hurt_type == hurt_type && last_step == step &&
        last_frame == frame_id && last_branch == branch_id &&
        last_width == width && last_height == height) {
        return;
    }
    valid = true;
    last_selected = (uint8_t)selected_character;
    last_reaction_character = reaction_character;
    last_hurt_type = hurt_type;
    last_step = step;
    last_frame = frame_id;
    last_branch = branch_id;
    last_width = width;
    last_height = height;
    if (reaction_character == PLAYER_HEALTH_CHARACTER_ZERO) {
        const char *root = "Zero";
        debugf("g6-damage-present: selected=%u reaction_character=%u "
               "hurt_animation=0x%02X step=%u frame=0x%02X "
               "sprite=rom:/%s/damage/animation_%02x/step_%02u.sprite "
               "dimensions=%ux%u branch=%s death_active=%u visible=%u\n",
               (unsigned)selected_character, (unsigned)reaction_character,
               (unsigned)player_damage_reaction_animation_id(
                   reaction_character, hurt_type), (unsigned)step,
               (unsigned)frame_id, root,
               (unsigned)player_damage_reaction_animation_id(
                   reaction_character, hurt_type),
               (unsigned)step, (unsigned)width, (unsigned)height,
               branch ? branch : "none", death_active ? 1u : 0u,
               death_rendering ? 1u : 0u);
    } else {
        const char *root = "X/Normal X";
        debugf("g6-damage-present: selected=%u reaction_character=%u "
               "hurt_animation=0x%02X step=%u frame=0x%02X "
               "sprite=rom:/%s/damage/animation_%02x/step_%02u.sprite "
               "dimensions=%ux%u branch=%s death_active=%u visible=%u\n",
               (unsigned)selected_character, (unsigned)reaction_character,
               (unsigned)player_damage_reaction_animation_id(
                   reaction_character, hurt_type), (unsigned)step,
               (unsigned)frame_id, root,
               (unsigned)player_damage_reaction_animation_id(
                   reaction_character, hurt_type),
               (unsigned)step, (unsigned)width, (unsigned)height,
               branch ? branch : "none", death_active ? 1u : 0u,
               death_rendering ? 1u : 0u);
    }
}

static void g6_damage_log_contact(
    uint8_t character_id, uint32_t enemy_index, const combat_box_t *hurtbox,
    const combat_attack_t *attack, bool intersects, const char *reason,
    const player_health_state_t *health)
{
    static bool valid;
    static uint8_t last_character;
    static uint32_t last_enemy;
    static uint8_t last_intersects;
    static uint8_t last_reason;
    uint8_t reason_id = reason && reason[0] == 'g' ? 1u :
                        reason && reason[0] == 'i' ? 2u :
                        reason && reason[0] == 'h' ? 3u : 4u;
    if (valid && last_character == character_id && last_enemy == enemy_index &&
        last_intersects == (uint8_t)intersects && last_reason == reason_id) {
        return;
    }
    valid = true;
    last_character = character_id;
    last_enemy = enemy_index;
    last_intersects = (uint8_t)intersects;
    last_reason = reason_id;
    debugf("g6-damage-contact: character=%u enemy=%u intersection=%u "
           "reason=%s hp=%u immunity=%u hurtbox=(%d,%d,%u,%u) "
           "attack=(%d,%d,%d,%d)\n",
           (unsigned)character_id, (unsigned)enemy_index,
           intersects ? 1u : 0u, reason ? reason : "unknown",
           (unsigned)player_health_current(health),
           (unsigned)player_health_immunity_ticks(health),
           hurtbox ? hurtbox->x : 0, hurtbox ? hurtbox->y : 0,
           hurtbox ? (unsigned)hurtbox->width : 0u,
           hurtbox ? (unsigned)hurtbox->height : 0u,
           attack ? attack->x : 0, attack ? attack->y : 0,
           attack ? attack->local_box.x : 0,
           attack ? attack->local_box.width : 0);
}

static void g6_damage_log_runtime_state(
    Character selected_character, const player_health_state_t *health,
    const player_damage_reaction_state_t *reaction,
    const player_death_sequence_state_t *death)
{
    static bool valid;
    static uint8_t last_selected;
    static uint8_t last_hp;
    static uint8_t last_hurt_active;
    static uint8_t last_death_active;
    uint8_t hp = player_health_current(health);
    uint8_t immunity = player_health_immunity_ticks(health);
    uint8_t hurt_active = reaction && reaction->active ? 1u : 0u;
    uint8_t death_active = player_death_sequence_is_active(death) ? 1u : 0u;
    if (valid && last_selected == (uint8_t)selected_character &&
        last_hp == hp &&
        last_hurt_active == hurt_active && last_death_active == death_active) {
        return;
    }
    valid = true;
    last_selected = (uint8_t)selected_character;
    last_hp = hp;
    last_hurt_active = hurt_active;
    last_death_active = death_active;
    debugf("g6-damage-state: selected=%u initial_or_transition=1 hp=%u/%u "
           "death_active=%u hurt_active=%u immunity=%u\n",
           (unsigned)selected_character, (unsigned)hp,
           (unsigned)player_health_max(health), (unsigned)death_active,
           (unsigned)hurt_active, (unsigned)immunity);
}
#endif

/* Set to 1 for event-based ISViewer tracing of simultaneous camera movement,
 * deadband transitions, and final rendered camera coordinates. */
#ifndef STAGE_CAMERA_RUNTIME_DIAGNOSTICS
#define STAGE_CAMERA_RUNTIME_DIAGNOSTICS 0
#endif

#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
static const char *stage_camera_diagnostic_deadband_label(int status)
{
    if (status < 0) {
        return "above";
    }
    if (status > 0) {
        return "below";
    }
    return "inside";
}
#endif

/* Startup character selection is a build-time development configuration. */
#ifndef MMX4_STARTUP_CHARACTER
#define MMX4_STARTUP_CHARACTER 0
#endif

#ifndef MMX4_CHARACTER_SCOPED_INIT
#define MMX4_CHARACTER_SCOPED_INIT 1
#endif

#ifndef MMX4_STARTUP_PROFILE
#define MMX4_STARTUP_PROFILE 0
#endif

#ifndef MMX4_SKIP_CI4_SUPPORT
#define MMX4_SKIP_CI4_SUPPORT 1
#endif

/* Character switching remains in the source for later re-enablement, but is
 * intentionally disabled while initialization is character-scoped. */
#ifndef MMX4_LIVE_CHARACTER_SWITCHING
#define MMX4_LIVE_CHARACTER_SWITCHING 0
#endif

#ifndef HITSTOP_RUNTIME_DIAGNOSTIC
#define HITSTOP_RUNTIME_DIAGNOSTIC 0
#endif

#ifndef STAGE_READY_RUNTIME_DIAGNOSTIC
#define STAGE_READY_RUNTIME_DIAGNOSTIC 0
#endif

#define HITSTOP_RUNTIME_DIAGNOSTIC_FRAME_LIMIT 600u
#define HITSTOP_RUNTIME_DIAGNOSTIC_TICK_LIMIT 2048u
#define HITSTOP_RUNTIME_DIAGNOSTIC_EVENT_LIMIT 64u
#define STAGE_READY_RUNTIME_DIAGNOSTIC_FRAME_LIMIT 600u
#define STAGE_READY_RUNTIME_DIAGNOSTIC_LIFECYCLE_LINE_LIMIT 8192u
#define STAGE_READY_RUNTIME_DIAGNOSTIC_SCHEDULER_LINE_LIMIT 2048u
#define STAGE_READY_RUNTIME_DIAGNOSTIC_RENDER_LINE_LIMIT 4096u
#define STAGE_READY_RUNTIME_DIAGNOSTIC_TICK_LIMIT 2048u

#if MMX4_STARTUP_CHARACTER != 0 && MMX4_STARTUP_CHARACTER != 2
#error "MMX4_STARTUP_CHARACTER must select Normal X (0) or Zero (2)"
#endif

// ============================================================================
// STAGE 1: CONSTANTS, TYPES, AND SPRITE COORDINATE TABLES
// ============================================================================
// #define creates named constants so magic numbers aren't scattered through code.
#define IDLE_FRAME_COUNT 10
#define WALK_FRAME_COUNT 16
#define WALK_ANIMATION_STEP_COUNT 16
#define WALK_START_STEP_COUNT 2
#define WALK_LOOP_STEP_COUNT 14
#define NORMAL_X_WALK_SHOOT_FRAME_COUNT 16
#define NORMAL_X_WALK_SHOOT_START_STEP_COUNT 3
#define NORMAL_X_WALK_SHOOT_LOOP_STEP_COUNT 14
#define NORMAL_X_WALK_SHEET_WIDTH 214
#define NORMAL_X_WALK_SHEET_HEIGHT 218
#define NORMAL_X_WALK_CANVAS_SIZE 60
#define NORMAL_X_WALK_VISIBLE_LEFT 13
#define JUMP_FRAME_COUNT 4
#define FALL_FRAME_COUNT 4
#define SHOOT_FRAME_COUNT 7
#define FULL_CHARGE_FRAME_COUNT 7
#define DASH_FRAME_COUNT 9
#define ZERO_IDLE_FRAME_COUNT 6
#define ZERO_IDLE_STEP_COUNT 12
#define ZERO_MOVEMENT_FRAME_COUNT 32
#define ZERO_DASH_FRAME_FIRST 44
#define ZERO_DASH_FRAME_COUNT 9
#define SHOOT_ATTACK_POSE_TICKS 20
#define PARTIAL_SHOOT_ATTACK_POSE_TICKS 25
#define FULL_SHOOT_ATTACK_POSE_TICKS 35
#define BUSTER_CHARGE_MAX_TICKS 90
#define BUSTER_CHARGE_PARTIAL_TICKS 25
#define BUSTER_CHARGE_FULL_TICKS 90
#define NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS 15
#define IDLE_FRAME_TICKS 8
#define JUMP_FALL_ATLAS_SOURCE_Y 548

typedef enum {
    FOURTH_ANIMATION_IDLE,
    FOURTH_ANIMATION_IDLE_LOW_HP,
    FOURTH_ANIMATION_WALK,
    FOURTH_ANIMATION_JUMP,
    FOURTH_ANIMATION_FALL,
    FOURTH_ANIMATION_DASH,
    FOURTH_ANIMATION_DASH_END,
} FourthArmorAnimation;

// A struct groups related variables together into one single record.
typedef struct {
    int x;
    int y;
    int width;
    int height;
} SpriteRect;

#if GAMEPLAY_CLOCK_TRACE
typedef struct {
    int active;
    int launched;
    int32_t x_fp;
    int32_t y_fp;
    int32_t velocity_x_fp;
    int32_t velocity_y_fp;
    uint32_t combat_token;
} GameplayClockProjectileSnapshot;
#endif

// The cleaned 32x32 projectile frames have these measured cannon-facing
// edges: frame 0x77 starts at x=2 (or x=29 after mirroring), while frames
// 0x78-0x7A start at x=1 (or x=30 after mirroring).  These are artwork
// bounds, not gameplay movement constants.
#define NORMAL_X_BUSTER_ART_CENTER_Y 19
static const int normal_x_buster_art_center_y[] = { 19, 19, 19, 16 };
#define NORMAL_X_FULL_BUSTER_ART_CENTER_Y 16

typedef struct {
    SpriteRect rect;
    int origin_x;
    int origin_y;
} ChargedShotFrame;

typedef struct {
    uint8_t tile_index;
    int8_t dx;
    int8_t dy;
    uint8_t flags;
    uint8_t draw_order;
    uint16_t clut;
    const char *path;
    sprite_t *sprite;
} FourthBusterPiece;

typedef struct {
    int frame_id;
    int piece_count;
    FourthBusterPiece pieces[3];
} FourthBusterFrame;

typedef struct {
    int frame_id;
    int width;
    int height;
    int origin_x;
    int origin_y;
    int mirror_origin_x;
    const char *before_path;
    const char *after_path;
    sprite_t *before_sprite;
    sprite_t *after_sprite;
} FourthBusterLayerFrame;

// PL00 subtable 7 metadata; original offsets and piece order are unchanged.
static FourthBusterFrame fourth_buster_frames[] = {
    { 85, 2, { { 9,-27,-17,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_85_piece_00.sprite",NULL }, { 10,-11,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_85_piece_01.sprite",NULL } } },
    { 86, 2, { { 9,-27,-17,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_86_piece_00.sprite",NULL }, { 10,-11,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_86_piece_01.sprite",NULL } } },
    { 87, 2, { { 9,-26,-17,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_87_piece_00.sprite",NULL }, { 10,-10,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_87_piece_01.sprite",NULL } } },
    { 88, 1, { { 12,6,-28,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_88_piece_00.sprite",NULL } } },
    { 89, 1, { { 12,7,-28,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_89_piece_00.sprite",NULL } } },
    { 90, 2, { { 11,-10,-33,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_90_piece_00.sprite",NULL }, { 12,-10,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_90_piece_01.sprite",NULL } } },
    { 91, 2, { { 11,-13,-15,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_91_piece_00.sprite",NULL }, { 10,-21,-23,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_91_piece_01.sprite",NULL } } },
    { 92, 3, { { 8,-20,-15,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_92_piece_00.sprite",NULL }, { 9,-4,-15,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_92_piece_01.sprite",NULL }, { 10,-4,1,0,8,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_92_piece_02.sprite",NULL } } },
};

// Full-canvas base layers retain the shared PL00 origin. They are submitted
// around the independent subtable 7 Buster: subtable 8/5, then 7, then 6.
static FourthBusterLayerFrame fourth_buster_layer_frames[] = {
    { 85,48,48,27,25,1,"rom:/X/Fourth Armor/Buster layers/frame_85_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_85_after.sprite",NULL,NULL },
    { 86,48,48,27,25,1,"rom:/X/Fourth Armor/Buster layers/frame_86_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_86_after.sprite",NULL,NULL },
    { 87,48,48,27,25,1,"rom:/X/Fourth Armor/Buster layers/frame_87_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_87_after.sprite",NULL,NULL },
    { 88,49,51,26,28,1,"rom:/X/Fourth Armor/Buster layers/frame_88_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_88_after.sprite",NULL,NULL },
    { 89,49,51,25,28,1,"rom:/X/Fourth Armor/Buster layers/frame_89_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_89_after.sprite",NULL,NULL },
    { 90,48,56,26,33,1,"rom:/X/Fourth Armor/Buster layers/frame_90_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_90_after.sprite",NULL,NULL },
    { 91,48,48,26,25,1,"rom:/X/Fourth Armor/Buster layers/frame_91_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_91_after.sprite",NULL,NULL },
    { 92,48,48,26,25,1,"rom:/X/Fourth Armor/Buster layers/frame_92_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_92_after.sprite",NULL,NULL },
};

// Tracks which optional Fourth Armor overlays are currently active
// (0 = off, 1 = on). These flags are intentionally independent. They only
// affect draw_fourth_armor_overlays(); the complete Fourth Armor atlas and
// complete shooting-pose branches remain separate rendering paths.
typedef struct {
    int head;
    int body;
    int arm;
    int leg;
} FourthArmorFlags;

// display_show presents queued buffers on VI interrupts. Count those VBlanks
// so walking animation time follows display refreshes instead of loop speed.
static volatile uint32_t display_vblank_count;
static volatile uint32_t display_last_vblank_ticks;

uint32_t mmx4_display_vblank_count(void)
{
    return display_vblank_count;
}

typedef struct {
    const char *name;
    uint32_t start_ticks;
    uint32_t elapsed_ticks;
    uint32_t requested_count;
    uint32_t loaded_count;
    uint32_t failed_count;
    uint32_t decoded_surface_bytes;
    uint32_t decoded_palette_bytes;
} startup_profile_phase_t;

static startup_profile_phase_t *startup_profile_active_phase;

static void startup_profile_begin(startup_profile_phase_t *phase,
                                  const char *name)
{
    if (!phase) {
        return;
    }
    memset(phase, 0, sizeof(*phase));
    phase->name = name;
    phase->start_ticks = TICKS_READ();
    startup_profile_active_phase = phase;
}

static void startup_profile_end(startup_profile_phase_t *phase)
{
    if (!phase) {
        return;
    }
    phase->elapsed_ticks = TICKS_DISTANCE(phase->start_ticks, TICKS_READ());
    if (startup_profile_active_phase == phase) {
        startup_profile_active_phase = NULL;
    }
#if MMX4_STARTUP_PROFILE
    debugf("startup-profile: phase=%s elapsed_us=%u requested=%u loaded=%u "
           "failed=%u decoded_surface_bytes=%u decoded_palette_bytes=%u\n",
           phase->name ? phase->name : "unknown",
           (unsigned)TICKS_TO_US(phase->elapsed_ticks),
           (unsigned)phase->requested_count,
           (unsigned)phase->loaded_count,
           (unsigned)phase->failed_count,
           (unsigned)phase->decoded_surface_bytes,
           (unsigned)phase->decoded_palette_bytes);
#else
    (void)phase;
#endif
}

static void startup_profile_report_skipped(const char *name)
{
#if MMX4_STARTUP_PROFILE
    debugf("startup-profile: phase=%s skipped=1 requested=0 loaded=0 "
           "failed=0 decoded_surface_bytes=0 decoded_palette_bytes=0\n",
           name ? name : "unknown");
#else
    (void)name;
#endif
}

/* sprite_load returns the final uncompressed sprite allocation.  The
 * profiler records its decoded texture/palette surfaces without changing the
 * loader or adding a second DFS read.  Allocator metadata and extended sprite
 * sections are intentionally not guessed here. */
static sprite_t *startup_profile_sprite_load(const char *path)
{
    uint32_t load_start = TICKS_READ();
    sprite_t *sprite = sprite_load(path);
    startup_profile_phase_t *phase = startup_profile_active_phase;

    if (!phase) {
        return sprite;
    }
    phase->requested_count++;
    if (!sprite) {
        phase->failed_count++;
    } else {
        surface_t pixels = sprite_get_pixels(sprite);
        int palette_colors = sprite_get_palette_used_colors(sprite);
        phase->loaded_count++;
        phase->decoded_surface_bytes +=
            (uint32_t)pixels.stride * (uint32_t)pixels.height;
        if (palette_colors > 0) {
            phase->decoded_palette_bytes += (uint32_t)palette_colors * 2u;
        }
    }
    phase->elapsed_ticks += TICKS_DISTANCE(load_start, TICKS_READ());
    return sprite;
}

/* Keep the production call sites unchanged while allowing the startup
 * profiler to observe every sprite load from this translation unit. */
#define sprite_load(path) startup_profile_sprite_load(path)

static void load_player_damage_sprites(
    sprite_t *sprites[PLAYER_DAMAGE_REACTION_HURT_TYPE_COUNT]
                       [PLAYER_DAMAGE_REACTION_MAX_STEPS],
    uint8_t character_id)
{
    const char *root = character_id == PLAYER_HEALTH_CHARACTER_ZERO
        ? "Zero" : "X/Normal X";
    for (uint8_t hurt_type = 1;
         hurt_type <= PLAYER_DAMAGE_REACTION_HURT_TYPE_COUNT; hurt_type++) {
        uint8_t step_count = player_damage_reaction_step_count(
            character_id, hurt_type);
        for (uint8_t step = 0; step < step_count; step++) {
            char path[112];
            snprintf(path, sizeof(path),
                     "rom:/%s/damage/animation_%02x/step_%02u.sprite",
                     root, player_damage_reaction_animation_id(
                         character_id, hurt_type), (unsigned)step);
            sprites[hurt_type - 1u][step] = sprite_load(path);
            if (!sprites[hurt_type - 1u][step]) {
                debugf("player-damage: asset-load-failure character=%u "
                       "hurt_type=%u step=%u asset=%s\n",
                       (unsigned)character_id, (unsigned)hurt_type,
                       (unsigned)step, path);
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
            } else if (character_id == PLAYER_HEALTH_CHARACTER_NORMAL_X) {
                sprite_t *sprite = sprites[hurt_type - 1u][step];
                tex_format_t format = sprite_get_format(sprite);
                debugf("g6-hurt-asset-load: character=%u hurt_animation=0x%02X "
                       "frame_index=%u asset_path=%s sprite=%p "
                       "dimensions=%ux%u format=%s palette_colors=%d "
                       "palette_index=%u tlut=%s\n",
                       (unsigned)character_id,
                       (unsigned)player_damage_reaction_animation_id(
                           character_id, hurt_type),
                       (unsigned)step, path, (void *)sprite,
                       (unsigned)sprite->width, (unsigned)sprite->height,
                       tex_format_name(format),
                       sprite_get_palette_used_colors(sprite), 0u,
                       (format == FMT_CI4 || format == FMT_CI8)
                           ? "auto_sprite_blit" : "none");
#endif
            }
        }
    }
}

static void load_player_death_orb_sprites(
    sprite_t *sprites[PLAYER_DEATH_ORB_FRAME_LAST -
                      PLAYER_DEATH_ORB_FRAME_FIRST + 1],
    uint8_t character_id)
{
    const char *root = character_id == PLAYER_HEALTH_CHARACTER_ZERO
        ? "Zero" : "X";
    for (uint8_t frame_id = PLAYER_DEATH_ORB_FRAME_FIRST;
         frame_id <= PLAYER_DEATH_ORB_FRAME_LAST; frame_id++) {
        char path[80];
        snprintf(path, sizeof(path), "rom:/%s/death_orb/frame_%02X.sprite",
                 root, frame_id);
        sprites[frame_id - PLAYER_DEATH_ORB_FRAME_FIRST] = sprite_load(path);
        if (!sprites[frame_id - PLAYER_DEATH_ORB_FRAME_FIRST]) {
            debugf("player-death: orb asset-load-failure character=%u "
                   "frame=0x%02X asset=%s\n", (unsigned)character_id,
                   (unsigned)frame_id, path);
        }
    }
}

static void count_display_vblank(void) {
    display_vblank_count++;
    display_last_vblank_ticks = TICKS_READ();
}

#define RENDER_CAMERA_VBLANK_HZ 60u
#define RENDER_CAMERA_FRACTION_ONE 256u
#define RENDER_CAMERA_MAX_INTERPOLATED_STEP 16

static uint32_t render_camera_interpolation_fraction(
    uint32_t simulation_vblank_ticks)
{
    const uint32_t vblank_period_ticks =
        TICKS_PER_SECOND / RENDER_CAMERA_VBLANK_HZ;
    int32_t elapsed_ticks = TICKS_DISTANCE(simulation_vblank_ticks,
                                           TICKS_READ());

    if (elapsed_ticks <= 0 || vblank_period_ticks == 0) {
        return 0;
    }
    if ((uint32_t)elapsed_ticks >= vblank_period_ticks) {
        return RENDER_CAMERA_FRACTION_ONE;
    }
    return (uint32_t)(((uint64_t)(uint32_t)elapsed_ticks *
                       RENDER_CAMERA_FRACTION_ONE) /
                      vblank_period_ticks);
}

static int render_camera_interpolate_coordinate(int previous,
                                                int current,
                                                uint32_t fraction)
{
    int64_t numerator = (int64_t)(current - previous) * fraction;

    if (numerator >= 0) {
        numerator += RENDER_CAMERA_FRACTION_ONE / 2;
    } else {
        numerator -= RENDER_CAMERA_FRACTION_ONE / 2;
    }
    return previous + (int)(numerator / RENDER_CAMERA_FRACTION_ONE);
}

static int render_camera_coordinate_delta(int previous, int current)
{
    int delta = current - previous;
    return delta < 0 ? -delta : delta;
}

static bool submit_player_sprite_full_with_order(
    render_queue_t *queue, const render_queue_order_t *order,
    sprite_t *sprite, int draw_x, int draw_y, int flip_x);

static void draw_normal_x_projectiles(
    render_queue_t *queue,
    const NormalXBusterProjectile *projectiles,
    sprite_t *const *low_frames,
    sprite_t *const *mid_projectile_frames,
    sprite_t *const *mid_muzzle_frames,
    sprite_t *const *full_projectile_frames,
    sprite_t *const *full_ring_frames,
    int camera_world_x, int camera_world_y)
{
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
        const NormalXBusterProjectile *projectile = &projectiles[i];
        sprite_t *frame = NULL;
        if (!projectile->active) {
            continue;
        }

        if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID &&
            !projectile->launched && mid_muzzle_frames) {
            int muzzle_frame = projectile->launch_ticks;
            if (muzzle_frame >= NORMAL_X_MID_MUZZLE_TICKS) {
                muzzle_frame = NORMAL_X_MID_MUZZLE_TICKS - 1;
            }
            sprite_t *muzzle = mid_muzzle_frames[muzzle_frame];
            if (muzzle) {
                submit_player_sprite_full_with_order(
                    queue,
                    &(render_queue_order_t){
                        .group = 0,
                        .priority = 2,
                        .fixed_ot_slot = -1,
                        .object_id = (uint16_t)i,
                        .piece_serial = 0,
                        .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
                    },
                    muzzle,
                    projectile->effect_x_fp / PHYSICS_ONE - camera_world_x - 16,
                    projectile->effect_y_fp / PHYSICS_ONE - camera_world_y - 16,
                    projectile->facing_left);
            }
        } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL &&
                   projectile->effect_ticks < NORMAL_X_FULL_RING_TICKS &&
                   full_ring_frames) {
            int ring_frame = projectile->effect_ticks / NORMAL_X_FULL_RING_FRAME_TICKS;
            if (ring_frame >= NORMAL_X_FULL_RING_FRAME_COUNT) {
                ring_frame = NORMAL_X_FULL_RING_FRAME_COUNT - 1;
            }
            sprite_t *ring = full_ring_frames[ring_frame];
            if (ring) {
                submit_player_sprite_full_with_order(
                    queue,
                    &(render_queue_order_t){
                        .group = 0,
                        .priority = 2,
                        .fixed_ot_slot = -1,
                        .object_id = (uint16_t)i,
                        .piece_serial = 0,
                        .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
                    },
                    ring,
                    projectile->effect_x_fp / PHYSICS_ONE - camera_world_x - 32,
                    projectile->effect_y_fp / PHYSICS_ONE - camera_world_y - 40,
                    projectile->facing_left);
            }
        }

        if (projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW) {
            frame = low_frames[projectile->animation_frame];
        } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID) {
            frame = mid_projectile_frames[projectile->animation_frame];
        } else {
            frame = full_projectile_frames[projectile->animation_frame];
        }
        if (!frame) {
            continue;
        }
        // Frame 0x7A's extracted artwork is three pixels higher within its
        // 32x32 canvas.  Keep its visible center on the same muzzle anchor;
        // this changes only the render offset, not projectile movement.
        int frame_y = projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL
            ? NORMAL_X_FULL_BUSTER_ART_CENTER_Y
            : projectile->effect == NORMAL_X_BUSTER_EFFECT_MID
                ? NORMAL_X_BUSTER_ART_CENTER_Y
                : normal_x_buster_art_center_y[projectile->animation_frame];
        // The extracted green projectile art is authored in the opposite
        // horizontal orientation from the existing low-charge frames.  Keep
        // the low-charge flip unchanged, but invert only the mid/full shot
        // projectile draw so it points along X's firing direction.
        int projectile_flip_x = projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW
            ? projectile->facing_left : !projectile->facing_left;
        submit_player_sprite_full_with_order(
            queue,
            &(render_queue_order_t){
                .group = 0,
                .priority = 2,
                .fixed_ot_slot = -1,
                .object_id = (uint16_t)i,
                .piece_serial = 1,
                .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
            },
            frame,
            projectile->x_fp / PHYSICS_ONE - camera_world_x,
            projectile->y_fp / PHYSICS_ONE - camera_world_y +
                NORMAL_X_BUSTER_ART_CENTER_Y - frame_y,
            projectile_flip_x);
    }
}

static void draw_stage_combat_effects(
    const combat_effect_system_t *effects,
    sprite_t *const *blast_frames,
    sprite_t *const *smoke_frames,
    int camera_world_x, int camera_world_y)
{
    combat_effect_draw_item_t draw_items[COMBAT_EFFECT_CAPACITY];
    size_t draw_count;
    bool any = false;
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
    uint32_t diagnostic_active = 0;
    uint32_t diagnostic_submitted = 0;
#endif

    if (!effects || !blast_frames || !smoke_frames) {
        return;
    }
    draw_count = combat_effects_build_render_list(
        effects, draw_items, COMBAT_EFFECT_CAPACITY);
    for (size_t index = 0; index < draw_count; index++) {
        const combat_effect_draw_item_t *item = &draw_items[index];
        sprite_t *sprite;
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        diagnostic_active++;
#endif
        sprite = item->kind == COMBAT_EFFECT_KIND_BLAST
            ? blast_frames[item->frame_id]
            : smoke_frames[item->variant == 0 ? item->frame_id - 0x12 :
                          7 + item->frame_id - 0x19];
        if (!sprite) {
            continue;
        }
        if (!any) {
            rdpq_mode_push();
            rdpq_set_mode_standard();
            /* ST00_00 leaves the stage in CI4/TLUT_RGBA16 mode.  The
             * extracted effect sprites are RGBA32; establish the non-indexed
             * state before issuing the draw, even though sprite_blit also
             * derives this from the sprite format. */
            rdpq_mode_tlut(TLUT_NONE);
            rdpq_mode_alphacompare(1);
            any = true;
        }
        /* The extracted 64x64 canvas keeps the PS1 object origin at (32,32).
         * The effect position remains world-space until this final draw. */
        rdpq_sprite_blit(sprite,
                         item->world_x - camera_world_x - 32,
                         item->world_y - camera_world_y - 32,
                         NULL);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        diagnostic_submitted++;
#endif
    }
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
    if (diagnostic_active != 0) {
        debugf("core effect draw: active=%u submitted=%u camera=(%d,%d)\n",
               (unsigned)diagnostic_active,
               (unsigned)diagnostic_submitted,
               camera_world_x, camera_world_y);
    }
#endif
}

static void draw_stage_rejection_feedback(
    const rejection_feedback_effect_system_t *effects,
    sprite_t *const *frames, int camera_world_x, int camera_world_y)
{
    static const int origin_x[REJECTION_FEEDBACK_FRAME_COUNT] = {
        24, 32, 32, 32, 34,
    };
    static const int origin_y[REJECTION_FEEDBACK_FRAME_COUNT] = {
        16, 32, 32, 32, 34,
    };
    rejection_feedback_draw_item_t items[
        REJECTION_FEEDBACK_EFFECT_CAPACITY];
    size_t count;
    bool any = false;

    if (!effects || !frames) {
        return;
    }
    count = rejection_feedback_effects_build_render_list(
        effects, items, REJECTION_FEEDBACK_EFFECT_CAPACITY);
    for (size_t index = 0; index < count; index++) {
        const rejection_feedback_draw_item_t *item = &items[index];
        uint8_t frame_index = item->frame_id - 0x0E;
        sprite_t *sprite;

        if (frame_index >= REJECTION_FEEDBACK_FRAME_COUNT) {
            continue;
        }
        sprite = frames[frame_index];
        if (!sprite) {
            continue;
        }
        if (!any) {
            rdpq_mode_push();
            rdpq_set_mode_standard();
            rdpq_mode_tlut(TLUT_RGBA16);
            rdpq_mode_alphacompare(1);
            any = true;
        }
        rdpq_sprite_blit(sprite,
                         item->world_x - camera_world_x - origin_x[frame_index],
                         item->world_y - camera_world_y - origin_y[frame_index],
                         &(rdpq_blitparms_t){
                             .flip_x = item->facing_left,
                         });
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        debugf("core rejection draw: serial=%u frame=0x%02X world=(%d,%d) "
               "facing_left=%u\n", (unsigned)item->serial,
               (unsigned)item->frame_id, item->world_x, item->world_y,
               item->facing_left ? 1u : 0u);
#endif
    }
    if (any) {
        rdpq_mode_pop();
    }
}

static void draw_player_death_orbs(
    const player_death_sequence_state_t *death,
    sprite_t *const *sprites, int character_id,
    int camera_world_x, int camera_world_y)
{
    player_death_orb_draw_item_t items[PLAYER_DEATH_ORB_CAPACITY];
    size_t count;

    if (!death || !sprites || character_id < 0 || character_id > 1) {
        return;
    }
    count = player_death_sequence_build_render_list(
        death, items, PLAYER_DEATH_ORB_CAPACITY);
    if (count == 0) {
        return;
    }
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    for (size_t index = 0; index < count; index++) {
        const player_death_orb_draw_item_t *item = &items[index];
        sprite_t *sprite = sprites[item->frame_id -
                                   PLAYER_DEATH_ORB_FRAME_FIRST];
        int origin = item->frame_id == PLAYER_DEATH_ORB_FRAME_LAST ? 8 : 16;
        if (sprite) {
            rdpq_sprite_blit(sprite,
                             item->world_x - camera_world_x - origin,
                             item->world_y - camera_world_y - origin, NULL);
        }
    }
    rdpq_mode_pop();
}

#if !STAGE_CORE_PALETTE_SILHOUETTE_ENABLED
__attribute__((unused))
#endif
static void draw_stage_core_damage_flash(
    const stage_objects_t *objects, stage_renderer_t *renderer)
{
    if (!objects || !renderer) {
        return;
    }
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        const stage_destructible_core_t *core =
            stage_objects_core(objects, index);
        if (!core || core->state != STAGE_CORE_INTACT ||
            core->feedback_ticks == 0 || core->flash_palette_phase == 0) {
            continue;
        }
        /* These are the exact layer-0 panel tile regions replaced by the
         * corresponding PS1 core object. The combat box is intentionally
         * narrower and is not a visual bound. */
        stage_flash_target_t target = {
            .world_x = (int16_t)(core->world_x -
                                 (core->subtype == 0 ? 0x30 : 0x48)),
            .world_y = (int16_t)(core->world_y -
                                 (core->subtype == 0 ? 0x48 : 0x68)),
            .width = (uint16_t)(core->subtype == 0 ? 80 : 96),
            .height = (uint16_t)(core->subtype == 0 ? 160 : 144),
            .layer = 0,
        };
        stage_renderer_draw_silhouette_target(renderer, &target);
    }
}

// Visible-pixel bounds for each pose in assets/X/idle/idle sheet/X idle.png.
static const SpriteRect idle_frame_rects[IDLE_FRAME_COUNT] = {
    {   0, 2, 35, 45 },
    {  49, 3, 35, 44 },
    {  98, 2, 35, 45 },
    { 147, 1, 35, 46 },
    { 198, 2, 35, 45 },
    { 247, 3, 35, 44 },
    { 296, 3, 35, 44 },
    { 345, 3, 35, 44 },
    { 394, 2, 35, 45 },
    { 443, 1, 35, 46 },
};

// Legacy walk-atlas crops retained as a fallback if the dash atlas is missing.
static const SpriteRect walk_frame_rects[WALK_FRAME_COUNT] = {
    {   1, 6, 33, 45 },
    {  51, 5, 31, 46 },
    {  85, 4, 32, 46 },
    { 119, 0, 40, 49 },
    { 168, 6, 48, 43 },
    { 267, 6, 39, 44 },
    { 267, 6, 39, 44 },
    { 341, 4, 27, 46 },
    { 372, 4, 35, 45 },
    { 409, 5, 40, 45 },
    { 453, 6, 42, 44 },
    { 505, 7, 42, 44 },
    { 566, 6, 38, 45 },
    { 611, 5, 32, 46 },
    { 654, 4, 27, 47 },
};

// Tight alpha bounds in the row-major 3x3 Normal X dash atlas.
static const SpriteRect dash_frame_rects[DASH_FRAME_COUNT] = {
    { 15,  18, 34, 42 }, { 72,  24, 47, 36 }, { 133, 29, 53, 31 },
    {  5,  93, 53, 31 }, { 67,  93, 57, 31 }, { 141, 81, 38, 43 },
    { 17, 144, 30, 44 }, { 75, 145, 41, 43 }, { 143,145, 34, 43 },
};

// PS1 animation 0x10's available atlas startup poses: frames 67, 69, 69.
static const int dash_start_frames[] = { 0, 1, 1 };
static const int dash_start_durations[] = { 2, 1, 1 };
static const int dash_loop_frames[] = { 2, 4, 3 };
static const int dash_loop_durations[] = { 1, 1, 1 };
/* Direct dash atlas indices for the shared PS1 0x10/0x80 cursor. */
static const int normal_x_dash_shared_frame_indices[] = {
    0, 1, 1, 2, 2, 3, 4, 3, 2, 4, 3,
};
// PS1 animation 0x11 dash-end frames 77,79,81,83.
static const int dash_end_frames[] = { 5, 6, 7, 8 };
static const int dash_end_durations[] = { 3, 2, 7, 5 };
#define DASH_START_LEN ((int)(sizeof(dash_start_frames) / sizeof(dash_start_frames[0])))
#define DASH_LOOP_LEN ((int)(sizeof(dash_loop_frames) / sizeof(dash_loop_frames[0])))
#define DASH_END_LEN ((int)(sizeof(dash_end_frames) / sizeof(dash_end_frames[0])))

/* Normal X attack variants from the approved PS1-frame candidate manifest.
 * These are full PNG canvases; transparent padding is retained and the
 * player-relative origins below are derived from the approved 48x49 review
 * box. They are provisional artwork origins, not claims of exact PS1 origin
 * metadata. */
static const int normal_x_attack_source_frame_ids[] = {
    2, 4, 34, 36, 38, 40, 42, 44, 46, 48, 50, 52, 54,
    68, 70, 72, 74, 76, 78, 80, 82, 84,
};
static const int normal_x_attack_frame_widths[] = {
    56, 46, 48, 55, 56, 43, 47, 55, 56, 52, 54, 52, 53,
    50, 58, 62, 76, 62, 50, 45, 56, 52,
};
static const int normal_x_attack_frame_heights[] = {
    48, 48, 48, 64, 64, 64, 72, 64, 64, 55, 64, 48, 48,
    48, 48, 32, 44, 32, 48, 48, 48, 48,
};
static const int normal_x_attack_frame_origins_x[] = {
    22, 22, 31, 28, 30, 20, 25, 32, 29, 29, 29, 34, 34,
    21, 23, 26, 25, 26, 25, 23, 30, 24,
};
static const int normal_x_attack_frame_origins_y[] = {
    50, 50, 47, 49, 52, 52, 50, 48, 51, 52, 49, 49, 49,
    48, 45, 44, 44, 44, 48, 48, 50, 51,
};
#define NORMAL_X_ATTACK_FRAME_COUNT \
    ((int)(sizeof(normal_x_attack_source_frame_ids) / \
           sizeof(normal_x_attack_source_frame_ids[0])))

static int normal_x_attack_source_frame_index(int source_frame_id)
{
    for (int index = 0; index < NORMAL_X_ATTACK_FRAME_COUNT; index++) {
        if (normal_x_attack_source_frame_ids[index] == source_frame_id) {
            return index;
        }
    }
    return -1;
}

static const int walk_frame_sequence[WALK_ANIMATION_STEP_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7,
    8, 9, 10, 11, 12, 13, 14, 15
};

static const int walk_frame_durations[WALK_ANIMATION_STEP_COUNT] = {
    2, 2,                 // Experimental starting poses
    2, 2, 2, 3, 2, 2, 3, // PS1 walking loop
    2, 2, 2, 3, 2, 2, 3
};

// Tight alpha bounds for sheet poses 3-16, preserving the existing PS1 order.
// The source sheet is a 4x4 grid with 54x55 cell pitch; the pose 4 rect also
// retains its isolated source pixel above the character.
static const SpriteRect normal_x_walk_sheet_rects[WALK_ANIMATION_STEP_COUNT] = {
    {   0,   0, 32, 46 }, // frame 0
    {  54,   0, 32, 46 }, // frame 1
    { 108,   0, 32, 46 }, // frame 2
    { 162,   0, 40, 49 }, // frame 3
    {   0,  55, 48, 43 }, // frame 4
    {  54,  55, 48, 43 }, // frame 5
    { 108,  55, 39, 44 }, // frame 6
    { 162,  55, 30, 45 }, // frame 7
    {   0, 110, 27, 46 }, // frame 8
    {  54, 110, 35, 45 }, // frame 9
    { 108, 110, 40, 45 }, // frame 10
    { 162, 110, 42, 44 }, // frame 11
    {   0, 165, 42, 44 }, // frame 12
    {  54, 165, 38, 45 }, // frame 13
    { 108, 165, 32, 46 }, // frame 14
    { 162, 165, 27, 47 }, // frame 15
};

// Normal X PS1 walking-while-shooting frames.  The frame IDs are kept
// explicit because they are PS1 AnimationStep frame IDs, not local pose
// indices.  The startup's final frame-004 entry is a terminal transition
// marker, not an additional visible hold.
static const int normal_x_walk_shoot_source_frame_ids[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
    2, 4, 6, 8, 10, 12, 14, 16,
    18, 20, 22, 24, 26, 28, 30, 32,
};
// Crop bounds measured from the RGBA source copies.  These are kept separate
// from the player anchor because the extracted sprites retain frame-specific
// transparent margins.
static const SpriteRect normal_x_walk_shoot_visible_rects[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
    { 0, 3, 45, 45 },  // 002
    { 0, 2, 44, 46 },  // 004
    { 1, 2, 54, 43 },  // 006
    { 0, 3, 53, 43 },  // 008
    { 0, 1, 48, 44 },  // 010
    { 0, 0, 43, 45 },  // 012
    { 1, 1, 39, 46 },  // 014
    { 0, 1, 46, 45 },  // 016
    { 0, 0, 49, 45 },  // 018
    { 0, 4, 53, 44 },  // 020
    { 0, 1, 52, 44 },  // 022
    { 0, 1, 50, 45 },  // 024
    { 0, 1, 44, 46 },  // 026
    { 0, 1, 41, 47 },  // 028
    { 1, 1, 45, 46 },  // 030
    { 3, 1, 50, 44 },  // 032
};

/* The descriptor-derived origins preserve the relative PS1 pose movement.
 * Runtime capture shows their common reference is five pixels above the
 * regular-walk ground registration, so apply one localized translation only
 * in the 0x77/0x78 draw path below. */
#define NORMAL_X_WALK_SHOOT_VERTICAL_REGISTRATION_CORRECTION 5

// Descriptor-derived player-relative anchors for Normal X animations 0x77 and
// 0x78. The PS1 descriptor origins were registered against the actual runtime
// crop offsets and calibrated to the existing frame-002 placement. These are
// crop-top-left offsets from the canonical artwork anchor; the draw branch
// below mirrors the crop around the same player anchor for right-facing poses.
// Frame 028 remains its native 41x47 crop; no asset resize is involved.
static const int normal_x_walk_shoot_anchor_x[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
    2,  2,  2,  2,  2,  1,  1,  0,
    0, -1, -1, -1,  0,  0,  1,  1,
};
static const int normal_x_walk_shoot_anchor_y[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
   -1, -2, -1,  0, -1, -2, -3, -3,
   -2, -1,  0, -1, -2, -3, -3, -2,
};
static const int normal_x_walk_shoot_start_frame_indices[3] = { 0, 1, 1 };
static const int normal_x_walk_shoot_loop_frame_indices[14] = {
    14, 15, 2, 3, 4, 5, 6,
    7,  8,  9, 10, 11, 12, 13,
};

// Coordinates refer to assets/MMX4 X.png; subtract JUMP_FALL_ATLAS_SOURCE_Y
// when blitting from the cropped runtime atlas.
static const SpriteRect jump_frame_rects[JUMP_FRAME_COUNT] = {
    {   4, 572, 25, 48 },
    {  39, 565, 23, 51 },
    {  81, 565, 23, 53 },
    { 124, 561, 23, 57 },
};

static const SpriteRect fall_frame_rects[FALL_FRAME_COUNT] = {
    { 157, 556, 27, 53 },
    { 197, 557, 34, 50 },
    { 236, 565, 32, 52 },
    { 277, 566, 29, 54 },
};

// Visible-pixel bounds from the seven poses in the Normal X idle-shoot sheet.
// The sheet lays poses 1-4 across the top, then poses 7-5 across the bottom.
static const SpriteRect shoot_frame_rects[SHOOT_FRAME_COUNT] = {
    {  15, 15, 34, 45 }, // idle_01
    {  77, 16, 38, 44 }, // idle_02
    { 139, 16, 41, 44 }, // idle_03
    { 204, 16, 40, 44 }, // idle_04
    { 143, 79, 34, 45 }, // idle_07
    {  77, 80, 38, 44 }, // idle_06
    {  11, 80, 41, 44 }, // idle_05
};

// Standing normal Buster fire uses the fixed idle_04 firing pose.  Projectile
// animation is separate and must not drive the body/hand pose.
static const int shoot_seq[] = { 3 };
// Partial follows the five-step Normal X shot sequence. Full follows the
// seven-step PS1 animation 0x5B using the prepared sheet's crop anchors.
static const int partial_shoot_frame_indices[5] = { 3, 2, 3, 1, 0 };
// PS1 Normal X animation 0x5B mapped by pose to cells in the prepared 4x4
// full-charge sheet. Each 48x48 cell uses a centered bottom origin.
static const ChargedShotFrame full_shoot_frames[FULL_CHARGE_FRAME_COUNT] = {
    { {   0,  0, 48, 48 }, 24, 48 }, // frame 85: cell 0
    { {  48,  0, 48, 48 }, 24, 48 }, // frame 86: cell 1
    { { 144, 48, 48, 48 }, 24, 48 }, // frame 88: cell 7
    { {   0, 96, 48, 48 }, 24, 48 }, // frame 89: cell 8
    { {  48, 96, 48, 48 }, 24, 48 }, // frame 90: cell 9
    { {  96, 96, 48, 48 }, 24, 48 }, // frame 91: cell 10
    { { 144, 96, 48, 48 }, 24, 48 }, // frame 92: cell 11
};

// Zero PS1 animation 0x00 (D_8011A2F8); step 11 loops to step 1.
static const int zero_idle_frame_indices[ZERO_IDLE_STEP_COUNT] = {
    0, 1, 2, 3, 0, 1, 2, 3, 0, 4, 5, 4,
};
static const int zero_idle_frame_durations[ZERO_IDLE_STEP_COUNT] = {
    21, 12, 42, 12, 54, 12, 42, 12, 24, 3, 3, 3,
};

// PL01 animation IDs and durations from output/character_asset_extraction.
// Negative relative_step terminal rows are state transitions, not visible holds.
static const int zero_walk_start_frames[] = { 3, 4 };
static const int zero_walk_start_durations[] = { 3, 3 };
static const int zero_walk_frames[] = { 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
static const int zero_walk_durations[] = { 2, 3, 2, 2, 2, 3, 2, 2, 3, 2, 2, 2, 3, 2 };
static const int zero_jump_frames[] = { 21, 22, 23, 22, 23 };
static const int zero_jump_durations[] = { 1, 4, 3, 4, 3 };
static const int zero_fall_frames[] = { 24, 25, 26, 27, 28, 29, 30, 31, 32 };
static const int zero_fall_durations[] = { 3, 3, 3, 3, 3, 4, 3, 4, 3 };
static const int zero_land_frames[] = { 33, 34 };
static const int zero_land_durations[] = { 4, 5 };
static const int zero_settle_frames[] = { 5, 6 };
static const int zero_settle_durations[] = { 4, 4 };

// Zero PS1 ground dash animations 0x10 and 0x11 (D_8011A454/ D_8011A480).
static const int zero_dash_start_loop_frames[] = {
    3, 4, 44, 45, 45, 46, 47, 48, 46, 47, 48,
};
static const int zero_dash_start_loop_durations[] = {
    1, 1, 2, 1, 1, 2, 2, 2, 2, 2, 2,
};
static const int zero_dash_end_frames[] = { 49, 50, 51, 52 };
static const int zero_dash_end_durations[] = { 3, 2, 7, 5 };

typedef struct {
    int min_x;
    int min_y;
    int max_x;
    int max_y;
} ZeroDashFrameBounds;

// PS1-relative canvas_bounds for extracted frames 44-52. The player anchor
// convention is (24,40) on Zero's existing 64x64 movement canvas.
static const ZeroDashFrameBounds zero_dash_frame_bounds[] = {
    {-20, -24, 28, 28}, {-33, -32, 31, 32}, {-32, -26, 32, 26},
    {-32, -26, 32, 26}, {-32, -26, 32, 26}, {-20, -24, 28, 24},
    {-26, -24, 22, 24}, {-23, -22, 25, 26}, {-24, -22, 24, 26},
};

static void zero_animation_sequence(int animation_id, const int **frames,
                                   const int **durations, int *count) {
    switch (animation_id) {
        case 0x07: *frames = zero_walk_start_frames; *durations = zero_walk_start_durations; *count = 2; break;
        case 0x08: *frames = zero_walk_frames; *durations = zero_walk_durations; *count = 14; break;
        case 0x0A: *frames = zero_jump_frames; *durations = zero_jump_durations; *count = 5; break;
        case 0x0B: *frames = zero_fall_frames; *durations = zero_fall_durations; *count = 9; break;
        case 0x0C: *frames = zero_land_frames; *durations = zero_land_durations; *count = 2; break;
        case 0x09: *frames = zero_settle_frames; *durations = zero_settle_durations; *count = 2; break;
        default: *frames = NULL; *durations = NULL; *count = 0; break;
    }
}

#define ZERO_SABER_CANVAS_WIDTH 256
#define ZERO_SABER_CANVAS_HEIGHT 96
#define ZERO_SABER_CANVAS_ORIGIN_X 128
#define ZERO_SABER_CANVAS_ORIGIN_Y 40
#define ZERO_SABER_BASE_CANVAS_ORIGIN_X 24

static const int zero_saber_player_canvas_heights[ZERO_SABER_ANIMATION_COUNT] = {
    96, 96, 96, 128, 128,
};


// Fourth Armor frame indices and durations come from the generated atlas manifest.
// The validated PL00 metadata contains all 14 standard-idle pose records, but
// the current runtime schedule deliberately visits only 0..8, 12, and 13.
// Entry 9 (legacy frame 116) and records 10/11 remain unscheduled here, along
// with dash poses 58, 59, 61, and 62; the animation timing is unchanged.
static const int fourth_idle_frames[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 13 };
// Keep the omitted records' 5+4 source ticks on the last available blink pose
// instead of shortening the idle loop by nine ticks.
static const int fourth_idle_durations[] = { 11, 13, 11, 13, 11, 13, 11, 13, 11, 11, 13 };
static const int fourth_walk_frames[] = {
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43,
};
static const int fourth_walk_durations[] = { 2, 2, 2, 3, 2, 2, 3, 2, 2, 2, 3, 2, 2, 3 };
static const int fourth_jump_frames[] = { 44, 45, 46, 47 };
static const int fourth_jump_durations[] = { 2, 4, 6, 96 };
static const int fourth_fall_frames[] = { 48, 49, 50, 51 };
static const int fourth_fall_durations[] = { 4, 4, 4, 96 };
// Slots 52..62 are the complete source AnimationStep sequence for 0x10:
// 1, 3, 67, 69, 69, 71, 75, 73, 71, 75, 73. The source's final
// relative_step=-2 repeats source steps 8..10, which are slots 60..62.
static const int fourth_dash_start_frames[] = {
    52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62,
};
static const int fourth_dash_start_durations[] = {
    1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
};
static const int fourth_dash_loop_frames[] = { 60, 61, 62 };
static const int fourth_dash_loop_durations[] = { 1, 1, 1 };
static const int fourth_dash_end_frames[] = { 63, 64, 65, 66, 67 };
static const int fourth_dash_end_durations[] = { 3, 2, 7, 5, 96 };
// Fourth Armor Buster sequences use the existing manifest's global step IDs.
static const int fourth_buster_58_frames[] = { 68, 69, 70, 71, 72 };
static const int fourth_buster_58_durations[] = { 2, 4, 6, 4, 96 };
static const int fourth_buster_5a_frames[] = { 76, 77, 78, 79, 80 };
static const int fourth_buster_5a_durations[] = { 2, 3, 12, 4, 96 };
static const int fourth_buster_5b_frames[] = { 81, 82, 83, 84, 85, 86, 87 };
static const int fourth_buster_5b_durations[] = { 2, 5, 3, 8, 7, 5, 96 };
static const int fourth_buster_58_source_frames[] = { 85, 86, 85, 87, 92 };
static const int fourth_buster_5a_source_frames[] = { 85, 86, 85, 87, 92 };
static const int fourth_buster_5b_source_frames[] = { 85, 86, 88, 89, 90, 91, 92 };

// Supplied Fourth Armor shooting canvases. These are complete pose images,
// separate from Normal X assets and from the legacy split Buster components.
// The atlas frame table below supplies the original canvas dimensions/origin.
static sprite_t *fourth_buster_58_shooting_sprites[5];
static sprite_t *fourth_buster_5a_shooting_sprites[5];
static sprite_t *fourth_buster_5b_shooting_sprites[7];

#if STAGE_READY_PRESENTATION_ENABLED
typedef struct {
    const stage_asset_t *stage;
    int player_left;
    int player_width;
    int player_height;
    const stage_collision_bounds_t *bounds;
    bool last_probe_hit;
    int last_surface_top_fp;
} stage_entry_ground_probe_context_t;

#if STAGE_READY_RUNTIME_DIAGNOSTIC
static uint32_t stage_ready_diag_outer_frame;
static uint32_t stage_ready_diag_tick_index;
static uint32_t stage_ready_diag_simulation_ticks;
static uint32_t stage_ready_diag_debt_before;
static uint32_t stage_ready_diag_lifecycle_lines;
static uint32_t stage_ready_diag_scheduler_lines;
static uint32_t stage_ready_diag_render_lines;
static uint8_t stage_ready_diag_last_entry_phase = 0xFFu;
static uint8_t stage_ready_diag_last_ready_phase = 0xFFu;
static uint8_t stage_ready_diag_last_beam_phase = 0xFFu;
static uint8_t stage_ready_diag_last_ready_complete = 0xFFu;
static uint8_t stage_ready_diag_last_beam_complete = 0xFFu;
static uint8_t stage_ready_diag_last_palette = 0xFFu;
static bool stage_ready_diag_lifecycle_initialized;
static bool stage_ready_diag_texture_initialized;
static uint8_t stage_ready_diag_last_shutter_phase[STAGE_READY_SHUTTER_COUNT];
static uint8_t stage_ready_diag_last_streak_active[STAGE_READY_STREAK_COUNT];
static uint8_t stage_ready_diag_last_text_visible[STAGE_READY_TEXT_COUNT];
static uint8_t stage_ready_diag_last_owner_complete;
static uint8_t stage_ready_diag_last_gameplay_locked;
static uint8_t stage_ready_diag_last_sweep_complete;
static uint8_t stage_ready_diag_last_text_delay;
static uint8_t stage_ready_diag_last_bounce_count;
static uint8_t stage_ready_diag_last_bounce_ticks;
static uint8_t stage_ready_diag_last_stay_up_ticks;

static bool stage_ready_diag_take_lifecycle_line(void)
{
    if (stage_ready_diag_lifecycle_lines >=
        STAGE_READY_RUNTIME_DIAGNOSTIC_LIFECYCLE_LINE_LIMIT) {
        return false;
    }
    stage_ready_diag_lifecycle_lines++;
    return true;
}

static bool stage_ready_diag_take_scheduler_line(void)
{
    if (stage_ready_diag_scheduler_lines >=
        STAGE_READY_RUNTIME_DIAGNOSTIC_SCHEDULER_LINE_LIMIT) {
        return false;
    }
    stage_ready_diag_scheduler_lines++;
    return true;
}

static bool stage_ready_diag_take_render_line(void)
{
    if (stage_ready_diag_render_lines >=
        STAGE_READY_RUNTIME_DIAGNOSTIC_RENDER_LINE_LIMIT) {
        return false;
    }
    stage_ready_diag_render_lines++;
    return true;
}

static bool stage_ready_diag_enabled_for_frame(void)
{
    return stage_ready_diag_outer_frame < STAGE_READY_RUNTIME_DIAGNOSTIC_FRAME_LIMIT &&
        (stage_ready_diag_outer_frame < 120u ||
         (stage_ready_diag_outer_frame % 30u) == 0u);
}

static void stage_ready_diag_render_boundary(const char *boundary,
                                             const stage_entry_controller_t *entry,
                                             const stage_ready_presentation_t *ready,
                                             const stage_entry_beam_in_t *beam,
                                             bool renderer_ready,
                                             int player_x_fp, int player_y_fp,
                                             int camera_x, int camera_y,
                                             uint32_t queue_count)
{
    if (!stage_ready_diag_enabled_for_frame() ||
        !stage_ready_diag_take_render_line()) {
        return;
    }
    debugf("readydiag: render outer=%u boundary=%s renderer_ready=%u "
           "camera=(%d,%d) player=(%d,%d) entry_phase=%u ready_phase=%u "
           "beam_phase=%u visible=%u collision=%u locked=%u queue=%u\n",
           (unsigned)stage_ready_diag_outer_frame, boundary,
           renderer_ready ? 1u : 0u, camera_x, camera_y,
           player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
           entry ? (unsigned)stage_entry_controller_phase(entry) : 0u,
           ready ? (unsigned)ready->phase : 0u,
           beam ? (unsigned)beam->phase : 0u,
           entry && entry->player_visible ? 1u : 0u,
           entry && entry->player_collision_eligible ? 1u : 0u,
           entry && entry->gameplay_locked ? 1u : 0u,
           (unsigned)queue_count);
}

static void stage_ready_diag_log_sprite(const char *role, uint8_t frame,
                                        const sprite_t *sprite)
{
    if (!stage_ready_diag_enabled_for_frame() ||
        !stage_ready_diag_take_render_line()) {
        return;
    }
    if (!sprite) {
        debugf("readydiag: texture outer=%u role=%s frame=%u sprite=NULL\n",
               (unsigned)stage_ready_diag_outer_frame, role,
               (unsigned)frame);
        return;
    }
    tex_format_t format = sprite_get_format((sprite_t *)sprite);
    uint32_t bits = TEX_FORMAT_BITDEPTH(format);
    uint32_t row_bytes = ((uint32_t)sprite->width * bits + 7u) / 8u;
    uint32_t pitch = (row_bytes + 7u) & ~7u;
    uint32_t texel_bytes = pitch * sprite->height;
    uint32_t palette_bytes = format == FMT_CI4 ? 32u :
        (format == FMT_CI8 ? 512u : 0u);
    const uint16_t *palette = sprite_get_palette((sprite_t *)sprite);
    debugf("readydiag: texture outer=%u role=%s frame=%u sprite=%p "
           "dimensions=%ux%u format=%s bits=%u row_bytes=%u pitch=%u "
           "texel_bytes=%u palette_bytes=%u tmem_texel_limit=2048 "
           "upload=rdpq_sprite_blit tlut=%s palette_used=%d\n",
           (unsigned)stage_ready_diag_outer_frame, role, (unsigned)frame,
           (const void *)sprite, (unsigned)sprite->width,
           (unsigned)sprite->height, tex_format_name(format),
           (unsigned)bits, (unsigned)row_bytes, (unsigned)pitch,
           (unsigned)texel_bytes, (unsigned)palette_bytes,
           (format == FMT_CI4 || format == FMT_CI8) ? "auto" : "none",
           sprite_get_palette_used_colors((sprite_t *)sprite));
    if (palette && (format == FMT_CI4 || format == FMT_CI8)) {
        if (stage_ready_diag_take_render_line()) {
            debugf("readydiag: palette outer=%u role=%s frame=%u words="
                   "%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X\n",
                   (unsigned)stage_ready_diag_outer_frame, role, (unsigned)frame,
                   palette[0], palette[1], palette[2], palette[3],
                   palette[4], palette[5], palette[6], palette[7],
                   palette[8], palette[9], palette[10], palette[11],
                   palette[12], palette[13], palette[14], palette[15]);
        }
    }
}

static void stage_ready_diag_log_entry_state(
    const char *kind, const stage_entry_controller_t *entry,
    const stage_ready_presentation_t *ready,
    const stage_entry_beam_in_t *beam, int player_x_fp, int player_y_fp,
    int vertical_velocity_fp, const stage_entry_ground_probe_context_t *probe)
{
    if ((ready && ready->fixed_ticks > STAGE_READY_RUNTIME_DIAGNOSTIC_TICK_LIMIT) ||
        !stage_ready_diag_take_lifecycle_line()) {
        return;
    }
    int8_t relative_step = stage_entry_beam_in_relative_step(beam);
    uint8_t active_count = 0;
    if (ready) {
        for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
            if (ready->streaks[index].active) {
                active_count++;
            }
        }
    }
    debugf("readydiag: lifecycle kind=%s outer=%u tick=%u/%u "
           "ready_tick=%u entry_phase=%u ready_phase=%u ready_complete=%u "
           "sweep_x=%d sweep_complete=%u owner_complete=%u "
           "active_streaks=%u text_delay=%u bounce_count=%u bounce_ticks=%u "
           "stay_up_ticks=%u text0=(%d,%d,%u) text1=(%d,%d,%u) "
           "beam_phase=%u beam_frame=%u beam_cursor=%u beam_duration=%u "
           "relative_step=%d player=(%d,%d) vertical_velocity=%d "
           "ground_probe=%u surface_top=%d visible=%u collision=%u locked=%u\n",
           kind, (unsigned)stage_ready_diag_outer_frame,
           (unsigned)stage_ready_diag_tick_index,
           (unsigned)stage_ready_diag_simulation_ticks,
           ready ? (unsigned)ready->fixed_ticks : 0u,
           entry ? (unsigned)stage_entry_controller_phase(entry) : 0u,
           ready ? (unsigned)ready->phase : 0u,
           ready && ready->completion_signaled ? 1u : 0u,
           ready ? ready->sweep_x : 0,
           ready && ready->sweep_complete ? 1u : 0u,
           ready && ready->owner_complete ? 1u : 0u,
           (unsigned)active_count,
           ready ? (unsigned)ready->text_delay : 0u,
           ready ? (unsigned)ready->bounce_count : 0u,
           ready ? (unsigned)ready->bounce_ticks : 0u,
           ready ? (unsigned)ready->stay_up_ticks : 0u,
           ready ? ready->text[0].x_fp / PHYSICS_ONE : 0,
           ready ? ready->text[0].y_fp / PHYSICS_ONE : 0,
           ready && ready->text[0].visible ? 1u : 0u,
           ready ? ready->text[1].x_fp / PHYSICS_ONE : 0,
           ready ? ready->text[1].y_fp / PHYSICS_ONE : 0,
           ready && ready->text[1].visible ? 1u : 0u,
           beam ? (unsigned)beam->phase : 0u,
           beam ? (unsigned)stage_entry_beam_in_frame(beam) : 0u,
           beam ? (unsigned)beam->animation_step : 0u,
           beam ? (unsigned)beam->animation_ticks : 0u,
           (int)relative_step, player_x_fp / PHYSICS_ONE,
           player_y_fp / PHYSICS_ONE, vertical_velocity_fp,
           probe && probe->last_probe_hit ? 1u : 0u,
           probe ? probe->last_surface_top_fp / PHYSICS_ONE : 0,
           entry && entry->player_visible ? 1u : 0u,
           entry && entry->player_collision_eligible ? 1u : 0u,
           entry && entry->gameplay_locked ? 1u : 0u);
}

static void stage_ready_diag_note_transition(
    const stage_entry_controller_t *entry,
    const stage_ready_presentation_t *ready,
    const stage_entry_beam_in_t *beam)
{
    uint8_t entry_phase = entry ? (uint8_t)stage_entry_controller_phase(entry) : 0u;
    uint8_t ready_phase = ready ? (uint8_t)ready->phase : 0u;
    uint8_t beam_phase = beam ? beam->phase : 0u;
    uint8_t ready_complete = ready && ready->completion_signaled ? 1u : 0u;
    uint8_t beam_complete = beam && beam->completion_signaled ? 1u : 0u;
    uint8_t active_count = 0;
    if (ready) {
        for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
            if (ready->streaks[index].active) {
                active_count++;
            }
        }
    }
    bool changed = !stage_ready_diag_lifecycle_initialized;
#define READY_DIAG_EVENT(...) do { \
        if (stage_ready_diag_take_lifecycle_line()) { \
            debugf(__VA_ARGS__); \
        } \
    } while (0)
    if (changed || entry_phase != stage_ready_diag_last_entry_phase) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=entry_phase value=%u\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index,
                         (unsigned)entry_phase);
    }
    if (changed || ready_phase != stage_ready_diag_last_ready_phase) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=ready_phase value=%u\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index,
                         (unsigned)ready_phase);
    }
    if (changed || beam_phase != stage_ready_diag_last_beam_phase) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=beam_phase value=%u\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index,
                         (unsigned)beam_phase);
        if (beam_phase == 1u) {
            READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=beam_activation\n",
                             (unsigned)stage_ready_diag_outer_frame,
                             (unsigned)stage_ready_diag_tick_index);
        } else if (beam_phase == 2u) {
            READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=ground_contact\n",
                             (unsigned)stage_ready_diag_outer_frame,
                             (unsigned)stage_ready_diag_tick_index);
        } else if (beam_phase == 3u) {
            READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=landing_completion\n",
                             (unsigned)stage_ready_diag_outer_frame,
                             (unsigned)stage_ready_diag_tick_index);
        }
    }
    if (changed || ready_complete != stage_ready_diag_last_ready_complete) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=ready_completion_signal value=%u\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index,
                         (unsigned)ready_complete);
    }
    if (changed || beam_complete != stage_ready_diag_last_beam_complete) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=beam_completion_signal value=%u\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index,
                         (unsigned)beam_complete);
    }
    if (ready && (changed || ready->sweep_complete !=
                  stage_ready_diag_last_sweep_complete)) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=sweep_completion value=%u x=%d\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index,
                         ready->sweep_complete ? 1u : 0u, ready->sweep_x);
    }
    if (ready) {
        for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
            if (changed || ready->shutters[index].phase !=
                stage_ready_diag_last_shutter_phase[index]) {
                READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=shutter_phase index=%u value=%u ticks=%u\n",
                                 (unsigned)stage_ready_diag_outer_frame,
                                 (unsigned)stage_ready_diag_tick_index,
                                 (unsigned)index,
                                 (unsigned)ready->shutters[index].phase,
                                 (unsigned)ready->shutters[index].ticks);
            }
        }
        for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
            uint8_t active = ready->streaks[index].active ? 1u : 0u;
            if (changed || active != stage_ready_diag_last_streak_active[index]) {
                READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=streak_%s index=%u active_count=%u x=%d delay=%u\n",
                                 (unsigned)stage_ready_diag_outer_frame,
                                 (unsigned)stage_ready_diag_tick_index,
                                 active ? "active" : "expired",
                                 (unsigned)index, (unsigned)active_count,
                                 ready->streaks[index].x,
                                 (unsigned)ready->streaks[index].delay);
            }
        }
        if (changed || (ready->owner_complete ? 1u : 0u) !=
                       stage_ready_diag_last_owner_complete) {
            READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=owner_completion value=%u tick=%u\n",
                             (unsigned)stage_ready_diag_outer_frame,
                             (unsigned)stage_ready_diag_tick_index,
                             ready->owner_complete ? 1u : 0u,
                             (unsigned)ready->owner_complete_tick);
        }
        if (changed || ready->text_delay != stage_ready_diag_last_text_delay ||
            ready->bounce_count != stage_ready_diag_last_bounce_count ||
            ready->bounce_ticks != stage_ready_diag_last_bounce_ticks ||
            ready->stay_up_ticks != stage_ready_diag_last_stay_up_ticks) {
            READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=text_timers delay=%u bounce_count=%u bounce_ticks=%u stay_up=%u\n",
                             (unsigned)stage_ready_diag_outer_frame,
                             (unsigned)stage_ready_diag_tick_index,
                             (unsigned)ready->text_delay,
                             (unsigned)ready->bounce_count,
                             (unsigned)ready->bounce_ticks,
                             (unsigned)ready->stay_up_ticks);
        }
        for (uint32_t index = 0; index < STAGE_READY_TEXT_COUNT; index++) {
            uint8_t visible = ready->text[index].visible ? 1u : 0u;
            if (changed || visible != stage_ready_diag_last_text_visible[index]) {
                READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=text_visibility index=%u value=%u position=(%d,%d)\n",
                                 (unsigned)stage_ready_diag_outer_frame,
                                 (unsigned)stage_ready_diag_tick_index,
                                 (unsigned)index, (unsigned)visible,
                                 ready->text[index].x_fp / PHYSICS_ONE,
                                 ready->text[index].y_fp / PHYSICS_ONE);
            }
        }
    }
    if (entry && (!stage_ready_diag_lifecycle_initialized ||
                  (entry->gameplay_locked ? 1u : 0u) !=
                  stage_ready_diag_last_gameplay_locked) &&
        !entry->gameplay_locked) {
        READY_DIAG_EVENT("readydiag: lifecycle outer=%u tick=%u event=gameplay_lock_release\n",
                         (unsigned)stage_ready_diag_outer_frame,
                         (unsigned)stage_ready_diag_tick_index);
    }
    stage_ready_diag_last_entry_phase = entry_phase;
    stage_ready_diag_last_ready_phase = ready_phase;
    stage_ready_diag_last_beam_phase = beam_phase;
    stage_ready_diag_last_ready_complete = ready_complete;
    stage_ready_diag_last_beam_complete = beam_complete;
    stage_ready_diag_last_sweep_complete = ready && ready->sweep_complete ? 1u : 0u;
    stage_ready_diag_last_owner_complete = ready && ready->owner_complete ? 1u : 0u;
    stage_ready_diag_last_text_delay = ready ? ready->text_delay : 0u;
    stage_ready_diag_last_bounce_count = ready ? ready->bounce_count : 0u;
    stage_ready_diag_last_bounce_ticks = ready ? ready->bounce_ticks : 0u;
    stage_ready_diag_last_stay_up_ticks = ready ? ready->stay_up_ticks : 0u;
    stage_ready_diag_last_gameplay_locked = entry && entry->gameplay_locked ? 1u : 0u;
    if (ready) {
        for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
            stage_ready_diag_last_shutter_phase[index] = ready->shutters[index].phase;
        }
        for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
            stage_ready_diag_last_streak_active[index] = ready->streaks[index].active ? 1u : 0u;
        }
        for (uint32_t index = 0; index < STAGE_READY_TEXT_COUNT; index++) {
            stage_ready_diag_last_text_visible[index] = ready->text[index].visible ? 1u : 0u;
        }
    }
    stage_ready_diag_lifecycle_initialized = true;
#undef READY_DIAG_EVENT
}
#endif

static void queue_player_sprite_crop(
    render_queue_t *queue, sprite_t *sheet, const SpriteRect *rect,
    int src_y_offset, int draw_x, int draw_y, int flip_x);

static bool stage_entry_ground_probe(int previous_player_top,
                                     int player_top, int *surface_top,
                                     void *context)
{
    stage_entry_ground_probe_context_t *probe = context;
    int previous_player_top_px = previous_player_top / PHYSICS_ONE;
    int player_top_px = player_top / PHYSICS_ONE;
    int surface_y = -1;
    uint8_t attribute;
    bool contact = false;
    if (probe) {
        probe->last_probe_hit = false;
    }
    if (probe && probe->stage && probe->bounds && surface_top) {
        /* stage_collision_find_ground() consumes pixel-space top coordinates;
         * the beam owns the player position in 8.8 fixed point.  Keep the
         * existing signed C conversion convention used by the gameplay path,
         * including truncation toward zero for negative coordinates. */
        contact = stage_collision_find_ground(
            probe->stage, probe->player_left, previous_player_top_px,
            player_top_px, probe->player_width, probe->player_height,
            probe->bounds, true, &surface_y, &attribute);
    }
    if (contact) {
        /* The collision routine returns a pixel-space surface.  Preserve the
         * established fixed-point conversion at this boundary. */
        *surface_top = (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                        probe->player_height) * 256;
        probe->last_probe_hit = true;
        probe->last_surface_top_fp = *surface_top;
    }
    return contact;
}

static sprite_t *stage_ready_blue_sprites[4];
static sprite_t *stage_ready_shadow_sprites[4];
#if STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC
static sprite_t *stage_ready_packaging_standard_sprites[4];
static sprite_t *stage_ready_packaging_known_good_sprite;
#endif
static sprite_t *stage_entry_x_sprites[17];
static sprite_t *stage_entry_zero_sprites[16];

static sprite_t *stage_entry_sprite_for_frame(uint8_t character,
                                              uint8_t frame)
{
    if (character == CHARACTER_ZERO) {
        static const uint8_t frames[16] = {
            53, 54, 55, 56, 57, 58, 59, 60,
            247, 248, 249, 250, 251, 252, 253, 0,
        };
        for (uint32_t index = 0; index < 15; index++) {
            if (frames[index] == frame) {
                return stage_entry_zero_sprites[index];
            }
        }
        return NULL;
    }
    if (frame >= 126 && frame <= 142) {
        return stage_entry_x_sprites[frame - 126];
    }
    return NULL;
}

static void load_stage_entry_beam_sprites(void)
{
    for (uint32_t index = 0; index < 17; index++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/stage/entry/X/frame_%03u.sprite",
                 (unsigned)(126 + index));
        stage_entry_x_sprites[index] = sprite_load(path);
    }
    static const uint16_t zero_frames[15] = {
        53, 54, 55, 56, 57, 58, 59, 60,
        247, 248, 249, 250, 251, 252, 253,
    };
    for (uint32_t index = 0; index < 15; index++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/stage/entry/Zero/frame_%03u.sprite",
                 (unsigned)zero_frames[index]);
        stage_entry_zero_sprites[index] = sprite_load(path);
    }
}

static void stage_entry_beam_draw(const stage_entry_beam_in_t *beam,
                                  render_queue_t *queue, int character,
                                  int player_x, int player_y,
                                  int player_width, int player_height,
                                  int facing_left,
                                  const stage_collision_bounds_t *collision_bounds)
{
    uint8_t frame = stage_entry_beam_in_frame(beam);
    int min_x, min_y, width, height;
    sprite_t *sprite = stage_entry_sprite_for_frame((uint8_t)character,
                                                     frame);
    if (!sprite || !stage_entry_beam_in_bounds((uint8_t)character, frame,
                                               &min_x, &min_y,
                                               &width, &height)) {
        return;
    }
    int collision_bottom_offset = collision_bounds
        ? collision_bounds->y_offset + collision_bounds->half_height
        : 0;
    int origin_x = player_x + player_width / 2;
    int origin_y = stage_entry_beam_in_draw_y(
        player_y, player_height, collision_bottom_offset, 0);
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    static uint8_t stage_ready_diag_beam_frames_logged[256];
    if (!stage_ready_diag_beam_frames_logged[frame]) {
        stage_ready_diag_beam_frames_logged[frame] = 1;
        stage_ready_diag_log_sprite(character == CHARACTER_ZERO ? "beam_zero" :
                                        "beam_x", frame, sprite);
    }
    if (stage_ready_diag_enabled_for_frame() &&
        stage_ready_diag_take_render_line()) {
        debugf("readydiag: beam-upload outer=%u frame=%u crop=(%d,%d,%d,%d) "
               "draw=(%d,%d) flip=%u upload=render_queue\n",
               (unsigned)stage_ready_diag_outer_frame, (unsigned)frame,
               min_x, min_y, width, height,
               origin_x + min_x, origin_y + min_y,
               facing_left ? 1u : 0u);
    }
#endif
    SpriteRect rect = { 0, 0, width, height };
    queue_player_sprite_crop(queue, sprite, &rect, 0,
                             origin_x + min_x, origin_y + min_y,
                             facing_left != 0);
}

static void load_stage_ready_sprites(void)
{
    for (uint32_t frame = 0; frame < 4; frame++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/stage/ready/ready_frame_%u_blue_or_primary.sprite",
                 (unsigned)frame);
        stage_ready_blue_sprites[frame] = sprite_load(path);
        snprintf(path, sizeof(path),
                 "rom:/stage/ready/ready_frame_%u_shadow_or_alt.sprite",
                 (unsigned)frame);
        stage_ready_shadow_sprites[frame] = sprite_load(path);
    }
#if STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC
    for (uint32_t frame = 0; frame < 4; frame++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/diagnostics/phase6o/ready_frame_%u_standard_ci4.sprite",
                 (unsigned)frame);
        stage_ready_packaging_standard_sprites[frame] = sprite_load(path);
    }
    stage_ready_packaging_known_good_sprite =
        sprite_load("rom:/diagnostics/phase6o/zero_frame_247_known_good_ci4.sprite");
#endif
}

static void stage_ready_draw_text_slot(
    const stage_ready_presentation_t *presentation, uint32_t index)
{
    static const uint8_t frame_for_text[STAGE_READY_TEXT_COUNT] =
        {0, 0, 3, 1, 2};
    static const int text_x[STAGE_READY_TEXT_COUNT] =
        {160, 160, 96, 208, 256};
    static const int text_y[STAGE_READY_TEXT_COUNT] =
        {120, 120, 112, 192, 192};
    const stage_ready_text_t *text =
        stage_ready_presentation_text(presentation, index);
    if (!text || !text->visible) {
        return;
    }
    uint32_t frame = frame_for_text[index];
    sprite_t *sprite = text->shadow
        ? stage_ready_shadow_sprites[frame] : stage_ready_blue_sprites[frame];
    if (!sprite) {
        return;
    }
    int x = index < 2 ? text->x_fp / 256 - 99 : text_x[index];
    int y = index < 2 ? text->y_fp / 256 - 16 : text_y[index];
    rdpq_sprite_blit(sprite, (float)x, (float)y, NULL);
}

static void stage_ready_draw(
    const stage_ready_presentation_t *presentation)
{
    bool production_diag =
        stage_ready_production_render_diag_active();
    stage_ready_presentation_t diagnostic_presentation;
    if (!presentation || (!production_diag &&
                          !stage_ready_presentation_active(presentation))) {
        return;
    }
    if (production_diag) {
        diagnostic_presentation = *presentation;
        diagnostic_presentation.text[0].visible = true;
        diagnostic_presentation.text[1].visible = true;
        diagnostic_presentation.text[0].x_fp = 160 * 256;
        diagnostic_presentation.text[0].y_fp = 120 * 256;
        diagnostic_presentation.text[1].x_fp = 160 * 256;
        diagnostic_presentation.text[1].y_fp = 120 * 256;
        diagnostic_presentation.palette_position =
            stage_ready_production_render_diag_palette_position();
        diagnostic_presentation.sweep_x = 320;
        diagnostic_presentation.fade_alpha = 0;
        presentation = &diagnostic_presentation;
    }
    stage_ready_render_begin_geometry();
    if (!production_diag) {
    for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
        const stage_ready_shutter_t *shutter =
            stage_ready_presentation_shutter(presentation, index);
        if (shutter && shutter->created) {
            stage_ready_render_draw_ready_quad(shutter->vertices);
        }
    }
    for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
        const stage_ready_streak_t *streak =
            stage_ready_presentation_streak(presentation, index);
        if (streak->created && streak->active && streak->delay == 0) {
            const int vertices[4][2] = {
                {streak->x, streak->y},
                {streak->x + streak->width, streak->y},
                {streak->x + streak->width, streak->y + streak->height},
                {streak->x, streak->y + streak->height},
            };
            stage_ready_render_draw_ready_quad(vertices);
        }
    }
    }
    stage_ready_render_begin_sprites();
    stage_ready_production_render_diag_submission(
        stage_ready_shadow_sprites[0], stage_ready_blue_sprites[0], 61, 104);
    stage_ready_set_blue_palette(
        stage_ready_blue_sprites,
        stage_ready_presentation_palette_position(presentation));
    stage_ready_set_shadow_palette(
        stage_ready_shadow_sprites, 0,
        stage_ready_presentation_shadow_black(presentation));
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    uint8_t palette_position =
        stage_ready_presentation_palette_position(presentation);
    bool palette_changed = palette_position != stage_ready_diag_last_palette;
    if (!stage_ready_diag_texture_initialized || palette_changed) {
        for (uint8_t frame = 0; frame < 4; frame++) {
            stage_ready_diag_log_sprite("ready_blue", frame,
                                        stage_ready_blue_sprites[frame]);
            if (!stage_ready_diag_texture_initialized) {
                stage_ready_diag_log_sprite("ready_shadow", frame,
                                            stage_ready_shadow_sprites[frame]);
            }
        }
        stage_ready_diag_last_palette = palette_position;
        stage_ready_diag_texture_initialized = true;
        if (stage_ready_diag_enabled_for_frame() &&
            stage_ready_diag_take_render_line()) {
            const uint16_t *palette = stage_ready_blue_palette(palette_position);
            debugf("readydiag: palette-cycle outer=%u position=%u words="
                   "%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X\n",
                   (unsigned)stage_ready_diag_outer_frame,
                   (unsigned)palette_position,
                   palette[0], palette[1], palette[2], palette[3],
                   palette[4], palette[5], palette[6], palette[7],
                   palette[8], palette[9], palette[10], palette[11],
                   palette[12], palette[13], palette[14], palette[15]);
        }
    }
#endif
    const uint8_t *layers = stage_ready_ps1_layer_order();
    for (uint32_t layer_index = 0;
         layer_index < STAGE_READY_PS1_LAYER_COUNT; layer_index++) {
        if (layers[layer_index] == 0x12) {
            stage_ready_draw_text_slot(presentation, 1);
            stage_ready_production_render_diag_boundary("after_shadow");
        } else if (layers[layer_index] == 0x11) {
            stage_ready_draw_text_slot(presentation, 0);
        }
    }
    stage_ready_render_end_sprites();
    stage_ready_production_render_diag_boundary("after_blue");
    /* PS1 lane 0x10 executes after the shadow and blue READY sprites. */
    int sweep_x = stage_ready_presentation_sweep_x(presentation);
    uint8_t alpha = stage_ready_presentation_fade_alpha(presentation);
    if (!production_diag) {
        stage_ready_render_draw_sweep(sweep_x);
    }
    if (!production_diag && alpha != 0) {
        stage_ready_render_begin_fade();
        rdpq_set_prim_color(RGBA32(0, 0, 0, alpha));
        rdpq_fill_rectangle(0, 0, 320, 240);
        stage_ready_render_end_fade();
    }
    stage_ready_render_end_geometry();
}
#endif

/* The supplied shooting sprites are complete tight-cropped canvases. Their
 * native dimensions and origins come from the verified frame metadata; they
 * do not depend on the unavailable 88-entry complete-atlas compatibility
 * table. */
static const FourthArmorAtlasFrame fourth_buster_shooting_frame_metadata[8] = {
    { 0, 0, 48, 48, 27, 25, 1 }, /* frame 85 */
    { 0, 0, 48, 48, 27, 25, 1 }, /* frame 86 */
    { 0, 0, 48, 48, 27, 25, 1 }, /* frame 87 */
    { 0, 0, 49, 51, 26, 28, 1 }, /* frame 88 */
    { 0, 0, 49, 51, 25, 28, 1 }, /* frame 89 */
    { 0, 0, 48, 56, 26, 33, 1 }, /* frame 90 */
    { 0, 0, 48, 48, 26, 25, 1 }, /* frame 91 */
    { 0, 0, 48, 48, 26, 25, 1 }, /* frame 92 */
};

static sprite_t *fourth_buster_shooting_sprite(int animation, int step)
{
    if (animation == 0x58 && step >= 0 && step < 5) {
        return fourth_buster_58_shooting_sprites[step];
    }
    if (animation == 0x5A && step >= 0 && step < 5) {
        return fourth_buster_5a_shooting_sprites[step];
    }
    if (animation == 0x5B && step >= 0 && step < 7) {
        return fourth_buster_5b_shooting_sprites[step];
    }
    return NULL;
}

static const FourthArmorAtlasFrame *fourth_buster_shooting_atlas_frame(
    int animation, int step)
{
    int source_frame = -1;
    if (animation == 0x58 && step >= 0 && step < 5) {
        source_frame = fourth_buster_58_source_frames[step];
    } else if (animation == 0x5A && step >= 0 && step < 5) {
        source_frame = fourth_buster_5a_source_frames[step];
    } else if (animation == 0x5B && step >= 0 && step < 7) {
        source_frame = fourth_buster_5b_source_frames[step];
    }
    if (source_frame < 85 || source_frame > 92) {
        return NULL;
    }
    return &fourth_buster_shooting_frame_metadata[source_frame - 85];
}

static int load_frames(sprite_t **frames, int frame_count, const char *animation) {
    int loaded_count = 0;

    for (int i = 0; i < frame_count; i++) {
        char path[48];
        snprintf(path, sizeof(path), "rom:/X/%s/%s %02d.sprite",
                 animation, animation, i + 1);
        sprite_t *frame = sprite_load(path);
        if (!frame) {
            continue;
        }
        frames[loaded_count++] = frame;
    }

    return loaded_count;
}

// Helper to draw one sprite sheet crop using alpha transparency.
static void blit_sprite_crop(sprite_t *sheet, const SpriteRect *rect,
                             int src_y_offset, int draw_x, int draw_y, int flip_x) {
    if (!sheet || !rect) return;
    rdpq_set_mode_standard();
    /* Wall atlases are indexed CI4/CI8 sprites.  Use the sprite-aware blit so
     * the atlas CLUT and its transparent palette entry are uploaded and
     * selected for every crop, just as they are for the working Zero path. */
    rdpq_mode_alphacompare(1);
    rdpq_sprite_blit(sheet, draw_x, draw_y, &(rdpq_blitparms_t){
        .s0     = rect->x,
        .t0     = rect->y - src_y_offset,
        .width  = rect->width,
        .height = rect->height,
        .flip_x = flip_x,
    });
}

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
static int fourth_component_diagnostic_active;
static uint32_t fourth_component_diagnostic_submitted;
static uint32_t fourth_component_diagnostic_immediate;
static uint32_t fourth_component_diagnostic_emitted;

static void draw_fourth_component_diagnostic(
    render_queue_t *queue, const CharacterSpriteSet *set, sprite_t *atlas,
    const SpritePoseDef *pose, int pose_component_index, int ground_x,
    int ground_y, int facing_left)
{
    if (!set || !atlas || !pose || !pose->components ||
        pose_component_index < 0 ||
        pose_component_index >= pose->component_count) {
        debugf("fourth component diagnostic: invalid pose/component\n");
        return;
    }

    const SpritePoseComponentDef *pose_component =
        &pose->components[pose_component_index];
    if (pose_component->component_id >= set->component_count) {
        debugf("fourth component diagnostic: invalid component id %u\n",
               (unsigned)pose_component->component_id);
        return;
    }

    const SpriteComponentDef *component =
        &set->components[pose_component->component_id];
    if (!component->width || !component->height) {
        debugf("fourth component diagnostic: empty component\n");
        return;
    }

    int anchor_x = ground_x + set->ground_pivot_offset_x;
    int draw_x = facing_left
        ? anchor_x + pose_component->screen_relative_x
        : anchor_x - pose_component->screen_relative_x - component->width;
    int draw_y = ground_y + set->ground_pivot_offset_y +
                 pose_component->screen_relative_y;
    int flip_x = pose_component->horizontal_flip ^ !facing_left;
    SpriteRect source_rect = {
        component->atlas_x,
        component->atlas_y,
        component->width,
        component->height,
    };

    debugf("fourth component diagnostic: mode=%d sprite=%p pose_component=%d "
           "component_id=%u source=(%d,%d,%d,%d) dest=(%d,%d) flip=%d\n",
           FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE, (void *)atlas,
           pose_component_index, (unsigned)pose_component->component_id,
           source_rect.x, source_rect.y, source_rect.width,
           source_rect.height, draw_x, draw_y, flip_x);

    if (FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE == 2) {
        blit_sprite_crop(atlas, &source_rect, 0, draw_x, draw_y, flip_x);
        fourth_component_diagnostic_immediate++;
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };
    render_queue_rect_t source = {
        source_rect.x,
        source_rect.y,
        source_rect.width,
        source_rect.height,
    };
    if (render_queue_submit_cropped_sprite(
            queue, &order, atlas, &source, draw_x, draw_y, flip_x)) {
        fourth_component_diagnostic_submitted++;
    } else {
        debugf("fourth component diagnostic: queue rejected; immediate fallback\n");
        blit_sprite_crop(atlas, &source_rect, 0, draw_x, draw_y, flip_x);
        fourth_component_diagnostic_immediate++;
    }
    debugf("fourth component diagnostic: queue_count=%u\n",
           (unsigned)render_queue_count(queue));
}
#endif

/*
 * The queue currently covers the standard player sprite paths. The existing
 * helper above remains the immediate fallback used by excluded special paths.
 */
static void emit_player_render_item(const render_queue_item_t *item,
                                    void *context)
{
    (void)context;

    if (!item) {
        return;
    }

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
    if (fourth_component_diagnostic_active) {
        fourth_component_diagnostic_emitted++;
        if (item->command.type == RENDER_QUEUE_COMMAND_CROPPED_SPRITE) {
            const render_queue_cropped_sprite_command_t *command =
                &item->command.data.cropped_sprite;
            debugf("fourth component diagnostic: emit=%u sprite=%p "
                   "source=(%d,%d,%d,%d) dest=(%d,%d) flip=%d\n",
                   (unsigned)fourth_component_diagnostic_emitted,
                   (void *)command->sprite, command->source.x,
                   command->source.y, command->source.width,
                   command->source.height, command->x, command->y,
                   command->flip_x);
        }
    }
#endif

#if PLAYER_RENDER_QUEUE_BUCKET_TEST
    if (item->order.object_id == 0x7E) {
        static const color_t marker_colors[] = {
            RGBA32(255, 64, 64, 255),
            RGBA32(64, 255, 64, 255),
            RGBA32(64, 128, 255, 255),
            RGBA32(255, 224, 64, 255),
            RGBA32(255, 64, 224, 255),
            RGBA32(64, 255, 224, 255),
            RGBA32(255, 160, 64, 255),
            RGBA32(224, 224, 224, 255),
        };
        int x;
        int y;
        int width;
        int height;

        if (item->command.type == RENDER_QUEUE_COMMAND_FULL_SPRITE) {
            const render_queue_full_sprite_command_t *command =
                &item->command.data.full_sprite;
            x = command->x;
            y = command->y;
            width = command->sprite ? command->sprite->width : 0;
            height = command->sprite ? command->sprite->height : 0;
        } else if (item->command.type == RENDER_QUEUE_COMMAND_CROPPED_SPRITE) {
            const render_queue_cropped_sprite_command_t *command =
                &item->command.data.cropped_sprite;
            x = command->x;
            y = command->y;
            width = command->source.width;
            height = command->source.height;
        } else {
            x = 0;
            y = 0;
            width = 0;
            height = 0;
        }

        if (width > 0 && height > 0) {
            color_t color = marker_colors[item->order.piece_serial %
                                          (sizeof(marker_colors) /
                                           sizeof(marker_colors[0]))];
            rdpq_set_mode_fill(color);
            rdpq_fill_rectangle(x, y, x + width, y + 3);
            rdpq_fill_rectangle(x, y + height - 3, x + width, y + height);
            rdpq_fill_rectangle(x, y, x + 3, y + height);
            rdpq_fill_rectangle(x + width - 3, y, x + width, y + height);
        }
    }
#endif

    if (item->command.type == RENDER_QUEUE_COMMAND_FULL_SPRITE) {
        const render_queue_full_sprite_command_t *command =
            &item->command.data.full_sprite;
        if (!command->sprite) {
            return;
        }
        rdpq_set_mode_standard();
        rdpq_mode_alphacompare(1);
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        g6_damage_log_hurt_submission(
            command->sprite, "emit_player_render_item:rdpq_sprite_blit",
            "full_sprite", false);
#endif
        rdpq_sprite_blit(command->sprite, command->x, command->y,
                         &(rdpq_blitparms_t){
                             .flip_x = command->flip_x,
                         });
#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0 && \
    STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        if (item->order.object_id == STAGE_TRAIN_SOLDIER_OBJECT_ID) {
            stage_enemy_framebuffer_diagnostic_enemy_emitted(item);
        }
#endif
        return;
    }

    if (item->command.type == RENDER_QUEUE_COMMAND_CROPPED_SPRITE) {
        const render_queue_cropped_sprite_command_t *command =
            &item->command.data.cropped_sprite;
        SpriteRect source = {
            command->source.x,
            command->source.y,
            command->source.width,
            command->source.height,
        };
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        g6_damage_log_hurt_submission(
            command->sprite, "emit_player_render_item:rdpq_sprite_blit",
            "cropped_sprite", false);
#endif
        blit_sprite_crop(command->sprite, &source, 0, command->x, command->y,
                         command->flip_x);
    }
}

static void submit_player_sprite_crop_with_order(
    render_queue_t *queue, const render_queue_order_t *order,
    sprite_t *sheet, const SpriteRect *rect, int src_y_offset,
    int draw_x, int draw_y, int flip_x)
{
    render_queue_rect_t source = {
        rect->x,
        rect->y - src_y_offset,
        rect->width,
        rect->height,
    };

    if (!render_queue_submit_cropped_sprite(
            queue, order, sheet, &source, draw_x, draw_y, flip_x)) {
        /* Preserve a visible sprite if the queue rejects this submission. */
        blit_sprite_crop(sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
}

static void queue_player_sprite_crop(
    render_queue_t *queue, sprite_t *sheet, const SpriteRect *rect,
    int src_y_offset, int draw_x, int draw_y, int flip_x)
{
    if (!sheet || !rect) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };
    submit_player_sprite_crop_with_order(
        queue, &order, sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
}

static bool submit_player_sprite_full_with_order(
    render_queue_t *queue, const render_queue_order_t *order,
    sprite_t *sprite, int draw_x, int draw_y, int flip_x)
{
    if (!render_queue_submit_full_sprite(
            queue, order, sprite, draw_x, draw_y, flip_x)) {
        /* Preserve a visible sprite if the queue rejects this submission. */
        if (sprite) {
            rdpq_set_mode_standard();
            rdpq_mode_alphacompare(1);
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
            g6_damage_log_hurt_submission(
                sprite, "submit_player_sprite_full_with_order:rdpq_sprite_blit",
                "full_sprite", true);
#endif
            rdpq_sprite_blit(sprite, draw_x, draw_y, &(rdpq_blitparms_t){
                .flip_x = flip_x,
            });
        }
        return false;
    }
    return true;
}

static void queue_normal_x_sprite_full(
    render_queue_t *queue, sprite_t *sprite, int draw_x, int draw_y,
    int flip_x)
{
    if (!sprite) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };

    submit_player_sprite_full_with_order(
        queue, &order, sprite, draw_x, draw_y, flip_x);
}

/*
 * Zero remains on the queue's fixed-order path.  The metadata is deliberately
 * kept separate from the draw command; fixed-order mode preserves the exact
 * submission sequence used by the existing Zero renderer.
 */
static void queue_zero_sprite_full(
    render_queue_t *queue, sprite_t *sprite, int draw_x, int draw_y,
    int flip_x)
{
    if (!sprite) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 0,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };

    submit_player_sprite_full_with_order(
        queue, &order, sprite, draw_x, draw_y, flip_x);
}

static render_queue_t player_render_queue;

// Draw a metadata-defined component pose around the native player ground
// pivot. The generated PL00 set records the conversion from its shared-origin
// coordinates to the existing player anchor, so this helper contains no
// pose-specific component coordinates or component-count assumptions.
static void draw_component_pose(render_queue_t *queue,
                                const CharacterSpriteSet *set,
                                sprite_t *atlas,
                                const SpritePoseDef *pose,
                                int ground_x, int ground_y,
                                int facing_left)
{
    if (!set || !atlas || !pose || !set->components || !pose->components) {
        return;
    }
    for (int i = 0; i < pose->component_count; i++) {
        const SpritePoseComponentDef *pose_component = &pose->components[i];
        if (pose_component->component_id >= set->component_count) {
            continue;
        }
        const SpriteComponentDef *component =
            &set->components[pose_component->component_id];
        if (!component->width || !component->height) {
            continue;
        }

        int anchor_x = ground_x + set->ground_pivot_offset_x;
        int draw_x = facing_left
            ? anchor_x + pose_component->screen_relative_x
            : anchor_x - pose_component->screen_relative_x - component->width;
        int draw_y = ground_y + set->ground_pivot_offset_y +
                     pose_component->screen_relative_y;
        int flip_x = pose_component->horizontal_flip ^ !facing_left;
        SpriteRect source_rect = {
            component->atlas_x,
            component->atlas_y,
            component->width,
            component->height,
        };
        queue_player_sprite_crop(queue, atlas, &source_rect, 0,
                                 draw_x, draw_y, flip_x);
    }
}

/*
 * The generated PL00 pose table is in standard-idle source-step order.
 * Keep the lookup bounded by that table so only validated idle records can
 * replace the legacy complete-atlas path. The current runtime schedule visits
 * frame IDs 0..8, 12, and 13; records 9..11 remain available here without
 * changing that schedule or its timing.
 */
static const SpritePoseDef *fourth_pl00_idle_pose_for_frame(int frame_index)
{
    if (frame_index < 0 || frame_index >= FOURTH_ARMOR_PL00_POSE_COUNT) {
        return NULL;
    }
    return &fourth_armor_pl00_sprite_set.poses[frame_index];
}

static sprite_t *fourth_armor_full_frame_sprites[
    FOURTH_ARMOR_FULL_FRAME_COUNT
];

static const FourthArmorFullFrame *fourth_full_frame_for_state(
    FourthArmorAnimation animation, int animation_step, int frame_index)
{
    if (animation == FOURTH_ANIMATION_IDLE &&
        frame_index >= 0 && frame_index < 14) {
        return &fourth_armor_full_frames[frame_index];
    }
    if (animation == FOURTH_ANIMATION_WALK &&
        animation_step >= 0 && animation_step < 14) {
        return &fourth_armor_full_frames[14 + animation_step];
    }
    if (animation == FOURTH_ANIMATION_JUMP &&
        frame_index >= 44 && frame_index <= 47) {
        return &fourth_armor_full_frames[44 + frame_index - 44];
    }
    if (animation == FOURTH_ANIMATION_FALL &&
        frame_index >= 48 && frame_index <= 51) {
        return &fourth_armor_full_frames[48 + frame_index - 48];
    }
    if (animation == FOURTH_ANIMATION_DASH &&
        frame_index >= 52 && frame_index <= 62) {
        return &fourth_armor_full_frames[28 + frame_index - 52];
    }
    if (animation == FOURTH_ANIMATION_DASH_END &&
        frame_index >= 63 && frame_index <= 67) {
        return &fourth_armor_full_frames[39 + frame_index - 63];
    }
    return NULL;
}

/* The compatibility frame table is zero-filled in this checkout. Never treat
 * a zero rectangle as a valid Fourth Armor sprite crop. */
static int fourth_armor_atlas_frame_is_valid(
    const FourthArmorAtlasFrame *frame, const sprite_t *atlas)
{
    if (!frame || !atlas || frame->width <= 0 || frame->height <= 0 ||
        frame->x < 0 || frame->y < 0) {
        return 0;
    }
    return frame->x <= atlas->width - frame->width &&
           frame->y <= atlas->height - frame->height;
}

// Helper to layer active Fourth Armor pieces over the exact same base X frame.
static void draw_fourth_armor_overlays(
    sprite_t *leg_sheet, sprite_t *body_sheet,
    sprite_t *head_sheet, sprite_t *arm_sheet,
    const FourthArmorFlags *flags, const SpriteRect *rect,
    int src_y_offset, int draw_x, int draw_y, int flip_x)
{
    if (!flags || !rect) return;

    // Order matters: legs -> body -> head -> arm so upper/front pieces layer cleanly.
    if (flags->leg && leg_sheet) {
        blit_sprite_crop(leg_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
    if (flags->body && body_sheet) {
        blit_sprite_crop(body_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
    if (flags->head && head_sheet) {
        blit_sprite_crop(head_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
    if (flags->arm && arm_sheet) {
        blit_sprite_crop(arm_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
}

static void draw_fourth_buster_components(
    FourthBusterFrame *frame, int origin_x, int origin_y, int facing_left)
{
    if (!frame) return;
    for (int i = 0; i < frame->piece_count; i++) {
        FourthBusterPiece *piece = &frame->pieces[i];
        if (!piece->sprite) continue;
        int draw_x = origin_x + (facing_left ? piece->dx : -piece->dx - 16);
        int draw_y = origin_y + piece->dy;
        int flip_x = ((piece->flags & 0x40) != 0) ^ !facing_left;
        SpriteRect piece_rect = { 0, 0, 16, 16 };
        blit_sprite_crop(piece->sprite, &piece_rect, 0, draw_x, draw_y, flip_x);
    }
}

static FourthBusterFrame *find_fourth_buster_frame(int frame_id);

static FourthBusterLayerFrame *find_fourth_buster_layer_frame(int frame_id)
{
    for (int i = 0; i < 8; i++) {
        if (fourth_buster_layer_frames[i].frame_id == frame_id) {
            return &fourth_buster_layer_frames[i];
        }
    }
    return NULL;
}

static FourthBusterFrame *find_fourth_buster_frame(int frame_id)
{
    for (int i = 0; i < 8; i++) {
        if (fourth_buster_frames[i].frame_id == frame_id) {
            return &fourth_buster_frames[i];
        }
    }
    return NULL;
}

static int current_fourth_buster_source_frame(int animation, int step)
{
    if (animation == 0x5B && step >= 0 && step < 7) {
        return fourth_buster_5b_source_frames[step];
    }
    if (animation == 0x5A && step >= 0 && step < 5) {
        return fourth_buster_5a_source_frames[step];
    }
    if (animation == 0x58 && step >= 0 && step < 5) {
        return fourth_buster_58_source_frames[step];
    }
    return -1;
}

int main(void) {
    // ========================================================================
    // STAGE 2: HARDWARE INIT, ASSET LOADING, AND SHARED FRAME SIZE
    // ========================================================================
    /* Enable libdragon's emulator debug channel so one-time loader diagnostics
     * can be captured through Gopher64's ISViewer interface. */
    debug_init(DEBUG_FEATURE_LOG_EMU);
#if HARDWARE_USB_LOGGING
    (void)debug_init_usblog();
#endif
#ifndef MMX4_DISPLAY_BUFFER_COUNT
#define MMX4_DISPLAY_BUFFER_COUNT 2
#endif
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, MMX4_DISPLAY_BUFFER_COUNT,
                 GAMMA_NONE, FILTERS_RESAMPLE);
    register_VI_handler(count_display_vblank);

    rdpq_init();
    joypad_init();
    dfs_init(DFS_DEFAULT_LOCATION);
    hardware_budget_diagnostic_init();
    hardware_budget_diagnostic_memory_snapshot("runtime_init");

    /* Keep the title-to-selector handoff independent of stage, combat, and
     * gameplay asset loading. The title state releases all title-owned
     * resources before the dedicated selector begins. */
    uint32_t title_start_ticks = 0;
    Character selected_character = (Character)MMX4_STARTUP_CHARACTER;
    bool title_screen_completed = title_screen_run(&title_start_ticks,
                                                   &selected_character);
    if (title_screen_completed) {
        debugf("title: Start -> character selector initialization\n");
    } else {
        debugf("title: ERROR title initialization failed; proceeding to gameplay initialization\n");
    }
    character_select_log_heap("immediately_before_selector_run");
    bool character_select_completed = character_select_run(&selected_character);
    if (!character_select_completed) {
        debugf("character-select: FATAL initialization failed; "
               "gameplay handoff aborted; no retry\n");
        character_select_log_heap("selector_failure_handoff_aborted");
        for (;;) {
            /* Explicit diagnostic halt. Do not silently enter Sky Lagoon or
             * retry selector initialization with the default character. */
        }
    }
    debugf("character-select: handoff complete -> Sky Lagoon intro initialization\n");
    player_health_state_t player_health;
    player_health_init(
        &player_health, player_health_character_for_selection(selected_character));
    player_health_hud_runtime_t player_health_hud_runtime;
    player_health_hud_runtime_init(
        &player_health_hud_runtime, player_health_character(&player_health));
    player_lives_hud_runtime_t player_lives_hud_runtime;
    player_lives_hud_runtime_init(
        &player_lives_hud_runtime, player_health_character(&player_health));
    player_damage_reaction_state_t player_damage_reaction;
    player_damage_reaction_init(&player_damage_reaction);
    player_death_sequence_state_t player_death_sequence;
    player_death_sequence_init(&player_death_sequence);
    death_retry_lifecycle_t death_retry;
    death_retry_lifecycle_init(&death_retry);
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
    debugf("g6-damage-init: selected=%u health_character=%u hp=%u/%u "
           "death_active=%u hurt_active=%u immunity=%u\n",
           (unsigned)selected_character,
           (unsigned)player_health_character(&player_health),
           (unsigned)player_health_current(&player_health),
           (unsigned)player_health_max(&player_health),
           player_death_sequence_is_active(&player_death_sequence) ? 1u : 0u,
           player_damage_reaction.active ? 1u : 0u,
           (unsigned)player_health_immunity_ticks(&player_health));
#endif

    uint32_t gameplay_init_start_ticks = TICKS_READ();
    startup_profile_phase_t stage_load_phase;
    startup_profile_phase_t stage_renderer_phase;
    startup_profile_phase_t normal_x_phase;
    startup_profile_phase_t fourth_armor_phase;
    startup_profile_phase_t zero_phase;
    startup_profile_phase_t combat_effect_phase;
#if !MMX4_SKIP_CI4_SUPPORT
    startup_profile_phase_t ci4_phase;
#endif
    render_queue_init(&player_render_queue, RENDER_QUEUE_FIXED_ORDER, NULL);
    combat_effect_system_t combat_effects;
    combat_effects_init(&combat_effects);
    rejection_feedback_effect_system_t rejection_effects;
    rejection_feedback_effects_init(&rejection_effects);
    rejection_feedback_audio_t rejection_audio = { 0 };
    (void)rejection_feedback_audio_init(&rejection_audio);

#if STAGE_LOADING_ENABLED
    stage_camera_t st00_camera;
    stage_camera_init(&st00_camera, STAGE_SUBSTAGE);
    stage_asset_t st00_stage;
    stage_objects_t st00_objects;
    health_pickup_pool_t st00_health_pickups;
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
    stage_enemy_static_t st00_train_soldier;
#else
    stage_enemy_static_pool_t st00_train_soldiers;
#endif
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_renderer_integrity_storage_t st00_renderer_storage;
    stage_renderer_t *st00_renderer = &st00_renderer_storage.renderer;
    for (uint32_t canary_index = 0;
         canary_index < STAGE_RENDERER_INTEGRITY_GUARD_WORDS;
         canary_index++) {
        st00_renderer_storage.prefix[canary_index] = 0x51A7C0DEu;
        st00_renderer_storage.suffix[canary_index] = 0x51A7C0DEu;
    }
    stage_renderer_integrity_bind(
        (uintptr_t)st00_renderer,
        st00_renderer_storage.prefix, STAGE_RENDERER_INTEGRITY_GUARD_WORDS,
        st00_renderer_storage.suffix, STAGE_RENDERER_INTEGRITY_GUARD_WORDS);
#else
    stage_renderer_t st00_renderer;
#endif
#if STAGE_SUBSTAGE == 0
    stage_searchlight_t st00_searchlight = { 0 };
    stage_palette_animator_t st00_palette_animator;
    bool st00_palette_animator_ready = false;
#endif
    bool st00_renderer_ready = false;
    bool st00_collision_ready = false;
    stage_objects_init(&st00_objects, 0);
    health_pickup_pool_init(&st00_health_pickups);
#if HEALTH_PICKUPS_ENABLED
    (void)health_pickup_pool_activate_stage_records(
        &st00_health_pickups, STAGE_SUBSTAGE);
#endif
    if (!health_pickup_pool_load_assets(&st00_health_pickups)) {
        debugf("health pickups: runtime assets unavailable; pool remains empty\n");
    }
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
    stage_enemy_static_init(&st00_train_soldier);
#else
    stage_enemy_static_pool_init(&st00_train_soldiers);
#endif
    stage_asset_init(&st00_stage);
    startup_profile_begin(&stage_load_phase, "stage_load_parse");
    bool stage_asset_ready = stage_asset_load(&st00_stage);
    stage_load_phase.requested_count = 1;
    if (!stage_asset_ready) {
        stage_load_phase.failed_count = 1;
        startup_profile_report_skipped("stage_renderer_cache");
        hardware_budget_diagnostic_memory_snapshot("stage_load_failed");
        debugf("stage: ST00_%02d_X.stg unavailable; continuing without stage data\n",
               STAGE_SUBSTAGE);
    } else {
        stage_load_phase.loaded_count = 1;
        hardware_budget_diagnostic_memory_snapshot("stage_asset_loaded");
        st00_collision_ready = true;
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        (void)stage_enemy_static_load(&st00_train_soldier);
#else
        if (stage_enemy_static_pool_load(&st00_train_soldiers)) {
            stage_enemy_static_pool_activate_initial(
                &st00_train_soldiers, st00_camera.world_x,
                st00_camera.world_y, st00_camera.checkpoint);
        }
#endif
        stage_renderer_config_t stage_config;
        stage_renderer_config_default(&stage_config);
        stage_config.world_x = st00_camera.world_x;
        stage_config.world_y = st00_camera.world_y;
#if STAGE_SUBSTAGE == 0
        stage_configure_st00_visual_layers(&stage_config);
#endif
        startup_profile_begin(&stage_renderer_phase,
                              "stage_renderer_cache");
        st00_renderer_ready = stage_renderer_init(ST00_RENDERER_HANDLE,
                                                  &st00_stage,
                                                  &stage_config);
        startup_profile_end(&stage_renderer_phase);
        hardware_budget_diagnostic_memory_snapshot(
            st00_renderer_ready ? "stage_renderer_ready" :
                                  "stage_renderer_init_failed");
        if (!st00_renderer_ready) {
            debugf("stage renderer: initialization failed; continuing without background\n");
        } else {
#if STAGE_SUBSTAGE == 0
            stage_searchlight_init(&st00_searchlight);
            stage_searchlight_set_camera(&st00_searchlight,
                                         st00_camera.world_x,
                                         st00_camera.world_y);
            st00_palette_animator_ready =
                stage_palette_animator_init(&st00_palette_animator,
                                            ST00_RENDERER_HANDLE);
            if (!st00_palette_animator_ready) {
                debugf("stage palette anim: unavailable; keeping static palettes\n");
            }
#endif
        }
    }
    startup_profile_end(&stage_load_phase);
#else
    startup_profile_report_skipped("stage_load_parse");
    startup_profile_report_skipped("stage_renderer_cache");
    hardware_budget_diagnostic_memory_snapshot("stage_loading_skipped");
#endif
    /* The CI4 frame-0 draw path is intentionally disabled in the active
     * renderer. Keep its source/assets intact, but do not pay its startup
     * load cost in optimized builds. The profiling baseline can restore the
     * old initialization with STARTUP_SKIP_CI4_SUPPORT=0. */
#if MMX4_SKIP_CI4_SUPPORT
    startup_profile_report_skipped("ci4_support");
    hardware_budget_diagnostic_memory_snapshot("ci4_support_skipped");
#else
    startup_profile_begin(&ci4_phase, "ci4_support");
    bool ci4_ready = normal_x_ci4_frame0_init();
    ci4_phase.requested_count = 20;
    ci4_phase.loaded_count = ci4_ready ? 20 : 0;
    ci4_phase.failed_count = ci4_ready ? 0 : 1;
    startup_profile_end(&ci4_phase);
    hardware_budget_diagnostic_memory_snapshot(
        ci4_ready ? "ci4_support_loaded" : "ci4_support_failed");
#endif

    sprite_t *walk_frames[WALK_FRAME_COUNT] = { 0 };
    sprite_t *walk_master = NULL;
    int walk_loaded_count = 0;
    sprite_t *normal_x_walk_sheet = NULL;
    int normal_x_walk_sheet_available = 0;
    sprite_t *normal_x_walk_shoot_frames[
        NORMAL_X_WALK_SHOOT_FRAME_COUNT
    ] = { 0 };
    int normal_x_walk_shoot_loaded_count = 0;
    int normal_x_walk_shoot_available = 0;
    sprite_t *normal_x_attack_frames[NORMAL_X_ATTACK_FRAME_COUNT] = { 0 };
    int normal_x_attack_loaded_count = 0;
    int normal_x_attack_available = 0;
    sprite_t *idle_master = NULL;
    int idle_loaded_count = 0;
    sprite_t *jump_fall_master = NULL;
    sprite_t *shoot_master = NULL;
    sprite_t *normal_x_buster_frames[NORMAL_X_BUSTER_FRAME_COUNT] = { 0 };
    sprite_t *normal_x_mid_projectile_frames[
        NORMAL_X_MID_BUSTER_FRAME_COUNT] = { 0 };
    sprite_t *normal_x_mid_muzzle_frames[NORMAL_X_MID_MUZZLE_TICKS] = { 0 };
    sprite_t *normal_x_full_projectile_frames[
        NORMAL_X_FULL_BUSTER_FRAME_COUNT] = { 0 };
    sprite_t *normal_x_full_ring_frames[NORMAL_X_FULL_RING_FRAME_COUNT] = { 0 };
    sprite_t *stage_core_blast_frames[COMBAT_BLAST_FRAME_COUNT] = { 0 };
    sprite_t *stage_core_smoke_frames[15] = { 0 };
    sprite_t *stage_core_rejection_frames[
        REJECTION_FEEDBACK_FRAME_COUNT] = { 0 };
    sprite_t *charge_idle_master = NULL;
    sprite_t *partial_charge_master = NULL;
    sprite_t *full_charge_master = NULL;
    sprite_t *dash_master = NULL;
    sprite_t *fourth_armor_master = NULL;
    sprite_t *normal_x_low_idle_frames[6] = { 0 };
    sprite_t *fourth_low_idle_frames[6] = { 0 };
    sprite_t *fourth_armor_pl00_component_atlas = NULL;
    sprite_t *zero_idle_frames[ZERO_IDLE_FRAME_COUNT] = { 0 };
    sprite_t *zero_low_idle_frames[6] = { 0 };
    sprite_t *zero_movement_frames[ZERO_MOVEMENT_FRAME_COUNT] = { 0 };
    sprite_t *zero_movement_lower_frames[4] = { 0 };
    sprite_t *zero_dash_frames[ZERO_DASH_FRAME_COUNT] = { 0 };
    sprite_t *zero_saber_player_sprites[ZERO_SABER_ANIMATION_COUNT]
        [ZERO_SABER_MAX_PLAYER_STEPS] = { 0 };
    sprite_t *zero_saber_weapon_sprites[ZERO_SABER_ANIMATION_COUNT]
        [ZERO_SABER_MAX_WEAPON_STEPS] = { 0 };
    sprite_t *player_damage_sprites[2]
        [PLAYER_DAMAGE_REACTION_HURT_TYPE_COUNT][PLAYER_DAMAGE_REACTION_MAX_STEPS]
        = { 0 };
    sprite_t *player_death_orb_sprites[2]
        [PLAYER_DEATH_ORB_FRAME_LAST - PLAYER_DEATH_ORB_FRAME_FIRST + 1]
        = { 0 };

    const bool normal_x_selected =
        !MMX4_CHARACTER_SCOPED_INIT || selected_character == CHARACTER_NORMAL_X;
    const bool zero_selected =
        !MMX4_CHARACTER_SCOPED_INIT || selected_character == CHARACTER_ZERO;

    if (normal_x_selected) {
        startup_profile_begin(&normal_x_phase, "normal_x_resources");
    } else {
        startup_profile_report_skipped("normal_x_resources");
    }

    // Retain the legacy walk sheet for dash rendering. Normal walking uses
    // the packed Normal X sheet below.
    if (normal_x_selected) {
        walk_master = sprite_load("rom:/X/walk/walk-sheet.sprite");
        walk_loaded_count = walk_master ? WALK_FRAME_COUNT : 0;
        if (!walk_master) {
            walk_loaded_count = load_frames(walk_frames, WALK_FRAME_COUNT, "walk");
        }

        normal_x_walk_sheet = sprite_load(
            "rom:/X/Normal X/walk animation/walk_sheet.sprite");
        normal_x_walk_sheet_available = normal_x_walk_sheet &&
            normal_x_walk_sheet->width == NORMAL_X_WALK_SHEET_WIDTH &&
            normal_x_walk_sheet->height == NORMAL_X_WALK_SHEET_HEIGHT;
        if (!normal_x_walk_sheet_available) {
            sprite_free_and_clear(&normal_x_walk_sheet);
        }

        // Walking-while-shooting uses the extracted transparent frame copies
        // as explicit sprites. Do not load the labeled contact sheet.
        for (int i = 0; i < NORMAL_X_WALK_SHOOT_FRAME_COUNT; i++) {
            char path[64];
            snprintf(path, sizeof(path),
                     "rom:/X/Normal X/walk shoot/frame_%03d.sprite",
                     normal_x_walk_shoot_source_frame_ids[i]);
            normal_x_walk_shoot_frames[i] = sprite_load(path);
            if (normal_x_walk_shoot_frames[i]) {
                normal_x_walk_shoot_loaded_count++;
            }
        }
        normal_x_walk_shoot_available =
            normal_x_walk_shoot_loaded_count ==
                NORMAL_X_WALK_SHOOT_FRAME_COUNT;

        /* The attack variants use the complete approved PNG canvases. Their
         * transparent padding is intentionally retained; the manifest-derived
         * provisional origins below are applied at draw time. */
        for (int i = 0; i < NORMAL_X_ATTACK_FRAME_COUNT; i++) {
            char path[80];
            snprintf(path, sizeof(path),
                     "rom:/X/Normal X/attack_variants/frame_%03d.sprite",
                     normal_x_attack_source_frame_ids[i]);
            normal_x_attack_frames[i] = sprite_load(path);
            if (!normal_x_attack_frames[i] ||
                normal_x_attack_frames[i]->width !=
                    normal_x_attack_frame_widths[i] ||
                normal_x_attack_frames[i]->height !=
                    normal_x_attack_frame_heights[i]) {
                sprite_free_and_clear(&normal_x_attack_frames[i]);
            } else {
                normal_x_attack_loaded_count++;
            }
        }
        normal_x_attack_available = normal_x_attack_loaded_count ==
            NORMAL_X_ATTACK_FRAME_COUNT;

        idle_master = sprite_load("rom:/X/idle/idle-sheet.sprite");
        idle_loaded_count = idle_master ? IDLE_FRAME_COUNT : 0;
        {
            const player_low_health_idle_profile_t *profile =
                player_low_health_idle_profile(
                    PLAYER_HEALTH_CHARACTER_NORMAL_X);
            for (uint8_t frame = 0; frame < profile->unique_frame_count; frame++) {
                char path[96];
                snprintf(path, sizeof(path),
                         "rom:/X/Normal X/idle/low_hp/frame_%03u.sprite",
                         (unsigned)profile->unique_frame_ids[frame]);
                normal_x_low_idle_frames[frame] = sprite_load(path);
            }
        }

        jump_fall_master = sprite_load("rom:/X/jump-fall-sheet.sprite");

        shoot_master = sprite_load(
            "rom:/X/Normal X/idle shoot/idle_shoot_crisp.sprite");
        static const char *normal_x_buster_frame_paths[NORMAL_X_BUSTER_FRAME_COUNT] = {
        "rom:/X/Normal X/buster/cleaned/frame_077.sprite",
        "rom:/X/Normal X/buster/cleaned/frame_078.sprite",
        "rom:/X/Normal X/buster/cleaned/frame_079.sprite",
        "rom:/X/Normal X/buster/cleaned/frame_07A.sprite",
    };
        for (int i = 0; i < NORMAL_X_BUSTER_FRAME_COUNT; i++) {
            normal_x_buster_frames[i] = sprite_load(normal_x_buster_frame_paths[i]);
            if (!normal_x_buster_frames[i] ||
                normal_x_buster_frames[i]->width != NORMAL_X_BUSTER_FRAME_WIDTH ||
                normal_x_buster_frames[i]->height != NORMAL_X_BUSTER_FRAME_HEIGHT) {
                sprite_free_and_clear(&normal_x_buster_frames[i]);
            }
        }
        static const char *normal_x_mid_projectile_paths[NORMAL_X_MID_BUSTER_FRAME_COUNT] = {
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P1.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P2.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P3.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P4.sprite",
    };
        static const char *normal_x_mid_muzzle_paths[NORMAL_X_MID_MUZZLE_TICKS] = {
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M1.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M2.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M3.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M4.sprite",
    };
        static const char *normal_x_full_projectile_paths[NORMAL_X_FULL_BUSTER_FRAME_COUNT] = {
        "rom:/X/Normal X/buster_charge_effects/full_projectile/A.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_projectile/B.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_projectile/C.sprite",
    };
        static const char *normal_x_full_ring_paths[NORMAL_X_FULL_RING_FRAME_COUNT] = {
        "rom:/X/Normal X/buster_charge_effects/full_ring/R1.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R2.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R3.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R4.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R5.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R6.sprite",
    };
        for (int i = 0; i < NORMAL_X_MID_BUSTER_FRAME_COUNT; i++) {
        normal_x_mid_projectile_frames[i] = sprite_load(normal_x_mid_projectile_paths[i]);
        if (!normal_x_mid_projectile_frames[i] ||
            normal_x_mid_projectile_frames[i]->width != 32 ||
            normal_x_mid_projectile_frames[i]->height != 32) {
            sprite_free_and_clear(&normal_x_mid_projectile_frames[i]);
        }
        normal_x_mid_muzzle_frames[i] = sprite_load(normal_x_mid_muzzle_paths[i]);
        if (!normal_x_mid_muzzle_frames[i] ||
            normal_x_mid_muzzle_frames[i]->width != 32 ||
            normal_x_mid_muzzle_frames[i]->height != 32) {
            sprite_free_and_clear(&normal_x_mid_muzzle_frames[i]);
        }
    }
        for (int i = 0; i < NORMAL_X_FULL_BUSTER_FRAME_COUNT; i++) {
        normal_x_full_projectile_frames[i] = sprite_load(normal_x_full_projectile_paths[i]);
        if (!normal_x_full_projectile_frames[i] ||
            normal_x_full_projectile_frames[i]->width != 64 ||
            normal_x_full_projectile_frames[i]->height != 32) {
            sprite_free_and_clear(&normal_x_full_projectile_frames[i]);
        }
    }
        for (int i = 0; i < NORMAL_X_FULL_RING_FRAME_COUNT; i++) {
        normal_x_full_ring_frames[i] = sprite_load(normal_x_full_ring_paths[i]);
        if (!normal_x_full_ring_frames[i] ||
            normal_x_full_ring_frames[i]->width != 64 ||
            normal_x_full_ring_frames[i]->height != 80) {
            sprite_free_and_clear(&normal_x_full_ring_frames[i]);
        }
        }
        charge_idle_master = sprite_load(
            "rom:/X/Normal X/charge shot idle/normal_x_aligned_crisp.sprite");
        if (!charge_idle_master || charge_idle_master->width != 256 ||
            charge_idle_master->height != 192) {
            sprite_free_and_clear(&charge_idle_master);
        }
        partial_charge_master = sprite_load(
            "rom:/X/Normal X/idle shoot/idle_shoot_partial_charge.sprite");
        if (!partial_charge_master || partial_charge_master->width != 256 ||
            partial_charge_master->height != 128) {
            sprite_free_and_clear(&partial_charge_master);
        }
        full_charge_master = sprite_load(
            "rom:/X/Normal X/full charge shooting/normal_x_full_charge_atlas.sprite");
        if (!full_charge_master || full_charge_master->width != 192 ||
            full_charge_master->height != 192) {
            sprite_free_and_clear(&full_charge_master);
        }
        dash_master = sprite_load("rom:/X/Normal X/dash/normal_dash.sprite");
        if (!dash_master || dash_master->width != 192 ||
            dash_master->height != 192) {
            sprite_free_and_clear(&dash_master);
        }
    }
    if (normal_x_selected) {
        load_player_damage_sprites(
            player_damage_sprites[0], PLAYER_HEALTH_CHARACTER_NORMAL_X);
        load_player_death_orb_sprites(
            player_death_orb_sprites[0], PLAYER_HEALTH_CHARACTER_NORMAL_X);
        startup_profile_end(&normal_x_phase);
        hardware_budget_diagnostic_memory_snapshot("normal_x_resources_loaded");
    } else {
        hardware_budget_diagnostic_memory_snapshot("normal_x_resources_skipped");
    }

    startup_profile_begin(&combat_effect_phase, "combat_effect_resources");
    for (int frame = 0; frame < COMBAT_BLAST_FRAME_COUNT; frame++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/effects/core_explosion/blast/frame_%02d.sprite",
                 frame);
        stage_core_blast_frames[frame] = sprite_load(path);
        if (!stage_core_blast_frames[frame] ||
            stage_core_blast_frames[frame]->width != 64 ||
            stage_core_blast_frames[frame]->height != 64) {
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
            debugf("core blast load: frame=%d path=%s FAILED\n", frame, path);
#endif
            sprite_free_and_clear(&stage_core_blast_frames[frame]);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        } else {
            debugf("core blast load: frame=%d path=%s format=%u flags=0x%02X "
                   "size=%ux%u\n", frame, path,
                   (unsigned)sprite_get_format(stage_core_blast_frames[frame]),
                   (unsigned)stage_core_blast_frames[frame]->flags,
                   (unsigned)stage_core_blast_frames[frame]->width,
                   (unsigned)stage_core_blast_frames[frame]->height);
#endif
        }
    }
    for (int variant = 0; variant < COMBAT_EXPLOSION_VARIANT_COUNT;
         variant++) {
        uint8_t frame_count = combat_effects_frame_count((uint8_t)variant);
        for (int frame = 0; frame < frame_count; frame++) {
            int sprite_index = variant == 0 ? frame : 7 + frame;
            char path[96];
            snprintf(path, sizeof(path),
                     "rom:/effects/core_explosion/variant_%d/frame_%02d.sprite",
                     variant, frame);
            stage_core_smoke_frames[sprite_index] = sprite_load(path);
            if (!stage_core_smoke_frames[sprite_index] ||
                stage_core_smoke_frames[sprite_index]->width != 64 ||
                stage_core_smoke_frames[sprite_index]->height != 64) {
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
                debugf("core effect load: variant=%d frame=%d path=%s FAILED\n",
                       variant, frame, path);
#endif
                sprite_free_and_clear(&stage_core_smoke_frames[sprite_index]);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
            } else {
                debugf("core effect load: variant=%d frame=%d path=%s "
                       "format=%u flags=0x%02X size=%ux%u\n",
                       variant, frame, path,
                       (unsigned)sprite_get_format(
                           stage_core_smoke_frames[sprite_index]),
                       (unsigned)stage_core_smoke_frames[sprite_index]->flags,
                       (unsigned)stage_core_smoke_frames[sprite_index]->width,
                       (unsigned)stage_core_smoke_frames[sprite_index]->height);
#endif
            }
        }
    }
    {
        static const uint16_t rejection_widths[
            REJECTION_FEEDBACK_FRAME_COUNT] = { 32, 40, 48, 48, 34 };
        static const uint16_t rejection_heights[
            REJECTION_FEEDBACK_FRAME_COUNT] = { 32, 64, 64, 64, 68 };
        for (int frame = 0; frame < REJECTION_FEEDBACK_FRAME_COUNT; frame++) {
            char path[96];
            snprintf(path, sizeof(path),
                     "rom:/effects/core_rejection/frame_%02X.sprite",
                     0x0E + frame);
            stage_core_rejection_frames[frame] = sprite_load(path);
            if (!stage_core_rejection_frames[frame] ||
                stage_core_rejection_frames[frame]->width !=
                    rejection_widths[frame] ||
                stage_core_rejection_frames[frame]->height !=
                    rejection_heights[frame]) {
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
                debugf("core rejection load: frame=0x%02X path=%s FAILED\n",
                       0x0E + frame, path);
#endif
                sprite_free_and_clear(&stage_core_rejection_frames[frame]);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
            } else {
                debugf("core rejection load: frame=0x%02X format=%u "
                       "size=%ux%u\n", 0x0E + frame,
                       (unsigned)sprite_get_format(
                           stage_core_rejection_frames[frame]),
                       (unsigned)stage_core_rejection_frames[frame]->width,
                       (unsigned)stage_core_rejection_frames[frame]->height);
#endif
            }
        }
    }
    startup_profile_end(&combat_effect_phase);
    hardware_budget_diagnostic_memory_snapshot("combat_effect_resources_loaded");

    const bool fourth_selected =
        !MMX4_CHARACTER_SCOPED_INIT || selected_character == CHARACTER_FOURTH_ARMOR;
    if (fourth_selected) {
        startup_profile_begin(&fourth_armor_phase, "fourth_armor_resources");
    } else {
        startup_profile_report_skipped("fourth_armor_resources");
    }

    if (fourth_selected) {
    fourth_armor_master = sprite_load("rom:/X/x_sprite_atlas_fourth_armor.sprite");
    if (!fourth_armor_master || fourth_armor_master->width != 504 ||
        fourth_armor_master->height != 648) {
        sprite_free_and_clear(&fourth_armor_master);
    }
    {
        const player_low_health_idle_profile_t *profile =
            player_low_health_idle_profile(
                PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR);
        for (uint8_t frame = 0; frame < profile->unique_frame_count; frame++) {
            char path[96];
            snprintf(path, sizeof(path),
                     "rom:/X/Fourth Armor/idle/low_hp/frame_%03u.sprite",
                     (unsigned)profile->unique_frame_ids[frame]);
            fourth_low_idle_frames[frame] = sprite_load(path);
        }
    }

    // The PL00 component atlas is an independent modular path. Keep the
    // complete-pose atlas above available as the fallback for every other
    // Fourth Armor pose and animation.
    fourth_armor_pl00_component_atlas = sprite_load(
        fourth_armor_pl00_sprite_set.atlas_asset_path);
    if (!fourth_armor_pl00_component_atlas ||
        fourth_armor_pl00_component_atlas->width !=
            FOURTH_ARMOR_PL00_ATLAS_WIDTH ||
        fourth_armor_pl00_component_atlas->height !=
            FOURTH_ARMOR_PL00_ATLAS_HEIGHT) {
        sprite_free_and_clear(&fourth_armor_pl00_component_atlas);
    }

    for (int frame = 0; frame < FOURTH_ARMOR_FULL_FRAME_COUNT; frame++) {
        const FourthArmorFullFrame *metadata = &fourth_armor_full_frames[frame];
        fourth_armor_full_frame_sprites[frame] = sprite_load(metadata->path);
        if (!fourth_armor_full_frame_sprites[frame] ||
            fourth_armor_full_frame_sprites[frame]->width != metadata->width ||
            fourth_armor_full_frame_sprites[frame]->height != metadata->height) {
            sprite_free_and_clear(&fourth_armor_full_frame_sprites[frame]);
        }
    }

    for (int frame = 0; frame < 8; frame++) {
        FourthBusterFrame *buster_frame = &fourth_buster_frames[frame];
        for (int piece = 0; piece < buster_frame->piece_count; piece++) {
            FourthBusterPiece *component = &buster_frame->pieces[piece];
            component->sprite = sprite_load(component->path);
            if (!component->sprite || component->sprite->width != 16 ||
                component->sprite->height != 16) {
                sprite_free_and_clear(&component->sprite);
            }
        }
    }
    for (int frame = 0; frame < 8; frame++) {
        FourthBusterLayerFrame *layer = &fourth_buster_layer_frames[frame];
        layer->before_sprite = sprite_load(layer->before_path);
        layer->after_sprite = sprite_load(layer->after_path);
        if (!layer->before_sprite || !layer->after_sprite ||
            layer->before_sprite->width != layer->width ||
            layer->before_sprite->height != layer->height ||
            layer->after_sprite->width != layer->width ||
            layer->after_sprite->height != layer->height) {
            sprite_free_and_clear(&layer->before_sprite);
            sprite_free_and_clear(&layer->after_sprite);
        }
    }

    // Load the supplied complete Fourth Armor shooting poses. The existing
    // split component sprites remain available as a fallback if any new pose
    // is missing or has an unexpected canvas size.
    for (int step = 0; step < 5; step++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/X/Fourth Armor/shooting_corrected/animation_58/"
                 "step_%02d_frame_%03d.sprite",
                 step, fourth_buster_58_source_frames[step]);
        fourth_buster_58_shooting_sprites[step] = sprite_load(path);
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (!fourth_buster_58_shooting_sprites[step]) {
            debugf("fourth shooting diagnostic: asset-load-failure "
                   "animation=0x58 step=%d source=%d asset=%s\n",
                   step, fourth_buster_58_source_frames[step], path);
        }
#endif

        snprintf(path, sizeof(path),
                 "rom:/X/Fourth Armor/shooting_corrected/animation_5a/"
                 "step_%02d_frame_%03d.sprite",
                 step, fourth_buster_5a_source_frames[step]);
        fourth_buster_5a_shooting_sprites[step] = sprite_load(path);
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (!fourth_buster_5a_shooting_sprites[step]) {
            debugf("fourth shooting diagnostic: asset-load-failure "
                   "animation=0x5A step=%d source=%d asset=%s\n",
                   step, fourth_buster_5a_source_frames[step], path);
        }
#endif
    }
    for (int step = 0; step < 7; step++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/X/Fourth Armor/shooting_corrected/animation_5b/"
                 "step_%02d_frame_%03d.sprite",
                 step, fourth_buster_5b_source_frames[step]);
        fourth_buster_5b_shooting_sprites[step] = sprite_load(path);
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (!fourth_buster_5b_shooting_sprites[step]) {
            debugf("fourth shooting diagnostic: asset-load-failure "
                   "animation=0x5B step=%d source=%d asset=%s\n",
                   step, fourth_buster_5b_source_frames[step], path);
        }
#endif
    }
    }
    if (fourth_selected) {
        startup_profile_end(&fourth_armor_phase);
        hardware_budget_diagnostic_memory_snapshot(
            "fourth_armor_resources_loaded");
    } else {
        hardware_budget_diagnostic_memory_snapshot(
            "fourth_armor_resources_skipped");
    }

    static const char *zero_idle_frame_paths[ZERO_IDLE_FRAME_COUNT] = {
        "rom:/Zero/idle/frame_000.sprite",
        "rom:/Zero/idle/frame_146.sprite",
        "rom:/Zero/idle/frame_147.sprite",
        "rom:/Zero/idle/frame_148.sprite",
        "rom:/Zero/idle/frame_001.sprite",
        "rom:/Zero/idle/frame_002.sprite",
    };
    if (zero_selected) {
    startup_profile_begin(&zero_phase, "zero_resources");
    for (int i = 0; i < ZERO_IDLE_FRAME_COUNT; i++) {
        zero_idle_frames[i] = sprite_load(zero_idle_frame_paths[i]);
        if (!zero_idle_frames[i] || zero_idle_frames[i]->width != 64 ||
            zero_idle_frames[i]->height != 64) {
            sprite_free_and_clear(&zero_idle_frames[i]);
        }
    }
    {
        const player_low_health_idle_profile_t *profile =
            player_low_health_idle_profile(PLAYER_HEALTH_CHARACTER_ZERO);
        for (uint8_t frame = 0; frame < profile->unique_frame_count; frame++) {
            char path[80];
            snprintf(path, sizeof(path), "rom:/Zero/idle/low_hp/frame_%03u.sprite",
                     (unsigned)profile->unique_frame_ids[frame]);
            zero_low_idle_frames[frame] = sprite_load(path);
        }
    }
    for (int frame = 3; frame <= 34; frame++) {
        char path[64];
        if (frame >= 29 && frame <= 32) {
            snprintf(path, sizeof(path), "rom:/Zero/movement/frame_%03d_top.sprite", frame);
            char lower_path[64];
            snprintf(lower_path, sizeof(lower_path), "rom:/Zero/movement/frame_%03d_bottom.sprite", frame);
            zero_movement_lower_frames[frame - 29] = sprite_load(lower_path);
        } else {
            snprintf(path, sizeof(path), "rom:/Zero/movement/frame_%03d.sprite", frame);
        }
        zero_movement_frames[frame - 3] = sprite_load(path);
    }
    for (int i = 0; i < ZERO_DASH_FRAME_COUNT; i++) {
        char path[80];
        snprintf(path, sizeof(path), "rom:/Zero/dash/frame_%03d.sprite",
                 ZERO_DASH_FRAME_FIRST + i);
        zero_dash_frames[i] = sprite_load(path);
    }

    for (int animation = 0; animation < ZERO_SABER_ANIMATION_COUNT; animation++) {
        for (int step = 0; step < zero_saber_player_step_counts[animation]; step++) {
            char path[96];
            snprintf(path, sizeof(path), "rom:/Zero/saber/animation_%02x/step_%02d.sprite",
                     zero_saber_animation_ids[animation], step);
            sprite_t *sprite = sprite_load(path);
            if (!sprite || sprite->width != ZERO_SABER_CANVAS_WIDTH ||
                sprite->height != zero_saber_player_canvas_heights[animation]) {
                sprite_free_and_clear(&sprite);
            }
            zero_saber_player_sprites[animation][step] = sprite;
        }
        for (int step = 0; step < zero_saber_weapon_step_counts[animation]; step++) {
            char path[96];
            snprintf(path, sizeof(path), "rom:/Zero/saber/weapon_%02x/step_%02d.sprite",
                     zero_saber_weapon_animation_ids[animation], step);
            sprite_t *sprite = sprite_load(path);
            if (!sprite || sprite->width != ZERO_SABER_CANVAS_WIDTH ||
                sprite->height != ZERO_SABER_CANVAS_HEIGHT) {
                sprite_free_and_clear(&sprite);
            }
            zero_saber_weapon_sprites[animation][step] = sprite;
        }
    }
    load_player_damage_sprites(
        player_damage_sprites[1], PLAYER_HEALTH_CHARACTER_ZERO);
    load_player_death_orb_sprites(
        player_death_orb_sprites[1], PLAYER_HEALTH_CHARACTER_ZERO);
    startup_profile_end(&zero_phase);
    } else {
        startup_profile_report_skipped("zero_resources");
    }
    hardware_budget_diagnostic_memory_snapshot(
        zero_selected ? "zero_resources_loaded" : "zero_resources_skipped");

    debugf("startup: deferred gameplay initialization complete in %uus; "
           "Sky Lagoon intro resources ready\n",
           (unsigned)TICKS_TO_US(TICKS_DISTANCE(gameplay_init_start_ticks,
                                                TICKS_READ())));
#if STAGE_READY_PRESENTATION_ENABLED
    load_stage_ready_sprites();
    load_stage_entry_beam_sprites();
#endif
#if HITSTOP_RUNTIME_DIAGNOSTIC
#if STAGE_LOADING_ENABLED
    debugf("hsdiag: stage-init-complete selected=%u stage_asset=%u "
           "collision=%u renderer=%u palette=%u camera=(%d,%d)\n",
           (unsigned)selected_character, stage_asset_ready ? 1u : 0u,
           st00_collision_ready ? 1u : 0u, st00_renderer_ready ? 1u : 0u,
           st00_palette_animator_ready ? 1u : 0u,
           (int)st00_camera.world_x, (int)st00_camera.world_y);
#else
    debugf("hsdiag: stage-init-complete selected=%u stage_loading=0\n",
           (unsigned)selected_character);
#endif
#endif

    /* Wall assets are lazy-loaded by the active character path.  Normal X's
     * wall poses use the dedicated authentic-raster atlas.  The previously
     * generated component layers remain packaged for reference, but are not
     * selected by normal operation.  Fourth Armor and Zero keep their
     * existing paths unchanged. */
    sprite_t *normal_x_wall_atlas = NULL;
    sprite_t *fourth_armor_wall_atlas = NULL;
    sprite_t *zero_wall_frame_sprites[66] = { 0 };
    static const int zero_wall_frame_ids[] = {
        22, 23, 35, 36, 37, 38, 39, 40, 41, 42, 43,
    };

    // Optional Fourth Armor overlay sheets (NULL until ready; base X still draws).
    sprite_t *armor_leg_sheet  = NULL;
    sprite_t *armor_body_sheet = NULL;
    sprite_t *armor_head_sheet = NULL;
    sprite_t *armor_arm_sheet  = NULL;

    int player_width = 0;
    int player_height = 0;
    for (int i = 0; i < idle_loaded_count; i++) {
        if (idle_frame_rects[i].width > player_width) player_width = idle_frame_rects[i].width;
        if (idle_frame_rects[i].height > player_height) player_height = idle_frame_rects[i].height;
    }
    for (int i = 0; i < walk_loaded_count; i++) {
        int width = walk_master ? walk_frame_rects[i].width : walk_frames[i]->width;
        int height = walk_master ? walk_frame_rects[i].height : walk_frames[i]->height;
        if (width > player_width) player_width = width;
        if (height > player_height) player_height = height;
    }
    if (selected_character == CHARACTER_ZERO && zero_idle_frames[0]) {
        player_width = zero_idle_frames[0]->width;
        player_height = zero_idle_frames[0]->height;
    }

    int idle_frame_index = 0;
    normal_x_presentation_state_t normal_x_presentation;
    normal_x_presentation_init(&normal_x_presentation, display_vblank_count);
#define walk_frame_index normal_x_presentation.walk_frame_index
#define walk_animation_step normal_x_presentation.walk_animation_step
#define walk_animation_ticks normal_x_presentation.walk_animation_ticks
#define last_walk_vblank_count normal_x_presentation.last_walk_vblank_count
#define was_walking_state normal_x_presentation.was_walking_state
#define normal_x_attack_variant normal_x_presentation.attack_variant
#define normal_x_attack_animation_step normal_x_presentation.attack_animation_step
#define normal_x_attack_animation_ticks normal_x_presentation.attack_animation_ticks
#define last_normal_x_attack_vblank_count normal_x_presentation.last_attack_vblank_count
    int animation_ticks = 0;
    int was_moving = 0;
    normal_x_shooting_state_t normal_x_shooting;
    normal_x_shooting_init(&normal_x_shooting);
#define normal_x_walk_shoot_active normal_x_shooting.walk_shoot_active
#define normal_x_walk_shoot_starting normal_x_shooting.walk_shoot_starting
#define normal_x_walk_shoot_start_step normal_x_shooting.walk_shoot_start_step
#define normal_x_walk_shoot_loop_step normal_x_shooting.walk_shoot_loop_step
#define normal_x_walk_shoot_ticks normal_x_shooting.walk_shoot_ticks
#define shoot_active normal_x_shooting.shoot_active
#define shoot_step normal_x_shooting.shoot_step
#define shoot_ticks normal_x_shooting.shoot_ticks
#define shoot_pose_ticks normal_x_shooting.shoot_pose_ticks
#define shoot_pose_limit normal_x_shooting.shoot_pose_limit
#define shoot_just_started normal_x_shooting.shoot_just_started
#define shoot_cooldown_ticks normal_x_shooting.shoot_cooldown_ticks
#define charging_buster normal_x_shooting.charging_buster
#define charge_ticks normal_x_shooting.charge_ticks
#define shoot_release_pending normal_x_shooting.shoot_release_pending
#define pending_shot_charge_ticks normal_x_shooting.pending_shot_charge_ticks
#define shoot_charge_ticks normal_x_shooting.shoot_charge_ticks
#define normal_x_projectiles normal_x_shooting.projectiles
    FourthArmorAnimation fourth_animation = FOURTH_ANIMATION_IDLE;
    int fourth_animation_step = 0;
    int fourth_animation_ticks = 0;
    int fourth_dash_looping = 0;
    int fourth_animation_just_started = 1;
    uint32_t last_fourth_animation_vblank_count = display_vblank_count;
    int fourth_frame_index = 0;
    uint16_t fourth_low_idle_frame_id = 122;
    player_low_health_idle_cursor_t normal_x_low_idle_cursor = { 0 };
    player_low_health_idle_cursor_t zero_low_idle_cursor = { 0 };
    int zero_idle_step = 0;
    int zero_idle_ticks = 0;
    int zero_idle_just_started = 0;
    uint32_t last_zero_idle_vblank_count = display_vblank_count;
    int zero_animation_id = 0;
    int zero_animation_step = 0;
    int zero_animation_ticks = 0;
    int zero_dash_animation_id = 0;
    int zero_dash_animation_step = 0;
    int zero_dash_animation_ticks = 0;
    int zero_dash_animation_just_started = 0;
    uint32_t last_zero_dash_vblank_count = display_vblank_count;
    int zero_was_grounded = 1;
    int normal_x_was_grounded = 1;
    int wall_animation_id = 0;
    int wall_animation_step = 0;
    int wall_animation_ticks = 0;
    uint32_t last_wall_animation_vblank_count = display_vblank_count;
    zero_saber_state_t zero_saber_state;
    zero_saber_state_init(&zero_saber_state, display_vblank_count);
    // Fourth Armor has independent Buster charge, cooldown, and pose state.
    int fourth_charging_buster = 0;
    int fourth_charge_ticks = 0;
    uint32_t last_fourth_charge_vblank_count = display_vblank_count;
    int fourth_shoot_release_pending = 0;
    int fourth_pending_shot_charge_ticks = 0;
    int fourth_buster_shoot_active = 0;
    int fourth_buster_shoot_animation = 0;
    int fourth_buster_shoot_step = 0;
    int fourth_buster_shoot_ticks = 0;
    int fourth_buster_shoot_pose_ticks = 0;
    int fourth_buster_shoot_pose_limit = SHOOT_ATTACK_POSE_TICKS;
    uint32_t last_fourth_buster_shoot_vblank_count = display_vblank_count;
    int fourth_shoot_cooldown_ticks = 0;
    uint32_t last_fourth_shoot_input_vblank_count = display_vblank_count;
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
    int fourth_shoot_diag_animation = -1;
    int fourth_shoot_diag_step = -1;
    int fourth_shoot_diag_source_frame = -1;
    int fourth_shoot_diag_facing_left = -1;
    int fourth_shoot_diag_path = -1;
#endif

    // Armor flags start at 0 (normal X).
    FourthArmorFlags armor_flags = { 0, 0, 0, 0 };

    // 8.8 fixed point: 1 pixel = PHYSICS_ONE (256).  In stage mode these
    // values remain in world space; screen coordinates are derived after the
    // shared camera has been updated below.
#if STAGE_LOADING_ENABLED
    int player_x_fp = (ST00_STAGE_VISUAL_PLAYER_WORLD_X - player_width / 2) *
                      PHYSICS_ONE;
#else
    int player_x_fp = ST00_STAGE_PROTOTYPE_PLAYER_SCREEN_X * PHYSICS_ONE;
#endif
    int facing_left = 0;
    int ground_dash_active = 0;
    int ground_dash_direction = 1;
    int ground_dash_started_with_direction = 0;
    DashAnimationState dash_animation_state = DASH_ANIMATION_NONE;
    int dash_animation_step = 0;
    int dash_animation_ticks = 0;
    int dash_animation_just_started = 0;
    uint32_t last_dash_vblank_count = display_vblank_count;
    uint32_t ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    int ground_dash_velocity_fp = 0;
    int ground_dash_ticks = 0;
    int air_dash_momentum_direction = 0;
    int normal_x_dash_tap_direction = 0;
    int normal_x_dash_tap_ticks = 0;
    int normal_x_dash_tap_waiting_for_release = 0;
    uint32_t normal_x_dash_tap_vblank_count = display_vblank_count;
    int zero_dash_tap_direction = 0;
    int zero_dash_tap_ticks = 0;
    int zero_dash_tap_waiting_for_release = 0;
    uint32_t zero_dash_tap_vblank_count = display_vblank_count;
    /*
     * The original level-layer attributes mark the selected section's flat
     * floor tile as solid.  Source X/Fourth and Zero poses each put their last
     * visible boot row one pixel below their terrain probe; the current N64
     * canvas/draw convention makes the player bottom one further pixel below
     * that row.  This remains the startup fallback for character-only builds
     * or a missing stage asset; stage builds use layer-0 descriptor probes.
     */
#if STAGE_LOADING_ENABLED
    const int st00_platform_screen_y =
        ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y -
        st00_camera.world_y;
    const int ground_y_fp =
        (ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y - player_height) * PHYSICS_ONE;
    debugf("player: ST00_%02d platform_world_y=%d player_bottom_world_y=%d "
           "screen_bottom=(%d,%d) left=%d ground_top=%d sprite=%dx%d "
           "collision=%s\n",
           STAGE_SUBSTAGE,
           ST00_STAGE_PLATFORM_WORLD_Y,
           ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y,
           STAGE_CAMERA_FOLLOW_SCREEN_X,
           st00_platform_screen_y,
           player_x_fp / PHYSICS_ONE,
           ground_y_fp / PHYSICS_ONE,
           player_width, player_height,
           st00_collision_ready ? "STG0 layer-0 descriptors" : "fallback");
#else
    const int ground_y_fp = 100 * PHYSICS_ONE;
#endif
    const int player_world_max_x =
#if STAGE_LOADING_ENABLED
        STAGE_CAMERA_WORLD_WIDTH - player_width;
#else
        320 - player_width;
#endif
    int player_y_fp = ground_y_fp;
    int retry_spawn_x_fp = player_x_fp;
    const int retry_spawn_y_fp = ground_y_fp;
#if STAGE_LOADING_ENABLED
    stage_camera_set_player_reference(&st00_camera,
                                      player_y_fp / PHYSICS_ONE);
#endif
    int vertical_velocity_fp = 0;
    int grounded = 1;
    WallMovementState wall_state = WALL_STATE_NONE;
    int wall_side = 0;
    int wall_timer = 0;
    int jump_wall_check_grace_ticks = 0;
    AirAnimationState air_animation = AIR_ANIMATION_NONE;
    int air_frame_index = 0;
    int air_animation_ticks = 0;

    const int jump_velocity_fp = -1488;
    const int gravity_fp = 66;
    const int jump_cut_strength_fp = 66;
    const int max_fall_velocity_fp = 1664;
    const int movement_speed = 2;
    const int ground_dash_launch_velocity_fp = 1664;
    const int ground_dash_deceleration_fp = 48;
    const int ground_dash_min_velocity_fp = 1056;
    const int ground_dash_duration_ticks = 30;

    player_simulation_config_t simulation_config = {
        .jump_velocity_fp = jump_velocity_fp,
        .gravity_fp = gravity_fp,
        .jump_cut_strength_fp = jump_cut_strength_fp,
        .max_fall_velocity_fp = max_fall_velocity_fp,
        .movement_speed = movement_speed,
        .ground_dash_launch_velocity_fp = ground_dash_launch_velocity_fp,
        .ground_dash_deceleration_fp = ground_dash_deceleration_fp,
        .ground_dash_min_velocity_fp = ground_dash_min_velocity_fp,
        .ground_dash_duration_ticks = ground_dash_duration_ticks,
        .player_width = player_width,
        .player_height = player_height,
        .player_world_max_x = player_world_max_x,
        .ground_y_fp = ground_y_fp,
    };
    player_simulation_state_t simulation_state = {
        .player_x_fp = &player_x_fp,
        .player_y_fp = &player_y_fp,
        .vertical_velocity_fp = &vertical_velocity_fp,
        .grounded = &grounded,
        .facing_left = &facing_left,
        .air_animation = &air_animation,
        .air_frame_index = &air_frame_index,
        .air_animation_ticks = &air_animation_ticks,
        .ground_dash_active = &ground_dash_active,
        .ground_dash_direction = &ground_dash_direction,
        .ground_dash_started_with_direction =
            &ground_dash_started_with_direction,
        .dash_animation_state = &dash_animation_state,
        .dash_animation_step = &dash_animation_step,
        .dash_animation_ticks = &dash_animation_ticks,
        .dash_animation_just_started = &dash_animation_just_started,
        .last_dash_vblank_count = &last_dash_vblank_count,
        .ground_dash_dpad_activation_vblank_count =
            &ground_dash_dpad_activation_vblank_count,
        .ground_dash_velocity_fp = &ground_dash_velocity_fp,
        .ground_dash_ticks = &ground_dash_ticks,
        .air_dash_momentum_direction = &air_dash_momentum_direction,
        .jump_wall_check_grace_ticks = &jump_wall_check_grace_ticks,
        .wall_state = &wall_state,
        .wall_side = &wall_side,
        .wall_timer = &wall_timer,
    };
    zero_dash_saber_state_t zero_dash_saber_state = {
        .zero_saber_active = &zero_saber_state.active,
        .zero_saber_airborne = &zero_saber_state.airborne,
        .ground_dash_active = &ground_dash_active,
        .ground_dash_started_with_direction =
            &ground_dash_started_with_direction,
        .ground_dash_velocity_fp = &ground_dash_velocity_fp,
        .ground_dash_ticks = &ground_dash_ticks,
        .dash_animation_state = &dash_animation_state,
        .dash_animation_step = &dash_animation_step,
        .dash_animation_ticks = &dash_animation_ticks,
        .dash_animation_just_started = &dash_animation_just_started,
        .last_dash_vblank_count = &last_dash_vblank_count,
        .ground_dash_dpad_activation_vblank_count =
            &ground_dash_dpad_activation_vblank_count,
        .zero_dash_animation_id = &zero_dash_animation_id,
        .zero_dash_animation_step = &zero_dash_animation_step,
        .zero_dash_animation_ticks = &zero_dash_animation_ticks,
        .zero_dash_animation_just_started = &zero_dash_animation_just_started,
        .last_zero_dash_vblank_count = &last_zero_dash_vblank_count,
    };
    uint32_t last_simulation_vblank_ticks = display_last_vblank_ticks;
    player_simulation_scheduler_t simulation_scheduler;
    player_simulation_scheduler_init(&simulation_scheduler,
                                     display_vblank_count);
    hitstop_state_t hitstop;
    hitstop_init(&hitstop);
    /* Phase 6C remains the sole entry-lock boundary.  The standard profile
     * keeps the opening disabled until beam-in and landing are integrated. */
    const bool stage_entry_presentation_enabled =
        STAGE_READY_PRESENTATION_ENABLED != 0 &&
        selected_character != CHARACTER_FOURTH_ARMOR;
    stage_entry_controller_t stage_entry;
    stage_entry_controller_init(&stage_entry,
                                stage_entry_presentation_enabled);
    /* Establish a fresh one-shot boundary for stage restart/re-entry while
     * retaining the single gameplay audio/mixer owner. */
    rejection_feedback_audio_reset_stage_entry(&rejection_audio);
    stage_ready_presentation_t stage_ready;
    stage_ready_presentation_init(&stage_ready,
                                  stage_entry_presentation_enabled);
    stage_entry_beam_in_t stage_entry_beam;
    stage_entry_beam_in_init(&stage_entry_beam,
                             stage_entry_presentation_enabled,
                             selected_character == CHARACTER_ZERO
                                 ? STAGE_ENTRY_BEAM_CHARACTER_ZERO
                                 : STAGE_ENTRY_BEAM_CHARACTER_X);
#if STAGE_READY_RUNTIME_DIAGNOSTIC
    debugf("readydiag: init selected=%u enabled=%u entry_phase=%u "
           "ready_phase=%u beam_phase=%u player=(%d,%d) visible=%u "
           "collision=%u locked=%u\n",
           (unsigned)selected_character,
           stage_entry_presentation_enabled ? 1u : 0u,
           (unsigned)stage_entry_controller_phase(&stage_entry),
           (unsigned)stage_ready.phase, (unsigned)stage_entry_beam.phase,
           player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
           stage_entry.player_visible ? 1u : 0u,
           stage_entry.player_collision_eligible ? 1u : 0u,
           stage_entry.gameplay_locked ? 1u : 0u);
#endif
#if HITSTOP_RUNTIME_DIAGNOSTIC
    uint32_t hitstop_diag_outer_frame = 0;
    uint32_t hitstop_diag_tick_logs = 0;
    uint32_t hitstop_diag_event_logs = 0;
    debugf("hsdiag: stage-entry selected=%u live_switching=%u "
           "outer_frame=0 scheduler_debt=%u hitstop_pending=%u "
           "hitstop_countdown=%u zero_active=%u zero_weapon_active=%u "
           "player=(%d,%d)\n",
           (unsigned)selected_character,
           (unsigned)MMX4_LIVE_CHARACTER_SWITCHING,
           (unsigned)simulation_scheduler.tick_debt,
           hitstop.pending_request ? 1u : 0u,
           (unsigned)hitstop.countdown,
           zero_saber_state.active ? 1u : 0u,
           zero_saber_state.weapon_active ? 1u : 0u,
           player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE);
#endif
    uint32_t reported_b_event_overflow_count = 0;
#if STAGE_LOADING_ENABLED
    int16_t previous_simulation_camera_x = st00_camera.world_x;
    int16_t previous_simulation_camera_y = st00_camera.world_y;
    int16_t current_simulation_camera_x = st00_camera.world_x;
    int16_t current_simulation_camera_y = st00_camera.world_y;
    uint8_t simulation_camera_substage = st00_camera.substage;
    bool camera_interpolation_valid = false;
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
    int camera_diagnostic_last_deadband = 99;
    int camera_diagnostic_frame_event = 0;
#endif
#endif
    int pending_dpad_dash_requested = 0;
    int pending_dpad_dash_direction = 0;
    int pending_zero_dpad_dash_requested = 0;
    int pending_zero_dpad_dash_direction = 0;
    directional_input_state_t normal_x_directional_input_state = { 0 };
    int normal_x_directional_input_initialized = 0;
    bool death_completion_pending = false;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
    int normal_x_dash_diag_last_held_direction = 0;
    int normal_x_dash_diag_last_grounded = grounded;
    int normal_x_dash_diag_last_wall_state = wall_state;
    int normal_x_dash_diag_last_dash_active = ground_dash_active;
#endif
    const uint32_t startup_start_ticks = title_start_ticks
        ? title_start_ticks : gameplay_init_start_ticks;
    bool startup_first_playable_frame_reported = false;
#if STAGE_RENDERER_BENCHMARK
    uint32_t stage_renderer_benchmark_frame = 0;
    bool stage_renderer_benchmark_completion_reported = false;
#if HARDWARE_BUDGET_DIAGNOSTIC
    stage_renderer_benchmark_workload_t frame_benchmark_workload =
        STAGE_RENDERER_BENCHMARK_STATIONARY;
    bool frame_benchmark_measurement = false;
    bool frame_benchmark_active = false;
#endif
#endif
#if GAMEPLAY_CLOCK_TRACE
    uint32_t gameplay_clock_outer_frame = 0;
    uint32_t gameplay_clock_last_vblank = display_vblank_count;
    gameplay_clock_trace_init();
#endif
#if STAGE_CORE_OVERRIDE_DIAGNOSTICS
    uint32_t stage_core_override_outer_frame = 0;
#endif

#if HEALTH_PICKUPS_ENABLED
#define RESET_HEALTH_PICKUPS() do { \
        health_pickup_pool_reset_runtime(&st00_health_pickups); \
        (void)health_pickup_pool_activate_stage_records( \
            &st00_health_pickups, STAGE_SUBSTAGE); \
    } while (0)
#else
#define RESET_HEALTH_PICKUPS() do { \
        health_pickup_pool_reset_runtime(&st00_health_pickups); \
    } while (0)
#endif

#define RESET_RETRY_RUNTIME() do { \
        uint8_t retry_checkpoint = st00_camera.checkpoint; \
        retry_spawn_x_fp = \
            (stage_camera_checkpoint_player_x(&st00_camera, \
                retry_checkpoint) - player_width / 2) * PHYSICS_ONE; \
        player_x_fp = retry_spawn_x_fp; \
        player_y_fp = retry_spawn_y_fp; \
        vertical_velocity_fp = 0; \
        grounded = 1; \
        facing_left = 0; \
        wall_state = WALL_STATE_NONE; \
        wall_side = 0; \
        wall_timer = 0; \
        jump_wall_check_grace_ticks = 0; \
        air_animation = AIR_ANIMATION_NONE; \
        air_frame_index = 0; \
        air_animation_ticks = 0; \
        ground_dash_active = 0; \
        ground_dash_direction = 1; \
        ground_dash_started_with_direction = 0; \
        dash_animation_state = DASH_ANIMATION_NONE; \
        dash_animation_step = 0; \
        dash_animation_ticks = 0; \
        dash_animation_just_started = 0; \
        ground_dash_dpad_activation_vblank_count = UINT32_MAX; \
        ground_dash_velocity_fp = 0; \
        ground_dash_ticks = 0; \
        air_dash_momentum_direction = 0; \
        normal_x_dash_tap_direction = 0; \
        normal_x_dash_tap_ticks = 0; \
        normal_x_dash_tap_waiting_for_release = 0; \
        normal_x_dash_tap_vblank_count = display_vblank_count; \
        zero_dash_tap_direction = 0; \
        zero_dash_tap_ticks = 0; \
        zero_dash_tap_waiting_for_release = 0; \
        zero_dash_tap_vblank_count = display_vblank_count; \
        animation_ticks = 0; \
        was_moving = 0; \
        idle_frame_index = 0; \
        walk_frame_index = 0; \
        walk_animation_step = 0; \
        walk_animation_ticks = 0; \
        was_walking_state = 0; \
        normal_x_attack_variant = NORMAL_X_ATTACK_VARIANT_NONE; \
        normal_x_attack_animation_step = 0; \
        normal_x_attack_animation_ticks = 0; \
        fourth_animation = FOURTH_ANIMATION_IDLE; \
        fourth_animation_step = 0; \
        fourth_animation_ticks = 0; \
        fourth_dash_looping = 0; \
        fourth_animation_just_started = 1; \
        last_fourth_animation_vblank_count = display_vblank_count; \
        fourth_frame_index = 0; \
        zero_idle_step = 0; \
        zero_idle_ticks = 0; \
        zero_idle_just_started = 0; \
        last_zero_idle_vblank_count = display_vblank_count; \
        zero_animation_id = 0; \
        zero_animation_step = 0; \
        zero_animation_ticks = 0; \
        zero_dash_animation_id = 0; \
        zero_dash_animation_step = 0; \
        zero_dash_animation_ticks = 0; \
        zero_dash_animation_just_started = 0; \
        last_zero_dash_vblank_count = display_vblank_count; \
        zero_was_grounded = 1; \
        normal_x_was_grounded = 1; \
        wall_animation_id = 0; \
        wall_animation_step = 0; \
        wall_animation_ticks = 0; \
        last_wall_animation_vblank_count = display_vblank_count; \
        last_dash_vblank_count = display_vblank_count; \
        last_fourth_charge_vblank_count = display_vblank_count; \
        last_fourth_buster_shoot_vblank_count = display_vblank_count; \
        last_fourth_shoot_input_vblank_count = display_vblank_count; \
        pending_dpad_dash_requested = 0; \
        pending_dpad_dash_direction = 0; \
        pending_zero_dpad_dash_requested = 0; \
        pending_zero_dpad_dash_direction = 0; \
        normal_x_directional_input_state = (directional_input_state_t){0}; \
        normal_x_directional_input_initialized = 0; \
        normal_x_shooting_init(&normal_x_shooting); \
        zero_saber_state_init(&zero_saber_state, display_vblank_count); \
        normal_x_presentation_init(&normal_x_presentation, display_vblank_count); \
        player_health_reset(&player_health); \
        player_damage_reaction_init(&player_damage_reaction); \
        player_death_sequence_init(&player_death_sequence); \
        combat_effects_init(&combat_effects); \
        rejection_feedback_effects_init(&rejection_effects); \
        rejection_feedback_audio_reset_stage_entry(&rejection_audio); \
        render_queue_reset(&player_render_queue); \
        hitstop_init(&hitstop); \
        player_simulation_scheduler_reset_at_batch_boundary( \
            &simulation_scheduler, display_vblank_count); \
        last_simulation_vblank_ticks = display_last_vblank_ticks; \
        death_completion_pending = false; \
        stage_entry_controller_reset(&stage_entry); \
        stage_ready_presentation_reset(&stage_ready); \
        stage_entry_beam_in_reset(&stage_entry_beam, \
            stage_entry_presentation_enabled, \
            selected_character == CHARACTER_ZERO \
                ? STAGE_ENTRY_BEAM_CHARACTER_ZERO : STAGE_ENTRY_BEAM_CHARACTER_X); \
        stage_camera_init(&st00_camera, STAGE_SUBSTAGE); \
        stage_camera_set_player_reference(&st00_camera, \
            retry_spawn_y_fp / PHYSICS_ONE); \
        stage_camera_reconstruct_checkpoint(&st00_camera, \
                                            retry_checkpoint); \
        stage_searchlight_init(&st00_searchlight); \
        stage_searchlight_set_camera(&st00_searchlight, \
            st00_camera.world_x, st00_camera.world_y); \
        stage_palette_animator_reset(&st00_palette_animator); \
        stage_asset_reset_tile_overrides(&st00_stage); \
        stage_objects_init(&st00_objects, retry_checkpoint); \
        RESET_HEALTH_PICKUPS(); \
        stage_enemy_static_pool_reset_runtime(&st00_train_soldiers, \
            st00_camera.world_x, st00_camera.world_y, st00_camera.checkpoint); \
        stage_renderer_reset_tile_effects(ST00_RENDERER_HANDLE); \
        stage_renderer_set_camera(ST00_RENDERER_HANDLE, \
            st00_camera.world_x, st00_camera.world_y); \
        previous_simulation_camera_x = st00_camera.world_x; \
        previous_simulation_camera_y = st00_camera.world_y; \
        current_simulation_camera_x = st00_camera.world_x; \
        current_simulation_camera_y = st00_camera.world_y; \
        simulation_camera_substage = st00_camera.substage; \
        camera_interpolation_valid = false; \
    } while (0)

    while (1) {
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_diag_tick_index = 0;
        stage_ready_diag_simulation_ticks = 0;
        stage_ready_diag_debt_before = 0;
#endif
        rejection_feedback_audio_service(&rejection_audio);
#if STAGE_LOADING_ENABLED && STAGE_RENDERER_FRAME_PROFILING
        uint32_t frame_processing_start_ticks = TICKS_READ();
#endif
#if GAMEPLAY_CLOCK_TRACE
        uint32_t gameplay_clock_frame = gameplay_clock_outer_frame++;
        uint32_t gameplay_clock_vblank = display_vblank_count;
        uint32_t gameplay_clock_elapsed_vblanks =
            gameplay_clock_vblank - gameplay_clock_last_vblank;
        gameplay_clock_last_vblank = gameplay_clock_vblank;
#endif
        // ====================================================================
        // STAGE 3: INPUT, PHYSICS, SHOOTING, AND ARMOR TOGGLES
        // ====================================================================
        joypad_poll();
        joypad_buttons_t buttons = joypad_get_buttons_held(JOYPAD_PORT_1);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
        joypad_buttons_t released = joypad_get_buttons_released(JOYPAD_PORT_1);
        joypad_inputs_t inputs = joypad_get_inputs(JOYPAD_PORT_1);
        uint32_t simulation_vblank_count = display_vblank_count;
        uint32_t simulation_vblank_ticks = display_last_vblank_ticks;
#if STAGE_CORE_OVERRIDE_DIAGNOSTICS
        stage_core_override_diagnostic_set_frame(
            stage_core_override_outer_frame++, simulation_vblank_count);
#endif
        uint32_t simulation_ticks =
            player_simulation_scheduler_update(&simulation_scheduler,
                                               simulation_vblank_count);
        if (death_retry.game_over) {
            if (pressed.start && death_retry_lifecycle_restart(&death_retry)) {
                debugf("death-retry: fresh-start restart character=%u lives=%d\n",
                       (unsigned)selected_character, death_retry.lives);
                RESET_RETRY_RUNTIME();
                continue;
            }
            death_retry_draw_game_over();
            continue;
        }
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_diag_outer_frame++;
        stage_ready_diag_simulation_ticks = simulation_ticks;
        stage_ready_diag_debt_before = simulation_scheduler.tick_debt;
        if (stage_ready_diag_enabled_for_frame() &&
            stage_ready_diag_take_scheduler_line()) {
            debugf("readydiag: scheduler outer=%u owed=%u debt_before=%u "
                   "serial=%u\n",
                   (unsigned)stage_ready_diag_outer_frame,
                   (unsigned)simulation_ticks,
                   (unsigned)stage_ready_diag_debt_before,
                   (unsigned)simulation_scheduler.simulation_tick_serial);
        }
#endif
        player_simulation_scheduler_capture_with_held_b(
            &simulation_scheduler, pressed, released, buttons.b);
        stage_entry_controller_filter_edges(
            &stage_entry, &pressed, &released, NULL, NULL, NULL);
#if HITSTOP_RUNTIME_DIAGNOSTIC
        uint32_t hitstop_diag_frame = hitstop_diag_outer_frame++;
        uint32_t hitstop_diag_debt_before_consume =
            simulation_scheduler.tick_debt;
        bool hitstop_diag_frame_log =
            hitstop_diag_frame < HITSTOP_RUNTIME_DIAGNOSTIC_FRAME_LIMIT;
#endif
#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0 && \
    STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        stage_enemy_framebuffer_diagnostic_freeze_scene(
            &st00_camera, &player_x_fp, &player_y_fp,
            &previous_simulation_camera_x, &previous_simulation_camera_y,
            &current_simulation_camera_x, &current_simulation_camera_y,
            &camera_interpolation_valid);
#endif
#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC && STAGE_LOADING_ENABLED
        if (st00_renderer_ready && pressed.start) {
            stage_renderer_static_isolation_mode_t mode =
                stage_renderer_get_static_isolation_mode(ST00_RENDERER_HANDLE);
            mode = (stage_renderer_static_isolation_mode_t)((mode + 1u) % 3u);
            stage_renderer_set_static_isolation_mode(ST00_RENDERER_HANDLE, mode);
            debugf("stage static isolation: mode=%c\n",
                   (char)('A' + (unsigned)mode));
        }
#endif
#if STAGE_GLASS_BLEND_DIAGNOSTIC && STAGE_LOADING_ENABLED && \
    STAGE_SUBSTAGE == 0
        if (st00_renderer_ready) {
            stage_glass_blend_diagnostic_poll(ST00_RENDERER_HANDLE, pressed);
        }
#endif
        uint32_t b_event_overflow_count =
            player_simulation_scheduler_b_event_overflow_count(
                &simulation_scheduler);
        if (b_event_overflow_count != reported_b_event_overflow_count) {
            debugf("simulation-input: B event queue overflow count=%u\n",
                   (unsigned)b_event_overflow_count);
            reported_b_event_overflow_count = b_event_overflow_count;
        }
        uint32_t shoot_input_vblank_count = display_vblank_count;
        uint32_t fourth_shoot_input_elapsed_vblanks =
            shoot_input_vblank_count - last_fourth_shoot_input_vblank_count;
        last_fourth_shoot_input_vblank_count = shoot_input_vblank_count;
        if (fourth_shoot_input_elapsed_vblanks >=
            (uint32_t)fourth_shoot_cooldown_ticks) {
            fourth_shoot_cooldown_ticks = 0;
        } else {
            fourth_shoot_cooldown_ticks -=
                (int)fourth_shoot_input_elapsed_vblanks;
        }
        int stick_left = inputs.stick_x <
                         DIRECTIONAL_INPUT_STICK_LEFT_THRESHOLD;
        int stick_right = inputs.stick_x >
                          DIRECTIONAL_INPUT_STICK_RIGHT_THRESHOLD;
        int dpad_left_held = buttons.d_left;
        int dpad_right_held = buttons.d_right;
        int zero_dpad_left_held = buttons.d_left;
        int zero_dpad_right_held = buttons.d_right;
        int move_left = stick_left || dpad_left_held;
        int move_right = stick_right || dpad_right_held;
        int moving = move_left || move_right;
        stage_entry_controller_filter_edges(
            &stage_entry, NULL, NULL, &move_left, &move_right, &moving);
#if HITSTOP_RUNTIME_DIAGNOSTIC
        if (hitstop_diag_frame_log) {
            debugf("hsdiag: frame frame=%u owed=%u debt_before_consume=%u "
                   "selected=%u input=(left=%u right=%u moving=%u) "
                   "held=(b=%u) pressed=(a=%u b=%u z=%u) "
                   "released=(a=%u b=%u z=%u) player=(%d,%d) "
                   "hitstop_pending=%u hitstop_countdown=%u "
                   "zero_active=%u zero_weapon_active=%u\n",
                   (unsigned)hitstop_diag_frame,
                   (unsigned)simulation_ticks,
                   (unsigned)hitstop_diag_debt_before_consume,
                   (unsigned)selected_character,
                   move_left ? 1u : 0u, move_right ? 1u : 0u,
                   moving ? 1u : 0u, buttons.b ? 1u : 0u,
                   pressed.a ? 1u : 0u, pressed.b ? 1u : 0u,
                   pressed.z ? 1u : 0u, released.a ? 1u : 0u,
                   released.b ? 1u : 0u, released.z ? 1u : 0u,
                   player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
                   hitstop.pending_request ? 1u : 0u,
                   (unsigned)hitstop.countdown,
                   zero_saber_state.active ? 1u : 0u,
                   zero_saber_state.weapon_active ? 1u : 0u);
        }
#endif
        directional_input_t normal_x_directional_input = { 0 };
        if (selected_character == CHARACTER_NORMAL_X) {
            if (!normal_x_directional_input_initialized) {
                directional_input_reset(&normal_x_directional_input_state,
                                        buttons, inputs.stick_x);
                normal_x_directional_input_initialized = 1;
            }
            normal_x_directional_input = directional_input_update(
                &normal_x_directional_input_state, buttons, pressed, released,
                inputs.stick_x);
        } else {
            directional_input_reset(&normal_x_directional_input_state,
                                    buttons, inputs.stick_x);
            normal_x_directional_input_initialized = 0;
        }

#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
        if (selected_character == CHARACTER_NORMAL_X) {
            int dpad_held_direction = dpad_left_held && !dpad_right_held
                ? -1 : dpad_right_held && !dpad_left_held ? 1 : 0;
            int dpad_pressed_direction = pressed.d_left && !pressed.d_right
                ? -1 : pressed.d_right && !pressed.d_left ? 1 : 0;
            int dpad_released_direction = released.d_left && !released.d_right
                ? -1 : released.d_right && !released.d_left ? 1 : 0;
            if (dpad_held_direction != normal_x_dash_diag_last_held_direction ||
                dpad_pressed_direction != 0 || dpad_released_direction != 0) {
                debugf("dash-diag: input vblank=%u held=(%d,%d) pressed=(%d,%d) "
                       "released=(%d,%d) direction=(held=%d pressed=%d "
                       "released=%d)\n",
                       (unsigned)display_vblank_count,
                       dpad_left_held, dpad_right_held,
                       pressed.d_left, pressed.d_right,
                       released.d_left, released.d_right,
                       dpad_held_direction, dpad_pressed_direction,
                       dpad_released_direction);
            }
            normal_x_dash_diag_last_held_direction = dpad_held_direction;
        }
#endif

        if (normal_x_dash_tap_ticks > 0) {
            uint32_t dash_tap_elapsed =
                display_vblank_count - normal_x_dash_tap_vblank_count;
            if (dash_tap_elapsed >=
                (uint32_t)NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS) {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                if (selected_character == CHARACTER_NORMAL_X) {
                    debugf("dash-diag: tap-expired vblank=%u direction=%d "
                           "remaining=%d waiting=%d\n",
                           (unsigned)display_vblank_count,
                           normal_x_dash_tap_direction,
                           normal_x_dash_tap_ticks,
                           normal_x_dash_tap_waiting_for_release);
                }
#endif
                normal_x_dash_tap_direction = 0;
                normal_x_dash_tap_ticks = 0;
                normal_x_dash_tap_waiting_for_release = 0;
            } else {
                normal_x_dash_tap_ticks =
                    NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS -
                    (int)dash_tap_elapsed;
            }
        }

        int dpad_dash_requested = 0;
        int dpad_dash_direction = 0;
        if (selected_character == CHARACTER_NORMAL_X) {
            /* Consume one normalized directional press. The normalizer has
             * already merged D-pad and analog sources and rejected conflicts. */
            int dpad_press_direction = directional_input_pressed_direction(
                &normal_x_directional_input);

            if (normal_x_dash_tap_waiting_for_release) {
                int tracked_direction_released =
                    normal_x_dash_tap_direction < 0
                        ? normal_x_directional_input.left_released
                        : normal_x_directional_input.right_released;
                if (tracked_direction_released) {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    debugf("dash-diag: release-edge-clears-wait vblank=%u "
                           "direction=%d remaining=%d waiting=1->0\n",
                           (unsigned)display_vblank_count,
                           normal_x_dash_tap_direction,
                           normal_x_dash_tap_ticks);
#endif
                    normal_x_dash_tap_waiting_for_release = 0;
                }
            }

            if (dpad_press_direction != 0) {
                if (normal_x_dash_tap_direction == dpad_press_direction &&
                    normal_x_dash_tap_ticks > 0 &&
                    !normal_x_dash_tap_waiting_for_release) {
                    dpad_dash_requested = 1;
                    dpad_dash_direction = dpad_press_direction;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    debugf("dash-diag: second-tap vblank=%u direction=%d "
                           "remaining=%d waiting=%d request=1\n",
                           (unsigned)display_vblank_count,
                           dpad_press_direction,
                           normal_x_dash_tap_ticks,
                           normal_x_dash_tap_waiting_for_release);
#endif
                    normal_x_dash_tap_direction = 0;
                    normal_x_dash_tap_ticks = 0;
                } else {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    if (normal_x_dash_tap_direction == dpad_press_direction &&
                        normal_x_dash_tap_ticks > 0) {
                        debugf("dash-diag: second-tap-rejected vblank=%u "
                               "direction=%d remaining=%d waiting=%d\n",
                               (unsigned)display_vblank_count,
                               dpad_press_direction,
                               normal_x_dash_tap_ticks,
                               normal_x_dash_tap_waiting_for_release);
                    }
#endif
                    normal_x_dash_tap_direction = dpad_press_direction;
                    normal_x_dash_tap_ticks =
                        NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS;
                    normal_x_dash_tap_vblank_count = display_vblank_count;
                    normal_x_dash_tap_waiting_for_release = 1;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    debugf("dash-diag: first-tap vblank=%u direction=%d "
                           "remaining=%d waiting=%d\n",
                           (unsigned)display_vblank_count,
                           normal_x_dash_tap_direction,
                           normal_x_dash_tap_ticks,
                           normal_x_dash_tap_waiting_for_release);
#endif
                }
            }

        } else {
            normal_x_dash_tap_direction = 0;
            normal_x_dash_tap_ticks = 0;
            normal_x_dash_tap_waiting_for_release = 0;
        }

        if (zero_dash_tap_ticks > 0) {
            uint32_t dash_tap_elapsed =
                display_vblank_count - zero_dash_tap_vblank_count;
            if (dash_tap_elapsed >=
                (uint32_t)NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS) {
                zero_dash_tap_direction = 0;
                zero_dash_tap_ticks = 0;
                zero_dash_tap_waiting_for_release = 0;
            } else {
                zero_dash_tap_ticks =
                    NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS -
                    (int)dash_tap_elapsed;
            }
        }

        int zero_dpad_dash_requested = 0;
        int zero_dpad_dash_direction = 0;
        if (selected_character == CHARACTER_ZERO) {
            int dpad_press_direction = 0;
            if (pressed.d_left && !pressed.d_right) {
                dpad_press_direction = -1;
            } else if (pressed.d_right && !pressed.d_left) {
                dpad_press_direction = 1;
            }

            if (dpad_press_direction != 0) {
                if (zero_dash_tap_direction == dpad_press_direction &&
                    zero_dash_tap_ticks > 0 &&
                    !zero_dash_tap_waiting_for_release) {
                    zero_dpad_dash_requested = 1;
                    zero_dpad_dash_direction = dpad_press_direction;
                    zero_dash_tap_direction = 0;
                    zero_dash_tap_ticks = 0;
                } else {
                    zero_dash_tap_direction = dpad_press_direction;
                    zero_dash_tap_ticks =
                        NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS;
                    zero_dash_tap_vblank_count = display_vblank_count;
                    zero_dash_tap_waiting_for_release = 1;
                }
            }

            if (zero_dash_tap_waiting_for_release) {
                int tracked_direction_held =
                    zero_dash_tap_direction < 0
                        ? zero_dpad_left_held : zero_dpad_right_held;
                if (!tracked_direction_held) {
                    zero_dash_tap_waiting_for_release = 0;
                }
            }
        } else {
            zero_dash_tap_direction = 0;
            zero_dash_tap_ticks = 0;
            zero_dash_tap_waiting_for_release = 0;
        }

        if (dpad_dash_requested) {
            pending_dpad_dash_requested = 1;
            pending_dpad_dash_direction = dpad_dash_direction;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            debugf("dash-diag: pending-set vblank=%u direction=%d\n",
                   (unsigned)display_vblank_count, pending_dpad_dash_direction);
#endif
        }
        if (zero_dpad_dash_requested) {
            pending_zero_dpad_dash_requested = 1;
            pending_zero_dpad_dash_direction = zero_dpad_dash_direction;
        }

        // Preserve the original C-Left Normal X <-> Zero toggle. C-Right is
        // an additive path for exercising Fourth Armor without changing that
        // existing selection behavior: Normal X -> Fourth -> Zero.
#if MMX4_LIVE_CHARACTER_SWITCHING
        int character_selection_changed = 0;
        if (pressed.c_left) {
            if (selected_character == CHARACTER_NORMAL_X) {
                selected_character = CHARACTER_ZERO;
            } else {
                selected_character = CHARACTER_NORMAL_X;
            }
            character_selection_changed = 1;
        } else if (pressed.c_right) {
            if (selected_character == CHARACTER_NORMAL_X) {
                selected_character = CHARACTER_FOURTH_ARMOR;
            } else if (selected_character == CHARACTER_FOURTH_ARMOR) {
                selected_character = CHARACTER_ZERO;
            } else {
                selected_character = CHARACTER_FOURTH_ARMOR;
            }
            character_selection_changed = 1;
        }

        if (character_selection_changed) {
            player_health_init(
                &player_health,
                player_health_character_for_selection(selected_character));
            player_damage_reaction_init(&player_damage_reaction);
            player_death_sequence_init(&player_death_sequence);
            if (selected_character != CHARACTER_NORMAL_X && normal_x_wall_atlas) {
                sprite_free(normal_x_wall_atlas);
                normal_x_wall_atlas = NULL;
            }
            if (selected_character != CHARACTER_FOURTH_ARMOR &&
                fourth_armor_wall_atlas) {
                sprite_free(fourth_armor_wall_atlas);
                fourth_armor_wall_atlas = NULL;
            }
            if (selected_character != CHARACTER_ZERO) {
                for (size_t i = 0; i < sizeof(zero_wall_frame_ids) /
                                    sizeof(zero_wall_frame_ids[0]); i++) {
                    int frame_id = zero_wall_frame_ids[i];
                    if (zero_wall_frame_sprites[frame_id]) {
                        sprite_free(zero_wall_frame_sprites[frame_id]);
                        zero_wall_frame_sprites[frame_id] = NULL;
                    }
                }
            }
            /* Character switching is a debug presentation toggle; do not
             * carry a wall-specific state or animation across character
             * architectures.  Position and ordinary physics remain shared. */
            wall_state = WALL_STATE_NONE;
            wall_side = 0;
            wall_timer = 0;
            wall_animation_id = 0;
            wall_animation_step = 0;
            wall_animation_ticks = 0;
            if (selected_character == CHARACTER_ZERO) {
                normal_x_low_idle_cursor.active = false;
                zero_low_idle_cursor.active = false;
                zero_idle_step = 0;
                zero_idle_ticks = 0;
                zero_idle_just_started = 1;
                last_zero_idle_vblank_count = display_vblank_count;
                zero_animation_id = 0;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
                zero_was_grounded = grounded;
            } else if (selected_character == CHARACTER_NORMAL_X) {
                normal_x_low_idle_cursor.active = false;
                zero_low_idle_cursor.active = false;
                idle_frame_index = 0;
                walk_frame_index = 0;
                walk_animation_step = 0;
                walk_animation_ticks = 0;
                animation_ticks = 0;
                was_moving = 0;
                was_walking_state = 0;
                normal_x_was_grounded = grounded;
                last_walk_vblank_count = display_vblank_count;
            } else {
                normal_x_low_idle_cursor.active = false;
                zero_low_idle_cursor.active = false;
                fourth_animation = FOURTH_ANIMATION_IDLE;
                fourth_animation_step = 0;
                fourth_animation_ticks = 0;
                fourth_dash_looping = 0;
                fourth_animation_just_started = 1;
                fourth_frame_index = fourth_idle_frames[0];
                last_fourth_animation_vblank_count = display_vblank_count;
                fourth_charging_buster = 0;
                fourth_charge_ticks = 0;
                last_fourth_charge_vblank_count = display_vblank_count;
                fourth_shoot_release_pending = 0;
                fourth_pending_shot_charge_ticks = 0;
                fourth_buster_shoot_active = 0;
                fourth_buster_shoot_animation = 0;
                fourth_buster_shoot_step = 0;
                fourth_buster_shoot_ticks = 0;
                fourth_buster_shoot_pose_ticks = 0;
                fourth_buster_shoot_pose_limit = SHOOT_ATTACK_POSE_TICKS;
                last_fourth_buster_shoot_vblank_count = display_vblank_count;
                fourth_shoot_cooldown_ticks = 0;
                last_fourth_shoot_input_vblank_count = display_vblank_count;
                armor_flags = (FourthArmorFlags){ 0, 0, 0, 0 };
            }
        }
#endif

        if (selected_character == CHARACTER_NORMAL_X && !normal_x_wall_atlas) {
            normal_x_wall_atlas = sprite_load(
                "rom:/X/Normal X/wall_authentic/x_wall_atlas.sprite");
            if (!normal_x_wall_atlas || normal_x_wall_atlas->width != 640 ||
                normal_x_wall_atlas->height != 160) {
                sprite_free_and_clear(&normal_x_wall_atlas);
            }
        }
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            !fourth_armor_wall_atlas) {
            fourth_armor_wall_atlas = sprite_load(
                "rom:/X/Fourth Armor/wall/x_wall_atlas.sprite");
            if (!fourth_armor_wall_atlas ||
                fourth_armor_wall_atlas->width != 640 ||
                fourth_armor_wall_atlas->height != 160) {
                sprite_free_and_clear(&fourth_armor_wall_atlas);
            }
        }
        if (selected_character == CHARACTER_ZERO) {
            for (size_t i = 0; i < sizeof(zero_wall_frame_ids) /
                                sizeof(zero_wall_frame_ids[0]); i++) {
                int frame_id = zero_wall_frame_ids[i];
                if (zero_wall_frame_sprites[frame_id]) {
                    continue;
                }
                char path[80];
                snprintf(path, sizeof(path),
                         "rom:/Zero/wall/resource_0/frame_%03d.sprite",
                         frame_id);
                zero_wall_frame_sprites[frame_id] = sprite_load(path);
                const WallSpriteFrameDef *metadata = NULL;
                for (int animation = 0; animation < 3 && !metadata; animation++) {
                    for (int step = 0;
                         step < zero_wall_animation_frame_counts[animation];
                         step++) {
                        const WallSpriteFrameDef *candidate =
                            &zero_wall_animation_frames[animation][step];
                        if (candidate->frame_id == frame_id) {
                            metadata = candidate;
                            break;
                        }
                    }
                }
                if (!metadata || !zero_wall_frame_sprites[frame_id] ||
                    zero_wall_frame_sprites[frame_id]->width != metadata->width ||
                    zero_wall_frame_sprites[frame_id]->height != metadata->height) {
                    sprite_free_and_clear(&zero_wall_frame_sprites[frame_id]);
                }
            }
        }

        if (move_left) {
            facing_left = 1;
        }
        if (move_right) {
            facing_left = 0;
        }

        // Optional modular-armor controls. D-pad buttons toggle one component
        // at a time and remain independent from character/animation state.
        // The complete Fourth Armor atlas and complete shooting sprites do not
        // expose separable component pixels, so these controls affect only
        // the split-overlay path below.
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            if (pressed.d_up) {
                armor_flags.head = !armor_flags.head;
            }
            if (pressed.d_down) {
                armor_flags.body = !armor_flags.body;
            }
            if (pressed.d_left) {
                armor_flags.arm = !armor_flags.arm;
            }
            if (pressed.d_right) {
                armor_flags.leg = !armor_flags.leg;
            }
        }

        /* Fourth Armor retains its independent legacy B path. Normal X uses
         * only the scheduler-owned B FIFO below. */
        int shoot_held = buttons.b &&
            !stage_entry_controller_gameplay_locked(&stage_entry);
        uint32_t charge_vblank_count = display_vblank_count;

        if (selected_character == CHARACTER_FOURTH_ARMOR && shoot_held) {
            if (!fourth_charging_buster) {
                fourth_charging_buster = 1;
                fourth_charge_ticks = 0;
                last_fourth_charge_vblank_count = charge_vblank_count;
            } else {
                uint32_t elapsed_vblanks =
                    charge_vblank_count - last_fourth_charge_vblank_count;
                last_fourth_charge_vblank_count = charge_vblank_count;
                fourth_charge_ticks += (int)elapsed_vblanks;
                if (fourth_charge_ticks > BUSTER_CHARGE_FULL_TICKS) {
                    fourth_charge_ticks = BUSTER_CHARGE_FULL_TICKS;
                }
            }
        } else if (selected_character == CHARACTER_FOURTH_ARMOR &&
                   fourth_charging_buster) {
            uint32_t elapsed_vblanks =
                charge_vblank_count - last_fourth_charge_vblank_count;
            fourth_charge_ticks += (int)elapsed_vblanks;
            if (fourth_charge_ticks > BUSTER_CHARGE_FULL_TICKS) {
                fourth_charge_ticks = BUSTER_CHARGE_FULL_TICKS;
            }
            last_fourth_charge_vblank_count = charge_vblank_count;
            fourth_shoot_release_pending = 1;
            fourth_pending_shot_charge_ticks = fourth_charge_ticks;
            fourth_charge_ticks = 0;
            fourth_charging_buster = 0;
        } else if (selected_character != CHARACTER_FOURTH_ARMOR) {
            fourth_charge_ticks = 0;
            fourth_charging_buster = 0;
            fourth_shoot_release_pending = 0;
        }

#if GAMEPLAY_CLOCK_TRACE
        gameplay_clock_trace_frame(gameplay_clock_frame,
                                   simulation_vblank_count,
                                   gameplay_clock_elapsed_vblanks,
                                   simulation_ticks);
        gameplay_clock_trace_set_context(gameplay_clock_frame,
                                         simulation_vblank_count,
                                         simulation_ticks);
#endif
#if STAGE_LOADING_ENABLED
        if (st00_camera.substage == 0 &&
            st00_collision_ready &&
            stage_objects_take_background_relocation(&st00_objects)) {
            /* Consume the PS1 subtype-0 completion event before the next
             * player simulation tick updates the camera. */
            stage_camera_release_after_core(&st00_camera);
        }
#endif

        int frame_start_player_x_fp = player_x_fp;
        int batch_horizontal_position_changed = 0;
        int batch_dash_stepped = 0;
        stage_collision_bounds_t collision_bounds;
#if STAGE_LOADING_ENABLED && STAGE_CAMERA_RUNTIME_DIAGNOSTICS
        camera_diagnostic_frame_event = 0;
#endif
        stage_collision_bounds_for_character(selected_character,
                                              &collision_bounds);
#if STAGE_READY_PRESENTATION_ENABLED
        stage_entry_ground_probe_context_t beam_ground_probe = {
            .stage = st00_collision_ready ? &st00_stage : NULL,
            .player_left = player_x_fp / PHYSICS_ONE,
            .player_width = player_width,
            .player_height = player_height,
            .bounds = &collision_bounds,
            .last_probe_hit = false,
            .last_surface_top_fp = ground_y_fp,
        };
#endif
        for (uint32_t simulation_tick = 0;
             simulation_tick < simulation_ticks; simulation_tick++) {
#if STAGE_READY_RUNTIME_DIAGNOSTIC
            stage_ready_diag_tick_index = simulation_tick;
#endif
#if STAGE_READY_PRESENTATION_ENABLED
            bool ready_text_was_visible =
                stage_ready_presentation_text_visible(&stage_ready, 0);
            stage_ready_presentation_fixed_tick(&stage_ready, &stage_entry);
            if (!ready_text_was_visible &&
                stage_ready_presentation_text_visible(&stage_ready, 0)) {
                rejection_feedback_audio_play_ready(&rejection_audio);
            }
            if (stage_entry_controller_phase(&stage_entry) ==
                    STAGE_ENTRY_READY_COMPLETE) {
                stage_entry_beam_in_start(
                    &stage_entry_beam, &stage_entry, &player_y_fp,
                    ground_y_fp);
                if (stage_entry_beam_in_active(&stage_entry_beam)) {
                    rejection_feedback_audio_play_beam(
                        &rejection_audio, stage_entry_beam.character);
                    grounded = 0;
                    vertical_velocity_fp = 0;
                }
            }
#endif
#if STAGE_LOADING_ENABLED
            /* D_8011B430 is advanced by the fixed gameplay clock. Newly
             * spawned feedback is created later in this tick and therefore
             * retains its first one-tick frame until the next tick. */
            rejection_feedback_effects_update(&rejection_effects);
#endif
#if HITSTOP_RUNTIME_DIAGNOSTIC
            uint8_t hitstop_diag_pending_before =
                hitstop.pending_request ? 1u : 0u;
            uint8_t hitstop_diag_countdown_before = hitstop.countdown;
#endif
            bool hitstop_frozen = hitstop_begin_tick(&hitstop);
            bool stage_entry_locked =
                stage_entry_controller_begin_tick(&stage_entry);
            bool health_refill_frozen = false;
#if HEALTH_PICKUPS_ENABLED
            if (!hitstop_frozen && !stage_entry_locked &&
                health_pickup_pool_refill_active(&st00_health_pickups)) {
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
                uint8_t health_before_refill =
                    player_health_current(&player_health);
#endif
                if (health_pickup_pool_refill_tick(
                        &st00_health_pickups, &player_health)) {
#if HEALTH_PICKUP_RUNTIME_DIAGNOSTICS
                    debugf("health-pickup-diag: healing event hp=%u->%u "
                           "max=%u refill_active=%u\n",
                           (unsigned)health_before_refill,
                           (unsigned)player_health_current(&player_health),
                           (unsigned)player_health_max(&player_health),
                           health_pickup_pool_refill_active(
                               &st00_health_pickups) ? 1u : 0u);
#endif
#if HEALTH_PICKUP_REFILL_SOUND_ENABLED
                    rejection_feedback_audio_play_health_pickup(
                        &rejection_audio);
#endif
                }
                health_refill_frozen = true;
            }
#endif
#if STAGE_READY_PRESENTATION_ENABLED
            if (stage_entry_locked) {
                stage_entry_beam_in_fixed_tick(
                    &stage_entry_beam, &stage_entry, &player_y_fp,
                    ground_y_fp, stage_entry_ground_probe,
                    &beam_ground_probe);
                if (stage_entry_controller_phase(&stage_entry) ==
                    STAGE_ENTRY_ACTIVE) {
                    grounded = 1;
                    vertical_velocity_fp = 0;
                }
            }
#endif
#if STAGE_READY_RUNTIME_DIAGNOSTIC
            stage_ready_diag_note_transition(&stage_entry, &stage_ready,
                                             &stage_entry_beam);
            stage_ready_diag_log_entry_state(
                "post_entry_services", &stage_entry, &stage_ready,
                &stage_entry_beam, player_x_fp, player_y_fp,
                vertical_velocity_fp, &beam_ground_probe);
#endif
#if HITSTOP_RUNTIME_DIAGNOSTIC
            bool hitstop_diag_tick_log =
                hitstop_diag_tick_logs < HITSTOP_RUNTIME_DIAGNOSTIC_TICK_LIMIT;
            if (hitstop_diag_tick_log) {
                hitstop_diag_tick_logs++;
                debugf("hsdiag: tick-gate frame=%u tick=%u/%u owed=%u "
                       "gate=%s pending=%u->%u countdown=%u->%u "
                       "scheduler_debt=%u player=(%d,%d) "
                       "input=(left=%u right=%u moving=%u) "
                       "zero_active=%u zero_weapon_active=%u\n",
                       (unsigned)hitstop_diag_frame,
                       (unsigned)simulation_tick,
                       (unsigned)simulation_ticks,
                       (unsigned)simulation_ticks,
                       hitstop_frozen ? "frozen" : "gameplay",
                       (unsigned)hitstop_diag_pending_before,
                       hitstop.pending_request ? 1u : 0u,
                       (unsigned)hitstop_diag_countdown_before,
                       (unsigned)hitstop.countdown,
                       (unsigned)simulation_scheduler.tick_debt,
                       player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
                       move_left ? 1u : 0u, move_right ? 1u : 0u,
                       moving ? 1u : 0u,
                       zero_saber_state.active ? 1u : 0u,
                       zero_saber_state.weapon_active ? 1u : 0u);
            }
#endif
            if (!hitstop_frozen && !stage_entry_locked &&
                !health_refill_frozen) {
#if HITSTOP_RUNTIME_DIAGNOSTIC
                if (hitstop_diag_tick_log) {
                    debugf("hsdiag: gameplay-enter frame=%u tick=%u/%u "
                           "player=(%d,%d) selected=%u\n",
                           (unsigned)hitstop_diag_frame,
                           (unsigned)simulation_tick,
                           (unsigned)simulation_ticks,
                           player_x_fp / PHYSICS_ONE,
                           player_y_fp / PHYSICS_ONE,
                           (unsigned)selected_character);
                }
#endif
                /* Input is still sampled and scheduler debt is still consumed
                 * below.  No transient edge is replayed because the scheduler
                 * assigns it to this owed tick and consume() retires it. */
                player_health_simulation_tick(&player_health);
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
            g6_damage_log_runtime_state(
                selected_character, &player_health,
                &player_damage_reaction, &player_death_sequence);
            static bool death_contact_block_logged;
            if (!player_death_sequence_is_active(&player_death_sequence)) {
                death_contact_block_logged = false;
            }
#endif
            if (player_death_sequence_is_active(&player_death_sequence)) {
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
                if (!death_contact_block_logged) {
                    debugf("g6-damage-contact: character=%u intersection=0 "
                           "reason=death_active damage_submission_skipped=1\n",
                           (unsigned)player_health_character(&player_health));
                    death_contact_block_logged = true;
                }
#endif
                /* PS1 gameplay_locked gives the death state priority over
                 * movement, attacks, contact scans and stage-object updates.
                 * The bounded orb pool remains simulation-owned here. */
                player_death_sequence_tick(&player_death_sequence);
                if (player_death_sequence_take_completed(
                        &player_death_sequence)) {
                    death_completion_pending = true;
                }
                continue;
            }
#if STAGE_LOADING_ENABLED
            /* Stage-object clocks are independent of player entry locking but
             * remain frozen by combat hitstop, preserving Phase 5 ownership. */
            if (!hitstop_frozen && st00_collision_ready) {
                stage_objects_simulation_tick(&st00_objects);
            }
#endif
#if STAGE_LOADING_ENABLED
            int16_t camera_before_tick_x = st00_camera.world_x;
            int16_t camera_before_tick_y = st00_camera.world_y;
            uint8_t camera_before_tick_substage = st00_camera.substage;
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
            int16_t camera_before_tick_min_x = st00_camera.min_x;
            int16_t camera_before_tick_max_x = st00_camera.max_x;
            int16_t camera_before_tick_min_y = st00_camera.active_min_y;
            int16_t camera_before_tick_max_y = st00_camera.active_max_y;
            int camera_diagnostic_player_before_x =
                player_x_fp / PHYSICS_ONE;
            int camera_diagnostic_player_before_y =
                stage_camera_player_origin_y(
                    &st00_camera, player_y_fp / PHYSICS_ONE);
            int camera_diagnostic_deadband_delta =
                camera_diagnostic_player_before_y - camera_before_tick_y;
            int camera_diagnostic_deadband =
                camera_diagnostic_deadband_delta <
                    STAGE_CAMERA_VERTICAL_DEADBAND_TOP ? -1 :
                camera_diagnostic_deadband_delta >
                    STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM ? 1 : 0;
            int camera_diagnostic_deadband_crossed =
                camera_diagnostic_last_deadband != 99 &&
                camera_diagnostic_last_deadband != camera_diagnostic_deadband;
#endif
#endif
            joypad_buttons_t simulation_pressed =
                player_simulation_scheduler_pressed_for_tick(
                    &simulation_scheduler, simulation_tick);
            joypad_buttons_t simulation_released =
                player_simulation_scheduler_released_for_tick(
                    &simulation_scheduler, simulation_tick);
            stage_entry_controller_filter_edges(
                &stage_entry, &simulation_pressed, &simulation_released,
                NULL, NULL, NULL);
            player_simulation_input_t simulation_input = {
                .selected_character = selected_character,
                .facing_left = facing_left,
                .zero_saber_active = zero_saber_state.active,
                .zero_saber_airborne = zero_saber_state.airborne,
                .move_left = move_left,
                .move_right = move_right,
                .moving = moving,
                .dpad_dash_requested = simulation_tick == 0
                    ? pending_dpad_dash_requested : 0,
                .dpad_dash_direction = pending_dpad_dash_direction,
                .zero_dpad_dash_requested = simulation_tick == 0
                    ? pending_zero_dpad_dash_requested : 0,
                .zero_dpad_dash_direction = pending_zero_dpad_dash_direction,
                .held = buttons,
                .pressed = simulation_pressed,
                .released = simulation_released,
                .vblank_count = simulation_vblank_count,
#if STAGE_LOADING_ENABLED
                .camera = &st00_camera,
                .stage = &st00_stage,
                .collision_bounds = &collision_bounds,
                .collision_ready = st00_collision_ready,
#else
                .camera = NULL,
                .stage = NULL,
                .collision_bounds = NULL,
                .collision_ready = 0,
#endif
            };
            int zero_saber_pressed_b = simulation_input.pressed.b;
            if (selected_character == CHARACTER_ZERO &&
                !player_damage_reaction.active && zero_saber_state.active && grounded &&
                (simulation_input.pressed.a || simulation_input.pressed.z)) {
                zero_saber_cancel_grounded(&zero_saber_state);
                zero_animation_id = 0;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
                last_zero_idle_vblank_count = display_vblank_count;
            }
            if (selected_character == CHARACTER_ZERO && grounded &&
                !player_damage_reaction.active &&
                zero_saber_pressed_b && !ground_dash_active &&
                !simulation_input.pressed.a && !simulation_input.pressed.z &&
                !zero_saber_state.active) {
                zero_saber_begin_grounded(
                    &zero_saber_state, simulation_vblank_count);
            }
            simulation_input.zero_saber_active = zero_saber_state.active;
            simulation_input.zero_saber_airborne = zero_saber_state.airborne;
            /* PS1 player_dash_move checks ordinary Zero saber input before
             * player_dash_should_end.  Consume that edge here, before the
             * simulation tick can terminate the dash, and leave the grounded
             * saber on its normal movement-lock path. */
            if (selected_character == CHARACTER_ZERO && grounded &&
                !player_damage_reaction.active &&
                (ground_dash_active ||
                 dash_animation_state != DASH_ANIMATION_NONE) &&
                !zero_saber_state.active &&
                zero_saber_pressed_b && !simulation_input.pressed.a &&
                !simulation_input.pressed.z) {
                zero_saber_begin_grounded(
                    &zero_saber_state, simulation_vblank_count);
                zero_dash_saber_cancel_ground_dash(
                    &zero_dash_saber_state, display_vblank_count);
                simulation_input.zero_saber_active = 1;
                simulation_input.zero_saber_airborne = 0;
            }
            /* player_jump/player_fall test Zero's slash edge before ordinary
             * air movement.  Airborne saber keeps steering and gravity, so it
             * is deliberately distinct from the grounded movement lock. */
            if (selected_character == CHARACTER_ZERO && !grounded &&
                !player_damage_reaction.active &&
                wall_state == WALL_STATE_NONE &&
                air_animation != AIR_ANIMATION_NONE && !zero_saber_state.active &&
                zero_saber_pressed_b) {
                zero_saber_begin_airborne(
                    &zero_saber_state, simulation_vblank_count);
                simulation_input.zero_saber_active = 1;
                simulation_input.zero_saber_airborne = 1;
            }
            bool normal_x_recovered_this_tick = false;
            if (player_damage_reaction.active &&
                player_damage_reaction.character_id ==
                    PLAYER_HEALTH_CHARACTER_NORMAL_X) {
                /* PS1 player_hurt() advances animation before the reaction
                 * movement and decrements the source immunity timer before
                 * testing the recovery threshold. */
                player_damage_reaction_normal_x_pre_tick(
                    &player_damage_reaction);
            }
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            int diagnostic_dash_active_before = ground_dash_active;
            if (selected_character == CHARACTER_NORMAL_X &&
                simulation_input.dpad_dash_requested) {
                int diagnostic_dash_eligible =
                    wall_state == WALL_STATE_NONE && grounded &&
                    !ground_dash_active;
                debugf("dash-diag: sim-request vblank=%u tick=%u/%u "
                       "direction=%d eligible=%d grounded=%d wall=%d "
                       "dash_active=%d zero_lock=0\n",
                       (unsigned)simulation_vblank_count,
                       (unsigned)simulation_tick,
                       (unsigned)simulation_ticks,
                       simulation_input.dpad_dash_direction,
                       diagnostic_dash_eligible, grounded, wall_state,
                       ground_dash_active);
            }
#endif
            int zero_ground_dash_active_before_tick = ground_dash_active;
            int zero_grounded_before_tick = grounded;
            player_simulation_tick_result_t tick_result =
                player_damage_reaction.active
                    ? player_damage_simulation_tick(
                        &simulation_state, &simulation_config, &simulation_input,
                        &player_damage_reaction.x_velocity_fp,
                        player_damage_reaction.x_acceleration_fp,
                        &player_damage_reaction.y_velocity_fp,
                        player_damage_reaction.gravity_fp)
                    : player_simulation_tick(&simulation_state,
                                             &simulation_config,
                                             &simulation_input);
            if (player_damage_reaction.active &&
                player_damage_reaction.character_id ==
                    PLAYER_HEALTH_CHARACTER_NORMAL_X) {
                if (player_damage_reaction_normal_x_recover(
                        &player_damage_reaction, grounded)) {
                    player_damage_reaction_enter_land_or_fall(
                        grounded, &vertical_velocity_fp, &air_animation,
                        &air_frame_index, &air_animation_ticks, &wall_state,
                        &wall_side, &wall_timer);
                    normal_x_recovered_this_tick = true;
                }
            } else if (player_damage_reaction.active) {
                /* Preserve the pre-Phase-5 Zero timeline. */
                player_damage_reaction_animation_tick(&player_damage_reaction);
                if (player_damage_reaction.elapsed_ticks >=
                    PLAYER_DAMAGE_REACTION_RECOVERY_TICKS) {
                    player_damage_reaction_complete(&player_damage_reaction);
                }
            }
            if (player_damage_reaction.character_id ==
                    PLAYER_HEALTH_CHARACTER_NORMAL_X &&
                player_damage_reaction.phase ==
                    PLAYER_DAMAGE_REACTION_PHASE_RECOVERED) {
                player_damage_reaction_normal_x_flash_tick(
                    &player_damage_reaction);
            }
            /* player_enter_jump leaves the ground-dash state and selects the
             * airborne animation in the same authoritative transition.  Zero
             * keeps a separate presentation cursor for 0x10/0x11, so retire
             * that cursor here when this tick transfers an active ground dash
             * into airborne movement.  Do not touch air momentum or any
             * simulation-owned dash fields.  The before/after ownership check
             * makes this a one-tick transition even during catch-up. */
            if (selected_character == CHARACTER_ZERO &&
                zero_grounded_before_tick &&
                zero_ground_dash_active_before_tick && !grounded &&
                zero_dash_animation_id != 0) {
                zero_dash_animation_id = 0;
                zero_dash_animation_step = 0;
                zero_dash_animation_ticks = 0;
                zero_dash_animation_just_started = 0;
                last_zero_dash_vblank_count = display_vblank_count;
            }
            if (selected_character == CHARACTER_ZERO && zero_saber_state.active &&
                zero_saber_state.airborne && tick_result.landed) {
                /* Preserve the PS1 fall-slash duration while changing the
                 * player frame table, then spawn the distinct landing saber
                 * effect (weapon 0x1C). */
                zero_saber_begin_landing(&zero_saber_state);
            }
#if STAGE_LOADING_ENABLED
            if (st00_collision_ready && selected_character == CHARACTER_ZERO &&
                zero_saber_weapon_is_active(&zero_saber_state)) {
                int weapon_animation_index =
                    zero_saber_attack_weapon_animation_index(&zero_saber_state);
                int weapon_step = zero_saber_attack_weapon_step(&zero_saber_state);
                uint32_t slash_instance =
                    zero_saber_attack_slash_instance(&zero_saber_state);
                int zero_combat_origin_x;
                int zero_combat_origin_y;
                combat_attack_t enemy_attack;
                player_health_combat_origin_offset(
                    PLAYER_HEALTH_CHARACTER_ZERO,
                    &zero_combat_origin_x, &zero_combat_origin_y);
                zero_combat_origin_x += player_x_fp / PHYSICS_ONE;
                zero_combat_origin_y += player_y_fp / PHYSICS_ONE;
                bool have_saber_attack = stage_zero_saber_build_combat_attack(
                    zero_combat_origin_x, zero_combat_origin_y,
                    facing_left != 0, weapon_animation_index, weapon_step,
                    slash_instance, &enemy_attack);
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
                stage_zero_saber_attack_t saber_diagnostic_attack;
                if (have_saber_attack && stage_zero_saber_attack_for_step(
                        weapon_animation_index, weapon_step, slash_instance,
                        &saber_diagnostic_attack)) {
                    zero_saber_runtime_diagnostic_begin(
                        display_vblank_count, simulation_tick,
                        simulation_vblank_count, &zero_saber_state,
                        zero_combat_origin_x, zero_combat_origin_y,
                        facing_left != 0, saber_diagnostic_attack.event,
                        &enemy_attack);
                }
#endif
                combat_contact_outcome_t core_contact =
                    stage_objects_apply_zero_saber_attack_outcome(
                    &st00_objects, &st00_stage,
                    zero_combat_origin_x, zero_combat_origin_y,
                    facing_left != 0, weapon_animation_index, weapon_step,
                    slash_instance);
                if (core_contact.hitstop_requested) {
#if HITSTOP_RUNTIME_DIAGNOSTIC
                    if (hitstop_diag_event_logs <
                        HITSTOP_RUNTIME_DIAGNOSTIC_EVENT_LIMIT) {
                        hitstop_diag_event_logs++;
                        debugf("hsdiag: request frame=%u tick=%u/%u "
                               "source=core weapon=0x%02X result=%u kind=%d "
                               "position=(%d,%d) pending_before=%u "
                               "countdown=%u\n",
                               (unsigned)hitstop_diag_frame,
                               (unsigned)simulation_tick,
                               (unsigned)simulation_ticks,
                               (unsigned)(0x18 + weapon_animation_index),
                               (unsigned)core_contact.result,
                               (int)core_contact.collision_kind,
                               zero_combat_origin_x, zero_combat_origin_y,
                               hitstop.pending_request ? 1u : 0u,
                               (unsigned)hitstop.countdown);
                    }
#endif
                    hitstop_request(&hitstop);
                }
                if (have_saber_attack) {
                    stage_enemy_static_attack_outcome_t enemy_contact =
                        stage_enemy_static_pool_apply_attack_outcome(
                        &st00_train_soldiers, &combat_effects, &enemy_attack);
                    stage_spawn_train_soldier_drop(
                        &st00_health_pickups, enemy_contact);
                    if (enemy_contact.hitstop_requested) {
#if HITSTOP_RUNTIME_DIAGNOSTIC
                        if (hitstop_diag_event_logs <
                            HITSTOP_RUNTIME_DIAGNOSTIC_EVENT_LIMIT) {
                            hitstop_diag_event_logs++;
                            debugf("hsdiag: request frame=%u tick=%u/%u "
                                   "source=train weapon=0x%02X "
                                   "accepted=%u position=(%d,%d) "
                                   "pending_before=%u countdown=%u\n",
                                   (unsigned)hitstop_diag_frame,
                                   (unsigned)simulation_tick,
                                   (unsigned)simulation_ticks,
                                   (unsigned)enemy_attack.weapon_id,
                                   (unsigned)enemy_contact.accepted_count,
                                   enemy_attack.x, enemy_attack.y,
                                   hitstop.pending_request ? 1u : 0u,
                                   (unsigned)hitstop.countdown);
                        }
#endif
                        hitstop_request(&hitstop);
                    }
                }
            }
#if STAGE_SUBSTAGE == 0
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
            stage_enemy_static_simulation_tick(&st00_train_soldier);
#else
            stage_enemy_static_pool_simulation_tick(
                &st00_train_soldiers, &st00_stage,
                player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE);
            stage_enemy_static_pool_update_camera(
                &st00_train_soldiers, camera_before_tick_x,
                camera_before_tick_y, st00_camera.world_x,
                st00_camera.world_y, st00_camera.checkpoint);
            health_pickup_pool_simulation_tick(
                &st00_health_pickups, &st00_stage, st00_collision_ready,
                st00_camera.world_x, st00_camera.world_y);
            bool contact_damage_hit_facing = false;
#if HEALTH_PICKUPS_ENABLED
            bool health_pickup_collected = stage_try_collect_health_pickup(
                &st00_health_pickups, selected_character,
                player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
                facing_left != 0,
                player_width, player_height,
                stage_entry_controller_player_collision_eligible(
                    &stage_entry),
                player_x_fp, player_y_fp,
                st00_camera.world_x, st00_camera.world_y, &stage_entry,
                &player_health);
            if (!health_pickup_collected &&
                stage_apply_train_soldier_contact_damage(
#else
            if (stage_apply_train_soldier_contact_damage(
#endif
                    &st00_train_soldiers, player_x_fp / PHYSICS_ONE,
                    player_y_fp / PHYSICS_ONE, facing_left != 0,
                    player_health_character_for_selection(selected_character),
                    &player_health, &contact_damage_hit_facing)) {
                if (player_health_current(&player_health) == 0) {
                    player_damage_reaction_complete(&player_damage_reaction);
                    (void)player_death_sequence_begin(
                        &player_death_sequence,
                        player_health_character_for_selection(selected_character),
                        player_x_fp / PHYSICS_ONE + player_width / 2,
                        player_y_fp / PHYSICS_ONE + player_height);
                } else {
                    uint8_t contact_hurt_type = 1;
                    if (selected_character == CHARACTER_NORMAL_X) {
                        contact_hurt_type =
                            player_damage_reaction_classify_normal_x(
                                1, STAGE_TRAIN_SOLDIER_CONTACT_DAMAGE, 0,
                                false);
                    }
                    player_damage_reaction_begin(
                        &player_damage_reaction,
                        player_health_character_for_selection(selected_character),
                        contact_hurt_type, contact_damage_hit_facing, !grounded);
                    if (selected_character == CHARACTER_NORMAL_X &&
                        contact_hurt_type == 1) {
                        player_damage_reaction_normal_x_entry_tick(
                            &player_damage_reaction);
                    }
                }
                zero_saber_state.active = 0;
                zero_saber_state.airborne = 0;
                zero_saber_state.weapon_active = 0;
                zero_saber_state.weapon_step = 0;
                ground_dash_active = 0;
                ground_dash_velocity_fp = 0;
                ground_dash_ticks = 0;
                dash_animation_state = DASH_ANIMATION_NONE;
                dash_animation_step = 0;
                dash_animation_ticks = 0;
                dash_animation_just_started = 0;
                if (selected_character == CHARACTER_ZERO) {
                    /* Contact damage is an authoritative interruption of
                     * Zero's grounded dash.  Movement state is reset above;
                     * retire the separate 0x10/0x11 presentation cursor here
                     * so hurt recovery cannot resume a stale dash pose. */
                    zero_dash_saber_clear_presentation(
                        &zero_dash_saber_state, display_vblank_count);
                }
                wall_state = WALL_STATE_NONE;
                wall_side = 0;
                wall_timer = 0;
                normal_x_walk_shoot_active = 0;
                normal_x_walk_shoot_starting = 0;
                normal_x_walk_shoot_start_step = 0;
                normal_x_walk_shoot_loop_step = 0;
                normal_x_walk_shoot_ticks = 0;
                shoot_active = 0;
                shoot_step = 0;
                shoot_ticks = 0;
                shoot_pose_ticks = 0;
                shoot_just_started = 0;
                charging_buster = 0;
                charge_ticks = 0;
                shoot_release_pending = 0;
                pending_shot_charge_ticks = 0;
                shoot_charge_ticks = 0;
            }
#endif
#endif
#endif
            if (player_death_sequence_is_active(&player_death_sequence)) {
                continue;
            }
            if (!normal_x_recovered_this_tick &&
                !player_damage_reaction.active &&
                selected_character == CHARACTER_NORMAL_X) {
                player_simulation_b_input_t b_input =
                    player_simulation_scheduler_b_input_for_tick(
                        &simulation_scheduler, simulation_tick);
#if STAGE_LOADING_ENABLED
                normal_x_shooting_tick(
                    &normal_x_shooting, b_input,
                    player_x_fp, player_y_fp, facing_left,
                    grounded, moving, ground_dash_active,
                    normal_x_walk_shoot_available,
                    &st00_objects, &st00_stage, st00_collision_ready,
                    st00_camera.world_x);
#else
                normal_x_shooting_tick(
                    &normal_x_shooting, b_input,
                    player_x_fp, player_y_fp, facing_left,
                    grounded, moving, ground_dash_active,
                    normal_x_walk_shoot_available,
                    NULL, NULL, false, 0);
#endif
                normal_x_presentation_sync_airborne_shooting_tick(
                    &normal_x_presentation, !grounded,
                    air_animation == AIR_ANIMATION_JUMP ? 1 : 0,
                    air_frame_index, air_animation_ticks,
                    shoot_active, shoot_just_started,
                    simulation_tick,
                    simulation_vblank_count);
                if (st00_collision_ready) {
                    for (uint32_t projectile_index = 0;
                         projectile_index < NORMAL_X_PROJECTILE_COUNT;
                         projectile_index++) {
                        NormalXBusterProjectile *projectile =
                            &normal_x_shooting.projectiles[projectile_index];
                        combat_attack_t attack;
                        if (!normal_x_shooting_projectile_attack(
                                projectile, &attack)) {
                            continue;
                        }
                        stage_enemy_static_attack_outcome_t attack_outcome =
                            stage_enemy_static_pool_apply_attack_outcome(
                                &st00_train_soldiers, &combat_effects, &attack);
                        stage_spawn_train_soldier_drop(
                            &st00_health_pickups, attack_outcome);
                        if (attack_outcome.accepted_count != 0) {
                            projectile->active = 0;
                        }
                    }
                }
            }
            if (!normal_x_recovered_this_tick &&
                !player_damage_reaction.active &&
                selected_character == CHARACTER_ZERO &&
                zero_saber_state.active) {
                int saber_tick_dash_animation =
                    dash_animation_state != DASH_ANIMATION_NONE ||
                    ground_dash_active || tick_result.dash_stepped;
                zero_saber_cursor_result_t cursor_result =
                    zero_saber_advance_simulation_tick(
                        &zero_saber_state, zero_saber_pressed_b, moving,
                        saber_tick_dash_animation);
                if (cursor_result.completed) {
                    zero_animation_id = cursor_result.recovery_animation_id;
                    zero_animation_step = cursor_result.recovery_animation_step;
                    zero_animation_ticks = cursor_result.recovery_animation_ticks;
                    zero_idle_step = cursor_result.recovery_idle_step;
                    zero_idle_ticks = cursor_result.recovery_idle_ticks;
                    /* The Saber timeline is simulation-owned, but the
                     * ordinary recovery renderer still measures presentation
                     * VBlanks.  Rebase that separate presentation clock here. */
                    last_zero_idle_vblank_count = display_vblank_count;
                }
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
                zero_saber_runtime_diagnostic_after_advance(&zero_saber_state);
#endif
            }
#if STAGE_LOADING_ENABLED && STAGE_CAMERA_RUNTIME_DIAGNOSTICS
            int camera_diagnostic_player_after_x =
                player_x_fp / PHYSICS_ONE;
            int camera_diagnostic_player_after_y =
                stage_camera_player_origin_y(
                    &st00_camera, player_y_fp / PHYSICS_ONE);
            int camera_diagnostic_delta_x =
                (int)st00_camera.world_x - (int)camera_before_tick_x;
            int camera_diagnostic_delta_y =
                (int)st00_camera.world_y - (int)camera_before_tick_y;
            if (camera_diagnostic_delta_x != 0 ||
                camera_diagnostic_delta_y != 0 ||
                camera_diagnostic_deadband_crossed) {
                debugf("camera-diag: sim vblank=%u tick=%u/%u "
                       "player_before=(%d,%d) player_after=(%d,%d) "
                       "deadband=%s delta=%d crossing=%d "
                       "camera_before=(%d,%d) camera_after=(%d,%d) "
                       "camera_delta=(%d,%d) "
                       "bounds_before=(%d,%d,%d,%d) "
                       "bounds_after=(%d,%d,%d,%d)\n",
                       (unsigned)simulation_vblank_count,
                       (unsigned)simulation_tick,
                       (unsigned)simulation_ticks,
                       camera_diagnostic_player_before_x,
                       camera_diagnostic_player_before_y,
                       camera_diagnostic_player_after_x,
                       camera_diagnostic_player_after_y,
                       stage_camera_diagnostic_deadband_label(
                           camera_diagnostic_deadband),
                       camera_diagnostic_deadband_delta,
                       camera_diagnostic_deadband_crossed,
                       (int)camera_before_tick_x,
                       (int)camera_before_tick_y,
                       (int)st00_camera.world_x,
                       (int)st00_camera.world_y,
                       camera_diagnostic_delta_x,
                       camera_diagnostic_delta_y,
                       (int)camera_before_tick_min_x,
                       (int)camera_before_tick_max_x,
                       (int)camera_before_tick_min_y,
                       (int)camera_before_tick_max_y,
                       (int)st00_camera.min_x,
                       (int)st00_camera.max_x,
                       (int)st00_camera.active_min_y,
                       (int)st00_camera.active_max_y);
                camera_diagnostic_frame_event = 1;
            }
            camera_diagnostic_last_deadband = camera_diagnostic_deadband;
#endif
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            if (selected_character == CHARACTER_NORMAL_X &&
                simulation_input.dpad_dash_requested) {
                if (!diagnostic_dash_active_before && ground_dash_active) {
                    debugf("dash-diag: dash-activated vblank=%u direction=%d "
                           "grounded=%d wall=%d\n",
                           (unsigned)simulation_vblank_count,
                           ground_dash_direction, grounded, wall_state);
                } else {
                    debugf("dash-diag: dash-rejected vblank=%u direction=%d "
                           "grounded=%d wall=%d dash_active_before=%d "
                           "dash_active_after=%d\n",
                           (unsigned)simulation_vblank_count,
                           simulation_input.dpad_dash_direction,
                           grounded, wall_state, diagnostic_dash_active_before,
                           ground_dash_active);
                }
            }
            if (selected_character == CHARACTER_NORMAL_X &&
                (grounded != normal_x_dash_diag_last_grounded ||
                 wall_state != normal_x_dash_diag_last_wall_state ||
                 ground_dash_active != normal_x_dash_diag_last_dash_active)) {
                debugf("dash-diag: state vblank=%u grounded=%d wall=%d "
                       "dash_active=%d\n",
                       (unsigned)simulation_vblank_count, grounded, wall_state,
                       ground_dash_active);
                normal_x_dash_diag_last_grounded = grounded;
                normal_x_dash_diag_last_wall_state = wall_state;
                normal_x_dash_diag_last_dash_active = ground_dash_active;
            }
#endif
            batch_horizontal_position_changed |=
                tick_result.horizontal_position_changed;
            batch_dash_stepped |= tick_result.dash_stepped;

#if STAGE_LOADING_ENABLED
            bool camera_transition =
                !camera_interpolation_valid ||
                camera_before_tick_substage != st00_camera.substage ||
                simulation_camera_substage != st00_camera.substage ||
                render_camera_coordinate_delta(camera_before_tick_x,
                                               st00_camera.world_x) >
                    RENDER_CAMERA_MAX_INTERPOLATED_STEP ||
                render_camera_coordinate_delta(camera_before_tick_y,
                                               st00_camera.world_y) >
                    RENDER_CAMERA_MAX_INTERPOLATED_STEP;
            if (camera_transition) {
                previous_simulation_camera_x = st00_camera.world_x;
                previous_simulation_camera_y = st00_camera.world_y;
            } else {
                previous_simulation_camera_x = camera_before_tick_x;
                previous_simulation_camera_y = camera_before_tick_y;
            }
            current_simulation_camera_x = st00_camera.world_x;
            current_simulation_camera_y = st00_camera.world_y;
            simulation_camera_substage = st00_camera.substage;
            camera_interpolation_valid = true;
#endif

            int tick_dash_animation =
                dash_animation_state != DASH_ANIMATION_NONE ||
                ground_dash_active || tick_result.dash_stepped;
            int tick_animation_moving = moving || tick_dash_animation;
            if (tick_animation_moving != was_moving) {
                animation_ticks = 0;
                was_moving = tick_animation_moving;
            }
            if (!dash_master && tick_dash_animation && walk_loaded_count > 0) {
                animation_ticks++;
                if (animation_ticks >= IDLE_FRAME_TICKS) {
                    animation_ticks = 0;
                    walk_frame_index =
                        (walk_frame_index + 1) % walk_loaded_count;
                }
            } else if (!tick_animation_moving && idle_loaded_count > 1) {
                animation_ticks++;
                if (animation_ticks >= IDLE_FRAME_TICKS) {
                    animation_ticks = 0;
                    idle_frame_index = (idle_frame_index + 1) % idle_loaded_count;
                }
            }

            bool normal_x_low_idle_eligible =
                selected_character == CHARACTER_NORMAL_X && grounded &&
                !moving && !tick_dash_animation &&
                !player_damage_reaction.active &&
                !normal_x_recovered_this_tick && !shoot_active &&
                !shoot_release_pending && player_health_is_low(&player_health);
            if (normal_x_low_idle_eligible) {
                const player_low_health_idle_profile_t *profile =
                    player_low_health_idle_profile(
                        PLAYER_HEALTH_CHARACTER_NORMAL_X);
                if (!normal_x_low_idle_cursor.active) {
                    player_low_health_idle_cursor_reset(
                        &normal_x_low_idle_cursor);
                } else {
                    player_low_health_idle_cursor_advance(
                        &normal_x_low_idle_cursor, profile);
                }
            } else {
                normal_x_low_idle_cursor.active = false;
            }
#if HITSTOP_RUNTIME_DIAGNOSTIC
            if (hitstop_diag_tick_log) {
                debugf("hsdiag: gameplay-complete frame=%u tick=%u/%u "
                       "player=(%d,%d) selected=%u zero_active=%u "
                       "zero_weapon_active=%u\n",
                       (unsigned)hitstop_diag_frame,
                       (unsigned)simulation_tick,
                       (unsigned)simulation_ticks,
                       player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
                       (unsigned)selected_character,
                       zero_saber_state.active ? 1u : 0u,
                       zero_saber_state.weapon_active ? 1u : 0u);
            }
#endif
        }
#if STAGE_LOADING_ENABLED
#if STAGE_SUBSTAGE == 0
        if (st00_palette_animator_ready) {
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_renderer_integrity_checkpoint(
                st00_renderer, STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_BEFORE);
#endif
            stage_palette_animator_update(&st00_palette_animator);
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_renderer_integrity_checkpoint(
                st00_renderer, STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_AFTER);
#endif
#if GAMEPLAY_CLOCK_TRACE
            for (uint32_t animator_index = 0;
                 animator_index < STAGE_PALETTE_ANIMATOR_COUNT;
                 animator_index++) {
                const stage_palette_animator_state_t *state =
                    &st00_palette_animator.states[animator_index];
                gameplay_clock_trace_palette(
                    simulation_tick, simulation_ticks, animator_index,
                    state->frame, state->timer);
            }
#endif
        }
        stage_searchlight_simulation_tick(&st00_searchlight,
                                          st00_camera.world_x,
                                          st00_camera.world_y);
#endif
#endif
        }

        /* Execute each owed tick above, then retire the complete batch once.
         * Keeping consumption outside the per-tick loop prevents catch-up
         * debt from being subtracted repeatedly. */
        if (simulation_ticks != 0) {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            if (selected_character == CHARACTER_NORMAL_X &&
                pending_dpad_dash_requested) {
                debugf("dash-diag: pending-consume vblank=%u ticks=%u "
                       "direction=%d\n",
                       (unsigned)simulation_vblank_count,
                       (unsigned)simulation_ticks,
                       pending_dpad_dash_direction);
            }
#endif
            last_simulation_vblank_ticks = simulation_vblank_ticks;
            player_simulation_scheduler_consume(&simulation_scheduler,
                                                simulation_ticks);
#if STAGE_READY_RUNTIME_DIAGNOSTIC
            if (stage_ready_diag_enabled_for_frame() &&
                stage_ready_diag_take_scheduler_line()) {
                debugf("readydiag: scheduler-consume outer=%u owed=%u "
                       "debt_before=%u debt_after=%u consumed=%u serial=%u\n",
                       (unsigned)stage_ready_diag_outer_frame,
                       (unsigned)simulation_ticks,
                       (unsigned)stage_ready_diag_debt_before,
                       (unsigned)simulation_scheduler.tick_debt,
                       (unsigned)simulation_ticks,
                       (unsigned)simulation_scheduler.simulation_tick_serial);
            }
#endif
            pending_dpad_dash_requested = 0;
            pending_dpad_dash_direction = 0;
            pending_zero_dpad_dash_requested = 0;
            pending_zero_dpad_dash_direction = 0;
        }
        if (death_completion_pending) {
            death_completion_pending = false;
            death_retry_action_t action = death_retry_lifecycle_complete_death(
                &death_retry);
            debugf("death-retry: completion character=%u action=%u lives=%d\n",
                   (unsigned)selected_character, (unsigned)action,
                   death_retry.lives);
            if (action == DEATH_RETRY_RECONSTRUCT) {
                death_retry.completion_consumed = false;
                RESET_RETRY_RUNTIME();
                continue;
            }
            if (action == DEATH_RETRY_GAME_OVER) {
                RESET_RETRY_RUNTIME();
                continue;
            }
        }
#if HITSTOP_RUNTIME_DIAGNOSTIC
        if (hitstop_diag_frame_log) {
            debugf("hsdiag: simulation-complete frame=%u owed=%u consumed=%u "
                   "debt=%u->%u serial=%u hitstop_pending=%u "
                   "hitstop_countdown=%u gameplay_active=%u "
                   "selected=%u player=(%d,%d) zero_active=%u "
                   "zero_weapon_active=%u\n",
                   (unsigned)hitstop_diag_frame,
                   (unsigned)simulation_ticks,
                   (unsigned)(simulation_ticks != 0 ? simulation_ticks : 0),
                   (unsigned)hitstop_diag_debt_before_consume,
                   (unsigned)simulation_scheduler.tick_debt,
                   (unsigned)simulation_scheduler.simulation_tick_serial,
                   hitstop.pending_request ? 1u : 0u,
                   (unsigned)hitstop.countdown,
                   hitstop_is_active(&hitstop) ? 0u : 1u,
                   (unsigned)selected_character,
                   player_x_fp / PHYSICS_ONE, player_y_fp / PHYSICS_ONE,
                   zero_saber_state.active ? 1u : 0u,
                   zero_saber_state.weapon_active ? 1u : 0u);
        }
#endif

#if STAGE_LOADING_ENABLED
#if STAGE_SUBSTAGE == 0 && STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        stage_enemy_framebuffer_diagnostic_freeze_scene(
            &st00_camera, &player_x_fp, &player_y_fp,
            &previous_simulation_camera_x, &previous_simulation_camera_y,
            &current_simulation_camera_x, &current_simulation_camera_y,
            &camera_interpolation_valid);
#endif
        int player_world_x = player_x_fp / PHYSICS_ONE;
        if (camera_interpolation_valid &&
            (simulation_camera_substage != st00_camera.substage ||
             render_camera_coordinate_delta(current_simulation_camera_x,
                                            st00_camera.world_x) >
                 RENDER_CAMERA_MAX_INTERPOLATED_STEP ||
             render_camera_coordinate_delta(current_simulation_camera_y,
                                            st00_camera.world_y) >
                 RENDER_CAMERA_MAX_INTERPOLATED_STEP)) {
            previous_simulation_camera_x = st00_camera.world_x;
            previous_simulation_camera_y = st00_camera.world_y;
            current_simulation_camera_x = st00_camera.world_x;
            current_simulation_camera_y = st00_camera.world_y;
            simulation_camera_substage = st00_camera.substage;
            camera_interpolation_valid = false;
        }

        int render_camera_world_x = st00_camera.world_x;
        int render_camera_world_y = st00_camera.world_y;
#if STAGE_RENDERER_BENCHMARK
        bool benchmark_camera_overridden = false;
#endif
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
        uint32_t camera_diagnostic_interpolation_fraction = 0;
        int camera_diagnostic_interpolation_used = 0;
#endif
        if (camera_interpolation_valid) {
            uint32_t camera_fraction = render_camera_interpolation_fraction(
                last_simulation_vblank_ticks);
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
            camera_diagnostic_interpolation_fraction = camera_fraction;
            camera_diagnostic_interpolation_used = 1;
#endif
            render_camera_world_x = render_camera_interpolate_coordinate(
                previous_simulation_camera_x,
                current_simulation_camera_x,
                camera_fraction);
            render_camera_world_y = render_camera_interpolate_coordinate(
                previous_simulation_camera_y,
                current_simulation_camera_y,
                camera_fraction);
        }
#if STAGE_RENDERER_BENCHMARK
        if (st00_renderer_ready) {
            int16_t benchmark_camera_x;
            int16_t benchmark_camera_y;
#if HARDWARE_BUDGET_DIAGNOSTIC
            frame_benchmark_active = false;
#else
            stage_renderer_benchmark_workload_t benchmark_workload;
            bool benchmark_measurement;
#endif
            if (stage_renderer_benchmark_camera(
                    stage_renderer_benchmark_frame, &benchmark_camera_x,
                    &benchmark_camera_y,
#if HARDWARE_BUDGET_DIAGNOSTIC
                    &frame_benchmark_workload, &frame_benchmark_measurement
#else
                    &benchmark_workload, &benchmark_measurement
#endif
                    )) {
#if HARDWARE_BUDGET_DIAGNOSTIC
                frame_benchmark_active = true;
#else
                (void)benchmark_workload;
                (void)benchmark_measurement;
#endif
                render_camera_world_x = benchmark_camera_x;
                render_camera_world_y = benchmark_camera_y;
                benchmark_camera_overridden = true;
            }
        }
#endif
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        if (st00_renderer_ready) {
            stage_renderer_integrity_checkpoint(
                st00_renderer, STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_BEFORE);
        }
#endif
        bool renderer_camera_update_succeeded = false;
        if (st00_renderer_ready) {
            renderer_camera_update_succeeded = stage_renderer_set_camera(
                ST00_RENDERER_HANDLE, (int16_t)render_camera_world_x,
                (int16_t)render_camera_world_y);
            if (!renderer_camera_update_succeeded) {
                debugf("stage camera: renderer update failed at origin=(%d,%d)\n",
                       render_camera_world_x, render_camera_world_y);
            }
        }
#if STAGE_RENDERER_BENCHMARK
        if (st00_renderer_ready && !benchmark_camera_overridden &&
            stage_renderer_benchmark_frame >=
                STAGE_RENDERER_BENCHMARK_TOTAL_FRAMES &&
            renderer_camera_update_succeeded &&
            !stage_renderer_benchmark_completion_reported &&
            stage_renderer_benchmark_measurements_complete(
                ST00_RENDERER_HANDLE)) {
            debugf("renderer benchmark complete: variant=%s "
                   "total_warmup_frames=480 total_measured_frames=480 "
                   "completed_measurement_windows=4/4 "
                   "normal_gameplay_camera_restored=1\n",
                   STAGE_RECTANGLE_MERGING ? "horizontal_merge" : "baseline");
            stage_renderer_benchmark_completion_reported = true;
            hardware_budget_diagnostic_benchmark_complete();
        }
#endif
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        if (st00_renderer_ready) {
            stage_renderer_integrity_checkpoint(
                st00_renderer, STAGE_RENDERER_INTEGRITY_CHECK_CAMERA_AFTER);
        }
#endif
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
        if (camera_diagnostic_frame_event) {
            debugf("camera-diag: render vblank=%u interp_used=%d "
                   "fraction=%u/%u previous=(%d,%d) current=(%d,%d) "
                   "final=(%d,%d) snap=%d\n",
                   (unsigned)simulation_vblank_count,
                   camera_diagnostic_interpolation_used,
                   (unsigned)camera_diagnostic_interpolation_fraction,
                   (unsigned)RENDER_CAMERA_FRACTION_ONE,
                   (int)previous_simulation_camera_x,
                   (int)previous_simulation_camera_y,
                   (int)current_simulation_camera_x,
                   (int)current_simulation_camera_y,
                   render_camera_world_x,
                   render_camera_world_y,
                   !camera_diagnostic_interpolation_used);
        }
#endif
#if STAGE_SUBSTAGE == 0
        stage_searchlight_set_camera(&st00_searchlight,
                                     (int16_t)render_camera_world_x,
                                     (int16_t)render_camera_world_y);
#endif
        int camera_world_x = render_camera_world_x;
        int camera_world_y = render_camera_world_y;
#else
        int player_world_x = player_x_fp / PHYSICS_ONE;
        int camera_world_x = 0;
        int camera_world_y = 0;
#endif
        int player_x;
#if STAGE_LOADING_ENABLED
        player_x = player_world_x - camera_world_x;
#else
        player_x = player_world_x;
#endif
        int horizontal_position_moved = simulation_ticks != 0 &&
            (batch_horizontal_position_changed ||
             player_x_fp != frame_start_player_x_fp);
        int dash_animation = dash_animation_state != DASH_ANIMATION_NONE ||
                             ground_dash_active || batch_dash_stepped;
        int animation_moving = moving || dash_animation;
        int player_world_y = player_y_fp / PHYSICS_ONE;
        int player_y;
#if STAGE_LOADING_ENABLED
        player_y = player_world_y - camera_world_y;
#else
        player_y = player_world_y;
#endif

#if STAGE_LOADING_ENABLED
        /* Advance existing effects before consuming this frame's destruction
         * events.  Newly spawned PS1 explosions therefore retain their full
         * first-frame duration. */
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        if (!stage_enemy_framebuffer_diagnostic_freeze_environment() &&
            !player_death_sequence_is_active(&player_death_sequence)) {
            combat_effects_update(&combat_effects);
        }
        if (st00_collision_ready &&
            !stage_enemy_framebuffer_diagnostic_freeze_environment() &&
            !player_death_sequence_is_active(&player_death_sequence) &&
            !hitstop_is_active(&hitstop)) {
#else
        combat_effects_update(&combat_effects);
        if (st00_collision_ready &&
            !player_death_sequence_is_active(&player_death_sequence) &&
            !hitstop_is_active(&hitstop)) {
#endif
            stage_objects_update(&st00_objects, &st00_stage);
#if GAMEPLAY_CLOCK_TRACE
            for (uint32_t core_index = 0;
                 core_index < ST00_DESTRUCTIBLE_CORE_COUNT; core_index++) {
                const stage_destructible_core_t *core =
                    stage_objects_core(&st00_objects, (int)core_index);
                gameplay_clock_trace_core_frame(
                    core_index, core->hurtbox.hp, core->state,
                    core->destruction_timer, core->feedback_ticks,
                    stage_objects_palette_write_serial(&st00_objects));
            }
#endif
            if (st00_renderer_ready) {
                stage_palette_source_variant_t palette_variant =
                    stage_objects_palette_write_state(&st00_objects) ==
                        STAGE_PALETTE_WRITE_FLASH
                    ? STAGE_PALETTE_SOURCE_FLASH
                    : STAGE_PALETTE_SOURCE_NORMAL;
                stage_renderer_consume_palette_write(
                        ST00_RENDERER_HANDLE,
                        stage_objects_palette_write_serial(&st00_objects),
                        palette_variant);
            }
            stage_visual_event_t visual_event;
            while (stage_objects_pop_visual_event(&st00_objects,
                                                   &visual_event)) {
                if (visual_event.type == STAGE_VISUAL_EVENT_EXPLOSION) {
                    bool spawned = combat_effects_spawn_explosion(
                        &combat_effects, visual_event.world_x,
                        visual_event.world_y, visual_event.variant);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
                    debugf("core effect spawn: variant=%u world=(%d,%d) result=%s\n",
                           (unsigned)visual_event.variant,
                           visual_event.world_x, visual_event.world_y,
                           spawned ? "active" : "dropped");
#else
                    (void)spawned;
#endif
                } else if (visual_event.type ==
                           STAGE_VISUAL_EVENT_CORE_REJECTION) {
                    /* PS1 func_8002DF7C requests sound before trying the
                     * bounded visual pool. Keep the two resources independent
                     * when the pool is full. */
                    rejection_feedback_audio_play(
                        &rejection_audio, visual_event.world_x,
                        st00_camera.world_x, visual_event.token);
                    bool spawned = rejection_feedback_effects_spawn(
                        &rejection_effects, visual_event.world_x,
                        visual_event.world_y, visual_event.facing_left);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
                    debugf("core rejection spawn: token=0x%08X world=(%d,%d) "
                           "facing_left=%u result=%s\n",
                           (unsigned)visual_event.token, visual_event.world_x,
                           visual_event.world_y,
                           visual_event.facing_left ? 1u : 0u,
                           spawned ? "active" : "dropped");
#else
                    (void)spawned;
#endif
                }

            }
#if GAMEPLAY_CLOCK_TRACE
            uint32_t active_effect_count = 0;
            uint32_t first_effect_index = COMBAT_EFFECT_CAPACITY;
            uint32_t first_effect_frame = 0;
            uint32_t first_effect_ticks = 0;
            for (uint32_t effect_index = 0;
                 effect_index < COMBAT_EFFECT_CAPACITY; effect_index++) {
                const combat_effect_instance_t *effect =
                    combat_effects_instance(&combat_effects,
                                            (int)effect_index);
                if (!effect->active) {
                    continue;
                }
                active_effect_count++;
                if (first_effect_index == COMBAT_EFFECT_CAPACITY) {
                    first_effect_index = effect_index;
                    first_effect_frame = effect->frame;
                    first_effect_ticks = effect->ticks_remaining;
                }
            }
            gameplay_clock_trace_effects(
                active_effect_count, first_effect_index, first_effect_frame,
                first_effect_ticks, combat_effects.dropped_spawns);
#endif
#if STAGE_CORE_OVERRIDE_DIAGNOSTICS
            uint32_t override_active_effect_count = 0;
            for (uint32_t effect_index = 0;
                 effect_index < COMBAT_EFFECT_CAPACITY; effect_index++) {
                const combat_effect_instance_t *effect =
                    combat_effects_instance(&combat_effects,
                                            (int)effect_index);
                if (effect->active) {
                    override_active_effect_count++;
                }
            }
            stage_core_override_diagnostic_note_explosion_activity(
                override_active_effect_count);
#endif
        }
#endif

        // ====================================================================
        // STAGE 4: ANIMATION TIMERS AND LAYERED RENDERING
        // ====================================================================
        int zero_frame_id = -1;
        int zero_low_idle_active = 0;
        int desired_wall_animation_id =
            wall_state == WALL_STATE_CLING ? 0x0D :
            (wall_state == WALL_STATE_JUMP_PUSH ||
             wall_state == WALL_STATE_JUMP_RISE) ? 0x0E :
            wall_state == WALL_STATE_SLIDE ? 0x0F : 0;
        if (desired_wall_animation_id != wall_animation_id) {
            wall_animation_id = desired_wall_animation_id;
            wall_animation_step = 0;
            wall_animation_ticks = 0;
            last_wall_animation_vblank_count = display_vblank_count;
        }
        if (wall_animation_id != 0) {
            uint32_t elapsed_vblanks = display_vblank_count -
                last_wall_animation_vblank_count;
            last_wall_animation_vblank_count = display_vblank_count;
            if (selected_character == CHARACTER_ZERO) {
                int frame_count = zero_wall_animation_frame_counts[
                    wall_animation_id - 0x0D];
                while (elapsed_vblanks-- > 0) {
                    const WallSpriteFrameDef *frame =
                        &zero_wall_animation_frames[wall_animation_id - 0x0D]
                            [wall_animation_step];
                    wall_animation_ticks++;
                    if (wall_animation_ticks >= frame->duration) {
                        wall_animation_ticks = 0;
                        if (frame->relative_step != 0) {
                            wall_animation_step += frame->relative_step;
                            if (wall_animation_step < 0 ||
                                wall_animation_step >= frame_count) {
                                /* The audited wall tables only use valid
                                 * relative steps. Keep a safe fallback if a
                                 * generated table is ever malformed. */
                                wall_animation_step = frame_count - 1;
                            }
                        }
                    }
                }
            } else {
                const WallAtlasAnimationDef *animation =
                    &x_wall_animations[wall_animation_id - 0x0D];
                while (elapsed_vblanks-- > 0) {
                    const WallAtlasFrameDef *frame =
                        &animation->frames[wall_animation_step];
                    wall_animation_ticks++;
                    if (wall_animation_ticks >= frame->duration) {
                        wall_animation_ticks = 0;
                        if (frame->relative_step != 0) {
                            wall_animation_step += frame->relative_step;
                            if (wall_animation_step < 0 ||
                                wall_animation_step >= animation->frame_count) {
                                wall_animation_step = animation->frame_count - 1;
                            }
                        }
                    }
                }
            }
        }
        if (selected_character == CHARACTER_ZERO) {
            uint32_t vblank_count = display_vblank_count;
        if (!grounded) {
            int wanted_animation = air_animation == AIR_ANIMATION_FALL ? 0x0B : 0x0A;
            if (zero_animation_id != wanted_animation) {
                zero_animation_id = wanted_animation;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
                if (wanted_animation == 0x0A) {
                    last_zero_idle_vblank_count = vblank_count;
                }
            }
        } else if (!zero_was_grounded) {
            zero_animation_id = moving ? 0x07 : 0;
            zero_animation_step = 0;
            zero_animation_ticks = 0;
            if (!moving) {
                zero_idle_step = 0;
                zero_idle_ticks = 0;
            }
            last_zero_idle_vblank_count = vblank_count;
        } else if (moving && !dash_animation) {
            if (zero_animation_id == 0 || zero_animation_id == 0x09) {
                zero_animation_id = 0x07;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
            }
        } else if (!moving && (zero_animation_id == 0x07 || zero_animation_id == 0x08)) {
            zero_animation_id = 0;
            zero_animation_step = 0;
            zero_animation_ticks = 0;
        }

        if (zero_animation_id == 0) {
            bool low_idle_eligible = grounded && !moving && !dash_animation &&
                !zero_saber_state.active && !player_damage_reaction.active &&
                player_health_is_low(&player_health);
            const player_low_health_idle_profile_t *low_profile =
                player_low_health_idle_profile(PLAYER_HEALTH_CHARACTER_ZERO);
            if (low_idle_eligible && zero_low_idle_frames[0]) {
                zero_low_idle_active = 1;
                if (!zero_low_idle_cursor.active) {
                    player_low_health_idle_cursor_reset(&zero_low_idle_cursor);
                    last_zero_idle_vblank_count = vblank_count;
                } else {
                    uint32_t elapsed_vblanks =
                        vblank_count - last_zero_idle_vblank_count;
                    last_zero_idle_vblank_count = vblank_count;
                    while (elapsed_vblanks-- > 0) {
                        player_low_health_idle_cursor_advance(
                            &zero_low_idle_cursor, low_profile);
                    }
                }
            } else {
                zero_low_idle_cursor.active = false;
                if (zero_idle_just_started) {
                    last_zero_idle_vblank_count = vblank_count;
                    zero_idle_just_started = 0;
                } else {
                    uint32_t elapsed_vblanks = vblank_count - last_zero_idle_vblank_count;
                    last_zero_idle_vblank_count = vblank_count;
                    while (elapsed_vblanks-- > 0) {
                        zero_idle_ticks++;
                        if (zero_idle_ticks >= zero_idle_frame_durations[zero_idle_step]) {
                            zero_idle_ticks = 0;
                            zero_idle_step++;
                            if (zero_idle_step >= ZERO_IDLE_STEP_COUNT) zero_idle_step = 1;
                        }
                    }
                }
            }
        } else {
            zero_low_idle_cursor.active = false;
            const int *sequence_frames, *sequence_durations;
            int sequence_count;
            zero_animation_sequence(zero_animation_id, &sequence_frames,
                                    &sequence_durations, &sequence_count);
            uint32_t elapsed_vblanks = vblank_count - last_zero_idle_vblank_count;
            last_zero_idle_vblank_count = vblank_count;
            while (elapsed_vblanks-- > 0) {
                zero_animation_ticks++;
                if (zero_animation_ticks >= sequence_durations[zero_animation_step]) {
                    zero_animation_ticks = 0;
                    if (zero_animation_id == 0x07 && zero_animation_step == 1) {
                        zero_animation_id = 0x08;
                        zero_animation_step = 0;
                        break;
                    }
                    zero_animation_step++;
                    if (zero_animation_step >= sequence_count) {
                        if (zero_animation_id == 0x07) {
                            zero_animation_id = 0x08;
                            zero_animation_step = 0;
                        } else if (zero_animation_id == 0x08) {
                            zero_animation_step = 0;
                        } else if (zero_animation_id == 0x0A) {
                            zero_animation_step = 3;
                        } else if (zero_animation_id == 0x0B) {
                            zero_animation_step = 5;
                        } else if (zero_animation_id == 0x0C) {
                            zero_animation_id = 0x09;
                            zero_animation_step = 0;
                        } else {
                            zero_animation_id = 0;
                            zero_animation_step = 0;
                            zero_idle_step = 0;
                            zero_idle_ticks = 0;
                        }
                    }
                }
            }
            if (zero_animation_id != 0) {
                zero_animation_sequence(zero_animation_id, &sequence_frames,
                                        &sequence_durations, &sequence_count);
                zero_frame_id = sequence_frames[zero_animation_step];
            }
        }
            if (ground_dash_active && zero_dash_animation_id != 0x10) {
                zero_dash_animation_id = 0x10;
                zero_dash_animation_step = 0;
                zero_dash_animation_ticks = 0;
                zero_dash_animation_just_started = 1;
            } else if (!ground_dash_active &&
                       dash_animation_state == DASH_ANIMATION_END &&
                       zero_dash_animation_id != 0x11) {
                zero_dash_animation_id = 0x11;
                zero_dash_animation_step = 0;
                zero_dash_animation_ticks = 0;
                zero_dash_animation_just_started = 1;
            }

            // Pause Zero's ground-dash sequence in the air so jump/fall poses
            // remain visible; resume the dash timing after landing if active.
            if (!grounded) {
                last_zero_dash_vblank_count = vblank_count;
            } else if (zero_dash_animation_id == 0x10 ||
                       zero_dash_animation_id == 0x11) {
                if (zero_dash_animation_just_started) {
                    last_zero_dash_vblank_count = vblank_count;
                    zero_dash_animation_just_started = 0;
                } else {
                    uint32_t elapsed_vblanks =
                        vblank_count - last_zero_dash_vblank_count;
                    last_zero_dash_vblank_count = vblank_count;
                    while (elapsed_vblanks-- > 0 &&
                           zero_dash_animation_id != 0) {
                        const int *durations = zero_dash_animation_id == 0x10
                            ? zero_dash_start_loop_durations
                            : zero_dash_end_durations;
                        int frame_count = zero_dash_animation_id == 0x10
                            ? (int)(sizeof(zero_dash_start_loop_frames) /
                                    sizeof(zero_dash_start_loop_frames[0]))
                            : (int)(sizeof(zero_dash_end_frames) /
                                    sizeof(zero_dash_end_frames[0]));
                        zero_dash_animation_ticks++;
                        if (zero_dash_animation_ticks >=
                            durations[zero_dash_animation_step]) {
                            zero_dash_animation_ticks = 0;
                            zero_dash_animation_step++;
                            if (zero_dash_animation_id == 0x10 &&
                                zero_dash_animation_step >= frame_count) {
                                zero_dash_animation_step = 8;
                            } else if (zero_dash_animation_id == 0x11 &&
                                       zero_dash_animation_step >= frame_count) {
                                zero_dash_animation_id = 0;
                                zero_dash_animation_step = 0;
                            }
                        }
                    }
                }
                if (grounded && zero_dash_animation_id == 0x10) {
                    zero_frame_id = zero_dash_start_loop_frames[
                        zero_dash_animation_step];
                } else if (grounded && zero_dash_animation_id == 0x11) {
                    zero_frame_id = zero_dash_end_frames[
                        zero_dash_animation_step];
                }
            }
            zero_was_grounded = grounded;
        }

        int normal_x_just_landed = normal_x_was_grounded == 0 && grounded;
        normal_x_was_grounded = grounded;

        normal_x_presentation_begin_frame(
            &normal_x_presentation, grounded, moving,
            horizontal_position_moved, simulation_ticks,
            dash_animation, ground_dash_active,
            dash_animation_state == DASH_ANIMATION_END,
            batch_dash_stepped, selected_character == CHARACTER_NORMAL_X,
            shoot_active, normal_x_walk_shoot_active, shoot_just_started,
            air_animation == AIR_ANIMATION_JUMP ? 1 : 0,
            normal_x_just_landed, display_vblank_count);
        int walking_state = normal_x_presentation.walking_state;

        if (dash_animation_state != DASH_ANIMATION_NONE &&
            selected_character != CHARACTER_NORMAL_X) {
            uint32_t vblank_count = display_vblank_count;
            if (dash_animation_just_started) {
                last_dash_vblank_count = vblank_count;
                dash_animation_just_started = 0;
            } else {
                uint32_t elapsed_vblanks = vblank_count - last_dash_vblank_count;
                last_dash_vblank_count = vblank_count;
                while (elapsed_vblanks-- > 0 &&
                       dash_animation_state != DASH_ANIMATION_NONE) {
                    const int *durations;
                    int frame_count;
                    if (dash_animation_state == DASH_ANIMATION_START) {
                        durations = dash_start_durations;
                        frame_count = DASH_START_LEN;
                    } else if (dash_animation_state == DASH_ANIMATION_LOOP) {
                        durations = dash_loop_durations;
                        frame_count = DASH_LOOP_LEN;
                    } else {
                        durations = dash_end_durations;
                        frame_count = DASH_END_LEN;
                    }
                    dash_animation_ticks++;
                    if (dash_animation_ticks >= durations[dash_animation_step]) {
                        dash_animation_ticks = 0;
                        dash_animation_step++;
                        if (dash_animation_step >= frame_count) {
                            if (dash_animation_state == DASH_ANIMATION_START) {
                                dash_animation_state = DASH_ANIMATION_LOOP;
                                dash_animation_step = 0;
                            } else if (dash_animation_state == DASH_ANIMATION_LOOP &&
                                       ground_dash_active) {
                                // Keep the active poses visible until dash
                                // physics ends and switches the phase to END.
                                dash_animation_step = 0;
                            } else {
                                dash_animation_state = DASH_ANIMATION_NONE;
                                dash_animation_step = 0;
                            }
                        }
                    }
                }
            }
        }
        dash_animation = dash_animation_state != DASH_ANIMATION_NONE ||
                        ground_dash_active || batch_dash_stepped;

        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            (fourth_armor_master || fourth_low_idle_frames[0])) {
            FourthArmorAnimation next_animation;
            if (!grounded) {
                next_animation = air_animation == AIR_ANIMATION_JUMP
                    ? FOURTH_ANIMATION_JUMP : FOURTH_ANIMATION_FALL;
            } else if (dash_animation_state == DASH_ANIMATION_END) {
                next_animation = FOURTH_ANIMATION_DASH_END;
            } else if (dash_animation) {
                next_animation = FOURTH_ANIMATION_DASH;
            } else if (walking_state) {
                next_animation = FOURTH_ANIMATION_WALK;
            } else if (player_health_is_low(&player_health) &&
                       !fourth_buster_shoot_active &&
                       !fourth_shoot_release_pending) {
                next_animation = FOURTH_ANIMATION_IDLE_LOW_HP;
            } else {
                next_animation = FOURTH_ANIMATION_IDLE;
            }

            if (next_animation != fourth_animation) {
                fourth_animation = next_animation;
                fourth_animation_step = 0;
                fourth_animation_ticks = 0;
                fourth_dash_looping = 0;
                fourth_animation_just_started = 1;
            }

            uint32_t vblank_count = display_vblank_count;
            if (fourth_animation_just_started) {
                last_fourth_animation_vblank_count = vblank_count;
                fourth_animation_just_started = 0;
            } else {
                uint32_t elapsed_vblanks = vblank_count - last_fourth_animation_vblank_count;
                last_fourth_animation_vblank_count = vblank_count;

                while (elapsed_vblanks-- > 0) {
                    const int *durations;
                    int frame_count;
                    int looping = 0;
                    int low_idle_duration = 0;
                    switch (fourth_animation) {
                        case FOURTH_ANIMATION_IDLE:
                            durations = fourth_idle_durations;
                            frame_count = (int)(sizeof(fourth_idle_frames) / sizeof(fourth_idle_frames[0]));
                            looping = 1;
                            break;
                        case FOURTH_ANIMATION_IDLE_LOW_HP: {
                            const player_low_health_idle_profile_t *profile =
                                player_low_health_idle_profile(
                                    PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR);
                            durations = NULL;
                            frame_count = profile->step_count;
                            low_idle_duration = profile->durations[
                                fourth_animation_step];
                            looping = 1;
                            break;
                        }
                        case FOURTH_ANIMATION_WALK:
                            durations = fourth_walk_durations;
                            frame_count = (int)(sizeof(fourth_walk_frames) / sizeof(fourth_walk_frames[0]));
                            looping = 1;
                            break;
                        case FOURTH_ANIMATION_JUMP:
                            durations = fourth_jump_durations;
                            frame_count = (int)(sizeof(fourth_jump_frames) / sizeof(fourth_jump_frames[0]));
                            break;
                        case FOURTH_ANIMATION_FALL:
                            durations = fourth_fall_durations;
                            frame_count = (int)(sizeof(fourth_fall_frames) / sizeof(fourth_fall_frames[0]));
                            break;
                        case FOURTH_ANIMATION_DASH_END:
                            durations = fourth_dash_end_durations;
                            frame_count = (int)(sizeof(fourth_dash_end_frames) / sizeof(fourth_dash_end_frames[0]));
                            break;
                        default:
                            if (fourth_dash_looping) {
                                durations = fourth_dash_loop_durations;
                                frame_count = (int)(sizeof(fourth_dash_loop_frames) / sizeof(fourth_dash_loop_frames[0]));
                                looping = 1;
                            } else {
                                durations = fourth_dash_start_durations;
                                frame_count = (int)(sizeof(fourth_dash_start_frames) / sizeof(fourth_dash_start_frames[0]));
                            }
                            break;
                    }

                    fourth_animation_ticks++;
                    int frame_duration = fourth_animation ==
                        FOURTH_ANIMATION_IDLE_LOW_HP
                        ? low_idle_duration : durations[fourth_animation_step];
                    if (fourth_animation_ticks >= frame_duration) {
                        fourth_animation_ticks = 0;
                        fourth_animation_step++;
                        if (fourth_animation_step >= frame_count) {
                            if (fourth_animation == FOURTH_ANIMATION_DASH && !fourth_dash_looping) {
                                fourth_dash_looping = 1;
                                fourth_animation_step = 0;
                            } else if (fourth_animation == FOURTH_ANIMATION_IDLE_LOW_HP) {
                                const player_low_health_idle_profile_t *profile =
                                    player_low_health_idle_profile(
                                        PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR);
                                fourth_animation_step =
                                    (fourth_animation_step - 1) +
                                    profile->loop_relative_step;
                                if (fourth_animation_step < 0 ||
                                    fourth_animation_step >= frame_count) {
                                    fourth_animation_step = 0;
                                }
                            } else if (looping) {
                                fourth_animation_step = 0;
                            } else {
                                fourth_animation_step = frame_count - 1;
                            }
                        }
                    }
                }
            }

            switch (fourth_animation) {
                case FOURTH_ANIMATION_IDLE:
                    fourth_frame_index = fourth_idle_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_IDLE_LOW_HP: {
                    const player_low_health_idle_profile_t *profile =
                        player_low_health_idle_profile(
                            PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR);
                    fourth_low_idle_frame_id =
                        profile->frame_ids[fourth_animation_step];
                    break;
                }
                case FOURTH_ANIMATION_WALK:
                    fourth_frame_index = fourth_walk_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_JUMP:
                    fourth_frame_index = fourth_jump_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_FALL:
                    fourth_frame_index = fourth_fall_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_DASH_END:
                    fourth_frame_index = fourth_dash_end_frames[fourth_animation_step];
                    break;
                default:
                    fourth_frame_index = fourth_dash_looping
                        ? fourth_dash_loop_frames[fourth_animation_step]
                        : fourth_dash_start_frames[fourth_animation_step];
                    break;
            }
        }

        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            if (fourth_shoot_release_pending && fourth_shoot_cooldown_ticks == 0 &&
                grounded && !moving && !dash_animation) {
                fourth_shoot_release_pending = 0;
                fourth_buster_shoot_animation =
                    fourth_pending_shot_charge_ticks >= BUSTER_CHARGE_FULL_TICKS
                        ? 0x5B
                        : fourth_pending_shot_charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS
                            ? 0x5A : 0x58;
                fourth_buster_shoot_active = 1;
                fourth_buster_shoot_step = 0;
                fourth_buster_shoot_ticks = 0;
                fourth_buster_shoot_pose_ticks = 0;
                fourth_buster_shoot_pose_limit =
                    fourth_buster_shoot_animation == 0x5B
                        ? FULL_SHOOT_ATTACK_POSE_TICKS
                        : fourth_buster_shoot_animation == 0x5A
                            ? PARTIAL_SHOOT_ATTACK_POSE_TICKS
                            : SHOOT_ATTACK_POSE_TICKS;
                last_fourth_buster_shoot_vblank_count = display_vblank_count;
                fourth_shoot_cooldown_ticks = 6;
                last_fourth_shoot_input_vblank_count = display_vblank_count;
            }

            if (fourth_buster_shoot_active &&
                (!grounded || moving || dash_animation)) {
                fourth_buster_shoot_active = 0;
                fourth_buster_shoot_step = 0;
                fourth_buster_shoot_ticks = 0;
                fourth_buster_shoot_pose_ticks = 0;
            }

            if (fourth_buster_shoot_active) {
                uint32_t elapsed_vblanks = display_vblank_count -
                    last_fourth_buster_shoot_vblank_count;
                last_fourth_buster_shoot_vblank_count = display_vblank_count;
                const int *durations;
                int frame_count;
                if (fourth_buster_shoot_animation == 0x5B) {
                    durations = fourth_buster_5b_durations;
                    frame_count = (int)(sizeof(fourth_buster_5b_frames) /
                                        sizeof(fourth_buster_5b_frames[0]));
                } else if (fourth_buster_shoot_animation == 0x5A) {
                    durations = fourth_buster_5a_durations;
                    frame_count = (int)(sizeof(fourth_buster_5a_frames) /
                                        sizeof(fourth_buster_5a_frames[0]));
                } else {
                    durations = fourth_buster_58_durations;
                    frame_count = (int)(sizeof(fourth_buster_58_frames) /
                                        sizeof(fourth_buster_58_frames[0]));
                }
                while (elapsed_vblanks-- > 0 && fourth_buster_shoot_active) {
                    fourth_buster_shoot_pose_ticks++;
                    if (fourth_buster_shoot_pose_ticks >=
                        fourth_buster_shoot_pose_limit) {
                        fourth_buster_shoot_active = 0;
                        fourth_buster_shoot_step = 0;
                        fourth_buster_shoot_ticks = 0;
                        fourth_buster_shoot_pose_ticks = 0;
                        break;
                    }
                    fourth_buster_shoot_ticks++;
                    if (fourth_buster_shoot_ticks >=
                        durations[fourth_buster_shoot_step]) {
                        fourth_buster_shoot_ticks = 0;
                        fourth_buster_shoot_step++;
                        if (fourth_buster_shoot_step >= frame_count) {
                            fourth_buster_shoot_active = 0;
                            fourth_buster_shoot_step = 0;
                        }
                    }
                }
            }
            if (fourth_buster_shoot_active) {
                if (fourth_buster_shoot_animation == 0x5B) {
                    fourth_frame_index =
                        fourth_buster_5b_frames[fourth_buster_shoot_step];
                } else if (fourth_buster_shoot_animation == 0x5A) {
                    fourth_frame_index =
                        fourth_buster_5a_frames[fourth_buster_shoot_step];
                } else {
                    fourth_frame_index =
                        fourth_buster_58_frames[fourth_buster_shoot_step];
                }
            }
        } else {
            fourth_buster_shoot_active = 0;
            fourth_buster_shoot_step = 0;
            fourth_buster_shoot_ticks = 0;
            fourth_buster_shoot_pose_ticks = 0;
        }
 #if STAGE_LOADING_ENABLED && STAGE_RENDERER_FRAME_PROFILING
        uint32_t framebuffer_acquisition_start_ticks = TICKS_READ();
 #endif
        surface_t *disp = display_get();
#if STAGE_READY_PRODUCTION_RENDER_DIAGNOSTIC && \
    STAGE_READY_PRESENTATION_ENABLED
        stage_ready_production_render_diag_begin_frame(
            disp, display_vblank_count);
#endif
#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0 && \
    STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        stage_enemy_framebuffer_diagnostic_begin_frame(
            disp, &st00_train_soldier, render_camera_world_x,
            render_camera_world_y);
#endif
#if STAGE_LOADING_ENABLED && STAGE_RENDERER_FRAME_PROFILING
        uint32_t framebuffer_acquisition_us = TICKS_TO_US(
            TICKS_DISTANCE(framebuffer_acquisition_start_ticks, TICKS_READ()));
#endif
#if (STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING) && \
    STAGE_LOADING_ENABLED
        /* libdragon measures time since the last complete display frame.
         * This is sampled once per frame, immediately after display_get(). */
        uint32_t frame_duration_us = (uint32_t)(
            display_get_delta_time() * 1000000.0f + 0.5f);
#endif

        normal_x_presentation_advance_walking(
            &normal_x_presentation, normal_x_walk_shoot_active,
            walk_frame_sequence, walk_frame_durations, display_vblank_count);

        if (normal_x_walk_shoot_active &&
            (selected_character != CHARACTER_NORMAL_X || !grounded ||
             !moving || !shoot_active || ground_dash_active)) {
            /* The fixed-tick owner advances this pose. This boundary only
             * maps its final phase back to ordinary walking before exit. */
            if (normal_x_walk_shoot_starting) {
                walk_animation_step = normal_x_walk_shoot_start_step;
                if (walk_animation_step > WALK_START_STEP_COUNT)
                    walk_animation_step = WALK_START_STEP_COUNT;
            } else {
                walk_animation_step = WALK_START_STEP_COUNT +
                    normal_x_walk_shoot_loop_step;
            }
            walk_frame_index = walk_frame_sequence[walk_animation_step];
            walk_animation_ticks = 0;
            normal_x_walk_shoot_active = 0;
            normal_x_walk_shoot_starting = 0;
            normal_x_walk_shoot_start_step = 0;
            normal_x_walk_shoot_loop_step = 0;
            normal_x_walk_shoot_ticks = 0;
        }

        rdpq_attach(disp, NULL);
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            rdpq_clear(RGBA32(0, 0, 0, 255));
        } else {
            rdpq_clear((color_t){0, 0, 0, 0});
        }
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_render_diag_frame(stage_ready_diag_outer_frame,
                                      stage_ready_diag_enabled_for_frame());
        stage_ready_diag_render_boundary(
            "frame_begin", &stage_entry, &stage_ready, &stage_entry_beam,
            st00_renderer_ready, player_x_fp, player_y_fp,
            st00_camera.world_x, st00_camera.world_y,
            render_queue_count(&player_render_queue));
#endif

#if STAGE_LOADING_ENABLED
        /* Destruction changed CPU-side collision immediately.  Consume the
         * renderer notification only after attachment, before any stage draw;
         * this path never fences, frees, or reallocates RDP-owned resources. */
        if (st00_renderer_ready) {
            uint8_t pending_effects =
                stage_objects_pending_tile_effects(&st00_objects);
            stage_core_override_diagnostic_note_pending_mask(
                "before_sync", pending_effects);
            if (pending_effects &&
                stage_renderer_sync_tile_effects(ST00_RENDERER_HANDLE,
                                                 pending_effects)) {
                stage_objects_clear_tile_effects(&st00_objects,
                                                pending_effects);
            }
            stage_core_override_diagnostic_note_pending_mask(
                "after_sync", stage_objects_pending_tile_effects(&st00_objects));
        }
#endif

#if STAGE_LOADING_ENABLED
        if (st00_renderer_ready) {
#if STAGE_SUBSTAGE == 0
            stage_draw_st00_sky();
#endif
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING || \
    STAGE_RENDERER_DIAGNOSTIC_PATH
            stage_renderer_draw_phase_diagnostic_with_lane_boundaries(
                ST00_RENDERER_HANDLE, STAGE_RENDER_PHASE_PRE_PLAYER,
                0, stage_draw_st00_searchlight_lane, &st00_searchlight);
#else
            stage_renderer_draw_phase_with_lane_boundaries(
                ST00_RENDERER_HANDLE, STAGE_RENDER_PHASE_PRE_PLAYER,
                stage_draw_st00_searchlight_lane, &st00_searchlight);
#endif
        }
#endif
        render_queue_reset(&player_render_queue);

#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0
        if (st00_collision_ready) {
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
            (void)stage_enemy_static_submit(
                &st00_train_soldier, &player_render_queue,
                render_camera_world_x, render_camera_world_y);
#else
            (void)stage_enemy_static_pool_submit(
                &st00_train_soldiers, &player_render_queue,
                render_camera_world_x, render_camera_world_y);
#endif
            (void)health_pickup_pool_submit(
                &st00_health_pickups, &player_render_queue,
                render_camera_world_x, render_camera_world_y);
        }
#endif

#if STAGE_READY_PRESENTATION_ENABLED
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_diag_render_boundary(
            "before_beam", &stage_entry, &stage_ready, &stage_entry_beam,
            st00_renderer_ready, player_x_fp, player_y_fp,
            st00_camera.world_x, st00_camera.world_y,
            render_queue_count(&player_render_queue));
#endif
        if (stage_entry_beam_in_draw_active(&stage_entry_beam)) {
            stage_entry_beam_draw(
                &stage_entry_beam, &player_render_queue, selected_character,
                player_x, player_y, player_width, player_height, facing_left,
                &collision_bounds);
#if STAGE_READY_RUNTIME_DIAGNOSTIC
            stage_ready_diag_render_boundary(
                "after_beam_queue", &stage_entry, &stage_ready,
                &stage_entry_beam, st00_renderer_ready, player_x_fp, player_y_fp,
                st00_camera.world_x, st00_camera.world_y,
                render_queue_count(&player_render_queue));
#endif
        } else
#endif
        if (stage_entry_controller_player_visible(&stage_entry)) {
#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
        fourth_component_diagnostic_active =
            selected_character == CHARACTER_FOURTH_ARMOR;
        fourth_component_diagnostic_submitted = 0;
        fourth_component_diagnostic_immediate = 0;
        fourth_component_diagnostic_emitted = 0;
#endif
#if PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED || \
    PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED || PLAYER_RENDER_QUEUE_BUCKET_TEST
        if (selected_character == CHARACTER_ZERO) {
            /* Zero is intentionally kept on the legacy submission order. */
            player_render_queue.mode = RENDER_QUEUE_FIXED_ORDER;
        } else if (selected_character == CHARACTER_NORMAL_X &&
            (PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED ||
             PLAYER_RENDER_QUEUE_BUCKET_TEST)) {
            player_render_queue.mode = RENDER_QUEUE_BUCKETED_ORDER;
        } else if (selected_character == CHARACTER_FOURTH_ARMOR &&
                   PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED) {
            player_render_queue.mode = RENDER_QUEUE_BUCKETED_ORDER;
        } else {
            player_render_queue.mode = RENDER_QUEUE_FIXED_ORDER;
        }
#else
        player_render_queue.mode = RENDER_QUEUE_FIXED_ORDER;
#endif
        int selected_charge_ticks = charge_ticks;
        if (selected_character == CHARACTER_NORMAL_X &&
            !normal_x_shooting.b_held) {
            if (shoot_release_pending) {
                selected_charge_ticks = pending_shot_charge_ticks;
            } else if (shoot_active) {
                selected_charge_ticks = shoot_charge_ticks;
            }
        }

        int flip_x = !facing_left;
        sprite_t *base_sheet = NULL;
        const SpriteRect *active_rect = NULL;
        sprite_t *wall_x_sheet = NULL;
        const WallAtlasFrameDef *wall_x_frame = NULL;
        const WallSpriteFrameDef *wall_zero_frame = NULL;
        int wall_x_rendering = 0;
        int wall_rendering = wall_animation_id != 0;
        const FourthArmorAtlasFrame *fourth_active_frame = NULL;
        FourthBusterLayerFrame *fourth_buster_active_layers = NULL;
        FourthBusterFrame *fourth_buster_active_frame = NULL;
        int src_y_offset = 0;
        sprite_t *fallback_single_frame = NULL;
        int normal_x_attack_rendering = 0;
        int normal_x_attack_origin_x = 0;
        int normal_x_attack_origin_y = 0;
        int normal_x_low_idle_rendering = 0;
        int fourth_low_idle_rendering = 0;
        sprite_t *zero_saber_weapon_sprite = NULL;
        int damage_rendering = player_damage_reaction.active;
        sprite_t *damage_sprite = NULL;
        if (damage_rendering) {
            uint8_t character_id = player_damage_reaction.character_id;
            uint8_t hurt_type = player_damage_reaction.hurt_type;
            uint8_t step = player_damage_reaction.animation_step;
            if (hurt_type >= 1 &&
                hurt_type <= PLAYER_DAMAGE_REACTION_HURT_TYPE_COUNT &&
                step < PLAYER_DAMAGE_REACTION_MAX_STEPS) {
                damage_sprite = player_damage_sprites[
                    character_id == PLAYER_HEALTH_CHARACTER_ZERO ? 1 : 0]
                    [hurt_type - 1][step];
            }
        }
        int zero_saber_rendering =
            selected_character == CHARACTER_ZERO && zero_saber_state.active;
        int zero_dash_rendering = selected_character == CHARACTER_ZERO &&
                                  !zero_saber_rendering && zero_frame_id >= 44 &&
                                  zero_frame_id <= 52;
        int charged_shot_origin_active = 0;
        int charged_shot_origin_x = 0;
        int charged_shot_origin_y = 0;
        int death_rendering = player_death_sequence_player_visible(
            &player_death_sequence);
        int death_active = player_death_sequence_is_active(
            &player_death_sequence);
        sprite_t *death_sprite = NULL;
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        g6_damage_log_hurt_transition(
            selected_character, &player_damage_reaction, death_active);
        g6_damage_trace_prepare(
            selected_character, &player_damage_reaction, damage_sprite);
#endif
        if (death_rendering) {
            uint8_t frame_id = player_death_sequence_player_frame_id(
                &player_death_sequence);
            uint8_t character_id = player_health_character(&player_health);
            uint8_t step_count = player_damage_reaction_step_count(
                character_id, 1);
            for (uint8_t step = 0; step < step_count; step++) {
                if (player_damage_reaction_frame_id_at(
                        character_id, 1, step) == frame_id) {
                    death_sprite = player_damage_sprites[
                        character_id == PLAYER_HEALTH_CHARACTER_ZERO ? 1 : 0]
                        [0][step];
                    break;
                }
            }
        }

        // Prepare the wall frame separately from the ordinary pose selection.
        // If a wall asset is absent or has failed its load validation, fall
        // through to the normal airborne renderer instead of drawing nothing.
        if (wall_rendering && selected_character != CHARACTER_ZERO) {
            wall_x_sheet = selected_character == CHARACTER_FOURTH_ARMOR
                ? fourth_armor_wall_atlas : normal_x_wall_atlas;
            const WallAtlasAnimationDef *animation =
                &x_wall_animations[wall_animation_id - 0x0D];
            if (wall_animation_step >= 0 &&
                wall_animation_step < animation->frame_count) {
                wall_x_frame = &animation->frames[wall_animation_step];
            }
            /* Normal X intentionally uses the authentic full-raster atlas;
             * the retained layered assets are reference-only. */
            wall_x_rendering = wall_x_frame != NULL &&
                wall_x_sheet != NULL;
        } else if (wall_rendering && selected_character == CHARACTER_ZERO) {
            const WallSpriteFrameDef *frames =
                zero_wall_animation_frames[wall_animation_id - 0x0D];
            int frame_count = zero_wall_animation_frame_counts[
                wall_animation_id - 0x0D];
            if (wall_animation_step >= 0 && wall_animation_step < frame_count) {
                wall_zero_frame = &frames[wall_animation_step];
                fallback_single_frame = wall_zero_frame
                    ? zero_wall_frame_sprites[wall_zero_frame->frame_id] : NULL;
                if (!fallback_single_frame) {
                    wall_zero_frame = NULL;
                }
            }
        }

        // Choose the ordinary pose only when the validated wall pose is not
        // available. This keeps a missing/invalid wall sprite distinguishable
        // from a bad state transition while preserving a visible fallback.
        if (death_active) {
            fallback_single_frame = death_rendering ? death_sprite : NULL;
        } else if (damage_rendering) {
            fallback_single_frame = damage_sprite;
        } else if (wall_x_rendering) {
            /* The wall X crop is selected below. */
        } else if (wall_rendering && wall_zero_frame) {
            /* The Zero wall sprite is selected below. */
        } else if (selected_character == CHARACTER_ZERO) {
            if (zero_saber_rendering) {
                fallback_single_frame = zero_saber_player_sprites
                    [zero_saber_state.animation_index][zero_saber_state.step];
                if (zero_saber_state.weapon_active) {
                    zero_saber_weapon_sprite = zero_saber_weapon_sprites
                        [zero_saber_state.weapon_animation_index]
                        [zero_saber_state.weapon_step];
                }
            } else if (zero_dash_rendering) {
                fallback_single_frame = zero_dash_frames
                    [zero_frame_id - ZERO_DASH_FRAME_FIRST];
            } else if (zero_low_idle_active) {
                const player_low_health_idle_profile_t *profile =
                    player_low_health_idle_profile(
                        PLAYER_HEALTH_CHARACTER_ZERO);
                uint16_t frame_id = player_low_health_idle_cursor_frame(
                    &zero_low_idle_cursor, profile);
                int frame_index = player_low_health_idle_frame_bank_index(
                    PLAYER_HEALTH_CHARACTER_ZERO, frame_id);
                if (frame_index >= 0) {
                    fallback_single_frame = zero_low_idle_frames[frame_index];
                }
            } else {
                fallback_single_frame = zero_frame_id >= 3
                    ? zero_movement_frames[zero_frame_id - 3]
                    : zero_idle_frames[zero_idle_frame_indices[zero_idle_step]];
            }
        } else if (selected_character == CHARACTER_FOURTH_ARMOR &&
                   fourth_animation == FOURTH_ANIMATION_IDLE_LOW_HP) {
            int frame_index = player_low_health_idle_frame_bank_index(
                PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR, fourth_low_idle_frame_id);
            if (frame_index >= 0) {
                fallback_single_frame = fourth_low_idle_frames[frame_index];
                fourth_low_idle_rendering = fallback_single_frame != NULL;
            }
        } else if (selected_character == CHARACTER_FOURTH_ARMOR && fourth_armor_master) {
            if (fourth_frame_index >= 0 && fourth_frame_index < 88) {
                fourth_active_frame = &fourth_armor_atlas_frames[fourth_frame_index];
            }
        } else if (selected_character == CHARACTER_NORMAL_X &&
                   normal_x_attack_available &&
                   normal_x_attack_variant !=
                       NORMAL_X_ATTACK_VARIANT_NONE) {
            const int *variant_frames;
            const int *variant_durations;
            int variant_frame_count;
            normal_x_presentation_attack_variant_sequence(
                normal_x_attack_variant, &variant_frames,
                &variant_durations, &variant_frame_count);
            (void)variant_durations;
            int animation_step =
                normal_x_attack_variant == NORMAL_X_ATTACK_VARIANT_DASH ||
                normal_x_attack_variant == NORMAL_X_ATTACK_VARIANT_DASH_END
                    ? dash_animation_step : normal_x_attack_animation_step;
            if (animation_step >= 0 &&
                animation_step < variant_frame_count) {
                int source_frame_id =
                    variant_frames[animation_step];
                int frame_index = normal_x_attack_source_frame_index(
                    source_frame_id);
                if (frame_index >= 0 &&
                    normal_x_attack_frames[frame_index]) {
                    fallback_single_frame =
                        normal_x_attack_frames[frame_index];
                    normal_x_attack_origin_x =
                        normal_x_attack_frame_origins_x[frame_index];
                    normal_x_attack_origin_y =
                        normal_x_attack_frame_origins_y[frame_index];
                    if (normal_x_attack_variant ==
                            NORMAL_X_ATTACK_VARIANT_JUMP ||
                        normal_x_attack_variant ==
                            NORMAL_X_ATTACK_VARIANT_FALL) {
                        int airborne_origin_y =
                            normal_x_presentation_airborne_attack_origin_y(
                                source_frame_id);
                        if (airborne_origin_y >= 0) {
                            normal_x_attack_origin_y = airborne_origin_y;
                        }
                    }
                    normal_x_attack_rendering = 1;
                }
            }
        } else if (grounded && dash_animation && dash_master &&
                   dash_animation_state != DASH_ANIMATION_NONE) {
            int dash_frame = -1;
            if (dash_animation_state == DASH_ANIMATION_START ||
                dash_animation_state == DASH_ANIMATION_LOOP) {
                dash_frame = normal_x_dash_shared_frame_indices[
                    dash_animation_step];
            } else if (dash_animation_state == DASH_ANIMATION_END) {
                dash_frame = dash_end_frames[dash_animation_step];
            }
            base_sheet = dash_master;
            active_rect = &dash_frame_rects[dash_frame];
        } else if (selected_character == CHARACTER_NORMAL_X &&
                   normal_x_walk_shoot_active && moving &&
                   normal_x_walk_shoot_available) {
            int frame_index;
            if (normal_x_walk_shoot_starting) {
                frame_index = normal_x_walk_shoot_start_frame_indices[
                    normal_x_walk_shoot_start_step];
            } else {
                frame_index = normal_x_walk_shoot_loop_frame_indices[
                    normal_x_walk_shoot_loop_step];
            }
            fallback_single_frame = normal_x_walk_shoot_frames[frame_index];
        } else if (selected_character == CHARACTER_NORMAL_X &&
                   normal_x_low_idle_cursor.active && grounded &&
                   !walking_state && !dash_animation && !shoot_active &&
                   !shoot_release_pending) {
            const player_low_health_idle_profile_t *profile =
                player_low_health_idle_profile(
                    PLAYER_HEALTH_CHARACTER_NORMAL_X);
            uint16_t frame_id = player_low_health_idle_cursor_frame(
                &normal_x_low_idle_cursor, profile);
            int frame_index = player_low_health_idle_frame_bank_index(
                PLAYER_HEALTH_CHARACTER_NORMAL_X, frame_id);
            if (frame_index >= 0) {
                fallback_single_frame = normal_x_low_idle_frames[frame_index];
                normal_x_low_idle_rendering = fallback_single_frame != NULL;
            }
        } else if (selected_character == CHARACTER_NORMAL_X && charging_buster && grounded &&
                   !shoot_active && !shoot_release_pending && !walking_state &&
                   !dash_animation) {
            // Keep the regular standing idle pose visible for every held charge value.
            if (idle_master && idle_loaded_count > 0) {
                base_sheet = idle_master;
                active_rect = &idle_frame_rects[idle_frame_index];
            }
        } else if ((shoot_active || shoot_release_pending) && grounded && !walking_state &&
                   !dash_animation) {
            if (selected_charge_ticks == BUSTER_CHARGE_MAX_TICKS && full_charge_master) {
                const ChargedShotFrame *frame = &full_shoot_frames[shoot_step];
                base_sheet = full_charge_master;
                active_rect = &frame->rect;
                charged_shot_origin_active = 1;
                charged_shot_origin_x = frame->origin_x;
                charged_shot_origin_y = frame->origin_y;
            } else if (selected_charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS &&
                       partial_charge_master) {
                base_sheet = partial_charge_master;
                active_rect = &shoot_frame_rects[partial_shoot_frame_indices[shoot_step]];
            } else if (shoot_master) {
                int f_idx = shoot_seq[shoot_step];
                base_sheet = shoot_master;
                active_rect = &shoot_frame_rects[f_idx];
            }
        } else if (!grounded && jump_fall_master && air_animation != AIR_ANIMATION_NONE) {
            base_sheet = jump_fall_master;
            active_rect = (air_animation == AIR_ANIMATION_JUMP)
                ? &jump_frame_rects[air_frame_index]
                : &fall_frame_rects[air_frame_index];
            src_y_offset = JUMP_FALL_ATLAS_SOURCE_Y;
        } else if (walking_state && normal_x_walk_sheet_available) {
            int seq_index = walk_frame_sequence[walk_animation_step];
            if (seq_index < 0 || seq_index >= WALK_ANIMATION_STEP_COUNT) {
                seq_index = walk_animation_step % WALK_ANIMATION_STEP_COUNT;
            }
            base_sheet = normal_x_walk_sheet;
            active_rect = &normal_x_walk_sheet_rects[seq_index];
        } else if ((dash_animation ||
                    (walking_state && !normal_x_walk_sheet_available) ||
                    (!grounded && !jump_fall_master && animation_moving)) &&
                   walk_loaded_count > 0) {
            if (walk_master) {
                base_sheet = walk_master;
                active_rect = &walk_frame_rects[walk_frame_index];
            } else {
                fallback_single_frame = walk_frames[walk_frame_index];
            }
        } else if ((grounded || !jump_fall_master) && idle_master && idle_loaded_count > 0 &&
                   (!animation_moving || (grounded && !walking_state && !dash_animation))) {
            base_sheet = idle_master;
            active_rect = &idle_frame_rects[idle_frame_index];
        }

        // Fourth Armor shooting uses the source-frame mapping while the draw
        // path applies one stable horizontal player anchor.
        int fourth_shoot_source_frame = -1;
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_buster_shoot_active) {
            fourth_shoot_source_frame = current_fourth_buster_source_frame(
                fourth_buster_shoot_animation, fourth_buster_shoot_step);
            fourth_buster_active_layers = find_fourth_buster_layer_frame(
                fourth_shoot_source_frame);
            fourth_buster_active_frame = find_fourth_buster_frame(
                fourth_shoot_source_frame);
        }

        sprite_t *fourth_supplied_shooting_sprite = NULL;
        const FourthArmorAtlasFrame *fourth_supplied_shooting_frame = NULL;
        const FourthArmorFullFrame *fourth_full_frame = NULL;
        sprite_t *fourth_full_frame_sprite = NULL;
        const SpritePoseDef *fourth_pl00_idle_pose = NULL;
#if FOURTH_ARMOR_FULL_FRAME_RENDERING
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            !fourth_buster_shoot_active) {
            fourth_full_frame = fourth_full_frame_for_state(
                fourth_animation, fourth_animation_step, fourth_frame_index);
            if (fourth_full_frame) {
                int full_frame_index = (int)(fourth_full_frame -
                                             fourth_armor_full_frames);
                if (full_frame_index >= 0 &&
                    full_frame_index < FOURTH_ARMOR_FULL_FRAME_COUNT) {
                    fourth_full_frame_sprite =
                        fourth_armor_full_frame_sprites[full_frame_index];
                }
            }
        }
#endif
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_armor_pl00_component_atlas &&
            !fourth_buster_shoot_active &&
            fourth_animation == FOURTH_ANIMATION_IDLE) {
            fourth_pl00_idle_pose = fourth_pl00_idle_pose_for_frame(
                fourth_frame_index);
        }
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_buster_shoot_active) {
            fourth_supplied_shooting_sprite = fourth_buster_shooting_sprite(
                fourth_buster_shoot_animation, fourth_buster_shoot_step);
            fourth_supplied_shooting_frame = fourth_buster_shooting_atlas_frame(
                fourth_buster_shoot_animation, fourth_buster_shoot_step);
        }

        // Standalone reconstructed poses are eligible only when their loaded
        // surface dimensions match the atlas metadata used for the crop.
        // Otherwise let the existing split-component/original-atlas fallback
        // render the pose instead of requesting texels outside the sprite.
        int fourth_supplied_shooting_dimensions_match =
            fourth_supplied_shooting_sprite &&
            fourth_supplied_shooting_frame &&
            fourth_supplied_shooting_sprite->width ==
                fourth_supplied_shooting_frame->width &&
            fourth_supplied_shooting_sprite->height ==
                fourth_supplied_shooting_frame->height;

        if (death_active) {
            /* The PS1 death state takes the player draw path exclusively;
             * do not let a stale wall, attack, or armor pose reappear after
             * the player has been hidden. */
            wall_x_rendering = 0;
            wall_rendering = 0;
            wall_x_frame = NULL;
            wall_zero_frame = NULL;
            base_sheet = NULL;
            active_rect = NULL;
            normal_x_attack_rendering = 0;
            fourth_active_frame = NULL;
            fourth_buster_active_layers = NULL;
            fourth_buster_active_frame = NULL;
            fourth_supplied_shooting_sprite = NULL;
            fourth_supplied_shooting_frame = NULL;
            fourth_full_frame = NULL;
            fourth_full_frame_sprite = NULL;
            fourth_pl00_idle_pose = NULL;
        }

#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        if (death_active || damage_rendering) {
            const bool death_pose = death_rendering;
            const uint8_t presentation_hurt_type = death_pose
                ? 1u : player_damage_reaction.hurt_type;
            const uint8_t presentation_step = death_pose
                ? player_death_sequence.player_animation_step
                : player_damage_reaction.animation_step;
            const uint8_t presentation_frame = death_pose
                ? player_death_sequence_player_frame_id(&player_death_sequence)
                : player_damage_reaction_frame_id(&player_damage_reaction);
            g6_damage_log_presentation(
                selected_character, &player_damage_reaction, death_active,
                death_pose, presentation_frame, presentation_hurt_type,
                presentation_step,
                death_pose ? (fallback_single_frame ? "death_fallback"
                                                    : "death_hidden")
                           : (fallback_single_frame ? "damage_fallback"
                                                    : "damage_flash_or_missing"),
                fallback_single_frame);
        }
#endif

#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_buster_shoot_active) {
            int diagnostic_path = fourth_supplied_shooting_dimensions_match
                ? 1
                : fourth_buster_active_layers && fourth_buster_active_frame &&
                    fourth_buster_active_layers->before_sprite &&
                    fourth_buster_active_layers->after_sprite
                    ? 2
                    : fourth_armor_atlas_frame_is_valid(
                        fourth_active_frame, fourth_armor_master)
                        ? 3 : 0;
            if (fourth_buster_shoot_animation != fourth_shoot_diag_animation ||
                fourth_buster_shoot_step != fourth_shoot_diag_step ||
                fourth_shoot_source_frame != fourth_shoot_diag_source_frame ||
                facing_left != fourth_shoot_diag_facing_left ||
                diagnostic_path != fourth_shoot_diag_path) {
                const char *animation_name = NULL;
                if (fourth_buster_shoot_animation == 0x58) {
                    animation_name = "58";
                } else if (fourth_buster_shoot_animation == 0x5A) {
                    animation_name = "5a";
                } else if (fourth_buster_shoot_animation == 0x5B) {
                    animation_name = "5b";
                }
                char asset_path[128] = "<unsupported>";
                if (animation_name && fourth_shoot_source_frame >= 0) {
                    snprintf(asset_path, sizeof(asset_path),
                             "rom:/X/Fourth Armor/shooting_corrected/"
                             "animation_%s/step_%02d_frame_%03d.sprite",
                             animation_name, fourth_buster_shoot_step,
                             fourth_shoot_source_frame);
                }
                int actual_width = fourth_supplied_shooting_sprite
                    ? fourth_supplied_shooting_sprite->width : 0;
                int actual_height = fourth_supplied_shooting_sprite
                    ? fourth_supplied_shooting_sprite->height : 0;
                int expected_width = fourth_supplied_shooting_frame
                    ? fourth_supplied_shooting_frame->width : 0;
                int expected_height = fourth_supplied_shooting_frame
                    ? fourth_supplied_shooting_frame->height : 0;
                const char *path_name = diagnostic_path == 1
                    ? "complete"
                    : diagnostic_path == 2
                        ? "legacy-layers-components"
                        : diagnostic_path == 3
                            ? "legacy-atlas" : "none";
                debugf("fourth shooting diagnostic: animation=0x%02X "
                       "step=%d source=%d asset=%s load=%s actual=%dx%d "
                       "expected=%dx%d facing=%s flip=%d path=%s\n",
                       fourth_buster_shoot_animation,
                       fourth_buster_shoot_step,
                       fourth_shoot_source_frame,
                       asset_path,
                       fourth_supplied_shooting_sprite ? "ok" : "failed",
                       actual_width, actual_height,
                       expected_width, expected_height,
                       facing_left ? "left" : "right", flip_x, path_name);
                fourth_shoot_diag_animation = fourth_buster_shoot_animation;
                fourth_shoot_diag_step = fourth_buster_shoot_step;
                fourth_shoot_diag_source_frame = fourth_shoot_source_frame;
                fourth_shoot_diag_facing_left = facing_left;
                fourth_shoot_diag_path = diagnostic_path;
            }
        } else {
            fourth_shoot_diag_animation = -1;
            fourth_shoot_diag_step = -1;
            fourth_shoot_diag_source_frame = -1;
            fourth_shoot_diag_facing_left = -1;
            fourth_shoot_diag_path = -1;
        }
#endif

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            const SpritePoseDef *diagnostic_pose =
                &fourth_armor_pl00_sprite_set.poses[0];
            draw_fourth_component_diagnostic(
                &player_render_queue,
                &fourth_armor_pl00_sprite_set,
                fourth_armor_pl00_component_atlas,
                diagnostic_pose,
                FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_POSE_COMPONENT,
                player_x + player_width / 2,
                player_y + player_height,
                facing_left);
        } else
#endif
        if (wall_x_rendering && wall_x_sheet && wall_x_frame) {
            SpriteRect wall_rect = {
                wall_x_frame->x,
                wall_x_frame->y,
                wall_x_frame->width,
                wall_x_frame->height,
            };
            int origin_x = flip_x
                ? wall_x_frame->width - wall_x_frame->anchor_x
                : wall_x_frame->anchor_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height - wall_x_frame->anchor_y;
            queue_player_sprite_crop(
                &player_render_queue, wall_x_sheet, &wall_rect, 0,
                draw_x, draw_y, flip_x);
        } else if (fourth_full_frame && fourth_full_frame_sprite) {
            int origin_x = flip_x && fourth_full_frame->mirror_origin_x
                ? fourth_full_frame->width - fourth_full_frame->origin_x
                : fourth_full_frame->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_full_frame->foot_anchor_y;
            SpriteRect full_frame_rect = {
                0, 0, fourth_full_frame->width, fourth_full_frame->height,
            };
            queue_player_sprite_crop(
                &player_render_queue, fourth_full_frame_sprite,
                &full_frame_rect, 0, draw_x, draw_y, flip_x);
        } else if (fourth_pl00_idle_pose) {
            draw_component_pose(
                &player_render_queue,
                &fourth_armor_pl00_sprite_set,
                fourth_armor_pl00_component_atlas,
                fourth_pl00_idle_pose,
                player_x + player_width / 2,
                player_y + player_height,
                facing_left);
        } else if (fourth_supplied_shooting_dimensions_match) {
            // The supplied frame is a complete Fourth Armor pose. Preserve
            // its native canvas and extracted anchor on the player ground
            // anchor. The per-frame anchor is important for the wider and
            // taller 0x5B shooting poses.
            int origin_x = (flip_x &&
                            fourth_supplied_shooting_frame->mirror_origin_x)
                ? fourth_supplied_shooting_frame->width -
                    fourth_supplied_shooting_frame->origin_x
                : fourth_supplied_shooting_frame->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_supplied_shooting_frame->origin_y;
            SpriteRect supplied_rect = {
                0, 0, fourth_supplied_shooting_frame->width,
                fourth_supplied_shooting_frame->height,
            };
            queue_player_sprite_crop(
                &player_render_queue, fourth_supplied_shooting_sprite,
                &supplied_rect, 0, draw_x, draw_y, flip_x);
        } else if (fourth_buster_active_layers && fourth_buster_active_frame &&
            fourth_buster_active_layers->before_sprite &&
            fourth_buster_active_layers->after_sprite) {
            int origin_x = (flip_x &&
                            fourth_buster_active_layers->mirror_origin_x)
                ? fourth_buster_active_layers->width -
                    fourth_buster_active_layers->origin_x
                : fourth_buster_active_layers->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_buster_active_layers->origin_y;
            SpriteRect layer_rect = {
                0, 0, fourth_buster_active_layers->width,
                fourth_buster_active_layers->height,
            };
            blit_sprite_crop(fourth_buster_active_layers->before_sprite,
                             &layer_rect, 0, draw_x, draw_y, flip_x);
            draw_fourth_buster_components(
                fourth_buster_active_frame,
                player_x + player_width / 2,
                player_y + player_height,
                facing_left);
            blit_sprite_crop(fourth_buster_active_layers->after_sprite,
                             &layer_rect, 0, draw_x, draw_y, flip_x);
        } else if (fourth_armor_atlas_frame_is_valid(
                       fourth_active_frame, fourth_armor_master)) {
            SpriteRect fourth_rect = {
                fourth_active_frame->x,
                fourth_active_frame->y,
                fourth_active_frame->width,
                fourth_active_frame->height,
            };
            int origin_x = flip_x && fourth_active_frame->mirror_origin_x
                    ? fourth_active_frame->width - fourth_active_frame->origin_x
                    : fourth_active_frame->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_active_frame->origin_y;
            if (fourth_buster_shoot_active) {
                /* Keep the special buster fallback immediate in this stage. */
                blit_sprite_crop(fourth_armor_master, &fourth_rect, 0,
                                 draw_x, draw_y, flip_x);
            } else {
                queue_player_sprite_crop(
                    &player_render_queue, fourth_armor_master, &fourth_rect,
                    0, draw_x, draw_y, flip_x);
            }
        } else if (base_sheet && active_rect) {
            // Existing Normal X rendering path remains unchanged.
            int draw_x;
            int draw_y;
            if (charged_shot_origin_active) {
                int origin_x = charged_shot_origin_x;
                if (flip_x) {
                    origin_x = active_rect->width - origin_x;
                }
                draw_x = player_x + player_width / 2 - origin_x;
                draw_y = player_y + player_height - charged_shot_origin_y;
            } else {
                draw_x = player_x + (player_width - active_rect->width) / 2;
                draw_y = player_y + player_height - active_rect->height;
            }
            if (base_sheet == shoot_master || base_sheet == dash_master ||
                base_sheet == partial_charge_master || base_sheet == full_charge_master ||
                base_sheet == charge_idle_master) {
                // Use the sprite-aware blitter for cropped sprite-atlas poses.
                rdpq_set_mode_standard();
                rdpq_mode_alphacompare(1);
                rdpq_sprite_blit(base_sheet, draw_x, draw_y, &(rdpq_blitparms_t){
                    .s0     = active_rect->x,
                    .t0     = active_rect->y,
                    .width  = active_rect->width,
                    .height = active_rect->height,
                    .flip_x = flip_x,
                });
            } else {
                if (selected_character == CHARACTER_NORMAL_X) {
                    queue_player_sprite_crop(
                        &player_render_queue, base_sheet, active_rect,
                        src_y_offset, draw_x, draw_y, flip_x);
                } else {
                    blit_sprite_crop(base_sheet, active_rect, src_y_offset,
                                     draw_x, draw_y, flip_x);
                }
            }

            // 2. Layer active Fourth Armor pieces over the exact same pose & position.
            draw_fourth_armor_overlays(
                armor_leg_sheet, armor_body_sheet,
                armor_head_sheet, armor_arm_sheet,
                &armor_flags, active_rect, src_y_offset, draw_x, draw_y, flip_x
            );
        } else if (fallback_single_frame) {
            int draw_x;
            int draw_y;
            int walk_shoot_visible = selected_character == CHARACTER_NORMAL_X &&
                normal_x_walk_shoot_active && normal_x_walk_shoot_available;
            const SpriteRect *walk_shoot_rect = NULL;
            if (damage_rendering && selected_character == CHARACTER_NORMAL_X) {
                int origin_x;
                int origin_y;
                if (player_damage_reaction_origin_at(
                        player_damage_reaction.character_id,
                        player_damage_reaction.hurt_type,
                        player_damage_reaction.animation_step,
                        &origin_x, &origin_y)) {
                    origin_x = player_damage_reaction_mirrored_origin_x(
                        fallback_single_frame->width, origin_x, flip_x);
                    draw_x = player_x + player_width / 2 - origin_x;
                    draw_y = player_y + player_height - origin_y;
                } else {
                    /* Frame-specific descriptor evidence remains blocked for
                     * the restored non-canvas crops. Preserve their existing
                     * placement until source-backed origins are established. */
                    draw_x = player_x +
                        (player_width - fallback_single_frame->width) / 2;
                    draw_y = player_y + player_height -
                        fallback_single_frame->height;
                }
            } else if (damage_rendering || death_rendering) {
                draw_x = player_x +
                    (player_width - fallback_single_frame->width) / 2;
                draw_y = player_y + player_height - fallback_single_frame->height;
            } else if (normal_x_attack_rendering) {
                int origin_x = normal_x_attack_origin_x;
                if (flip_x) {
                    origin_x = fallback_single_frame->width - origin_x;
                }
                draw_x = player_x + player_width / 2 - origin_x;
                draw_y = player_y + player_height -
                    normal_x_attack_origin_y;
            } else if (wall_rendering && wall_zero_frame) {
                int origin_x = flip_x
                    ? wall_zero_frame->width - wall_zero_frame->anchor_x
                    : wall_zero_frame->anchor_x;
                draw_x = player_x + player_width / 2 - origin_x;
                draw_y = player_y + player_height - wall_zero_frame->anchor_y;
            } else if (walk_shoot_visible) {
                int frame_index = normal_x_walk_shoot_starting
                    ? normal_x_walk_shoot_start_frame_indices[
                        normal_x_walk_shoot_start_step]
                    : normal_x_walk_shoot_loop_frame_indices[
                        normal_x_walk_shoot_loop_step];
                walk_shoot_rect = &normal_x_walk_shoot_visible_rects[frame_index];
                draw_x = flip_x
                    ? player_x + player_width -
                        normal_x_walk_shoot_anchor_x[frame_index] -
                        walk_shoot_rect->width
                    : player_x + normal_x_walk_shoot_anchor_x[frame_index];
                draw_y = player_y + normal_x_walk_shoot_anchor_y[frame_index] +
                    NORMAL_X_WALK_SHOOT_VERTICAL_REGISTRATION_CORRECTION;
            } else if (normal_x_low_idle_rendering ||
                       fourth_low_idle_rendering || zero_low_idle_active) {
                uint8_t character_id = selected_character == CHARACTER_ZERO
                    ? PLAYER_HEALTH_CHARACTER_ZERO
                    : selected_character == CHARACTER_FOURTH_ARMOR
                        ? PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR
                        : PLAYER_HEALTH_CHARACTER_NORMAL_X;
                uint16_t frame_id;
                if (character_id == PLAYER_HEALTH_CHARACTER_ZERO) {
                    const player_low_health_idle_profile_t *profile =
                        player_low_health_idle_profile(character_id);
                    frame_id = player_low_health_idle_cursor_frame(
                        &zero_low_idle_cursor, profile);
                } else if (character_id == PLAYER_HEALTH_CHARACTER_FOURTH_ARMOR) {
                    frame_id = fourth_low_idle_frame_id;
                } else {
                    const player_low_health_idle_profile_t *profile =
                        player_low_health_idle_profile(character_id);
                    frame_id = player_low_health_idle_cursor_frame(
                        &normal_x_low_idle_cursor, profile);
                }
                int origin_x;
                int origin_y;
                if (player_low_health_idle_origin(
                        character_id, frame_id, &origin_x, &origin_y)) {
                    origin_x = player_low_health_idle_mirrored_origin_x(
                        character_id, frame_id,
                        fallback_single_frame->width, flip_x);
                    draw_x = player_x + player_width / 2 - origin_x;
                    draw_y = player_y + player_height - origin_y;
                } else {
                    draw_x = player_x +
                        (player_width - fallback_single_frame->width) / 2;
                    draw_y = player_y + player_height -
                        fallback_single_frame->height;
                }
            } else if (zero_dash_rendering) {
                const ZeroDashFrameBounds *bounds =
                    &zero_dash_frame_bounds[zero_frame_id - ZERO_DASH_FRAME_FIRST];
                int canvas_left = player_x + (player_width - 64) / 2;
                int world_origin_x = canvas_left + ZERO_SABER_BASE_CANVAS_ORIGIN_X;
                int world_origin_y = player_y + player_height - 64 + ZERO_SABER_CANVAS_ORIGIN_Y;
                draw_x = world_origin_x + (flip_x ? -bounds->max_x : bounds->min_x);
                draw_y = world_origin_y + bounds->min_y;
            } else if (zero_saber_rendering) {
                draw_x = player_x + (player_width - 64) / 2 + ZERO_SABER_BASE_CANVAS_ORIGIN_X
                         - ZERO_SABER_CANVAS_ORIGIN_X;
                draw_y = player_y + player_height -
                    (zero_saber_state.animation_index >= 3 ? 88 : 64);
            } else {
                draw_x = player_x + (player_width - fallback_single_frame->width) / 2;
                draw_y = player_y + player_height - fallback_single_frame->height;
                // PL01 uses origin (24,40) on both canvases. The 64x64
                // sprite is flipped when Zero faces right, moving its origin
                // to X=40; shift it back to the saber anchor at X=24.
                if (selected_character == CHARACTER_ZERO && !facing_left) {
                    draw_x -= 64 - 2 * ZERO_SABER_BASE_CANVAS_ORIGIN_X;
                }
            }
            if (!zero_saber_rendering && selected_character == CHARACTER_ZERO &&
                zero_frame_id >= 29 && zero_frame_id <= 32) {
                draw_y -= 32;
            }
            if (wall_rendering && wall_zero_frame) {
                queue_zero_sprite_full(
                    &player_render_queue, fallback_single_frame,
                    draw_x, draw_y, flip_x);
            } else if (normal_x_attack_rendering) {
                queue_normal_x_sprite_full(
                    &player_render_queue, fallback_single_frame,
                    draw_x, draw_y, flip_x);
            } else if (walk_shoot_visible) {
                if (selected_character == CHARACTER_NORMAL_X) {
                    queue_player_sprite_crop(
                        &player_render_queue, fallback_single_frame,
                        walk_shoot_rect, 0, draw_x, draw_y, flip_x);
                } else {
                    blit_sprite_crop(fallback_single_frame, walk_shoot_rect,
                                     0, draw_x, draw_y, flip_x);
                }
            } else {
                if (selected_character == CHARACTER_NORMAL_X) {
                    queue_normal_x_sprite_full(
                        &player_render_queue, fallback_single_frame,
                        draw_x, draw_y, flip_x);
                } else if (selected_character == CHARACTER_ZERO) {
                    queue_zero_sprite_full(
                        &player_render_queue, fallback_single_frame,
                        draw_x, draw_y, flip_x);
                } else {
                    rdpq_sprite_blit(fallback_single_frame, draw_x, draw_y,
                                     &(rdpq_blitparms_t){
                                         .flip_x = flip_x,
                                     });
                }
            }
            if (!zero_saber_rendering && selected_character == CHARACTER_ZERO &&
                zero_frame_id >= 29 && zero_frame_id <= 32) {
                sprite_t *lower = zero_movement_lower_frames[zero_frame_id - 29];
                if (lower) {
                    queue_zero_sprite_full(
                        &player_render_queue, lower, draw_x, draw_y + 64,
                        flip_x);
                }
            }
        }

#if PLAYER_RENDER_QUEUE_BUCKET_TEST
        /*
         * Controlled ordering overlay. Each pair overlaps at one location:
         *   x=24:  group 0, priority 7 before priority 0
         *   x=96:  group 1 versus group 0 using slots 4 versus 3
         *   x=168: group 3 versus group 2 using slots 6 versus 5
         *   x=240: same group/priority, submission order must win
         *
         * The two existing walk-shoot frames make the winning item visible.
         * This block is compiled out of the default fixed-order build.
         */
        if (selected_character == CHARACTER_NORMAL_X &&
            normal_x_walk_shoot_available) {
            typedef struct {
                uint8_t sprite_index;
                uint8_t group;
                uint8_t priority;
                int x;
                int y;
            } BucketTestItem;
            static const BucketTestItem bucket_test_items[] = {
                { 0, 0, 7, 24, 24 },
                { 1, 0, 0, 32, 24 },
                { 1, 1, 0, 96, 24 },
                { 0, 0, 0, 104, 24 },
                { 1, 3, 0, 168, 24 },
                { 0, 2, 0, 176, 24 },
                { 0, 1, 2, 240, 24 },
                { 1, 1, 2, 248, 24 },
            };
            const uint16_t expected_count =
                render_queue_count(&player_render_queue) +
                (uint16_t)(sizeof(bucket_test_items) /
                           sizeof(bucket_test_items[0]));

            for (size_t i = 0; i < sizeof(bucket_test_items) /
                                      sizeof(bucket_test_items[0]); i++) {
                const BucketTestItem *test_item =
                    &bucket_test_items[i];
                render_queue_order_t order = {
                    .group = test_item->group,
                    .priority = test_item->priority,
                    .fixed_ot_slot = -1,
                    .object_id = 0x7E,
                    .piece_serial = (uint16_t)i,
                    .category = RENDER_QUEUE_CATEGORY_CHARACTER,
                };
                submit_player_sprite_full_with_order(
                    &player_render_queue, &order,
                    normal_x_walk_shoot_frames[test_item->sprite_index],
                    test_item->x, test_item->y, false);
            }

            if (render_queue_count(&player_render_queue) != expected_count) {
                debugf("bucket test: command count mismatch\n");
            }
        }
#endif

        if (zero_saber_weapon_sprite) {
            int draw_x = player_x + (player_width - 64) / 2 + ZERO_SABER_BASE_CANVAS_ORIGIN_X
                         - ZERO_SABER_CANVAS_ORIGIN_X;
            int draw_y = player_y + player_height - 64;
            queue_zero_sprite_full(
                &player_render_queue, zero_saber_weapon_sprite,
                draw_x, draw_y, flip_x);
        }

        if (selected_character == CHARACTER_NORMAL_X) {
            /*
             * No projectile-specific PS1 ordering metadata is available yet.
             * Use the same bucket as Normal X and submit after the character;
             * stable serial order preserves the existing character-before-
             * projectile relationship while retaining each effect/body pair.
             */
            draw_normal_x_projectiles(
                &player_render_queue,
                normal_x_projectiles,
                normal_x_buster_frames,
                normal_x_mid_projectile_frames,
                normal_x_mid_muzzle_frames,
                normal_x_full_projectile_frames,
                normal_x_full_ring_frames,
                camera_world_x, camera_world_y);
        }
        }

        if (!stage_ready_production_render_diag_suppress_subsequent()) {
            render_queue_flush(&player_render_queue, emit_player_render_item, NULL);
        }
        stage_ready_production_render_diag_boundary(
            "after_player_beam_queue");
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_diag_render_boundary(
            "after_player_queue", &stage_entry, &stage_ready,
            &stage_entry_beam, st00_renderer_ready, player_x_fp, player_y_fp,
            st00_camera.world_x, st00_camera.world_y,
            render_queue_count(&player_render_queue));
#endif
#if G6_PLAYER_DAMAGE_DIAGNOSTICS
        g6_damage_log_hurt_no_submission();
#endif

#if STAGE_LOADING_ENABLED
#if STAGE_SUBSTAGE == 0 && STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        if (st00_renderer_ready &&
            !stage_enemy_framebuffer_diagnostic_skip_post_player()) {
#else
        if (st00_renderer_ready &&
            !stage_ready_production_render_diag_suppress_subsequent()) {
#endif
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING || \
    STAGE_RENDERER_DIAGNOSTIC_PATH
            stage_renderer_draw_phase_diagnostic(
                ST00_RENDERER_HANDLE, STAGE_RENDER_PHASE_POST_PLAYER,
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
                frame_duration_us);
#else
                0);
#endif
#else
            stage_renderer_draw_phase(
                ST00_RENDERER_HANDLE, STAGE_RENDER_PHASE_POST_PLAYER);
#endif
        }
#endif
        stage_ready_production_render_diag_boundary("after_post_player");

#if STAGE_READY_PRESENTATION_ENABLED
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_diag_render_boundary(
            "stage_complete_before_ready", &stage_entry, &stage_ready,
            &stage_entry_beam, st00_renderer_ready, player_x_fp, player_y_fp,
            st00_camera.world_x, st00_camera.world_y,
            render_queue_count(&player_render_queue));
        stage_ready_diag_render_boundary(
            "ready_begin", &stage_entry, &stage_ready, &stage_entry_beam,
            st00_renderer_ready, player_x_fp, player_y_fp,
            st00_camera.world_x, st00_camera.world_y,
            render_queue_count(&player_render_queue));
#endif
        stage_ready_draw(&stage_ready);
#if STAGE_READY_RUNTIME_DIAGNOSTIC
        stage_ready_diag_render_boundary(
            "ready_end", &stage_entry, &stage_ready, &stage_entry_beam,
            st00_renderer_ready, player_x_fp, player_y_fp,
            st00_camera.world_x, st00_camera.world_y,
            render_queue_count(&player_render_queue));
#endif
#endif
        stage_ready_production_render_diag_boundary(
            "after_ready_post_player");

#if STAGE_LOADING_ENABLED
        if (st00_renderer_ready &&
            !stage_ready_production_render_diag_suppress_subsequent()) {
#if STAGE_SUBSTAGE == 0
            stage_searchlight_draw_lane(
                &st00_searchlight, STAGE_SEARCHLIGHT_ORDERING_SLOT_3);
#endif
            /* The stage post-player phase can contain opaque/dynamic tiles
             * covering the destroyed core region.  Submit combat feedback
             * after that phase and after the character queue so effects cannot
             * be overwritten by the stage's CI4 draw state. */
            draw_stage_combat_effects(&combat_effects,
                                      stage_core_blast_frames,
                                      stage_core_smoke_frames,
                                      camera_world_x, camera_world_y);
            draw_stage_rejection_feedback(
                &rejection_effects, stage_core_rejection_frames,
                camera_world_x, camera_world_y);
            draw_player_death_orbs(
                &player_death_sequence,
                player_death_orb_sprites[
                    player_health_character(&player_health) ==
                        PLAYER_HEALTH_CHARACTER_ZERO ? 1 : 0],
                player_health_character(&player_health) ==
                    PLAYER_HEALTH_CHARACTER_ZERO ? 1 : 0,
                camera_world_x, camera_world_y);
#if STAGE_CORE_PALETTE_SILHOUETTE_ENABLED
            draw_stage_core_damage_flash(&st00_objects, ST00_RENDERER_HANDLE);
#endif
#if STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC && STAGE_SUBSTAGE == 0
            stage_searchlight_draw_record_id_diagnostic(&st00_searchlight);
#endif
#if STAGE_GLASS_BLEND_DIAGNOSTIC && STAGE_SUBSTAGE == 0
            stage_glass_blend_diagnostic_draw_overlay(
                ST00_RENDERER_HANDLE,
#if STAGE_RENDERER_FRAME_PROFILING
                TICKS_TO_US(TICKS_DISTANCE(
                    frame_processing_start_ticks, TICKS_READ()))
#else
                0
#endif
            );
#endif
        }
#endif
#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
        if (fourth_component_diagnostic_active) {
            debugf("fourth component diagnostic: submitted=%u immediate=%u "
                   "emitted=%u final_queue_count=%u\n",
                   (unsigned)fourth_component_diagnostic_submitted,
                   (unsigned)fourth_component_diagnostic_immediate,
                   (unsigned)fourth_component_diagnostic_emitted,
                   (unsigned)render_queue_count(&player_render_queue));
            fourth_component_diagnostic_active = 0;
        }
#endif

        if (!stage_ready_production_render_diag_suppress_subsequent()) {
            player_health_hud_runtime_draw(
                &player_health_hud_runtime, &player_health);
            /* PS1 addPrims prepends HUD primitives to the ordering table:
             * func_80024E70 calls the life digit before the health frame, but
             * the life digit executes on top.  N64 submits immediately, so
             * preserve that visible ordering by drawing the life digit last. */
            player_lives_hud_runtime_draw(
                &player_lives_hud_runtime, &death_retry);
        }
        stage_ready_production_render_diag_boundary("after_effects_hud");

#if STAGE_READY_RENDER_ISOLATION_DIAGNOSTIC && STAGE_READY_PRESENTATION_ENABLED
        /* Phase 6N only: overlay the actual packaged READY sprites after the
         * complete normal frame.  The diagnostic clears the framebuffer for
         * isolated cases internally; production builds compile this call out. */
        stage_ready_render_isolation_draw(
            stage_ready_blue_sprites, stage_ready_shadow_sprites,
            display_vblank_count);
#endif
#if STAGE_READY_TEXTURE_PACKAGING_DIAGNOSTIC && STAGE_READY_PRESENTATION_ENABLED
        stage_ready_render_packaging_draw(
            stage_ready_blue_sprites, stage_ready_packaging_standard_sprites,
            stage_ready_packaging_known_good_sprite, display_vblank_count);
#endif
#if STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC && STAGE_READY_PRESENTATION_ENABLED
        stage_ready_render_palette_isolation_draw(
            stage_ready_blue_sprites, stage_ready_shadow_sprites,
            display_vblank_count);
#endif

        rdpq_detach_show();
#if STAGE_READY_PALETTE_ISOLATION_DIAGNOSTIC && STAGE_READY_PRESENTATION_ENABLED
        if ((display_vblank_count % 60u) == 0u) {
            debugf("readyviso: display_submission outer=%u api=rdpq_detach_show "
                   "completed=1\n", (unsigned)display_vblank_count);
        }
#endif
#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0 && \
    STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
        stage_enemy_framebuffer_diagnostic_end_frame();
#endif
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        if (st00_renderer_ready) {
            stage_renderer_integrity_report_deferred();
        }
#endif
#if STAGE_LOADING_ENABLED && STAGE_RENDERER_FRAME_PROFILING
        if (st00_renderer_ready) {
            uint32_t frame_processing_us = TICKS_TO_US(TICKS_DISTANCE(
                frame_processing_start_ticks, TICKS_READ()));
            stage_renderer_profile_record_frame_timing(
                ST00_RENDERER_HANDLE, framebuffer_acquisition_us,
                frame_processing_us);
#if STAGE_RENDERER_BENCHMARK && HARDWARE_BUDGET_DIAGNOSTIC
            if (frame_benchmark_active) {
                hardware_budget_diagnostic_frame_end(
                    stage_renderer_benchmark_workload_name(
                        frame_benchmark_workload),
                    frame_benchmark_measurement,
                    simulation_vblank_count, display_vblank_count,
                    frame_processing_us, framebuffer_acquisition_us,
                    frame_duration_us, simulation_ticks);
            }
#endif
        }
#endif
#if STAGE_RENDERER_BENCHMARK && STAGE_LOADING_ENABLED
        if (st00_renderer_ready &&
            stage_renderer_benchmark_frame <
                STAGE_RENDERER_BENCHMARK_TOTAL_FRAMES) {
            stage_renderer_benchmark_frame++;
        }
#endif
#if GAMEPLAY_CLOCK_TRACE
        gameplay_clock_trace_flush_if_ready(gameplay_clock_frame,
                                            display_vblank_count);
#endif
        if (!startup_first_playable_frame_reported) {
            startup_first_playable_frame_reported = true;
#if MMX4_STARTUP_PROFILE
            debugf("startup-profile: total_start_to_first_playable_frame_us=%u "
                   "selected_character=%s\n",
                   (unsigned)TICKS_TO_US(TICKS_DISTANCE(
                       startup_start_ticks, TICKS_READ())),
                   selected_character == CHARACTER_ZERO ? "zero" : "normal_x");
#endif
        }
    }
}
