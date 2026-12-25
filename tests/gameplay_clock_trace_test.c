#include <assert.h>
#include <stdint.h>

#include "gameplay_clock_trace.h"

static uint32_t test_vblank;

uint32_t mmx4_display_vblank_count(void)
{
    return test_vblank;
}

int main(void)
{
    gameplay_clock_trace_init();
    assert(!gameplay_clock_trace_capture_active());

    gameplay_clock_trace_projectile_motion(
        7, 100, 0, 11, 100, 200, 5, 0, 4, 120, 200, true, true);
    assert(gameplay_clock_trace_capture_active());
    gameplay_clock_trace_projectile_collision(
        7, 100, 0, 11, 120, 200, false);

    test_vblank = 196;
    gameplay_clock_trace_frame(103, test_vblank, 1, 1);
    assert(!gameplay_clock_trace_capture_active());
    gameplay_clock_trace_flush_if_ready(103, test_vblank);

    gameplay_clock_trace_set_context(104, 200, 2);
    gameplay_clock_trace_core_attack(1, 12, 15, 2, 32, 17, 0, 1, 30);
    assert(gameplay_clock_trace_capture_active());
    gameplay_clock_trace_core_frame(1, 17, 1, 30, 2, 4);
    test_vblank = 296;
    gameplay_clock_trace_flush_if_ready(200, test_vblank);
    assert(!gameplay_clock_trace_capture_active());
    return 0;
}
