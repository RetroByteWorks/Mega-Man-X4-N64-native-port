#ifndef MMX4_ZERO_SABER_H
#define MMX4_ZERO_SABER_H

#include <stdint.h>

#define ZERO_SABER_ANIMATION_COUNT 5
#define ZERO_SABER_MAX_PLAYER_STEPS 19
#define ZERO_SABER_MAX_WEAPON_STEPS 13

extern const int zero_saber_animation_ids[ZERO_SABER_ANIMATION_COUNT];
extern const int zero_saber_player_step_counts[ZERO_SABER_ANIMATION_COUNT];
extern const int zero_saber_weapon_animation_ids[ZERO_SABER_ANIMATION_COUNT];
extern const int zero_saber_weapon_step_counts[ZERO_SABER_ANIMATION_COUNT];

typedef struct {
    int active;
    int airborne;
    int animation_index;
    int step;
    int ticks;
    int just_started;
    uint32_t last_vblank_count;
    int weapon_active;
    int weapon_animation_index;
    int weapon_step;
    int weapon_ticks;
    int weapon_just_started;
    uint32_t last_weapon_vblank_count;
    uint32_t slash_instance;
} zero_saber_state_t;

typedef struct {
    int completed;
    int recovery_animation_id;
    int recovery_animation_step;
    int recovery_animation_ticks;
    int recovery_idle_step;
    int recovery_idle_ticks;
    uint32_t recovery_last_idle_vblank_count;
    int recovery_sets_walk_frame;
} zero_saber_cursor_result_t;

/* Preserve the existing selectors' default behavior: player selector defaults
 * to 0x5C and weapon selector defaults to 0x74 for non-0..3 indices. */
void zero_saber_player_timing(int animation_index, const int **durations,
                              const uint8_t **events, int *count);
void zero_saber_weapon_timing(int animation_index, const int **durations,
                              int *count);

void zero_saber_state_init(zero_saber_state_t *state,
                           uint32_t initial_vblank_count);
void zero_saber_begin_grounded(zero_saber_state_t *state,
                               uint32_t vblank_count);
void zero_saber_begin_airborne(zero_saber_state_t *state,
                               uint32_t vblank_count);
void zero_saber_cancel_grounded(zero_saber_state_t *state);
void zero_saber_activate_weapon(zero_saber_state_t *state,
                                int animation_index);
void zero_saber_begin_landing(zero_saber_state_t *state);
void zero_saber_next_slash_instance(zero_saber_state_t *state);
zero_saber_cursor_result_t zero_saber_advance_cursors(
    zero_saber_state_t *state, uint32_t vblank_count, int pressed_b,
    int moving, int dash_animation);
zero_saber_cursor_result_t zero_saber_advance_simulation_tick(
    zero_saber_state_t *state, int pressed_b, int moving,
    int dash_animation);

int zero_saber_weapon_is_active(const zero_saber_state_t *state);
int zero_saber_attack_weapon_animation_index(const zero_saber_state_t *state);
int zero_saber_attack_weapon_step(const zero_saber_state_t *state);
uint32_t zero_saber_attack_slash_instance(const zero_saber_state_t *state);

#endif
