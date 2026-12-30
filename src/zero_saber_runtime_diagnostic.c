#include "zero_saber_runtime_diagnostic.h"

#include <libdragon.h>

#include "stage_objects.h"

#ifndef ZERO_SABER_RUNTIME_DIAGNOSTIC
#define ZERO_SABER_RUNTIME_DIAGNOSTIC 0
#endif

#if ZERO_SABER_RUNTIME_DIAGNOSTIC
typedef struct {
    bool active;
    uint32_t outer_frame;
    uint32_t simulation_tick;
    uint32_t simulation_vblank;
    uint8_t attack_id;
    uint8_t saber_event;
    uint32_t token;
    bool player_facing_left;
} zero_saber_runtime_diagnostic_context_t;

static zero_saber_runtime_diagnostic_context_t diagnostic_context;

static uint8_t player_event_for_state(const zero_saber_state_t *state)
{
    const int *durations;
    const uint8_t *events;
    int count;

    if (!state || state->animation_index < 0 ||
        state->animation_index >= ZERO_SABER_ANIMATION_COUNT) {
        return 0;
    }
    zero_saber_player_timing(state->animation_index, &durations, &events,
                             &count);
    (void)durations;
    if (state->step < 0 || state->step >= count) {
        return 0;
    }
    return events[state->step];
}

static uint8_t derived_event_for_state(const zero_saber_state_t *state)
{
    stage_zero_saber_attack_t saber;

    if (!state || !state->weapon_active ||
        !stage_zero_saber_attack_for_step(
            state->weapon_animation_index, state->weapon_step,
            state->slash_instance, &saber)) {
        return 0;
    }
    return saber.event;
}

void zero_saber_runtime_diagnostic_begin(
    uint32_t outer_frame, uint32_t simulation_tick, uint32_t simulation_vblank,
    const zero_saber_state_t *state, int player_x, int player_y,
    bool facing_left, uint8_t saber_event, const combat_attack_t *attack)
{
    combat_box_t attack_world;

    if (!state || !attack) {
        return;
    }
    attack_world = combat_world_box(
        attack->x, attack->y, attack->local_box, attack->facing_left);
    diagnostic_context = (zero_saber_runtime_diagnostic_context_t){
        .active = true,
        .outer_frame = outer_frame,
        .simulation_tick = simulation_tick,
        .simulation_vblank = simulation_vblank,
        .attack_id = attack->weapon_id,
        .saber_event = saber_event,
        .token = attack->token,
        .player_facing_left = facing_left,
    };
    debugf("ZSB_TIMING pre outer=%u tick=%u vblank=%u attack=0x%02X "
           "player_anim=0x%02X player_frame=%d player_step=%d "
           "player_event=0x%02X saber_step_before=%d weapon_active=1 "
           "event=%u origin=(%d,%d) player_facing_left=%d "
           "combat_facing_left=%d local=(%d,%d,%u,%u) "
           "world=(%d,%d,%u,%u) token=0x%08X "
           "ps1_order=player>weapon>target n64_order=target>advance\n",
           (unsigned)outer_frame, (unsigned)simulation_tick,
           (unsigned)simulation_vblank, attack->weapon_id,
           zero_saber_animation_ids[state->animation_index],
           state->step, state->step, player_event_for_state(state),
           state->weapon_step, (unsigned)saber_event, player_x, player_y,
           facing_left ? 1 : 0, attack->facing_left ? 1 : 0,
           attack->local_box.x, attack->local_box.y,
           (unsigned)attack->local_box.width,
           (unsigned)attack->local_box.height, attack_world.x,
           attack_world.y, (unsigned)attack_world.width,
           (unsigned)attack_world.height, (unsigned)attack->token);
}

void zero_saber_runtime_diagnostic_after_advance(
    const zero_saber_state_t *state)
{
    if (!diagnostic_context.active || !state) {
        return;
    }
    debugf("ZSB_TIMING post outer=%u tick=%u vblank=%u attack=0x%02X "
           "player_anim=0x%02X player_frame=%d player_step=%d "
           "player_event=0x%02X saber_step_after=%d weapon_active=%d "
           "event_after=%u slash=0x%08X\n",
           (unsigned)diagnostic_context.outer_frame,
           (unsigned)diagnostic_context.simulation_tick,
           (unsigned)diagnostic_context.simulation_vblank,
           diagnostic_context.attack_id,
           zero_saber_animation_ids[state->animation_index], state->step,
           state->step, player_event_for_state(state), state->weapon_step,
           state->weapon_active ? 1 : 0,
           (unsigned)derived_event_for_state(state),
           (unsigned)state->slash_instance);
    diagnostic_context.active = false;
}

void zero_saber_runtime_diagnostic_target(
    const char *target_kind, uint32_t target_index,
    const combat_attack_t *attack, const combat_hurtbox_t *target,
    int damage_lookup, combat_hit_result_t result, int hp_before, int hp_after,
    bool had_last_hit_token, uint32_t last_hit_token_before)
{
    combat_box_t attack_world;
    combat_box_t target_world;
    bool overlap;
    bool repeated;
    const char *reason;

    if (!diagnostic_context.active || !target_kind || !attack || !target) {
        return;
    }
    attack_world = combat_world_box(
        attack->x, attack->y, attack->local_box, attack->facing_left);
    target_world = combat_world_box(
        target->x, target->y, target->local_box, false);
    overlap = combat_boxes_overlap(attack_world, target_world);
    repeated = overlap && damage_lookup > 0 && had_last_hit_token &&
        last_hit_token_before == attack->token;
    if (!overlap) {
        reason = "geometric_miss";
    } else if (damage_lookup == 0) {
        reason = "target_immunity";
    } else if (repeated || result == COMBAT_HIT_REJECTED) {
        reason = "repeated_hit_rejection";
    } else if (hp_after < hp_before) {
        reason = "damage_applied";
    } else {
        reason = "no_effect";
    }
    debugf("ZSB_TARGET outer=%u tick=%u attack=0x%02X event=%u target=%s[%u] "
           "origin=(%d,%d) player_facing_left=%d combat_facing_left=%d "
           "attack_box=(%d,%d,%u,%u) "
           "hurtbox=(%d,%d,%u,%u) overlap=%d damage_lookup=%d immune=%d "
           "token=0x%08X last_token=0x%08X had_last=%d repeated=%d "
           "result=%d rejected=%d damage_applied=%d hp=%d->%d reason=%s\n",
           (unsigned)diagnostic_context.outer_frame,
           (unsigned)diagnostic_context.simulation_tick,
           attack->weapon_id, (unsigned)diagnostic_context.saber_event,
           target_kind, (unsigned)target_index, attack->x, attack->y,
           diagnostic_context.player_facing_left ? 1 : 0,
           attack->facing_left ? 1 : 0, attack_world.x, attack_world.y,
           (unsigned)attack_world.width, (unsigned)attack_world.height,
           target_world.x, target_world.y, (unsigned)target_world.width,
           (unsigned)target_world.height, overlap ? 1 : 0, damage_lookup,
           damage_lookup == 0 ? 1 : 0, (unsigned)attack->token,
           (unsigned)last_hit_token_before, had_last_hit_token ? 1 : 0,
           repeated ? 1 : 0, result, result == COMBAT_HIT_REJECTED ? 1 : 0,
           hp_before - hp_after, hp_before, hp_after, reason);
}
#else
void zero_saber_runtime_diagnostic_begin(
    uint32_t outer_frame, uint32_t simulation_tick, uint32_t simulation_vblank,
    const zero_saber_state_t *state, int player_x, int player_y,
    bool facing_left, uint8_t saber_event, const combat_attack_t *attack)
{
    (void)outer_frame;
    (void)simulation_tick;
    (void)simulation_vblank;
    (void)state;
    (void)player_x;
    (void)player_y;
    (void)facing_left;
    (void)saber_event;
    (void)attack;
}

void zero_saber_runtime_diagnostic_after_advance(
    const zero_saber_state_t *state)
{
    (void)state;
}

void zero_saber_runtime_diagnostic_target(
    const char *target_kind, uint32_t target_index,
    const combat_attack_t *attack, const combat_hurtbox_t *target,
    int damage_lookup, combat_hit_result_t result, int hp_before, int hp_after,
    bool had_last_hit_token, uint32_t last_hit_token_before)
{
    (void)target_kind;
    (void)target_index;
    (void)attack;
    (void)target;
    (void)damage_lookup;
    (void)result;
    (void)hp_before;
    (void)hp_after;
    (void)had_last_hit_token;
    (void)last_hit_token_before;
}
#endif
