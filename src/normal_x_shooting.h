#ifndef MMX4_NORMAL_X_SHOOTING_H
#define MMX4_NORMAL_X_SHOOTING_H

#include <stdbool.h>
#include <stdint.h>

#include "combat.h"
#include "player_simulation_scheduler.h"
#include "stage_objects.h"

#define NORMAL_X_PROJECTILE_COUNT 3
#define NORMAL_X_BUSTER_FRAME_COUNT 4
#define NORMAL_X_BUSTER_FRAME_WIDTH 32
#define NORMAL_X_BUSTER_FRAME_HEIGHT 32
#define NORMAL_X_MID_BUSTER_FRAME_COUNT 4
#define NORMAL_X_FULL_BUSTER_FRAME_COUNT 3
#define NORMAL_X_FULL_RING_FRAME_COUNT 6
#define NORMAL_X_MID_MUZZLE_TICKS 4
#define NORMAL_X_FULL_RING_FRAME_TICKS 2
#define NORMAL_X_FULL_RING_TICKS (NORMAL_X_FULL_RING_FRAME_COUNT * NORMAL_X_FULL_RING_FRAME_TICKS)
#define NORMAL_X_MID_PROJECTILE_FRAME_TICKS 3
#define NORMAL_X_FULL_PROJECTILE_FRAME_TICKS 3
#define NORMAL_X_PROJECTILE_LAUNCH_TICKS 4

#define NORMAL_X_SHOOT_POSE_TICKS 20
#define NORMAL_X_PARTIAL_SHOOT_POSE_TICKS 25
#define NORMAL_X_FULL_SHOOT_POSE_TICKS 35
#define NORMAL_X_BUSTER_CHARGE_MAX_TICKS 90
#define NORMAL_X_BUSTER_CHARGE_PARTIAL_TICKS 25

typedef enum {
    NORMAL_X_BUSTER_EFFECT_LOW,
    NORMAL_X_BUSTER_EFFECT_MID,
    NORMAL_X_BUSTER_EFFECT_FULL,
} NormalXBusterEffect;

typedef struct NormalXBusterProjectile {
    int active;
    int launched;
    int launch_ticks;
    int animation_frame;
    int animation_ticks;
    int effect_ticks;
    NormalXBusterEffect effect;
    int facing_left;
    int muzzle_x;
    int muzzle_y;
    int effect_x_fp;
    int effect_y_fp;
    int x_fp;
    int y_fp;
    int velocity_x_fp;
    uint32_t combat_token;
} NormalXBusterProjectile;

typedef struct {
    int walk_shoot_active;
    int walk_shoot_starting;
    int walk_shoot_start_step;
    int walk_shoot_loop_step;
    int walk_shoot_ticks;

    /* The authoritative successful-shot attack timer. It is started only
     * after a projectile has been spawned successfully. */
    int shoot_active;
    int shoot_step;
    int shoot_ticks;
    int shoot_pose_ticks;
    int shoot_pose_limit;
    int shoot_just_started;
    int shoot_cooldown_ticks;
    int charging_buster;
    int charge_ticks;
    int shoot_release_pending;
    int pending_shot_charge_ticks;
    int shoot_charge_ticks;
    uint32_t next_combat_token;
    uint8_t b_held;
    NormalXBusterProjectile projectiles[NORMAL_X_PROJECTILE_COUNT];
} normal_x_shooting_state_t;

void normal_x_shooting_init(normal_x_shooting_state_t *state);

/* Build the same world-space attack descriptor used by stage-object collision
 * for one launched projectile.  Enemy collision consumes the projectile only
 * after this descriptor is accepted by a target. */
bool normal_x_shooting_projectile_attack(
    const NormalXBusterProjectile *projectile, combat_attack_t *attack);

/* One and only one Normal X shooting update. Existing projectiles advance and
 * collide first; B events are then consumed in FIFO order and newly-created
 * projectiles begin at the muzzle with zero elapsed time. */
void normal_x_shooting_tick(
    normal_x_shooting_state_t *state,
    player_simulation_b_input_t b_input,
    int player_x_fp, int player_y_fp, int facing_left,
    int grounded, int moving, int ground_dash_active,
    int walk_shoot_available,
    stage_objects_t *objects, stage_asset_t *stage, bool collision_ready,
    int camera_world_x);

#endif
