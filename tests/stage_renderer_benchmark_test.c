#include "stage_renderer_benchmark.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    int16_t x = 0;
    int16_t y = 0;
    stage_renderer_benchmark_workload_t workload;
    bool measurement = false;

    assert(!stage_renderer_benchmark_camera(
        STAGE_RENDERER_BENCHMARK_TOTAL_FRAMES, &x, &y, &workload,
        &measurement));
    assert(stage_renderer_benchmark_camera(
        0, &x, &y, &workload, &measurement));
    assert(workload == STAGE_RENDERER_BENCHMARK_STATIONARY);
    assert(!measurement && x == 40 && y == 256);
    assert(stage_renderer_benchmark_camera(
        STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES, &x, &y, &workload,
        &measurement));
    assert(measurement && x == 40 && y == 256);

    const uint32_t horizontal_start =
        STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES +
        STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES;
    assert(stage_renderer_benchmark_camera(
        horizontal_start, &x, &y, &workload, &measurement));
    assert(workload == STAGE_RENDERER_BENCHMARK_HORIZONTAL);
    assert(measurement && x == 128 && y == 256);
    assert(stage_renderer_benchmark_camera(
        horizontal_start + STAGE_RENDERER_BENCHMARK_MEASUREMENT_FRAMES - 1u,
        &x, &y, &workload, &measurement));
    assert(x == (int16_t)(128 + 119 * 16) && y == 256);

    const uint32_t vertical_start =
        2u * STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES +
        STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES;
    assert(stage_renderer_benchmark_camera(
        vertical_start + 17u, &x, &y, &workload, &measurement));
    assert(workload == STAGE_RENDERER_BENCHMARK_VERTICAL);
    assert(measurement && x == 128 && y == 273);

    const uint32_t dense_start =
        3u * STAGE_RENDERER_BENCHMARK_WINDOW_FRAMES +
        STAGE_RENDERER_BENCHMARK_WARMUP_FRAMES;
    assert(stage_renderer_benchmark_camera(
        dense_start, &x, &y, &workload, &measurement));
    assert(workload == STAGE_RENDERER_BENCHMARK_DENSE);
    assert(measurement && x == 3584 && y == 256);
    assert(strcmp(stage_renderer_benchmark_workload_name(workload), "dense") == 0);
    return 0;
}
