#ifndef MMX4_HARDWARE_BUDGET_DIAGNOSTIC_H
#define MMX4_HARDWARE_BUDGET_DIAGNOSTIC_H

#include <stdbool.h>
#include <stdint.h>

#ifndef HARDWARE_BUDGET_DIAGNOSTIC
#define HARDWARE_BUDGET_DIAGNOSTIC 0
#endif

#if HARDWARE_BUDGET_DIAGNOSTIC
void hardware_budget_diagnostic_init(void);
void hardware_budget_diagnostic_memory_snapshot(const char *boundary);
void hardware_budget_diagnostic_frame_end(
    const char *workload, bool measurement, uint32_t frame_start_vblank,
    uint32_t frame_end_vblank, uint32_t frame_processing_us,
    uint32_t framebuffer_acquisition_us, uint32_t frame_period_us,
    uint32_t simulation_ticks);
void hardware_budget_diagnostic_benchmark_complete(void);
#else
static inline void hardware_budget_diagnostic_init(void) {}
static inline void hardware_budget_diagnostic_memory_snapshot(
    const char *boundary)
{
    (void)boundary;
}
static inline void hardware_budget_diagnostic_frame_end(
    const char *workload, bool measurement, uint32_t frame_start_vblank,
    uint32_t frame_end_vblank, uint32_t frame_processing_us,
    uint32_t framebuffer_acquisition_us, uint32_t frame_period_us,
    uint32_t simulation_ticks)
{
    (void)workload;
    (void)measurement;
    (void)frame_start_vblank;
    (void)frame_end_vblank;
    (void)frame_processing_us;
    (void)framebuffer_acquisition_us;
    (void)frame_period_us;
    (void)simulation_ticks;
}
static inline void hardware_budget_diagnostic_benchmark_complete(void) {}
#endif

#endif
