#ifndef MMX4_PLAYER_SIMULATION_H
#define MMX4_PLAYER_SIMULATION_H

#include <stdint.h>

#include <joypad.h>

#include "player_wall_logic.h"
#include "stage_camera.h"
#include "stage_collision.h"
#include "stage_loader.h"

#define PHYSICS_ONE 256

typedef enum {
    AIR_ANIMATION_NONE,
    AIR_ANIMATION_JUMP,
    AIR_ANIMATION_FALL,
} AirAnimationState;

typedef enum {
    DASH_ANIMATION_NONE,
    DASH_ANIMATION_START,
    DASH_ANIMATION_LOOP,
    DASH_ANIMATION_END,
} DashAnimationState;

typedef enum {
    CHARACTER_NORMAL_X,
    CHARACTER_FOURTH_ARMOR,
    CHARACTER_ZERO,
} Character;

typedef struct {
    int *player_x_fp;
    int *player_y_fp;
    int *vertical_velocity_fp;
    int *grounded;
    int *facing_left;
    AirAnimationState *air_animation;
    int *air_frame_index;
    int *air_animation_ticks;
    int *ground_dash_active;
    int *ground_dash_direction;
    int *ground_dash_started_with_direction;
    DashAnimationState *dash_animation_state;
    int *dash_animation_step;
    int *dash_animation_ticks;
    int *dash_animation_just_started;
    uint32_t *last_dash_vblank_count;
    /* Normal X D-pad activation grace for catch-up ticks sharing one input
     * sample; this is not a replayable dash request. */
    uint32_t *ground_dash_dpad_activation_vblank_count;
    int *ground_dash_velocity_fp;
    int *ground_dash_ticks;
    /* Optional Normal X dash-jump momentum ownership. */
    int *air_dash_momentum_direction;
    int *jump_wall_check_grace_ticks;
    WallMovementState *wall_state;
    int *wall_side;
    int *wall_timer;
} player_simulation_state_t;

typedef struct {
    int jump_velocity_fp;
    int gravity_fp;
    int jump_cut_strength_fp;
    int max_fall_velocity_fp;
    int movement_speed;
    int ground_dash_launch_velocity_fp;
    int ground_dash_deceleration_fp;
    int ground_dash_min_velocity_fp;
    int ground_dash_duration_ticks;
    int player_width;
    int player_height;
    int player_world_max_x;
    int ground_y_fp;
} player_simulation_config_t;

typedef struct {
    Character selected_character;
    int facing_left;
    int zero_saber_active;
    int zero_saber_airborne;
    int move_left;
    int move_right;
    int moving;
    int dpad_dash_requested;
    int dpad_dash_direction;
    int zero_dpad_dash_requested;
    int zero_dpad_dash_direction;
    joypad_buttons_t held;
    joypad_buttons_t pressed;
    joypad_buttons_t released;
    uint32_t vblank_count;
    stage_camera_t *camera;
    const stage_asset_t *stage;
    const stage_collision_bounds_t *collision_bounds;
    int collision_ready;
} player_simulation_input_t;

typedef struct {
    int horizontal_position_changed;
    int dash_stepped;
    int landed;
} player_simulation_tick_result_t;

typedef struct {
    int left;
    int right;
    int left_climbable;
    int right_climbable;
} player_wall_contact_t;

player_simulation_tick_result_t player_simulation_tick(
    player_simulation_state_t *state,
    const player_simulation_config_t *config,
    const player_simulation_input_t *input);

/* Advance the source-equivalent damage slide using the same terrain probes as
 * ordinary player simulation.  It intentionally owns no input edges, dash,
 * wall, or attack transitions; the caller has already cancelled those states
 * at the accepted-damage boundary. */
player_simulation_tick_result_t player_damage_simulation_tick(
    player_simulation_state_t *state,
    const player_simulation_config_t *config,
    const player_simulation_input_t *input,
    int *horizontal_velocity_fp,
    int horizontal_deceleration_fp,
    int *damage_vertical_velocity_fp,
    int damage_gravity_fp);

#endif
