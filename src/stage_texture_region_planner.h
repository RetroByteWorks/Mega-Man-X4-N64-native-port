#ifndef MMX4_STAGE_TEXTURE_REGION_PLANNER_H
#define MMX4_STAGE_TEXTURE_REGION_PLANNER_H

#include <stdbool.h>
#include <stdint.h>

#define STAGE_TEXTURE_REGION_TILE_SIZE 16u
#define STAGE_TEXTURE_REGION_CI4_TILE_BYTES 128u
#define STAGE_TEXTURE_REGION_CI4_TMEM_BYTES 2048u
#define STAGE_TEXTURE_REGION_MAX_TILES \
    (STAGE_TEXTURE_REGION_CI4_TMEM_BYTES / \
     STAGE_TEXTURE_REGION_CI4_TILE_BYTES)

typedef struct {
    uint8_t page;
    uint8_t u;
    uint8_t v;
} stage_texture_region_source_t;

typedef struct {
    uint8_t page;
    uint8_t u;
    uint8_t v;
    uint16_t width;
    uint16_t height;
    uint8_t tile_count;
    bool fallback;
} stage_texture_region_t;

/* Incremental planner state.  The append operation is the single authoritative
 * source-compatibility check used by both the streaming renderer path and the
 * array-based compatibility wrapper below. */
typedef struct {
    stage_texture_region_source_t first;
    uint32_t tmem_bytes;
    int8_t direction_u;
    int8_t direction_v;
    uint8_t tile_count;
    bool valid;
} stage_texture_region_builder_t;

bool stage_texture_region_builder_begin(
    stage_texture_region_builder_t *builder,
    const stage_texture_region_source_t *first,
    uint32_t tmem_bytes);

/* Returns false when the existing planner would terminate compatibility
 * evaluation before accepting source.  A rejected source is not appended. */
bool stage_texture_region_builder_append(
    stage_texture_region_builder_t *builder,
    const stage_texture_region_source_t *source);

bool stage_texture_region_builder_finish(
    const stage_texture_region_builder_t *builder,
    stage_texture_region_t *region);

/* Plans a single contiguous CI4 source region beginning at sources[start].
 * Palette identity is intentionally absent: the renderer rebinds the active
 * TLUT for each rectangle while this one texture region remains resident. */
bool stage_texture_region_plan(
    const stage_texture_region_source_t *sources, uint32_t source_count,
    uint32_t start, uint32_t tmem_bytes,
    stage_texture_region_t *region);

void stage_texture_region_make_single(
    const stage_texture_region_source_t *source,
    stage_texture_region_t *region);

bool stage_texture_region_contains(
    const stage_texture_region_t *region,
    const stage_texture_region_source_t *source);

uint32_t stage_texture_region_bytes(const stage_texture_region_t *region);

#endif
