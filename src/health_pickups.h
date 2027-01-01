#ifndef MMX4_HEALTH_PICKUPS_H
#define MMX4_HEALTH_PICKUPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <libdragon.h>

#include "render_queue.h"
#include "stage_loader.h"
#include "player_health.h"

#define HEALTH_PICKUP_OBJECT_ID 2u
#define HEALTH_PICKUP_POOL_CAPACITY 32u
#define HEALTH_PICKUP_SMALL_SUBTYPE 0u
#define HEALTH_PICKUP_LARGE_SUBTYPE 1u
#define HEALTH_PICKUP_DROP_LIFETIME 0xF0u
#define HEALTH_PICKUP_BLINK_TICKS 0x3Cu
#define HEALTH_PICKUP_SMALL_HEAL_AMOUNT 4u
#define HEALTH_PICKUP_LARGE_HEAL_AMOUNT 0x10u
#define HEALTH_PICKUP_REFILL_INTERVAL_TICKS 2u
#define HEALTH_PICKUP_TRAIN_SOLDIER_DROP_TABLE 0x12u

typedef enum {
    HEALTH_PICKUP_SOURCE_STAGE = 0,
    HEALTH_PICKUP_SOURCE_DROP = 1,
} health_pickup_source_t;

typedef struct {
    bool active;
    uint8_t object_id;
    uint8_t subtype;
    health_pickup_source_t source;
    int32_t x_fp;
    int32_t y_fp;
    int32_t previous_y_fp;
    int32_t y_velocity_fp;
    uint8_t bounce_state;
    bool grounded;
    uint16_t lifetime;
    uint8_t animation_step;
    uint8_t animation_ticks;
    uint8_t frame_id;
    bool visible;
    bool collecting;
} health_pickup_t;

typedef struct {
    health_pickup_t items[HEALTH_PICKUP_POOL_CAPACITY];
    sprite_t *small_frames[6];
    sprite_t *large_frames[10];
    bool assets_loaded;
    bool refill_active;
    uint8_t refill_item_index;
    uint8_t refill_remaining;
    uint8_t refill_tick_counter;
    uint32_t drop_random_state;
} health_pickup_pool_t;

void health_pickup_pool_init(health_pickup_pool_t *pool);
bool health_pickup_pool_load_assets(health_pickup_pool_t *pool);
void health_pickup_pool_unload_assets(health_pickup_pool_t *pool);
void health_pickup_pool_reset_runtime(health_pickup_pool_t *pool);
size_t health_pickup_pool_activate_stage_records(health_pickup_pool_t *pool,
                                                  uint8_t substage);

health_pickup_t *health_pickup_spawn(health_pickup_pool_t *pool,
                                     uint8_t subtype,
                                     health_pickup_source_t source,
                                     int32_t x_fp, int32_t y_fp);

/* Returns the same world-space AABB used by pickup diagnostics.  This is a
 * read-only geometry adapter and does not alter collection or collision state. */
bool health_pickup_world_box(const health_pickup_t *item,
                             combat_box_t *world_box_out);

bool health_pickup_pool_try_collect(health_pickup_pool_t *pool,
                                    player_health_state_t *health,
                                    combat_box_t player_box);
bool health_pickup_pool_refill_active(const health_pickup_pool_t *pool);
bool health_pickup_pool_refill_tick(health_pickup_pool_t *pool,
                                    player_health_state_t *health);

uint8_t health_pickup_select_drop_subtype(uint8_t table_index, uint8_t roll);
health_pickup_t *health_pickup_spawn_enemy_drop(
    health_pickup_pool_t *pool, uint8_t enemy_object_id, uint8_t table_index,
    uint8_t roll, int32_t x_fp, int32_t y_fp);
uint8_t health_pickup_pool_next_drop_roll(health_pickup_pool_t *pool);

void health_pickup_pool_simulation_tick(health_pickup_pool_t *pool,
                                        const stage_asset_t *stage,
                                        bool collision_ready,
                                        int camera_world_x,
                                        int camera_world_y);

size_t health_pickup_pool_submit(const health_pickup_pool_t *pool,
                                 render_queue_t *queue,
                                 int camera_world_x,
                                 int camera_world_y);

/* Narrow adapter over the existing player terrain query.  The item remains
 * responsible for translating its PS1 hitbox origin to the shared probe. */
bool health_pickup_ground_probe(const stage_asset_t *stage,
                                uint8_t subtype,
                                int previous_x,
                                int previous_y,
                                int current_x,
                                int current_y,
                                int *contact_y);

#endif
