#ifndef MMX4_NORMAL_X_PRESENTATION_H
#define MMX4_NORMAL_X_PRESENTATION_H

#include <stdint.h>

#define NORMAL_X_PRESENTATION_WALK_STEP_COUNT 16
#define NORMAL_X_PRESENTATION_WALK_START_STEP_COUNT 2
#define NORMAL_X_PRESENTATION_WALK_LOOP_STEP_COUNT 14

typedef enum {
    NORMAL_X_ATTACK_VARIANT_NONE,
    NORMAL_X_ATTACK_VARIANT_JUMP,
    NORMAL_X_ATTACK_VARIANT_FALL,
    NORMAL_X_ATTACK_VARIANT_LAND,
    NORMAL_X_ATTACK_VARIANT_DASH,
    NORMAL_X_ATTACK_VARIANT_DASH_END,
} NormalXAttackVariant;

typedef struct {
    int walk_frame_index;
    int walk_animation_step;
    int walk_animation_ticks;
    uint32_t last_walk_vblank_count;
    int was_walking_state;
    int walking_state;
    int entering_walking_state;

    NormalXAttackVariant attack_variant;
    int attack_animation_step;
    int attack_animation_ticks;
    uint32_t last_attack_vblank_count;
    /* Airborne 0x7A/0x7B are advanced by the fixed simulation tick.  Other
     * attack presentations remain VBlank-owned. */
    int airborne_attack_simulation_owned;
} normal_x_presentation_state_t;

void normal_x_presentation_init(normal_x_presentation_state_t *state,
                                uint32_t vblank_count);

void normal_x_presentation_reset_walk(normal_x_presentation_state_t *state,
                                      uint32_t vblank_count);

/* This is the existing main-loop presentation transition. Walk-shoot ownership
 * is supplied by the fixed-tick shooting owner so LAND can yield to it. */
void normal_x_presentation_begin_frame(
    normal_x_presentation_state_t *state,
    int grounded, int moving, int horizontal_position_moved,
    uint32_t simulation_ticks,
    int dash_animation, int ground_dash_active, int dash_animation_active,
    int batch_dash_stepped, int normal_x_selected, int shoot_active,
    int walk_shoot_active,
    int shoot_just_started, int air_animation_is_jump,
    int normal_x_just_landed, uint32_t vblank_count);

/* Synchronize ordinary airborne animation state with the PS1 0x7A/0x7B
 * shooting variant on the simulation tick that accepts a shot.  The explicit
 * step maps and duration conversion preserve the ordinary cursor's remaining
 * time; repeated shots on an already-selected variant do not restart it. */
void normal_x_presentation_sync_airborne_shooting_tick(
    normal_x_presentation_state_t *state,
    int airborne, int air_animation_is_jump,
    int ordinary_animation_step, int ordinary_animation_ticks,
    int shoot_active, int shoot_just_started,
    uint32_t simulation_tick, uint32_t simulation_vblank_count);

/* Advance the existing VBlank-owned walking cursor after display_get(). */
void normal_x_presentation_advance_walking(
    normal_x_presentation_state_t *state, int walk_shoot_active,
    const int *walk_frame_sequence, const int *walk_frame_durations,
    uint32_t vblank_count);

void normal_x_presentation_attack_variant_sequence(
    NormalXAttackVariant variant, const int **frames, const int **durations,
    int *count);

/* Animation-specific Y origins for PS1 airborne shooting 0x7A/0x7B.
 * Returns -1 for frames that are not owned by either airborne variant. */
int normal_x_presentation_airborne_attack_origin_y(int source_frame_id);

#endif
