#include "stage_renderer.h"
#include "stage_core_override_diagnostic.h"
#include "ps1_clut.h"
#include "stage_ci4_descriptor.h"
#include "stage_rectangle_merger.h"
#include "stage_tile_ordering.h"
#include "stage_texture_region_planner.h"
#if STAGE_RENDERER_BENCHMARK
#include "stage_renderer_benchmark.h"
#endif

#include <libdragon.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define STAGE_TILE_ENTRY_DESCRIPTOR_MASK 0x3FFFu
#define STAGE_TILE_ENTRY_SEMITRANSPARENT 0x4000u
#define STAGE_TILE_ENTRY_BACK_LAYER 0x8000u
#define STAGE_RENDERER_ORDERING_COUNT 10u
#define STAGE_TLUT_SLOT_COUNT 16u
#define STAGE_TLUT_INVALID_BANK 0xFFu

#if STAGE_RENDERER_BENCHMARK
static bool stage_renderer_benchmark_final_measurement_emitted;
#endif

#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
static stage_renderer_integrity_state_t stage_integrity_state;

static stage_renderer_integrity_context_t stage_integrity_context(
    const stage_renderer_t *renderer, uint32_t candidate_index,
    uint8_t page, uint8_t palette_bank, uint8_t source_u, uint8_t source_v,
    uint16_t region_width, uint16_t region_height, uint32_t region_bytes)
{
    uint32_t flags = 0;
    uint32_t candidate_count = renderer ? renderer->visible_candidate_count : 0;
    uint32_t candidate_capacity = renderer
        ? renderer->visible_candidate_capacity : 0;

    if (candidate_count > candidate_capacity) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_CANDIDATE_CAPACITY;
    }
    if (region_bytes > STAGE_TEXTURE_REGION_CI4_TMEM_BYTES) {
        flags |= STAGE_RENDERER_INTEGRITY_FLAG_REGION_TMEM;
    }
    return (stage_renderer_integrity_context_t){
        .initialized = renderer && renderer->initialized,
        .candidate_index = candidate_index,
        .candidate_count = candidate_count,
        .candidate_capacity = candidate_capacity,
        .camera_x = renderer ? renderer->config.world_x : 0,
        .camera_y = renderer ? renderer->config.world_y : 0,
        .page = page,
        .palette_bank = palette_bank,
        .source_u = source_u,
        .source_v = source_v,
        .region_width = region_width,
        .region_height = region_height,
        .region_bytes = region_bytes,
        .flags = flags,
    };
}

static void stage_integrity_check(
    const stage_renderer_t *renderer,
    stage_renderer_integrity_checkpoint_t checkpoint,
    uint32_t candidate_index, uint8_t page, uint8_t palette_bank,
    uint8_t source_u, uint8_t source_v, uint16_t region_width,
    uint16_t region_height)
{
    uint32_t region_bytes = ((uint32_t)region_width * region_height) / 2u;
    stage_renderer_integrity_context_t context = stage_integrity_context(
        renderer, candidate_index, page, palette_bank, source_u, source_v,
        region_width, region_height, region_bytes);
    (void)stage_renderer_integrity_check(&stage_integrity_state, checkpoint,
                                         &context);
}

static void stage_integrity_check_plain(
    const stage_renderer_t *renderer,
    stage_renderer_integrity_checkpoint_t checkpoint)
{
    stage_integrity_check(renderer, checkpoint, UINT32_MAX, 0, 0, 0, 0, 0, 0);
}
#endif

#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
void stage_renderer_integrity_bind(uintptr_t renderer_address,
                                   const uint32_t *prefix_canary,
                                   uint32_t prefix_words,
                                   const uint32_t *suffix_canary,
                                   uint32_t suffix_words)
{
    stage_renderer_integrity_init(
        &stage_integrity_state, renderer_address, prefix_canary, prefix_words,
        suffix_canary, suffix_words, 0x51A7C0DEu);
}

void stage_renderer_integrity_checkpoint(
    const stage_renderer_t *renderer,
    stage_renderer_integrity_checkpoint_t checkpoint)
{
    stage_integrity_check_plain(renderer, checkpoint);
}

void stage_renderer_integrity_report_deferred(void)
{
    stage_renderer_integrity_state_t *state = &stage_integrity_state;
    const stage_renderer_integrity_context_t *first =
        &state->first_failure_context;
    const stage_renderer_integrity_context_t *last =
        &state->last_success_context;

    if (state->report_emitted || state->failure_count == 0) {
        return;
    }
    state->report_emitted = true;
    debugf("stage integrity: first=%s transition=%s failures=%u checks=%u "
           "renderer=0x%08lx first_init=%u flags=0x%08X "
           "first_camera=(%d,%d) candidate=%u region=%ux%u page=%u "
           "palette=%u source=(%u,%u) last_ok=%s last_camera=(%d,%d) "
           "last_candidate=%u\n",
           stage_renderer_integrity_checkpoint_name(
               state->first_failure_checkpoint),
           stage_renderer_integrity_checkpoint_name(
               state->first_transition_checkpoint),
           (unsigned)state->failure_count, (unsigned)state->check_count,
           (unsigned long)state->renderer_address,
           first->initialized ? 1u : 0u, (unsigned)first->flags,
           (int)first->camera_x, (int)first->camera_y,
           (unsigned)first->candidate_index, (unsigned)first->region_width,
           (unsigned)first->region_height, (unsigned)first->page,
           (unsigned)first->palette_bank, (unsigned)first->source_u,
           (unsigned)first->source_v,
           stage_renderer_integrity_checkpoint_name(
               state->last_success_checkpoint),
           (int)last->camera_x, (int)last->camera_y,
           (unsigned)last->candidate_index);
}
#endif

#if STAGE_RENDERER_MEMORY_DIAGNOSTICS
/* These linker symbols are emitted by libdragon's N64 linker script. */
extern char __text_start[];
extern char __text_end[];
extern char __bss_start[];
extern char __bss_end[];
extern char __rom_end[];
#endif

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
static bool is_st00_animated_palette_bank(uint8_t palette_bank)
{
    switch (palette_bank) {
    case 0x78:
    case 0x6B:
    case 0x6E:
    case 0x6F:
    case 0x56:
    case 0x55:
    case 0x51:
    case 0x57:
    case 0x53:
    case 0x54:
        return true;
    default:
        return false;
    }
}
#endif

#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0

#define STAGE_GLASS_SPAN_CACHE_MAX_SPANS 128u

typedef struct {
    uint8_t x0;
    uint8_t x1;
} stage_glass_span_t;

struct stage_glass_span_cache_entry_s {
    uint8_t page;
    uint8_t u;
    uint8_t v;
    uint16_t span_count;
    uint16_t row_offsets[17];
    uint8_t indices[16 * 16];
    stage_glass_span_t spans[STAGE_GLASS_SPAN_CACHE_MAX_SPANS];
};

typedef struct {
    uint32_t tiles;
    uint32_t pixels;
    uint32_t spans;
    uint32_t batches;
    uint32_t rdp_wait_us;
    uint32_t cache_sync_us;
    uint32_t cpu_us;
} stage_glass_span_metrics_t;

#endif

/* The section stores ten values in the original table order:
 * [object0, object1, object2, object3,
 *  layer0-back, layer0-front, layer1-back, layer1-front,
 *  layer2-back, layer2-front]. */
static const uint8_t back_ordering_indices[STG0_LAYER_COUNT] = { 4, 6, 8 };
static const uint8_t front_ordering_indices[STG0_LAYER_COUNT] = { 5, 7, 9 };

/* ST00_00's player uses object group 0, whose lane is ordering[0].  Keep the
 * lane value sourced from STG0 rather than baking a global layer swap into the
 * renderer.  No ST00_00 background tile shares the player lane. */
static stage_render_phase_t stage_phase_for_lane(const stage_asset_t *asset,
                                                 uint8_t ordering_lane)
{
#if STAGE_SUBSTAGE == 0
    const uint8_t player_lane = stage_asset_ordering_value(asset, 0);

    return ordering_lane < player_lane
        ? STAGE_RENDER_PHASE_POST_PLAYER
        : STAGE_RENDER_PHASE_PRE_PLAYER;
#else
    /* The phase split is intentionally scoped to ST00_00. */
    (void)asset;
    (void)ordering_lane;
    return STAGE_RENDER_PHASE_PRE_PLAYER;
#endif
}

static int descriptor_palette_bank(uint32_t descriptor)
{
    uint16_t clut_id = (uint16_t)(0x7900u |
        ((descriptor & 0xF000u) >> 6) |
        ((descriptor & 0x0F00u) >> 8));
    ps1_clut_address_t address = ps1_decode_clut_address(clut_id);
    int palette_row = (int)address.y - 480;
    /* address.x_words is already the physical coordinate; the encoded
     * horizontal CLUT field is measured in 16-word units. */
    int palette_column = (int)(address.x_words / 16u);
    int bank = palette_row * 16 + palette_column;

    return bank >= 0 && bank < (int)STG0_PALETTE_BANK_COUNT ? bank : -1;
}

static bool op_precedes(const stage_tile_metadata_t *left,
                        const stage_tile_metadata_t *right)
{
    return stage_tile_order_precedes(left->priority, left->sequence,
                                     right->priority, right->sequence);
}

/* Layer 0 is traversed block-major, then tile-major.  Dynamic replacements
 * must use that same immutable sequence instead of their local effect-region
 * insertion count so they can be merged with cached static metadata. */
static uint32_t stage_layer0_canonical_sequence(uint32_t tile_x,
                                                uint32_t tile_y)
{
    return stage_tile_canonical_sequence(STG0_LAYOUT_WIDTH, tile_x, tile_y);
}

static void sort_draw_ops(stage_tile_metadata_t *ops, uint32_t count)
{
    for (uint32_t index = 1; index < count; index++) {
        stage_tile_metadata_t current = ops[index];
        uint32_t insert = index;
        while (insert > 0 && op_precedes(&current, &ops[insert - 1])) {
            ops[insert] = ops[insert - 1];
            insert--;
        }
        ops[insert] = current;
    }
}

/* The metadata sort order is also the canonical render order.  Phase 0 is
 * emitted before phase 1, so an indexed visibility result can be partitioned
 * without changing the relative order of either phase. */
static bool stage_phase_order_is_valid(const stage_tile_metadata_t *tiles,
                                       uint32_t count)
{
    bool saw_post_player = false;

    if (count != 0 && !tiles) {
        return false;
    }
    for (uint32_t index = 0; index < count; index++) {
        if (tiles[index].render_phase > STAGE_RENDER_PHASE_POST_PLAYER) {
            return false;
        }
        if (tiles[index].render_phase == STAGE_RENDER_PHASE_POST_PLAYER) {
            saw_post_player = true;
        } else if (saw_post_player) {
            return false;
        }
    }
    return true;
}

#if STAGE_RENDERER_MEMORY_DIAGNOSTICS
static void stage_renderer_report_memory_layout(
    const stage_renderer_t *renderer)
{
    const uintptr_t metadata_address = (uintptr_t)renderer->cached_tiles;
    const uintptr_t spatial_address = (uintptr_t)renderer->spatial_indices;
    const uintptr_t visible_address =
        (uintptr_t)renderer->visible_candidates;
    const uintptr_t tlut_address = (uintptr_t)renderer->tlut_banks;

    debugf("stage renderer memory: heap_origin=0x%08lx "
           "text=[0x%08lx,0x%08lx) bss=[0x%08lx,0x%08lx) "
           "rom_end=0x%08lx\n",
           (unsigned long)(uintptr_t)HEAP_START_ADDR,
           (unsigned long)(uintptr_t)__text_start,
           (unsigned long)(uintptr_t)__text_end,
           (unsigned long)(uintptr_t)__bss_start,
           (unsigned long)(uintptr_t)__bss_end,
           (unsigned long)(uintptr_t)__rom_end);
    debugf("stage renderer memory: metadata=0x%08lx size=%lu stride=%lu "
           "spatial=0x%08lx size=%lu visible=0x%08lx size=%lu\n",
           (unsigned long)metadata_address,
           (unsigned long)(renderer->cached_tile_count *
                           sizeof(*renderer->cached_tiles)),
           (unsigned long)sizeof(*renderer->cached_tiles),
           (unsigned long)spatial_address,
           (unsigned long)(renderer->spatial_index_count *
                           sizeof(*renderer->spatial_indices)),
           (unsigned long)visible_address,
           (unsigned long)(renderer->visible_candidate_capacity *
                           sizeof(*renderer->visible_candidates)));
    debugf("stage renderer memory: tlut=0x%08lx size=%lu align8=%u "
           "align16=%u alloc_order=%s offline=%u\n",
           (unsigned long)tlut_address,
           (unsigned long)sizeof(renderer->tlut_banks),
           (unsigned)((tlut_address & 7u) == 0),
           (unsigned)((tlut_address & 15u) == 0),
#if STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER
           "runtime",
#else
           "offline-reference",
#endif
           (unsigned)STAGE_RENDERER_OFFLINE_CACHE);
}
#endif

#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0

static stage_glass_span_cache_entry_t *stage_glass_span_find(
    stage_renderer_t *renderer, uint8_t page, uint8_t u, uint8_t v)
{
    for (uint16_t index = 0; index < renderer->glass_span_cache_count;
         index++) {
        stage_glass_span_cache_entry_t *entry =
            &renderer->glass_span_cache[index];
        if (entry->page == page && entry->u == u && entry->v == v) {
            return entry;
        }
    }
    return NULL;
}

static bool stage_glass_span_build_entry(const stage_asset_t *asset,
                                         stage_glass_span_cache_entry_t *entry)
{
    const uint8_t *page_data = stage_asset_texture_page(asset, entry->page);

    if (!page_data) {
        return false;
    }

    entry->span_count = 0;
    for (uint32_t y = 0; y < 16; y++) {
        entry->row_offsets[y] = entry->span_count;
        for (uint32_t x = 0; x < 16; x++) {
            uint8_t packed = page_data[(entry->v + y) * 128u +
                                       (entry->u + x) / 2u];
            uint8_t index = (x & 1u) == 0
                ? (uint8_t)(packed >> 4) : (uint8_t)(packed & 0x0Fu);
            entry->indices[y * 16u + x] = index;
        }

        uint32_t x = 0;
        while (x < 16) {
            while (x < 16 && entry->indices[y * 16u + x] == 0) {
                x++;
            }
            if (x == 16) {
                break;
            }
            uint32_t x0 = x;
            while (x < 16 && entry->indices[y * 16u + x] != 0) {
                x++;
            }
            if (entry->span_count >= STAGE_GLASS_SPAN_CACHE_MAX_SPANS) {
                return false;
            }
            entry->spans[entry->span_count++] = (stage_glass_span_t){
                .x0 = (uint8_t)x0,
                .x1 = (uint8_t)x,
            };
        }
    }
    entry->row_offsets[16] = entry->span_count;
    return true;
}

static bool stage_glass_span_cache_build(stage_renderer_t *renderer)
{
    uint16_t unique_count;
    uint32_t setup_start = TICKS_READ();

    /* Use the tile count as a temporary upper bound while collecting unique
     * (page,u,v) keys, then shrink the allocation before building masks. */
    renderer->glass_span_cache = calloc(
        renderer->cached_tile_count, sizeof(*renderer->glass_span_cache));
    if (renderer->cached_tile_count != 0 && !renderer->glass_span_cache) {
        return false;
    }
    renderer->glass_span_cache_count = 0;
    for (uint32_t index = 0; index < renderer->cached_tile_count; index++) {
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        if (!tile->semitransparent || stage_glass_span_find(
                renderer, tile->page, tile->u, tile->v)) {
            continue;
        }
        stage_glass_span_cache_entry_t *entry = &renderer->glass_span_cache[
            renderer->glass_span_cache_count++];
        entry->page = tile->page;
        entry->u = tile->u;
        entry->v = tile->v;
    }

    unique_count = renderer->glass_span_cache_count;
    if (unique_count != 0) {
        stage_glass_span_cache_entry_t *shrunk = realloc(
            renderer->glass_span_cache,
            unique_count * sizeof(*renderer->glass_span_cache));
        if (!shrunk) {
            free(renderer->glass_span_cache);
            renderer->glass_span_cache = NULL;
            renderer->glass_span_cache_count = 0;
            return false;
        }
        renderer->glass_span_cache = shrunk;
    }

    for (uint16_t index = 0; index < unique_count; index++) {
        stage_glass_span_cache_entry_t *entry =
            &renderer->glass_span_cache[index];
        if (!stage_glass_span_build_entry(renderer->asset, entry)) {
            free(renderer->glass_span_cache);
            renderer->glass_span_cache = NULL;
            renderer->glass_span_cache_count = 0;
            return false;
        }
    }

    debugf("stage glass span CPU: setup_us=%u source_rects=%u\n",
           (unsigned)TICKS_TO_US(TICKS_DISTANCE(setup_start, TICKS_READ())),
           (unsigned)renderer->glass_span_cache_count);
    return true;
}

static void stage_glass_span_cache_shutdown(stage_renderer_t *renderer)
{
    free(renderer->glass_span_cache);
    renderer->glass_span_cache = NULL;
    renderer->glass_span_cache_count = 0;
}

#endif

static bool collect_stage_tile_metadata(stage_renderer_t *renderer,
                                        stage_tile_metadata_t *tiles,
                                        uint32_t tile_capacity,
                                        uint32_t *tile_count,
                                        bool report_errors)
{
    const stage_asset_t *asset = renderer->asset;
    uint32_t sequence = 0;
    uint32_t count = 0;

    for (uint32_t layer = 0; layer < STG0_LAYER_COUNT; layer++) {
        const uint32_t back_order_index = back_ordering_indices[layer];
        const uint32_t front_order_index = front_ordering_indices[layer];

        if (back_order_index >= STAGE_RENDERER_ORDERING_COUNT ||
            front_order_index >= STAGE_RENDERER_ORDERING_COUNT) {
            debugf("stage renderer: invalid ordering index for layer %u\n",
                   (unsigned)layer);
            return false;
        }

        for (uint32_t block_y = 0; block_y < STG0_LAYOUT_HEIGHT; block_y++) {
            for (uint32_t block_x = 0; block_x < STG0_LAYOUT_WIDTH; block_x++) {
                uint32_t block = stage_asset_layer_map(asset, layer,
                                                       block_x, block_y);
                if (block >= asset->block_count) {
                    if (report_errors) {
                        debugf("stage renderer: layer %u map[%u,%u] block %u is out of range\n",
                               (unsigned)layer, (unsigned)block_x,
                               (unsigned)block_y, (unsigned)block);
                    }
                    renderer->invalid_reference_count++;
                    continue;
                }

                for (uint32_t tile_y = 0; tile_y < 16; tile_y++) {
                    for (uint32_t tile_x = 0; tile_x < 16; tile_x++) {
                        const int world_x = (int)block_x * 256 + (int)tile_x * 16;
                        const int world_y = (int)block_y * 256 + (int)tile_y * 16;
                        uint16_t tile_entry;

                        sequence++;
                        tile_entry = stage_asset_world_tile_entry(
                            asset, layer, block_x * 16u + tile_x,
                            block_y * 16u + tile_y);
                        if (tile_entry == 0) {
                            continue;
                        }

                        bool semitransparent =
                            (tile_entry & STAGE_TILE_ENTRY_SEMITRANSPARENT) != 0;
                        bool back_layer =
                            (tile_entry & STAGE_TILE_ENTRY_BACK_LAYER) != 0;
                        uint32_t ordering_index = back_layer
                            ? back_order_index : front_order_index;
                        uint16_t descriptor_index =
                            tile_entry & STAGE_TILE_ENTRY_DESCRIPTOR_MASK;
                        uint32_t descriptor = stage_asset_descriptor(
                            asset, descriptor_index);
                        uint32_t page = (descriptor >> 24) & 0xFFu;
                        int palette_bank = descriptor_palette_bank(descriptor);

                        if (descriptor_index >= asset->descriptor_count ||
                            page >= asset->texture_page_count ||
                            palette_bank < 0 ||
                            palette_bank >= (int)asset->palette_bank_count) {
                            if (report_errors) {
                                debugf("stage renderer: invalid tile layer=%u block=%u tile=%u,%u desc=%u page=%u\n",
                                       (unsigned)layer, (unsigned)block,
                                       (unsigned)tile_x, (unsigned)tile_y,
                                       (unsigned)descriptor_index,
                                       (unsigned)page);
                            }
                            renderer->invalid_reference_count++;
                            continue;
                        }

                        if (tiles && count >= tile_capacity) {
                            debugf("stage renderer: cached tile limit exceeded\n");
                            return false;
                        }

                        if (tiles) {
                            tiles[count] = (stage_tile_metadata_t){
                                .world_x = (int16_t)world_x,
                                .world_y = (int16_t)world_y,
                                .descriptor_index = descriptor_index,
                                .priority = stage_asset_ordering_value(
                                    asset, ordering_index),
                                .ordering_lane = stage_asset_ordering_value(
                                    asset, ordering_index),
                                .layer = (uint8_t)layer,
                                .back_layer = back_layer,
                                .render_phase = stage_phase_for_lane(
                                    asset,
                                    stage_asset_ordering_value(
                                        asset, ordering_index)),
                                .semitransparent = semitransparent,
                                .page = (uint8_t)page,
                                .palette_bank = (uint8_t)palette_bank,
                                .u = (uint8_t)((descriptor >> 12) & 0xF0u),
                                .v = (uint8_t)((descriptor >> 16) & 0xF0u),
                                .sequence = sequence,
                            };
                        }
                        count++;
                    }
                }
            }
        }
    }

    *tile_count = count;
    return true;
}

static bool build_tile_cache(stage_renderer_t *renderer)
{
    stage_tile_metadata_t *tiles;
    uint32_t tile_count = 0;
    uint32_t emitted_count = 0;

    /* Keep the original traversal sequence globally: filtering this sorted
     * list for a viewport gives the same stable ordering as the old
     * viewport-local collection and sort. */
    renderer->invalid_reference_count = 0;
    if (!collect_stage_tile_metadata(renderer, NULL, 0, &tile_count, false)) {
        return false;
    }

    tiles = tile_count ? malloc(tile_count * sizeof(*tiles)) : NULL;
    if (tile_count && !tiles) {
        debugf("stage renderer: failed to allocate %u cached tiles\n",
               (unsigned)tile_count);
        return false;
    }

    renderer->invalid_reference_count = 0;
    if (!collect_stage_tile_metadata(renderer, tiles, tile_count,
                                     &emitted_count, true) ||
        emitted_count != tile_count) {
        free(tiles);
        return false;
    }
    sort_draw_ops(tiles, tile_count);
    renderer->cached_tiles = tiles;
    renderer->cached_tile_count = tile_count;
    return true;
}

static bool stage_spatial_bucket_range(int coordinate, int extent,
                                       uint32_t bucket_limit,
                                       uint32_t *first,
                                       uint32_t *last)
{
    const int world_extent = (int)(bucket_limit *
                                   STAGE_SPATIAL_BUCKET_SIZE);
    int end;

    if (!first || !last || extent <= 0) {
        return false;
    }

    end = coordinate + extent - 1;
    if (end < 0 || coordinate >= world_extent) {
        return false;
    }
    if (coordinate < 0) {
        coordinate = 0;
    }
    if (end >= world_extent) {
        end = world_extent - 1;
    }

    *first = (uint32_t)coordinate / STAGE_SPATIAL_BUCKET_SIZE;
    *last = (uint32_t)end / STAGE_SPATIAL_BUCKET_SIZE;
    return *first <= *last && *last < bucket_limit;
}

static void release_spatial_visibility_index(stage_renderer_t *renderer)
{
    if (!renderer) {
        return;
    }

    free(renderer->spatial_indices);
    free(renderer->visible_candidates);
    renderer->spatial_indices = NULL;
    renderer->visible_candidates = NULL;
    renderer->spatial_index_count = 0;
    renderer->visible_candidate_count = 0;
    renderer->visible_candidate_capacity = 0;
    renderer->visible_bucket_query_count = 0;
    renderer->visible_candidates_valid = false;
    renderer->spatial_index_ready = false;
    memset(renderer->spatial_bucket_offsets, 0,
           sizeof(renderer->spatial_bucket_offsets));
}

static bool build_spatial_visibility_index(stage_renderer_t *renderer)
{
    uint32_t write_offsets[STAGE_SPATIAL_BUCKET_COUNT];
    uint32_t total = 0;

    if (!renderer || renderer->cached_tile_count > UINT16_MAX) {
        return false;
    }

    release_spatial_visibility_index(renderer);
    for (uint32_t index = 0; index < renderer->cached_tile_count; index++) {
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        uint32_t bucket_x0;
        uint32_t bucket_x1;
        uint32_t bucket_y0;
        uint32_t bucket_y1;

        if (!stage_spatial_bucket_range(tile->world_x, 16,
                                        STAGE_SPATIAL_BUCKET_COUNT_X,
                                        &bucket_x0, &bucket_x1) ||
            !stage_spatial_bucket_range(tile->world_y, 16,
                                        STAGE_SPATIAL_BUCKET_COUNT_Y,
                                        &bucket_y0, &bucket_y1)) {
            continue;
        }

        for (uint32_t bucket_y = bucket_y0; bucket_y <= bucket_y1;
             bucket_y++) {
            for (uint32_t bucket_x = bucket_x0; bucket_x <= bucket_x1;
                 bucket_x++) {
                renderer->spatial_bucket_offsets[
                    bucket_y * STAGE_SPATIAL_BUCKET_COUNT_X + bucket_x]++;
            }
        }
    }

    for (uint32_t bucket = 0; bucket < STAGE_SPATIAL_BUCKET_COUNT; bucket++) {
        uint32_t count = renderer->spatial_bucket_offsets[bucket];
        renderer->spatial_bucket_offsets[bucket] = total;
        total += count;
    }
    renderer->spatial_bucket_offsets[STAGE_SPATIAL_BUCKET_COUNT] = total;

    if (total != 0) {
        renderer->spatial_indices = malloc(
            total * sizeof(*renderer->spatial_indices));
        if (!renderer->spatial_indices) {
            release_spatial_visibility_index(renderer);
            return false;
        }
    }

    memcpy(write_offsets, renderer->spatial_bucket_offsets,
           sizeof(write_offsets));
    for (uint32_t index = 0; index < renderer->cached_tile_count; index++) {
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        uint32_t bucket_x0;
        uint32_t bucket_x1;
        uint32_t bucket_y0;
        uint32_t bucket_y1;

        if (!stage_spatial_bucket_range(tile->world_x, 16,
                                        STAGE_SPATIAL_BUCKET_COUNT_X,
                                        &bucket_x0, &bucket_x1) ||
            !stage_spatial_bucket_range(tile->world_y, 16,
                                        STAGE_SPATIAL_BUCKET_COUNT_Y,
                                        &bucket_y0, &bucket_y1)) {
            continue;
        }

        for (uint32_t bucket_y = bucket_y0; bucket_y <= bucket_y1;
             bucket_y++) {
            for (uint32_t bucket_x = bucket_x0; bucket_x <= bucket_x1;
                 bucket_x++) {
                uint32_t bucket = bucket_y * STAGE_SPATIAL_BUCKET_COUNT_X +
                                  bucket_x;
                renderer->spatial_indices[write_offsets[bucket]++] =
                    (uint16_t)index;
            }
        }
    }

    if (renderer->cached_tile_count != 0) {
        renderer->visible_candidates = malloc(
            renderer->cached_tile_count * sizeof(*renderer->visible_candidates));
        if (!renderer->visible_candidates) {
            release_spatial_visibility_index(renderer);
            return false;
        }
    }

    renderer->spatial_index_count = total;
    renderer->visible_candidate_capacity = renderer->cached_tile_count;
    renderer->spatial_index_ready = true;
    return true;
}

static uint16_t renderer_cache_read_be16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] << 8) | data[1];
}

static uint32_t renderer_cache_read_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | data[3];
}

static bool load_renderer_cache(stage_renderer_t *renderer)
{
    const stage_renderer_cache_view_t *cache;
    stage_tile_metadata_t *tiles = NULL;
    uint16_t *spatial_indices = NULL;
    uint16_t *visible_candidates = NULL;

    if (!renderer || !renderer->asset) {
        return false;
    }
    cache = stage_asset_renderer_cache(renderer->asset);
    if (!cache || cache->tile_count > UINT16_MAX) {
        return false;
    }
    if (cache->tile_count != 0) {
        tiles = malloc(cache->tile_count * sizeof(*tiles));
#if STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER
        /* Match build_tile_cache() followed by
         * build_spatial_visibility_index(): the spatial buffer is allocated
         * before the per-frame candidate buffer. */
        if (cache->spatial_index_count != 0) {
            spatial_indices = malloc(cache->spatial_index_count *
                                     sizeof(*spatial_indices));
        }
        visible_candidates = malloc(cache->tile_count *
                                    sizeof(*visible_candidates));
#else
        /* Preserve the original offline layout for the reference ROM. */
        visible_candidates = malloc(cache->tile_count *
                                    sizeof(*visible_candidates));
#endif
    }
#if STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER
    if (cache->tile_count == 0 && cache->spatial_index_count != 0) {
        spatial_indices = malloc(cache->spatial_index_count *
                                 sizeof(*spatial_indices));
    }
#else
    if (cache->spatial_index_count != 0) {
        spatial_indices = malloc(cache->spatial_index_count *
                                 sizeof(*spatial_indices));
        if (!spatial_indices) {
            free(tiles);
            free(visible_candidates);
            return false;
        }
    }
#endif
    if (!tiles || !visible_candidates ||
        (cache->spatial_index_count != 0 && !spatial_indices)) {
        free(tiles);
        free(spatial_indices);
        free(visible_candidates);
        return false;
    }

    for (uint32_t index = 0; index < cache->tile_count; index++) {
        const uint8_t *record = cache->metadata +
            index * STG0_RENDERER_CACHE_METADATA_BYTES;
        stage_tile_metadata_t *tile = &tiles[index];
        tile->world_x = (int16_t)renderer_cache_read_be16(record + 0);
        tile->world_y = (int16_t)renderer_cache_read_be16(record + 2);
        tile->descriptor_index = renderer_cache_read_be16(record + 4);
        tile->priority = record[6];
        tile->ordering_lane = record[7];
        tile->layer = record[8];
        tile->back_layer = record[9];
        tile->render_phase = (stage_render_phase_t)record[10];
        tile->semitransparent = record[11];
        tile->page = record[12];
        tile->palette_bank = record[13];
        tile->u = record[14];
        tile->v = record[15];
        tile->sequence = renderer_cache_read_be32(record + 16);

        if (tile->world_x < 0 || tile->world_y < 0 ||
            (uint32_t)tile->world_x >= renderer->asset->layout_width *
                renderer->asset->block_side * 16u ||
            (uint32_t)tile->world_y >= renderer->asset->layout_height *
                renderer->asset->block_side * 16u ||
            tile->descriptor_index >= renderer->asset->descriptor_count ||
            tile->layer >= renderer->asset->layer_count ||
            tile->render_phase > STAGE_RENDER_PHASE_POST_PLAYER ||
            tile->back_layer > 1 || tile->semitransparent > 1 ||
            tile->page >= renderer->asset->texture_page_count ||
            tile->palette_bank >= renderer->asset->palette_bank_count ||
            (tile->u & 0x0Fu) != 0 || (tile->v & 0x0Fu) != 0) {
            free(tiles);
            free(spatial_indices);
            free(visible_candidates);
            return false;
        }
    }
    if (!stage_phase_order_is_valid(tiles, cache->tile_count)) {
        free(tiles);
        free(spatial_indices);
        free(visible_candidates);
        return false;
    }
    for (uint32_t index = 0; index < STG0_SPATIAL_BUCKET_OFFSET_COUNT;
         index++) {
        renderer->spatial_bucket_offsets[index] = renderer_cache_read_be32(
            cache->bucket_offsets + index * sizeof(uint32_t));
    }
    for (uint32_t index = 0; index < cache->spatial_index_count; index++) {
        spatial_indices[index] = renderer_cache_read_be16(
            cache->spatial_indices + index * sizeof(uint16_t));
    }
    for (uint32_t index = 0; index < STG0_PALETTE_BANK_COUNT * 16u; index++) {
        renderer->tlut_banks[index / 16u][index % 16u] =
            renderer_cache_read_be16(cache->tlut + index * sizeof(uint16_t));
    }

    renderer->cached_tiles = tiles;
    renderer->cached_tile_count = cache->tile_count;
    renderer->spatial_indices = spatial_indices;
    renderer->spatial_index_count = cache->spatial_index_count;
    renderer->visible_candidates = visible_candidates;
    renderer->visible_candidate_capacity = cache->tile_count;
    renderer->visible_candidates_valid = false;
    renderer->spatial_index_ready = true;
    debugf("stage renderer: offline cache loaded tiles=%u spatial_refs=%u\n",
           (unsigned)renderer->cached_tile_count,
           (unsigned)renderer->spatial_index_count);
    return true;
}

#if STAGE_RENDERER_CACHE_COMPARE
static bool tile_metadata_equal(const stage_tile_metadata_t *left,
                                const stage_tile_metadata_t *right)
{
    return left->world_x == right->world_x && left->world_y == right->world_y &&
           left->descriptor_index == right->descriptor_index &&
           left->priority == right->priority &&
           left->ordering_lane == right->ordering_lane &&
           left->layer == right->layer && left->back_layer == right->back_layer &&
           left->render_phase == right->render_phase &&
           left->semitransparent == right->semitransparent &&
           left->page == right->page && left->palette_bank == right->palette_bank &&
           left->u == right->u && left->v == right->v &&
           left->sequence == right->sequence;
}

static bool renderer_cache_equal(const stage_renderer_t *left,
                                 const stage_renderer_t *right)
{
    if (!left || !right || left->cached_tile_count != right->cached_tile_count ||
        left->spatial_index_count != right->spatial_index_count ||
        memcmp(left->spatial_bucket_offsets, right->spatial_bucket_offsets,
               sizeof(left->spatial_bucket_offsets)) != 0 ||
        (left->spatial_index_count != 0 &&
         memcmp(left->spatial_indices, right->spatial_indices,
                left->spatial_index_count * sizeof(*left->spatial_indices)) != 0)) {
        return false;
    }
    for (uint32_t index = 0; index < left->cached_tile_count; index++) {
        if (!tile_metadata_equal(&left->cached_tiles[index],
                                 &right->cached_tiles[index])) {
            return false;
        }
    }
    return true;
}
#endif

static bool update_effective_layer_cameras(stage_renderer_t *renderer)
{
    if (!renderer) {
        return false;
    }
    if (renderer->effective_layer_cameras_valid &&
        renderer->effective_layer_camera_source_x == renderer->config.world_x &&
        renderer->effective_layer_camera_source_y == renderer->config.world_y &&
        renderer->effective_layer_camera_transform_revision ==
            renderer->layer_transform_revision) {
        return true;
    }

    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_effective_camera(
            &renderer->layer_transforms[layer], renderer->config.world_x,
            renderer->config.world_y, &renderer->effective_layer_cameras[layer]);
    }
    renderer->effective_layer_camera_source_x = renderer->config.world_x;
    renderer->effective_layer_camera_source_y = renderer->config.world_y;
    renderer->effective_layer_camera_transform_revision =
        renderer->layer_transform_revision;
    renderer->effective_layer_cameras_valid = true;
#if STAGE_RUNTIME_DIAGNOSTICS
    if (renderer->initialized) {
        renderer->transform_profile_camera_x_calls +=
            STAGE_LAYER_TRANSFORM_LAYER_COUNT;
        renderer->transform_profile_camera_y_calls +=
            STAGE_LAYER_TRANSFORM_LAYER_COUNT;
        for (uint32_t layer = 0;
             layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT; layer++) {
            const stage_layer_transform_t *transform =
                &renderer->layer_transforms[layer];
            if (transform->x_scale_fp != STAGE_LAYER_TRANSFORM_FIXED_ONE ||
                transform->offset_x != 0) {
                renderer->transform_profile_fixed_point_calculations++;
            }
            if (transform->y_scale_fp != STAGE_LAYER_TRANSFORM_FIXED_ONE ||
                transform->offset_y != 0) {
                renderer->transform_profile_fixed_point_calculations++;
            }
        }
    }
#endif
    return true;
}

static bool tile_screen_position(stage_renderer_t *renderer,
                                 const stage_tile_metadata_t *tile,
                                 int *screen_x, int *screen_y)
{
    if (!renderer || !tile || tile->layer >= STAGE_LAYER_TRANSFORM_LAYER_COUNT) {
        return false;
    }
    if (!update_effective_layer_cameras(renderer)) {
        return false;
    }
#if STAGE_RUNTIME_DIAGNOSTICS
    if (renderer->initialized) {
        renderer->transform_profile_draw_screen_calls++;
    }
#endif
    return stage_layer_transform_tile_screen_position_from_camera(
        &renderer->effective_layer_cameras[tile->layer], renderer->config.width,
        renderer->config.height, tile->world_x, tile->world_y, screen_x,
        screen_y);
}

/* The indexed candidate list has already applied this exact viewport
 * predicate using the same effective layer cameras.  Keep the coordinate
 * calculation for submission, but let that caller skip the duplicate boolean
 * visibility test. */
static bool tile_screen_position_unclipped(stage_renderer_t *renderer,
                                          const stage_tile_metadata_t *tile,
                                          int *screen_x, int *screen_y)
{
    if (!renderer || !tile ||
        tile->layer >= STAGE_LAYER_TRANSFORM_LAYER_COUNT ||
        renderer->config.width == 0 || renderer->config.height == 0) {
        return false;
    }
    if (!update_effective_layer_cameras(renderer)) {
        return false;
    }
    *screen_x = (int)tile->world_x -
        (int)renderer->effective_layer_cameras[tile->layer].x;
    *screen_y = (int)tile->world_y -
        (int)renderer->effective_layer_cameras[tile->layer].y;
    return true;
}

static bool rebuild_visible_candidates(stage_renderer_t *renderer)
{
    stage_layer_transform_spatial_view_t view;
    stage_layer_transform_visibility_bounds_t visibility_bounds[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT];
    uint32_t candidate_count;
    uint32_t bucket_count;
#if STAGE_RUNTIME_DIAGNOSTICS
    stage_layer_transform_metrics_t metrics = { 0 };
#endif
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    uint32_t rebuild_start = TICKS_READ();
#endif

    if (!renderer || !renderer->spatial_index_ready ||
        (renderer->cached_tile_count != 0 &&
         !renderer->visible_candidates)) {
        return false;
    }
    if (!update_effective_layer_cameras(renderer)) {
        return false;
    }
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        if (!stage_layer_transform_visibility_bounds(
                &renderer->effective_layer_cameras[layer], renderer->config.width,
                renderer->config.height, &visibility_bounds[layer])) {
            return false;
        }
    }

    view = (stage_layer_transform_spatial_view_t){
        .tile_bytes = (const uint8_t *)renderer->cached_tiles,
        .tile_count = renderer->cached_tile_count,
        .tile_stride = sizeof(*renderer->cached_tiles),
        .world_x_offset = offsetof(stage_tile_metadata_t, world_x),
        .world_y_offset = offsetof(stage_tile_metadata_t, world_y),
        .layer_offset = offsetof(stage_tile_metadata_t, layer),
        .spatial_indices = renderer->spatial_indices,
        .spatial_index_count = renderer->spatial_index_count,
        .bucket_offsets = renderer->spatial_bucket_offsets,
        .bucket_count_x = STAGE_SPATIAL_BUCKET_COUNT_X,
        .bucket_count_y = STAGE_SPATIAL_BUCKET_COUNT_Y,
        .bucket_size = STAGE_SPATIAL_BUCKET_SIZE,
    };
#if STAGE_RUNTIME_DIAGNOSTICS
    if (!stage_layer_transform_collect_visible_from_cameras_with_metrics(
            &view, renderer->layer_transforms, renderer->effective_layer_cameras,
            renderer->config.width, renderer->config.height,
            renderer->visible_candidates, renderer->visible_candidate_capacity,
            &candidate_count, &bucket_count, &metrics)) {
#else
    if (!stage_layer_transform_collect_visible_from_cameras(
            &view, renderer->layer_transforms, renderer->effective_layer_cameras,
            renderer->config.width, renderer->config.height,
            renderer->visible_candidates, renderer->visible_candidate_capacity,
            &candidate_count, &bucket_count)) {
#endif
        return false;
    }

#if STAGE_RUNTIME_DIAGNOSTICS
    renderer->transform_profile_rebuilds++;
    renderer->transform_profile_rebuild_us += TICKS_TO_US(
        TICKS_DISTANCE(rebuild_start, TICKS_READ()));
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        renderer->transform_profile_bucket_queries[layer] +=
            metrics.bucket_queries[layer];
        renderer->transform_profile_filtered_records[layer] +=
            metrics.filtered_records[layer];
    }
    renderer->transform_profile_merge_iterations += metrics.merge_iterations;
    renderer->transform_profile_candidate_screen_tests +=
        metrics.candidate_screen_tests;
    renderer->transform_profile_candidate_visible += metrics.candidate_visible;
#endif
#if STAGE_RENDERER_FRAME_PROFILING
    renderer->profile_pending.candidate_rebuilds++;
    renderer->profile_pending.candidate_count += candidate_count;
    renderer->profile_pending.candidate_rebuild_us += TICKS_TO_US(
        TICKS_DISTANCE(rebuild_start, TICKS_READ()));
#endif

    renderer->visible_candidate_count = candidate_count;
    renderer->visible_bucket_query_count = bucket_count;
    memcpy(renderer->visible_candidates_bounds, visibility_bounds,
           sizeof(renderer->visible_candidates_bounds));
    renderer->visible_candidates_viewport_width = renderer->config.width;
    renderer->visible_candidates_viewport_height = renderer->config.height;
    renderer->visible_candidates_transform_revision =
        renderer->layer_transform_revision;
    renderer->visible_candidates_valid = true;
    return true;
}

static bool prepare_visible_candidates(stage_renderer_t *renderer)
{
    stage_layer_transform_visibility_bounds_t visibility_bounds[
        STAGE_LAYER_TRANSFORM_LAYER_COUNT];
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(
        renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_BEFORE);
#endif
    if (!renderer || !renderer->spatial_index_ready) {
        if (renderer) {
            renderer->visible_candidates_valid = false;
            renderer->visible_candidate_count = 0;
            renderer->visible_bucket_query_count = 0;
        }
        #if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        stage_integrity_check_plain(
            renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER);
        #endif
        return false;
    }

    if (!update_effective_layer_cameras(renderer)) {
        renderer->visible_candidates_valid = false;
        renderer->visible_candidate_count = 0;
        renderer->visible_bucket_query_count = 0;
        #if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        stage_integrity_check_plain(
            renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER);
        #endif
        return false;
    }
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        if (!stage_layer_transform_visibility_bounds(
                &renderer->effective_layer_cameras[layer], renderer->config.width,
                renderer->config.height, &visibility_bounds[layer])) {
            renderer->visible_candidates_valid = false;
            renderer->visible_candidate_count = 0;
            renderer->visible_bucket_query_count = 0;
            #if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check_plain(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER);
            #endif
            return false;
        }
    }

    if (renderer->visible_candidates_valid &&
        renderer->visible_candidates_viewport_width == renderer->config.width &&
        renderer->visible_candidates_viewport_height == renderer->config.height &&
        renderer->visible_candidates_transform_revision ==
            renderer->layer_transform_revision &&
        memcmp(renderer->visible_candidates_bounds, visibility_bounds,
               sizeof(visibility_bounds)) == 0) {
        #if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        stage_integrity_check_plain(
            renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER);
        #endif
        return true;
    }

    if (!rebuild_visible_candidates(renderer)) {
        renderer->visible_candidates_valid = false;
        renderer->visible_candidate_count = 0;
        renderer->visible_bucket_query_count = 0;
        #if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
        stage_integrity_check_plain(
            renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER);
        #endif
        return false;
    }
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(
        renderer, STAGE_RENDERER_INTEGRITY_CHECK_CANDIDATES_AFTER);
#endif
    return true;
}

/* Return the half-open range of the already ordered candidate list for one
 * render phase.  The metadata validator makes this a binary search rather
 * than a second scan.  Any unexpected index or phase value deliberately
 * selects the caller's existing full-traversal fallback. */
static bool stage_renderer_visible_phase_bounds(
    const stage_renderer_t *renderer, stage_render_phase_t phase,
    uint32_t candidate_count, uint32_t *phase_start, uint32_t *phase_end)
{
    uint32_t low = 0;
    uint32_t high = candidate_count;
    uint32_t boundary;

    if (!renderer || !phase_start || !phase_end ||
        phase > STAGE_RENDER_PHASE_POST_PLAYER ||
        (candidate_count != 0 && !renderer->visible_candidates)) {
        return false;
    }
    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        uint32_t index = renderer->visible_candidates[middle];
        if (index >= renderer->cached_tile_count) {
            return false;
        }
        if (renderer->cached_tiles[index].render_phase ==
            STAGE_RENDER_PHASE_POST_PLAYER) {
            high = middle;
        } else if (renderer->cached_tiles[index].render_phase ==
                   STAGE_RENDER_PHASE_PRE_PLAYER) {
            low = middle + 1u;
        } else {
            return false;
        }
    }
    boundary = low;
    if (boundary != 0) {
        uint32_t index = renderer->visible_candidates[boundary - 1u];
        if (index >= renderer->cached_tile_count ||
            renderer->cached_tiles[index].render_phase !=
                STAGE_RENDER_PHASE_PRE_PLAYER) {
            return false;
        }
    }
    if (boundary != candidate_count) {
        uint32_t index = renderer->visible_candidates[boundary];
        if (index >= renderer->cached_tile_count ||
            renderer->cached_tiles[index].render_phase !=
                STAGE_RENDER_PHASE_POST_PLAYER) {
            return false;
        }
    }
    if (phase == STAGE_RENDER_PHASE_PRE_PLAYER) {
        *phase_start = 0;
        *phase_end = boundary;
    } else {
        *phase_start = boundary;
        *phase_end = candidate_count;
    }
    return true;
}

/* The cached terrain list is already sorted by descending ordering lane.  A
 * binary search gives the first candidate at or below a lane without adding a
 * second terrain traversal or a per-tile callback. */
static uint32_t stage_renderer_ordering_lane_boundary(
    const stage_renderer_t *renderer, bool indexed_visibility,
    uint32_t iteration_start, uint32_t iteration_end, uint8_t ordering_lane)
{
    uint32_t low = iteration_start;
    uint32_t high = iteration_end;

    while (low < high) {
        uint32_t middle = low + (high - low) / 2u;
        uint32_t index = indexed_visibility
            ? renderer->visible_candidates[middle] : middle;
        if (index >= renderer->cached_tile_count) {
            return iteration_end;
        }
        if (renderer->cached_tiles[index].ordering_lane <= ordering_lane) {
            high = middle;
        } else {
            low = middle + 1u;
        }
    }
    return low;
}

typedef struct {
    uint32_t visible_tiles;
    uint32_t semitransparent_tiles;
    uint32_t palette_uploads;
    uint32_t texture_uploads;
    uint32_t texture_upload_bytes;
    uint32_t draw_commands;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    /* Timing fields accumulate raw tick deltas during the hot path and are
     * converted to microseconds once per static phase. */
    uint32_t logical_palette_uploads;
    uint32_t logical_texture_uploads;
    uint32_t logical_texture_upload_bytes;
    uint32_t logical_draw_commands;
    uint32_t logical_texture_residency_hits;
    uint32_t logical_texture_source_changes;
    uint32_t region_planner_invocations;
    uint32_t region_lookahead_entries;
    uint32_t region_lookahead_clipping_calls;
    uint32_t static_traversal_prepare_us;
    uint32_t region_lookahead_us;
    uint32_t region_compatibility_us;
    uint32_t texture_submission_us;
    uint32_t palette_submission_us;
    uint32_t rectangle_submission_us;
    uint32_t metadata_scan_us;
    uint32_t pass_us;
    uint32_t palette_cache_hits;
    uint32_t palette_cache_misses;
    uint32_t palette_rebindings;
    uint32_t palette_fallbacks;
    uint32_t palette_fallback_uploads;
    uint32_t texture_residency_hits;
    uint32_t texture_source_changes;
    uint8_t palette_fallback_reason;
#endif
} stage_draw_stats_t;

#if STAGE_RECTANGLE_MERGING
/* Emit the one pending horizontal rectangle, if any.  The caller performs
 * all compatibility checks before a state-changing operation, so this helper
 * has no renderer traversal or allocation responsibilities. */
static void stage_flush_pending_rectangle(
    stage_rectangle_merge_pending_t *pending,
    stage_draw_stats_t *stats,
    bool submit_static_submissions)
{
    (void)stats;
    if (!pending || !pending->valid) {
        return;
    }
    if (submit_static_submissions) {
#if STAGE_RENDERER_DETAILED_PROFILING
        uint32_t rectangle_submission_start = TICKS_READ();
#endif
        rdpq_texture_rectangle(
            TILE0,
            pending->screen_x,
            pending->screen_y,
            pending->screen_x + pending->width,
            pending->screen_y + 16,
            (int)pending->source_u,
            (int)pending->source_v);
#if STAGE_RENDERER_DETAILED_PROFILING
        stats->rectangle_submission_us += TICKS_DISTANCE(
            rectangle_submission_start, TICKS_READ());
#endif
#if STAGE_RENDERER_FRAME_PROFILING
        stats->draw_commands++;
#endif
    }
    stage_rectangle_merge_reset(pending);
}
#endif

#if STAGE_RENDERER_FRAME_PROFILING
static uint32_t stage_profile_average(uint64_t value, uint32_t frames)
{
    return frames == 0 ? 0u : (uint32_t)(value / frames);
}

static void stage_renderer_profile_report(stage_renderer_t *renderer)
{
    const stage_renderer_profile_accumulator_t *profile = &renderer->profile;
    const uint32_t frames = profile->frame_count;
#if STAGE_RENDERER_BENCHMARK
    static uint32_t benchmark_report_index;
#endif
#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
    const unsigned mode = (unsigned)renderer->static_isolation_mode;
#else
    const unsigned mode = 0u;
#endif
    const char *mode_name = mode == 1u ? "B" : mode == 2u ? "C" : "A";

    if (frames == 0) {
        return;
    }
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    debugf("glass blend diagnostic: benchmark_variant=%s\n",
           stage_renderer_glass_blend_variant_name(renderer));
#endif
#if STAGE_RENDERER_FRAME_PROFILING_LOG
    debugf("stage profile: mode=%s mode_id=%u frames=%u "
           "avg_frame_processing_us=%u "
           "max_frame_processing_us=%u avg_framebuffer_us=%u "
           "max_framebuffer_us=%u avg_remaining_cpu_us=%u "
           "max_remaining_cpu_us=%u avg_stage_prepare_us=%u "
           "max_stage_prepare_us=%u avg_static_us=%u avg_dynamic_us=%u\n",
           mode_name,
           mode,
           (unsigned)frames,
           (unsigned)stage_profile_average(profile->frame_processing_us, frames),
           (unsigned)profile->max_frame_processing_us,
           (unsigned)stage_profile_average(
               profile->framebuffer_acquisition_us, frames),
           (unsigned)profile->max_framebuffer_acquisition_us,
           (unsigned)stage_profile_average(profile->remaining_cpu_us, frames),
           (unsigned)profile->max_remaining_cpu_us,
           (unsigned)stage_profile_average(profile->stage_prepare_us, frames),
           (unsigned)profile->max_stage_prepare_us,
           (unsigned)stage_profile_average(profile->static_us, frames),
           (unsigned)stage_profile_average(profile->dynamic_us, frames));
#if STAGE_RENDERER_DETAILED_PROFILING
    debugf("stage profile: rebuilds_total=%u candidates_total=%u "
           "rebuild_us_total=%u frames_with_rebuild=%u "
           "avg_rebuilds=%u avg_candidates_per_rebuild=%u "
           "avg_rebuild_us=%u static_us=%u dynamic_us=%u "
           "exact_visible_tiles=%u dynamic_tiles=%u static_uploads=%u "
           "static_upload_bytes=%u "
           "dynamic_uploads=%u static_tlut=%u dynamic_tlut=%u "
           "static_rectangles=%u dynamic_rectangles=%u\n",
           (unsigned)profile->candidate_rebuilds,
           (unsigned)profile->candidate_count,
           (unsigned)profile->candidate_rebuild_us,
           (unsigned)profile->frames_with_candidate_rebuilds,
           (unsigned)stage_profile_average(profile->candidate_rebuilds, frames),
           (unsigned)(profile->candidate_rebuilds == 0 ? 0u :
                      profile->candidate_count /
                          profile->candidate_rebuilds),
           (unsigned)(profile->candidate_rebuilds == 0 ? 0u :
                      profile->candidate_rebuild_us /
                          profile->candidate_rebuilds),
           (unsigned)stage_profile_average(profile->static_us, frames),
           (unsigned)stage_profile_average(profile->dynamic_us, frames),
           (unsigned)stage_profile_average(profile->static_visible_tiles, frames),
           (unsigned)stage_profile_average(profile->dynamic_visible_tiles, frames),
           (unsigned)stage_profile_average(
               profile->static_texture_uploads, frames),
           (unsigned)stage_profile_average(
               profile->static_texture_upload_bytes, frames),
           (unsigned)stage_profile_average(
               profile->dynamic_texture_uploads, frames),
           (unsigned)stage_profile_average(profile->static_tlut_uploads, frames),
           (unsigned)stage_profile_average(
               profile->dynamic_tlut_uploads, frames),
           (unsigned)stage_profile_average(profile->static_rectangles, frames),
           (unsigned)stage_profile_average(profile->dynamic_rectangles, frames));
    debugf("stage profile: static_logical_resident_hits=%u "
           "dynamic_resident_hits=%u static_actual_source_changes=%u "
           "static_logical_source_changes=%u dynamic_source_changes=%u "
           "palette_hits=%u palette_misses=%u palette_rebindings=%u "
           "fallback_uploads=%u avg_sync_wait_us=%u sync_waits=%u "
           "static_actual_uploads=%u static_actual_upload_bytes=%u "
           "static_logical_uploads=%u static_logical_upload_bytes=%u "
           "static_actual_tlut=%u static_logical_tlut=%u "
           "static_actual_rectangles=%u static_logical_rectangles=%u "
           "region_planner=%u region_lookahead=%u "
           "region_lookahead_clips=%u\n",
           (unsigned)stage_profile_average(
               profile->static_texture_residency_hits, frames),
           (unsigned)stage_profile_average(
               profile->dynamic_texture_residency_hits, frames),
           (unsigned)stage_profile_average(
               profile->static_texture_source_changes, frames),
           (unsigned)stage_profile_average(
               profile->static_logical_texture_source_changes, frames),
           (unsigned)stage_profile_average(
               profile->dynamic_texture_source_changes, frames),
           (unsigned)stage_profile_average(profile->palette_cache_hits, frames),
           (unsigned)stage_profile_average(
               profile->palette_cache_misses, frames),
           (unsigned)stage_profile_average(profile->palette_rebindings, frames),
           (unsigned)stage_profile_average(
               profile->palette_fallback_uploads, frames),
           (unsigned)stage_profile_average(profile->sync_wait_us, frames),
           (unsigned)profile->sync_wait_count,
           (unsigned)stage_profile_average(profile->static_texture_uploads,
                                           frames),
           (unsigned)stage_profile_average(
               profile->static_texture_upload_bytes, frames),
           (unsigned)stage_profile_average(
               profile->static_logical_texture_uploads, frames),
           (unsigned)stage_profile_average(
               profile->static_logical_texture_upload_bytes, frames),
           (unsigned)stage_profile_average(profile->static_tlut_uploads,
                                           frames),
           (unsigned)stage_profile_average(
               profile->static_logical_tlut_uploads, frames),
           (unsigned)stage_profile_average(profile->static_rectangles, frames),
           (unsigned)stage_profile_average(
               profile->static_logical_rectangles, frames),
           (unsigned)stage_profile_average(
               profile->static_region_planner_invocations, frames),
           (unsigned)stage_profile_average(
               profile->static_region_lookahead_entries, frames),
           (unsigned)stage_profile_average(
               profile->static_region_lookahead_clipping_calls, frames));
    debugf("stage profile static cost us: visibility_rebuild=%u "
           "traversal_prepare=%u region_lookahead=%u "
           "region_compatibility=%u texture_submission=%u "
           "palette_submission=%u rectangle_submission=%u\n",
           (unsigned)stage_profile_average(profile->candidate_rebuild_us,
                                           frames),
           (unsigned)stage_profile_average(
               profile->static_traversal_prepare_us, frames),
           (unsigned)stage_profile_average(
               profile->static_region_lookahead_us, frames),
           (unsigned)stage_profile_average(
               profile->static_region_compatibility_us, frames),
           (unsigned)stage_profile_average(
               profile->static_texture_submission_us, frames),
           (unsigned)stage_profile_average(
               profile->static_palette_submission_us, frames),
           (unsigned)stage_profile_average(
               profile->static_rectangle_submission_us, frames));
#endif
#endif
#if STAGE_RENDERER_BENCHMARK
    if (benchmark_report_index <
        2u * STAGE_RENDERER_BENCHMARK_WORKLOAD_COUNT) {
        const stage_renderer_benchmark_workload_t workload =
            (stage_renderer_benchmark_workload_t)(benchmark_report_index / 2u);
        const bool warmup = (benchmark_report_index & 1u) == 0u;
        debugf("renderer benchmark: window=%u workload=%s phase=%s frames=%u "
               "stage_processing_us=%u stage_prepare_us=%u static_us=%u "
               "dynamic_us=%u logical_rectangles=%u actual_rectangles=%u "
               "logical_texture_uploads=%u actual_texture_uploads=%u "
               "logical_tlut_uploads=%u actual_tlut_uploads=%u "
               "sync_wait_us=%u sync_waits=%u\n",
               (unsigned)(benchmark_report_index / 2u),
               stage_renderer_benchmark_workload_name(workload),
               warmup ? "discarded_warmup" : "measurement",
               (unsigned)frames,
               (unsigned)stage_profile_average(
                   profile->static_us + profile->dynamic_us, frames),
               (unsigned)stage_profile_average(profile->stage_prepare_us,
                                               frames),
               (unsigned)stage_profile_average(profile->static_us, frames),
               (unsigned)stage_profile_average(profile->dynamic_us, frames),
               (unsigned)stage_profile_average(
                   profile->static_logical_rectangles, frames),
               (unsigned)stage_profile_average(profile->static_rectangles,
                                               frames),
               (unsigned)stage_profile_average(
                   profile->static_logical_texture_uploads, frames),
               (unsigned)stage_profile_average(
                   profile->static_texture_uploads, frames),
               (unsigned)stage_profile_average(
                   profile->static_logical_tlut_uploads, frames),
               (unsigned)stage_profile_average(profile->static_tlut_uploads,
                                               frames),
               (unsigned)stage_profile_average(profile->sync_wait_us, frames),
               (unsigned)profile->sync_wait_count);
        if (!warmup &&
            workload == STAGE_RENDERER_BENCHMARK_DENSE) {
            stage_renderer_benchmark_final_measurement_emitted = true;
        }
    }
    benchmark_report_index++;
#endif
#if STAGE_RUNTIME_DIAGNOSTICS
    debugf("stage transform profile: frames=%u rebuilds=%u "
           "avg_rebuild_us=%u bucket_q=(%u,%u,%u) filtered=(%u,%u,%u) "
           "avg_merges=%u avg_tests=%u avg_visible=%u "
           "avg_camera=(%u,%u) avg_fixed=%u avg_draw_screen=%u "
           "avg_draw_fixed=%u\n",
           (unsigned)frames,
           (unsigned)renderer->transform_profile_rebuilds,
           renderer->transform_profile_rebuilds == 0
               ? 0u
               : (unsigned)(renderer->transform_profile_rebuild_us /
                            renderer->transform_profile_rebuilds),
           (unsigned)(renderer->transform_profile_bucket_queries[0] / frames),
           (unsigned)(renderer->transform_profile_bucket_queries[1] / frames),
           (unsigned)(renderer->transform_profile_bucket_queries[2] / frames),
           (unsigned)(renderer->transform_profile_filtered_records[0] / frames),
           (unsigned)(renderer->transform_profile_filtered_records[1] / frames),
           (unsigned)(renderer->transform_profile_filtered_records[2] / frames),
           (unsigned)(renderer->transform_profile_merge_iterations / frames),
           (unsigned)(renderer->transform_profile_candidate_screen_tests /
                      frames),
           (unsigned)(renderer->transform_profile_candidate_visible / frames),
           (unsigned)(renderer->transform_profile_camera_x_calls / frames),
           (unsigned)(renderer->transform_profile_camera_y_calls / frames),
           (unsigned)(renderer->transform_profile_fixed_point_calculations /
                      frames),
           (unsigned)(renderer->transform_profile_draw_screen_calls / frames),
           (unsigned)(renderer->transform_profile_draw_fixed_point_calculations /
                      frames));
    renderer->transform_profile_rebuilds = 0;
    renderer->transform_profile_rebuild_us = 0;
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        renderer->transform_profile_bucket_queries[layer] = 0;
        renderer->transform_profile_filtered_records[layer] = 0;
    }
    renderer->transform_profile_merge_iterations = 0;
    renderer->transform_profile_candidate_screen_tests = 0;
    renderer->transform_profile_candidate_visible = 0;
    renderer->transform_profile_camera_x_calls = 0;
    renderer->transform_profile_camera_y_calls = 0;
    renderer->transform_profile_fixed_point_calculations = 0;
    renderer->transform_profile_draw_screen_calls = 0;
    renderer->transform_profile_draw_fixed_point_calculations = 0;
#endif
    stage_renderer_profile_reset(&renderer->profile);
}

static void stage_renderer_profile_add_stats(
    stage_renderer_profile_frame_t *frame,
    const stage_draw_stats_t *stats,
    bool dynamic)
{
    if (!stats) {
        return;
    }
    uint32_t *visible_tiles = dynamic ? &frame->dynamic_visible_tiles
                                      : &frame->static_visible_tiles;
    uint32_t *texture_uploads = dynamic ? &frame->dynamic_texture_uploads
                                        : &frame->static_texture_uploads;
    uint32_t *tlut_uploads = dynamic ? &frame->dynamic_tlut_uploads
                                     : &frame->static_tlut_uploads;
    uint32_t *rectangles = dynamic ? &frame->dynamic_rectangles
                                   : &frame->static_rectangles;
    uint32_t *residency_hits = dynamic
        ? &frame->dynamic_texture_residency_hits
        : &frame->static_texture_residency_hits;
    uint32_t *source_changes = dynamic
        ? &frame->dynamic_texture_source_changes
        : &frame->static_texture_source_changes;

    *visible_tiles += stats->visible_tiles;
    *texture_uploads += stats->texture_uploads;
    if (!dynamic) {
        frame->static_texture_upload_bytes += stats->texture_upload_bytes;
    }
    *tlut_uploads += stats->palette_uploads;
    *rectangles += stats->draw_commands;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    if (!dynamic) {
        frame->static_logical_texture_uploads +=
            stats->logical_texture_uploads;
        frame->static_logical_texture_upload_bytes +=
            stats->logical_texture_upload_bytes;
        frame->static_logical_tlut_uploads += stats->logical_palette_uploads;
        frame->static_logical_rectangles += stats->logical_draw_commands;
        frame->static_logical_texture_residency_hits +=
            stats->logical_texture_residency_hits;
        frame->static_logical_texture_source_changes +=
            stats->logical_texture_source_changes;
        frame->static_region_planner_invocations +=
            stats->region_planner_invocations;
        frame->static_region_lookahead_entries +=
            stats->region_lookahead_entries;
        frame->static_region_lookahead_clipping_calls +=
            stats->region_lookahead_clipping_calls;
        frame->static_traversal_prepare_us +=
            stats->static_traversal_prepare_us;
        frame->static_region_lookahead_us += stats->region_lookahead_us;
        frame->static_region_compatibility_us +=
            stats->region_compatibility_us;
        frame->static_texture_submission_us +=
            stats->texture_submission_us;
        frame->static_palette_submission_us +=
            stats->palette_submission_us;
        frame->static_rectangle_submission_us +=
            stats->rectangle_submission_us;
    }
    *residency_hits += stats->texture_residency_hits;
    *source_changes += stats->texture_source_changes;
    frame->palette_cache_hits += stats->palette_cache_hits;
    frame->palette_cache_misses += stats->palette_cache_misses;
    frame->palette_rebindings += stats->palette_rebindings;
    frame->palette_fallback_uploads += stats->palette_fallback_uploads;
#endif
}

static void stage_renderer_profile_record_phase(
    stage_renderer_t *renderer, stage_render_phase_t phase,
    const stage_draw_stats_t *cached_stats,
    const stage_draw_stats_t *reference_stats, uint32_t prepare_us,
    const stage_draw_stats_t *static_stats,
    const stage_draw_stats_t *dynamic_stats,
    uint32_t static_us, uint32_t dynamic_us, uint32_t frame_duration_us)
{
    (void)frame_duration_us;
    renderer->profile_pending.stage_prepare_us += prepare_us;
    if (static_stats || dynamic_stats) {
        stage_renderer_profile_add_stats(
            &renderer->profile_pending, static_stats, false);
        stage_renderer_profile_add_stats(
            &renderer->profile_pending, dynamic_stats, true);
        renderer->profile_pending.static_us += static_us;
        renderer->profile_pending.dynamic_us += dynamic_us;
    } else {
        stage_renderer_profile_add_stats(
            &renderer->profile_pending, cached_stats, false);
        stage_renderer_profile_add_stats(
            &renderer->profile_pending, reference_stats, false);
        renderer->profile_pending.static_us += prepare_us;
    }

    if (phase != STAGE_RENDER_PHASE_POST_PLAYER) {
        return;
    }
    renderer->profile_pending_frame_ready = true;
}

void stage_renderer_profile_record_frame_timing(
    stage_renderer_t *renderer,
    uint32_t framebuffer_acquisition_us,
    uint32_t frame_processing_us)
{
    if (!renderer || !renderer->profile_pending_frame_ready) {
        return;
    }

    stage_renderer_profile_accumulate(
        &renderer->profile, &renderer->profile_pending,
        framebuffer_acquisition_us, frame_processing_us);
    memset(&renderer->profile_pending, 0,
           sizeof(renderer->profile_pending));
    renderer->profile_pending_frame_ready = false;
    if (renderer->profile.frame_count == 120u) {
        stage_renderer_profile_report(renderer);
    }
}

#if STAGE_RENDERER_BENCHMARK
bool stage_renderer_benchmark_measurements_complete(
    const stage_renderer_t *renderer)
{
    (void)renderer;
    return stage_renderer_benchmark_final_measurement_emitted;
}
#endif
#endif

#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
void stage_renderer_set_static_isolation_mode(
    stage_renderer_t *renderer,
    stage_renderer_static_isolation_mode_t mode)
{
    if (!renderer || mode > STAGE_RENDERER_STATIC_ISOLATION_MODE_C ||
        renderer->static_isolation_mode == mode) {
        return;
    }
    renderer->static_isolation_mode = mode;
#if STAGE_RENDERER_FRAME_PROFILING
    stage_renderer_profile_reset(&renderer->profile);
    memset(&renderer->profile_pending, 0,
           sizeof(renderer->profile_pending));
    renderer->profile_pending_frame_ready = false;
#endif
}

stage_renderer_static_isolation_mode_t stage_renderer_get_static_isolation_mode(
    const stage_renderer_t *renderer)
{
    return renderer ? renderer->static_isolation_mode
                    : STAGE_RENDERER_STATIC_ISOLATION_MODE_A;
}
#endif

static void stage_renderer_sync_wait(stage_renderer_t *renderer, bool detach)
{
#if STAGE_RENDERER_FRAME_PROFILING
    uint32_t wait_start = TICKS_READ();
#endif
    if (detach) {
        rdpq_detach_wait();
    } else {
        rspq_wait();
    }
#if STAGE_RENDERER_FRAME_PROFILING
    renderer->profile_pending.sync_wait_us += TICKS_TO_US(
        TICKS_DISTANCE(wait_start, TICKS_READ()));
    renderer->profile_pending.sync_wait_count++;
#else
    (void)renderer;
#endif
}

typedef enum {
    STAGE_TLUT_FALLBACK_NONE = 0,
    STAGE_TLUT_FALLBACK_INVALID_RENDERER,
    STAGE_TLUT_FALLBACK_INVALID_PALETTE_TABLE,
    STAGE_TLUT_FALLBACK_UNSUPPORTED_CI4_LAYOUT,
} stage_tlut_fallback_reason_t;

/* This state is intentionally stack-local to one stage draw.  The hardware
 * TLUT and TILE0 state are owned only until this function returns. */
typedef struct {
    uint8_t bank_to_slot[STG0_PALETTE_BANK_COUNT];
    uint8_t slot_to_bank[STAGE_TLUT_SLOT_COUNT];
    uint32_t slot_age[STAGE_TLUT_SLOT_COUNT];
    uint32_t age;
    uint8_t tile0_palette;
    bool tile0_valid;
} stage_tlut_cache_t;

static const char *stage_tlut_fallback_reason_name(
    stage_tlut_fallback_reason_t reason)
{
    switch (reason) {
    case STAGE_TLUT_FALLBACK_INVALID_RENDERER:
        return "invalid_renderer";
    case STAGE_TLUT_FALLBACK_INVALID_PALETTE_TABLE:
        return "invalid_palette_table";
    case STAGE_TLUT_FALLBACK_UNSUPPORTED_CI4_LAYOUT:
        return "unsupported_ci4_layout";
    default:
        return "none";
    }
}

static bool stage_tlut_cache_begin(const stage_renderer_t *renderer,
                                   stage_tlut_cache_t *cache,
                                   stage_tlut_fallback_reason_t *reason)
{
    if (!renderer || !renderer->asset || !cache) {
        if (reason) {
            *reason = STAGE_TLUT_FALLBACK_INVALID_RENDERER;
        }
        return false;
    }
    if (renderer->asset->palette_bank_count == 0 ||
        renderer->asset->palette_bank_count > STG0_PALETTE_BANK_COUNT) {
        if (reason) {
            *reason = STAGE_TLUT_FALLBACK_INVALID_PALETTE_TABLE;
        }
        return false;
    }
    if (STG0_TEXTURE_PAGE_WIDTH != 256u ||
        STG0_TEXTURE_PAGE_HEIGHT != 256u ||
        STG0_TEXTURE_PAGE_WIDTH / 2u != 128u) {
        if (reason) {
            *reason = STAGE_TLUT_FALLBACK_UNSUPPORTED_CI4_LAYOUT;
        }
        return false;
    }

    memset(cache, 0, sizeof(*cache));
    memset(cache->bank_to_slot, STAGE_TLUT_INVALID_BANK,
           sizeof(cache->bank_to_slot));
    memset(cache->slot_to_bank, STAGE_TLUT_INVALID_BANK,
           sizeof(cache->slot_to_bank));
    cache->tile0_valid = false;
    if (reason) {
        *reason = STAGE_TLUT_FALLBACK_NONE;
    }
    return true;
}

static int stage_tlut_cache_find_slot(stage_tlut_cache_t *cache,
                                      uint8_t palette_bank,
                                      stage_renderer_t *renderer,
                                      stage_draw_stats_t *stats,
                                      bool submit)
{
    int slot = cache->bank_to_slot[palette_bank];
    if (slot != STAGE_TLUT_INVALID_BANK) {
        cache->slot_age[slot] = ++cache->age;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
        stats->palette_cache_hits++;
#else
        (void)renderer;
        (void)stats;
#endif
        return slot;
    }

#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    stats->palette_cache_misses++;
#else
    (void)stats;
#endif
    slot = 0;
    for (int index = 0; index < (int)STAGE_TLUT_SLOT_COUNT; index++) {
        if (cache->slot_to_bank[index] == STAGE_TLUT_INVALID_BANK) {
            slot = index;
            break;
        }
        if (cache->slot_age[index] < cache->slot_age[slot]) {
            slot = index;
        }
    }

    if (cache->slot_to_bank[slot] != STAGE_TLUT_INVALID_BANK) {
        cache->bank_to_slot[cache->slot_to_bank[slot]] =
            STAGE_TLUT_INVALID_BANK;
    }
    if (submit) {
#if STAGE_RENDERER_DETAILED_PROFILING
        uint32_t palette_submission_start = TICKS_READ();
#endif
        rdpq_tex_upload_tlut((uint16_t *)stage_renderer_active_palette_source(
                                 renderer, palette_bank),
                             slot * 16, 16);
#if STAGE_RENDERER_DETAILED_PROFILING
        stats->palette_submission_us += TICKS_DISTANCE(
            palette_submission_start, TICKS_READ());
#endif
    }
    cache->slot_to_bank[slot] = palette_bank;
    cache->bank_to_slot[palette_bank] = (uint8_t)slot;
    cache->slot_age[slot] = ++cache->age;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    stats->logical_palette_uploads++;
#endif
    if (submit) {
        stats->palette_uploads++;
    }
    return slot;
}

#if STAGE_CORE_OVERRIDE_TLUT_ISOLATION_DIAGNOSTIC
/* Diagnostic-only isolation: replace the active TLUT slot with the requested
 * bank before a dynamic replacement upload, and invalidate every software
 * mapping because slot 0 no longer contains its previous bank. */
static int stage_tlut_cache_force_dynamic_slot_zero(
    stage_tlut_cache_t *cache, uint8_t palette_bank,
    stage_renderer_t *renderer, stage_draw_stats_t *stats)
{
    if (!cache || !renderer || !stats) {
        return 0;
    }
    rdpq_tex_upload_tlut((uint16_t *)stage_renderer_active_palette_source(
                             renderer, palette_bank), 0, 16);
    memset(cache->bank_to_slot, STAGE_TLUT_INVALID_BANK,
           sizeof(cache->bank_to_slot));
    memset(cache->slot_to_bank, STAGE_TLUT_INVALID_BANK,
           sizeof(cache->slot_to_bank));
    memset(cache->slot_age, 0, sizeof(cache->slot_age));
    cache->slot_to_bank[0] = palette_bank;
    cache->bank_to_slot[palette_bank] = 0;
    cache->slot_age[0] = ++cache->age;
    cache->tile0_palette = 0;
    cache->tile0_valid = false;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    stats->logical_palette_uploads++;
#endif
    stats->palette_uploads++;
    return 0;
}
#endif

static void stage_rebind_ci4_palette(
    const stage_ci4_descriptor_t *resident_descriptor,
    uint8_t palette_slot)
{
    rdpq_set_tile(TILE0, FMT_CI4, resident_descriptor->tmem_addr,
                  resident_descriptor->tmem_pitch, &(rdpq_tileparms_t){
        .palette = palette_slot,
        .s = { .clamp = true },
        .t = { .clamp = true },
    });
    rdpq_set_tile_size(TILE0, resident_descriptor->s0,
                       resident_descriptor->t0, resident_descriptor->s1,
                       resident_descriptor->t1);
}

/* ST00_00 background tiles use the PS1 tile-entry 0x4000 bit to enable
 * primitive semitransparency.  The stage's PS1 tpage mode is abr=1, which is
 * the additive blender.  Keep indexed transparency active in both states:
 * palette index zero must still fail alpha compare. */
static void stage_set_indexed_blend_state(
    stage_renderer_t *renderer, bool additive, bool half_strength,
    bool standard_alpha)
{
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    if (additive) {
#if STAGE_GLASS_BLEND_DIAGNOSTIC
        static const uint8_t tint_colors[][3] = {
            { 255u, 255u, 255u },
            { 255u, 192u, 128u },
            { 128u, 224u, 255u },
            { 255u, 128u, 128u },
            { 160u, 255u, 160u },
        };
        const uint8_t tint_index = renderer
            ? renderer->glass_source_tint_index %
                (uint8_t)(sizeof(tint_colors) / sizeof(tint_colors[0]))
            : 0u;
        const uint8_t brightness = renderer
            ? renderer->glass_source_brightness : 255u;
        const uint8_t source_red = (uint8_t)(
            ((uint16_t)tint_colors[tint_index][0] * brightness) / 255u);
        const uint8_t source_green = (uint8_t)(
            ((uint16_t)tint_colors[tint_index][1] * brightness) / 255u);
        const uint8_t source_blue = (uint8_t)(
            ((uint16_t)tint_colors[tint_index][2] * brightness) / 255u);
        rdpq_set_prim_color(RGBA32(source_red, source_green, source_blue, 255));
        const stage_glass_blend_mode_t mode = renderer
            ? renderer->glass_blend_mode
            : STAGE_GLASS_BLEND_MODE_HALF_ADDITIVE;
        if (mode == STAGE_GLASS_BLEND_MODE_STANDARD_ALPHA) {
            const uint8_t opacity = renderer
                ? renderer->glass_blend_opacity : 128u;
            rdpq_set_env_color(RGBA32(0, 0, 0, opacity));
            /* Modulate RGB by the diagnostic source color. Keep TEX0 alpha
             * in the combiner so palette index zero still fails alpha
             * compare, then scale it by the fixed ENV opacity. */
            rdpq_mode_combiner(RDPQ_COMBINER1(
                (TEX0, 0, PRIM, 0), (TEX0, 0, ENV, 0)));
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
            return;
        }
        if (mode == STAGE_GLASS_BLEND_MODE_COMBINER_AVERAGE) {
            /* Historical approximation: saturate a source-side doubling in
             * the combiner, then average it with the framebuffer. */
            rdpq_set_fog_color(RGBA32(0, 0, 0, 128));
            rdpq_mode_combiner(RDPQ_COMBINER1(
                (TEX0, 0, PRIM, TEX0), (0, 0, 0, TEX0)));
            rdpq_mode_blender(RDPQ_BLENDER((
                IN_RGB, FOG_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
            return;
        }
#endif
        if (standard_alpha) {
            /* The production ST00_00 experiment keeps the original CI4/TLUT
             * RGB values and uses the texture alpha multiplied by a fixed
             * source opacity.  Index zero remains alpha zero and therefore
             * continues to fail the active alpha compare. */
            rdpq_set_prim_color(RGBA32(255, 255, 255, 255));
            rdpq_set_env_color(RGBA32(0, 0, 0, 64));
            rdpq_mode_combiner(RDPQ_COMBINER1(
                (TEX0, 0, PRIM, 0), (TEX0, 0, ENV, 0)));
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
            return;
        }
        if (half_strength) {
#if STAGE_GLASS_BLEND_DIAGNOSTIC
            rdpq_set_env_color(RGBA32(
                source_red / 2u, source_green / 2u, source_blue / 2u, 255));
#else
            rdpq_set_env_color(RGBA32(128, 128, 128, 255));
#endif
            rdpq_mode_combiner(RDPQ_COMBINER1(
                (TEX0, 0, ENV, 0), (0, 0, 0, TEX0)));
        } else {
#if STAGE_GLASS_BLEND_DIAGNOSTIC
            rdpq_mode_combiner(RDPQ_COMBINER1(
                (TEX0, 0, PRIM, 0), (0, 0, 0, TEX0)));
#else
            rdpq_mode_combiner(RDPQ_COMBINER_TEX);
#endif
        }
        rdpq_mode_blender(RDPQ_BLENDER_ADDITIVE);
    }
}

static bool stage_glass_standard_alpha_for_tile(
    const stage_renderer_t *renderer, const stage_tile_metadata_t *tile)
{
    if (!renderer || !tile || !tile->semitransparent) {
        return false;
    }
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    if (renderer->glass_blend_mode == STAGE_GLASS_BLEND_MODE_STANDARD_ALPHA) {
        return true;
    }
    return false;
#endif
#if STAGE_SUBSTAGE == 0
    /* ST00_00's 0x4000 tile-entry bit is the complete scope of this
     * reversible production experiment. */
    return true;
#else
    return false;
#endif
}

/* Keep production ST00_00 glass at the accepted half-strength appearance.
 * Diagnostic builds may select a different mode explicitly. */
static bool stage_glass_half_strength_for_asset(
    const stage_renderer_t *renderer)
{
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    if (renderer && renderer->glass_blend_mode ==
        STAGE_GLASS_BLEND_MODE_HALF_ADDITIVE) {
        return true;
    }
    if (renderer && renderer->glass_blend_mode ==
        STAGE_GLASS_BLEND_MODE_CPU_SATURATED) {
        /* The CPU path owns the ordinary static phases.  If a mandatory
         * lane/dynamic fallback keeps a tile on the RDP path, retain the
         * accepted production appearance instead of invoking full additive. */
        return true;
    }
    if (renderer && renderer->glass_blend_mode !=
        STAGE_GLASS_BLEND_MODE_COUNT) {
        return false;
    }
#endif
    return renderer && renderer->glass_blend_half_strength;
}

static void stage_report_tlut_fallback(stage_draw_stats_t *stats,
                                       stage_tlut_fallback_reason_t reason)
{
    debugf("stage palette cache: fallback reason=%s\n",
           stage_tlut_fallback_reason_name(reason));
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
    stats->palette_fallbacks++;
    stats->palette_fallback_reason = (uint8_t)reason;
#else
    (void)stats;
#endif
}

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
static bool build_stage_chunk_summaries(stage_renderer_t *renderer)
{
    if (!renderer || !renderer->cached_tiles) {
        return false;
    }

    memset(renderer->chunk_summaries, 0,
           sizeof(renderer->chunk_summaries));
    for (uint32_t index = 0; index < renderer->cached_tile_count; index++) {
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        const int chunk_x = (int)tile->world_x / STAGE_CHUNK_CACHE_SIZE;
        const int chunk_y = (int)tile->world_y / STAGE_CHUNK_CACHE_SIZE;
        const uint32_t summary_index =
            (uint32_t)chunk_y * STAGE_SPATIAL_BUCKET_COUNT_X +
            (uint32_t)chunk_x;

        if (tile->world_x < 0 || tile->world_y < 0 ||
            chunk_x < 0 || chunk_y < 0 ||
            chunk_x >= (int)STAGE_SPATIAL_BUCKET_COUNT_X ||
            chunk_y >= (int)STAGE_SPATIAL_BUCKET_COUNT_Y ||
            summary_index >= STAGE_SPATIAL_BUCKET_COUNT) {
            return false;
        }
        if (renderer->chunk_summaries[summary_index].tile_count == UINT16_MAX) {
            return false;
        }

        renderer->chunk_summaries[summary_index].tile_count++;
        if (is_st00_animated_palette_bank(tile->palette_bank)) {
            renderer->chunk_summaries[summary_index].animated_palette = true;
        }
        if (tile->render_phase == STAGE_RENDER_PHASE_POST_PLAYER) {
            renderer->chunk_summaries[summary_index].has_post_player_tiles = true;
        }
        if (tile->semitransparent) {
            if (renderer->chunk_summaries[summary_index].
                    semitransparent_count == UINT16_MAX) {
                return false;
            }
            renderer->chunk_summaries[summary_index].semitransparent_count++;
        }
    }

    renderer->chunk_summaries_ready = true;
    for (uint32_t chunk_y = 0; chunk_y < STAGE_SPATIAL_BUCKET_COUNT_Y;
         chunk_y++) {
        for (uint32_t chunk_x = 0; chunk_x < STAGE_SPATIAL_BUCKET_COUNT_X;
             chunk_x++) {
            uint32_t summary_index = chunk_y * STAGE_SPATIAL_BUCKET_COUNT_X +
                                     chunk_x;
            if (renderer->chunk_summaries[summary_index].animated_palette) {
                debugf("stage chunk cache: fallback animated palette chunk=(%u,%u)\n",
                       (unsigned)chunk_x, (unsigned)chunk_y);
            }
            if (renderer->chunk_summaries[summary_index].has_post_player_tiles) {
                debugf("stage chunk cache: fallback post-player geometry chunk=(%u,%u)\n",
                       (unsigned)chunk_x, (unsigned)chunk_y);
            }
            if (renderer->chunk_summaries[summary_index].semitransparent_count != 0) {
                debugf("stage chunk cache: fallback semitransparent chunk=(%u,%u)\n",
                       (unsigned)chunk_x, (unsigned)chunk_y);
            }
        }
    }
    return true;
}

static const char *stage_chunk_state_name(stage_chunk_state_t state)
{
    switch (state) {
    case STAGE_CHUNK_COMPOSING:
        return "COMPOSING";
    case STAGE_CHUNK_READY:
        return "READY";
    default:
        return "EMPTY";
    }
}

static void stage_chunk_report_records(const stage_renderer_t *renderer,
                                       const char *label,
                                       uint32_t evictions,
                                       uint32_t recompositions);

static bool stage_chunk_intersects_viewport(
    const stage_renderer_t *renderer, const stage_chunk_record_t *record)
{
    if (!renderer || !record) {
        return false;
    }
    const int camera_right = renderer->config.world_x + renderer->config.width;
    const int camera_bottom = renderer->config.world_y + renderer->config.height;
    const int chunk_right = record->world_x + STAGE_CHUNK_CACHE_SIZE;
    const int chunk_bottom = record->world_y + STAGE_CHUNK_CACHE_SIZE;

    return record->world_x < camera_right &&
           chunk_right > renderer->config.world_x &&
           record->world_y < camera_bottom &&
           chunk_bottom > renderer->config.world_y;
}

static void stage_chunk_mark_used(stage_renderer_t *renderer,
                                  stage_chunk_record_t *record)
{
    if (!renderer || !record) {
        return;
    }
    record->last_used_frame = ++renderer->chunk_cache.use_serial;
}

static bool stage_chunk_normalize_origin(int world_x, int world_y,
                                         int16_t *normalized_x,
                                         int16_t *normalized_y)
{
    uint32_t aligned_x;
    uint32_t aligned_y;

    if (!normalized_x || !normalized_y || world_x < 0 || world_y < 0) {
        return false;
    }

    aligned_x = (uint32_t)world_x & ~(STAGE_CHUNK_CACHE_SIZE - 1u);
    aligned_y = (uint32_t)world_y & ~(STAGE_CHUNK_CACHE_SIZE - 1u);
    if (aligned_x > INT16_MAX || aligned_y > INT16_MAX) {
        return false;
    }

    *normalized_x = (int16_t)aligned_x;
    *normalized_y = (int16_t)aligned_y;
    return true;
}

static bool tile_in_chunk_record(const stage_chunk_record_t *record,
                                 const stage_tile_metadata_t *tile)
{
    return record && tile &&
           tile->world_x >= record->world_x &&
           tile->world_x < record->world_x + STAGE_CHUNK_CACHE_SIZE &&
           tile->world_y >= record->world_y &&
           tile->world_y < record->world_y + STAGE_CHUNK_CACHE_SIZE;
}

static stage_chunk_record_t *stage_chunk_find_record(
    stage_renderer_t *renderer, int16_t world_x, int16_t world_y)
{
    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        stage_chunk_record_t *record = &renderer->chunk_cache.records[index];
        if (record->state != STAGE_CHUNK_EMPTY &&
            record->world_x == world_x && record->world_y == world_y) {
            return record;
        }
    }
    return NULL;
}

static stage_chunk_record_t *stage_chunk_find_forward_record(
    stage_renderer_t *renderer, int16_t world_x, int16_t world_y)
{
    stage_chunk_record_t *result = NULL;

    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        stage_chunk_record_t *record = &renderer->chunk_cache.records[index];
        if (record->state == STAGE_CHUNK_EMPTY ||
            record->world_y != world_y || record->world_x < world_x) {
            continue;
        }
        if (!result || record->world_x < result->world_x) {
            result = record;
        }
    }
    return result;
}

static stage_chunk_record_t *stage_chunk_add_record(
    stage_renderer_t *renderer, int world_x, int world_y)
{
    int16_t normalized_x;
    int16_t normalized_y;
    stage_chunk_record_t *record;

    if (!stage_chunk_normalize_origin(world_x, world_y,
                                      &normalized_x, &normalized_y)) {
        return NULL;
    }
    if (stage_chunk_find_record(renderer, normalized_x, normalized_y) ||
        renderer->chunk_cache.count >= renderer->chunk_cache.max_resident) {
        return NULL;
    }

    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        record = &renderer->chunk_cache.records[index];
        if (record->state == STAGE_CHUNK_EMPTY) {
            memset(record, 0, sizeof(*record));
            record->world_x = normalized_x;
            record->world_y = normalized_y;
            record->state = STAGE_CHUNK_COMPOSING;
            renderer->chunk_cache.count++;
            return record;
        }
    }
    return NULL;
}

static void stage_chunk_drop_record(stage_renderer_t *renderer,
                                    stage_chunk_record_t *record)
{
    if (!record) {
        return;
    }
    if (record->surface.buffer) {
        stage_renderer_sync_wait(renderer, false);
        surface_free(&record->surface);
    }
    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        if (record != &renderer->chunk_cache.records[index]) {
            continue;
        }
        if (record->state != STAGE_CHUNK_EMPTY &&
            renderer->chunk_cache.count != 0) {
            renderer->chunk_cache.count--;
        }
        memset(record, 0, sizeof(*record));
        record->state = STAGE_CHUNK_EMPTY;
        return;
    }
}

static bool stage_chunk_validate_cacheable(stage_renderer_t *renderer,
                                           stage_chunk_record_t *record)
{
    uint32_t chunk_x;
    uint32_t chunk_y;
    uint32_t summary_index;
    stage_chunk_summary_t *summary;

    if (!renderer || !record || !renderer->chunk_summaries_ready ||
        record->world_x < 0 || record->world_y < 0) {
        return false;
    }
    chunk_x = (uint32_t)record->world_x / STAGE_CHUNK_CACHE_SIZE;
    chunk_y = (uint32_t)record->world_y / STAGE_CHUNK_CACHE_SIZE;
    if (chunk_x >= STAGE_SPATIAL_BUCKET_COUNT_X ||
        chunk_y >= STAGE_SPATIAL_BUCKET_COUNT_Y) {
        return false;
    }
    summary_index = chunk_y * STAGE_SPATIAL_BUCKET_COUNT_X + chunk_x;
    summary = &renderer->chunk_summaries[summary_index];
    record->tile_count = summary->tile_count;
    record->semitransparent_count = summary->semitransparent_count;
    if (summary->animated_palette || summary->has_post_player_tiles ||
        summary->semitransparent_count != 0) {
        return false;
    }
    /* Framebuffer-dependent PS1 additive blending cannot be baked into an
     * RGBA16 surface.  Keep these chunks in the indexed fallback path. */
    return record->tile_count != 0;
}

static bool stage_chunk_begin_compose(stage_renderer_t *renderer,
                                      stage_chunk_record_t *record,
                                      bool reuse_surface);
#if STAGE_CHUNK_COMPOSITION_ENABLED
static bool stage_chunk_compose_step(stage_renderer_t *renderer,
                                     stage_chunk_record_t *record);
#endif

static stage_chunk_record_t *stage_chunk_find_victim(
    stage_renderer_t *renderer)
{
    stage_chunk_record_t *victim = NULL;

    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        stage_chunk_record_t *record = &renderer->chunk_cache.records[index];
        if (record->state != STAGE_CHUNK_READY ||
            stage_chunk_intersects_viewport(renderer, record)) {
            continue;
        }
        if (!victim || record->last_used_frame < victim->last_used_frame) {
            victim = record;
        }
    }
    return victim;
}

static stage_chunk_record_t *stage_chunk_find_composing(
    stage_renderer_t *renderer)
{
    if (!renderer || !renderer->chunk_cache.records) {
        return NULL;
    }
    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        stage_chunk_record_t *record = &renderer->chunk_cache.records[index];
        if (record->state == STAGE_CHUNK_COMPOSING) {
            return record;
        }
    }
    return NULL;
}

static stage_chunk_record_t *stage_chunk_reserve_record(
    stage_renderer_t *renderer, int world_x, int world_y,
    bool *reuse_surface)
{
    int16_t normalized_x;
    int16_t normalized_y;
    stage_chunk_record_t *record;
    stage_chunk_record_t *victim;

    if (reuse_surface) {
        *reuse_surface = false;
    }
    if (!stage_chunk_normalize_origin(world_x, world_y,
                                      &normalized_x, &normalized_y)) {
        return NULL;
    }

    record = stage_chunk_add_record(renderer, normalized_x, normalized_y);
    if (record) {
        return record;
    }

    victim = stage_chunk_find_victim(renderer);
    if (!victim) {
        return NULL;
    }
    if (!victim->surface.buffer) {
        return NULL;
    }

    /* The victim is not visible, so after the fence its surface can be
     * retargeted in place.  This avoids a third RGBA16 surface allocation and
     * leaves the victim intact if no replacement can be admitted. */
    stage_renderer_sync_wait(renderer, false);
    {
        surface_t surface = victim->surface;
        memset(victim, 0, sizeof(*victim));
        victim->surface = surface;
        victim->world_x = normalized_x;
        victim->world_y = normalized_y;
        victim->state = STAGE_CHUNK_COMPOSING;
    }
#if STAGE_RUNTIME_DIAGNOSTICS
    renderer->stats_chunk_evictions++;
#endif
    if (reuse_surface) {
        *reuse_surface = true;
    }
    return victim;
}

static uint16_t stage_chunk_visible_ready_count(
    const stage_renderer_t *renderer)
{
    uint16_t visible_count = 0;

    if (!renderer || !renderer->chunk_cache.records) {
        return 0;
    }
    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        const stage_chunk_record_t *record =
            &renderer->chunk_cache.records[index];
        if (record->state == STAGE_CHUNK_READY &&
            stage_chunk_intersects_viewport(renderer, record)) {
            visible_count++;
        }
    }
    return visible_count;
}

static void stage_chunk_update_working_set(stage_renderer_t *renderer)
{
    int16_t candidate_x[2];
    int16_t candidate_y;
#if STAGE_RUNTIME_DIAGNOSTICS
    uint32_t selection_start = TICKS_READ();
#endif

    if (!renderer || !renderer->chunk_cache.records ||
        !renderer->chunk_summaries_ready ||
        renderer->config.world_x < 0 || renderer->config.world_y < 0) {
        return;
    }

    /* Stage 2 permits only one active composition.  Continue it before
     * admitting another candidate so every frame has a bounded composition
     * workload and the incomplete surface remains owned by one record. */
    stage_chunk_record_t *composing = stage_chunk_find_composing(renderer);
    if (composing) {
#if STAGE_RUNTIME_DIAGNOSTICS
        renderer->frame_diag.working_set_us = TICKS_TO_US(
            TICKS_DISTANCE(selection_start, TICKS_READ()));
#endif
#if STAGE_CHUNK_COMPOSITION_ENABLED
        if (!stage_chunk_compose_step(renderer, composing)) {
            stage_chunk_drop_record(renderer, composing);
        }
#else
        /* Diagnostic experiment: keep the admitted record COMPOSING so it is
         * never exposed as a partially rendered READY surface. */
        (void)composing;
#endif
        return;
    }

    candidate_x[0] = (int16_t)((uint16_t)renderer->config.world_x &
                               ~(STAGE_CHUNK_CACHE_SIZE - 1u));
    candidate_x[1] = (int16_t)(candidate_x[0] + STAGE_CHUNK_CACHE_SIZE);
    candidate_y = (int16_t)((uint16_t)renderer->config.world_y &
                            ~(STAGE_CHUNK_CACHE_SIZE - 1u));

    for (uint32_t candidate = 0; candidate < 2; candidate++) {
        int candidate_world_x = candidate_x[candidate];
        stage_chunk_record_t probe = {
            .world_x = candidate_x[candidate],
            .world_y = candidate_y,
        };
        stage_chunk_record_t *record;

        if (candidate == 1) {
            /* Reuse a previously found forward chunk before scanning past the
             * semitransparent run again on every frame. */
            record = stage_chunk_find_forward_record(
                renderer, candidate_x[candidate], candidate_y);
            if (record) {
                if (record->state == STAGE_CHUNK_READY &&
                    stage_chunk_intersects_viewport(renderer, record)) {
                    stage_chunk_mark_used(renderer, record);
                }
                continue;
            }

            /* Search only after the immediate forward candidate was not
             * already resident, and stop at the horizontal layout boundary. */
            for (; candidate_world_x <
                   (int)STAGE_SPATIAL_BUCKET_COUNT_X *
                       STAGE_CHUNK_CACHE_SIZE;
                 candidate_world_x += STAGE_CHUNK_CACHE_SIZE) {
                probe.world_x = (int16_t)candidate_world_x;
#if STAGE_RUNTIME_DIAGNOSTICS
                renderer->frame_diag.forward_summary_checks++;
#endif
                if (stage_chunk_validate_cacheable(renderer, &probe)) {
                    break;
                }
#if STAGE_RUNTIME_DIAGNOSTICS
                if (probe.tile_count == 0) {
                    renderer->frame_diag.empty_chunk_rejections++;
                }
#endif
            }
            if (candidate_world_x >=
                    (int)STAGE_SPATIAL_BUCKET_COUNT_X *
                        STAGE_CHUNK_CACHE_SIZE) {
                continue;
            }
        }

        record = stage_chunk_find_record(
            renderer, (int16_t)candidate_world_x, candidate_y);

        if (record) {
            if (record->state == STAGE_CHUNK_READY &&
                stage_chunk_intersects_viewport(renderer, record)) {
                stage_chunk_mark_used(renderer, record);
            }
            continue;
        }

        probe.world_x = (int16_t)candidate_world_x;
        if (!stage_chunk_validate_cacheable(renderer, &probe)) {
#if STAGE_RUNTIME_DIAGNOSTICS
            if (probe.tile_count == 0) {
                renderer->frame_diag.empty_chunk_rejections++;
            }
#endif
            continue;
        }

        bool reuse_surface = false;
        record = stage_chunk_reserve_record(
            renderer, candidate_world_x, candidate_y, &reuse_surface);
        if (!record) {
#if STAGE_RUNTIME_DIAGNOSTICS
            renderer->frame_diag.cache_admission_failures++;
#endif
            continue;
        }
        record->tile_count = probe.tile_count;
        record->semitransparent_count = probe.semitransparent_count;
#if STAGE_RUNTIME_DIAGNOSTICS
        if (record->semitransparent_count != 0) {
            renderer->frame_diag.mixed_chunk_admissions++;
        }
#endif
#if STAGE_RUNTIME_DIAGNOSTICS
        renderer->frame_diag.working_set_us = TICKS_TO_US(
            TICKS_DISTANCE(selection_start, TICKS_READ()));
#endif
#if STAGE_CHUNK_COMPOSITION_ENABLED
        if (!stage_chunk_begin_compose(renderer, record, reuse_surface) ||
            !stage_chunk_compose_step(renderer, record)) {
            stage_chunk_drop_record(renderer, record);
            return;
        }
        if (record->state == STAGE_CHUNK_READY) {
            stage_chunk_mark_used(renderer, record);
        }
#else
        if (!stage_chunk_begin_compose(renderer, record, reuse_surface)) {
            stage_chunk_drop_record(renderer, record);
        }
#endif
        return;
    }
#if STAGE_RUNTIME_DIAGNOSTICS
    renderer->frame_diag.working_set_us = TICKS_TO_US(
        TICKS_DISTANCE(selection_start, TICKS_READ()));
#endif
}

static bool tile_in_ready_chunk(const stage_renderer_t *renderer,
                                const stage_tile_metadata_t *tile)
{
    for (uint16_t index = 0; index < renderer->chunk_cache.capacity; index++) {
        const stage_chunk_record_t *record = &renderer->chunk_cache.records[index];
        if (record->state == STAGE_CHUNK_READY &&
            tile_in_chunk_record(record, tile)) {
            return true;
        }
    }
    return false;
}

static void draw_stage_chunk_record(stage_renderer_t *renderer,
                                    stage_chunk_record_t *record,
                                    stage_draw_stats_t *stats)
{
    const int camera_x = renderer->config.world_x;
    const int camera_y = renderer->config.world_y;
    const int viewport_right = camera_x + renderer->config.width;
    const int viewport_bottom = camera_y + renderer->config.height;
    const int chunk_right = record->world_x + STAGE_CHUNK_CACHE_SIZE;
    const int chunk_bottom = record->world_y + STAGE_CHUNK_CACHE_SIZE;
    const int world_x0 = camera_x > record->world_x ? camera_x : record->world_x;
    const int world_y0 = camera_y > record->world_y ? camera_y : record->world_y;
    const int world_x1 = viewport_right < chunk_right
        ? viewport_right : chunk_right;
    const int world_y1 = viewport_bottom < chunk_bottom
        ? viewport_bottom : chunk_bottom;
    const bool indexed_visibility = prepare_visible_candidates(renderer);
    const uint32_t iteration_count = indexed_visibility
        ? renderer->visible_candidate_count : renderer->cached_tile_count;

    if (world_x0 >= world_x1 || world_y0 >= world_y1) {
        return;
    }
    stage_chunk_mark_used(renderer, record);

    /* Count logical tiles using the same viewport test as the reference
     * renderer.  The cached surface is drawn in strips, so strip commands
     * must not be used as a substitute for visible tile counts. */
#if STAGE_RUNTIME_DIAGNOSTICS
    uint32_t metadata_scan_start = TICKS_READ();
#endif
    for (uint32_t iteration = 0; iteration < iteration_count; iteration++) {
        uint32_t index = indexed_visibility
            ? renderer->visible_candidates[iteration] : iteration;
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        int screen_x;
        int screen_y;

        if (!tile_in_chunk_record(record, tile)) {
            continue;
        }
        if (!tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
            continue;
        }

        stats->visible_tiles++;
        if (tile->semitransparent) {
            stats->semitransparent_tiles++;
        }
    }
#if STAGE_RUNTIME_DIAGNOSTICS
    stats->metadata_scan_us = TICKS_TO_US(
        TICKS_DISTANCE(metadata_scan_start, TICKS_READ()));
#endif

    /* 64x32 RGBA16 is exactly 4 KiB, so every upload fits in TMEM. */
    for (int source_y = world_y0 - record->world_y;
         source_y < world_y1 - record->world_y;
         source_y += 32) {
        int source_y1 = source_y + 32;
        if (source_y1 > world_y1 - record->world_y) {
            source_y1 = world_y1 - record->world_y;
        }

        for (int source_x = world_x0 - record->world_x;
             source_x < world_x1 - record->world_x;
             source_x += 64) {
            int source_x1 = source_x + 64;
            if (source_x1 > world_x1 - record->world_x) {
                source_x1 = world_x1 - record->world_x;
            }

            rdpq_tex_upload_sub(TILE0, &record->surface, NULL,
                                source_x, source_y, source_x1, source_y1);
            rdpq_texture_rectangle(
                TILE0,
                record->world_x + source_x - camera_x,
                record->world_y + source_y - camera_y,
                record->world_x + source_x1 - camera_x,
                record->world_y + source_y1 - camera_y,
                source_x, source_y);
            stats->texture_uploads++;
            stats->draw_commands++;
        }
    }
}
#endif

static uint32_t draw_stage_tiles(stage_renderer_t *renderer,
                                 stage_render_phase_t phase,
                                 int origin_x,
                                 int origin_y,
                                 bool viewport_clip,
                                 const stage_chunk_record_t *chunk_only_record,
                                 bool skip_ready_chunks,
                                 stage_tlut_cache_t *palette_cache,
                                 stage_draw_stats_t *stats,
                                 uint32_t *metadata_cursor,
                                 uint32_t tile_budget,
                                 uint32_t *metadata_inspected,
                                 const stage_tile_metadata_t *metadata_list,
                                 uint32_t metadata_count)
{
    const stage_asset_t *asset = renderer->asset;
    int last_palette_bank = -1;
    /* TILE0/TMEM state is not preserved across draws or other renderers. */
    uint32_t resident_page = 0;
    uint32_t resident_u = 0;
    uint32_t resident_v = 0;
    bool resident_source_valid = false;
    stage_ci4_descriptor_t resident_descriptor = { 0 };
    bool resident_descriptor_valid = false;
    bool additive_blender_enabled = false;
    const bool dynamic_metadata = metadata_list != NULL;
    const bool indexed_visibility = !dynamic_metadata &&
        viewport_clip && !chunk_only_record
        ? prepare_visible_candidates(renderer) : false;
    const uint32_t iteration_count = dynamic_metadata ? metadata_count :
        indexed_visibility ? renderer->visible_candidate_count :
        renderer->cached_tile_count;
    uint32_t tiles_drawn = 0;
#if STAGE_RUNTIME_DIAGNOSTICS
    uint32_t inspected = 0;
#endif
#if STAGE_RUNTIME_DIAGNOSTICS
    uint32_t pass_start = TICKS_READ();
#endif

    for (uint32_t iteration = metadata_cursor ? *metadata_cursor : 0;
         iteration < iteration_count; iteration++) {
#if STAGE_RUNTIME_DIAGNOSTICS
        inspected++;
#endif
        uint32_t index = indexed_visibility
            ? renderer->visible_candidates[iteration] : iteration;
        const stage_tile_metadata_t *tile = dynamic_metadata
            ? &metadata_list[iteration] : &renderer->cached_tiles[index];
        int screen_x;
        int screen_y;

        /* A bounded composition pass owns the metadata cursor.  Advance it
         * for every inspected entry, but leave the current entry pending when
         * the tile budget is exhausted before issuing its draw commands. */
        if (metadata_cursor) {
            *metadata_cursor = iteration + 1u;
        }

        if (tile->render_phase != phase) {
            continue;
        }
        /* The overlay is the authoritative replacement for both existing
         * static tiles and newly populated empty cells.  Static metadata is
         * retained for spatial indexing, but its old draw is suppressed. */
        if (!dynamic_metadata && renderer->dynamic_effects_active &&
            stage_asset_world_tile_is_overridden(
                asset, tile->layer, (uint32_t)tile->world_x / 16u,
                (uint32_t)tile->world_y / 16u)) {
            stage_core_override_diagnostic_note_static_exclusion(
                index, tile->world_x, tile->world_y, tile->descriptor_index,
                tile->page, tile->palette_bank, tile->ordering_lane);
            continue;
        }

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
        if (chunk_only_record &&
            !tile_in_chunk_record(chunk_only_record, tile)) {
            continue;
        }
        if (skip_ready_chunks && tile_in_ready_chunk(renderer, tile)) {
            continue;
        }
#else
        (void)chunk_only_record;
        (void)skip_ready_chunks;
#endif

        if (!tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
            if (!viewport_clip) {
                screen_x = (int)tile->world_x - origin_x;
                screen_y = (int)tile->world_y - origin_y;
            } else {
                continue;
            }
        }
        if (viewport_clip && indexed_visibility == false &&
            (screen_x + 16 <= 0 || screen_y + 16 <= 0 ||
             screen_x >= renderer->config.width ||
             screen_y >= renderer->config.height)) {
            continue;
        }

        stats->visible_tiles++;
        if (tile->semitransparent) {
            stats->semitransparent_tiles++;
        }

        uint32_t page = tile->page;
        int palette_bank = tile->palette_bank;
        uint32_t u = tile->u;
        uint32_t v = tile->v;
        const uint8_t *page_data = stage_asset_texture_page(asset, page);
        surface_t page_surface;

        if (!page_data || palette_bank < 0 ||
            palette_bank >= (int)asset->palette_bank_count) {
            debugf("stage renderer: cached draw rejected page=%u palette=%d\n",
                   (unsigned)page, palette_bank);
            continue;
        }

        if (metadata_cursor && tiles_drawn >= tile_budget) {
            *metadata_cursor = iteration;
            break;
        }

        int palette_slot = 0;
        bool diagnostic_palette_upload = false;
        bool diagnostic_texture_upload = false;
        bool diagnostic_palette_rebind = false;
        bool diagnostic_forced_palette_slot_zero = false;
        const bool needs_texture_upload = !resident_source_valid ||
            resident_page != page || resident_u != u || resident_v != v;
        if (palette_cache
#if STAGE_CORE_OVERRIDE_TLUT_ISOLATION_DIAGNOSTIC
            && !(dynamic_metadata && needs_texture_upload)
#endif
        ) {
            uint32_t palette_uploads_before = stats->palette_uploads;
            palette_slot = stage_tlut_cache_find_slot(
                palette_cache, (uint8_t)palette_bank, renderer, stats, true);
            diagnostic_palette_upload = stats->palette_uploads !=
                                        palette_uploads_before;
#if STAGE_CORE_OVERRIDE_TLUT_ISOLATION_DIAGNOSTIC
        } else if (dynamic_metadata && needs_texture_upload) {
            if (palette_cache) {
                palette_slot = stage_tlut_cache_force_dynamic_slot_zero(
                    palette_cache, (uint8_t)palette_bank, renderer, stats);
            } else {
                rdpq_tex_upload_tlut((uint16_t *)
                    stage_renderer_active_palette_source(
                        renderer, (uint8_t)palette_bank), 0, 16);
                stats->palette_uploads++;
            }
            palette_slot = 0;
            diagnostic_palette_upload = true;
            diagnostic_forced_palette_slot_zero = true;
        } else if (palette_bank != last_palette_bank) {
#else
        } else if (palette_bank != last_palette_bank) {
#endif
            rdpq_tex_upload_tlut((uint16_t *)stage_renderer_active_palette_source(
                                     renderer, (uint8_t)palette_bank),
                                 0, 16);
            last_palette_bank = palette_bank;
            stats->palette_uploads++;
            diagnostic_palette_upload = true;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
            stats->palette_fallback_uploads++;
#endif
        }

        /* STG0 already stores CI4 with the first pixel in the high nibble. */
        page_surface = surface_make((void *)page_data, FMT_CI4,
                                    STG0_TEXTURE_PAGE_WIDTH,
                                    STG0_TEXTURE_PAGE_HEIGHT,
                                    STG0_TEXTURE_PAGE_WIDTH / 2);
        /* TLUT uploads affect the palette region, not the resident CI4 tile. */
        if (needs_texture_upload) {
            stage_ci4_descriptor_t upload_descriptor;
            if (!stage_ci4_descriptor_build(&upload_descriptor, 0, 0,
                                            (uint16_t)u, (uint16_t)v,
                                            16, 16)) {
                continue;
            }
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_BEFORE,
                index, (uint8_t)page, (uint8_t)palette_bank,
                (uint8_t)u, (uint8_t)v, 16, 16);
#endif
            rdpq_tex_upload_sub(TILE0, &page_surface, &(rdpq_texparms_t){
                .palette = palette_slot,
            }, (int)u, (int)v, (int)u + 16, (int)v + 16);
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_AFTER,
                index, (uint8_t)page, (uint8_t)palette_bank,
                (uint8_t)u, (uint8_t)v, 16, 16);
#endif
            resident_page = page;
            resident_u = u;
            resident_v = v;
            resident_source_valid = true;
            resident_descriptor = upload_descriptor;
            resident_descriptor_valid = true;
            stats->texture_uploads++;
            diagnostic_texture_upload = true;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
            stats->texture_source_changes++;
#endif
            if (palette_cache) {
                palette_cache->tile0_palette = (uint8_t)palette_slot;
                palette_cache->tile0_valid = true;
            }
        } else {
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
            stats->texture_residency_hits++;
#endif
            if (palette_cache &&
                (!palette_cache->tile0_valid ||
                 palette_cache->tile0_palette != (uint8_t)palette_slot)) {
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
                stage_integrity_check(
                    renderer, STAGE_RENDERER_INTEGRITY_CHECK_REBIND_BEFORE,
                    index, (uint8_t)page, (uint8_t)palette_bank,
                    (uint8_t)u, (uint8_t)v, 16, 16);
#endif
                if (resident_descriptor_valid) {
#if STAGE_RENDERER_DETAILED_PROFILING
                    uint32_t palette_submission_start = TICKS_READ();
#endif
                    stage_rebind_ci4_palette(&resident_descriptor,
                                             (uint8_t)palette_slot);
                    diagnostic_palette_rebind = true;
#if STAGE_RENDERER_DETAILED_PROFILING
                    stats->palette_submission_us += TICKS_DISTANCE(
                        palette_submission_start, TICKS_READ());
#endif
                }
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
                stage_integrity_check(
                    renderer, STAGE_RENDERER_INTEGRITY_CHECK_REBIND_AFTER,
                    index, (uint8_t)page, (uint8_t)palette_bank,
                    (uint8_t)u, (uint8_t)v, 16, 16);
#endif
                palette_cache->tile0_palette = (uint8_t)palette_slot;
                palette_cache->tile0_valid = true;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
                stats->palette_rebindings++;
#endif
            }
        }
        if (tile->semitransparent != additive_blender_enabled) {
            stage_set_indexed_blend_state(
                renderer,
                tile->semitransparent,
                stage_glass_half_strength_for_asset(renderer),
                stage_glass_standard_alpha_for_tile(renderer, tile));
            additive_blender_enabled = tile->semitransparent;
        }
        stage_core_override_diagnostic_note_dynamic_draw(
            index, tile->world_x, tile->world_y, tile->descriptor_index,
            (uint8_t)page, (uint8_t)palette_bank, (uint8_t)u, (uint8_t)v,
            (uint8_t)palette_slot, diagnostic_palette_upload,
            diagnostic_texture_upload, diagnostic_palette_rebind,
            diagnostic_forced_palette_slot_zero,
            resident_descriptor.tmem_addr, resident_descriptor.tmem_pitch,
            resident_descriptor.s0, resident_descriptor.t0,
            resident_descriptor.s1, resident_descriptor.t1,
            tile->semitransparent, tile->ordering_lane, (uint8_t)phase,
            screen_x, screen_y, tile->sequence);
        rdpq_texture_rectangle(TILE0, screen_x, screen_y,
                               screen_x + 16, screen_y + 16,
                               (int)u, (int)v);
        stats->draw_commands++;
        tiles_drawn++;
    }
    if (additive_blender_enabled) {
        stage_set_indexed_blend_state(renderer, false, false, false);
    }
#if STAGE_RUNTIME_DIAGNOSTICS
    stats->pass_us = TICKS_TO_US(TICKS_DISTANCE(pass_start, TICKS_READ()));
#endif
#if STAGE_RUNTIME_DIAGNOSTICS
    if (metadata_inspected) {
        *metadata_inspected = inspected;
    }
#else
    (void)metadata_inspected;
#endif
    return tiles_drawn;
}

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
static bool stage_chunk_cache_init(stage_renderer_t *renderer)
{
    stage_chunk_cache_t *cache = &renderer->chunk_cache;
    cache->capacity = STAGE_CHUNK_CACHE_MAX_RESIDENT;
    cache->max_resident = STAGE_CHUNK_CACHE_MAX_RESIDENT;
    cache->records = calloc(cache->capacity, sizeof(*cache->records));
    if (!cache->records) {
        cache->capacity = 0;
        cache->max_resident = 0;
        return false;
    }
    return true;
}

static void stage_chunk_report_records(const stage_renderer_t *renderer,
                                       const char *label,
                                       uint32_t evictions,
                                       uint32_t recompositions)
{
    const stage_chunk_cache_t *cache = &renderer->chunk_cache;
    const stage_chunk_record_t *slot0 = NULL;
    const stage_chunk_record_t *slot1 = NULL;

    if (cache->records && cache->capacity > 0) {
        slot0 = &cache->records[0];
    }
    if (cache->records && cache->capacity > 1) {
        slot1 = &cache->records[1];
    }
    debugf("%s: resident=%u evictions=%u recompositions=%u "
           "slot0=(%d,%d,%s,tiles=%u,semi=%u,steps=%u,cursor=%u) "
           "slot1=(%d,%d,%s,tiles=%u,semi=%u,steps=%u,cursor=%u)\n",
           label ? label : "stage chunks",
           (unsigned)cache->count,
           (unsigned)evictions,
           (unsigned)recompositions,
           slot0 ? (int)slot0->world_x : 0,
           slot0 ? (int)slot0->world_y : 0,
           slot0 ? stage_chunk_state_name(slot0->state) : "EMPTY",
           slot0 ? (unsigned)slot0->tile_count : 0u,
           slot0 ? (unsigned)slot0->semitransparent_count : 0u,
           slot0 ? (unsigned)slot0->compose_step_count : 0u,
           slot0 ? (unsigned)slot0->compose_metadata_index : 0u,
           slot1 ? (int)slot1->world_x : 0,
           slot1 ? (int)slot1->world_y : 0,
           slot1 ? stage_chunk_state_name(slot1->state) : "EMPTY",
           slot1 ? (unsigned)slot1->tile_count : 0u,
           slot1 ? (unsigned)slot1->semitransparent_count : 0u,
           slot1 ? (unsigned)slot1->compose_step_count : 0u,
           slot1 ? (unsigned)slot1->compose_metadata_index : 0u);
}

static void stage_chunk_cache_shutdown(stage_renderer_t *renderer)
{
    stage_chunk_cache_t *cache = &renderer->chunk_cache;

    if (!cache->records) {
        return;
    }
    for (uint16_t index = 0; index < cache->capacity; index++) {
        if (cache->records[index].surface.buffer) {
            surface_free(&cache->records[index].surface);
        }
    }
    free(cache->records);
    memset(cache, 0, sizeof(*cache));
}

static bool stage_chunk_begin_compose(stage_renderer_t *renderer,
                                      stage_chunk_record_t *record,
                                      bool reuse_surface)
{
    if (!renderer || !record || record->state != STAGE_CHUNK_COMPOSING) {
        return false;
    }

    record->compose_metadata_index = 0;
    record->compose_tiles_in_step = 0;
    record->compose_step_count = 0;
    record->compose_clear_issued = false;
    record->compose_rdp_pending = false;
    record->palette_uploads = 0;
    record->texture_uploads = 0;
    record->compose_us = 0;
    record->state = STAGE_CHUNK_COMPOSING;
    if (reuse_surface) {
        if (!record->surface.buffer) {
            return false;
        }
    } else {
        record->surface = surface_alloc(FMT_RGBA16,
                                        STAGE_CHUNK_CACHE_SIZE,
                                        STAGE_CHUNK_CACHE_SIZE);
        if (!record->surface.buffer) {
            return false;
        }
    }
    return true;
}

#if STAGE_CHUNK_COMPOSITION_ENABLED
static bool stage_chunk_compose_step(stage_renderer_t *renderer,
                                     stage_chunk_record_t *record)
{
    stage_draw_stats_t compose_stats = { 0 };
    uint32_t compose_start;
    uint32_t enqueue_end;
#if STAGE_RUNTIME_DIAGNOSTICS
    uint32_t metadata_inspected = 0;
#endif
    uint32_t tiles_drawn;
    bool complete;

    if (!renderer || !record || record->state != STAGE_CHUNK_COMPOSING ||
        !record->surface.buffer) {
        return false;
    }

    compose_start = TICKS_READ();
    /* Each work unit gets its own attachment.  The attachment stack restores
     * the main framebuffer when this function returns to the caller. */
    rdpq_attach(&record->surface, NULL);
    if (!record->compose_clear_issued) {
        /* Clear transparent exactly once: empty pixels must not cover the
         * framebuffer when the completed surface is sampled later. */
        rdpq_set_mode_fill(RGBA32(0, 0, 0, 0));
        rdpq_fill_rectangle(0, 0, STAGE_CHUNK_CACHE_SIZE,
                            STAGE_CHUNK_CACHE_SIZE);
        record->compose_clear_issued = true;
    }
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    tiles_drawn = draw_stage_tiles(
        renderer, STAGE_RENDER_PHASE_PRE_PLAYER,
        record->world_x, record->world_y,
        false, record, false, NULL, &compose_stats,
        &record->compose_metadata_index,
        STAGE_CHUNK_COMPOSE_TILE_BUDGET,
#if STAGE_RUNTIME_DIAGNOSTICS
        &metadata_inspected, NULL, 0);
#else
        NULL, NULL, 0);
#endif
    record->compose_tiles_in_step = (uint16_t)tiles_drawn;
    record->compose_step_count++;
    record->palette_uploads = (uint16_t)(record->palette_uploads +
                                         compose_stats.palette_uploads);
    record->texture_uploads = (uint16_t)(record->texture_uploads +
                                         compose_stats.texture_uploads);
    complete = record->compose_metadata_index >= renderer->cached_tile_count;
    if (!complete) {
        /* Keep the surface owned by this COMPOSING record.  It may not be
         * reused, freed, or sampled until a later synchronization point. */
        rdpq_detach();
        enqueue_end = TICKS_READ();
        record->compose_us +=
            TICKS_TO_US(TICKS_DISTANCE(compose_start, enqueue_end));
        record->compose_rdp_pending = true;
#if STAGE_RUNTIME_DIAGNOSTICS
        renderer->stats_chunk_compose_steps++;
        renderer->stats_chunk_compose_tiles += tiles_drawn;
        renderer->frame_diag.composition_occurred = true;
        renderer->frame_diag.compose_active = true;
        renderer->frame_diag.compose_chunk_valid = true;
        renderer->frame_diag.compose_chunk_x = record->world_x;
        renderer->frame_diag.compose_chunk_y = record->world_y;
        renderer->frame_diag.compose_cursor =
            record->compose_metadata_index;
        renderer->frame_diag.compose_enqueue_us +=
            TICKS_TO_US(TICKS_DISTANCE(compose_start, enqueue_end));
        renderer->frame_diag.compose_metadata_inspected +=
            metadata_inspected;
        renderer->frame_diag.compose_tiles += tiles_drawn;
        renderer->frame_diag.compose_steps++;
#endif
        return true;
    }

    /* The chunk is RDP output and must be complete before it becomes a
     * texture.  This is the only normal composition wait. */
    enqueue_end = TICKS_READ();
    uint32_t sync_start = enqueue_end;
    stage_renderer_sync_wait(renderer, true);
    uint32_t sync_end = TICKS_READ();
    record->compose_rdp_pending = false;
    uint32_t cache_start = sync_end;
    data_cache_hit_writeback_invalidate(
        record->surface.buffer,
        (unsigned long)record->surface.stride * record->surface.height);
    uint32_t cache_end = TICKS_READ();
    record->compose_us +=
        TICKS_TO_US(TICKS_DISTANCE(compose_start, enqueue_end));
    record->compose_us +=
        TICKS_TO_US(TICKS_DISTANCE(sync_start, cache_end));

    record->state = STAGE_CHUNK_READY;
#if STAGE_RUNTIME_DIAGNOSTICS
    renderer->stats_chunk_compose_steps++;
    renderer->stats_chunk_compose_tiles += tiles_drawn;
    renderer->frame_diag.composition_occurred = true;
    renderer->frame_diag.compose_chunk_valid = true;
    renderer->frame_diag.compose_chunk_x = record->world_x;
    renderer->frame_diag.compose_chunk_y = record->world_y;
    renderer->frame_diag.compose_cursor = record->compose_metadata_index;
    renderer->frame_diag.compose_enqueue_us +=
        TICKS_TO_US(TICKS_DISTANCE(compose_start, enqueue_end));
    renderer->frame_diag.compose_metadata_inspected += metadata_inspected;
    renderer->frame_diag.compose_tiles += tiles_drawn;
    renderer->frame_diag.compose_sync_us +=
        TICKS_TO_US(TICKS_DISTANCE(sync_start, sync_end));
    renderer->frame_diag.compose_cache_us +=
        TICKS_TO_US(TICKS_DISTANCE(cache_start, cache_end));
    renderer->frame_diag.final_sync_occurred = true;
    renderer->frame_diag.chunk_completed = true;
    renderer->frame_diag.compose_steps++;
    renderer->diag_chunk_compose_count++;
    renderer->stats_chunk_recompositions++;
    renderer->stats_chunk_compose_final_syncs++;
    renderer->stats_chunk_completions++;
#endif
    return true;
}
#endif

#endif

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0 && \
    STAGE_RUNTIME_DIAGNOSTICS
typedef enum {
    STAGE_DIAG_REGION_INITIAL,
    STAGE_DIAG_REGION_SCROLLING,
    STAGE_DIAG_REGION_X1536,
} stage_diag_region_t;

static stage_diag_region_t stage_diag_region_for_x(int world_x)
{
    if (world_x <= 64) {
        return STAGE_DIAG_REGION_INITIAL;
    }
    if (world_x >= 1472 && world_x <= 1600) {
        return STAGE_DIAG_REGION_X1536;
    }
    return STAGE_DIAG_REGION_SCROLLING;
}

static const char *stage_diag_region_name(stage_diag_region_t region)
{
    switch (region) {
    case STAGE_DIAG_REGION_INITIAL:
        return "initial";
    case STAGE_DIAG_REGION_X1536:
        return "x1536";
    default:
        return "scrolling";
    }
}

static void stage_diag_reset_accumulators(stage_renderer_t *renderer)
{
    renderer->stats_frame_count = 0;
    renderer->stats_frame_us = 0;
    renderer->stats_frame_duration_us = 0;
    renderer->stats_cached_scan_us = 0;
    renderer->stats_reference_pass_us = 0;
    renderer->stats_palette_cache_hits = 0;
    renderer->stats_palette_cache_misses = 0;
    renderer->stats_palette_tlut_uploads = 0;
    renderer->stats_palette_rebindings = 0;
    renderer->stats_palette_fallbacks = 0;
    renderer->stats_palette_fallback_reason = STAGE_TLUT_FALLBACK_NONE;
    renderer->stats_visible_candidate_count = 0;
    renderer->stats_bucket_query_count = 0;
    renderer->stats_cached_visible_tiles = 0;
    renderer->stats_reference_visible_tiles = 0;
    renderer->stats_indexed_frames = 0;
    renderer->stats_full_scan_frames = 0;
    renderer->stats_chunk_evictions = 0;
    renderer->stats_chunk_recompositions = 0;
    renderer->stats_chunk_compose_steps = 0;
    renderer->stats_chunk_compose_tiles = 0;
    renderer->stats_chunk_compose_final_syncs = 0;
    renderer->stats_chunk_completions = 0;
    renderer->stats_working_set_us = 0;
    renderer->stats_compose_enqueue_us = 0;
    renderer->stats_compose_metadata_inspected = 0;
    renderer->stats_compose_tiles = 0;
    renderer->stats_compose_sync_us = 0;
    renderer->stats_compose_cache_us = 0;
    renderer->stats_fallback_us = 0;
    renderer->stats_cached_draw_us = 0;
    renderer->stats_forward_summary_checks = 0;
    renderer->stats_cache_admission_failures = 0;
    renderer->stats_mixed_chunk_admissions = 0;
    renderer->stats_empty_chunk_rejections = 0;
    renderer->stats_frames_with_composition = 0;
    renderer->stats_frames_with_final_sync = 0;
    renderer->stats_frames_with_completion = 0;
    renderer->stats_max_frame_duration_us = 0;
    renderer->stats_max_draw_us = 0;
    renderer->stats_max_working_set_us = 0;
    renderer->stats_max_compose_us = 0;
    renderer->stats_max_fallback_us = 0;
    renderer->stats_max_cached_draw_us = 0;
    renderer->stats_slow_frames = 0;
    renderer->slow_frame_report_cooldown = 0;
    renderer->stats_cached_uploads = 0;
    renderer->stats_cached_draws = 0;
    renderer->stats_reference_uploads = 0;
    renderer->stats_reference_palette_uploads = 0;
    renderer->stats_reference_draws = 0;
}

static void stage_diag_report(stage_renderer_t *renderer, bool complete)
{
    uint32_t frames = renderer->stats_frame_count;
    const char *visibility_path;

    if (frames == 0) {
        return;
    }

    visibility_path = renderer->stats_indexed_frames == frames
        ? "indexed"
        : renderer->stats_full_scan_frames == frames
            ? "full_scan" : "mixed";

    debugf("stage runtime stats: region=%s complete=%u frames=%u "
           "camera_x_first=%d camera_x_last=%d camera_x_min=%d "
           "camera_x_max=%d avg_draw_us=%u avg_frame_us=%u "
           "metadata_tiles=%u "
           "visibility_path=%s avg_candidates=%u "
           "avg_buckets_queried=%u indexed_frames=%u full_scan_frames=%u "
           "avg_cached_visible=%u avg_fallback_visible=%u "
           "cached_uploads=%u cached_rectangles=%u "
           "fallback_texture_uploads=%u fallback_rectangles=%u "
           "tlut_uploads=%u palette_cache_hits=%u "
           "palette_cache_misses=%u palette_rebindings=%u "
           "palette_fallbacks=%u palette_fallback_reason=%s "
           "avg_cached_scan_us=%u "
           "avg_fallback_pass_us=%u "
           "compose_steps=%u compose_tiles=%u compose_final_syncs=%u "
           "compose_completions=%u\n",
           stage_diag_region_name((stage_diag_region_t)renderer->stats_region),
           complete ? 1u : 0u,
           (unsigned)frames,
           (int)renderer->stats_camera_first_x,
           (int)renderer->stats_camera_last_x,
           (int)renderer->stats_camera_min_x,
           (int)renderer->stats_camera_max_x,
           (unsigned)(renderer->stats_frame_us / frames),
           (unsigned)(renderer->stats_frame_duration_us / frames),
           (unsigned)renderer->cached_tile_count,
           visibility_path,
           (unsigned)(renderer->stats_visible_candidate_count / frames),
           (unsigned)(renderer->stats_bucket_query_count / frames),
           (unsigned)renderer->stats_indexed_frames,
           (unsigned)renderer->stats_full_scan_frames,
           (unsigned)(renderer->stats_cached_visible_tiles / frames),
           (unsigned)(renderer->stats_reference_visible_tiles / frames),
           (unsigned)renderer->stats_cached_uploads,
           (unsigned)renderer->stats_cached_draws,
           (unsigned)renderer->stats_reference_uploads,
           (unsigned)renderer->stats_reference_draws,
           (unsigned)renderer->stats_palette_tlut_uploads,
           (unsigned)(renderer->stats_palette_cache_hits / frames),
           (unsigned)(renderer->stats_palette_cache_misses / frames),
           (unsigned)renderer->stats_palette_rebindings,
           (unsigned)renderer->stats_palette_fallbacks,
           stage_tlut_fallback_reason_name(
               (stage_tlut_fallback_reason_t)
                   renderer->stats_palette_fallback_reason),
           (unsigned)(renderer->stats_cached_scan_us / frames),
           (unsigned)(renderer->stats_reference_pass_us / frames),
           (unsigned)renderer->stats_chunk_compose_steps,
           (unsigned)renderer->stats_chunk_compose_tiles,
           (unsigned)renderer->stats_chunk_compose_final_syncs,
           (unsigned)renderer->stats_chunk_completions);

    debugf("stage runtime timing: avg_working_set_us=%u "
           "avg_compose_enqueue_us=%u avg_compose_sync_us=%u "
           "avg_compose_cache_us=%u avg_fallback_us=%u "
           "avg_cached_draw_us=%u avg_compose_inspected=%u "
           "avg_compose_tiles=%u summary_checks=%u admission_failures=%u "
           "mixed_admissions=%u empty_rejections=%u "
           "compose_frames=%u final_sync_frames=%u completion_frames=%u "
           "max_frame_us=%u max_draw_us=%u max_compose_us=%u "
           "max_fallback_us=%u max_cached_draw_us=%u slow_frames=%u\n",
           (unsigned)(renderer->stats_working_set_us / frames),
           (unsigned)(renderer->stats_compose_enqueue_us / frames),
           (unsigned)(renderer->stats_compose_sync_us / frames),
           (unsigned)(renderer->stats_compose_cache_us / frames),
           (unsigned)(renderer->stats_fallback_us / frames),
           (unsigned)(renderer->stats_cached_draw_us / frames),
           (unsigned)(renderer->stats_compose_metadata_inspected / frames),
           (unsigned)(renderer->stats_compose_tiles / frames),
           (unsigned)renderer->stats_forward_summary_checks,
           (unsigned)renderer->stats_cache_admission_failures,
           (unsigned)renderer->stats_mixed_chunk_admissions,
           (unsigned)renderer->stats_empty_chunk_rejections,
           (unsigned)renderer->stats_frames_with_composition,
           (unsigned)renderer->stats_frames_with_final_sync,
           (unsigned)renderer->stats_frames_with_completion,
           (unsigned)renderer->stats_max_frame_duration_us,
           (unsigned)renderer->stats_max_draw_us,
           (unsigned)renderer->stats_max_compose_us,
           (unsigned)renderer->stats_max_fallback_us,
           (unsigned)renderer->stats_max_cached_draw_us,
           (unsigned)renderer->stats_slow_frames);

    stage_chunk_report_records(renderer, "stage runtime chunks",
                               renderer->stats_chunk_evictions,
                               renderer->stats_chunk_recompositions);

    stage_diag_reset_accumulators(renderer);
    renderer->stats_region_valid = false;
}

static void stage_diag_record_frame(stage_renderer_t *renderer,
                                    const stage_draw_stats_t *cached_stats,
                                    const stage_draw_stats_t *reference_stats,
                                    uint32_t draw_us,
                                    uint32_t frame_duration_us)
{
    const stage_renderer_frame_diagnostics_t *frame = &renderer->frame_diag;
    const uint32_t compose_us = frame->compose_enqueue_us +
        frame->compose_sync_us + frame->compose_cache_us;
    stage_diag_region_t region = stage_diag_region_for_x(
        renderer->config.world_x);

    if (renderer->stats_region_valid &&
        renderer->stats_region != (uint8_t)region) {
        stage_diag_report(renderer, false);
    }
    if (!renderer->stats_region_valid) {
        renderer->stats_region = (uint8_t)region;
        renderer->stats_region_valid = true;
        renderer->stats_camera_first_x = renderer->config.world_x;
        renderer->stats_camera_min_x = renderer->config.world_x;
        renderer->stats_camera_max_x = renderer->config.world_x;
    }

    renderer->stats_frame_count++;
    renderer->stats_frame_us += draw_us;
    renderer->stats_frame_duration_us += frame_duration_us;
    renderer->stats_working_set_us += frame->working_set_us;
    renderer->stats_compose_enqueue_us += frame->compose_enqueue_us;
    renderer->stats_compose_metadata_inspected +=
        frame->compose_metadata_inspected;
    renderer->stats_compose_tiles += frame->compose_tiles;
    renderer->stats_compose_sync_us += frame->compose_sync_us;
    renderer->stats_compose_cache_us += frame->compose_cache_us;
    renderer->stats_fallback_us += frame->fallback_us;
    renderer->stats_cached_draw_us += frame->cached_draw_us;
    renderer->stats_forward_summary_checks += frame->forward_summary_checks;
    renderer->stats_cache_admission_failures +=
        frame->cache_admission_failures;
    renderer->stats_mixed_chunk_admissions +=
        frame->mixed_chunk_admissions;
    renderer->stats_empty_chunk_rejections +=
        frame->empty_chunk_rejections;
    if (frame->composition_occurred) {
        renderer->stats_frames_with_composition++;
    }
    if (frame->final_sync_occurred) {
        renderer->stats_frames_with_final_sync++;
    }
    if (frame->chunk_completed) {
        renderer->stats_frames_with_completion++;
    }
    if (frame_duration_us > renderer->stats_max_frame_duration_us) {
        renderer->stats_max_frame_duration_us = frame_duration_us;
    }
    if (draw_us > renderer->stats_max_draw_us) {
        renderer->stats_max_draw_us = draw_us;
    }
    if (frame->working_set_us > renderer->stats_max_working_set_us) {
        renderer->stats_max_working_set_us = frame->working_set_us;
    }
    if (compose_us > renderer->stats_max_compose_us) {
        renderer->stats_max_compose_us = compose_us;
    }
    if (frame->fallback_us > renderer->stats_max_fallback_us) {
        renderer->stats_max_fallback_us = frame->fallback_us;
    }
    if (frame->cached_draw_us > renderer->stats_max_cached_draw_us) {
        renderer->stats_max_cached_draw_us = frame->cached_draw_us;
    }
    if (frame_duration_us > 20000u) {
        renderer->stats_slow_frames++;
        if (renderer->slow_frame_report_cooldown == 0) {
            debugf("stage slow frame: frame_us=%u draw_us=%u "
                   "working_set_us=%u compose_us=%u enqueue_us=%u "
                   "sync_us=%u cache_us=%u fallback_us=%u "
                   "fallback_tiles=%u fallback_uploads=%u "
                   "fallback_tlut=%u fallback_draws=%u "
                   "cached_us=%u ready=%u compose=%u active=%u "
                   "complete=%u final_sync=%u compose_tiles=%u "
                   "metadata_inspected=%u cursor=%u chunk=(%d,%d) "
                   "mixed_admissions=%u empty_rejections=%u\n",
                   (unsigned)frame_duration_us,
                   (unsigned)draw_us,
                   (unsigned)frame->working_set_us,
                   (unsigned)compose_us,
                   (unsigned)frame->compose_enqueue_us,
                   (unsigned)frame->compose_sync_us,
                   (unsigned)frame->compose_cache_us,
                   (unsigned)frame->fallback_us,
                   (unsigned)frame->fallback_visible_tiles,
                   (unsigned)frame->fallback_texture_uploads,
                   (unsigned)frame->fallback_palette_uploads,
                   (unsigned)frame->fallback_draw_commands,
                   (unsigned)frame->cached_draw_us,
                   (unsigned)frame->visible_ready_chunks,
                   frame->composition_occurred ? 1u : 0u,
                   frame->compose_active ? 1u : 0u,
                   frame->chunk_completed ? 1u : 0u,
                   frame->final_sync_occurred ? 1u : 0u,
                   (unsigned)frame->compose_tiles,
                   (unsigned)frame->compose_metadata_inspected,
                   (unsigned)frame->compose_cursor,
                   frame->compose_chunk_valid ? (int)frame->compose_chunk_x : 0,
                   frame->compose_chunk_valid ? (int)frame->compose_chunk_y : 0,
                   (unsigned)frame->mixed_chunk_admissions,
                   (unsigned)frame->empty_chunk_rejections);
            renderer->slow_frame_report_cooldown = 30;
        }
    } else if (renderer->slow_frame_report_cooldown != 0) {
        renderer->slow_frame_report_cooldown--;
    }
    renderer->stats_cached_scan_us += cached_stats->metadata_scan_us;
    renderer->stats_reference_pass_us += reference_stats->pass_us;
    renderer->stats_palette_cache_hits += reference_stats->palette_cache_hits;
    renderer->stats_palette_cache_misses +=
        reference_stats->palette_cache_misses;
    renderer->stats_palette_tlut_uploads += reference_stats->palette_uploads;
    renderer->stats_palette_rebindings += reference_stats->palette_rebindings;
    renderer->stats_palette_fallbacks += reference_stats->palette_fallbacks;
    if (reference_stats->palette_fallbacks != 0) {
        renderer->stats_palette_fallback_reason =
            reference_stats->palette_fallback_reason;
    }
    if (renderer->visible_candidates_valid) {
        renderer->stats_visible_candidate_count +=
            renderer->visible_candidate_count;
        renderer->stats_bucket_query_count +=
            renderer->visible_bucket_query_count;
        renderer->stats_indexed_frames++;
    } else {
        renderer->stats_full_scan_frames++;
    }
    renderer->stats_cached_visible_tiles += cached_stats->visible_tiles;
    renderer->stats_reference_visible_tiles += reference_stats->visible_tiles;
    renderer->stats_cached_uploads += cached_stats->texture_uploads;
    renderer->stats_cached_draws += cached_stats->draw_commands;
    renderer->stats_reference_uploads += reference_stats->texture_uploads;
    renderer->stats_reference_palette_uploads +=
        reference_stats->palette_uploads;
    renderer->stats_reference_draws += reference_stats->draw_commands;
    renderer->stats_camera_last_x = renderer->config.world_x;
    if (renderer->config.world_x < renderer->stats_camera_min_x) {
        renderer->stats_camera_min_x = renderer->config.world_x;
    }
    if (renderer->config.world_x > renderer->stats_camera_max_x) {
        renderer->stats_camera_max_x = renderer->config.world_x;
    }

    if (renderer->stats_frame_count == 120) {
        stage_diag_report(renderer, true);
    }
}
#endif

static void update_view_stats(stage_renderer_t *renderer)
{
    int last_palette_bank = -1;
    uint32_t visible_count = 0;
    uint32_t semitransparent_count = 0;
    uint32_t palette_count = 0;

    for (uint32_t index = 0; index < renderer->cached_tile_count; index++) {
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        int screen_x;
        int screen_y;
        if (!tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
            continue;
        }
        visible_count++;
        if (tile->semitransparent) {
            semitransparent_count++;
        }

        int palette_bank = tile->palette_bank;
        if (palette_bank != last_palette_bank) {
            palette_count++;
            last_palette_bank = palette_bank;
        }
    }

    renderer->visible_tile_count = (uint16_t)visible_count;
    renderer->semitransparent_tile_count = (uint16_t)semitransparent_count;
    renderer->used_palette_count = (uint16_t)palette_count;
}

void stage_renderer_config_default(stage_renderer_config_t *config)
{
    if (!config) {
        return;
    }
    *config = (stage_renderer_config_t){
        .world_x = STAGE_RENDERER_DEFAULT_WORLD_X,
        .world_y = STAGE_RENDERER_DEFAULT_WORLD_Y,
        .width = STAGE_RENDERER_VIEWPORT_WIDTH,
        .height = STAGE_RENDERER_VIEWPORT_HEIGHT,
    };
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_identity(&config->layer_transforms[layer]);
    }
}

bool stage_renderer_init(stage_renderer_t *renderer,
                         const stage_asset_t *asset,
                         const stage_renderer_config_t *config)
{
    if (!renderer || !asset || !asset->buffer || !asset->layer_maps ||
        !asset->blocks || !asset->descriptors || !asset->palette ||
        !asset->texture_ci4) {
        debugf("stage renderer: missing validated STG0 asset\n");
        return false;
    }
    memset(renderer, 0, sizeof(*renderer));
    /* Keep the verified glass source scale active even when the diagnostic
     * swatch/controller overlay is compiled out. */
    renderer->glass_blend_half_strength =
        STAGE_GLASS_BLEND_HALF_STRENGTH != 0;
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    renderer->glass_blend_mode = STAGE_GLASS_BLEND_MODE_STANDARD_ALPHA;
    renderer->glass_blend_opacity = 64u;
    renderer->glass_source_brightness = 255u;
    renderer->glass_source_tint_index = 0u;
    /* Preserve the older diagnostic-only initial selector for existing
     * overlay builds; the independent baseline flag above is authoritative
     * for normal gameplay builds. */
    if (STAGE_GLASS_BLEND_DIAGNOSTIC_INITIAL_HALF != 0) {
        renderer->glass_blend_half_strength = true;
        renderer->glass_blend_mode = STAGE_GLASS_BLEND_MODE_HALF_ADDITIVE;
    }
#endif
    renderer->asset = asset;
    for (uint32_t layer = 0; layer < STAGE_LAYER_TRANSFORM_LAYER_COUNT;
         layer++) {
        stage_layer_transform_identity(&renderer->layer_transforms[layer]);
    }
    renderer->layer_transform_revision = 1;
    stage_renderer_config_default(&renderer->config);
    if (config) {
        renderer->config = *config;
    }
    if (renderer->config.width != STAGE_RENDERER_VIEWPORT_WIDTH ||
        renderer->config.height != STAGE_RENDERER_VIEWPORT_HEIGHT) {
        debugf("stage renderer: unsupported viewport %ux%u\n",
               (unsigned)renderer->config.width,
               (unsigned)renderer->config.height);
        return false;
    }
    if (!stage_layer_transform_is_identity(
            &renderer->config.layer_transforms[0])) {
        debugf("stage renderer: layer 0 transform must remain identity\n");
        return false;
    }
    memcpy(renderer->layer_transforms, renderer->config.layer_transforms,
           sizeof(renderer->layer_transforms));
    renderer->layer_transforms_nonidentity =
        stage_layer_transform_any_nonidentity(renderer->layer_transforms);

    if (!stage_palette_source_init(&renderer->palette_sources, asset)) {
        debugf("stage renderer: immutable palette sources unavailable\n");
        return false;
    }
    stage_palette_source_selection_init(&renderer->palette_selection);
    data_cache_hit_writeback(&renderer->palette_sources,
                             sizeof(renderer->palette_sources));

    bool offline_cache_ready = false;
#if STAGE_RENDERER_OFFLINE_CACHE
    offline_cache_ready = load_renderer_cache(renderer);
#if STAGE_RENDERER_CACHE_COMPARE
    if (offline_cache_ready) {
        stage_renderer_t comparison = { 0 };
        bool comparison_ready;
        comparison.asset = asset;
        comparison.config = renderer->config;
        comparison_ready = build_tile_cache(&comparison) &&
                           build_spatial_visibility_index(&comparison);
        if (!comparison_ready || !renderer_cache_equal(renderer, &comparison)) {
            debugf("stage renderer: offline cache comparison failed; using runtime builder\n");
            release_spatial_visibility_index(renderer);
            free(renderer->cached_tiles);
            renderer->cached_tiles = NULL;
            renderer->cached_tile_count = 0;
            offline_cache_ready = false;
        } else {
            debugf("stage renderer: offline cache comparison passed\n");
        }
        release_spatial_visibility_index(&comparison);
        free(comparison.cached_tiles);
    }
#endif
#endif
    if (!offline_cache_ready) {
        for (uint32_t bank = 0; bank < STG0_PALETTE_BANK_COUNT; bank++) {
            for (uint32_t color = 0; color < 16; color++) {
                uint16_t converted = stage_palette_source_ps1_word_to_n64_rgba16(
                    stage_asset_palette_word(asset, bank, color), color);
                renderer->tlut_banks[bank][color] = converted;
            }
        }
        if (!build_tile_cache(renderer)) {
            debugf("stage renderer: failed to build cached tile metadata\n");
            return false;
        }

        if (!stage_phase_order_is_valid(renderer->cached_tiles,
                                        renderer->cached_tile_count)) {
            /* Keep the valid metadata and use the existing full-scan path if
             * a rebuilt source does not provide the phase ordering contract. */
            debugf("stage renderer: phase ordering unavailable; using full scans\n");
        } else if (!build_spatial_visibility_index(renderer)) {
            debugf("stage renderer: spatial visibility index unavailable; using full scans\n");
        }
    }
    data_cache_hit_writeback(renderer->tlut_banks,
                             sizeof(renderer->tlut_banks));

#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
    if (!stage_glass_span_cache_build(renderer)) {
        debugf("stage glass span CPU: source span cache unavailable\n");
        release_spatial_visibility_index(renderer);
        free(renderer->cached_tiles);
        renderer->cached_tiles = NULL;
        return false;
    }
#endif

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    if (!renderer->layer_transforms_nonidentity &&
        !build_stage_chunk_summaries(renderer)) {
        debugf("stage chunk cache: chunk summaries unavailable; using reference renderer\n");
    } else if (renderer->layer_transforms_nonidentity) {
        debugf("stage chunk cache: disabled for transformed visual layers\n");
    }
#endif

    update_view_stats(renderer);
#if STAGE_RENDERER_MEMORY_DIAGNOSTICS
    /* Emit the complete allocation/linker snapshot once, after all native
     * cache buffers and the TLUT have reached their steady-state addresses. */
    stage_renderer_report_memory_layout(renderer);
#endif
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    if (!renderer->layer_transforms_nonidentity &&
        !stage_chunk_cache_init(renderer)) {
        debugf("stage chunk cache: two-slot record pool allocation failed; using reference renderer\n");
    }
#endif
    renderer->initialized = true;
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(renderer, STAGE_RENDERER_INTEGRITY_CHECK_INIT);
#endif
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
#if STAGE_RUNTIME_DIAGNOSTICS
    stage_chunk_report_records(renderer, "stage runtime chunks",
                               0, renderer->diag_chunk_compose_count);
    renderer->stats_chunk_evictions = 0;
    renderer->stats_chunk_recompositions = 0;
#endif
#endif
    debugf("stage renderer: ST00_%02u background ready origin=(%d,%d) tiles=%u palette_uploads=%u invalid_refs=%u semitrans=%u ordering=descending\n",
           (unsigned)asset->substage,
           (int)renderer->config.world_x, (int)renderer->config.world_y,
           (unsigned)renderer->visible_tile_count,
           (unsigned)renderer->used_palette_count,
           (unsigned)renderer->invalid_reference_count,
           (unsigned)renderer->semitransparent_tile_count);
    debugf("stage renderer: CI4 high-nibble, palette index 0 alpha-compare transparent; 0x4000 tiles use indexed abr=1 additive blending\n");
    return true;
}

bool stage_renderer_set_camera(stage_renderer_t *renderer,
                               int16_t world_x, int16_t world_y)
{
    if (!renderer || !renderer->initialized) {
        return false;
    }
    if (renderer->config.world_x == world_x &&
        renderer->config.world_y == world_y) {
        return true;
    }

    renderer->config.world_x = world_x;
    renderer->config.world_y = world_y;
    renderer->effective_layer_cameras_valid = false;
    return true;
}

void stage_renderer_reset_tile_effects(stage_renderer_t *renderer)
{
    if (!renderer || !renderer->initialized) {
        return;
    }
    renderer->dynamic_effect_tile_count = 0;
    renderer->applied_tile_effects = 0;
    renderer->dynamic_effects_active = false;
    renderer->visible_candidates_valid = false;
    renderer->effective_layer_cameras_valid = false;
}

bool stage_renderer_set_layer_transform(
    stage_renderer_t *renderer, uint32_t layer,
    const stage_layer_transform_t *transform)
{
    if (!renderer || !renderer->initialized || !transform ||
        layer >= STAGE_LAYER_TRANSFORM_LAYER_COUNT) {
        return false;
    }
    if (layer == 0 && !stage_layer_transform_is_identity(transform)) {
        return false;
    }
    if (memcmp(&renderer->layer_transforms[layer], transform,
               sizeof(*transform)) == 0) {
        return true;
    }

    renderer->layer_transforms[layer] = *transform;
    renderer->layer_transform_revision++;
    if (renderer->layer_transform_revision == 0) {
        renderer->layer_transform_revision = 1;
    }
    renderer->layer_transforms_nonidentity =
        stage_layer_transform_any_nonidentity(renderer->layer_transforms);
    renderer->visible_candidates_valid = false;
    renderer->effective_layer_cameras_valid = false;
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    if (renderer->layer_transforms_nonidentity) {
        /* The experimental chunk surfaces are canonical-camera snapshots;
         * discard them and use the indexed tile path for transformed layers. */
        renderer->chunk_cache_bypassed = true;
        stage_renderer_sync_wait(renderer, false);
        stage_chunk_cache_shutdown(renderer);
    }
#endif
    return true;
}

bool stage_renderer_refresh(stage_renderer_t *renderer)
{
    if (!renderer || !renderer->initialized) {
        return false;
    }
    stage_renderer_sync_wait(renderer, false);
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    stage_chunk_cache_shutdown(renderer);
#endif
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
    stage_glass_span_cache_shutdown(renderer);
#endif
    release_spatial_visibility_index(renderer);
    free(renderer->cached_tiles);
    renderer->cached_tiles = NULL;
    renderer->cached_tile_count = 0;
    renderer->visible_candidates_valid = false;
    if (!build_tile_cache(renderer) || !build_spatial_visibility_index(renderer)) {
        return false;
    }
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
    if (!stage_glass_span_cache_build(renderer)) {
        return false;
    }
#endif
    update_view_stats(renderer);
    return true;
}

typedef struct {
    uint16_t base_x;
    uint16_t base_y;
    uint8_t width;
    uint8_t height;
} stage_tile_effect_region_t;

static const stage_tile_effect_region_t stage_tile_effect_regions[
    STAGE_TILE_EFFECT_COUNT] = {
    { 0xC90 / 16, 0x120 / 16, 5, 10 },
    { 0x680 / 16, 0x130 / 16, 6, 9 },
    { 0x880 / 16, 0x130 / 16, 6, 9 },
    { 0xA80 / 16, 0x130 / 16, 6, 9 },
};

static bool stage_renderer_validate_effect_tiles(
    const stage_renderer_t *renderer, uint8_t effect_mask, uint32_t *count)
{
    const stage_asset_t *asset;
    uint32_t total = 0;

    if (!renderer || !renderer->asset || !count ||
        (effect_mask & (uint8_t)~0x0Fu) != 0) {
        return false;
    }
    asset = renderer->asset;
    for (uint32_t effect = 0; effect < STAGE_TILE_EFFECT_COUNT; effect++) {
        const stage_tile_effect_region_t *region;
        if ((effect_mask & (uint8_t)(1u << effect)) == 0) {
            continue;
        }
        region = &stage_tile_effect_regions[effect];
        for (uint32_t row = 0; row < region->height; row++) {
            for (uint32_t column = 0; column < region->width; column++) {
                uint32_t tile_x = region->base_x + column;
                uint32_t tile_y = region->base_y + row;
                uint16_t tile_entry;
                uint16_t descriptor_index;
                uint32_t descriptor;
                uint32_t page;
                int palette_bank;

                if (!stage_asset_world_tile_is_overridden(asset, 0,
                                                          tile_x, tile_y)) {
                    continue;
                }
                tile_entry = stage_asset_world_tile_entry(asset, 0, tile_x,
                                                          tile_y);
                if (tile_entry == 0) {
                    continue;
                }
                descriptor_index = tile_entry & STAGE_TILE_ENTRY_DESCRIPTOR_MASK;
                descriptor = stage_asset_descriptor(asset, descriptor_index);
                page = (descriptor >> 24) & 0xFFu;
                palette_bank = descriptor_palette_bank(descriptor);
                if (descriptor_index >= asset->descriptor_count ||
                    page >= asset->texture_page_count || palette_bank < 0 ||
                    palette_bank >= (int)asset->palette_bank_count) {
                    return false;
                }
                total++;
            }
        }
    }
    *count = total;
    return total <= STAGE_DYNAMIC_EFFECT_TILE_CAPACITY;
}

bool stage_renderer_sync_tile_effects(stage_renderer_t *renderer,
                                      uint8_t effect_mask)
{
    const stage_asset_t *asset;
    uint8_t desired_mask;
    uint32_t tile_count;
    uint32_t sequence = 0;

    if (!renderer || !renderer->initialized ||
        (effect_mask & (uint8_t)~0x0Fu) != 0) {
        return false;
    }
    desired_mask = renderer->applied_tile_effects | effect_mask;
    if (desired_mask == renderer->applied_tile_effects) {
        return true;
    }
    if (!stage_renderer_validate_effect_tiles(renderer, desired_mask,
                                              &tile_count)) {
        return false;
    }
    stage_core_override_diagnostic_note_sync_begin(
        effect_mask, desired_mask, tile_count);

    /* Validation completed before the fixed pool is changed.  The fill pass
     * therefore cannot leave a partially rebuilt cache on malformed data. */
    asset = renderer->asset;
    for (uint32_t effect = 0; effect < STAGE_TILE_EFFECT_COUNT; effect++) {
        const stage_tile_effect_region_t *region;
        if ((desired_mask & (uint8_t)(1u << effect)) == 0) {
            continue;
        }
        region = &stage_tile_effect_regions[effect];
        for (uint32_t row = 0; row < region->height; row++) {
            for (uint32_t column = 0; column < region->width; column++) {
                uint32_t tile_x = region->base_x + column;
                uint32_t tile_y = region->base_y + row;
                uint16_t tile_entry;
                bool back_layer;
                uint32_t ordering_index;
                uint8_t ordering_lane;
                uint16_t descriptor_index;
                uint32_t descriptor;
                int palette_bank;

                if (!stage_asset_world_tile_is_overridden(asset, 0,
                                                          tile_x, tile_y)) {
                    continue;
                }
                tile_entry = stage_asset_world_tile_entry(asset, 0, tile_x,
                                                          tile_y);
                if (tile_entry == 0) {
                    continue;
                }
                back_layer = (tile_entry & STAGE_TILE_ENTRY_BACK_LAYER) != 0;
                ordering_index = back_layer ? back_ordering_indices[0]
                                            : front_ordering_indices[0];
                ordering_lane = stage_asset_ordering_value(asset,
                                                            ordering_index);
                descriptor_index = tile_entry & STAGE_TILE_ENTRY_DESCRIPTOR_MASK;
                descriptor = stage_asset_descriptor(asset, descriptor_index);
                palette_bank = descriptor_palette_bank(descriptor);
                renderer->dynamic_effect_tiles[sequence] = (stage_tile_metadata_t){
                    .world_x = (int16_t)(tile_x * 16u),
                    .world_y = (int16_t)(tile_y * 16u),
                    .descriptor_index = descriptor_index,
                    .priority = ordering_lane,
                    .ordering_lane = ordering_lane,
                    .layer = 0,
                    .back_layer = back_layer,
                    .render_phase = stage_phase_for_lane(asset, ordering_lane),
                    .semitransparent =
                        (tile_entry & STAGE_TILE_ENTRY_SEMITRANSPARENT) != 0,
                    .page = (uint8_t)((descriptor >> 24) & 0xFFu),
                    .palette_bank = (uint8_t)palette_bank,
                    .u = (uint8_t)((descriptor >> 12) & 0xF0u),
                    .v = (uint8_t)((descriptor >> 16) & 0xF0u),
                    .sequence = stage_layer0_canonical_sequence(tile_x, tile_y),
                };
                stage_core_override_diagnostic_note_dynamic_metadata(
                    sequence,
                    renderer->dynamic_effect_tiles[sequence].world_x,
                    renderer->dynamic_effect_tiles[sequence].world_y,
                    descriptor_index,
                    renderer->dynamic_effect_tiles[sequence].page,
                    renderer->dynamic_effect_tiles[sequence].palette_bank,
                    renderer->dynamic_effect_tiles[sequence].u,
                    renderer->dynamic_effect_tiles[sequence].v,
                    ordering_lane,
                    renderer->dynamic_effect_tiles[sequence].semitransparent,
                    renderer->dynamic_effect_tiles[sequence].sequence);
                sequence++;
            }
        }
    }
    if (sequence != tile_count) {
        return false;
    }
    sort_draw_ops(renderer->dynamic_effect_tiles, tile_count);
    renderer->dynamic_effect_tile_count = (uint16_t)tile_count;
    renderer->applied_tile_effects = desired_mask;
    renderer->dynamic_effects_active = desired_mask != 0;
    stage_core_override_diagnostic_note_sync_end(
        renderer->applied_tile_effects, renderer->dynamic_effect_tile_count);
    return true;
}

bool stage_renderer_set_active_palette_bank_ps1(stage_renderer_t *renderer,
                                                uint8_t palette_bank,
                                                const uint16_t *ps1_words)
{
    bool changed = false;

#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(
        renderer, STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_BEFORE);
#endif

    if (!renderer || !renderer->initialized || !ps1_words ||
        palette_bank >= STG0_PALETTE_BANK_COUNT) {
        return false;
    }

    for (uint32_t color = 0; color < 16u; color++) {
        uint16_t converted = stage_palette_source_ps1_word_to_n64_rgba16(
            ps1_words[color], color);
        if (renderer->tlut_banks[palette_bank][color] != converted) {
            renderer->tlut_banks[palette_bank][color] = converted;
            changed = true;
        }
    }
    if (changed) {
        data_cache_hit_writeback(renderer->tlut_banks[palette_bank],
                                 sizeof(renderer->tlut_banks[palette_bank]));
    }
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(
        renderer, STAGE_RENDERER_INTEGRITY_CHECK_PALETTE_AFTER);
#endif
    return true;
}

const uint16_t *stage_renderer_palette_source(
    const stage_renderer_t *renderer, uint8_t palette_bank,
    stage_palette_source_variant_t variant, uint8_t animation_frame)
{
    if (!renderer) {
        return NULL;
    }
    return stage_palette_source_lookup(&renderer->palette_sources,
                                      renderer->tlut_banks,
                                      palette_bank, variant,
                                      animation_frame);
}

const uint16_t *stage_renderer_active_palette_source(
    const stage_renderer_t *renderer, uint8_t palette_bank)
{
    if (!renderer) {
        return NULL;
    }
    return stage_palette_source_lookup_selected(
        &renderer->palette_sources, renderer->tlut_banks,
        &renderer->palette_selection, palette_bank);
}

static void stage_renderer_bypass_palette_chunks(stage_renderer_t *renderer)
{
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    /* A completed RGBA16 chunk contains old palette colors.  Without a
     * blocking fence, keep it out of the draw path permanently after a
     * palette-source override rather than sampling stale pixels. */
    renderer->chunk_cache_bypassed = true;
#else
    (void)renderer;
#endif
}

bool stage_renderer_consume_palette_write(
    stage_renderer_t *renderer, uint32_t serial,
    stage_palette_source_variant_t variant)
{
    if (!renderer || !renderer->initialized) {
        return false;
    }
    if (!stage_palette_source_selection_consume_write(
            &renderer->palette_selection, serial, variant)) {
        return false;
    }
    stage_renderer_bypass_palette_chunks(renderer);
    return true;
}

void stage_renderer_set_bank120_animation_frame(
    stage_renderer_t *renderer, uint8_t animation_frame)
{
    if (!renderer || !renderer->initialized) {
        return;
    }

    stage_palette_source_selection_note_bank120_animation(
        &renderer->palette_selection, animation_frame);
    stage_renderer_bypass_palette_chunks(renderer);
}

bool stage_renderer_prepare_bank120_animation(
    stage_renderer_t *renderer, const uint8_t *resource,
    uint32_t resource_size, uint8_t first_frame, uint8_t last_frame)
{
    if (!renderer) {
        return false;
    }
    bool prepared = stage_palette_source_prepare_bank120_animation(
        &renderer->palette_sources, resource, resource_size,
        first_frame, last_frame);
    if (prepared) {
        data_cache_hit_writeback(
            renderer->palette_sources.bank120_animation_frames,
            sizeof(renderer->palette_sources.bank120_animation_frames));
    }
    return prepared;
}

#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
__attribute__((unused))
#endif
static void stage_renderer_draw_internal(stage_renderer_t *renderer,
                                         stage_render_phase_t phase,
                                         uint32_t frame_duration_us,
                                         stage_renderer_lane_boundary_callback_t
                                             lane_boundary_callback,
                                         void *lane_boundary_context)
{
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(renderer, STAGE_RENDERER_INTEGRITY_CHECK_DRAW_BEFORE);
#endif
    if (!renderer || !renderer->initialized) {
        return;
    }

    stage_core_override_diagnostic_note_pass_begin((uint8_t)phase);

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0 && \
    STAGE_RUNTIME_DIAGNOSTICS
    if (phase == STAGE_RENDER_PHASE_PRE_PLAYER) {
        memset(&renderer->frame_diag, 0, sizeof(renderer->frame_diag));
    }
#endif

#if !STAGE_RUNTIME_DIAGNOSTICS || \
    !(STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0)
    (void)frame_duration_us;
#endif

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    /* Lane-boundary searchlight insertion is scoped to the existing ordered
     * static traversal.  The experimental chunk compositor has a different
     * submission path and does not opt into this callback. */
    (void)lane_boundary_callback;
    (void)lane_boundary_context;
#endif

#if !(STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0)
    const stage_asset_t *asset = renderer->asset;
    /* cached_tiles is published only by load_renderer_cache() or
     * build_tile_cache().  Both paths validate every page and palette field
     * before publishing the array, and STG0 validation guarantees the fixed
     * CI4 page layout and backing storage.  Keep the defensive accessor in
     * draw_stage_tiles(), where dynamic metadata is also accepted; this
     * static path can use the validated address directly. */
    const uint8_t *texture_ci4 = asset->texture_ci4;
#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
    const stage_renderer_static_isolation_mode_t isolation_mode =
        renderer->static_isolation_mode;
    const bool submit_static_submissions =
        isolation_mode == STAGE_RENDERER_STATIC_ISOLATION_MODE_A;
    const bool prepare_static =
        isolation_mode != STAGE_RENDERER_STATIC_ISOLATION_MODE_C;
#else
    const bool submit_static_submissions = true;
    const bool prepare_static = true;
#endif

#if STAGE_RENDERER_FRAME_PROFILING
    uint32_t draw_start = TICKS_READ();
    uint32_t candidate_rebuild_us_before =
        renderer->profile_pending.candidate_rebuild_us;
    uint32_t visibility_rebuild_us = 0;
#endif
    int last_palette_bank = -1;
    /* TILE0/TMEM state is not preserved across draws or other renderers. */
    stage_texture_region_t resident_region = { 0 };
    bool resident_region_valid = false;
    stage_ci4_descriptor_t resident_descriptor = { 0 };
    bool resident_descriptor_valid = false;
#if STAGE_RECTANGLE_MERGING
    uint32_t resident_region_serial = 0;
    stage_rectangle_merge_pending_t pending_rectangle = { 0 };
#endif
    bool additive_blender_enabled = false;
    uint32_t visible_count = 0;
    uint32_t semitransparent_count = 0;
    uint32_t palette_count = 0;
    stage_draw_stats_t static_stats = { 0 };
    stage_draw_stats_t dynamic_stats = { 0 };
#if STAGE_RENDERER_FRAME_PROFILING
    uint32_t static_us = 0;
    uint32_t dynamic_us = 0;
#endif
    stage_tlut_cache_t static_palette_cache;
#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
    stage_tlut_cache_t dynamic_palette_cache;
#endif
    stage_tlut_fallback_reason_t palette_fallback_reason;
    const bool use_palette_cache = stage_tlut_cache_begin(
        renderer, &static_palette_cache, &palette_fallback_reason);
    stage_tlut_cache_t *static_palette_cache_ptr = use_palette_cache
        ? &static_palette_cache : NULL;
    stage_tlut_cache_t *dynamic_palette_cache_ptr = static_palette_cache_ptr;
#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
    if (use_palette_cache && !submit_static_submissions) {
        /* Mode B's cache is a logical model only.  Dynamic rendering starts
         * with a separate cache so skipped static uploads cannot masquerade
         * as actual TMEM/TLUT residency. */
        (void)stage_tlut_cache_begin(
            renderer, &dynamic_palette_cache, &palette_fallback_reason);
        dynamic_palette_cache_ptr = &dynamic_palette_cache;
    }
#endif

    if (!use_palette_cache) {
        stage_report_tlut_fallback(&static_stats, palette_fallback_reason);
    }
    const bool indexed_visibility = prepare_static
        ? prepare_visible_candidates(renderer) : false;
#if STAGE_RENDERER_FRAME_PROFILING
    visibility_rebuild_us = renderer->profile_pending.candidate_rebuild_us -
        candidate_rebuild_us_before;
#endif
    const uint32_t iteration_count = indexed_visibility
        ? renderer->visible_candidate_count : renderer->cached_tile_count;
    uint32_t iteration_start = 0;
    uint32_t iteration_end = iteration_count;
    if (indexed_visibility &&
        !stage_renderer_visible_phase_bounds(
            renderer, phase, iteration_count, &iteration_start,
            &iteration_end)) {
        /* Preserve the existing exact full traversal if the ordered-list
         * contract is not available at runtime. */
        iteration_start = 0;
        iteration_end = iteration_count;
    }

    uint8_t lane_boundary_lanes[2] = { 10u, 9u };
    uint32_t lane_boundary_iterations[2] = { 0u, 0u };
    uint32_t lane_boundary_count = 0;
    uint32_t lane_boundary_cursor = 0;
    uint32_t dynamic_cursor = 0;
    if (lane_boundary_callback && submit_static_submissions && prepare_static &&
        phase == STAGE_RENDER_PHASE_PRE_PLAYER) {
        lane_boundary_iterations[0] = iteration_start;
        lane_boundary_iterations[1] =
            stage_renderer_ordering_lane_boundary(
                renderer, indexed_visibility, iteration_start, iteration_end,
                lane_boundary_lanes[1]);
        lane_boundary_count = 2;
    }

    if (submit_static_submissions) {
        rdpq_set_mode_standard();
        rdpq_mode_tlut(TLUT_RGBA16);
        rdpq_mode_alphacompare(1);
    }

    while (lane_boundary_cursor < lane_boundary_count &&
           lane_boundary_iterations[lane_boundary_cursor] == iteration_start) {
        lane_boundary_callback(lane_boundary_lanes[lane_boundary_cursor],
                               lane_boundary_context);
        lane_boundary_cursor++;
    }

    for (uint32_t iteration = iteration_start;
         prepare_static && iteration < iteration_end; iteration++) {
        if (lane_boundary_cursor < lane_boundary_count &&
            lane_boundary_iterations[lane_boundary_cursor] == iteration) {
#if STAGE_RECTANGLE_MERGING
            stage_flush_pending_rectangle(
                &pending_rectangle, &static_stats, submit_static_submissions);
#endif
            lane_boundary_callback(lane_boundary_lanes[lane_boundary_cursor],
                                   lane_boundary_context);
            lane_boundary_cursor++;
        }
        uint32_t index = indexed_visibility
            ? renderer->visible_candidates[iteration] : iteration;
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        int screen_x;
        int screen_y;
        if (tile->render_phase != phase) {
#if STAGE_RECTANGLE_MERGING
            stage_flush_pending_rectangle(
                &pending_rectangle, &static_stats, submit_static_submissions);
#endif
            continue;
        }
        if (renderer->dynamic_effects_active &&
            renderer->dynamic_effect_tile_count != 0) {
            while (dynamic_cursor < renderer->dynamic_effect_tile_count) {
                const stage_tile_metadata_t *dynamic_tile =
                    &renderer->dynamic_effect_tiles[dynamic_cursor];
                if (dynamic_tile->render_phase != phase) {
                    dynamic_cursor++;
                    continue;
                }
                if (!op_precedes(dynamic_tile, tile) &&
                    !(dynamic_tile->priority == tile->priority &&
                      dynamic_tile->sequence == tile->sequence)) {
                    break;
                }

                uint32_t dynamic_run_start = dynamic_cursor;
                dynamic_cursor++;
                while (dynamic_cursor < renderer->dynamic_effect_tile_count) {
                    const stage_tile_metadata_t *next_dynamic_tile =
                        &renderer->dynamic_effect_tiles[dynamic_cursor];
                    if (next_dynamic_tile->render_phase != phase ||
                        (!op_precedes(next_dynamic_tile, tile) &&
                         !(next_dynamic_tile->priority == tile->priority &&
                           next_dynamic_tile->sequence == tile->sequence))) {
                        break;
                    }
                    dynamic_cursor++;
                }
#if STAGE_RECTANGLE_MERGING
                stage_flush_pending_rectangle(
                    &pending_rectangle, &static_stats,
                    submit_static_submissions);
#endif
#if STAGE_RENDERER_FRAME_PROFILING
                uint32_t dynamic_run_start_ticks = TICKS_READ();
#endif
                uint32_t dynamic_tiles_drawn = draw_stage_tiles(
                    renderer, phase, renderer->config.world_x,
                    renderer->config.world_y, true, NULL, false,
                    dynamic_palette_cache_ptr, &dynamic_stats, NULL, 0, NULL,
                    &renderer->dynamic_effect_tiles[dynamic_run_start],
                    dynamic_cursor - dynamic_run_start);
#if STAGE_RENDERER_FRAME_PROFILING
                dynamic_us += TICKS_TO_US(TICKS_DISTANCE(
                    dynamic_run_start_ticks, TICKS_READ()));
#endif
                /* The dynamic helper used the same TLUT cache but its own
                 * resident descriptor.  Force the static planner to prove
                 * and restore its next texture region after the transition. */
                if (dynamic_tiles_drawn != 0) {
                    resident_region_valid = false;
                    resident_descriptor_valid = false;
                    if (!static_palette_cache_ptr) {
                        last_palette_bank = -1;
                    }
                }
            }
        }
        if (renderer->dynamic_effects_active &&
            stage_asset_world_tile_is_overridden(
                asset, tile->layer, (uint32_t)tile->world_x / 16u,
                (uint32_t)tile->world_y / 16u)) {
            stage_core_override_diagnostic_note_static_exclusion(
                index, tile->world_x, tile->world_y, tile->descriptor_index,
                tile->page, tile->palette_bank, tile->ordering_lane);
#if STAGE_RECTANGLE_MERGING
            stage_flush_pending_rectangle(
                &pending_rectangle, &static_stats, submit_static_submissions);
#endif
            continue;
        }
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_DIAGNOSTIC_PATH
        if (!tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
#else
        if (indexed_visibility
                ? !tile_screen_position_unclipped(renderer, tile,
                                                  &screen_x, &screen_y)
                : !tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
#endif
#if STAGE_RECTANGLE_MERGING
            stage_flush_pending_rectangle(
                &pending_rectangle, &static_stats, submit_static_submissions);
#endif
            continue;
        }
        visible_count++;
        if (tile->semitransparent) {
            semitransparent_count++;
        }
#if STAGE_RENDERER_FRAME_PROFILING
        static_stats.visible_tiles++;
        if (tile->semitransparent) {
            static_stats.semitransparent_tiles++;
        }
#endif

        uint32_t page = tile->page;
        int palette_bank = tile->palette_bank;
        uint32_t u = tile->u;
        uint32_t v = tile->v;
        const uint8_t *page_data = texture_ci4 +
            page * STG0_TEXTURE_PAGE_BYTES;

        stage_texture_region_source_t tile_source = {
            (uint8_t)page, (uint8_t)u, (uint8_t)v,
        };
        bool source_resident = resident_region_valid &&
            stage_texture_region_contains(&resident_region, &tile_source);

        /* Decide whether the next tile can extend the pending rectangle
         * before consulting palette state or changing resident texture state.
         * A false result flushes first, so no incompatible state transition
         * can occur while an earlier rectangle remains deferred. */
#if STAGE_RECTANGLE_MERGING
        stage_rectangle_merge_tile_t merge_tile = {
            .screen_x = screen_x,
            .screen_y = screen_y,
            .source_u = (uint16_t)u,
            .source_v = (uint16_t)v,
            .page = (uint8_t)page,
            .palette_bank = (uint8_t)palette_bank,
            .layer = tile->layer,
            .priority = tile->priority,
            .ordering_lane = tile->ordering_lane,
            .render_phase = (uint8_t)tile->render_phase,
            .semitransparent = tile->semitransparent,
            .resident_region_serial = resident_region_serial,
            .resident_tmem_pitch = resident_descriptor.tmem_pitch,
        };
        const bool merge_with_pending = source_resident &&
            stage_rectangle_merge_try_append(&pending_rectangle, &merge_tile);
        if (!merge_with_pending) {
            stage_flush_pending_rectangle(
                &pending_rectangle, &static_stats, submit_static_submissions);
        }
#endif

        int palette_slot = 0;
        if (static_palette_cache_ptr) {
            palette_slot = stage_tlut_cache_find_slot(
                static_palette_cache_ptr, (uint8_t)palette_bank, renderer,
                &static_stats, submit_static_submissions);
        } else if (palette_bank != last_palette_bank) {
            if (submit_static_submissions) {
#if STAGE_RENDERER_DETAILED_PROFILING
                uint32_t palette_submission_start = TICKS_READ();
#endif
                rdpq_tex_upload_tlut((uint16_t *)stage_renderer_active_palette_source(
                                         renderer, (uint8_t)palette_bank),
                                     0, 16);
#if STAGE_RENDERER_DETAILED_PROFILING
            static_stats.palette_submission_us += TICKS_DISTANCE(
                palette_submission_start, TICKS_READ());
#endif
            }
            last_palette_bank = palette_bank;
            palette_count++;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
            static_stats.logical_palette_uploads++;
            if (submit_static_submissions) {
                static_stats.palette_uploads++;
            }
            static_stats.palette_fallback_uploads++;
#endif
        }

        /* Keep one CI4 source region resident.  Lookahead is restricted to
         * the same phase and the same static draw sequence; skipped tiles do
         * not affect draw order and remain on the existing candidate path. */
        if (!source_resident) {
            stage_texture_region_builder_t region_builder;
            stage_texture_region_t upload_region;
#if STAGE_RENDERER_DETAILED_PROFILING
            uint32_t region_compatibility_ticks = 0;
            uint32_t region_pass_start = TICKS_READ();
#endif

#if STAGE_RENDERER_DETAILED_PROFILING
            uint32_t region_compatibility_start = TICKS_READ();
#endif
            bool region_builder_valid = stage_texture_region_builder_begin(
                &region_builder, &tile_source,
                STAGE_TEXTURE_REGION_CI4_TMEM_BYTES);
#if STAGE_RENDERER_DETAILED_PROFILING
            region_compatibility_ticks += TICKS_DISTANCE(
                region_compatibility_start, TICKS_READ());
#endif
            for (uint32_t lookahead = iteration + 1;
                 lookahead < iteration_end &&
                 region_builder_valid &&
                 region_builder.tile_count < STAGE_TEXTURE_REGION_MAX_TILES;
                 lookahead++) {
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
                static_stats.region_lookahead_entries++;
#endif
                uint32_t lookahead_index = indexed_visibility
                    ? renderer->visible_candidates[lookahead] : lookahead;
                const stage_tile_metadata_t *lookahead_tile =
                    &renderer->cached_tiles[lookahead_index];

                if (lookahead_tile->render_phase != phase) {
                    break;
                }
                if (renderer->dynamic_effects_active &&
                    stage_asset_world_tile_is_overridden(
                        asset, lookahead_tile->layer,
                        (uint32_t)lookahead_tile->world_x / 16u,
                        (uint32_t)lookahead_tile->world_y / 16u)) {
                    continue;
                }
                if (!indexed_visibility || STAGE_RUNTIME_DIAGNOSTICS ||
                    STAGE_RENDERER_DIAGNOSTIC_PATH) {
                    int lookahead_screen_x;
                    int lookahead_screen_y;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
                    static_stats.region_lookahead_clipping_calls++;
#endif
                    if (!tile_screen_position(renderer, lookahead_tile,
                                              &lookahead_screen_x,
                                              &lookahead_screen_y)) {
                        continue;
                    }
                }
                stage_texture_region_source_t lookahead_source = {
                    lookahead_tile->page, lookahead_tile->u, lookahead_tile->v,
                };
#if STAGE_RENDERER_DETAILED_PROFILING
                region_compatibility_start = TICKS_READ();
#endif
                if (!stage_texture_region_builder_append(
                        &region_builder, &lookahead_source)) {
#if STAGE_RENDERER_DETAILED_PROFILING
                    region_compatibility_ticks += TICKS_DISTANCE(
                        region_compatibility_start, TICKS_READ());
#endif
                    break;
                }
#if STAGE_RENDERER_DETAILED_PROFILING
                region_compatibility_ticks += TICKS_DISTANCE(
                    region_compatibility_start, TICKS_READ());
#endif
            }
#if STAGE_RENDERER_DETAILED_PROFILING
            {
                uint32_t region_pass_ticks = TICKS_DISTANCE(
                    region_pass_start, TICKS_READ());
                static_stats.region_compatibility_us +=
                    region_compatibility_ticks;
                static_stats.region_lookahead_us +=
                    region_pass_ticks > region_compatibility_ticks
                    ? region_pass_ticks - region_compatibility_ticks : 0u;
            }
#endif

 #if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_REGION_BEFORE,
                iteration, (uint8_t)page, (uint8_t)palette_bank,
                (uint8_t)u, (uint8_t)v, 0, 0);
 #endif
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
            static_stats.region_planner_invocations++;
#endif
            if (!region_builder_valid ||
                !stage_texture_region_builder_finish(
                    &region_builder, &upload_region)) {
                stage_texture_region_make_single(&tile_source, &upload_region);
            }
#if STAGE_RENDERER_DETAILED_PROFILING
            uint32_t texture_submission_start = TICKS_READ();
#endif
            stage_ci4_descriptor_t upload_descriptor;
            if (!stage_ci4_descriptor_build(
                    &upload_descriptor, (uint8_t)palette_slot, 0,
                    upload_region.u, upload_region.v, upload_region.width,
                    upload_region.height)) {
                stage_texture_region_make_single(&tile_source, &upload_region);
                if (!stage_ci4_descriptor_build(
                        &upload_descriptor, (uint8_t)palette_slot, 0,
                        upload_region.u, upload_region.v,
                        upload_region.width, upload_region.height)) {
#if STAGE_RENDERER_DETAILED_PROFILING
                    static_stats.texture_submission_us += TICKS_DISTANCE(
                        texture_submission_start, TICKS_READ());
#endif
                    continue;
                }
            }
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_REGION_AFTER,
                iteration, (uint8_t)upload_region.page,
                (uint8_t)palette_bank, (uint8_t)u, (uint8_t)v,
                upload_region.width, upload_region.height);
#endif
            if (submit_static_submissions) {
                /* Construct the source surface only for an actual upload.
                 * STG0 already stores CI4 with the first pixel in the high
                 * nibble. */
                surface_t page_surface = surface_make(
                    (void *)page_data, FMT_CI4,
                    STG0_TEXTURE_PAGE_WIDTH, STG0_TEXTURE_PAGE_HEIGHT,
                    STG0_TEXTURE_PAGE_WIDTH / 2);
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
                stage_integrity_check(
                    renderer, STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_BEFORE,
                    iteration, (uint8_t)upload_region.page,
                    (uint8_t)palette_bank, (uint8_t)u, (uint8_t)v,
                    upload_region.width, upload_region.height);
#endif
                rdpq_tex_upload_sub(TILE0, &page_surface,
                    &(rdpq_texparms_t){ .palette = palette_slot },
                    (int)upload_region.u, (int)upload_region.v,
                    (int)upload_region.u + upload_region.width,
                    (int)upload_region.v + upload_region.height);
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
                stage_integrity_check(
                    renderer, STAGE_RENDERER_INTEGRITY_CHECK_TEXTURE_AFTER,
                    iteration, (uint8_t)upload_region.page,
                    (uint8_t)palette_bank, (uint8_t)u, (uint8_t)v,
                    upload_region.width, upload_region.height);
#endif
            }
#if STAGE_RENDERER_DETAILED_PROFILING
            static_stats.texture_submission_us += TICKS_DISTANCE(
                texture_submission_start, TICKS_READ());
#endif
            resident_region = upload_region;
            resident_region_valid = true;
            resident_descriptor = upload_descriptor;
            resident_descriptor_valid = true;
#if STAGE_RECTANGLE_MERGING
            resident_region_serial++;
#endif
#if STAGE_RENDERER_FRAME_PROFILING
            {
                uint32_t upload_bytes =
                    stage_texture_region_bytes(&upload_region);
                static_stats.logical_texture_uploads++;
                static_stats.logical_texture_upload_bytes += upload_bytes;
                if (submit_static_submissions) {
                    static_stats.texture_uploads++;
                    static_stats.texture_upload_bytes += upload_bytes;
                    static_stats.texture_source_changes++;
                }
                static_stats.logical_texture_source_changes++;
            }
#endif
            if (static_palette_cache_ptr) {
                static_palette_cache_ptr->tile0_palette = (uint8_t)palette_slot;
                static_palette_cache_ptr->tile0_valid = true;
            }
        } else {
#if STAGE_RENDERER_FRAME_PROFILING
            static_stats.texture_residency_hits++;
            static_stats.logical_texture_residency_hits++;
#endif
        }

#if STAGE_RECTANGLE_MERGING
        merge_tile.resident_region_serial = resident_region_serial;
        merge_tile.resident_tmem_pitch = resident_descriptor.tmem_pitch;
#endif

        /* TLUT uploads affect the palette region, not the resident CI4
         * source region.  Rebind before every tile whose palette differs. */
        if (static_palette_cache_ptr &&
            (!static_palette_cache_ptr->tile0_valid ||
             static_palette_cache_ptr->tile0_palette != (uint8_t)palette_slot)) {
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_REBIND_BEFORE,
                iteration, (uint8_t)resident_region.page,
                (uint8_t)palette_bank, (uint8_t)u, (uint8_t)v,
                resident_region.width, resident_region.height);
#endif
            if (submit_static_submissions) {
                if (resident_descriptor_valid) {
#if STAGE_RENDERER_DETAILED_PROFILING
                    uint32_t palette_submission_start = TICKS_READ();
#endif
                    stage_rebind_ci4_palette(&resident_descriptor,
                                             (uint8_t)palette_slot);
#if STAGE_RENDERER_DETAILED_PROFILING
                    static_stats.palette_submission_us += TICKS_DISTANCE(
                        palette_submission_start, TICKS_READ());
#endif
                }
            }
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
            stage_integrity_check(
                renderer, STAGE_RENDERER_INTEGRITY_CHECK_REBIND_AFTER,
                iteration, (uint8_t)resident_region.page,
                (uint8_t)palette_bank, (uint8_t)u, (uint8_t)v,
                resident_region.width, resident_region.height);
#endif
            static_palette_cache_ptr->tile0_palette = (uint8_t)palette_slot;
            static_palette_cache_ptr->tile0_valid = true;
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
            static_stats.palette_rebindings++;
#endif
        }
        if (tile->semitransparent != additive_blender_enabled) {
            if (submit_static_submissions) {
                stage_set_indexed_blend_state(
                    renderer,
                    tile->semitransparent,
                    stage_glass_half_strength_for_asset(renderer),
                    stage_glass_standard_alpha_for_tile(renderer, tile));
            }
            additive_blender_enabled = tile->semitransparent;
        }
#if STAGE_RECTANGLE_MERGING
        if (!merge_with_pending) {
            stage_rectangle_merge_begin(&pending_rectangle, &merge_tile);
        }
#else
#if STAGE_RENDERER_DETAILED_PROFILING
        uint32_t rectangle_submission_start = TICKS_READ();
#endif
        if (submit_static_submissions) {
            stage_core_override_diagnostic_note_static_submission(
                (uint8_t)phase, tile->sequence, tile->world_x, tile->world_y,
                screen_x, screen_y, tile->ordering_lane,
                (uint8_t)resident_region.page, (uint8_t)resident_region.u,
                (uint8_t)resident_region.v, resident_region.width,
                resident_region.height);
            rdpq_texture_rectangle(
                TILE0, screen_x, screen_y, screen_x + 16, screen_y + 16,
                (int)u, (int)v);
        }
#if STAGE_RENDERER_DETAILED_PROFILING
        static_stats.rectangle_submission_us += TICKS_DISTANCE(
            rectangle_submission_start, TICKS_READ());
#endif
#if STAGE_RENDERER_FRAME_PROFILING
        if (submit_static_submissions) {
            static_stats.draw_commands++;
        }
#endif
#endif
#if STAGE_RENDERER_FRAME_PROFILING
        static_stats.logical_draw_commands++;
#endif
    }

    while (lane_boundary_cursor < lane_boundary_count &&
           lane_boundary_iterations[lane_boundary_cursor] == iteration_end) {
#if STAGE_RECTANGLE_MERGING
        stage_flush_pending_rectangle(
            &pending_rectangle, &static_stats, submit_static_submissions);
#endif
        lane_boundary_callback(lane_boundary_lanes[lane_boundary_cursor],
                               lane_boundary_context);
        lane_boundary_cursor++;
    }

    if (renderer->dynamic_effects_active &&
        dynamic_cursor < renderer->dynamic_effect_tile_count) {
        while (dynamic_cursor < renderer->dynamic_effect_tile_count &&
               renderer->dynamic_effect_tiles[dynamic_cursor].render_phase !=
                   phase) {
            dynamic_cursor++;
        }
        if (dynamic_cursor < renderer->dynamic_effect_tile_count) {
#if STAGE_RECTANGLE_MERGING
            stage_flush_pending_rectangle(
                &pending_rectangle, &static_stats,
                submit_static_submissions);
#endif
#if STAGE_RENDERER_FRAME_PROFILING
            uint32_t dynamic_run_start_ticks = TICKS_READ();
#endif
            uint32_t dynamic_tiles_drawn = draw_stage_tiles(
                renderer, phase, renderer->config.world_x,
                renderer->config.world_y, true, NULL, false,
                dynamic_palette_cache_ptr, &dynamic_stats, NULL, 0, NULL,
                &renderer->dynamic_effect_tiles[dynamic_cursor],
                renderer->dynamic_effect_tile_count - dynamic_cursor);
#if STAGE_RENDERER_FRAME_PROFILING
            dynamic_us += TICKS_TO_US(TICKS_DISTANCE(
                dynamic_run_start_ticks, TICKS_READ()));
#endif
            if (dynamic_tiles_drawn != 0) {
                resident_region_valid = false;
                resident_descriptor_valid = false;
                if (!static_palette_cache_ptr) {
                    last_palette_bank = -1;
                }
            }
            dynamic_cursor = renderer->dynamic_effect_tile_count;
        }
    }

#if STAGE_RECTANGLE_MERGING
    stage_flush_pending_rectangle(
        &pending_rectangle, &static_stats, submit_static_submissions);
#endif

    if (additive_blender_enabled && submit_static_submissions) {
        stage_set_indexed_blend_state(renderer, false, false, false);
    }

 #if STAGE_RENDERER_FRAME_PROFILING
    static_us = TICKS_TO_US(TICKS_DISTANCE(draw_start, TICKS_READ()));
    static_stats.region_lookahead_us = TICKS_TO_US(
        static_stats.region_lookahead_us);
    static_stats.region_compatibility_us = TICKS_TO_US(
        static_stats.region_compatibility_us);
    static_stats.texture_submission_us = TICKS_TO_US(
        static_stats.texture_submission_us);
    static_stats.palette_submission_us = TICKS_TO_US(
        static_stats.palette_submission_us);
    static_stats.rectangle_submission_us = TICKS_TO_US(
        static_stats.rectangle_submission_us);
    {
        uint32_t accounted_us = visibility_rebuild_us +
            static_stats.region_lookahead_us +
            static_stats.region_compatibility_us +
            static_stats.texture_submission_us +
            static_stats.palette_submission_us +
            static_stats.rectangle_submission_us;
        /* The residual is the non-submission static CPU work: candidate
         * traversal, exact preparation, state setup and uninstrumented API
         * overhead.  It is intentionally derived so timing buckets do not
         * overlap or double-count. */
        static_stats.static_traversal_prepare_us = static_us > accounted_us
            ? static_us - accounted_us : 0u;
    }
 #endif

    visible_count += dynamic_stats.visible_tiles;
    semitransparent_count += dynamic_stats.semitransparent_tiles;
    palette_count += dynamic_stats.palette_uploads;

#if STAGE_RENDERER_STATIC_ISOLATION_DIAGNOSTIC
    if (!submit_static_submissions && renderer->dynamic_effect_tile_count == 0) {
        /* Leave a known indexed state for the next renderer without making
         * the static diagnostic path submit any tile, TLUT, or rectangle. */
        rdpq_set_mode_standard();
        rdpq_mode_tlut(TLUT_RGBA16);
        rdpq_mode_alphacompare(1);
    }
#endif

    renderer->visible_tile_count = (uint16_t)visible_count;
    renderer->semitransparent_tile_count = (uint16_t)semitransparent_count;
    if (dynamic_palette_cache_ptr) {
        palette_count = static_stats.palette_uploads +
            dynamic_stats.palette_uploads;
    }
    renderer->used_palette_count = (uint16_t)palette_count;
#if STAGE_RENDERER_FRAME_PROFILING
    {
        const stage_draw_stats_t empty_stats = { 0 };
        stage_renderer_profile_record_phase(
            renderer, phase, &static_stats, &empty_stats,
            TICKS_TO_US(TICKS_DISTANCE(draw_start, TICKS_READ())),
            &static_stats, &dynamic_stats, static_us, dynamic_us,
            frame_duration_us);
    }
#endif
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(renderer, STAGE_RENDERER_INTEGRITY_CHECK_DRAW_AFTER);
#endif
    return;
}
#else
    stage_draw_stats_t cached_stats = { 0 };
    stage_draw_stats_t reference_stats = { 0 };
    uint32_t draw_start = TICKS_READ();
    if (phase == STAGE_RENDER_PHASE_PRE_PLAYER &&
        !renderer->dynamic_effects_active &&
        !renderer->layer_transforms_nonidentity &&
        !renderer->chunk_cache_bypassed) {
        stage_chunk_update_working_set(renderer);
    }
    stage_tlut_cache_t palette_cache;
    stage_tlut_fallback_reason_t palette_fallback_reason;
    const bool use_palette_cache = stage_tlut_cache_begin(
        renderer, &palette_cache, &palette_fallback_reason);
    stage_tlut_cache_t *palette_cache_ptr = use_palette_cache
        ? &palette_cache : NULL;

    if (!use_palette_cache) {
        stage_report_tlut_fallback(&reference_stats, palette_fallback_reason);
    }
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    const uint16_t visible_ready_chunks =
        stage_chunk_visible_ready_count(renderer);
    const bool has_visible_ready = visible_ready_chunks != 0 &&
        !renderer->dynamic_effects_active &&
        !renderer->layer_transforms_nonidentity &&
        !renderer->chunk_cache_bypassed;
#if STAGE_RUNTIME_DIAGNOSTICS
    renderer->frame_diag.visible_ready_chunks = visible_ready_chunks;
#endif
#endif

    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    if (phase == STAGE_RENDER_PHASE_PRE_PLAYER && has_visible_ready) {
        rdpq_mode_tlut(TLUT_NONE);
        uint32_t cached_draw_start = TICKS_READ();
        /* The cached surfaces must be sampled without CI4/TLUT mode. */
        for (uint16_t index = 0;
             index < renderer->chunk_cache.capacity; index++) {
            stage_chunk_record_t *record =
                &renderer->chunk_cache.records[index];
            if (record->state == STAGE_CHUNK_READY &&
                stage_chunk_intersects_viewport(renderer, record)) {
                draw_stage_chunk_record(renderer, record, &cached_stats);
            }
        }
        uint32_t cached_draw_end = TICKS_READ();
#if STAGE_RUNTIME_DIAGNOSTICS
        renderer->frame_diag.cached_draw_us = TICKS_TO_US(
            TICKS_DISTANCE(cached_draw_start, cached_draw_end));
#endif
        rdpq_mode_tlut(TLUT_RGBA16);
        uint32_t fallback_start = TICKS_READ();
        draw_stage_tiles(renderer, phase, renderer->config.world_x,
                         renderer->config.world_y, true, NULL, true,
                         palette_cache_ptr, &reference_stats, NULL, 0, NULL,
                         NULL, 0);
        uint32_t fallback_end = TICKS_READ();
#if STAGE_RUNTIME_DIAGNOSTICS
        renderer->frame_diag.fallback_us = TICKS_TO_US(
            TICKS_DISTANCE(fallback_start, fallback_end));
#endif
    } else {
        rdpq_mode_tlut(TLUT_RGBA16);
        uint32_t fallback_start = TICKS_READ();
        draw_stage_tiles(renderer, phase, renderer->config.world_x,
                         renderer->config.world_y, true, NULL, false,
                         palette_cache_ptr, &reference_stats, NULL, 0, NULL,
                         NULL, 0);
        uint32_t fallback_end = TICKS_READ();
#if STAGE_RUNTIME_DIAGNOSTICS
        renderer->frame_diag.fallback_us = TICKS_TO_US(
            TICKS_DISTANCE(fallback_start, fallback_end));
#endif
    }
#else
    rdpq_mode_tlut(TLUT_RGBA16);
    uint32_t fallback_start = TICKS_READ();
    draw_stage_tiles(renderer, phase, renderer->config.world_x,
                     renderer->config.world_y, true, NULL, false,
                     palette_cache_ptr, &reference_stats, NULL, 0, NULL,
                     NULL, 0);
    uint32_t fallback_end = TICKS_READ();
#if STAGE_RUNTIME_DIAGNOSTICS
    renderer->frame_diag.fallback_us = TICKS_TO_US(
        TICKS_DISTANCE(fallback_start, fallback_end));
#endif
#endif

    if (renderer->dynamic_effect_tile_count != 0) {
        rdpq_mode_tlut(TLUT_RGBA16);
        draw_stage_tiles(renderer, phase, renderer->config.world_x,
                         renderer->config.world_y, true, NULL, false,
                         palette_cache_ptr, &reference_stats, NULL, 0, NULL,
                         renderer->dynamic_effect_tiles,
                         renderer->dynamic_effect_tile_count);
    }

    renderer->visible_tile_count = (uint16_t)(
        cached_stats.visible_tiles + reference_stats.visible_tiles);
    renderer->semitransparent_tile_count = (uint16_t)(
        cached_stats.semitransparent_tiles +
        reference_stats.semitransparent_tiles);
    renderer->used_palette_count = (uint16_t)(
        cached_stats.palette_uploads + reference_stats.palette_uploads);

#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0 && \
    STAGE_RUNTIME_DIAGNOSTICS
    if (phase == STAGE_RENDER_PHASE_POST_PLAYER) {
        renderer->frame_diag.fallback_visible_tiles =
            reference_stats.visible_tiles;
        renderer->frame_diag.fallback_texture_uploads =
            reference_stats.texture_uploads;
        renderer->frame_diag.fallback_palette_uploads =
            reference_stats.palette_uploads;
        renderer->frame_diag.fallback_draw_commands =
            reference_stats.draw_commands;
        stage_diag_record_frame(
            renderer,
            &cached_stats,
            &reference_stats,
            TICKS_TO_US(TICKS_DISTANCE(draw_start, TICKS_READ())),
            frame_duration_us);
    }
#endif
#if STAGE_RENDERER_FRAME_PROFILING
    stage_renderer_profile_record_phase(
        renderer, phase, &cached_stats, &reference_stats,
        TICKS_TO_US(TICKS_DISTANCE(draw_start, TICKS_READ())),
        NULL, NULL, 0, 0,
        frame_duration_us);
#endif
#if STAGE_RENDERER_INTEGRITY_DIAGNOSTIC
    stage_integrity_check_plain(renderer, STAGE_RENDERER_INTEGRITY_CHECK_DRAW_AFTER);
#endif
}
#endif

#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0

typedef struct {
    int last_palette_bank;
    uint32_t resident_page;
    uint32_t resident_u;
    uint32_t resident_v;
    bool resident_source_valid;
} stage_glass_span_rdp_state_t;

static void stage_glass_span_rdp_reset(
    stage_renderer_t *renderer, stage_glass_span_rdp_state_t *state)
{
    stage_set_indexed_blend_state(renderer, false, false, false);
    state->last_palette_bank = -1;
    state->resident_page = 0;
    state->resident_u = 0;
    state->resident_v = 0;
    state->resident_source_valid = false;
}

static bool stage_glass_span_emit_opaque_tile(
    stage_renderer_t *renderer, const stage_tile_metadata_t *tile,
    int screen_x, int screen_y, stage_glass_span_rdp_state_t *state)
{
    const stage_asset_t *asset = renderer->asset;
    const uint8_t *page_data = stage_asset_texture_page(asset, tile->page);
    surface_t page_surface;

    if (!page_data || tile->palette_bank >= asset->palette_bank_count) {
        return false;
    }

    if (state->last_palette_bank != tile->palette_bank) {
        rdpq_tex_upload_tlut((uint16_t *)stage_renderer_active_palette_source(
                                  renderer, tile->palette_bank), 0, 16);
        state->last_palette_bank = tile->palette_bank;
    }

    page_surface = surface_make((void *)page_data, FMT_CI4,
                                 STG0_TEXTURE_PAGE_WIDTH,
                                 STG0_TEXTURE_PAGE_HEIGHT,
                                 STG0_TEXTURE_PAGE_WIDTH / 2u);
    if (!state->resident_source_valid ||
        state->resident_page != tile->page ||
        state->resident_u != tile->u || state->resident_v != tile->v) {
        rdpq_tex_upload_sub(TILE0, &page_surface, &(rdpq_texparms_t){
            .palette = 0,
        }, tile->u, tile->v, tile->u + 16, tile->v + 16);
        state->resident_page = tile->page;
        state->resident_u = tile->u;
        state->resident_v = tile->v;
        state->resident_source_valid = true;
    }

    rdpq_texture_rectangle(TILE0, screen_x, screen_y,
                           screen_x + 16, screen_y + 16,
                           tile->u, tile->v);
    return true;
}

static uint16_t stage_glass_span_blend_pixel(uint16_t destination,
                                             uint16_t foreground,
                                             bool semitransparent,
                                             bool stp)
{
    const uint8_t destination_red = (uint8_t)((destination >> 11) & 0x1F);
    const uint8_t destination_green = (uint8_t)((destination >> 6) & 0x1F);
    const uint8_t destination_blue = (uint8_t)((destination >> 1) & 0x1F);
    const uint8_t foreground_red = (uint8_t)((foreground >> 11) & 0x1F);
    const uint8_t foreground_green = (uint8_t)((foreground >> 6) & 0x1F);
    const uint8_t foreground_blue = (uint8_t)((foreground >> 1) & 0x1F);
    const uint8_t red = semitransparent && stp
        ? (destination_red + foreground_red > 31
            ? 31 : destination_red + foreground_red)
        : foreground_red;
    const uint8_t green = semitransparent && stp
        ? (destination_green + foreground_green > 31
            ? 31 : destination_green + foreground_green)
        : foreground_green;
    const uint8_t blue = semitransparent && stp
        ? (destination_blue + foreground_blue > 31
            ? 31 : destination_blue + foreground_blue)
        : foreground_blue;

    return (uint16_t)((red << 11) | (green << 6) | (blue << 1) |
                      (destination & 1));
}

static uint32_t stage_glass_span_sync_rows(
    const surface_t *target, const uint16_t *row_min,
    const uint16_t *row_max, bool invalidate)
{
    uint32_t bytes = 0;
    for (uint32_t y = 0; y < STAGE_RENDERER_VIEWPORT_HEIGHT; y++) {
        if (row_min[y] >= row_max[y]) {
            continue;
        }
        uintptr_t row_start = (uintptr_t)target->buffer +
            y * target->stride + row_min[y] * 2u;
        uintptr_t row_end = (uintptr_t)target->buffer +
            y * target->stride + row_max[y] * 2u;
        uintptr_t aligned_start = row_start & ~(uintptr_t)15u;
        uintptr_t aligned_end = (row_end + 15u) & ~(uintptr_t)15u;
        unsigned long length = (unsigned long)(aligned_end - aligned_start);

        if (invalidate) {
            data_cache_hit_invalidate((volatile void *)aligned_start, length);
        } else {
            data_cache_hit_writeback((volatile void *)aligned_start, length);
        }
        bytes += (uint32_t)length;
    }
    return bytes;
}

static bool stage_glass_span_cpu_batch(
    stage_renderer_t *renderer, const surface_t *target,
    stage_render_phase_t phase, bool indexed_visibility,
    uint32_t iteration_start, uint32_t iteration_end,
    stage_glass_span_metrics_t *metrics)
{
    uint16_t row_min[STAGE_RENDERER_VIEWPORT_HEIGHT];
    uint16_t row_max[STAGE_RENDERER_VIEWPORT_HEIGHT];
    volatile uint16_t *framebuffer = (volatile uint16_t *)target->buffer;
    const uint32_t stride_pixels = target->stride / 2u;

    for (uint32_t y = 0; y < STAGE_RENDERER_VIEWPORT_HEIGHT; y++) {
        row_min[y] = STAGE_RENDERER_VIEWPORT_WIDTH;
        row_max[y] = 0;
    }

    for (uint32_t iteration = iteration_start;
         iteration < iteration_end; iteration++) {
        uint32_t index = indexed_visibility
            ? renderer->visible_candidates[iteration] : iteration;
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        stage_glass_span_cache_entry_t *entry;
        int screen_x;
        int screen_y;

        if (tile->render_phase != phase || !tile->semitransparent ||
            !tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
            continue;
        }
        entry = stage_glass_span_find(renderer, tile->page, tile->u, tile->v);
        if (!entry) {
            debugf("stage glass span CPU: missing source cache entry\n");
            return false;
        }
        metrics->tiles++;

        for (uint32_t y = 0; y < 16; y++) {
            int destination_y = screen_y + (int)y;
            if (destination_y < 0 ||
                destination_y >= STAGE_RENDERER_VIEWPORT_HEIGHT) {
                continue;
            }
            for (uint16_t span_index = entry->row_offsets[y];
                 span_index < entry->row_offsets[y + 1u]; span_index++) {
                const stage_glass_span_t *span = &entry->spans[span_index];
                int x0 = screen_x + span->x0;
                int x1 = screen_x + span->x1;
                if (x0 < 0) x0 = 0;
                if (x1 > STAGE_RENDERER_VIEWPORT_WIDTH) {
                    x1 = STAGE_RENDERER_VIEWPORT_WIDTH;
                }
                if (x0 >= x1) {
                    continue;
                }
                if ((uint16_t)x0 < row_min[destination_y]) {
                    row_min[destination_y] = (uint16_t)x0;
                }
                if ((uint16_t)x1 > row_max[destination_y]) {
                    row_max[destination_y] = (uint16_t)x1;
                }
                metrics->spans++;
                metrics->pixels += (uint32_t)(x1 - x0);
            }
        }
    }

    if (metrics->pixels == 0) {
        return true;
    }

    uint32_t invalidate_start = TICKS_READ();
    stage_glass_span_sync_rows(target, row_min, row_max, true);
    uint32_t invalidate_end = TICKS_READ();
    uint32_t cpu_start = TICKS_READ();

    for (uint32_t iteration = iteration_start;
         iteration < iteration_end; iteration++) {
        uint32_t index = indexed_visibility
            ? renderer->visible_candidates[iteration] : iteration;
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        stage_glass_span_cache_entry_t *entry;
        int screen_x;
        int screen_y;

        if (tile->render_phase != phase || !tile->semitransparent ||
            !tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
            continue;
        }
        entry = stage_glass_span_find(renderer, tile->page, tile->u, tile->v);
        const uint16_t *palette = stage_renderer_active_palette_source(
            renderer, tile->palette_bank);

        for (uint32_t y = 0; y < 16; y++) {
            int destination_y = screen_y + (int)y;
            if (destination_y < 0 ||
                destination_y >= STAGE_RENDERER_VIEWPORT_HEIGHT) {
                continue;
            }
            for (uint16_t span_index = entry->row_offsets[y];
                 span_index < entry->row_offsets[y + 1u]; span_index++) {
                const stage_glass_span_t *span = &entry->spans[span_index];
                int source_x0 = span->x0;
                int source_x1 = span->x1;
                int destination_x0 = screen_x + source_x0;
                int destination_x1 = screen_x + source_x1;
                if (destination_x0 < 0) {
                    source_x0 -= destination_x0;
                    destination_x0 = 0;
                }
                if (destination_x1 > STAGE_RENDERER_VIEWPORT_WIDTH) {
                    source_x1 -= destination_x1 - STAGE_RENDERER_VIEWPORT_WIDTH;
                    destination_x1 = STAGE_RENDERER_VIEWPORT_WIDTH;
                }
                for (int destination_x = destination_x0;
                     destination_x < destination_x1; destination_x++) {
                    uint8_t source_index = entry->indices[
                        y * 16u + (uint32_t)(source_x0 +
                                             destination_x - destination_x0)];
                    uint16_t ps1_word = stage_asset_palette_word(
                        renderer->asset, tile->palette_bank, source_index);
                    uint16_t destination = framebuffer[
                        destination_y * stride_pixels + destination_x];
                    framebuffer[destination_y * stride_pixels + destination_x] =
                        stage_glass_span_blend_pixel(
                            destination, palette[source_index],
                            tile->semitransparent,
                            (ps1_word & 0x8000u) != 0);
                }
            }
        }
    }

    uint32_t cpu_end = TICKS_READ();
    uint32_t writeback_start = TICKS_READ();
    stage_glass_span_sync_rows(target, row_min, row_max, false);
    uint32_t writeback_end = TICKS_READ();
    metrics->cpu_us += TICKS_TO_US(TICKS_DISTANCE(cpu_start, cpu_end));
    metrics->cache_sync_us += TICKS_TO_US(
        TICKS_DISTANCE(invalidate_start, invalidate_end) +
        TICKS_DISTANCE(writeback_start, writeback_end));
    return true;
}

static const stage_tile_metadata_t *stage_glass_span_candidate(
    stage_renderer_t *renderer, bool indexed_visibility, uint32_t iteration)
{
    uint32_t index = indexed_visibility
        ? renderer->visible_candidates[iteration] : iteration;
    return &renderer->cached_tiles[index];
}

static bool stage_glass_span_tile_visible(stage_renderer_t *renderer,
                                          const stage_tile_metadata_t *tile)
{
    int screen_x;
    int screen_y;
    return tile_screen_position(renderer, tile, &screen_x, &screen_y);
}

static void stage_renderer_draw_phase_span_cpu_diagnostic(
    stage_renderer_t *renderer, stage_render_phase_t phase)
{
    const surface_t *target = rdpq_get_attached();
    stage_glass_span_rdp_state_t rdp_state;
    stage_glass_span_metrics_t metrics = { 0 };
    const bool indexed_visibility = prepare_visible_candidates(renderer);
    const uint32_t iteration_count = indexed_visibility
        ? renderer->visible_candidate_count : renderer->cached_tile_count;
    uint32_t phase_start;

    if (!rdpq_is_attached() || !target ||
        surface_get_format(target) != FMT_RGBA16) {
        debugf("stage glass span CPU: active RGBA16 attachment unavailable; "
               "diagnostic stopped\n");
        return;
    }

    /* Cached RGBA16 strips are intentionally bypassed here. They cannot be
     * interleaved with CPU read-modify-write batches without changing the
     * preserved tile ordering. */
    stage_glass_span_rdp_reset(renderer, &rdp_state);
    phase_start = TICKS_READ();

    for (uint32_t iteration = 0; iteration < iteration_count;) {
        const stage_tile_metadata_t *tile = stage_glass_span_candidate(
            renderer, indexed_visibility, iteration);
        int screen_x;
        int screen_y;

        if (tile->render_phase != phase ||
            !stage_glass_span_tile_visible(renderer, tile)) {
            iteration++;
            continue;
        }
        tile_screen_position(renderer, tile, &screen_x, &screen_y);

        if (!tile->semitransparent) {
            if (!stage_glass_span_emit_opaque_tile(
                    renderer, tile, screen_x, screen_y, &rdp_state)) {
                debugf("stage glass span CPU: opaque tile emission failed\n");
                return;
            }
            iteration++;
            continue;
        }

        uint32_t batch_start = iteration;
        uint32_t batch_end = iteration;
        while (batch_end < iteration_count) {
            const stage_tile_metadata_t *next = stage_glass_span_candidate(
                renderer, indexed_visibility, batch_end);
            if (next->render_phase != phase ||
                !stage_glass_span_tile_visible(renderer, next)) {
                batch_end++;
                continue;
            }
            if (!next->semitransparent) {
                break;
            }
            batch_end++;
        }

        uint32_t wait_start = TICKS_READ();
        stage_renderer_sync_wait(renderer, true);
        metrics.rdp_wait_us += TICKS_TO_US(
            TICKS_DISTANCE(wait_start, TICKS_READ()));
        metrics.batches++;
        if (!stage_glass_span_cpu_batch(
                renderer, target, phase, indexed_visibility,
                batch_start, batch_end, &metrics)) {
            rdpq_attach(target, NULL);
            stage_glass_span_rdp_reset(renderer, &rdp_state);
            debugf("stage glass span CPU: batch aborted; diagnostic stopped\n");
            return;
        }
        rdpq_attach(target, NULL);
        stage_glass_span_rdp_reset(renderer, &rdp_state);
        iteration = batch_end;
    }

    /* Include trailing opaque RDP work in the diagnostic phase measurement. */
    stage_renderer_sync_wait(renderer, false);
    debugf("stage glass span CPU: phase=%s total_us=%u rdp_wait_us=%u "
           "cache_sync_us=%u cpu_us=%u batches=%u tiles=%u spans=%u "
           "pixels=%u cache_bypassed=1\n",
           phase == STAGE_RENDER_PHASE_PRE_PLAYER ? "pre" : "post",
           (unsigned)TICKS_TO_US(TICKS_DISTANCE(phase_start, TICKS_READ())),
           (unsigned)metrics.rdp_wait_us,
           (unsigned)metrics.cache_sync_us,
           (unsigned)metrics.cpu_us,
           (unsigned)metrics.batches,
           (unsigned)metrics.tiles,
           (unsigned)metrics.spans,
           (unsigned)metrics.pixels);
}

#endif

void stage_renderer_draw_phase(stage_renderer_t *renderer,
                               stage_render_phase_t phase)
{
    stage_renderer_draw_phase_with_lane_boundaries(
        renderer, phase, NULL, NULL);
}

void stage_renderer_draw_phase_with_lane_boundaries(
    stage_renderer_t *renderer, stage_render_phase_t phase,
    stage_renderer_lane_boundary_callback_t callback, void *context)
{
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    if (!renderer || renderer->glass_blend_mode !=
            STAGE_GLASS_BLEND_MODE_CPU_SATURATED || callback ||
            renderer->dynamic_effect_tile_count != 0) {
#else
    if (callback || (renderer && renderer->dynamic_effect_tile_count != 0)) {
#endif
        /* The span diagnostic owns a static metadata walk.  Once a mutable
         * effect exists, use the normal indexed path so overridden static
         * tiles and their fixed replacement entries are both honored.  Lane
         * hooks likewise require the normal ordered traversal. */
        stage_renderer_draw_internal(renderer, phase, 0, callback, context);
    } else {
        stage_renderer_draw_phase_span_cpu_diagnostic(renderer, phase);
    }
#else
    stage_renderer_draw_internal(renderer, phase, 0, callback, context);
#endif
}

void stage_renderer_draw_silhouette_target(
    stage_renderer_t *renderer, const stage_flash_target_t *target)
{
    const stage_asset_t *asset;
    uint16_t flash_palette[16] __attribute__((aligned(8)));
    surface_t page_surface;
    int target_right;
    int target_bottom;
    bool flash_palette_uploaded = false;
    const uint16_t flash_white = 0xFFFFu;

    if (!renderer || !renderer->initialized || !target ||
        target->width == 0 || target->height == 0 ||
        target->layer >= STG0_LAYER_COUNT) {
        return;
    }

    asset = renderer->asset;
    if (!asset) {
        return;
    }
    target_right = target->world_x + target->width;
    target_bottom = target->world_y + target->height;

    rdpq_mode_push();
    rdpq_set_mode_standard();
    /* Do not inherit any shade/primitive modulation or framebuffer blend from
     * the stage draw.  Every visible CI4 pixel must replace the destination
     * with its exact TLUT color at full opacity. */
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    rdpq_mode_blender(0);
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);

    page_surface = surface_make(NULL, FMT_CI4, STG0_TEXTURE_PAGE_WIDTH,
                                STG0_TEXTURE_PAGE_HEIGHT,
                                STG0_TEXTURE_PAGE_WIDTH / 2);
    for (uint32_t index = 0; index < renderer->cached_tile_count; index++) {
        const stage_tile_metadata_t *tile = &renderer->cached_tiles[index];
        const uint8_t *page_data;
        int crop_left;
        int crop_top;
        int crop_right;
        int crop_bottom;
        int screen_x;
        int screen_y;

        if (tile->layer != target->layer ||
            tile->world_x >= target_right || tile->world_y >= target_bottom ||
            tile->world_x + 16 <= target->world_x ||
            tile->world_y + 16 <= target->world_y ||
            stage_asset_world_tile_is_overridden(
                asset, tile->layer, (uint32_t)tile->world_x / 16u,
                (uint32_t)tile->world_y / 16u)) {
            continue;
        }

        page_data = stage_asset_texture_page(asset, tile->page);
        if (!page_data) {
            continue;
        }
        crop_left = target->world_x > tile->world_x
            ? target->world_x - tile->world_x : 0;
        crop_top = target->world_y > tile->world_y
            ? target->world_y - tile->world_y : 0;
        crop_right = target_right < tile->world_x + 16
            ? target_right - tile->world_x : 16;
        crop_bottom = target_bottom < tile->world_y + 16
            ? target_bottom - tile->world_y : 16;
        if (crop_left >= crop_right || crop_top >= crop_bottom) {
            continue;
        }

        page_surface.buffer = (void *)page_data;
        /* Replace every visible indexed pixel in this object region with
         * opaque white. Palette index zero is the validated transparent entry
         * and remains transparent, preserving the original sprite silhouette. */
        if (!flash_palette_uploaded) {
            flash_palette[0] = 0x0000u;
            for (int palette_index = 1; palette_index < 16; palette_index++) {
                flash_palette[palette_index] = flash_white;
            }
            rdpq_tex_upload_tlut(flash_palette, 0, 16);
            flash_palette_uploaded = true;
        }
        rdpq_tex_upload_sub(TILE0, &page_surface, &(rdpq_texparms_t){
            .palette = 0,
        }, tile->u, tile->v, tile->u + 16, tile->v + 16);
        if (!tile_screen_position(renderer, tile, &screen_x, &screen_y)) {
            /* The target is world-space, but its visual layer may use a
             * different camera transform.  The crop remains in tile-local
             * source pixels and only the destination origin is transformed. */
            continue;
        }
        rdpq_texture_rectangle(
            TILE0, screen_x + crop_left, screen_y + crop_top,
            screen_x + crop_right, screen_y + crop_bottom,
            tile->u + crop_left, tile->v + crop_top);
    }
    rdpq_mode_pop();
}

void stage_renderer_draw(stage_renderer_t *renderer)
{
    stage_renderer_draw_phase(renderer, STAGE_RENDER_PHASE_PRE_PLAYER);
    stage_renderer_draw_phase(renderer, STAGE_RENDER_PHASE_POST_PLAYER);
}

#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING || \
    STAGE_RENDERER_DIAGNOSTIC_PATH
void stage_renderer_draw_phase_diagnostic(stage_renderer_t *renderer,
                                          stage_render_phase_t phase,
                                          uint32_t frame_duration_us)
{
    stage_renderer_draw_phase_diagnostic_with_lane_boundaries(
        renderer, phase, frame_duration_us, NULL, NULL);
}

void stage_renderer_draw_phase_diagnostic_with_lane_boundaries(
    stage_renderer_t *renderer, stage_render_phase_t phase,
    uint32_t frame_duration_us,
    stage_renderer_lane_boundary_callback_t callback, void *context)
{
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
#if STAGE_GLASS_BLEND_DIAGNOSTIC
    if (!renderer || renderer->glass_blend_mode !=
            STAGE_GLASS_BLEND_MODE_CPU_SATURATED || callback ||
            renderer->dynamic_effect_tile_count != 0) {
#else
    if (callback || (renderer && renderer->dynamic_effect_tile_count != 0)) {
#endif
        stage_renderer_draw_internal(
            renderer, phase, frame_duration_us, callback, context);
    } else {
        (void)frame_duration_us;
        stage_renderer_draw_phase_span_cpu_diagnostic(renderer, phase);
    }
#else
    stage_renderer_draw_internal(
        renderer, phase, frame_duration_us, callback, context);
#endif
}

void stage_renderer_draw_diagnostic(stage_renderer_t *renderer,
                                    uint32_t frame_duration_us)
{
    stage_renderer_draw_phase_diagnostic(
        renderer, STAGE_RENDER_PHASE_PRE_PLAYER, 0);
    stage_renderer_draw_phase_diagnostic(
        renderer, STAGE_RENDER_PHASE_POST_PLAYER, frame_duration_us);
}
#endif

void stage_renderer_set_glass_blend_half_strength(stage_renderer_t *renderer,
                                                   bool half_strength)
{
    if (!renderer) {
        return;
    }
    renderer->glass_blend_half_strength = half_strength;
}

bool stage_renderer_get_glass_blend_half_strength(
    const stage_renderer_t *renderer)
{
    return renderer && renderer->glass_blend_half_strength;
}

const char *stage_renderer_glass_blend_variant_name(
    const stage_renderer_t *renderer)
{
    return stage_renderer_get_glass_blend_half_strength(renderer)
        ? "half-strength-additive" : "full-strength-additive";
}

#if STAGE_GLASS_BLEND_DIAGNOSTIC
void stage_renderer_set_glass_blend_mode(
    stage_renderer_t *renderer, stage_glass_blend_mode_t mode)
{
    if (!renderer || mode >= STAGE_GLASS_BLEND_MODE_COUNT) {
        return;
    }
    renderer->glass_blend_mode = mode;
    renderer->glass_blend_half_strength =
        mode == STAGE_GLASS_BLEND_MODE_HALF_ADDITIVE;
}

stage_glass_blend_mode_t stage_renderer_get_glass_blend_mode(
    const stage_renderer_t *renderer)
{
    return renderer ? renderer->glass_blend_mode
                    : STAGE_GLASS_BLEND_MODE_HALF_ADDITIVE;
}

const char *stage_renderer_glass_blend_mode_name(
    stage_glass_blend_mode_t mode)
{
    static const char *const names[] = {
        "half additive",
        "full additive (control)",
        "standard alpha",
        "combiner average",
        "CPU saturated PS1",
    };
    return mode < STAGE_GLASS_BLEND_MODE_COUNT ? names[mode] : "unknown";
}

void stage_renderer_set_glass_blend_opacity(
    stage_renderer_t *renderer, uint8_t opacity)
{
    if (renderer) {
        renderer->glass_blend_opacity = opacity;
    }
}

uint8_t stage_renderer_get_glass_blend_opacity(
    const stage_renderer_t *renderer)
{
    return renderer ? renderer->glass_blend_opacity : 128u;
}

void stage_renderer_adjust_glass_source_brightness(
    stage_renderer_t *renderer, int8_t delta)
{
    if (!renderer) {
        return;
    }
    int value = (int)renderer->glass_source_brightness + delta;
    if (value < 32) value = 32;
    if (value > 255) value = 255;
    renderer->glass_source_brightness = (uint8_t)value;
}

void stage_renderer_cycle_glass_source_tint(
    stage_renderer_t *renderer, int8_t delta)
{
    if (!renderer) {
        return;
    }
    int value = (int)renderer->glass_source_tint_index + delta;
    if (value < 0) value = 4;
    if (value > 4) value = 0;
    renderer->glass_source_tint_index = (uint8_t)value;
}

uint8_t stage_renderer_get_glass_source_brightness(
    const stage_renderer_t *renderer)
{
    return renderer ? renderer->glass_source_brightness : 255u;
}

const char *stage_renderer_get_glass_source_tint_name(
    const stage_renderer_t *renderer)
{
    static const char *const names[] = {
        "white", "warm", "cyan", "red", "green",
    };
    const uint8_t index = renderer ? renderer->glass_source_tint_index : 0u;
    return names[index < 5u ? index : 0u];
}

bool stage_renderer_glass_cpu_reference_available(
    const stage_renderer_t *renderer)
{
    (void)renderer;
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
    return true;
#else
    return false;
#endif
}
#endif

void stage_renderer_shutdown(stage_renderer_t *renderer)
{
    if (!renderer) {
        return;
    }

    /* Fence all renderer commands before releasing metadata or returning to
     * the caller that owns the stage asset.  This also covers the fallback
     * path where the chunk record pool was never allocated. */
    stage_renderer_sync_wait(renderer, false);
#if STAGE_CHUNK_CACHE_EXPERIMENTAL && STAGE_SUBSTAGE == 0
    stage_chunk_cache_shutdown(renderer);
#endif
#if STAGE_GLASS_SPAN_CPU_DIAGNOSTIC && STAGE_SUBSTAGE == 0
    stage_glass_span_cache_shutdown(renderer);
#endif
    release_spatial_visibility_index(renderer);
    if (renderer->cached_tiles) {
        free(renderer->cached_tiles);
    }
    memset(renderer, 0, sizeof(*renderer));
}
