#ifndef MMX4_STAGE_TILE_ORDERING_H
#define MMX4_STAGE_TILE_ORDERING_H

#include <stdbool.h>
#include <stdint.h>

static inline uint32_t stage_tile_canonical_sequence(
    uint32_t layout_width, uint32_t tile_x, uint32_t tile_y)
{
    return (((tile_y / 16u) * layout_width + (tile_x / 16u)) * 256u) +
           ((tile_y & 15u) * 16u) + (tile_x & 15u) + 1u;
}

static inline bool stage_tile_order_precedes(
    uint8_t left_priority, uint32_t left_sequence,
    uint8_t right_priority, uint32_t right_sequence)
{
    return left_priority > right_priority ||
           (left_priority == right_priority &&
            left_sequence < right_sequence);
}

#endif
