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

    if (asset->tile_override_valid && asset->tile_overrides &&
        asset->block_side != 0) {
        uint32_t world_width = (uint32_t)asset->layout_width * asset->block_side;
        size_t override_index = (size_t)(tile_y + block_y * asset->block_side) *
            world_width + (uint32_t)(tile_x + block_x * asset->block_side);
        size_t override_count = (size_t)asset->layer_count * world_width *
            (uint32_t)asset->layout_height * asset->block_side;
        if (override_index < override_count &&
            asset->tile_override_valid[override_index]) {
            tile_entry = asset->tile_overrides[override_index];
        } else {
            tile_entry = stage_asset_block_tile(asset, block,
                (uint32_t)tile_x, (uint32_t)tile_y);
        }
    } else {
        tile_entry = stage_asset_block_tile(asset, block, (uint32_t)tile_x,
                                            (uint32_t)tile_y);
    }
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
        return stage_collision_is_slope(attribute);
    }
}

bool stage_collision_is_slope(uint8_t attribute)
{
    return (attribute >= 1 && attribute <= 12) ||
           (attribute >= 17 && attribute <= 28);
}

static bool stage_collision_is_walkable_support(uint8_t attribute)
{
    return stage_collision_is_slope(attribute) ||
           attribute == 0x21 || attribute == 0x22 || attribute == 0x38;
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

/* Port of func_8002CF98's local-x-to-height tables. The returned height is
 * measured down from the top of the 16-pixel tile, exactly as the PS1's
 * func_8002D180 call expects. */
static int collision_slope_height(uint8_t attribute, int world_x)
{
    int local_x = world_x & 0xF;
    int slope_index = attribute & 0xF;

    if (attribute >= 9 && attribute <= 12) {
        if (slope_index == 0xA) {
            local_x |= 0x10;
        }
        if (slope_index == 0xC) {
            local_x += 0x10;
        }
        return slope_index >= 0xB ? local_x / 2 : 0xF - local_x / 2;
    }

    if (slope_index == 2) {
        local_x |= 0x10;
    }
    if (slope_index == 6) {
        local_x += 0x10;
    }
    if (slope_index == 3 || slope_index == 7) {
        local_x += 0x20;
    }
    if (slope_index == 4 || slope_index == 8) {
        local_x += 0x30;
    }
    return slope_index >= 5 ? local_x / 4 : 0xF - local_x / 4;
}

static bool collision_surface_for_attribute(const stage_asset_t *asset,
                                             int world_x,
                                             int tile_y,
                                             int current_foot,
                                             bool airborne,
                                             int *surface_y,
                                             uint8_t *attribute)
{
    uint8_t current_attribute = stage_collision_attribute(asset, world_x,
                                                           tile_y);
    int surface;

    if (current_attribute == 0x10) {
        /* func_8002CF98 treats 0x10 as a one-tile step and re-reads the
         * terrain immediately above it. Preserve that special case without
         * changing the player's world-space origin before the query. */
        int upper_tile_y = tile_y - 16;
        current_attribute = stage_collision_attribute(asset, world_x,
                                                       upper_tile_y);
        tile_y = upper_tile_y;
    }

    if (!stage_collision_is_ground(current_attribute)) {
        return false;
    }

    surface = floor_to_16(tile_y);
    if (stage_collision_is_slope(current_attribute)) {
        surface += collision_slope_height(current_attribute, world_x);
        /* This is the observable form of func_8002D180's airborne slope
         * guard: an airborne player cannot be accepted before the sloped
         * surface reaches the bottom probe. */
        if (airborne && surface > current_foot) {
            return false;
        }
    }

    *surface_y = surface;
    *attribute = current_attribute;
    return true;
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
                                bool airborne,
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
        int row = first_row;
        first_row = last_row;
        last_row = row;
    }

    /* The original ground probes are three X samples at the collision
     * bounds. For a downward step, inspect every crossed tile row so a small
     * N64 frame step cannot tunnel through a one-tile surface. */
    for (int row = first_row; row <= last_row; row++) {
        int candidate_tile_y = row * 16;
        /* The center probe is first in func_8002CDD4 because it gets the
         * slope resolver before the left/right flat fallback. */
        for (int sample = 0; sample < 3; sample++) {
            int x = collision_probe_x(bounds, player_left, player_width, sample);
            int candidate_surface;
            uint8_t current_attribute;
            if (!collision_surface_for_attribute(asset, x, candidate_tile_y,
                                                 current_foot, airborne,
                                                 &candidate_surface,
                                                 &current_attribute)) {
                continue;
            }
            /* func_8002CDD4 only permits the left/right slope fallback while
             * air_state == 0. An airborne player uses the center slope or a
             * flat ground class, never a side slope. */
            if (airborne && sample != 0 &&
                stage_collision_is_slope(current_attribute)) {
                continue;
            }
            /* A grounded center slope is the authoritative support probe.
             * Allow it to move the player in either direction, but keep the
             * correction within one tile so an unrelated lower surface cannot
             * capture a player who has walked off a ledge. */
            if (!airborne && sample == 0 &&
                stage_collision_is_slope(current_attribute)) {
                int support_delta = candidate_surface - current_foot;
                if (support_delta >= -16 && support_delta <= 16) {
                    *surface_y = candidate_surface;
                    *attribute = current_attribute;
                    return true;
                }
            }
            if (candidate_surface > current_foot ||
                candidate_surface < previous_foot) {
                continue;
            }
            if (!found || candidate_surface < best_surface) {
                /* Choose the first surface crossed while falling, rather
                 * than the oldest solid row in the scan range. */
                best_surface = candidate_surface;
                best_attribute = current_attribute;
                found = true;
                /* func_8002CDD4 gives the center slope resolver priority;
                 * side probes are only a fallback when it declines. */
                if (sample == 0 &&
                    stage_collision_is_slope(current_attribute)) {
                    *surface_y = best_surface;
                    *attribute = best_attribute;
                    return true;
                }
            }
        }
    }

    /* A diagonal staircase can move the next valid center slope into the
     * immediately lower terrain row while the player's grounded foot is still
     * in the previous row. Check that one row before the side fallback, but
     * require a neighboring current-row support probe so an isolated lower
     * slope cannot capture a player walking off a ledge. */
    if (!airborne && !found) {
        const int adjacent_tile_y = (last_row + 1) * 16;
        const int current_row_tile_y = last_row * 16;
        bool neighboring_support = false;

        for (int sample = 1; sample < 3; sample++) {
            int x = collision_probe_x(bounds, player_left, player_width,
                                      sample);
            int support_surface;
            uint8_t support_attribute;
            if (!collision_surface_for_attribute(
                    asset, x, current_row_tile_y, current_foot, false,
                    &support_surface, &support_attribute)) {
                continue;
            }
            int support_delta = support_surface - current_foot;
            if (support_delta >= -16 && support_delta <= 16) {
                neighboring_support = true;
                break;
            }
        }

        if (neighboring_support) {
            int center_x = collision_probe_x(bounds, player_left,
                                             player_width, 0);
            int adjacent_surface;
            uint8_t adjacent_attribute;
            if (collision_surface_for_attribute(
                    asset, center_x, adjacent_tile_y, current_foot, false,
                    &adjacent_surface, &adjacent_attribute) &&
                stage_collision_is_walkable_support(adjacent_attribute)) {
                int support_delta = adjacent_surface - current_foot;
                if (support_delta >= -16 && support_delta <= 16) {
                    *surface_y = adjacent_surface;
                    *attribute = adjacent_attribute;
                    return true;
                }
            }
        }
    }

    if (!found) {
        /* A grounded player needs a direct re-test even when its top did not
         * move; this is what lets walking off a real tile start a fall. */
        int candidate_surface = floor_to_16(current_foot);
        for (int sample = 0; sample < 3; sample++) {
            int x = collision_probe_x(bounds, player_left, player_width, sample);
            int support_surface;
            uint8_t support_attribute;
            if (collision_surface_for_attribute(asset, x, candidate_surface,
                                                 current_foot, airborne,
                                                 &support_surface,
                                                 &support_attribute) &&
                support_surface <= current_foot &&
                support_surface >= current_foot - 16) {
                best_surface = support_surface;
                best_attribute = support_attribute;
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
    int start_left;
    int direction;
    int distance;

    if (!asset || !player_left || !bounds || horizontal_delta == 0) {
        return 0;
    }

    anchor_y = collision_anchor_y(player_top, player_height, bounds);
    start_left = *player_left - horizontal_delta;
    direction = horizontal_delta > 0 ? 1 : -1;
    distance = horizontal_delta > 0 ? horizontal_delta : -horizontal_delta;

    /* func_8002CA18/CB58 tests only the leading edge, but the original game
     * performs that test as the player advances. Sweeping integer pixels here
     * retains those probe coordinates and prevents a dash from skipping a
     * one-tile wall between its previous and current positions. */
    for (int step = 1; step <= distance; step++) {
        int candidate_left = start_left + step * direction;
        int center_x = candidate_left + player_width / 2 + bounds->x_offset;
        int wall_x = horizontal_delta > 0
            ? center_x + bounds->half_width - 1
            : center_x - bounds->half_width;

        /* func_8002D5E4's order is center, top, bottom. */
        for (int sample = 0; sample < 3; sample++) {
            int y;
            if (sample == 0) {
                y = anchor_y + bounds->y_offset;
            } else if (sample == 1) {
                y = anchor_y + bounds->y_offset - bounds->half_height;
            } else {
                y = anchor_y + bounds->y_offset + bounds->half_height - 1;
            }
            uint8_t current_attribute = stage_collision_attribute(asset,
                                                                   wall_x, y);
            if (!stage_collision_is_wall(current_attribute)) {
                continue;
            }

            /* A 0x38 tile can be the walkable flat destination at the end of
             * an uphill slope. Treat only the lower wall sample as terrain
             * overlap when the current and previous center probes establish a
             * slope-to-ground transition with valid support. The upper wall
             * samples have already been tested and found clear by this point;
             * ordinary flat-to-wall movement still takes the wall path. */
            if (sample == 2 && current_attribute == 0x38) {
                int support_surface;
                int previous_support_surface;
                uint8_t support_attribute;
                uint8_t previous_support_attribute;
                int current_foot = collision_probe_foot_y(
                    player_top, player_height);
                int previous_left = candidate_left - direction;
                bool current_support = stage_collision_find_ground(
                    asset, candidate_left, player_top, player_top,
                    player_width, player_height, bounds, false,
                    &support_surface, &support_attribute);
                bool previous_support = stage_collision_find_ground(
                    asset, previous_left, player_top, player_top,
                    player_width, player_height, bounds, false,
                    &previous_support_surface,
                    &previous_support_attribute);
                if (current_support && previous_support &&
                    stage_collision_is_walkable_support(support_attribute) &&
                    stage_collision_is_slope(previous_support_attribute)) {
                    int support_delta = support_surface - current_foot;
                    if (support_delta >= -16 && support_delta <= 16) {
                        continue;
                    }
                }
            }

            if (horizontal_delta > 0) {
                /* right edge is center + half_width - 1 */
                int resolved_center = floor_to_16(wall_x) -
                                       bounds->half_width;
                *player_left = resolved_center - player_width / 2 -
                               bounds->x_offset;
            } else {
                /* left edge is center - half_width */
                int resolved_center = floor_to_16(wall_x) + 16 +
                                       bounds->half_width;
                *player_left = resolved_center - player_width / 2 -
                               bounds->x_offset;
            }

            uint8_t flags = horizontal_delta > 0
                ? STAGE_COLLISION_RIGHT_WALL : STAGE_COLLISION_LEFT_WALL;
            if (stage_collision_is_spike(current_attribute)) {
                flags |= STAGE_COLLISION_SPIKES;
            }
            if (stage_collision_is_wall_climbable(current_attribute)) {
                flags |= STAGE_COLLISION_CLIMBABLE_WALL;
            }
            return flags;
        }
    }

    return 0;
}

uint8_t stage_collision_sample_wall_contact(const stage_asset_t *asset,
                                            int player_left,
                                            int player_top,
                                            int player_width,
                                            int player_height,
                                            const stage_collision_bounds_t *bounds,
                                            int wall_side)
{
    int anchor_y;
    int center_x;
    int wall_x;
    uint8_t flags = 0;

    if (!asset || !bounds || (wall_side != -1 && wall_side != 1)) {
        return 0;
    }

    anchor_y = collision_anchor_y(player_top, player_height, bounds);
    center_x = player_left + player_width / 2 + bounds->x_offset;
    /* Match func_8002C808: left uses center-half_width, while the right
     * contact is the boundary immediately beyond the inclusive right edge. */
    wall_x = wall_side > 0
        ? center_x + bounds->half_width
        : center_x - bounds->half_width - 1;

    /* func_8002D5E4 checks top, center, then bottom and stops at the first
     * solid result.  Preserve that ordering because wall_climbable is a
     * single per-contact value: a non-climbable top tile must not be
     * overwritten by a climbable lower sample. */
    for (int sample = 0; sample < 3; sample++) {
        int y;
        uint8_t attribute;

        if (sample == 0) {
            y = anchor_y + bounds->y_offset - bounds->half_height;
        } else if (sample == 1) {
            y = anchor_y + bounds->y_offset;
        } else {
            y = anchor_y + bounds->y_offset + bounds->half_height - 1;
        }

        attribute = stage_collision_attribute(asset, wall_x, y);
        if (!stage_collision_is_wall(attribute)) {
            continue;
        }

        flags |= wall_side > 0 ? STAGE_COLLISION_RIGHT_WALL
                               : STAGE_COLLISION_LEFT_WALL;
        if (stage_collision_is_spike(attribute)) {
            flags |= STAGE_COLLISION_SPIKES;
        }
        if (stage_collision_is_wall_climbable(attribute)) {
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
    int current_top;
    int previous_top;
    int distance;

    if (!asset || !player_top || !bounds || vertical_delta >= 0) {
        return 0;
    }

    current_top = *player_top;
    previous_top = current_top - vertical_delta;
    distance = -vertical_delta;

    /* The PS1 samples the upward leading edge at the current movement step.
     * Sweep the same integer edge between the previous and current positions
     * so a fast jump cannot cross a one-tile ceiling. */
    for (int step = 1; step <= distance; step++) {
        int candidate_top = previous_top - step;
        int top_y = collision_probe_top_y(candidate_top, player_height,
                                           bounds);
        for (int sample = 0; sample < 3; sample++) {
            int x = collision_probe_x(bounds, player_left, player_width, sample);
            uint8_t current_attribute = stage_collision_attribute(asset, x,
                                                                   top_y);
            if (!stage_collision_is_wall(current_attribute)) {
                continue;
            }

            /* Match func_8002CD70/func_8002D25C: put the leading probe on
             * the bottom edge of the solid tile. */
            *player_top = candidate_top + floor_to_16(top_y) + 16 - top_y;
            flags |= STAGE_COLLISION_CEILING;
            if (stage_collision_is_spike(current_attribute)) {
                flags |= STAGE_COLLISION_SPIKES;
            }
            if (stage_collision_is_wall_climbable(current_attribute)) {
                flags |= STAGE_COLLISION_CLIMBABLE_WALL;
            }
            return flags;
        }
    }

    return flags;
}
