#include <assert.h>
#include <stdio.h>

#include "stage_ci4_descriptor.h"

static stage_ci4_descriptor_t descriptor(uint8_t palette, uint16_t u,
                                         uint16_t v, uint16_t width,
                                         uint16_t height)
{
    stage_ci4_descriptor_t result;
    assert(stage_ci4_descriptor_build(&result, palette, 0, u, v, width,
                                      height));
    return result;
}

static void test_horizontal_regions_keep_pitch_and_bounds(void)
{
    const stage_ci4_descriptor_t width16 = descriptor(2, 32, 48, 16, 16);
    const stage_ci4_descriptor_t width32 = descriptor(3, 64, 80, 32, 16);
    const stage_ci4_descriptor_t width64 = descriptor(4, 96, 112, 64, 16);

    assert(width16.tmem_pitch == 8 && width16.s0 == 32 && width16.s1 == 48);
    assert(width16.t0 == 48 && width16.t1 == 64);
    assert(width32.tmem_pitch == 16 && width32.s0 == 64 && width32.s1 == 96);
    assert(width64.tmem_pitch == 32 && width64.s0 == 96 && width64.s1 == 160);
}

static void test_vertical_regions_keep_pitch_and_bounds(void)
{
    const stage_ci4_descriptor_t region = descriptor(5, 16, 32, 16, 128);

    assert(region.tmem_pitch == 8);
    assert(region.s0 == 16 && region.t0 == 32);
    assert(region.s1 == 32 && region.t1 == 160);
}

static void test_tmem_limit_and_multiple_widths(void)
{
    stage_ci4_descriptor_t result;

    assert(stage_ci4_descriptor_build(&result, 0, 0, 0, 0, 256, 16));
    assert(result.tmem_pitch == 128);
    assert(stage_ci4_descriptor_build(&result, 0, 0, 0, 0, 16, 256));
    assert(result.tmem_pitch == 8);
    assert(!stage_ci4_descriptor_build(&result, 0, 0, 0, 0, 32, 129));
    assert(!stage_ci4_descriptor_build(&result, 0, 0, 0, 0, 16, 257));
}

static void test_palette_rebind_preserves_resident_state(void)
{
    stage_ci4_descriptor_t resident = descriptor(1, 48, 64, 48, 16);
    const stage_ci4_descriptor_t rebound = descriptor(9, 48, 64, 48, 16);

    assert(rebound.tmem_addr == resident.tmem_addr);
    assert(rebound.tmem_pitch == resident.tmem_pitch);
    assert(rebound.s0 == resident.s0 && rebound.s1 == resident.s1);
    assert(rebound.t0 == resident.t0 && rebound.t1 == resident.t1);
    assert(rebound.palette_slot != resident.palette_slot);
}

static void test_single_tile_fallback(void)
{
    const stage_ci4_descriptor_t fallback = descriptor(7, 240, 224, 16, 16);

    assert(fallback.tmem_addr == 0 && fallback.tmem_pitch == 8);
    assert(fallback.s0 == 240 && fallback.s1 == 256);
    assert(fallback.t0 == 224 && fallback.t1 == 240);
}

int main(void)
{
    test_horizontal_regions_keep_pitch_and_bounds();
    test_vertical_regions_keep_pitch_and_bounds();
    test_tmem_limit_and_multiple_widths();
    test_palette_rebind_preserves_resident_state();
    test_single_tile_fallback();
    puts("stage CI4 descriptor tests passed");
    return 0;
}
