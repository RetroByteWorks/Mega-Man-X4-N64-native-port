#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

#include "render_queue.h"

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

typedef struct {
    uint32_t serials[RENDER_QUEUE_MAX_ITEMS];
    uint16_t count;
} capture_t;

static void capture(const render_queue_item_t *item, void *context)
{
    capture_t *output = context;
    output->serials[output->count++] = item->submission_serial;
}

static uint64_t monotonic_ns(void)
{
    struct timeval now;
    gettimeofday(&now, NULL);
    return (uint64_t)now.tv_sec * 1000000000ull +
           (uint64_t)now.tv_usec * 1000ull;
}

int main(void)
{
    render_queue_t queue;
    render_queue_order_config_t config = {{ 2, 4, 6, 8 }};
    sprite_t sprite = { 32, 32 };
    render_queue_init(&queue, RENDER_QUEUE_BUCKETED_ORDER, &config);

    const render_queue_order_t orders[] = {
        { 0, 0, -1, 10, 0, RENDER_QUEUE_CATEGORY_CHARACTER },
        { 3, 1, -1, 11, 0, RENDER_QUEUE_CATEGORY_OVERLAY },
        { 1, 7, -1, 12, 0, RENDER_QUEUE_CATEGORY_PROJECTILE },
        { 1, 2, -1, 13, 0, RENDER_QUEUE_CATEGORY_EFFECT },
        { 2, 4, -1, 14, 0, RENDER_QUEUE_CATEGORY_BACKGROUND },
    };
    for (uint16_t i = 0; i < 5; i++) {
        require(render_queue_submit_full_sprite(&queue, &orders[i], &sprite,
                                                i, i, false),
                "failed to submit render queue fixture");
    }

    capture_t full = {0};
    capture_t span = {0};
    render_queue_flush(&queue, capture, &full);
    render_queue_flush_span(&queue, 0, queue.item_count, capture, &span);
    require(full.count == span.count, "full and span flush counts differ");
    for (uint16_t i = 0; i < full.count; i++) {
        require(full.serials[i] == span.serials[i],
                "full and span flush ordering differs");
    }

    capture_t middle = {0};
    render_queue_flush_span(&queue, 1, 4, capture, &middle);
    require(middle.count == 3, "bounded span emitted the wrong number of items");
    require(queue.item_count == 5, "span flush mutated queue ownership");

    /* Measure the current implementation's two public paths. This is a host
     * timing observation only; the reference ELF comparison is separate. */
    uint64_t start = monotonic_ns();
    for (int iteration = 0; iteration < 10000; iteration++) {
        render_queue_flush_span(&queue, 0, queue.item_count, NULL, NULL);
    }
    uint64_t span_ns = monotonic_ns() - start;
    start = monotonic_ns();
    for (int iteration = 0; iteration < 10000; iteration++) {
        render_queue_flush(&queue, NULL, NULL);
    }
    uint64_t full_ns = monotonic_ns() - start;

    printf("render_queue span semantics: PASS items=%u span_ns=%llu full_ns=%llu "
           "delta_ns=%lld\n", queue.item_count,
           (unsigned long long)span_ns, (unsigned long long)full_ns,
           (long long)span_ns - (long long)full_ns);
    return EXIT_SUCCESS;
}
