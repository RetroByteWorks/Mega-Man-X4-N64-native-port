#include "stage_collision.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* A compact host-side STG0 view. These replacements exercise the production
 * collision module without linking libdragon or changing the ROM asset path. */
static uint8_t test_layer_maps[STG0_LAYER_COUNT * STG0_LAYOUT_WIDTH *
                               STG0_LAYOUT_HEIGHT];
static uint16_t test_blocks[2 * 16 * 16];
static uint32_t test_descriptors[8];
static stage_asset_t test_asset;

uint8_t stage_asset_layer_map(const stage_asset_t *asset, uint32_t layer,
                              uint32_t block_x, uint32_t block_y)
{
    const uint8_t *maps = asset->layer_maps;
    return maps[layer * STG0_LAYOUT_WIDTH * STG0_LAYOUT_HEIGHT +
               block_y * STG0_LAYOUT_WIDTH + block_x];
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset, uint32_t block,
                                uint32_t tile_x, uint32_t tile_y)
{
    const uint16_t *blocks = (const uint16_t *)asset->blocks;
    return blocks[block * 16u * 16u + tile_y * 16u + tile_x];
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset, uint32_t index)
{
    const uint32_t *descriptors = (const uint32_t *)asset->descriptors;
    return descriptors[index];
}

static void set_tile_attribute(int world_x, int world_y, uint16_t descriptor)
{
    int block_y = world_y / 256;
    int tile_x = (world_x % 256) / 16;
    int tile_y = (world_y % 256) / 16;
    assert(block_y == 0);
    test_blocks[256 + tile_y * 16 + tile_x] = descriptor;
}

static void set_tile_row(int tile_y, uint16_t descriptor)
{
    for (int tile_x = 0; tile_x < 16; tile_x++) {
        set_tile_attribute(tile_x * 16, tile_y * 16, descriptor);
    }
}

static void setup_asset(void)
{
    memset(test_layer_maps, 0, sizeof(test_layer_maps));
    memset(test_blocks, 0, sizeof(test_blocks));
    memset(test_descriptors, 0, sizeof(test_descriptors));
    for (uint32_t i = 0; i < STG0_LAYOUT_WIDTH * STG0_LAYOUT_HEIGHT; i++) {
        test_layer_maps[i] = 1;
    }
    test_descriptors[1] = 0x38; /* solid, climbable wall */
    test_descriptors[2] = 0x21; /* flat ground */
    test_descriptors[3] = 1;    /* PS1 rising slope */
    test_descriptors[4] = 0x3E; /* spike wall/ground */
    test_descriptors[5] = 0x39; /* solid, non-climbable wall */
    test_asset = (stage_asset_t){
        .layer_maps = test_layer_maps,
        .blocks = (const uint8_t *)test_blocks,
        .descriptors = (const uint8_t *)test_descriptors,
        .block_count = 2,
        .descriptor_count = 8,
    };
}

static void test_attribute_boundaries(void)
{
    set_tile_attribute(256, 0, 1);
    assert(stage_collision_attribute(&test_asset, 255, 0) == 0);
    assert(stage_collision_attribute(&test_asset, 256, 0) == 0x38);
    /* Negative coordinates remain outside the world instead of wrapping to
     * the final block, matching func_8002D7E4's signed block checks. */
    assert(stage_collision_attribute(&test_asset, -1, 0) == 0);
    assert(stage_collision_attribute(&test_asset, 0, -1) == 0);
}

static void test_horizontal_sweep(void)
{
    stage_collision_bounds_t bounds;
    int player_left;
    uint8_t flags;

    stage_collision_bounds_for_character(0, &bounds);
    set_tile_attribute(64, 0, 1);

    player_left = 70;
    flags = stage_collision_resolve_horizontal(&test_asset, &player_left,
                                               0, 24, 40, &bounds, 50);
    assert((flags & STAGE_COLLISION_RIGHT_WALL) != 0);
    assert(player_left == 41);

    player_left = 50;
    flags = stage_collision_resolve_horizontal(&test_asset, &player_left,
                                               0, 24, 40, &bounds, -100);
    assert((flags & STAGE_COLLISION_LEFT_WALL) != 0);
    assert(player_left == 79);
}

static void test_vertical_sweep_and_slopes(void)
{
    stage_collision_bounds_t bounds;
    int player_top;
    int player_left;
    int surface_y;
    uint8_t attribute;

    stage_collision_bounds_for_character(0, &bounds);
    set_tile_row(3, 2);
    /* A wall at the same height as the floor exercises the corner case: the
     * horizontal and downward resolvers must each see their own probes. */
    set_tile_attribute(64, 48, 1);
    player_top = 30;
    assert(stage_collision_find_ground(&test_asset, 20, 0, player_top, 24,
                                       40, &bounds, true, &surface_y,
                                       &attribute));
    assert(surface_y == 48);
    assert(attribute == 0x21);

    player_top = 30;
    player_left = 70;
    assert(stage_collision_resolve_horizontal(&test_asset, &player_left,
                                              player_top, 24, 40, &bounds,
                                              50) &
           STAGE_COLLISION_RIGHT_WALL);

    set_tile_row(6, 3);
    player_top = 80;
    assert(stage_collision_find_ground(&test_asset, 20, 58, player_top, 24,
                                       40, &bounds, true, &surface_y,
                                       &attribute));
    assert(surface_y == 111);
    assert(attribute == 1);

    player_top = 70;
    assert(!stage_collision_find_ground(&test_asset, 20, 60, player_top, 24,
                                        40, &bounds, true, &surface_y,
                                        &attribute));

    set_tile_row(1, 1);
    player_top = 24;
    assert(stage_collision_resolve_ceiling(&test_asset, &player_top, 20, 24,
                                           40, &bounds, -56) &
           STAGE_COLLISION_CEILING);
    assert(player_top == 32);
}

static void test_character_bounds(void)
{
    stage_collision_bounds_t zero;
    stage_collision_bounds_t normal;
    stage_collision_bounds_for_character(2, &zero);
    stage_collision_bounds_for_character(0, &normal);
    assert(zero.y_offset == 3 && zero.half_width == 10);
    assert(normal.y_offset == 2 && normal.half_width == 11);
}

static void test_wall_contact_probe(void)
{
    stage_collision_bounds_t bounds;
    uint8_t flags;

    stage_collision_bounds_for_character(0, &bounds);
    /* A right-wall resolver correction leaves the inclusive edge at x=63;
     * the PS1 post-correction probe samples x=64. */
    set_tile_attribute(64, 0, 1);
    flags = stage_collision_sample_wall_contact(&test_asset, 41, 0, 24, 40,
                                                &bounds, 1);
    assert((flags & STAGE_COLLISION_RIGHT_WALL) != 0);
    assert((flags & STAGE_COLLISION_CLIMBABLE_WALL) != 0);

    /* The mirrored left probe uses the pixel immediately before the
     * character's left boundary. */
    flags = stage_collision_sample_wall_contact(&test_asset, 79, 0, 24, 40,
                                                &bounds, -1);
    assert((flags & STAGE_COLLISION_LEFT_WALL) != 0);
    assert((flags & STAGE_COLLISION_CLIMBABLE_WALL) != 0);

    set_tile_attribute(64, 0, 5);
    assert(stage_collision_attribute(&test_asset, 64, 0) == 0x39);
    flags = stage_collision_sample_wall_contact(&test_asset, 41, 0, 24, 40,
                                                &bounds, 1);
    assert((flags & STAGE_COLLISION_RIGHT_WALL) != 0);
    assert((flags & STAGE_COLLISION_CLIMBABLE_WALL) == 0);
}

int main(void)
{
    setup_asset();
    test_attribute_boundaries();
    test_horizontal_sweep();
    test_vertical_sweep_and_slopes();
    test_character_bounds();
    test_wall_contact_probe();
    puts("stage collision host tests: PASS");
    return 0;
}
