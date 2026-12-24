#include "stage_renderer_benchmark.h"

static void stage_renderer_benchmark_camera_for_workload(
    stage_renderer_benchmark_workload_t workload, uint32_t measurement_frame,
    int16_t *world_x, int16_t *world_y)
{
    switch (workload) {
    case STAGE_RENDERER_BENCHMARK_HORIZONTAL:
        /* Stay inside the ST00_00 pre-core camera envelope while exercising
         * changing horizontal visibility and region residency. */
        *world_x = (int16_t)(128 + measurement_frame * 16u);
        *world_y = 256;
        break;
    case STAGE_RENDERER_BENCHMARK_VERTICAL:
        *world_x = 128;
        *world_y = (int16_t)(256 + measurement_frame);
        break;
    case STAGE_RENDERER_BENCHMARK_DENSE:
        /* This is the previously modeled dense-geometry observation point. */
        *world_x = 3584;
        *world_y = 256;
        break;
    case STAGE_RENDERER_BENCHMARK_STATIONARY:
    default:
        *world_x = 40;
        *world_y = 256;
        break;
    }
}

bool stage_renderer_benchmark_camera(
    uint32_t frame, int16_t *world_x, int16_t *world_y,
    stage_renderer_benchmark_workload_t *workload, bool *measurement)
{
    if (!world_x || !world_y || !workload || !measurement ||
        frame >= STAGE_RENDERER_BENCHMARK_TOTAL_FRAMES) {
        return false;
    }

    const uint32_t workload_index =
        frame / STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES;
    const uint32_t window_frame =
        frame % STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES;
    const bool is_measurement =
        window_frame >= STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES;
    const uint32_t measurement_frame = is_measurement
        ? window_frame - STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES : 0u;

    *workload = (stage_renderer_benchmark_workload_t)workload_index;
    *measurement = is_measurement;
    stage_renderer_benchmark_camera_for_workload(
        *workload, measurement_frame, world_x, world_y);
    return true;
}

const char *stage_renderer_benchmark_workload_name(
    stage_renderer_benchmark_workload_t workload)
{
    switch (workload) {
    case STAGE_RENDERER_BENCHMARK_HORIZONTAL:
        return "horizontal";
    case STAGE_RENDERER_BENCHMARK_VERTICAL:
        return "vertical";
    case STAGE_RENDERER_BENCHMARK_DENSE:
        return "dense";
    case STAGE_RENDERER_BENCHMARK_STATIONARY:
    default:
        return "stationary";
    }
}
