#ifndef MMX4_ZERO_SABER_RUNTIME_DIAGNOSTIC_H
#define MMX4_ZERO_SABER_RUNTIME_DIAGNOSTIC_H

#include <stdbool.h>
#include <stdint.h>

#include "combat.h"
#include "zero_saber.h"

/* Event-scoped Zero saber collision trace.  The implementation is a no-op
 * unless ZERO_SABER_RUNTIME_DIAGNOSTIC is enabled at compile time. */
void zero_saber_runtime_diagnostic_begin(
    uint32_t outer_frame, uint32_t simulation_tick, uint32_t simulation_vblank,
    const zero_saber_state_t *state, int player_x, int player_y,
    bool facing_left, uint8_t saber_event, const combat_attack_t *attack);

void zero_saber_runtime_diagnostic_after_advance(
    const zero_saber_state_t *state);

void zero_saber_runtime_diagnostic_target(
    const char *target_kind, uint32_t target_index,
    const combat_attack_t *attack, const combat_hurtbox_t *target,
    int damage_lookup, combat_hit_result_t result, int hp_before, int hp_after,
    bool had_last_hit_token, uint32_t last_hit_token_before);

#endif
