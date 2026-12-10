#include "stage_collision.h"

#include <stddef.h>

/* CHARACTER_ZERO is declared in main.c's private character enum.  Keeping the
 * public collision module independent avoids coupling it to renderer state. */
#define STAGE_COLLISION_CHARACTER_ZERO 2

static int floor_div_16(int value)
{
    if (value >= 0) {
        return value / 16;
    }
    return -(((-value) + 15) / 16);
}

static int floor_to_16(int value)
{
    return floor_div_16(value) * 16;
}

void stage_collision_bounds_for_character(int character,
                                          stage_collision_bounds_t *bounds)
{
    if (!bounds) {
        return;
    }

    if (character == STAGE_COLLISION_CHARACTER_ZERO) {
        *bounds = (stage_collision_bounds_t){ 0, 3, 10, 19 };
    } else {
        /* Normal X and Fourth Armor X use the original X bounds. */
        *bounds = (stage_collision_bounds_t){ 0, 2, 11, 19 };
    }
}

static bool stage_collision_valid_world_tile(int world_x, int world_y)
{
    return world_x >= 0 && world_y >= 0 &&
           world_x < (int)(STG0_LAYOUT_WIDTH * 16u * 16u) &&
           world_y < (int)(STG0_LAYOUT_HEIGHT * 16u * 16u);
}

uint8_t stage_collision_attribute(const stage_asset_t *asset,
                                  int world_x, int world_y)
{
    int block_x;
    int block_y;
    int tile_x;
    int tile_y;
    uint8_t block;
    uint16_t tile_entry;
    uint32_t descriptor_index;

    if (!asset || !stage_collision_valid_world_tile(world_x, world_y)) {
        return 0;
    }

    block_x = world_x / 256;
    block_y = world_y / 256;
    tile_x = (world_x % 256) / 16;
    tile_y = (world_y % 256) / 16;
    block = stage_asset_layer_map(asset, 0, (uint32_t)block_x,
                                  (uint32_t)block_y);
    if (block == 0 || block >= asset->block_count) {
        return 0;
    }

    tile_entry = stage_asset_block_tile(asset, block, (uint32_t)tile_x,
                                        (uint32_t)tile_y);
    descriptor_index = tile_entry & 0x3FFFu;
    if (descriptor_index >= asset->descriptor_count) {
        return 0;
    }

    /* On PlayStation, TILE_ATTRIBUTE is the low byte of the descriptor for
     * this non-Saturn path. */
    return (uint8_t)stage_asset_descriptor(asset, descriptor_index);
}

bool stage_collision_is_spike(uint8_t attribute)
{
    return attribute == 0x3E || attribute == 0x3F;
}

bool stage_collision_is_ground(uint8_t attribute)
{
    /* The PS1's 0x01-0x1C slope family is intentionally not included here;
     * stage_collision_find_ground currently resolves only flat descriptor
     * rows. Those attributes remain non-solid until the slope pass ports
     * func_8002CF98()/func_8002D180(). */
    switch (attribute) {
    case 0x21:
    case 0x22:
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x3C:
    case 0x3E:
    case 0x3F:
        return true;
    default:
        return false;
    }
}

bool stage_collision_is_wall(uint8_t attribute)
{
    switch (attribute) {
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x3C:
    case 0x3E:
    case 0x3F:
        return true;
    default:
        return false;
    }
}

bool stage_collision_is_wall_climbable(uint8_t attribute)
{
    switch (attribute) {
    case 0x38:
    case 0x3A:
    case 0x3C:
        return true;
    default:
        return false;
    }
}

static int collision_anchor_y(int player_top, int player_height,
                              const stage_collision_bounds_t *bounds)
{
    return player_top + player_height - STAGE_COLLISION_VISUAL_FOOT_OFFSET -
           bounds->y_offset - bounds->half_height;
}

static int collision_probe_foot_y(int player_top, int player_height)
{
    /* The original ground correction samples the top pixel of the solid
     * descriptor row. The visual bridge keeps the artwork two pixels below
     * that shared stage probe. */
    return player_top + player_height - STAGE_COLLISION_VISUAL_FOOT_OFFSET;
}

static int collision_probe_top_y(int player_top, int player_height,
                                const stage_collision_bounds_t *bounds)
{
    return collision_anchor_y(player_top, player_height, bounds) +
           bounds->y_offset - bounds->half_height;
}

static int collision_probe_x(const stage_collision_bounds_t *bounds,
                             int player_left, int player_width, int index)
{
    int center = player_left + player_width / 2 + bounds->x_offset;
    if (index == 0) {
        return center;
    }
    if (index == 1) {
        return center - bounds->half_width;
    }
    return center + bounds->half_width - 1;
}

bool stage_collision_find_ground(const stage_asset_t *asset,
                                int player_left,
                                int previous_player_top,
                                int player_top,
                                int player_width,
                                int player_height,
                                const stage_collision_bounds_t *bounds,
                                int *surface_y,
                                uint8_t *attribute)
{
    int previous_foot;
    int current_foot;
    int first_row;
    int last_row;
    int best_surface = 0;
    uint8_t best_attribute = 0;
    bool found = false;

    if (!asset || !bounds || !surface_y || !attribute) {
        return false;
    }

    previous_foot = collision_probe_foot_y(previous_player_top, player_height);
    current_foot = collision_probe_foot_y(player_top, player_height);
    first_row = floor_div_16(previous_foot);
    last_row = floor_div_16(current_foot);
    if (last_row < first_row) {
        first_row = last_row;
    }

    /* The original ground probes are three X samples at the collision
     * bounds. For a downward step, inspect every crossed tile row so a small
     * N64 frame step cannot tunnel through a one-tile surface. */
    for (int row = first_row; row <= last_row; row++) {
        int candidate_surface = row * 16;
        if (candidate_surface > current_foot) {
            continue;
        }
        for (int sample = 0; sample < 3; sample++) {
            int x = collision_probe_x(bounds, player_left, player_width, sample);
            uint8_t current_attribute = stage_collision_attribute(
                asset, x, candidate_surface);
            if (!stage_collision_is_ground(current_attribute)) {
                continue;
            }
            if (!found || candidate_surface < best_surface) {
                /* The PS1 ground probe resolves to the top coordinate of the
                 * solid descriptor row, which is the stage contact height. */
                best_surface = candidate_surface;
                best_attribute = current_attribute;
                found = true;
            }
        }
    }

    if (!found) {
        /* A grounded player needs a direct re-test even when its top did not
         * move; this is what lets walking off a real tile start a fall. */
        int candidate_surface = floor_to_16(current_foot);
        for (int sample = 0; sample < 3; sample++) {
            int x = collision_probe_x(bounds, player_left, player_width, sample);
            uint8_t current_attribute = stage_collision_attribute(
                asset, x, candidate_surface);
            if (stage_collision_is_ground(current_attribute)) {
                best_surface = candidate_surface;
                best_attribute = current_attribute;
                found = true;
                break;
            }
        }
    }

    if (!found) {
        return false;
    }

    *surface_y = best_surface;
    *attribute = best_attribute;
    return true;
}

uint8_t stage_collision_resolve_horizontal(const stage_asset_t *asset,
                                           int *player_left,
                                           int player_top,
                                           int player_width,
                                           int player_height,
                                           const stage_collision_bounds_t *bounds,
                                           int horizontal_delta)
{
    int anchor_y;
    int center_x;
    int wall_x;
    int resolved_anchor_x;
    uint8_t flags = 0;

    if (!asset || !player_left || !bounds || horizontal_delta == 0) {
        return 0;
    }

    anchor_y = collision_anchor_y(player_top, player_height, bounds);
    center_x = *player_left + player_width / 2 + bounds->x_offset;
    if (horizontal_delta > 0) {
        wall_x = center_x + bounds->half_width;
    } else {
        wall_x = center_x - bounds->half_width - 1;
    }

    for (int sample = 0; sample < 3; sample++) {
        int y;
        if (sample == 0) {
            y = anchor_y + bounds->y_offset - bounds->half_height;
        } else if (sample == 1) {
            y = anchor_y + bounds->y_offset;
        } else {
            y = anchor_y + bounds->y_offset + bounds->half_height - 1;
        }
        uint8_t current_attribute = stage_collision_attribute(asset, wall_x, y);
        if (!stage_collision_is_wall(current_attribute)) {
            continue;
        }

        if (horizontal_delta > 0) {
            resolved_anchor_x = floor_to_16(wall_x) - bounds->half_width;
            *player_left = resolved_anchor_x - player_width / 2 -
                           bounds->x_offset;
            flags |= STAGE_COLLISION_RIGHT_WALL;
        } else {
            resolved_anchor_x = floor_to_16(wall_x) + 16 + bounds->half_width;
            *player_left = resolved_anchor_x - player_width / 2 -
                           bounds->x_offset;
            flags |= STAGE_COLLISION_LEFT_WALL;
        }
        if (stage_collision_is_spike(current_attribute)) {
            flags |= STAGE_COLLISION_SPIKES;
        }
        if (stage_collision_is_wall_climbable(current_attribute)) {
            flags |= STAGE_COLLISION_CLIMBABLE_WALL;
        }
        break;
    }

    return flags;
}

uint8_t stage_collision_resolve_ceiling(const stage_asset_t *asset,
                                        int *player_top,
                                        int player_left,
                                        int player_width,
                                        int player_height,
                                        const stage_collision_bounds_t *bounds,
                                        int vertical_delta)
{
    uint8_t flags = 0;
    int top_y;

    if (!asset || !player_top || !bounds || vertical_delta >= 0) {
        return 0;
    }

    top_y = collision_probe_top_y(*player_top, player_height, bounds);
    for (int sample = 0; sample < 3; sample++) {
        int x = collision_probe_x(bounds, player_left, player_width, sample);
        uint8_t current_attribute = stage_collision_attribute(asset, x, top_y);
        if (!stage_collision_is_wall(current_attribute)) {
            continue;
        }

        /* Match the PS1 ceiling correction: move the collision probe to the
         * bottom edge of the solid 16-pixel tile and clear its fractional
         * position at the caller's fixed-point boundary. */
        *player_top += floor_to_16(top_y) + 16 - top_y;
        flags |= STAGE_COLLISION_CEILING;
        if (stage_collision_is_spike(current_attribute)) {
            flags |= STAGE_COLLISION_SPIKES;
        }
        if (stage_collision_is_wall_climbable(current_attribute)) {
            flags |= STAGE_COLLISION_CLIMBABLE_WALL;
        }
        break;
    }

    return flags;
}
