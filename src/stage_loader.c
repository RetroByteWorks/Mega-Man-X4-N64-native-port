#include "stage_loader.h"
#include "stage_core_override_diagnostic.h"

#include <libdragon.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define STG0_MAGIC "STG0"
#define STG0_LEGACY_VERSION 1u
#define STG0_VERSION 2u
#define STG0_HEADER_SIZE 128u
#define STG0_ENDIAN_TAG 0x01020304u
#define STG0_ALIGNMENT 8u

#define STG0_FLAG_SOURCE_TABLES_LITTLE_ENDIAN (1u << 0)
#define STG0_FLAG_PALETTE_PS1_BGR555_STP_LITTLE_ENDIAN (1u << 1)
#define STG0_FLAG_TEXTURE_CI4_FIRST_PIXEL_HIGH_NIBBLE (1u << 2)

enum {
    STG0_SECTION_LAYER_MAPS = 0,
    STG0_SECTION_ORDERING = 1,
    STG0_SECTION_BLOCKS = 2,
    STG0_SECTION_DESCRIPTORS = 3,
    STG0_SECTION_PALETTE = 4,
    STG0_SECTION_TEXTURE_CI4 = 5,
    STG0_SECTION_RENDERER_CACHE = 6,
};

static uint16_t read_be16(const uint8_t *value)
{
    return ((uint16_t)value[0] << 8) | value[1];
}

static uint32_t read_be32(const uint8_t *value)
{
    return ((uint32_t)value[0] << 24) |
           ((uint32_t)value[1] << 16) |
           ((uint32_t)value[2] << 8) |
           value[3];
}

static uint16_t read_le16(const uint8_t *value)
{
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static uint32_t read_le32(const uint8_t *value)
{
    return (uint32_t)value[0] |
           ((uint32_t)value[1] << 8) |
           ((uint32_t)value[2] << 16) |
           ((uint32_t)value[3] << 24);
}

static uint32_t crc32_bytes(const uint8_t *data, uint32_t size)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t index = 0; index < size; index++) {
        crc ^= data[index];
        for (uint32_t bit = 0; bit < 8; bit++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static bool validate_renderer_cache(stage_asset_t *asset,
                                    uint32_t cache_offset,
                                    uint32_t cache_size,
                                    const uint32_t *source_section_sizes)
{
    const uint8_t *cache = asset->buffer + cache_offset;
    uint32_t tile_count;
    uint32_t spatial_index_count;
    uint32_t bucket_count;
    uint32_t bucket_offset_count;
    uint32_t metadata_bytes;
    uint32_t metadata_offset;
    uint32_t bucket_offset;
    uint32_t spatial_offset;
    uint32_t tlut_offset;
    uint64_t metadata_end;
    uint64_t bucket_end;
    uint64_t spatial_end;

    if (cache_size < STG0_RENDERER_CACHE_HEADER_SIZE ||
        read_be32(cache + 0x00) != STG0_RENDERER_CACHE_MAGIC ||
        read_be16(cache + 0x04) != STG0_RENDERER_CACHE_VERSION ||
        read_be16(cache + 0x06) != STG0_RENDERER_CACHE_HEADER_SIZE ||
        read_be16(cache + 0x0C) != STG0_SOURCE_SECTION_COUNT ||
        read_be32(cache + 0x18) != STG0_SPATIAL_BUCKET_COUNT ||
        read_be32(cache + 0x1C) != STG0_SPATIAL_BUCKET_OFFSET_COUNT ||
        read_be32(cache + 0x20) != STG0_RENDERER_CACHE_METADATA_BYTES) {
        return false;
    }

    for (uint32_t index = 0; index < STG0_SOURCE_SECTION_COUNT; index++) {
        if (read_be32(cache + 0x38u + index * 4u) !=
            source_section_sizes[index]) {
            return false;
        }
    }
    if (read_be32(cache + 0x08) !=
        crc32_bytes(asset->buffer + STG0_HEADER_SIZE,
                    cache_offset - STG0_HEADER_SIZE) ||
        read_be32(cache + 0x30) !=
        crc32_bytes(cache + STG0_RENDERER_CACHE_HEADER_SIZE,
                    cache_size - STG0_RENDERER_CACHE_HEADER_SIZE)) {
        return false;
    }

    tile_count = read_be32(cache + 0x10);
    spatial_index_count = read_be32(cache + 0x14);
    bucket_count = read_be32(cache + 0x18);
    bucket_offset_count = read_be32(cache + 0x1C);
    metadata_bytes = read_be32(cache + 0x20);
    metadata_offset = read_be32(cache + 0x24);
    bucket_offset = read_be32(cache + 0x28);
    spatial_offset = read_be32(cache + 0x2C);
    tlut_offset = read_be32(cache + 0x34);
    if (bucket_count != STG0_SPATIAL_BUCKET_COUNT ||
        bucket_offset_count != STG0_SPATIAL_BUCKET_OFFSET_COUNT ||
        metadata_bytes != STG0_RENDERER_CACHE_METADATA_BYTES ||
        tile_count > UINT16_MAX) {
        return false;
    }
    metadata_end = (uint64_t)metadata_offset +
                   (uint64_t)tile_count * metadata_bytes;
    bucket_end = (uint64_t)bucket_offset +
                 (uint64_t)bucket_offset_count * sizeof(uint32_t);
    spatial_end = (uint64_t)spatial_offset +
                  (uint64_t)spatial_index_count * sizeof(uint16_t);
    if (metadata_offset < STG0_RENDERER_CACHE_HEADER_SIZE ||
        metadata_end != bucket_offset || bucket_end != spatial_offset ||
        spatial_end != tlut_offset ||
        (uint64_t)tlut_offset + STG0_PALETTE_BANK_COUNT * 16u *
            sizeof(uint16_t) > cache_size || spatial_end > UINT32_MAX) {
        return false;
    }
    for (uint32_t index = tlut_offset + STG0_PALETTE_BANK_COUNT * 16u *
             sizeof(uint16_t); index < cache_size; index++) {
        if (cache[index] != 0) {
            return false;
        }
    }

    uint32_t previous = 0;
    for (uint32_t index = 0; index < bucket_offset_count; index++) {
        uint32_t value = read_be32(cache + bucket_offset + index * 4u);
        if (value < previous || value > spatial_index_count) {
            return false;
        }
        previous = value;
    }
    if (previous != spatial_index_count) {
        return false;
    }
    for (uint32_t index = 0; index < spatial_index_count; index++) {
        if (read_be16(cache + spatial_offset + index * 2u) >= tile_count) {
            return false;
        }
    }

    asset->renderer_cache.data = cache;
    asset->renderer_cache.size = cache_size;
    asset->renderer_cache.source_payload_crc32 = read_be32(cache + 0x08);
    asset->renderer_cache.tile_count = tile_count;
    asset->renderer_cache.spatial_index_count = spatial_index_count;
    asset->renderer_cache.metadata = cache + metadata_offset;
    asset->renderer_cache.bucket_offsets = cache + bucket_offset;
    asset->renderer_cache.spatial_indices = cache + spatial_offset;
    asset->renderer_cache.tlut = cache + tlut_offset;
    return true;
}

static bool stage_asset_failure(stage_asset_t *asset, const char *reason)
{
    debugf("stage: STG0 validation failed: %s\n", reason);
    if (asset->buffer) {
        free(asset->buffer);
    }
    stage_asset_init(asset);
    return false;
}

static bool validate_header_and_sections(stage_asset_t *asset)
{
    const uint8_t *data = asset->buffer;
    uint16_t format_version;
    uint16_t section_count;
    uint32_t flags;
    uint32_t section_offsets[STG0_SECTION_COUNT];
    uint32_t section_sizes[STG0_SECTION_COUNT];
    uint16_t layout_width;
    uint16_t layout_height;
    uint16_t block_count;
    uint16_t descriptor_count;
    uint16_t palette_bank_count;
    uint8_t layer_count;
    uint8_t block_side;
    uint8_t tile_side;
    uint8_t texture_page_count;
    uint16_t texture_page_width;
    uint16_t texture_page_height;

    if (asset->size < STG0_HEADER_SIZE) {
        debugf("stage: STG0 is shorter than its header: %u bytes\n",
               (unsigned)asset->size);
        return false;
    }
    if (memcmp(data, STG0_MAGIC, 4) != 0) {
        return stage_asset_failure(asset, "magic");
    }
    format_version = read_be16(data + 0x04);
    if (format_version != STG0_LEGACY_VERSION && format_version != STG0_VERSION) {
        return stage_asset_failure(asset, "version");
    }
    if (read_be16(data + 0x06) != STG0_HEADER_SIZE) {
        return stage_asset_failure(asset, "header size");
    }
    if (read_be32(data + 0x08) != STG0_ENDIAN_TAG) {
        return stage_asset_failure(asset, "endian tag");
    }

    flags = read_be32(data + 0x0C);
    if ((flags & (STG0_FLAG_SOURCE_TABLES_LITTLE_ENDIAN |
                  STG0_FLAG_PALETTE_PS1_BGR555_STP_LITTLE_ENDIAN |
                  STG0_FLAG_TEXTURE_CI4_FIRST_PIXEL_HIGH_NIBBLE)) !=
        (STG0_FLAG_SOURCE_TABLES_LITTLE_ENDIAN |
         STG0_FLAG_PALETTE_PS1_BGR555_STP_LITTLE_ENDIAN |
         STG0_FLAG_TEXTURE_CI4_FIRST_PIXEL_HIGH_NIBBLE)) {
        return stage_asset_failure(asset, "unsupported section encoding flags");
    }
    if (read_be16(data + 0x10) != 0 || data[0x12] != STAGE_SUBSTAGE) {
        return stage_asset_failure(asset, "stage identity does not match build selection");
    }
    layout_width = read_be16(data + 0x14);
    layout_height = read_be16(data + 0x16);
    layer_count = data[0x18];
    block_side = data[0x19];
    tile_side = data[0x1A];
    texture_page_count = data[0x1B];
    texture_page_width = read_be16(data + 0x1C);
    texture_page_height = read_be16(data + 0x1E);
    palette_bank_count = read_be16(data + 0x20);
    descriptor_count = read_be16(data + 0x22);
    block_count = read_be16(data + 0x24);

    if (layout_width != STG0_LAYOUT_WIDTH ||
        layout_height != STG0_LAYOUT_HEIGHT ||
        layer_count != STG0_LAYER_COUNT || block_side != 16 ||
        tile_side != 16 || texture_page_count != STG0_TEXTURE_PAGE_COUNT ||
        texture_page_width != STG0_TEXTURE_PAGE_WIDTH ||
        texture_page_height != STG0_TEXTURE_PAGE_HEIGHT ||
        palette_bank_count != STG0_PALETTE_BANK_COUNT ||
        block_count == 0 || descriptor_count == 0) {
        return stage_asset_failure(asset, "stage dimensions");
    }
    section_count = read_be16(data + 0x26);
    if (section_count != (format_version == STG0_VERSION
                         ? STG0_SECTION_COUNT : STG0_SOURCE_SECTION_COUNT)) {
        return stage_asset_failure(asset, "stage table counts");
    }

    if (layer_count * layout_width * layout_height != 768u ||
        texture_page_width * texture_page_height / 2u != STG0_TEXTURE_PAGE_BYTES) {
        return stage_asset_failure(asset, "unsupported STG0 geometry");
    }

    for (uint32_t index = 0; index < section_count; index++) {
        uint32_t directory_offset = 0x40u + index * 8u;
        section_offsets[index] = read_be32(data + directory_offset);
        section_sizes[index] = read_be32(data + directory_offset + 4u);
        if ((section_offsets[index] & (STG0_ALIGNMENT - 1u)) != 0 ||
            section_offsets[index] < STG0_HEADER_SIZE ||
            section_offsets[index] > asset->size ||
            section_sizes[index] > asset->size - section_offsets[index]) {
            return stage_asset_failure(asset, "section alignment or bounds");
        }
        for (uint32_t other = 0; other < index; other++) {
            if (section_offsets[index] < section_offsets[other] + section_sizes[other] &&
                section_offsets[other] < section_offsets[index] + section_sizes[index]) {
                return stage_asset_failure(asset, "section overlap");
            }
        }
    }

    if (section_sizes[STG0_SECTION_LAYER_MAPS] !=
            (uint32_t)layer_count * layout_width * layout_height ||
        section_sizes[STG0_SECTION_ORDERING] != 16u ||
        section_sizes[STG0_SECTION_BLOCKS] !=
            (uint32_t)block_count * 16u * 16u * 2u ||
        section_sizes[STG0_SECTION_DESCRIPTORS] !=
            (uint32_t)descriptor_count * 4u ||
        section_sizes[STG0_SECTION_PALETTE] !=
            (uint32_t)palette_bank_count * 16u * 2u ||
        section_sizes[STG0_SECTION_TEXTURE_CI4] !=
            (uint32_t)texture_page_count * STG0_TEXTURE_PAGE_BYTES) {
        return stage_asset_failure(asset, "section sizes do not match metadata");
    }

    if (read_be32(data + 0x38) != crc32_bytes(data + STG0_HEADER_SIZE,
                                                asset->size - STG0_HEADER_SIZE)) {
        return stage_asset_failure(asset, "payload CRC");
    }

    asset->stage_index = read_be16(data + 0x10);
    asset->substage = data[0x12];
    asset->layout_width = layout_width;
    asset->layout_height = layout_height;
    asset->layer_count = layer_count;
    asset->block_side = block_side;
    asset->tile_side = tile_side;
    asset->texture_page_count = texture_page_count;
    asset->texture_page_width = texture_page_width;
    asset->texture_page_height = texture_page_height;
    asset->palette_bank_count = palette_bank_count;
    asset->block_count = block_count;
    asset->descriptor_count = descriptor_count;
    asset->layer_maps = data + section_offsets[STG0_SECTION_LAYER_MAPS];
    asset->ordering = data + section_offsets[STG0_SECTION_ORDERING];
    asset->blocks = data + section_offsets[STG0_SECTION_BLOCKS];
    asset->descriptors = data + section_offsets[STG0_SECTION_DESCRIPTORS];
    asset->palette = data + section_offsets[STG0_SECTION_PALETTE];
    asset->texture_ci4 = data + section_offsets[STG0_SECTION_TEXTURE_CI4];
    memset(&asset->renderer_cache, 0, sizeof(asset->renderer_cache));
    if (format_version == STG0_VERSION &&
        !validate_renderer_cache(asset,
                                 section_offsets[STG0_SECTION_RENDERER_CACHE],
                                 section_sizes[STG0_SECTION_RENDERER_CACHE],
                                 section_sizes)) {
        debugf("stage: offline renderer cache invalid; using runtime builder\n");
    }
    return true;
}

/* Emit a compact, one-time load report.  This is deliberately outside the
 * frame loop so a successful stage load does not produce per-frame logging. */
static void log_validated_asset(const stage_asset_t *asset)
{
    const uint8_t *texture0 = stage_asset_texture_page(asset, 0);
    const uint8_t *texture_last = stage_asset_texture_page(
        asset, asset->texture_page_count - 1u);
    uint32_t expected_crc = read_be32(asset->buffer + 0x38u);
    uint32_t actual_crc = crc32_bytes(asset->buffer + STG0_HEADER_SIZE,
                                      asset->size - STG0_HEADER_SIZE);

    debugf("stage: STG0 stage=%u substage=%u size=%u payload_crc=%08X/%08X PASS "
           "sections=%u counts=layers:%u blocks:%u descriptors:%u palettes:%u pages:%u\n",
           (unsigned)asset->stage_index, (unsigned)asset->substage,
           (unsigned)asset->size,
           (unsigned)actual_crc, (unsigned)expected_crc,
           (unsigned)STG0_SECTION_COUNT, (unsigned)asset->layer_count,
           (unsigned)asset->block_count, (unsigned)asset->descriptor_count,
           (unsigned)asset->palette_bank_count,
           (unsigned)asset->texture_page_count);
    debugf("stage: samples map[0,0,0]=%u map[2,31,7]=%u "
           "order[0]=%u order[9]=%u block[0,0,0]=%04X block[last,15,15]=%04X\n",
           (unsigned)stage_asset_layer_map(asset, 0, 0, 0),
           (unsigned)stage_asset_layer_map(asset, asset->layer_count - 1u,
                                           asset->layout_width - 1u,
                                           asset->layout_height - 1u),
           (unsigned)stage_asset_ordering_value(asset, 0),
           (unsigned)stage_asset_ordering_value(asset, 9),
           (unsigned)stage_asset_block_tile(asset, 0, 0, 0),
           (unsigned)stage_asset_block_tile(asset, asset->block_count - 1u,
                                            15, 15));
    debugf("stage: samples descriptor[0]=%08X descriptor[last]=%08X "
           "palette[0,0]=%04X palette[127,15]=%04X "
           "ci4[0]=%02X%02X ci4[last].end=%02X%02X\n",
           (unsigned)stage_asset_descriptor(asset, 0),
           (unsigned)stage_asset_descriptor(asset, asset->descriptor_count - 1u),
           (unsigned)stage_asset_palette_word(asset, 0, 0),
           (unsigned)stage_asset_palette_word(asset,
                                               asset->palette_bank_count - 1u,
                                               15),
           (unsigned)texture0[0], (unsigned)texture0[1],
           (unsigned)texture_last[STG0_TEXTURE_PAGE_BYTES - 2u],
           (unsigned)texture_last[STG0_TEXTURE_PAGE_BYTES - 1u]);
}

void stage_asset_init(stage_asset_t *asset)
{
    if (asset) {
        memset(asset, 0, sizeof(*asset));
    }
}

static size_t stage_override_count(const stage_asset_t *asset)
{
    return asset ? (size_t)asset->layer_count * asset->layout_width *
        asset->layout_height * asset->block_side * asset->block_side : 0;
}

static void stage_asset_free_overrides(stage_asset_t *asset)
{
    if (!asset) {
        return;
    }
    free(asset->tile_overrides);
    free(asset->tile_override_valid);
    asset->tile_overrides = NULL;
    asset->tile_override_valid = NULL;
}

bool stage_asset_load(stage_asset_t *asset)
{
    int loaded_size = 0;
    void *buffer;

    if (!asset) {
        debugf("stage: cannot load STG0 into a NULL handle\n");
        return false;
    }
    if (asset->buffer) {
        debugf("stage: STG0 handle is already loaded\n");
        return false;
    }

    buffer = asset_load(STAGE_ASSET_DFS_PATH, &loaded_size);
    if (!buffer) {
        debugf("stage: DFS asset load failed: %s\n", STAGE_ASSET_DFS_PATH);
        return false;
    }
    if (loaded_size < 0 || (uint32_t)loaded_size < STG0_HEADER_SIZE) {
        asset->buffer = buffer;
        asset->size = loaded_size > 0 ? (uint32_t)loaded_size : 0;
        return stage_asset_failure(asset, "truncated file");
    }

    asset->buffer = buffer;
    asset->size = (uint32_t)loaded_size;
    if (!validate_header_and_sections(asset)) {
        if (asset->buffer) {
            free(asset->buffer);
        }
        stage_asset_init(asset);
        return false;
    }

    size_t override_count = stage_override_count(asset);
    asset->tile_overrides = calloc(override_count, sizeof(uint16_t));
    asset->tile_override_valid = calloc(override_count, sizeof(uint8_t));
    if (!asset->tile_overrides || !asset->tile_override_valid) {
        stage_asset_free_overrides(asset);
        free(asset->buffer);
        stage_asset_init(asset);
        return false;
    }

    debugf("stage: loaded %s (%u bytes); STG0 validation passed\n",
           STAGE_ASSET_DFS_PATH, (unsigned)asset->size);
    log_validated_asset(asset);
    return true;
}

void stage_asset_unload(stage_asset_t *asset)
{
    if (!asset) {
        return;
    }
    if (asset->buffer) {
        free(asset->buffer);
    }
    stage_asset_free_overrides(asset);
    stage_asset_init(asset);
}

uint32_t stage_asset_loaded_bytes(const stage_asset_t *asset)
{
    return asset ? asset->size : 0;
}

uint8_t stage_asset_layer_map(const stage_asset_t *asset,
                              uint32_t layer, uint32_t block_x,
                              uint32_t block_y)
{
    if (!asset || !asset->layer_maps || layer >= asset->layer_count ||
        block_x >= asset->layout_width || block_y >= asset->layout_height) {
        return 0;
    }
    return asset->layer_maps[layer * asset->layout_width * asset->layout_height +
                             block_y * asset->layout_width + block_x];
}

uint8_t stage_asset_ordering_value(const stage_asset_t *asset,
                                   uint32_t index)
{
    if (!asset || !asset->ordering || index >= 10u) {
        return 0;
    }
    return asset->ordering[index];
}

uint16_t stage_asset_block_tile(const stage_asset_t *asset,
                                uint32_t block, uint32_t tile_x,
                                uint32_t tile_y)
{
    uint32_t index;
    if (!asset || !asset->blocks || block >= asset->block_count ||
        tile_x >= asset->block_side || tile_y >= asset->block_side) {
        return 0;
    }
    index = (block * asset->block_side * asset->block_side +
             tile_y * asset->block_side + tile_x) * 2u;
    return read_le16(asset->blocks + index);
}

uint16_t stage_asset_world_tile_entry(const stage_asset_t *asset,
                                      uint32_t layer, uint32_t tile_x,
                                      uint32_t tile_y)
{
    uint32_t world_width;
    uint32_t world_height;
    size_t index;
    uint8_t block;

    if (!asset || layer >= asset->layer_count || asset->block_side == 0) {
        return 0;
    }
    world_width = (uint32_t)asset->layout_width * asset->block_side;
    world_height = (uint32_t)asset->layout_height * asset->block_side;
    if (tile_x >= world_width || tile_y >= world_height) {
        return 0;
    }
    index = ((size_t)layer * world_height + tile_y) * world_width + tile_x;
    if (asset->tile_override_valid && asset->tile_override_valid[index]) {
        return asset->tile_overrides[index];
    }
    block = stage_asset_layer_map(asset, layer,
                                  tile_x / asset->block_side,
                                  tile_y / asset->block_side);
    return stage_asset_block_tile(asset, block,
                                  tile_x % asset->block_side,
                                  tile_y % asset->block_side);
}

bool stage_asset_world_tile_is_overridden(const stage_asset_t *asset,
                                          uint32_t layer, uint32_t tile_x,
                                          uint32_t tile_y)
{
    uint32_t world_width;
    uint32_t world_height;
    size_t index;

    if (!asset || !asset->tile_override_valid ||
        layer >= asset->layer_count || asset->block_side == 0) {
        return false;
    }
    world_width = (uint32_t)asset->layout_width * asset->block_side;
    world_height = (uint32_t)asset->layout_height * asset->block_side;
    if (tile_x >= world_width || tile_y >= world_height) {
        return false;
    }
    index = ((size_t)layer * world_height + tile_y) * world_width + tile_x;
    return asset->tile_override_valid[index] != 0;
}

static void stage_asset_set_world_tile(stage_asset_t *asset, uint32_t layer,
                                       uint32_t tile_x, uint32_t tile_y,
                                       uint16_t value)
{
    uint32_t world_width;
    uint32_t world_height;
    size_t index;
    if (!asset || !asset->tile_overrides || !asset->tile_override_valid ||
        layer >= asset->layer_count || asset->block_side == 0) {
        return;
    }
    world_width = (uint32_t)asset->layout_width * asset->block_side;
    world_height = (uint32_t)asset->layout_height * asset->block_side;
    if (tile_x >= world_width || tile_y >= world_height) {
        return;
    }
    index = ((size_t)layer * world_height + tile_y) * world_width + tile_x;
    asset->tile_overrides[index] = value;
    asset->tile_override_valid[index] = 1;
}

bool stage_asset_apply_tile_effect(stage_asset_t *asset, uint8_t effect_id)
{
    static const uint16_t core_wall[5][10] = {
        { 0x0005, 0x0015, 0x000B, 0x001B, 0x0027, 0x0037, 0x0047, 0x0057, 0x0067, 0x0076 },
        { 0x0006, 0x0016, 0x000C, 0x001C, 0x0000, 0x0038, 0x0048, 0x0058, 0x0068, 0x0077 },
        { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0069, 0x0072 },
        { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0064, 0x0073 },
        { 0x8000, 0x8019, 0x800F, 0x801F, 0x802B, 0x803B, 0x8045, 0x8055, 0x8065, 0x8074 },
    };
    static const uint16_t side_walls[9][6] = {
        { 0x0020, 0x0021, 0x0022, 0x0003, 0x000D, 0x800E },
        { 0x0030, 0x0031, 0x0032, 0x0000, 0x002D, 0x802E },
        { 0x0040, 0x0041, 0x0042, 0x0000, 0x0000, 0x802F },
        { 0x0000, 0x0051, 0x0052, 0x0000, 0x0000, 0x0000 },
        { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x8035 },
        { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x8045 },
        { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x8055 },
        { 0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x8065 },
        { 0x006F, 0x0070, 0x0071, 0x0072, 0x0073, 0x8074 },
    };
    int base_x;

    if (!asset || effect_id > 3) {
        return false;
    }
    if (effect_id == 0) {
        for (int column = 0; column < 5; column++) {
            for (int row = 0; row < 10; row++) {
                uint32_t tile_x = (0xC90 / 16) + (uint32_t)column;
                uint32_t tile_y = (0x120 / 16) + (uint32_t)row;
                uint16_t replacement_entry = core_wall[column][row];
                uint16_t original_entry = stage_asset_world_tile_entry(
                    asset, 0, tile_x, tile_y);
                stage_core_override_diagnostic_note_original_tile(
                    effect_id, tile_x, tile_y, original_entry,
                    replacement_entry,
                    stage_asset_descriptor(asset, original_entry & 0x3FFFu),
                    stage_asset_descriptor(asset, replacement_entry & 0x3FFFu));
                stage_asset_set_world_tile(asset, 0, tile_x, tile_y,
                                           replacement_entry);
            }
        }
        return true;
    }
    base_x = effect_id == 1 ? 0x680 : effect_id == 2 ? 0x880 : 0xA80;
    for (int row = 0; row < 9; row++) {
        for (int column = 0; column < 6; column++) {
            uint32_t tile_x = (uint32_t)(base_x / 16) + (uint32_t)column;
            uint32_t tile_y = (uint32_t)(0x130 / 16) + (uint32_t)row;
            uint16_t replacement_entry = side_walls[row][column];
            uint16_t original_entry = stage_asset_world_tile_entry(
                asset, 0, tile_x, tile_y);
            stage_core_override_diagnostic_note_original_tile(
                effect_id, tile_x, tile_y, original_entry, replacement_entry,
                stage_asset_descriptor(asset, original_entry & 0x3FFFu),
                stage_asset_descriptor(asset, replacement_entry & 0x3FFFu));
            stage_asset_set_world_tile(asset, 0, tile_x, tile_y,
                                       replacement_entry);
        }
    }
    return true;
}

void stage_asset_reset_tile_overrides(stage_asset_t *asset)
{
    if (!asset || !asset->tile_overrides || !asset->tile_override_valid) {
        return;
    }
    memset(asset->tile_overrides, 0,
           stage_override_count(asset) * sizeof(*asset->tile_overrides));
    memset(asset->tile_override_valid, 0,
           stage_override_count(asset) * sizeof(*asset->tile_override_valid));
}

uint32_t stage_asset_descriptor(const stage_asset_t *asset,
                                uint32_t index)
{
    if (!asset || !asset->descriptors || index >= asset->descriptor_count) {
        return 0;
    }
    return read_le32(asset->descriptors + index * 4u);
}

uint16_t stage_asset_palette_word(const stage_asset_t *asset,
                                  uint32_t bank, uint32_t color)
{
    uint32_t index;
    if (!asset || !asset->palette || bank >= asset->palette_bank_count ||
        color >= 16u) {
        return 0;
    }
    index = (bank * 16u + color) * 2u;
    return read_le16(asset->palette + index);
}

const uint8_t *stage_asset_texture_page(const stage_asset_t *asset,
                                        uint32_t page)
{
    if (!asset || !asset->texture_ci4 || page >= asset->texture_page_count) {
        return NULL;
    }
    return asset->texture_ci4 + page * STG0_TEXTURE_PAGE_BYTES;
}

const stage_renderer_cache_view_t *stage_asset_renderer_cache(
    const stage_asset_t *asset)
{
    if (!asset || !asset->renderer_cache.data) {
        return NULL;
    }
    return &asset->renderer_cache;
}
