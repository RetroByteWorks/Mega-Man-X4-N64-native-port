#include "stage_texture_region_planner.h"

static bool source_is_valid(const stage_texture_region_source_t *source)
{
    return source && (source->u & 0x0Fu) == 0 &&
        (source->v & 0x0Fu) == 0 &&
        source->u + STAGE_TEXTURE_REGION_TILE_SIZE <= 256u &&
        source->v + STAGE_TEXTURE_REGION_TILE_SIZE <= 256u;
}

void stage_texture_region_make_single(
    const stage_texture_region_source_t *source,
    stage_texture_region_t *region)
{
    if (!region) {
        return;
    }
    if (!source) {
        *region = (stage_texture_region_t){ 0 };
        return;
    }
    *region = (stage_texture_region_t){
        .page = source->page,
        .u = source->u,
        .v = source->v,
        .width = STAGE_TEXTURE_REGION_TILE_SIZE,
        .height = STAGE_TEXTURE_REGION_TILE_SIZE,
        .tile_count = 1,
        .fallback = true,
    };
}

bool stage_texture_region_builder_begin(
    stage_texture_region_builder_t *builder,
    const stage_texture_region_source_t *first,
    uint32_t tmem_bytes)
{
    if (!builder) {
        return false;
    }
    *builder = (stage_texture_region_builder_t){ 0 };
    if (!first || !source_is_valid(first) || tmem_bytes <
        STAGE_TEXTURE_REGION_CI4_TILE_BYTES) {
        return false;
    }
    builder->first = *first;
    builder->tmem_bytes = tmem_bytes;
    builder->tile_count = 1;
    builder->valid = true;
    return true;
}

bool stage_texture_region_builder_append(
    stage_texture_region_builder_t *builder,
    const stage_texture_region_source_t *source)
{
    int direction_u;
    int direction_v;
    int delta_u;
    int delta_v;
    uint32_t count;
    uint32_t next_u;
    uint32_t next_v;

    if (!builder || !builder->valid || !source ||
        builder->tile_count >= STAGE_TEXTURE_REGION_MAX_TILES ||
        !source_is_valid(source) || source->page != builder->first.page) {
        return false;
    }

    count = builder->tile_count;
    delta_u = (int)source->u - (int)builder->first.u;
    delta_v = (int)source->v - (int)builder->first.v;
    if (delta_u == 0 && delta_v == 0) {
        return false;
    }

    direction_u = builder->direction_u;
    direction_v = builder->direction_v;
    if (direction_u == 0 && direction_v == 0) {
        if (!((delta_u == 16 && delta_v == 0) ||
              (delta_u == -16 && delta_v == 0) ||
              (delta_u == 0 && delta_v == 16) ||
              (delta_u == 0 && delta_v == -16))) {
            return false;
        }
        direction_u = delta_u;
        direction_v = delta_v;
    }
    if (delta_u != direction_u * (int)count ||
        delta_v != direction_v * (int)count) {
        return false;
    }
    if ((count + 1u) * STAGE_TEXTURE_REGION_CI4_TILE_BYTES >
        builder->tmem_bytes) {
        return false;
    }

    next_u = (uint32_t)((int)builder->first.u + direction_u * (int)count);
    next_v = (uint32_t)((int)builder->first.v + direction_v * (int)count);
    if (next_u + STAGE_TEXTURE_REGION_TILE_SIZE > 256u ||
        next_v + STAGE_TEXTURE_REGION_TILE_SIZE > 256u) {
        return false;
    }

    builder->direction_u = (int8_t)direction_u;
    builder->direction_v = (int8_t)direction_v;
    builder->tile_count++;
    return true;
}

bool stage_texture_region_builder_finish(
    const stage_texture_region_builder_t *builder,
    stage_texture_region_t *region)
{
    if (!builder || !builder->valid || !region || builder->tile_count == 0) {
        return false;
    }

    if (builder->direction_u == 0 && builder->direction_v == 0) {
        stage_texture_region_make_single(&builder->first, region);
        return true;
    }

    *region = (stage_texture_region_t){
        .page = builder->first.page,
        .u = builder->direction_u < 0
            ? (uint8_t)(builder->first.u -
                        (builder->tile_count - 1u) * 16u)
            : builder->first.u,
        .v = builder->direction_v < 0
            ? (uint8_t)(builder->first.v -
                        (builder->tile_count - 1u) * 16u)
            : builder->first.v,
        .width = (uint16_t)(builder->direction_u != 0
            ? builder->tile_count * STAGE_TEXTURE_REGION_TILE_SIZE
            : STAGE_TEXTURE_REGION_TILE_SIZE),
        .height = (uint16_t)(builder->direction_v != 0
            ? builder->tile_count * STAGE_TEXTURE_REGION_TILE_SIZE
            : STAGE_TEXTURE_REGION_TILE_SIZE),
        .tile_count = builder->tile_count,
        .fallback = builder->tile_count == 1,
    };
    return true;
}

bool stage_texture_region_plan(
    const stage_texture_region_source_t *sources, uint32_t source_count,
    uint32_t start, uint32_t tmem_bytes,
    stage_texture_region_t *region)
{
    stage_texture_region_builder_t builder;

    if (!region) {
        return false;
    }
    *region = (stage_texture_region_t){ 0 };
    if (!sources || start >= source_count ||
        !stage_texture_region_builder_begin(&builder, &sources[start],
                                            tmem_bytes)) {
        return false;
    }

    for (uint32_t index = start + 1u;
         index < source_count &&
         builder.tile_count < STAGE_TEXTURE_REGION_MAX_TILES; index++) {
        if (!stage_texture_region_builder_append(&builder, &sources[index])) {
            break;
        }
    }
    return stage_texture_region_builder_finish(&builder, region);
}

bool stage_texture_region_contains(
    const stage_texture_region_t *region,
    const stage_texture_region_source_t *source)
{
    if (!region || !source || region->tile_count == 0 ||
        source->page != region->page || !source_is_valid(source)) {
        return false;
    }
    return source->u >= region->u &&
        source->u + STAGE_TEXTURE_REGION_TILE_SIZE <=
            (uint32_t)region->u + region->width &&
        source->v >= region->v &&
        source->v + STAGE_TEXTURE_REGION_TILE_SIZE <=
            (uint32_t)region->v + region->height;
}

uint32_t stage_texture_region_bytes(const stage_texture_region_t *region)
{
    if (!region || region->width == 0 || region->height == 0 ||
        (region->width & 1u) != 0) {
        return 0;
    }
    return ((uint32_t)region->width * region->height) / 2u;
}
