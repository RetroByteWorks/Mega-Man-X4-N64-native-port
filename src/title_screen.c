#include "title_screen.h"
#include "title_audio.h"

#ifndef STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC
#define STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC 0
#endif

#ifndef STAGE_GLASS_BLEND_DIAGNOSTIC
#define STAGE_GLASS_BLEND_DIAGNOSTIC 0
#endif

#include <libdragon.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "title_animation_debugger.h"
#include "directional_input.h"
#include "hardware_budget_diagnostic.h"

#define TITLE_SCREEN_WIDTH 320
#define TITLE_SCREEN_HEIGHT 240
#define TITLE_SCREEN_FONT_ID 1
#define TITLE_COMMAND_TABLE_PATH "rom:/title/title_command_table.bin"

#ifndef MMX4_STARTUP_CHARACTER
#define MMX4_STARTUP_CHARACTER CHARACTER_NORMAL_X
#endif

static bool title_screen_debug_font_registered;

#define TITLE_TABLE_HEADER_SIZE 52u
#define TITLE_TABLE_RECORD_SIZE 24u
#define TITLE_TABLE_OBJECT_SIZE 16u
#define TITLE_TABLE_QUAD_SIZE 20u
#define TITLE_TABLE_POINT_COUNT 18u
#define TITLE_TABLE_FACET_COUNT 9u

#define TITLE_FLAG_QUAD (1u << 0)
#define TITLE_FLAG_FILTER (1u << 1)
#define TITLE_FLAG_SETTLED_BACKGROUND (1u << 3)
#define TITLE_FLAG_FACETS (1u << 4)
#define TITLE_FLAG_BLACK_CLEAR (1u << 5)

#define TITLE_OP_SPRITE 1u
#define TITLE_OP_FACETS 2u
#define TITLE_OP_PROMPT 3u

#define TITLE_ASSET_SETTLED 0u
#define TITLE_ASSET_MEGAMAN 1u
#define TITLE_ASSET_LOGO_BASE 2u
#define TITLE_ASSET_PALETTE_BASE 10u
#define TITLE_ASSET_FOUR 24u
#define TITLE_ASSET_X_LEFT_BASE 25u
#define TITLE_ASSET_X_RIGHT_BASE 40u
#define TITLE_ASSET_SPARKLE_BASE 55u
#define TITLE_ASSET_PROMPT 63u
#define TITLE_ASSET_X_FACE 65u
#define TITLE_ASSET_X_FLASH_FACE 66u
#define TITLE_ASSET_BACKGROUND 64u

#define TITLE_NONE_U16 0xFFFFu
#define TITLE_APPROVED_PAYLOAD_CRC32 0xEA165421u

#ifndef TITLE_RUNTIME_DIAGNOSTICS
#define TITLE_RUNTIME_DIAGNOSTICS 0
#endif

typedef struct {
    uint8_t *buffer;
    uint32_t size;
    uint16_t frame_count;
    uint16_t input_ready_frame;
    uint16_t record_size;
    uint16_t object_size;
    uint16_t quad_count;
    uint16_t facet_frame_count;
    uint16_t facet_point_count;
    uint16_t facet_count;
    uint32_t records_offset;
    uint32_t objects_offset;
    uint32_t quads_offset;
    uint32_t topology_offset;
    uint32_t points_offset;
    uint32_t payload_crc;
} title_command_table_t;

typedef struct {
    sprite_t *background;
    sprite_t *settled_overlay;
    sprite_t *megaman;
    sprite_t *press_start;
    sprite_t *logo_phase[8];
    sprite_t *palette_phase[14];
    sprite_t *x4_four;
    sprite_t *x4_face;
    sprite_t *x4_flash_face;
    sprite_t *x4_outline_left[15];
    sprite_t *x4_outline_right[15];
    sprite_t *sparkle[8];
} title_resources_t;

static bool title_table_diagnostic_emitted;

static uint16_t title_be16(const uint8_t *data);

#if TITLE_RUNTIME_DIAGNOSTICS
typedef struct {
    bool active;
    bool started;
    uint32_t playback_start_ticks;
    uint32_t frame_begin_ticks;
    uint32_t frame_begin_vblank;
    uint32_t first_vblank;
    uint32_t last_frame;
    uint32_t last_vblank;
    uint32_t queued_updates;
    uint32_t repeated_frames;
    uint32_t skipped_frames;
    uint32_t same_vblank_updates;
    uint32_t total_update_us;
    uint32_t min_update_us;
    uint32_t max_update_us;
    uint32_t display_wait_total_us;
    uint32_t display_wait_max_us;
    uint32_t display_wait_us;
} title_runtime_diagnostic_t;

static title_runtime_diagnostic_t title_runtime_diagnostic = {
    .min_update_us = 0xFFFFFFFFu,
};

static const char *title_diag_interval(uint32_t frame)
{
    if (frame <= 43u) {
        return "opening_white_quad";
    }
    if (frame <= 91u) {
        return "megaman_transformation";
    }
    if (frame >= 193u && frame <= 242u) {
        return "continuous_white_x_convergence";
    }
    if (frame >= 243u && frame <= 247u) {
        return "final_x_flash_number_4";
    }
    if (frame >= 248u && frame <= 259u) {
        return "sparkle";
    }
    if (frame >= 260u && frame <= 353u) {
        return "outline_palette_transition";
    }
    return NULL;
}

static void title_diag_begin_frame(uint32_t frame, const uint8_t *record)
{
    title_runtime_diagnostic_t *diag = &title_runtime_diagnostic;
    const char *interval = title_diag_interval(frame);
    uint32_t now = TICKS_READ();
    uint32_t vblank = mmx4_display_vblank_count();
    uint32_t elapsed_us = 0;
    uint32_t update_us = 0;
    uint32_t command_delta = 1;
    uint32_t vblank_delta = 0;
    uint16_t filter = (record[0] & TITLE_FLAG_FILTER) ?
        title_be16(record + 6) : TITLE_NONE_U16;

    diag->active = interval != NULL;
    if (!diag->started) {
        diag->started = true;
        diag->playback_start_ticks = now;
        diag->frame_begin_ticks = now;
        diag->frame_begin_vblank = vblank;
        diag->first_vblank = vblank;
        diag->last_frame = frame;
        diag->last_vblank = vblank;
    } else {
        update_us = (uint32_t)TICKS_TO_US(
            TICKS_DISTANCE(diag->frame_begin_ticks, now));
        command_delta = frame - diag->last_frame;
        vblank_delta = vblank - diag->last_vblank;
        if (command_delta == 0u) {
            diag->repeated_frames++;
        } else if (command_delta > 1u) {
            diag->skipped_frames += command_delta - 1u;
        }
        if (vblank == diag->last_vblank) {
            diag->same_vblank_updates++;
        }
        diag->total_update_us += update_us;
        if (update_us < diag->min_update_us) {
            diag->min_update_us = update_us;
        }
        if (update_us > diag->max_update_us) {
            diag->max_update_us = update_us;
        }
        diag->frame_begin_ticks = now;
        diag->frame_begin_vblank = vblank;
        diag->last_frame = frame;
        diag->last_vblank = vblank;
    }
    diag->queued_updates++;
    elapsed_us = (uint32_t)TICKS_TO_US(
        TICKS_DISTANCE(diag->playback_start_ticks, now));
    if (diag->active) {
        debugf("title:diag begin interval=%s command_frame=%u "
               "displayed_frame_counter=%u elapsed_us=%u command_delta=%u "
               "vblank_delta=%u flags=%02X object_count=%u filter=%04X\n",
               interval, (unsigned)frame, (unsigned)vblank,
               (unsigned)elapsed_us, (unsigned)command_delta,
               (unsigned)vblank_delta, (unsigned)record[0],
               (unsigned)record[2], (unsigned)filter);
    }
}

static void title_diag_display_acquired(uint32_t wait_us)
{
    title_runtime_diagnostic_t *diag = &title_runtime_diagnostic;
    if (!diag->active) {
        return;
    }
    diag->display_wait_us = wait_us;
    diag->display_wait_total_us += wait_us;
    if (wait_us > diag->display_wait_max_us) {
        diag->display_wait_max_us = wait_us;
    }
    debugf("title:diag framebuffer_acquired command_frame=%u "
           "displayed_frame_counter=%u display_get_wait_us=%u\n",
           (unsigned)diag->last_frame,
           (unsigned)mmx4_display_vblank_count(), (unsigned)wait_us);
}

static void title_diag_queue_complete(void)
{
    title_runtime_diagnostic_t *diag = &title_runtime_diagnostic;
    uint32_t now;
    uint32_t elapsed_us;
    uint32_t total_us;
    if (!diag->active) {
        return;
    }
    now = TICKS_READ();
    elapsed_us = (uint32_t)TICKS_TO_US(
        TICKS_DISTANCE(diag->playback_start_ticks, now));
    total_us = (uint32_t)TICKS_TO_US(
        TICKS_DISTANCE(diag->frame_begin_ticks, now));
    debugf("title:diag queued command_frame=%u displayed_frame_counter=%u "
           "elapsed_us=%u submit_us=%u display_get_wait_us=%u\n",
           (unsigned)diag->last_frame,
           (unsigned)mmx4_display_vblank_count(), (unsigned)elapsed_us,
           (unsigned)(total_us >= diag->display_wait_us ?
                      total_us - diag->display_wait_us : 0u),
           (unsigned)diag->display_wait_us);
}

static void title_diag_rdp_mode(const char *mode)
{
    if (title_runtime_diagnostic.active) {
        debugf("title:diag rdp command_frame=%u render_mode=%s\n",
               (unsigned)title_runtime_diagnostic.last_frame, mode);
    }
}

static void title_diag_sprite(uint8_t opcode, uint8_t asset, uint8_t palette_kind,
                              uint16_t palette_value, uint8_t order,
                              int16_t source_x, int16_t source_y,
                              int16_t draw_x, int16_t draw_y,
                              uint16_t filter_word, tex_format_t format)
{
    if (title_runtime_diagnostic.active) {
        debugf("title:diag rdp command_frame=%u command_id=%u opcode=SPRITE "
               "asset=%u order=%u source=(%d,%d) draw=(%d,%d) "
               "palette_id=%u palette_value=%04X filter=%04X format=%u\n",
               (unsigned)title_runtime_diagnostic.last_frame, (unsigned)order,
               (unsigned)opcode, (unsigned)order, (int)source_x, (int)source_y,
               (int)draw_x, (int)draw_y, (unsigned)palette_kind,
               (unsigned)palette_value, (unsigned)filter_word, (unsigned)format);
    }
}

static void title_diag_quad(uint8_t quad_index, uint16_t color,
                            const float points[4][2])
{
    if (title_runtime_diagnostic.active) {
        debugf("title:diag rdp command_frame=%u command_id=%u opcode=QUAD "
               "color=%04X v0=(%d,%d) v1=(%d,%d) v2=(%d,%d) v3=(%d,%d)\n",
               (unsigned)title_runtime_diagnostic.last_frame,
               (unsigned)quad_index, (unsigned)color,
               (int)points[0][0], (int)points[0][1], (int)points[1][0],
               (int)points[1][1], (int)points[2][0], (int)points[2][1],
               (int)points[3][0], (int)points[3][1]);
    }
}

static void title_diag_facet(uint8_t facet_index, uint16_t color,
                             const float vertex[4][2])
{
    if (title_runtime_diagnostic.active) {
        debugf("title:diag rdp command_frame=%u command_id=%u opcode=FACET "
               "color=%04X v0=(%d,%d) v1=(%d,%d) v2=(%d,%d) v3=(%d,%d)\n",
               (unsigned)title_runtime_diagnostic.last_frame,
               (unsigned)facet_index, (unsigned)color,
               (int)vertex[0][0], (int)vertex[0][1], (int)vertex[1][0],
               (int)vertex[1][1], (int)vertex[2][0], (int)vertex[2][1],
               (int)vertex[3][0], (int)vertex[3][1]);
    }
}

static void title_diag_summary(uint32_t first_frame, uint32_t last_frame)
{
    title_runtime_diagnostic_t *diag = &title_runtime_diagnostic;
    uint32_t elapsed_us = (uint32_t)TICKS_TO_US(
        TICKS_DISTANCE(diag->playback_start_ticks, TICKS_READ()));
    uint32_t avg_us = diag->queued_updates ?
        diag->total_update_us / diag->queued_updates : 0u;
    uint32_t refresh_millihz =
        (uint32_t)(display_get_refresh_rate() * 1000.0f + 0.5f);
    if (!diag->started) {
        return;
    }
    debugf("title:diag summary coverage=%u..%u updates=%u "
           "displayed_frame_counter=%u..%u elapsed_us=%u "
           "ticks_per_second=%u refresh_millihz=%u "
           "repeated_command_frames=%u skipped_command_frames=%u "
           "same_vblank_updates=%u update_us_avg=%u min=%u max=%u "
           "display_get_wait_us_total=%u max=%u\n",
           (unsigned)first_frame, (unsigned)last_frame,
           (unsigned)diag->queued_updates, (unsigned)diag->first_vblank,
           (unsigned)mmx4_display_vblank_count(), (unsigned)elapsed_us,
           (unsigned)TICKS_PER_SECOND, (unsigned)refresh_millihz,
           (unsigned)diag->repeated_frames, (unsigned)diag->skipped_frames,
           (unsigned)diag->same_vblank_updates, (unsigned)avg_us,
           (unsigned)(diag->min_update_us == 0xFFFFFFFFu ? 0u :
                      diag->min_update_us), (unsigned)diag->max_update_us,
           (unsigned)diag->display_wait_total_us,
           (unsigned)diag->display_wait_max_us);
}
#else
#define title_diag_begin_frame(frame, record) ((void)(frame), (void)(record))
#define title_diag_display_acquired(wait_us) ((void)(wait_us))
#define title_diag_queue_complete() ((void)0)
#define title_diag_summary(first_frame, last_frame) \
    ((void)(first_frame), (void)(last_frame))
#define title_diag_rdp_mode(mode) ((void)(mode))
#define title_diag_sprite(opcode, asset, palette_kind, palette_value, order, \
                          source_x, source_y, draw_x, draw_y, filter_word, format) \
    ((void)(opcode), (void)(asset), (void)(palette_kind), (void)(palette_value), \
     (void)(order), (void)(source_x), (void)(source_y), (void)(draw_x), \
     (void)(draw_y), (void)(filter_word), (void)(format))
#define title_diag_quad(quad_index, color, points) \
    ((void)(quad_index), (void)(color), (void)(points))
#define title_diag_facet(facet_index, color, vertex) \
    ((void)(facet_index), (void)(color), (void)(vertex))
#endif

static uint16_t title_be16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t title_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | data[3];
}

static uint32_t title_crc32(const uint8_t *data, uint32_t size)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t index = 0; index < size; index++) {
        crc ^= data[index];
        for (uint32_t bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320u &
                (uint32_t)-(int32_t)(crc & 1u));
        }
    }
    return ~crc;
}

static bool title_table_range(const title_command_table_t *table,
                              uint32_t offset, uint32_t bytes)
{
    return offset <= table->size && bytes <= table->size - offset;
}

static bool title_table_load(title_command_table_t *table)
{
    int loaded_size = 0;
    uint8_t *buffer;

    memset(table, 0, sizeof(*table));
    buffer = asset_load(TITLE_COMMAND_TABLE_PATH, &loaded_size);
    if (!buffer || loaded_size < (int)TITLE_TABLE_HEADER_SIZE) {
        if (buffer) {
            free(buffer);
        }
        debugf("title: command-table load failed path=%s\n",
               TITLE_COMMAND_TABLE_PATH);
        return false;
    }

    table->buffer = buffer;
    table->size = (uint32_t)loaded_size;
    if (memcmp(buffer, "TXCT", 4) != 0 || title_be16(buffer + 4) != 1u ||
        title_be16(buffer + 6) != TITLE_TABLE_HEADER_SIZE ||
        title_be16(buffer + 16) != TITLE_TABLE_RECORD_SIZE ||
        title_be16(buffer + 18) != TITLE_TABLE_OBJECT_SIZE ||
        title_be16(buffer + 24) != TITLE_TABLE_POINT_COUNT ||
        title_be16(buffer + 26) != TITLE_TABLE_FACET_COUNT) {
        debugf("title: command-table header validation failed\n");
        free(table->buffer);
        memset(table, 0, sizeof(*table));
        return false;
    }

    table->frame_count = title_be16(buffer + 12);
    table->input_ready_frame = title_be16(buffer + 14);
    table->record_size = title_be16(buffer + 16);
    table->object_size = title_be16(buffer + 18);
    table->quad_count = title_be16(buffer + 20);
    table->facet_frame_count = title_be16(buffer + 22);
    table->facet_point_count = title_be16(buffer + 24);
    table->facet_count = title_be16(buffer + 26);
    table->records_offset = title_be32(buffer + 28);
    table->objects_offset = title_be32(buffer + 32);
    table->quads_offset = title_be32(buffer + 36);
    table->topology_offset = title_be32(buffer + 40);
    table->points_offset = title_be32(buffer + 44);
    table->payload_crc = title_be32(buffer + 48);

    if (!table->frame_count ||
        !title_table_range(table, table->records_offset,
                           (uint32_t)table->frame_count * table->record_size) ||
        !title_table_range(table, table->objects_offset, 0) ||
        !title_table_range(table, table->quads_offset,
                           (uint32_t)table->quad_count * TITLE_TABLE_QUAD_SIZE) ||
        !title_table_range(table, table->topology_offset,
                           (uint32_t)table->facet_count * 6u) ||
        !title_table_range(table, table->points_offset,
                           (uint32_t)table->facet_frame_count *
                               table->facet_point_count * 4u) ||
        title_crc32(buffer + TITLE_TABLE_HEADER_SIZE,
                    table->size - TITLE_TABLE_HEADER_SIZE) != table->payload_crc ||
        table->payload_crc != TITLE_APPROVED_PAYLOAD_CRC32) {
        debugf("title: command-table bounds/checksum validation failed\n");
        free(table->buffer);
        memset(table, 0, sizeof(*table));
        return false;
    }

    for (uint32_t frame = 0; frame < table->frame_count; frame++) {
        const uint8_t *record = table->buffer + table->records_offset +
            frame * table->record_size;
        uint32_t object_offset = title_be32(record + 10);
        uint32_t object_bytes = (uint32_t)record[2] * table->object_size;
        if (object_offset < table->objects_offset ||
            object_offset > table->quads_offset ||
            object_bytes > table->quads_offset - object_offset ||
            !title_table_range(table, object_offset, object_bytes)) {
            debugf("title: command-table object bounds failed frame=%u\n",
                   (unsigned)frame);
            free(table->buffer);
            memset(table, 0, sizeof(*table));
            return false;
        }
    }

    if (!title_table_diagnostic_emitted) {
        debugf("title: command-table renderer=TXCT-v1 frames=%u input_ready=%u "
               "bytes=%u data_crc32=%08X native_rdp=triangles+sprites "
               "palette=table-selected draw_order=stream\n",
               (unsigned)table->frame_count, (unsigned)table->input_ready_frame,
               (unsigned)table->size, (unsigned)table->payload_crc);
        debugf("title: command-table crc32 runtime=%08X approved=%08X status=%s\n",
               (unsigned)table->payload_crc,
               (unsigned)TITLE_APPROVED_PAYLOAD_CRC32,
               table->payload_crc == TITLE_APPROVED_PAYLOAD_CRC32 ?
                   "PASS" : "FAIL");
        title_table_diagnostic_emitted = true;
    }
    return true;
}

static void title_table_free(title_command_table_t *table)
{
    if (table->buffer) {
        free(table->buffer);
    }
    memset(table, 0, sizeof(*table));
}

static const uint8_t *title_table_record(const title_command_table_t *table,
                                         uint32_t frame)
{
    if (frame >= table->frame_count) {
        frame = table->frame_count - 1u;
    }
    return table->buffer + table->records_offset + frame * table->record_size;
}

static void title_sprite_free(sprite_t **sprite)
{
    if (*sprite) {
        sprite_free(*sprite);
        *sprite = NULL;
    }
}

static void title_free_resources(title_resources_t *resources)
{
    for (uint32_t index = 0; index < 8; index++) {
        title_sprite_free(&resources->logo_phase[index]);
        title_sprite_free(&resources->sparkle[index]);
    }
    for (uint32_t index = 0; index < 14; index++) {
        title_sprite_free(&resources->palette_phase[index]);
    }
    for (uint32_t index = 0; index < 15; index++) {
        title_sprite_free(&resources->x4_outline_left[index]);
        title_sprite_free(&resources->x4_outline_right[index]);
    }
    title_sprite_free(&resources->x4_four);
    title_sprite_free(&resources->x4_face);
    title_sprite_free(&resources->x4_flash_face);
    title_sprite_free(&resources->press_start);
    title_sprite_free(&resources->megaman);
    title_sprite_free(&resources->settled_overlay);
    title_sprite_free(&resources->background);
}

static bool title_load_resources(title_resources_t *resources)
{
    *resources = (title_resources_t){ 0 };
    resources->background = sprite_load("rom:/title/animation/n64_title_background.sprite");
    resources->settled_overlay = sprite_load("rom:/title/animation/n64_title_settled_overlay.sprite");
    resources->megaman = sprite_load("rom:/title/animation/n64_title_megaman.sprite");
    resources->press_start = sprite_load("rom:/title/animation/n64_title_press_start_us.sprite");
    for (uint32_t index = 0; index < 8; index++) {
        char path[72];
        snprintf(path, sizeof(path),
                 "rom:/title/animation/n64_title_logo_phase_%02u.sprite",
                 (unsigned)index);
        resources->logo_phase[index] = sprite_load(path);
        snprintf(path, sizeof(path),
                 "rom:/title/animation/n64_title_sparkle_%02u.sprite",
                 (unsigned)index);
        resources->sparkle[index] = sprite_load(path);
    }
    for (uint32_t index = 0; index < 14; index++) {
        char path[80];
        snprintf(path, sizeof(path),
                 "rom:/title/animation/n64_title_palette_phase_%02u.sprite",
                 (unsigned)index);
        resources->palette_phase[index] = sprite_load(path);
    }
    resources->x4_four = sprite_load("rom:/title/animation/n64_title_x4_four.sprite");
    resources->x4_face = sprite_load("rom:/title/animation/n64_title_x4_face.sprite");
    resources->x4_flash_face = sprite_load("rom:/title/animation/n64_title_x4_flash_face.sprite");
    for (uint32_t index = 0; index < 15; index++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/title/animation/n64_title_x4_outline_left_phase_%02u.sprite",
                 (unsigned)index);
        resources->x4_outline_left[index] = sprite_load(path);
        snprintf(path, sizeof(path),
                 "rom:/title/animation/n64_title_x4_outline_right_phase_%02u.sprite",
                 (unsigned)index);
        resources->x4_outline_right[index] = sprite_load(path);
    }

    if (!resources->background || !resources->settled_overlay ||
        !resources->megaman || !resources->press_start || !resources->x4_four ||
        !resources->x4_face ||
        !resources->x4_flash_face ||
        resources->background->width != TITLE_SCREEN_WIDTH ||
        resources->background->height != TITLE_SCREEN_HEIGHT) {
        return false;
    }
    for (uint32_t index = 0; index < 8; index++) {
        if (!resources->logo_phase[index] || !resources->sparkle[index]) {
            return false;
        }
    }
    for (uint32_t index = 0; index < 14; index++) {
        if (!resources->palette_phase[index]) {
            return false;
        }
    }
    for (uint32_t index = 0; index < 15; index++) {
        if (!resources->x4_outline_left[index] ||
            !resources->x4_outline_right[index]) {
            return false;
        }
    }
    return true;
}

static color_t title_ps1_color(uint16_t word, uint8_t alpha)
{
    uint8_t red = (uint8_t)(word & 0x1Fu);
    uint8_t green = (uint8_t)((word >> 5) & 0x1Fu);
    uint8_t blue = (uint8_t)((word >> 10) & 0x1Fu);
    return RGBA32((uint8_t)(red * 8u + (red >> 2)),
                  (uint8_t)(green * 8u + (green >> 2)),
                  (uint8_t)(blue * 8u + (blue >> 2)), alpha);
}

static void title_set_sprite_combiner(uint16_t filter_word)
{
    /* All packaged title sprites have binary alpha.  Standard mode does not
     * reject alpha-zero texels by itself, so enable the RDP alpha compare for
     * every sprite and disable it again before flat polygons. */
    rdpq_mode_alphacompare(1);
    title_diag_rdp_mode("ALPHA_COMPARE_1");
    if (filter_word != TITLE_NONE_U16) {
        /* Native RDP combiner addition applies the verified 5-bit filter
         * value to the texture color. This is not a framebuffer overlay. */
        rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, 0, ENV, PRIM),
                                          (0, 0, 0, TEX0)));
        title_diag_rdp_mode("COMBINER_FILTER");
        rdpq_set_env_color(RGBA32(255, 255, 255, 255));
        rdpq_set_prim_color(title_ps1_color(filter_word, 255));
    } else {
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
        title_diag_rdp_mode("COMBINER_TEXTURE");
    }
}

static sprite_t *title_asset_sprite(title_resources_t *resources, uint8_t asset)
{
    if (asset == TITLE_ASSET_SETTLED) {
        return resources->settled_overlay;
    }
    if (asset == TITLE_ASSET_BACKGROUND) {
        return resources->background;
    }
    if (asset == TITLE_ASSET_MEGAMAN) {
        return resources->megaman;
    }
    if (asset >= TITLE_ASSET_LOGO_BASE && asset < TITLE_ASSET_PALETTE_BASE) {
        return resources->logo_phase[asset - TITLE_ASSET_LOGO_BASE];
    }
    if (asset >= TITLE_ASSET_PALETTE_BASE && asset < TITLE_ASSET_FOUR) {
        return resources->palette_phase[asset - TITLE_ASSET_PALETTE_BASE];
    }
    if (asset == TITLE_ASSET_FOUR) {
        return resources->x4_four;
    }
    if (asset == TITLE_ASSET_X_FACE) {
        return resources->x4_face;
    }
    if (asset == TITLE_ASSET_X_FLASH_FACE) {
        return resources->x4_flash_face;
    }
    if (asset >= TITLE_ASSET_X_LEFT_BASE && asset < TITLE_ASSET_X_RIGHT_BASE) {
        return resources->x4_outline_left[asset - TITLE_ASSET_X_LEFT_BASE];
    }
    if (asset >= TITLE_ASSET_X_RIGHT_BASE && asset < TITLE_ASSET_SPARKLE_BASE) {
        return resources->x4_outline_right[asset - TITLE_ASSET_X_RIGHT_BASE];
    }
    if (asset >= TITLE_ASSET_SPARKLE_BASE && asset < TITLE_ASSET_PROMPT) {
        return resources->sparkle[asset - TITLE_ASSET_SPARKLE_BASE];
    }
    if (asset == TITLE_ASSET_PROMPT) {
        return resources->press_start;
    }
    return NULL;
}

static void title_draw_sprite(title_resources_t *resources, uint8_t asset,
                              int16_t x, int16_t y, uint16_t filter_word,
                              uint8_t palette_kind, uint16_t palette_value,
                              uint8_t order, int16_t source_x,
                              int16_t source_y, uint8_t opcode,
                              uint16_t debug_ordinal,
                              uint16_t debug_key,
                              title_animation_debugger_t *debugger)
{
    sprite_t *sprite;
    tex_format_t format;
    title_debug_draw_t debug_draw;
    memset(&debug_draw, 0, sizeof(debug_draw));
    debug_draw.key = debug_key;
    debug_draw.ordinal = debug_ordinal;
    debug_draw.kind = asset == TITLE_ASSET_BACKGROUND ?
        TITLE_DEBUG_KIND_BACKGROUND : TITLE_DEBUG_KIND_SPRITE;
    debug_draw.opcode = opcode;
    debug_draw.asset = asset;
    debug_draw.visible = 1;
    debug_draw.x = x;
    debug_draw.y = y;
    debug_draw.palette = palette_value;
    title_debugger_visit(debugger, &debug_draw);
    if (!debug_draw.visible) {
        return;
    }
    x = debug_draw.x;
    y = debug_draw.y;
    palette_value = debug_draw.palette;
    /* X outline palette phases are serialized as separate CI assets. A
     * temporary palette edit therefore selects the nearest packaged phase,
     * while the command table and source assets remain untouched. */
    if (palette_kind == 4u &&
        ((asset >= TITLE_ASSET_X_LEFT_BASE && asset < TITLE_ASSET_X_RIGHT_BASE) ||
         (asset >= TITLE_ASSET_X_RIGHT_BASE && asset < TITLE_ASSET_SPARKLE_BASE))) {
        static const uint16_t x_palette[] = {
            0x8000u, 0x8442u, 0x8C84u, 0x94C6u, 0x9908u,
            0xA16Bu, 0xA9ADu, 0xADEFu, 0xB631u, 0xBE73u,
            0xC6D6u, 0xCB18u, 0xD35Au, 0xDB9Cu, 0xE3FFu,
        };
        uint32_t nearest = 0;
        uint32_t distance = 0xFFFFFFFFu;
        for (uint32_t index = 0; index < sizeof(x_palette) / sizeof(x_palette[0]); index++) {
            uint32_t difference = x_palette[index] > palette_value ?
                x_palette[index] - palette_value : palette_value - x_palette[index];
            if (difference < distance) {
                distance = difference;
                nearest = index;
            }
        }
        asset = asset >= TITLE_ASSET_X_RIGHT_BASE ?
            TITLE_ASSET_X_RIGHT_BASE + nearest : TITLE_ASSET_X_LEFT_BASE + nearest;
    }
    sprite = title_asset_sprite(resources, asset);
    if (!sprite) {
        return;
    }
    title_set_sprite_combiner(filter_word);
    format = sprite_get_format(sprite);
    if (format == FMT_CI4 || format == FMT_CI8) {
        /* Indexed title phases use the RDP TLUT path; RGBA32 assets keep
         * their exact source colors without an unnecessary palette upload. */
        rdpq_mode_tlut(rdpq_tlut_from_format(format));
        title_diag_rdp_mode(format == FMT_CI4 ? "TLUT_CI4" : "TLUT_CI8");
    } else {
        /* Prevent an indexed draw from leaking its TLUT state into RGBA32. */
        rdpq_mode_tlut(TLUT_NONE);
        title_diag_rdp_mode("TLUT_NONE");
    }
    title_diag_sprite(opcode, asset, palette_kind, palette_value, order,
                      source_x, source_y, x, y, filter_word, format);
    rdpq_sprite_blit(sprite, (float)x, (float)y, NULL);
}

static void title_draw_quad(const title_command_table_t *table,
                            uint8_t quad_index,
                            uint16_t debug_ordinal,
                            title_animation_debugger_t *debugger)
{
    const uint8_t *quad;
    float points[4][2];
    title_debug_draw_t debug_draw;
    if (quad_index >= table->quad_count) {
        return;
    }
    quad = table->buffer + table->quads_offset +
        (uint32_t)quad_index * TITLE_TABLE_QUAD_SIZE;
    rdpq_mode_alphacompare(0);
    title_diag_rdp_mode("ALPHA_COMPARE_0");
    rdpq_mode_tlut(TLUT_NONE);
    title_diag_rdp_mode("TLUT_NONE");
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    title_diag_rdp_mode("COMBINER_FLAT");
    rdpq_set_prim_color(title_ps1_color(title_be16(quad), 255));
    for (uint32_t index = 0; index < 4; index++) {
        points[index][0] = (float)(int16_t)title_be16(quad + 4u + index * 4u);
        points[index][1] = (float)(int16_t)title_be16(quad + 6u + index * 4u);
    }
    memset(&debug_draw, 0, sizeof(debug_draw));
    debug_draw.key = (uint16_t)(0x0200u | quad_index);
    debug_draw.ordinal = debug_ordinal;
    debug_draw.kind = TITLE_DEBUG_KIND_QUAD;
    debug_draw.visible = 1;
    debug_draw.color = title_be16(quad);
    debug_draw.vertex_count = 4;
    for (uint32_t index = 0; index < 4; index++) {
        debug_draw.vertices[index][0] = (int16_t)points[index][0];
        debug_draw.vertices[index][1] = (int16_t)points[index][1];
    }
    title_debugger_visit(debugger, &debug_draw);
    if (!debug_draw.visible) {
        return;
    }
    for (uint32_t index = 0; index < 4; index++) {
        points[index][0] = (float)debug_draw.vertices[index][0];
        points[index][1] = (float)debug_draw.vertices[index][1];
    }
    rdpq_set_prim_color(title_ps1_color(debug_draw.color, 255));
    title_diag_quad(quad_index, debug_draw.color, points);
    /* TXCT quads are perimeter ordered.  Split across diagonal 0->2 so the
     * two native triangles cover the approved polygon without overdraw from a
     * boundary-edge split. */
    rdpq_triangle(&TRIFMT_FILL, points[0], points[1], points[2]);
    rdpq_triangle(&TRIFMT_FILL, points[0], points[2], points[3]);
}

static void title_draw_facets(const title_command_table_t *table,
                              uint16_t frame_index,
                              uint16_t *debug_ordinal,
                              title_animation_debugger_t *debugger)
{
    const uint8_t *points;
    if (frame_index >= table->facet_frame_count) {
        frame_index = table->facet_frame_count - 1u;
    }
    points = table->buffer + table->points_offset +
        (uint32_t)frame_index * table->facet_point_count * 4u;
    rdpq_mode_alphacompare(0);
    title_diag_rdp_mode("ALPHA_COMPARE_0");
    rdpq_mode_tlut(TLUT_NONE);
    title_diag_rdp_mode("TLUT_NONE");
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    title_diag_rdp_mode("COMBINER_FLAT");
    for (uint32_t facet_index = 0; facet_index < table->facet_count;
         facet_index++) {
        const uint8_t *topology = table->buffer + table->topology_offset +
            facet_index * 6u;
        float vertex[4][2];
        rdpq_set_prim_color(title_ps1_color(title_be16(topology + 4), 255));
        for (uint32_t vertex_index = 0; vertex_index < 4; vertex_index++) {
            uint8_t point_index = topology[vertex_index];
            const uint8_t *point = points + (uint32_t)point_index * 4u;
            vertex[vertex_index][0] = (float)(int16_t)title_be16(point);
            vertex[vertex_index][1] = (float)(int16_t)title_be16(point + 2);
        }
        title_debug_draw_t debug_draw;
        memset(&debug_draw, 0, sizeof(debug_draw));
        debug_draw.key = (uint16_t)(0x0300u | facet_index);
        debug_draw.ordinal = *debug_ordinal;
        debug_draw.kind = TITLE_DEBUG_KIND_FACET;
        debug_draw.visible = 1;
        debug_draw.color = title_be16(topology + 4);
        debug_draw.vertex_count = 4;
        for (uint32_t vertex_index = 0; vertex_index < 4; vertex_index++) {
            debug_draw.vertices[vertex_index][0] = (int16_t)vertex[vertex_index][0];
            debug_draw.vertices[vertex_index][1] = (int16_t)vertex[vertex_index][1];
        }
        title_debugger_visit(debugger, &debug_draw);
        if (debug_draw.visible) {
            for (uint32_t vertex_index = 0; vertex_index < 4; vertex_index++) {
                vertex[vertex_index][0] = (float)debug_draw.vertices[vertex_index][0];
                vertex[vertex_index][1] = (float)debug_draw.vertices[vertex_index][1];
            }
            title_diag_facet((uint8_t)facet_index, debug_draw.color, vertex);
            rdpq_set_prim_color(title_ps1_color(debug_draw.color, 255));
            rdpq_triangle(&TRIFMT_FILL, vertex[0], vertex[1], vertex[2]);
            rdpq_triangle(&TRIFMT_FILL, vertex[0], vertex[2], vertex[3]);
        }
        (*debug_ordinal)++;
    }
}

static void title_draw_command_frame(title_resources_t *resources,
                                     const title_command_table_t *table,
                                     uint32_t frame,
                                     title_animation_debugger_t *debugger)
{
    const uint8_t *record = title_table_record(table, frame);
    uint8_t flags = record[0];
    uint16_t filter_word = (flags & TITLE_FLAG_FILTER) ?
        title_be16(record + 6) : TITLE_NONE_U16;
    uint32_t object_offset = title_be32(record + 10);
    uint16_t debug_ordinal = 0;

    rdpq_set_mode_standard();
    title_diag_rdp_mode("STANDARD");
    /* Every command-table framebuffer starts opaque black.  The approved
     * Earth/space plate is transparent above the horizon, so settled frames
     * must not inherit pixels from the previous display surface. */
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
    title_diag_rdp_mode("FILL_BLACK");
    rdpq_fill_rectangle(0, 0, TITLE_SCREEN_WIDTH, TITLE_SCREEN_HEIGHT);
    rdpq_set_mode_standard();
    title_diag_rdp_mode("STANDARD");
    if (flags & TITLE_FLAG_SETTLED_BACKGROUND) {
        title_draw_sprite(resources, TITLE_ASSET_BACKGROUND, 0, 0,
                          TITLE_NONE_U16, 0, 0, 0, 0, 0, TITLE_OP_SPRITE,
                          debug_ordinal++, 0x0100u, debugger);
        rdpq_set_mode_standard();
        title_diag_rdp_mode("STANDARD");
    }

    if (flags & TITLE_FLAG_QUAD) {
        title_draw_quad(table, record[3], debug_ordinal++, debugger);
    }

    for (uint32_t index = 0; index < record[2]; index++) {
        const uint8_t *object = table->buffer + object_offset +
            index * table->object_size;
        uint8_t opcode = object[0];
        if (opcode == TITLE_OP_FACETS) {
            title_draw_facets(table, title_be16(object + 14), &debug_ordinal,
                              debugger);
            continue;
        }
        if (opcode == TITLE_OP_SPRITE || opcode == TITLE_OP_PROMPT) {
            title_draw_sprite(resources, object[1],
                              (int16_t)title_be16(object + 8),
                              (int16_t)title_be16(object + 10), filter_word,
                              object[2], title_be16(object + 12), object[3],
                              (int16_t)title_be16(object + 4),
                              (int16_t)title_be16(object + 6), opcode,
                              debug_ordinal++,
                              (uint16_t)(0x1000u | object[3]), debugger);
        }
    }
}

#if TITLE_ANIMATION_DEBUGGER
static uint16_t title_debug_frame_item_count(const title_command_table_t *table,
                                             uint32_t frame)
{
    const uint8_t *record = title_table_record(table, frame);
    uint32_t object_offset = title_be32(record + 10);
    uint32_t count = (record[0] & TITLE_FLAG_SETTLED_BACKGROUND) ? 1u : 0u;
    count += (record[0] & TITLE_FLAG_QUAD) ? 1u : 0u;
    for (uint32_t index = 0; index < record[2]; index++) {
        const uint8_t *object = table->buffer + object_offset +
            index * table->object_size;
        count += object[0] == TITLE_OP_FACETS ? table->facet_count : 1u;
    }
    return count > 0xFFFFu ? 0xFFFFu : (uint16_t)count;
}

static uint16_t title_debug_normalize_buttons(joypad_buttons_t buttons)
{
    uint16_t normalized = 0;
    if (buttons.a) normalized |= TITLE_DEBUG_BUTTON_A;
    if (buttons.b) normalized |= TITLE_DEBUG_BUTTON_B;
    if (buttons.z) normalized |= TITLE_DEBUG_BUTTON_Z;
    if (buttons.start) normalized |= TITLE_DEBUG_BUTTON_START;
    if (buttons.d_up) normalized |= TITLE_DEBUG_BUTTON_D_UP;
    if (buttons.d_down) normalized |= TITLE_DEBUG_BUTTON_D_DOWN;
    if (buttons.d_left) normalized |= TITLE_DEBUG_BUTTON_D_LEFT;
    if (buttons.d_right) normalized |= TITLE_DEBUG_BUTTON_D_RIGHT;
    if (buttons.l) normalized |= TITLE_DEBUG_BUTTON_L;
    if (buttons.r) normalized |= TITLE_DEBUG_BUTTON_R;
    if (buttons.c_up) normalized |= TITLE_DEBUG_BUTTON_C_UP;
    if (buttons.c_down) normalized |= TITLE_DEBUG_BUTTON_C_DOWN;
    if (buttons.c_left) normalized |= TITLE_DEBUG_BUTTON_C_LEFT;
    if (buttons.c_right) normalized |= TITLE_DEBUG_BUTTON_C_RIGHT;
    return normalized;
}
#endif

static void title_wait_next_vblank(uint32_t submitted_vblank)
{
    /* The command table is a 60 Hz stream.  rdpq_detach_show() is deliberately
     * asynchronous, so use the VI counter—not RDP completion—as the update
     * clock.  A late frame waits for the next VI and is never caught up by
     * submitting multiple command records. */
    while (mmx4_display_vblank_count() == submitted_vblank) {
        /* The VI interrupt continues to advance while the CPU spins. */
    }
}

static Character title_default_character(void)
{
    return MMX4_STARTUP_CHARACTER == CHARACTER_ZERO
        ? CHARACTER_ZERO : CHARACTER_NORMAL_X;
}

static void title_character_select_draw(Character selected_character)
{
    const int box_left = selected_character == CHARACTER_NORMAL_X ? 104 : 184;
    const int box_right = selected_character == CHARACTER_NORMAL_X ? 144 : 248;

    /* The selector owns every pixel of every submitted framebuffer. This is
     * intentional: title artwork must not survive triple-buffer rotation. */
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
    rdpq_fill_rectangle(0, 0, TITLE_SCREEN_WIDTH, TITLE_SCREEN_HEIGHT);
    rdpq_set_mode_fill(RGBA32(255, 255, 255, 255));
    rdpq_fill_rectangle(box_left, 112, box_right, 114);
    rdpq_fill_rectangle(box_left, 142, box_right, 144);
    rdpq_fill_rectangle(box_left, 112, box_left + 2, 144);
    rdpq_fill_rectangle(box_right - 2, 112, box_right, 144);
    rdpq_set_mode_standard();
    rdpq_set_prim_color(RGBA32(255, 255, 255, 255));
    rdpq_text_print(NULL, TITLE_SCREEN_FONT_ID, 104, 72, "PLAYER SELECT");
    rdpq_text_print(NULL, TITLE_SCREEN_FONT_ID, 116, 124, "X");
    rdpq_text_print(NULL, TITLE_SCREEN_FONT_ID, 196, 124, "ZERO");
    rdpq_text_print(NULL, TITLE_SCREEN_FONT_ID, 76, 190, "PRESS A TO CONFIRM");
}

static void title_character_select_wait_for_release(title_audio_t *audio)
{
    for (;;) {
        title_audio_service(audio);
        joypad_poll();
        joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
        joypad_inputs_t inputs = joypad_get_inputs(JOYPAD_PORT_1);
        bool stick_released =
            inputs.stick_x >= DIRECTIONAL_INPUT_STICK_LEFT_THRESHOLD &&
            inputs.stick_x <= DIRECTIONAL_INPUT_STICK_RIGHT_THRESHOLD;
        if (!held.a && !held.d_left && !held.d_right && stick_released) {
            return;
        }
        title_wait_next_vblank(mmx4_display_vblank_count());
    }
}

static void title_character_select(title_audio_t *audio,
                                   Character *selected_character_out)
{
    Character selected_character = title_default_character();
    if (selected_character_out &&
        (*selected_character_out == CHARACTER_NORMAL_X ||
         *selected_character_out == CHARACTER_ZERO)) {
        selected_character = *selected_character_out;
    }

    directional_input_state_t direction_state = { 0 };
    joypad_poll();
    directional_input_reset(
        &direction_state,
        joypad_get_buttons_held(JOYPAD_PORT_1),
        joypad_get_inputs(JOYPAD_PORT_1).stick_x);

    for (;;) {
        title_audio_service(audio);
        joypad_poll();
        joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
        joypad_buttons_t released = joypad_get_buttons_released(JOYPAD_PORT_1);
        joypad_inputs_t inputs = joypad_get_inputs(JOYPAD_PORT_1);
        directional_input_t direction = directional_input_update(
            &direction_state, held, pressed, released, inputs.stick_x);
        int direction_pressed = directional_input_pressed_direction(&direction);
        if (direction_pressed != 0) {
            selected_character = direction_pressed < 0
                ? CHARACTER_NORMAL_X : CHARACTER_ZERO;
        }

        surface_t *display = display_get();
        rdpq_attach(display, NULL);
        title_character_select_draw(selected_character);
        rdpq_detach_show();

        if (pressed.a) {
            title_character_select_wait_for_release(audio);
            if (selected_character_out) {
                *selected_character_out = selected_character;
            }
            debugf("title: character selected=%s\n",
                   selected_character == CHARACTER_ZERO ? "ZERO" : "NORMAL_X");
            return;
        }
        title_wait_next_vblank(mmx4_display_vblank_count());
    }
}

bool title_screen_run(uint32_t *start_ticks_out,
                      Character *selected_character_out)
{
    const uint32_t init_ticks = TICKS_READ();
    title_command_table_t table;
    title_resources_t resources = { 0 };
    title_audio_t audio = { 0 };
    if (start_ticks_out) {
        *start_ticks_out = 0;
    }
    if (!title_table_load(&table) || !title_load_resources(&resources)) {
        debugf("title: command-table resources unavailable; gameplay fallback\n");
        title_table_free(&table);
        title_free_resources(&resources);
        hardware_budget_diagnostic_memory_snapshot("title_resources_released");
        return false;
    }

    rdpq_text_register_font(TITLE_SCREEN_FONT_ID,
                            rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));
    title_screen_debug_font_registered = true;
    hardware_budget_diagnostic_memory_snapshot("title_resources_loaded");
    debugf("title: native command-table assets loaded in %uus\n",
           (unsigned)TICKS_TO_US(TICKS_DISTANCE(init_ticks, TICKS_READ())));
    if (!title_audio_init(&audio)) {
        title_table_free(&table);
        title_free_resources(&resources);
        return false;
    }

    uint32_t phase_frame = 0;
    uint32_t first_frame_ticks = 0;
    uint32_t start_ticks = 0;
    bool first_frame_reported = false;
    bool start_pressed = false;
#if TITLE_ANIMATION_DEBUGGER
    title_animation_debugger_t debugger;
    title_debugger_init(&debugger, table.frame_count, table.payload_crc);
    title_animation_debugger_t *render_debugger = &debugger;
#else
    title_animation_debugger_t *render_debugger = NULL;
#endif
    while (!start_pressed) {
        uint32_t display_get_start_ticks;
        uint32_t display_get_wait_us;
        uint32_t render_frame;
        joypad_poll();
        title_audio_service(&audio);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
#if TITLE_ANIMATION_DEBUGGER
        joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
        uint16_t normalized_pressed = title_debug_normalize_buttons(pressed);
        uint16_t normalized_held = title_debug_normalize_buttons(held);
        uint16_t normalized_current =
            (uint16_t)(normalized_held | normalized_pressed);
        bool chord_candidate =
            (normalized_current & (TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R |
                                   TITLE_DEBUG_BUTTON_Z)) ==
            (TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R | TITLE_DEBUG_BUTTON_Z);
        bool active_before = title_debugger_is_active(&debugger);
        if (pressed.raw || held.raw || chord_candidate) {
            debugf("titledbg: input frame=%u raw_pressed=%04X raw_held=%04X "
                   "normalized_pressed=%04X normalized_held=%04X "
                   "normalized_current=%04X chord_candidate=%u "
                   "chord_latched_before=%u active_before=%u\n",
                   (unsigned)phase_frame, (unsigned)pressed.raw,
                   (unsigned)held.raw, (unsigned)normalized_pressed,
                   (unsigned)normalized_held, (unsigned)normalized_current,
                   (unsigned)chord_candidate,
                   (unsigned)debugger.activation_latched,
                   (unsigned)active_before);
        }
        uint32_t debugger_input_frame = title_debugger_is_active(&debugger) ?
            title_debugger_selected_frame(&debugger) : phase_frame;
        title_debugger_controller(
            &debugger, normalized_pressed, normalized_held, phase_frame,
            title_debug_frame_item_count(&table, debugger_input_frame),
            mmx4_display_vblank_count());
        if (active_before != title_debugger_is_active(&debugger)) {
            debugf("titledbg: activation frame=%u active_after=%u "
                   "chord_candidate=%u\n", (unsigned)phase_frame,
                   (unsigned)title_debugger_is_active(&debugger),
                   (unsigned)chord_candidate);
        }
        render_frame = title_debugger_frame_for_draw(&debugger, phase_frame);
        start_pressed = !title_debugger_is_active(&debugger) &&
                        phase_frame >= 1u && pressed.start;
        title_debugger_begin_draw(&debugger, render_frame);
#else
        render_frame = phase_frame;
        start_pressed = phase_frame >= 1u && pressed.start;
#endif

        title_diag_begin_frame(render_frame, title_table_record(&table, render_frame));
        display_get_start_ticks = TICKS_READ();
        surface_t *display = display_get();
        display_get_wait_us = (uint32_t)TICKS_TO_US(
            TICKS_DISTANCE(display_get_start_ticks, TICKS_READ()));
        title_diag_display_acquired(display_get_wait_us);
        rdpq_attach(display, NULL);
#if TITLE_ANIMATION_DEBUGGER
        title_draw_command_frame(&resources, &table, render_frame, render_debugger);
        if (title_debugger_is_active(&debugger)) {
            title_debugger_draw_hud(&debugger, TITLE_SCREEN_FONT_ID);
            debugf("titledbg: hud_submitted frame=%u paused=%u selected_key=%04X\n",
                   (unsigned)render_frame, (unsigned)title_debugger_is_paused(&debugger),
                   (unsigned)debugger.selected_key);
        }
#else
        title_draw_command_frame(&resources, &table, render_frame, NULL);
#endif
        rdpq_detach_show();
        title_diag_queue_complete();

        if (!first_frame_reported) {
            first_frame_reported = true;
            first_frame_ticks = TICKS_READ();
            debugf("title: first command-table frame queued time=%uus\n",
                   (unsigned)TICKS_TO_US(TICKS_DISTANCE(init_ticks,
                                                        first_frame_ticks)));
        }
        if (start_pressed) {
            start_ticks = TICKS_READ();
            break;
        }
        title_wait_next_vblank(mmx4_display_vblank_count());
#if TITLE_ANIMATION_DEBUGGER
        if (title_debugger_is_active(&debugger)) {
            phase_frame = title_debugger_next_frame(&debugger, render_frame);
        } else {
            phase_frame = render_frame + 1u;
        }
#else
        phase_frame++;
#endif
    }

    title_character_select(&audio, selected_character_out);
    title_audio_shutdown(&audio);
    title_diag_summary(0, phase_frame);

    surface_t *loading_display = display_get();
    rdpq_attach(loading_display, NULL);
    rdpq_set_mode_standard();
    title_draw_sprite(&resources, TITLE_ASSET_BACKGROUND, 0, 0, TITLE_NONE_U16,
                      0, 0, 0, 0, 0, TITLE_OP_SPRITE, 0, 0x0100u,
                      render_debugger);
    rdpq_set_mode_standard();
    title_draw_sprite(&resources, TITLE_ASSET_SETTLED, 0, 0, TITLE_NONE_U16,
                      0, 0, 0, 0, 0, TITLE_OP_SPRITE, 0, 0x0101u,
                      render_debugger);
    rdpq_text_print(NULL, TITLE_SCREEN_FONT_ID, 8, 228, "LOADING");
    rdpq_detach_show();
    rspq_wait();
#if STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC || STAGE_GLASS_BLEND_DIAGNOSTIC
    /* Transfer the existing title-screen registration to the isolated
     * gameplay overlays. Do not unregister or load the builtin again:
     * libdragon keeps the builtin buffer marked loaded after registration. */
#else
    rdpq_text_unregister_font(TITLE_SCREEN_FONT_ID);
    title_screen_debug_font_registered = false;
#endif
    title_table_free(&table);
    title_free_resources(&resources);
    hardware_budget_diagnostic_memory_snapshot("title_resources_released");

    debugf("title: Start pressed at command_frame=%u time=%uus; "
           "title-only resources released\n", (unsigned)phase_frame,
           (unsigned)TICKS_TO_US(TICKS_DISTANCE(first_frame_ticks,
                                                start_ticks)));
    if (start_ticks_out) {
        *start_ticks_out = start_ticks;
    }
    return true;
}

bool title_screen_debug_font_available(void)
{
    return title_screen_debug_font_registered;
}
