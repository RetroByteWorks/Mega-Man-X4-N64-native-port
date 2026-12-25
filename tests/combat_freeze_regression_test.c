#include "stage_collision.h"
#include "stage_objects.h"

#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* stage_loader.c is linked below only for its production tile-effect code.
 * These DFS/logging entry points are intentionally not exercised here. */
void *asset_load(const char *path, int *size)
{
    (void)path;
    if (size) {
        *size = 0;
    }
    return NULL;
}

void debugf(const char *format, ...)
{
    (void)format;
}

static uint8_t layer_maps[STG0_LAYER_COUNT * STG0_LAYOUT_WIDTH *
                          STG0_LAYOUT_HEIGHT];
static uint8_t blocks[2 * 16 * 16 * 2];
static uint8_t descriptors[0x8075 * 4];
static uint16_t tile_overrides[STG0_LAYER_COUNT * STG0_LAYOUT_WIDTH *
                               STG0_LAYOUT_HEIGHT * 16 * 16];
static uint8_t tile_override_valid[STG0_LAYER_COUNT * STG0_LAYOUT_WIDTH *
                                   STG0_LAYOUT_HEIGHT * 16 * 16];

static void put_le16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
}

static void put_le32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

static void setup_stage(stage_asset_t *stage)
{
    memset(layer_maps, 1, sizeof(layer_maps));
    memset(blocks, 0, sizeof(blocks));
    memset(descriptors, 0, sizeof(descriptors));
    memset(tile_overrides, 0, sizeof(tile_overrides));
    memset(tile_override_valid, 0, sizeof(tile_override_valid));
    put_le32(descriptors + 1 * 4, 0x38); /* intact wall */
    for (int i = 0; i < 16 * 16; i++) {
        put_le16(blocks + 1 * 16 * 16 * 2 + i * 2, 1);
    }
    *stage = (stage_asset_t){
        .layout_width = STG0_LAYOUT_WIDTH,
        .layout_height = STG0_LAYOUT_HEIGHT,
        .layer_count = STG0_LAYER_COUNT,
        .block_side = 16,
        .tile_side = 16,
        .block_count = 2,
        .descriptor_count = 0x8075,
        .layer_maps = layer_maps,
        .blocks = blocks,
        .descriptors = descriptors,
        .tile_overrides = tile_overrides,
        .tile_override_valid = tile_override_valid,
    };
}

static combat_attack_t buster(int x, int y, uint8_t id, uint32_t token)
{
    combat_box_t box;
    if (id == 0) {
        box = (combat_box_t){ -10, -6, 0x12, 0x0B };
    } else if (id == 9) {
        box = (combat_box_t){ -13, -7, 0x1D, 0x0D };
    } else {
        box = (combat_box_t){ -34, -19, 0x40, 0x24 };
    }
    return (combat_attack_t){
        .x = x, .y = y, .local_box = box, .token = token,
        .weapon_id = id, .consumes_on_hit = true,
    };
}

static void test_projectiles_and_destruction(void)
{
    stage_asset_t stage;
    stage_objects_t objects;
    combat_attack_t attack;
    setup_stage(&stage);
    stage_objects_init(&objects, 0);

    /* All four records are the production ST00_00 object data. */
    assert(objects.cores[0].world_x == 3264);
    assert(objects.cores[1].world_x == 1736);
    assert(objects.cores[2].world_x == 2248);
    assert(objects.cores[3].world_x == 2760);

    /* Normal shot: exactly 3 damage and one accepted token. */
    attack = buster(1736, 408, 0, 1);
    assert(stage_objects_apply_attack(&objects, &stage, &attack));
    assert(objects.cores[1].hurtbox.hp == 0x1D);
    assert(!stage_objects_apply_attack(&objects, &stage, &attack));
    assert(objects.cores[1].hurtbox.hp == 0x1D);

    /* Partial shot: exactly 15 damage. */
    attack = buster(1736, 408, 9, 2);
    assert(stage_objects_apply_attack(&objects, &stage, &attack));
    assert(objects.cores[1].hurtbox.hp == 0x0E);

    /* Full shot: exactly 8 damage and no per-frame multi-hit. */
    attack = buster(1736, 408, 0x12, 3);
    assert(stage_objects_apply_attack(&objects, &stage, &attack));
    assert(objects.cores[1].hurtbox.hp == 6);
    assert(!stage_objects_apply_attack(&objects, &stage, &attack));
    assert(objects.cores[1].hurtbox.hp == 6);

    /* Two more accepted normal impacts destroy subtype 1. */
    attack = buster(1736, 408, 0, 4);
    assert(stage_objects_apply_attack(&objects, &stage, &attack));
    attack.token = 5;
    assert(stage_objects_apply_attack(&objects, &stage, &attack));
    assert(objects.cores[1].hurtbox.hp == 0);
    assert(objects.cores[1].state == STAGE_CORE_DESTROYED);
    assert(objects.progression_flags[1] == 1);
    assert(objects.terrain_revision == 1);
    assert(objects.cores[1].health_bar_fill == 0);
    assert(stage_objects_pending_tile_effects(&objects) == (1u << 1));

    /* The same production tile effect makes the formerly solid tile passable. */
    assert(stage_collision_attribute(&stage, 0x680, 0x130) == 0);
    assert(stage_asset_world_tile_is_overridden(&stage, 0, 0x680 / 16,
                                                0x130 / 16));
    /* Reapplying an already-destroyed effect is bounded and idempotent for
     * the tile overlay; it must not create another destruction event. */
    assert(stage_asset_apply_tile_effect(&stage, 1));
    assert(stage_collision_attribute(&stage, 0x680, 0x130) == 0);
    stage_objects_clear_tile_effects(&objects, 1u << 1);
    assert(stage_objects_pending_tile_effects(&objects) == 0);
    stage_objects_simulation_tick(&objects);
    stage_objects_update(&objects, &stage);
    assert(objects.cores[1].destruction_events == 1);
}

static void test_all_core_health_profiles(void)
{
    stage_objects_t objects;
    stage_asset_t stage;
    setup_stage(&stage);
    stage_objects_init(&objects, 0);
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        uint32_t token = 100 + (uint32_t)index;
        while (objects.cores[index].hurtbox.hp > 0) {
            combat_attack_t attack = buster(
                objects.cores[index].world_x,
                objects.cores[index].world_y, 0x12, token++);
            (void)stage_objects_apply_attack(&objects, &stage, &attack);
        }
        assert(objects.cores[index].state == STAGE_CORE_DESTROYED);
        assert(objects.cores[index].health_bar_fill == 0);
    }
    assert(stage_objects_pending_tile_effects(&objects) == 0x0F);
    assert(stage_asset_world_tile_is_overridden(&stage, 0, 0xC90 / 16,
                                                0x120 / 16));
    assert(stage_asset_world_tile_is_overridden(&stage, 0, 0x680 / 16,
                                                0x130 / 16));
    assert(stage_asset_world_tile_is_overridden(&stage, 0, 0x880 / 16,
                                                0x130 / 16));
    assert(stage_asset_world_tile_is_overridden(&stage, 0, 0xA80 / 16,
                                                0x130 / 16));
    assert(stage_collision_attribute(&stage, 0xC90, 0x120) == 0);
    assert(stage_collision_attribute(&stage, 0x680, 0x130) == 0);
    assert(stage_collision_attribute(&stage, 0x880, 0x130) == 0);
    assert(stage_collision_attribute(&stage, 0xA80, 0x130) == 0);
}

int main(void)
{
    test_projectiles_and_destruction();
    test_all_core_health_profiles();
    return 0;
}
