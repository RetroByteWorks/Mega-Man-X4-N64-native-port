#include "hardware_budget_diagnostic.h"

#include <libdragon.h>

#if HARDWARE_BUDGET_DIAGNOSTIC

#define HARDWARE_BUDGET_WINDOW_FRAMES 120u

typedef struct {
    uint32_t frames;
    uint32_t window_index;
    const char *workload;
    bool measurement;
    uint32_t frame_processing_sum_us;
    uint32_t frame_processing_max_us;
    uint32_t framebuffer_acquisition_sum_us;
    uint32_t frame_period_sum_us;
    uint32_t simulation_ticks;
    uint32_t first_vblank;
    uint32_t last_vblank;
    uint32_t boundary_mismatch_count;
} hardware_budget_window_t;

static hardware_budget_window_t window;
static uint32_t sampled_peak_heap_used;

void hardware_budget_diagnostic_init(void)
{
    window = (hardware_budget_window_t){ 0 };
    sampled_peak_heap_used = 0;
}

void hardware_budget_diagnostic_memory_snapshot(const char *boundary)
{
    heap_stats_t heap;
    sys_get_heap_stats(&heap);

    int heap_free = heap.total - heap.used;
    if (heap_free < 0) {
        heap_free = 0;
    }
    if ((uint32_t)heap.used > sampled_peak_heap_used) {
        sampled_peak_heap_used = (uint32_t)heap.used;
    }

    debugf("hardware-budget-memory: boundary=%s rdram_total_bytes=%u "
           "heap_capacity_bytes=%u heap_used_bytes=%u heap_free_bytes=%u "
           "sampled_peak_heap_usage_bytes=%u "
           "sampled_peak_is_allocator_high_water=0\n",
           boundary ? boundary : "unknown",
           (unsigned)get_memory_size(), (unsigned)heap.total,
           (unsigned)heap.used, (unsigned)heap_free,
           (unsigned)sampled_peak_heap_used);
}

static void hardware_budget_diagnostic_emit_window(void)
{
    uint32_t display_rate_fps_x1000 = (uint32_t)(
        display_get_fps() * 1000.0f + 0.5f);
    uint32_t frame_count = window.frames ? window.frames : 1u;
    uint32_t vblank_delta = window.last_vblank - window.first_vblank;

    debugf("hardware-budget: window=%u workload=%s phase=%s frames=%u "
           "avg_frame_processing_us=%u max_frame_processing_us=%u "
           "avg_framebuffer_acquisition_wait_us=%u avg_frame_period_us=%u "
           "display_show_completion_rate_fps_x1000=%u "
           "display_show_rate_is_exact_vi_scanout_fps=0 "
           "vblank_count_delta=%u simulation_tick_count=%u "
           "rspq_backpressure=unavailable rdp_execution=unavailable "
           "boundary_mismatches=%u\n",
           (unsigned)window.window_index,
           window.workload ? window.workload : "unknown",
           window.measurement ? "measurement" : "warmup",
           (unsigned)window.frames,
           (unsigned)(window.frame_processing_sum_us / frame_count),
           (unsigned)window.frame_processing_max_us,
           (unsigned)(window.framebuffer_acquisition_sum_us / frame_count),
           (unsigned)(window.frame_period_sum_us / frame_count),
           (unsigned)display_rate_fps_x1000, (unsigned)vblank_delta,
           (unsigned)window.simulation_ticks,
           (unsigned)window.boundary_mismatch_count);
    debugf("hardware-budget: stage_metrics_source=existing_stage_profile "
           "stage_counters_source=existing_renderer_benchmark "
           "detailed_per_tile_timing=disabled\n");

    window = (hardware_budget_window_t){
        .window_index = window.window_index + 1u,
    };
}

void hardware_budget_diagnostic_frame_end(
    const char *workload, bool measurement, uint32_t frame_start_vblank,
    uint32_t frame_end_vblank, uint32_t frame_processing_us,
    uint32_t framebuffer_acquisition_us, uint32_t frame_period_us,
    uint32_t simulation_ticks)
{
    if (window.frames == 0u) {
        window.workload = workload;
        window.measurement = measurement;
        window.first_vblank = frame_start_vblank;
    } else if (window.workload != workload ||
               window.measurement != measurement) {
        window.boundary_mismatch_count++;
    }

    window.frames++;
    window.last_vblank = frame_end_vblank;
    window.frame_processing_sum_us += frame_processing_us;
    if (frame_processing_us > window.frame_processing_max_us) {
        window.frame_processing_max_us = frame_processing_us;
    }
    window.framebuffer_acquisition_sum_us += framebuffer_acquisition_us;
    window.frame_period_sum_us += frame_period_us;
    window.simulation_ticks += simulation_ticks;

    if (window.frames == HARDWARE_BUDGET_WINDOW_FRAMES) {
        hardware_budget_diagnostic_emit_window();
    }
}

void hardware_budget_diagnostic_benchmark_complete(void)
{
    hardware_budget_diagnostic_memory_snapshot("benchmark_complete");
}

#endif
