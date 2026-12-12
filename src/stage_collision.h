#ifndef MMX4_STAGE_COLLISION_H
#define MMX4_STAGE_COLLISION_H

#include <stdbool.h>
#include <stdint.h>

#include "stage_loader.h"

/* The original player terrain bounds from player_common.c. */
typedef struct {
    int16_t x_offset;
    int16_t y_offset;
    int16_t half_width;
    int16_t half_height;
} stage_collision_bounds_t;

typedef struct {
    uint8_t attribute;
    uint8_t flags;
} stage_collision_sample_t;

enum {
    /* Keep the terrain bits aligned with PlayerObj::collision_flags in the
     * PS1 code: right=1, left=2, ceiling=4, ground=8. */
    STAGE_COLLISION_RIGHT_WALL = 1u << 0,
    STAGE_COLLISION_LEFT_WALL = 1u << 1,
    STAGE_COLLISION_CEILING = 1u << 2,
    STAGE_COLLISION_GROUND = 1u << 3,
    STAGE_COLLISION_SPIKES = 1u << 4,
    STAGE_COLLISION_CLIMBABLE_WALL = 1u << 5,
};

/* The current renderer keeps a two-pixel artwork bridge below the PS1 tile
 * probe, established by the prior ST00 ground-alignment audit. */
#define STAGE_COLLISION_VISUAL_FOOT_OFFSET 2

void stage_collision_bounds_for_character(int character,
                                          stage_collision_bounds_t *bounds);

/* Resolve one original SP_BG_TILE_ATTRS lookup on the gameplay layer. */
uint8_t stage_collision_attribute(const stage_asset_t *asset,
                                  int world_x, int world_y);

/* Test the original terrain attribute classes. */
bool stage_collision_is_ground(uint8_t attribute);
bool stage_collision_is_wall(uint8_t attribute);
bool stage_collision_is_slope(uint8_t attribute);
bool stage_collision_is_spike(uint8_t attribute);
bool stage_collision_is_wall_climbable(uint8_t attribute);

/* Find a terrain surface crossed by the player's downward probes. The
 * airborne argument preserves func_8002D180's one-way slope condition. */
bool stage_collision_find_ground(const stage_asset_t *asset,
                                int player_left,
                                int previous_player_top,
                                int player_top,
                                int player_width,
                                int player_height,
                                const stage_collision_bounds_t *bounds,
                                bool airborne,
                                int *surface_y,
                                uint8_t *attribute);

/* Resolve a horizontal step against original wall terrain. */
uint8_t stage_collision_resolve_horizontal(const stage_asset_t *asset,
                                           int *player_left,
                                           int player_top,
                                           int player_width,
                                           int player_height,
                                           const stage_collision_bounds_t *bounds,
                                           int horizontal_delta);

/* Sample the three PS1 side probes at an already-resolved position.  The
 * horizontal resolver intentionally uses an exclusive right edge while it
 * sweeps; this contact query samples the boundary pixel used by the original
 * post-correction wall flag pass so a flush right-wall contact remains
 * visible to wall actions. */
uint8_t stage_collision_sample_wall_contact(const stage_asset_t *asset,
                                            int player_left,
                                            int player_top,
                                            int player_width,
                                            int player_height,
                                            const stage_collision_bounds_t *bounds,
                                            int wall_side);

/* Resolve an upward step against the original flat ceiling terrain. The
 * position is expressed in integer pixels at this API boundary; callers that
 * keep 8.8 state must convert a correction back to fixed point. */
uint8_t stage_collision_resolve_ceiling(const stage_asset_t *asset,
                                        int *player_top,
                                        int player_left,
                                        int player_width,
                                        int player_height,
                                        const stage_collision_bounds_t *bounds,
                                        int vertical_delta);

#endif
