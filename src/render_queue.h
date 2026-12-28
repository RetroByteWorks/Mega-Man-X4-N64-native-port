#ifndef MMX4_RENDER_QUEUE_H
#define MMX4_RENDER_QUEUE_H

#include <stdbool.h>
#include <stdint.h>

#include <libdragon.h>

#define RENDER_QUEUE_GROUP_COUNT 4
#define RENDER_QUEUE_PRIORITY_COUNT 8
#define RENDER_QUEUE_MAX_ITEMS 512

typedef enum {
    RENDER_QUEUE_FIXED_ORDER = 0,
    RENDER_QUEUE_BUCKETED_ORDER = 1,
} render_queue_order_mode_t;

typedef enum {
    RENDER_QUEUE_COMMAND_FULL_SPRITE = 0,
    RENDER_QUEUE_COMMAND_CROPPED_SPRITE = 1,
} render_queue_command_type_t;

typedef enum {
    RENDER_QUEUE_CATEGORY_UNSPECIFIED = 0,
    RENDER_QUEUE_CATEGORY_CHARACTER,
    RENDER_QUEUE_CATEGORY_ARMOR,
    RENDER_QUEUE_CATEGORY_PROJECTILE,
    RENDER_QUEUE_CATEGORY_ENEMY,
    RENDER_QUEUE_CATEGORY_EFFECT,
    RENDER_QUEUE_CATEGORY_BACKGROUND,
    RENDER_QUEUE_CATEGORY_OVERLAY,
    RENDER_QUEUE_CATEGORY_UI,
} render_queue_category_t;

typedef struct {
    int16_t x;
    int16_t y;
    int16_t width;
    int16_t height;
} render_queue_rect_t;

/* Ordering metadata is intentionally separate from command data. */
typedef struct {
    uint8_t group;
    uint8_t priority;
    int8_t fixed_ot_slot; /* -1 selects the configured group slot */
    uint16_t object_id;
    uint16_t piece_serial;
    render_queue_category_t category;
} render_queue_order_t;

typedef struct {
    sprite_t *sprite;
    int16_t x;
    int16_t y;
    bool flip_x;
} render_queue_full_sprite_command_t;

typedef struct {
    sprite_t *sprite;
    render_queue_rect_t source;
    int16_t x;
    int16_t y;
    bool flip_x;
} render_queue_cropped_sprite_command_t;

typedef struct {
    render_queue_command_type_t type;
    union {
        render_queue_full_sprite_command_t full_sprite;
        render_queue_cropped_sprite_command_t cropped_sprite;
    } data;
} render_queue_command_t;

typedef struct {
    render_queue_order_t order;
    render_queue_command_t command;
    uint32_t submission_serial;
} render_queue_item_t;

typedef struct {
    int8_t group_ot_slot[RENDER_QUEUE_GROUP_COUNT];
} render_queue_order_config_t;

typedef struct {
    render_queue_item_t items[RENDER_QUEUE_MAX_ITEMS];
    uint16_t item_count;
    uint32_t next_submission_serial;
    uint32_t overflow_count; /* submissions dropped because storage is full */
    uint32_t rejected_count; /* invalid metadata or capacity-rejected submissions */
    uint16_t bucket_counts[RENDER_QUEUE_GROUP_COUNT]
                          [RENDER_QUEUE_PRIORITY_COUNT];
    render_queue_order_mode_t mode;
    render_queue_order_config_t config;
    bool overflowed;
} render_queue_t;

typedef void (*render_queue_emit_fn)(const render_queue_item_t *item,
                                     void *context);

/* Initializes a queue. A NULL config selects the default [3, 4, 5, 6] map. */
void render_queue_init(render_queue_t *queue,
                       render_queue_order_mode_t mode,
                       const render_queue_order_config_t *config);

/* Removes all queued items and clears the overflow latch/counters. */
void render_queue_reset(render_queue_t *queue);

/* Returns false and drops the item if storage is exhausted or metadata is invalid. */
bool render_queue_submit(render_queue_t *queue,
                         const render_queue_order_t *order,
                         const render_queue_command_t *command);

bool render_queue_submit_full_sprite(render_queue_t *queue,
                                     const render_queue_order_t *order,
                                     sprite_t *sprite,
                                     int x, int y, bool flip_x);

bool render_queue_submit_cropped_sprite(render_queue_t *queue,
                                        const render_queue_order_t *order,
                                        sprite_t *sprite,
                                        const render_queue_rect_t *source,
                                        int x, int y, bool flip_x);

/* Emits queued items in the selected ordering mode without rendering them. */
void render_queue_flush(render_queue_t *queue,
                        render_queue_emit_fn emit,
                        void *context);

/* Emits a bounded half-open item span in the queue's selected order. The
 * queue remains intact; overflow reporting is reserved for render_queue_flush. */
void render_queue_flush_span(render_queue_t *queue,
                             uint16_t start,
                             uint16_t end,
                             render_queue_emit_fn emit,
                             void *context);

void render_queue_report_overflow(const render_queue_t *queue);

uint16_t render_queue_count(const render_queue_t *queue);
uint32_t render_queue_overflow_count(const render_queue_t *queue);
bool render_queue_has_overflowed(const render_queue_t *queue);

/* Returns the most recently submitted item without changing queue ownership. */
const render_queue_item_t *render_queue_last_item(const render_queue_t *queue);

#endif
