#include "health_pickups.h"

#include <stdio.h>
#include <string.h>

#include "sprite_ownership.h"
#include "stage_collision.h"

#define HEALTH_PICKUP_FIXED_ONE 256
#define HEALTH_PICKUP_GRAVITY_FP 0x8000
#define HEALTH_PICKUP_INITIAL_Y_VELOCITY_FP (8 * HEALTH_PICKUP_FIXED_ONE)
#define HEALTH_PICKUP_MAX_FALL_VELOCITY_FP (-((13 * HEALTH_PICKUP_FIXED_ONE) / 2))
#define HEALTH_PICKUP_OFFSCREEN_WIDTH 320
#define HEALTH_PICKUP_OFFSCREEN_HEIGHT 240
#define HEALTH_PICKUP_OFFSCREEN_MARGIN 32

static const uint8_t train_soldier_drop_table[6] = {
    0xC0, 0x1E, 0x07, 0x10, 0x0A, 0x01,
};

typedef struct {
    uint8_t subtype;
    uint8_t record_flags;
    int16_t x;
    int16_t y;
} health_pickup_stage_record_t;

static const health_pickup_stage_record_t stage_zero_records[] = {
    { HEALTH_PICKUP_SMALL_SUBTYPE, 0x00, 1299, 370 },
    { HEALTH_PICKUP_SMALL_SUBTYPE, 0x00, 3538, 370 },
    { HEALTH_PICKUP_SMALL_SUBTYPE, 0x00, 4848, 474 },
    { HEALTH_PICKUP_LARGE_SUBTYPE, 0x03, 201, 427 },
};

typedef struct {
    uint8_t duration;
    uint8_t frame_id;
    int8_t relative_step;
} health_pickup_animation_step_t;

static const health_pickup_animation_step_t small_animation[] = {
    { 6, 0x1B, 1 }, { 5, 0x1C, 1 }, { 5, 0x1B, 1 }, { 5, 0x1C, 1 },
    { 5, 0x1D, 1 }, { 7, 0x1E, 1 }, { 7, 0x21, 1 }, { 7, 0x20, 1 },
    { 7, 0x21, -3 },
};

static const health_pickup_animation_step_t large_animation[] = {
    { 3, 0, 1 }, { 2, 1, 1 }, { 1, 2, 1 }, { 1, 3, 1 }, { 3, 0, 1 },
    { 2, 1, 1 }, { 1, 2, 1 }, { 1, 3, 1 }, { 4, 2, 1 }, { 3, 4, 1 },
    { 3, 5, 1 }, { 5, 1, 1 }, { 2, 6, 1 }, { 6, 7, 1 }, { 7, 8, 1 },
    { 8, 9, 1 }, { 7, 8, -3 },
};

static const health_pickup_animation_step_t *animation_for(uint8_t subtype,
                                                            size_t *count)
{
    if (subtype == HEALTH_PICKUP_SMALL_SUBTYPE) {
        *count = sizeof(small_animation) / sizeof(small_animation[0]);
        return small_animation;
    }
    *count = sizeof(large_animation) / sizeof(large_animation[0]);
    return large_animation;
}

static int hitbox_x(uint8_t subtype)
{
    /* PS1 item_02_pickup.c stores center offsets and half-extents.  Convert
     * them once to the top-left/full-size AABB expected by the N64 collision
     * and terrain adapters. */
    return subtype == HEALTH_PICKUP_SMALL_SUBTYPE ? -7 : -14;
}

static int hitbox_y(uint8_t subtype)
{
    return subtype == HEALTH_PICKUP_SMALL_SUBTYPE ? -8 : -9;
}

static int hitbox_width(uint8_t subtype)
{
    return subtype == HEALTH_PICKUP_SMALL_SUBTYPE ? 12 : 24;
}

static int hitbox_height(uint8_t subtype)
{
    return subtype == HEALTH_PICKUP_SMALL_SUBTYPE ? 8 : 14;
}

static const health_pickup_animation_step_t *current_step(
    const health_pickup_t *item, size_t *count)
{
    const health_pickup_animation_step_t *animation =
        animation_for(item->subtype, count);
    return item->animation_step < *count
        ? &animation[item->animation_step] : &animation[0];
}

static void set_animation_start(health_pickup_t *item)
{
    size_t count;
    const health_pickup_animation_step_t *animation =
        animation_for(item->subtype, &count);
    item->animation_step = 0;
    item->frame_id = animation[0].frame_id;
    item->animation_ticks = animation[0].duration;
    (void)count;
}

static void advance_animation(health_pickup_t *item)
{
    size_t count;
    const health_pickup_animation_step_t *step = current_step(item, &count);
    if (item->animation_ticks > 0) {
        item->animation_ticks--;
    }
    if (item->animation_ticks != 0) {
        return;
    }
    int next = (int)item->animation_step + step->relative_step;
    if (next < 0 || next >= (int)count) {
        next = 0;
    }
    item->animation_step = (uint8_t)next;
    item->frame_id = animation_for(item->subtype, &count)[next].frame_id;
    item->animation_ticks = animation_for(item->subtype, &count)[next].duration;
}

static bool outside_camera(const health_pickup_t *item, int camera_world_x,
                           int camera_world_y)
{
    int x = item->x_fp / HEALTH_PICKUP_FIXED_ONE - camera_world_x;
    int y = item->y_fp / HEALTH_PICKUP_FIXED_ONE - camera_world_y;
    return x < -HEALTH_PICKUP_OFFSCREEN_MARGIN ||
           x >= HEALTH_PICKUP_OFFSCREEN_WIDTH + HEALTH_PICKUP_OFFSCREEN_MARGIN ||
           y < -HEALTH_PICKUP_OFFSCREEN_MARGIN ||
           y >= HEALTH_PICKUP_OFFSCREEN_HEIGHT + HEALTH_PICKUP_OFFSCREEN_MARGIN;
}

bool health_pickup_ground_probe(const stage_asset_t *stage, uint8_t subtype,
                                int previous_x, int previous_y,
                                int current_x, int current_y, int *contact_y)
{
    (void)previous_x;
    stage_collision_bounds_t bounds = {
        0, 0, (int16_t)(hitbox_width(subtype) / 2),
        (int16_t)(hitbox_height(subtype) / 2),
    };
    int surface_y;
    uint8_t attribute;
    int width = hitbox_width(subtype);
    int height = hitbox_height(subtype);
    int left = current_x + hitbox_x(subtype);
    int previous_top = previous_y + hitbox_y(subtype);
    int current_top = current_y + hitbox_y(subtype);

    if (!stage || !contact_y || !stage_collision_find_ground(
            stage, left, previous_top, current_top, width, height, &bounds,
            current_top != previous_top, &surface_y, &attribute)) {
        return false;
    }
    *contact_y = surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                 height - hitbox_y(subtype);
    (void)attribute;
    return true;
}

void health_pickup_pool_init(health_pickup_pool_t *pool)
{
    if (!pool) {
        return;
    }
    memset(pool, 0, sizeof(*pool));
    health_pickup_pool_reset_runtime(pool);
}

bool health_pickup_pool_load_assets(health_pickup_pool_t *pool)
{
    static const uint8_t small_frames[] = { 0x1B, 0x1C, 0x1D, 0x1E, 0x20, 0x21 };
    if (!pool) {
        return false;
    }
    for (size_t i = 0; i < sizeof(small_frames); i++) {
        char path[96];
        snprintf(path, sizeof(path), "rom:/items/health_pickups/small_frame_%02X.sprite",
                 small_frames[i]);
        pool->small_frames[i] = sprite_load(path);
        if (!pool->small_frames[i]) {
            health_pickup_pool_unload_assets(pool);
            return false;
        }
    }
    for (size_t i = 0; i < 10; i++) {
        char path[96];
        snprintf(path, sizeof(path), "rom:/items/health_pickups/large_frame_%02u.sprite",
                 (unsigned)i);
        pool->large_frames[i] = sprite_load(path);
        if (!pool->large_frames[i]) {
            health_pickup_pool_unload_assets(pool);
            return false;
        }
    }
    pool->assets_loaded = true;
    return true;
}

void health_pickup_pool_unload_assets(health_pickup_pool_t *pool)
{
    if (!pool) {
        return;
    }
    for (size_t i = 0; i < 6; i++) {
        sprite_free_and_clear(&pool->small_frames[i]);
    }
    for (size_t i = 0; i < 10; i++) {
        sprite_free_and_clear(&pool->large_frames[i]);
    }
    pool->assets_loaded = false;
}

void health_pickup_pool_reset_runtime(health_pickup_pool_t *pool)
{
    if (!pool) {
        return;
    }
    memset(pool->items, 0, sizeof(pool->items));
    pool->refill_active = false;
    pool->refill_item_index = 0;
    pool->refill_remaining = 0;
    pool->refill_tick_counter = 0;
    pool->drop_random_state = 0x13579BDFu;
}

size_t health_pickup_pool_activate_stage_records(health_pickup_pool_t *pool,
                                                  uint8_t substage)
{
    size_t spawned = 0;
    if (!pool || substage != 0) {
        return 0;
    }
    for (size_t i = 0; i < sizeof(stage_zero_records) /
                            sizeof(stage_zero_records[0]); i++) {
        if (health_pickup_spawn(pool, stage_zero_records[i].subtype,
                                HEALTH_PICKUP_SOURCE_STAGE,
                                stage_zero_records[i].x * HEALTH_PICKUP_FIXED_ONE,
                                stage_zero_records[i].y * HEALTH_PICKUP_FIXED_ONE)) {
            spawned++;
        }
    }
    return spawned;
}

health_pickup_t *health_pickup_spawn(health_pickup_pool_t *pool,
                                     uint8_t subtype,
                                     health_pickup_source_t source,
                                     int32_t x_fp, int32_t y_fp)
{
    if (!pool || subtype > HEALTH_PICKUP_LARGE_SUBTYPE) {
        return NULL;
    }
    for (size_t i = 0; i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        health_pickup_t *item = &pool->items[i];
        if (item->active) {
            continue;
        }
        memset(item, 0, sizeof(*item));
        item->active = true;
        item->object_id = HEALTH_PICKUP_OBJECT_ID;
        item->subtype = subtype;
        item->source = source;
        item->x_fp = x_fp;
        item->y_fp = y_fp;
        item->previous_y_fp = y_fp;
        item->y_velocity_fp = source == HEALTH_PICKUP_SOURCE_DROP
            ? HEALTH_PICKUP_INITIAL_Y_VELOCITY_FP : 0;
        item->lifetime = source == HEALTH_PICKUP_SOURCE_DROP
            ? HEALTH_PICKUP_DROP_LIFETIME : UINT16_MAX;
        item->grounded = source == HEALTH_PICKUP_SOURCE_STAGE;
        item->visible = true;
        item->collecting = false;
        set_animation_start(item);
        return item;
    }
    return NULL;
}

bool health_pickup_world_box(const health_pickup_t *item,
                             combat_box_t *world_box_out)
{
    if (!item || !world_box_out || item->subtype > HEALTH_PICKUP_LARGE_SUBTYPE) {
        return false;
    }
    world_box_out->x = (int16_t)(item->x_fp / HEALTH_PICKUP_FIXED_ONE +
                                 hitbox_x(item->subtype));
    world_box_out->y = (int16_t)(item->y_fp / HEALTH_PICKUP_FIXED_ONE +
                                 hitbox_y(item->subtype));
    world_box_out->width = (uint16_t)hitbox_width(item->subtype);
    world_box_out->height = (uint16_t)hitbox_height(item->subtype);
    return true;
}

static uint8_t refill_amount_for(uint8_t subtype)
{
    return subtype == HEALTH_PICKUP_SMALL_SUBTYPE
        ? HEALTH_PICKUP_SMALL_HEAL_AMOUNT : HEALTH_PICKUP_LARGE_HEAL_AMOUNT;
}

bool health_pickup_pool_try_collect(health_pickup_pool_t *pool,
                                    player_health_state_t *health,
                                    combat_box_t player_box)
{
    if (!pool || !health || player_health_current(health) == 0 ||
        pool->refill_active) {
        return false;
    }
    for (size_t i = 0; i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        health_pickup_t *item = &pool->items[i];
        combat_box_t item_box;
        if (!item->active || item->collecting) {
            continue;
        }
        item_box.x = (int16_t)(item->x_fp / HEALTH_PICKUP_FIXED_ONE +
                               hitbox_x(item->subtype));
        item_box.y = (int16_t)(item->y_fp / HEALTH_PICKUP_FIXED_ONE +
                               hitbox_y(item->subtype));
        item_box.width = (uint16_t)hitbox_width(item->subtype);
        item_box.height = (uint16_t)hitbox_height(item->subtype);
        if (!combat_boxes_overlap(item_box, player_box)) {
            continue;
        }
        if (player_health_current(health) >= player_health_max(health)) {
            item->active = false;
            continue;
        }
        item->collecting = true;
        item->visible = false;
        pool->refill_active = true;
        pool->refill_item_index = (uint8_t)i;
        pool->refill_remaining = refill_amount_for(item->subtype);
        pool->refill_tick_counter = HEALTH_PICKUP_REFILL_INTERVAL_TICKS;
        return true;
    }
    return false;
}

bool health_pickup_pool_refill_active(const health_pickup_pool_t *pool)
{
    return pool && pool->refill_active;
}

bool health_pickup_pool_refill_tick(health_pickup_pool_t *pool,
                                    player_health_state_t *health)
{
    bool restored;
    if (!pool || !health || !pool->refill_active) {
        return false;
    }
    if (pool->refill_tick_counter > 0) {
        pool->refill_tick_counter--;
    }
    if (pool->refill_tick_counter != 0) {
        return false;
    }
    pool->refill_tick_counter = HEALTH_PICKUP_REFILL_INTERVAL_TICKS;
    restored = player_health_restore_one(health);
    if (!restored || --pool->refill_remaining == 0 ||
        player_health_current(health) >= player_health_max(health)) {
        pool->items[pool->refill_item_index].active = false;
        pool->items[pool->refill_item_index].collecting = false;
        pool->refill_active = false;
        pool->refill_remaining = 0;
    }
    return restored;
}

uint8_t health_pickup_select_drop_subtype(uint8_t table_index, uint8_t roll)
{
    int32_t remaining;
    uint8_t i = 0xFF;
    const uint8_t *table;
    if (table_index != HEALTH_PICKUP_TRAIN_SOLDIER_DROP_TABLE) {
        return 0xFF;
    }
    table = train_soldier_drop_table;
    remaining = roll;
    do {
        i++;
        remaining = (remaining & 0xFF) - table[i];
    } while ((remaining & 0xFFFF) < 0x100);
    return i == 0 ? 0xFF : (uint8_t)(i - 1);
}

health_pickup_t *health_pickup_spawn_enemy_drop(
    health_pickup_pool_t *pool, uint8_t enemy_object_id, uint8_t table_index,
    uint8_t roll, int32_t x_fp, int32_t y_fp)
{
    uint8_t subtype;
    if (enemy_object_id != 0x31u) {
        return NULL;
    }
    subtype = health_pickup_select_drop_subtype(table_index, roll);
    if (subtype > HEALTH_PICKUP_LARGE_SUBTYPE) {
        return NULL;
    }
    return health_pickup_spawn(pool, subtype, HEALTH_PICKUP_SOURCE_DROP,
                               x_fp, y_fp);
}

uint8_t health_pickup_pool_next_drop_roll(health_pickup_pool_t *pool)
{
    uint32_t state;
    if (!pool) {
        return 0;
    }
    state = pool->drop_random_state;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    pool->drop_random_state = state;
    return (uint8_t)(state >> 24);
}

void health_pickup_pool_simulation_tick(health_pickup_pool_t *pool,
                                        const stage_asset_t *stage,
                                        bool collision_ready,
                                        int camera_world_x,
                                        int camera_world_y)
{
    if (!pool) {
        return;
    }
    for (size_t i = 0; i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        health_pickup_t *item = &pool->items[i];
        if (!item->active || item->collecting) {
            continue;
        }
        item->previous_y_fp = item->y_fp;
        bool moving = !item->grounded;
        if (moving) {
            item->y_fp -= item->y_velocity_fp;
            item->y_velocity_fp -= HEALTH_PICKUP_GRAVITY_FP;
            if (item->y_velocity_fp < HEALTH_PICKUP_MAX_FALL_VELOCITY_FP) {
                item->y_velocity_fp = HEALTH_PICKUP_MAX_FALL_VELOCITY_FP;
            }
        }
        if (collision_ready && stage) {
            int contact_y;
            if (health_pickup_ground_probe(
                    stage, item->subtype,
                    item->x_fp / HEALTH_PICKUP_FIXED_ONE,
                    item->previous_y_fp / HEALTH_PICKUP_FIXED_ONE,
                    item->x_fp / HEALTH_PICKUP_FIXED_ONE,
                    item->y_fp / HEALTH_PICKUP_FIXED_ONE, &contact_y)) {
                item->y_fp = contact_y * HEALTH_PICKUP_FIXED_ONE;
                if (moving && item->bounce_state == 0) {
                    item->bounce_state = 1;
                    item->grounded = false;
                    item->y_velocity_fp = item->y_velocity_fp < 0
                        ? -item->y_velocity_fp / 2
                        : item->y_velocity_fp / 2;
                } else if (moving) {
                    item->grounded = true;
                    item->y_velocity_fp = 0;
                } else {
                    item->grounded = true;
                }
            } else if (item->grounded && item->source == HEALTH_PICKUP_SOURCE_STAGE) {
                item->grounded = false;
                item->bounce_state = 0;
            }
        }
        /* PS1 pickup_main animates only after a drop has become stationary. */
        if (!moving) {
            advance_animation(item);
        }
        if (item->source == HEALTH_PICKUP_SOURCE_DROP && item->lifetime != 0) {
            item->lifetime--;
        }
        if (item->source == HEALTH_PICKUP_SOURCE_DROP && item->lifetime == 0) {
            item->active = false;
            continue;
        }
        if (outside_camera(item, camera_world_x, camera_world_y)) {
            item->active = false;
            continue;
        }
        item->visible = item->lifetime >= HEALTH_PICKUP_BLINK_TICKS ||
                        (item->lifetime & 1u) == 0;
    }
}

static sprite_t *sprite_for(const health_pickup_pool_t *pool,
                            const health_pickup_t *item)
{
    if (item->subtype == HEALTH_PICKUP_SMALL_SUBTYPE) {
        static const uint8_t ids[] = { 0x1B, 0x1C, 0x1D, 0x1E, 0x20, 0x21 };
        for (size_t i = 0; i < sizeof(ids); i++) {
            if (ids[i] == item->frame_id) {
                return pool->small_frames[i];
            }
        }
        return NULL;
    }
    return item->frame_id < 10 ? pool->large_frames[item->frame_id] : NULL;
}

size_t health_pickup_pool_submit(const health_pickup_pool_t *pool,
                                 render_queue_t *queue,
                                 int camera_world_x,
                                 int camera_world_y)
{
    size_t submitted = 0;
    if (!pool || !queue) {
        return 0;
    }
    for (size_t i = 0; i < HEALTH_PICKUP_POOL_CAPACITY; i++) {
        const health_pickup_t *item = &pool->items[i];
        sprite_t *sprite;
        size_t count;
        const health_pickup_animation_step_t *step;
        int left;
        int top;
        if (!item->active || item->collecting || !item->visible ||
            !pool->assets_loaded) {
            continue;
        }
        sprite = sprite_for(pool, item);
        if (!sprite) {
            continue;
        }
        step = current_step(item, &count);
        (void)count;
        (void)step;
        left = item->subtype == HEALTH_PICKUP_SMALL_SUBTYPE
            ? -7 : (item->frame_id >= 6 ? -16 : -8);
        top = item->subtype == HEALTH_PICKUP_SMALL_SUBTYPE ? -6 : -8;
        render_queue_order_t order = {
            .group = 0, .priority = 6, .fixed_ot_slot = -1,
            .object_id = HEALTH_PICKUP_OBJECT_ID,
            .piece_serial = (uint16_t)i,
            .category = RENDER_QUEUE_CATEGORY_EFFECT,
        };
        if (render_queue_submit_full_sprite(
                queue, &order, sprite,
                item->x_fp / HEALTH_PICKUP_FIXED_ONE + left - camera_world_x,
                item->y_fp / HEALTH_PICKUP_FIXED_ONE + top - camera_world_y,
                false)) {
            submitted++;
        }
    }
    return submitted;
}
