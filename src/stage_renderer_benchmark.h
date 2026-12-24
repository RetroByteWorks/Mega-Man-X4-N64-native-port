#ifndef MMX4_STAGE_RENDERER_BENCHMARK_H
#define MMX4_STAGE_RENDERER_BENCHMARK_H

#include <stdbool.h>
#include <stdint.h>

/* Each workload gets a full 120-frame warm-up followed by a separate
 * 120-frame measurement window.  The camera is the only state overridden by
 * this diagnostic; simulation, palette animation, and character rendering
 * continue through the normal production path. */
#define STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES 120u
#define STAGE_RENDERER_BENCHMARK_MEASUREMENT_FRAMES 120u
#define STAGE_RENDERER_BENCHMARK_WORKLOAD_COUNT 4u
#define STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES \
    (STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES + \
     STAGE_RENDERER_BENCHMARK_MEASUREMENT_FRAMES)
#define STAGE_RENDERER_BENCHMARK_TOTAL_FRAMES \
    (STAGE_RENDERER_BENCHMARK_WORKLOAD_COUNT * \
     STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES)

typedef enum {
    STAGE_RENDERER_BENCHMARK_STATIONARY = 0,
    STAGE_RENDERER_BENCHMARK_HORIZONTAL,
    STAGE_RENDERER_BENCHMARK_VERTICAL,
    STAGE_RENDERER_BENCHMARK_DENSE,
} stage_renderer_benchmark_workload_t;

bool stage_renderer_benchmark_camera(
    uint32_t frame, int16_t *world_x, int16_t *world_y,
    stage_renderer_benchmark_workload_t *workload, bool *measurement);

const char *stage_renderer_benchmark_workload_name(
    stage_renderer_benchmark_workload_t workload);

#endif
