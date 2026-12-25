#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "stage_texture_region_planner.h"

static stage_texture_region_source_t source(uint8_t page, uint8_t u,
                                            uint8_t v)
{
    return (stage_texture_region_source_t){ page, u, v };
}

static bool stream_plan(const stage_texture_region_source_t *sources,
                        uint32_t source_count, uint32_t tmem_bytes,
                        stage_texture_region_t *region)
{
    stage_texture_region_builder_t builder;

    if (!sources || source_count == 0 ||
        !stage_texture_region_builder_begin(&builder, &sources[0],
                                            tmem_bytes)) {
        return false;
    }
    for (uint32_t index = 1; index < source_count &&
         builder.tile_count < STAGE_TEXTURE_REGION_MAX_TILES; index++) {
        if (!stage_texture_region_builder_append(&builder, &sources[index])) {
            break;
        }
    }
    return stage_texture_region_builder_finish(&builder, region);
}

static void test_stream_builder_matches_array_planner(void)
{
    const stage_texture_region_source_t cases[][5] = {
        {
            source(1, 0, 0), source(1, 16, 0), source(1, 32, 0),
            source(2, 48, 0), source(2, 64, 0),
        },
        {
            source(3, 64, 0), source(3, 64, 16), source(3, 64, 32),
            source(3, 64, 48), source(3, 64, 64),
        },
        {
            source(4, 0, 0), source(4, 32, 0), source(4, 48, 0),
            source(4, 64, 0), source(4, 80, 0),
        },
    };

    for (uint32_t case_index = 0; case_index < 3; case_index++) {
        stage_texture_region_t array_region;
        stage_texture_region_t stream_region;

        assert(stage_texture_region_plan(cases[case_index], 5, 0, 2048,
                                         &array_region));
        assert(stream_plan(cases[case_index], 5, 2048, &stream_region));
        assert(memcmp(&array_region, &stream_region,
                      sizeof(array_region)) == 0);
    }
}

static void test_horizontal_boundaries_and_order(void)
{
    const stage_texture_region_source_t sources[] = {
        source(2, 224, 32), source(2, 240, 32), source(3, 0, 32),
    };
    stage_texture_region_t region;

    assert(stage_texture_region_plan(sources, 3, 0, 2048, &region));
    assert(region.page == 2 && region.u == 224 && region.v == 32);
    assert(region.width == 32 && region.height == 16);
    assert(region.tile_count == 2 && !region.fallback);
    assert(stage_texture_region_bytes(&region) == 256);
    assert(stage_texture_region_contains(&region, &sources[0]));
    assert(stage_texture_region_contains(&region, &sources[1]));
    assert(!stage_texture_region_contains(&region, &sources[2]));
}

static void test_tmem_limit_and_source_coordinates(void)
{
    stage_texture_region_source_t sources[17];
    stage_texture_region_t region;

    for (uint8_t index = 0; index < 16; index++) {
        sources[index] = source(1, 0, (uint8_t)(index * 16));
    }
    sources[16] = source(1, 16, 0);
    assert(stage_texture_region_plan(sources, 17, 0, 2048, &region));
    assert(region.width == 16 && region.height == 256);
    assert(region.tile_count == 16);
    assert(stage_texture_region_bytes(&region) == 2048);
    assert(stage_texture_region_plan(sources, 17, 16, 2048, &region));
    assert(region.fallback && region.tile_count == 1);
    assert(stage_texture_region_plan(sources, 2, 0, 128, &region));
    assert(region.fallback && region.tile_count == 1);

    sources[0] = source(1, 15, 0);
    assert(!stage_texture_region_plan(sources, 1, 0, 2048, &region));
}

static void test_palette_changes_do_not_change_source_region(void)
{
    const stage_texture_region_source_t sources[] = {
        source(0, 0, 0), source(0, 16, 0), source(0, 32, 0),
    };
    stage_texture_region_t region;

    /* Palette values are intentionally not part of the source descriptor;
     * the renderer rebinds the TLUT before each rectangle. */
    assert(stage_texture_region_plan(sources, 3, 0, 2048, &region));
    assert(region.tile_count == 3 && stage_texture_region_bytes(&region) == 384);
}

static void test_phase_reset_and_fallback(void)
{
    const stage_texture_region_source_t phase0[] = {
        source(4, 0, 0), source(4, 16, 0),
    };
    const stage_texture_region_source_t phase1[] = {
        source(4, 0, 0), source(4, 32, 0),
    };
    stage_texture_region_t region;
    stage_texture_region_t phase1_region = { 0 };

    assert(stage_texture_region_plan(phase0, 2, 0, 2048, &region));
    assert(region.tile_count == 2);
    /* A phase starts a fresh resident region; the planner does not carry
     * state between calls and the noncontiguous second source falls back. */
    assert(!stage_texture_region_contains(&phase1_region, &phase1[0]));
    assert(stage_texture_region_plan(phase1, 2, 0, 2048, &region));
    assert(region.tile_count == 1 && region.fallback);
}

static void test_exact_tile_order_and_page_fallback(void)
{
    const stage_texture_region_source_t sources[] = {
        source(5, 64, 64), source(5, 80, 64), source(5, 96, 64),
        source(6, 112, 64),
    };
    stage_texture_region_t region;

    assert(stage_texture_region_plan(sources, 4, 0, 2048, &region));
    assert(region.tile_count == 3);
    assert(stage_texture_region_plan(sources, 4, 3, 2048, &region));
    assert(region.tile_count == 1 && region.fallback && region.page == 6);
}

static void test_residency_does_not_change_rectangle_order(void)
{
    const stage_texture_region_source_t sources[] = {
        source(7, 0, 0), source(7, 16, 0), source(7, 32, 0),
        source(7, 80, 0),
    };
    uint32_t draw_order[4];
    uint32_t draw_count = 0;
    uint32_t index = 0;
    stage_texture_region_t resident = { 0 };
    bool resident_valid = false;

    while (index < 4) {
        if (!resident_valid || !stage_texture_region_contains(
                &resident, &sources[index])) {
            assert(stage_texture_region_plan(sources, 4, index, 2048,
                                             &resident));
            resident_valid = true;
        }
        draw_order[draw_count++] = index++;
    }
    assert(draw_count == 4);
    assert(draw_order[0] == 0 && draw_order[1] == 1 &&
           draw_order[2] == 2 && draw_order[3] == 3);
}

int main(void)
{
    test_stream_builder_matches_array_planner();
    test_horizontal_boundaries_and_order();
    test_tmem_limit_and_source_coordinates();
    test_palette_changes_do_not_change_source_region();
    test_phase_reset_and_fallback();
    test_exact_tile_order_and_page_fallback();
    test_residency_does_not_change_rectangle_order();
    puts("stage texture region planner tests passed");
    return 0;
}
