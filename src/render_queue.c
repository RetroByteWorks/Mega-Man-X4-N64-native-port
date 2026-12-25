#include "render_queue.h"

#include <string.h>

static const render_queue_order_config_t default_order_config = {
    { 3, 4, 5, 6 },
};

static bool order_metadata_valid(const render_queue_order_t *order)
{
    if (!order) {
        return false;
    }
    if (order->group >= RENDER_QUEUE_GROUP_COUNT) {
        return false;
    }
    if (order->priority >= RENDER_QUEUE_PRIORITY_COUNT) {
        return false;
    }
    if (order->fixed_ot_slot < -1) {
        return false;
    }
    return true;
}

static bool command_valid(const render_queue_command_t *command)
{
    if (!command) {
        return false;
    }

    switch (command->type) {
    case RENDER_QUEUE_COMMAND_FULL_SPRITE:
        return command->data.full_sprite.sprite != NULL;
    case RENDER_QUEUE_COMMAND_CROPPED_SPRITE:
        return command->data.cropped_sprite.sprite != NULL &&
               command->data.cropped_sprite.source.width >= 0 &&
               command->data.cropped_sprite.source.height >= 0;
    default:
        return false;
    }
}

static int resolved_ot_slot(const render_queue_t *queue,
                            const render_queue_item_t *item)
{
    if (item->order.fixed_ot_slot >= 0) {
        return item->order.fixed_ot_slot;
    }
    return queue->config.group_ot_slot[item->order.group];
}

static bool item_precedes_bucketed(const render_queue_t *queue,
                                   const render_queue_item_t *left,
                                   const render_queue_item_t *right)
{
    int left_slot = resolved_ot_slot(queue, left);
    int right_slot = resolved_ot_slot(queue, right);

    /* DrawOTag starts at the end of the OT and walks toward the start. */
    if (left_slot != right_slot) {
        return left_slot > right_slot;
    }

    /* func_80024260 inserts priority lists in increasing order, leaving
       the highest priority list at the front of the final chain. */
    if (left->order.priority != right->order.priority) {
        return left->order.priority > right->order.priority;
    }

    return left->submission_serial < right->submission_serial;
}

static void report_invalid_submission(render_queue_t *queue)
{
    queue->rejected_count++;
    debugf("render_queue: rejected invalid submission\n");
}

void render_queue_init(render_queue_t *queue,
                       render_queue_order_mode_t mode,
                       const render_queue_order_config_t *config)
{
    if (!queue) {
        return;
    }

    memset(queue, 0, sizeof(*queue));
    queue->mode = mode;
    queue->config = config ? *config : default_order_config;
    queue->next_submission_serial = 1;
}

void render_queue_reset(render_queue_t *queue)
{
    if (!queue) {
        return;
    }

    queue->item_count = 0;
    queue->next_submission_serial = 1;
    queue->overflow_count = 0;
    queue->rejected_count = 0;
    queue->overflowed = false;
    memset(queue->bucket_counts, 0, sizeof(queue->bucket_counts));
}

bool render_queue_submit(render_queue_t *queue,
                         const render_queue_order_t *order,
                         const render_queue_command_t *command)
{
    render_queue_item_t *item;

    if (!queue || !order_metadata_valid(order) || !command_valid(command)) {
        if (queue) {
            report_invalid_submission(queue);
        }
        return false;
    }

    if (queue->item_count >= RENDER_QUEUE_MAX_ITEMS) {
        queue->overflowed = true;
        queue->overflow_count++;
        queue->rejected_count++;
        debugf("render_queue: capacity %u exceeded; item dropped\n",
               (unsigned)RENDER_QUEUE_MAX_ITEMS);
        return false;
    }

    item = &queue->items[queue->item_count++];
    item->order = *order;
    item->command = *command;
    item->submission_serial = queue->next_submission_serial++;
    queue->bucket_counts[order->group][order->priority]++;
    return true;
}

bool render_queue_submit_full_sprite(render_queue_t *queue,
                                     const render_queue_order_t *order,
                                     sprite_t *sprite,
                                     int x, int y, bool flip_x)
{
    render_queue_command_t command;

    memset(&command, 0, sizeof(command));
    command.type = RENDER_QUEUE_COMMAND_FULL_SPRITE;
    command.data.full_sprite.sprite = sprite;
    command.data.full_sprite.x = (int16_t)x;
    command.data.full_sprite.y = (int16_t)y;
    command.data.full_sprite.flip_x = flip_x;
    return render_queue_submit(queue, order, &command);
}

bool render_queue_submit_cropped_sprite(render_queue_t *queue,
                                        const render_queue_order_t *order,
                                        sprite_t *sprite,
                                        const render_queue_rect_t *source,
                                        int x, int y, bool flip_x)
{
    render_queue_command_t command;

    if (!source) {
        if (queue) {
            report_invalid_submission(queue);
        }
        return false;
    }

    memset(&command, 0, sizeof(command));
    command.type = RENDER_QUEUE_COMMAND_CROPPED_SPRITE;
    command.data.cropped_sprite.sprite = sprite;
    command.data.cropped_sprite.source = *source;
    command.data.cropped_sprite.x = (int16_t)x;
    command.data.cropped_sprite.y = (int16_t)y;
    command.data.cropped_sprite.flip_x = flip_x;
    return render_queue_submit(queue, order, &command);
}

void render_queue_flush_span(render_queue_t *queue,
                             uint16_t start,
                             uint16_t end,
                             render_queue_emit_fn emit,
                             void *context)
{
    render_queue_item_t *ordered[RENDER_QUEUE_MAX_ITEMS];
    uint16_t count;

    if (!queue) {
        return;
    }

    if (start > queue->item_count) {
        start = queue->item_count;
    }
    if (end > queue->item_count) {
        end = queue->item_count;
    }
    if (end < start) {
        end = start;
    }

    count = (uint16_t)(end - start);
    for (uint16_t i = 0; i < count; i++) {
        ordered[i] = &queue->items[start + i];
    }

    /* Stable insertion sort keeps submission order for equal keys. */
    if (queue->mode == RENDER_QUEUE_BUCKETED_ORDER) {
        for (uint16_t i = 1; i < count; i++) {
            render_queue_item_t *value = ordered[i];
            uint16_t j = i;

            while (j > 0 && item_precedes_bucketed(queue, value,
                                                    ordered[j - 1])) {
                ordered[j] = ordered[j - 1];
                j--;
            }
            ordered[j] = value;
        }
    }

    if (emit) {
        for (uint16_t i = 0; i < count; i++) {
            emit(ordered[i], context);
        }
    }

}

void render_queue_flush(render_queue_t *queue,
                        render_queue_emit_fn emit,
                        void *context)
{
    if (!queue) {
        return;
    }

    render_queue_flush_span(queue, 0, queue->item_count, emit, context);
    render_queue_report_overflow(queue);
}

void render_queue_report_overflow(const render_queue_t *queue)
{
    if (queue && queue->overflowed) {
        debugf("render_queue: %u submission(s) dropped at capacity\n",
               (unsigned)queue->overflow_count);
    }
}

uint16_t render_queue_count(const render_queue_t *queue)
{
    return queue ? queue->item_count : 0;
}

uint32_t render_queue_overflow_count(const render_queue_t *queue)
{
    return queue ? queue->overflow_count : 0;
}

bool render_queue_has_overflowed(const render_queue_t *queue)
{
    return queue ? queue->overflowed : false;
}

const render_queue_item_t *render_queue_last_item(const render_queue_t *queue)
{
    if (!queue || queue->item_count == 0) {
        return NULL;
    }
    return &queue->items[queue->item_count - 1u];
}
