#ifndef MMX4_STAGE_LOADER_H
#define MMX4_STAGE_LOADER_H

#include <stdbool.h>
#include <stdint.h>

#ifndef STAGE_SUBSTAGE
#define STAGE_SUBSTAGE 0
#endif

#if STAGE_SUBSTAGE == 0
#define STAGE_ASSET_DFS_PATH "rom:/stages/ST00_00_X.stg"
#elif STAGE_SUBSTAGE == 1
#define STAGE_ASSET_DFS_PATH "rom:/stages/ST00_01_X.stg"
#else
#error "STAGE_SUBSTAGE must be 0 or 1"
#endif

#define STG0_LAYER_COUNT 3u
#define STG0_LAYOUT_WIDTH 32u
#define STG0_LAYOUT_HEIGHT 8u
#define STG0_PALETTE_BANK_COUNT 128u
#define STG0_TEXTURE_PAGE_COUNT 8u
#define STG0_TEXTURE_PAGE_WIDTH 256u
#define STG0_TEXTURE_PAGE_HEIGHT 256u
#define STG0_TEXTURE_PAGE_BYTES 32768u
#define STG0_SOURCE_SECTION_COUNT 6u
#define STG0_SECTION_COUNT 7u
#define STG0_RENDERER_CACHE_MAGIC 0x52434348u /* "RCCH" */
#define STG0_RENDERER_CACHE_VERSION 2u
#define STG0_RENDERER_CACHE_HEADER_SIZE 80u
#define STG0_RENDERER_CACHE_METADATA_BYTES 20u
#define STG0_SPATIAL_BUCKET_COUNT (STG0_LAYOUT_WIDTH * STG0_LAYOUT_HEIGHT)
#define STG0_SPATIAL_BUCKET_OFFSET_COUNT (STG0_SPATIAL_BUCKET_COUNT + 1u)

typedef struct {
    const uint8_t *data;
    uint32_t size;
    uint32_t source_payload_crc32;
    uint32_t tile_count;
    uint32_t spatial_index_count;
    const uint8_t *metadata;
    const uint8_t *bucket_offsets;
    const uint8_t *spatial_indices;
    const uint8_t *tlut;
} stage_renderer_cache_view_t;

typedef struct {
    uint8_t *buffer;
    uint32_t size;

    uint16_t stage_index;
    uint8_t substage;
    uint8_t layer_count;
    uint16_t layout_width;
    uint16_t layout_height;
    uint8_t block_side;
    uint8_t tile_side;
    uint8_t texture_page_count;
    uint16_t texture_page_width;
    uint16_t texture_page_height;
    uint16_t palette_bank_count;
    uint16_t block_count;
    uint16_t descriptor_count;

    const uint8_t *layer_maps;
    const uint8_t *ordering;
    const uint8_t *blocks;
    const uint8_t *descriptors;
    const uint8_t *palette;
    const uint8_t *texture_ci4;
    stage_renderer_cache_view_t renderer_cache;

    /* Mutable world-tile entries are an environmental overlay.  Combat
     * objects request effects through the stage API; player collision and the
     * renderer observe the same resulting tile map. */
    uint16_t *tile_overrides;
    uint8_t *tile_override_valid;
} stage_asset_t;

/** Initialize a stage asset handle before its first load. */
void stage_asset_init(stage_asset_t *asset);

/** Load and validate the compile-selected ST00_X asset from DFS. */
bool stage_asset_load(stage_asset_t *asset);

/** Release the DFS-loaded STG0 buffer and clear the view. */
void stage_asset_unload(stage_asset_t *asset);

/** Return the loaded uncompressed asset size, or zero if not loaded. */
uint32_t stage_asset_loaded_bytes(const stage_asset_t *asset);

/** Return one byte from the three 32x8 layer maps. */
uint8_t stage_asset_layer_map(const stage_asset_t *asset,
                              uint32_t layer, uint32_t block_x,
                              uint32_t block_y);

/** Return one of the ten meaningful background ordering values. */
uint8_t stage_asset_ordering_value(const stage_asset_t *asset,
                                   uint32_t index);

/** Return one original little-endian Entry 5 u16 tile entry. */
uint16_t stage_asset_block_tile(const stage_asset_t *asset,
                                uint32_t block, uint32_t tile_x,
                                uint32_t tile_y);

uint16_t stage_asset_world_tile_entry(const stage_asset_t *asset,
                                      uint32_t layer, uint32_t tile_x,
                                      uint32_t tile_y);

/* True when a world tile is supplied by the mutable environmental overlay. */
bool stage_asset_world_tile_is_overridden(const stage_asset_t *asset,
                                          uint32_t layer, uint32_t tile_x,
                                          uint32_t tile_y);

/* Apply the authoritative ST00_00 effect IDs 0..3. */
bool stage_asset_apply_tile_effect(stage_asset_t *asset, uint8_t effect_id);

/* Restore the mutable world-tile overlay to the immutable loaded STG0 data.
 * The loaded asset and its decoded source sections remain resident. */
void stage_asset_reset_tile_overrides(stage_asset_t *asset);

/** Return one original little-endian Entry 7 u32 descriptor. */
uint32_t stage_asset_descriptor(const stage_asset_t *asset,
                                uint32_t index);

/** Return one original little-endian PS1 BGR555+STP palette word. */
uint16_t stage_asset_palette_word(const stage_asset_t *asset,
                                  uint32_t bank, uint32_t color);

/** Return the packed 4bpp CI4 page, or NULL for an invalid page. */
const uint8_t *stage_asset_texture_page(const stage_asset_t *asset,
                                        uint32_t page);

/** Return the validated optional offline renderer cache, or NULL. */
const stage_renderer_cache_view_t *stage_asset_renderer_cache(
    const stage_asset_t *asset);

#endif
