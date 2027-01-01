#ifndef MMX4_STAGE_ENEMY_STATIC_H
#define MMX4_STAGE_ENEMY_STATIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <libdragon.h>

#include "combat.h"
#include "combat_effects.h"
#include "render_queue.h"
#include "stage_loader.h"

#define STAGE_TRAIN_SOLDIER_OBJECT_ID 0x31u
#define STAGE_TRAIN_SOLDIER_SUBTYPE 0x02u
#define STAGE_TRAIN_SOLDIER_GUARD_SUBTYPE 0x05u
#define STAGE_TRAIN_SOLDIER_IDLE_FRAME 0x00u
#define STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT 9u
#define STAGE_TRAIN_SOLDIER_NORMAL_CLUT 0x788Eu
#define STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT 0x788Cu
#define STAGE_TRAIN_SOLDIER_WORLD_X 1198
#define STAGE_TRAIN_SOLDIER_WORLD_Y 427
#define STAGE_TRAIN_SOLDIER_GUARD_WORLD_X 872
#define STAGE_TRAIN_SOLDIER_GUARD_WORLD_Y 427
#define STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT 6u
#define STAGE_TRAIN_SOLDIER_FRAME_COUNT 59u
#define STAGE_TRAIN_SOLDIER_SPEED_FP 256
#define STAGE_TRAIN_SOLDIER_COLLISION_WIDTH 24
#define STAGE_TRAIN_SOLDIER_COLLISION_HEIGHT 23
#define STAGE_TRAIN_SOLDIER_COLLISION_CENTER_OFFSET 12
#define STAGE_TRAIN_SOLDIER_HURTBOX_X (-13)
#define STAGE_TRAIN_SOLDIER_HURTBOX_Y (-17)
#define STAGE_TRAIN_SOLDIER_HURTBOX_WIDTH 26u
#define STAGE_TRAIN_SOLDIER_HURTBOX_HEIGHT 37u

/* Frame 0x00's signed PS1 descriptor bounds.  The source anchor is the
 * soldier's world-space center/foot point, not the sprite canvas corner. */
#define STAGE_TRAIN_SOLDIER_FRAME_MIN_X (-19)
#define STAGE_TRAIN_SOLDIER_FRAME_MIN_Y (-40)
#define STAGE_TRAIN_SOLDIER_FRAME_MAX_X 38
#define STAGE_TRAIN_SOLDIER_PROJECTILE_POOL_CAPACITY 9u
#define STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME 0x11u
#define STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MIN_X (-8)
#define STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MIN_Y (-8)
#define STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MAX_X 8
#define STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MAX_Y 8
#define STAGE_TRAIN_SOLDIER_PROJECTILE_SPAWN_OFFSET_X (-16)
#define STAGE_TRAIN_SOLDIER_PROJECTILE_SPAWN_OFFSET_Y (-32)
#define STAGE_TRAIN_SOLDIER_PROJECTILE_OBJECT_ID 0x19u
#define STAGE_TRAIN_SOLDIER_PROJECTILE_X_SPEED_FP (-448)
#define STAGE_TRAIN_SOLDIER_PROJECTILE_Y_SPEED_FP 496
#define STAGE_TRAIN_SOLDIER_PROJECTILE_GRAVITY_FP 32
#define STAGE_TRAIN_SOLDIER_PROJECTILE_MAX_FALL_SPEED_FP (-1664)
#define STAGE_TRAIN_SOLDIER_PROJECTILE_MAX_FLIGHT_TICKS 256u
#define STAGE_TRAIN_SOLDIER_PROJECTILE_EXPLOSION_TICKS 0x40u
#define STAGE_TRAIN_SOLDIER_ATTACK_RANGE 0x80
#define STAGE_TRAIN_SOLDIER_CONTACT_DAMAGE 3u
#define STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_X (-13)
#define STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_Y (-17)
#define STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_WIDTH 26u
#define STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_HEIGHT 34u

typedef enum {
    STAGE_TRAIN_SOLDIER_ATTACK_IDLE = 0,
    STAGE_TRAIN_SOLDIER_ATTACK_AIM,
    STAGE_TRAIN_SOLDIER_ATTACK_FIRE,
    STAGE_TRAIN_SOLDIER_ATTACK_RECOIL,
} stage_enemy_static_attack_state_t;

typedef enum {
    STAGE_TRAIN_SOLDIER_PROJECTILE_INACTIVE = 0,
    STAGE_TRAIN_SOLDIER_PROJECTILE_FLIGHT,
    STAGE_TRAIN_SOLDIER_PROJECTILE_EXPLODING,
} stage_enemy_static_projectile_state_t;

typedef struct {
    bool active;
    bool initialized;
    bool facing_left;
    uint8_t owner_record_index;
    uint8_t aim_flags;
    uint8_t terrain_flags;
    stage_enemy_static_projectile_state_t state;
    uint16_t flight_ticks;
    uint16_t explosion_ticks;
    int32_t world_x_fp;
    int32_t world_y_fp;
    int32_t x_velocity_fp;
    int32_t y_velocity_fp;
    sprite_t *sprite;
} stage_enemy_static_projectile_t;

typedef struct {
    sprite_t *idle_frame;
    sprite_t *body_frame;
    sprite_t *guard_frames[STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT];
    bool loaded;
    bool patrol_enabled;
    bool facing_left;
    uint8_t animation_id;
    uint8_t animation_step;
    uint8_t animation_ticks;
    uint8_t guard_step;
    uint8_t guard_ticks;
    uint8_t frame_id;
    uint8_t object_id;
    uint8_t subtype;
    uint8_t checkpoint;
    uint8_t record_flags;
    uint8_t record_index;
    uint16_t palette_clut;
    bool active;
    bool permanently_despawned;
    bool destroyed;
    combat_hurtbox_t hurtbox;
    uint32_t accepted_hit_count;
    uint32_t destruction_count;
    int32_t spawn_world_x_fp;
    int32_t spawn_world_y_fp;
    bool spawn_facing_left;
    int32_t world_x_fp;
    int32_t world_y_fp;
    uint32_t patrol_ticks;
    stage_enemy_static_attack_state_t attack_state;
    uint8_t attack_flags;
    uint16_t attack_ticks;
    uint16_t attack_cooldown;
    bool attack_release_attempted;
} stage_enemy_static_t;

typedef struct {
    stage_enemy_static_t actors[STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT];
    /* The 59 normal and alternate body resources are immutable and shared by
     * every actor in the pool. */
    sprite_t *normal_frames[STAGE_TRAIN_SOLDIER_FRAME_COUNT];
    sprite_t *alternate_frames[STAGE_TRAIN_SOLDIER_FRAME_COUNT];
    sprite_t *normal_frame;
    sprite_t *alternate_frame;
    sprite_t *normal_projectile_frame;
    sprite_t *alternate_projectile_frame;
    stage_enemy_static_projectile_t projectiles[
        STAGE_TRAIN_SOLDIER_PROJECTILE_POOL_CAPACITY];
    uint16_t active_projectile_count;
    uint16_t peak_projectile_count;
    uint32_t projectile_allocation_failures;
    uint32_t projectile_despawn_count;
    bool loaded;
} stage_enemy_static_pool_t;

typedef struct {
    size_t accepted_count;
    bool hitstop_requested;
    bool destroyed;
    size_t destroyed_count;
    int16_t destroyed_world_x[STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT];
    int16_t destroyed_world_y[STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT];
} stage_enemy_static_attack_outcome_t;

void stage_enemy_static_init(stage_enemy_static_t *enemy);
bool stage_enemy_static_load(stage_enemy_static_t *enemy);
void stage_enemy_static_simulation_tick(stage_enemy_static_t *enemy);
void stage_enemy_static_movement_tick(stage_enemy_static_t *enemy,
                                      const stage_asset_t *stage);

uint8_t stage_enemy_static_guard_frame_id_at(uint32_t step);
uint8_t stage_enemy_static_guard_duration_at(uint32_t step);
uint8_t stage_enemy_static_animation_step_count(uint8_t animation_id);
uint8_t stage_enemy_static_animation_frame_id_at(uint8_t animation_id,
                                                uint32_t step);
uint8_t stage_enemy_static_animation_duration_at(uint8_t animation_id,
                                                 uint32_t step);
uint8_t stage_enemy_static_animation_next_step_at(uint8_t animation_id,
                                                  uint32_t step);

void stage_enemy_static_draw_position_for_frame(
    uint8_t frame_id, int camera_world_x, int camera_world_y,
    int *draw_x, int *draw_y);

/* Return the frame-0 canvas origin for the fixed initial left-facing pose. */
static inline void stage_enemy_static_draw_position(
    int camera_world_x, int camera_world_y, int *draw_x, int *draw_y)
{
    stage_enemy_static_draw_position_for_frame(
        STAGE_TRAIN_SOLDIER_IDLE_FRAME, camera_world_x, camera_world_y,
        draw_x, draw_y);
}

/* Submit one static enemy item to the caller's existing render queue. */
bool stage_enemy_static_submit(const stage_enemy_static_t *enemy,
                               render_queue_t *queue,
                               int camera_world_x, int camera_world_y);

void stage_enemy_static_pool_init(stage_enemy_static_pool_t *pool);
void stage_enemy_static_pool_reset_runtime(stage_enemy_static_pool_t *pool,
                                           int camera_world_x,
                                           int camera_world_y,
                                           uint8_t checkpoint);
bool stage_enemy_static_pool_load(stage_enemy_static_pool_t *pool);
void stage_enemy_static_pool_bind_resources(stage_enemy_static_pool_t *pool,
                                            sprite_t *normal_frame,
                                            sprite_t *alternate_frame);
void stage_enemy_static_pool_activate_initial(stage_enemy_static_pool_t *pool,
                                              int camera_world_x,
                                              int camera_world_y,
                                              uint8_t checkpoint);
void stage_enemy_static_pool_update_camera(stage_enemy_static_pool_t *pool,
                                           int previous_camera_world_x,
                                           int previous_camera_world_y,
                                           int camera_world_x,
                                           int camera_world_y,
                                           uint8_t checkpoint);
void stage_enemy_static_pool_movement_tick(stage_enemy_static_pool_t *pool,
                                           const stage_asset_t *stage);
void stage_enemy_static_pool_simulation_tick(stage_enemy_static_pool_t *pool,
                                             const stage_asset_t *stage,
                                             int player_world_x,
                                             int player_world_y);
void stage_enemy_static_pool_despawn(stage_enemy_static_pool_t *pool,
                                     uint32_t index);
size_t stage_enemy_static_pool_active_count(
    const stage_enemy_static_pool_t *pool);
size_t stage_enemy_static_pool_submit(const stage_enemy_static_pool_t *pool,
                                      render_queue_t *queue,
                                      int camera_world_x,
                                      int camera_world_y);
size_t stage_enemy_static_pool_apply_attack(
    stage_enemy_static_pool_t *pool, combat_effect_system_t *effects,
    const combat_attack_t *attack);
stage_enemy_static_attack_outcome_t stage_enemy_static_pool_apply_attack_outcome(
    stage_enemy_static_pool_t *pool, combat_effect_system_t *effects,
    const combat_attack_t *attack);
bool stage_enemy_static_pool_contact_attack_at(
    const stage_enemy_static_pool_t *pool, uint32_t index,
    combat_attack_t *attack_out);
size_t stage_enemy_static_pool_active_projectile_count(
    const stage_enemy_static_pool_t *pool);
uint32_t stage_enemy_static_pool_projectile_allocation_failures(
    const stage_enemy_static_pool_t *pool);
uint32_t stage_enemy_static_pool_projectile_despawn_count(
    const stage_enemy_static_pool_t *pool);

#endif
