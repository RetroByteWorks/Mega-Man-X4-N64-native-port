#ifndef TITLE_ANIMATION_DEBUGGER_H
#define TITLE_ANIMATION_DEBUGGER_H

#include <stdbool.h>
#include <stdint.h>

/* The debugger state is deliberately bounded and transport-neutral. */
#define TITLE_DEBUG_MAX_OVERRIDES 64u
#define TITLE_DEBUG_SELECTED_LABEL 24u

/* Normalized transport bits. These are intentionally not joypad_buttons_t.raw
 * bits; title_screen.c maps libdragon's named fields to this stable protocol. */
#define TITLE_DEBUG_BUTTON_A (1u << 0)
#define TITLE_DEBUG_BUTTON_B (1u << 1)
#define TITLE_DEBUG_BUTTON_Z (1u << 2)
#define TITLE_DEBUG_BUTTON_START (1u << 3)
#define TITLE_DEBUG_BUTTON_D_UP (1u << 4)
#define TITLE_DEBUG_BUTTON_D_DOWN (1u << 5)
#define TITLE_DEBUG_BUTTON_D_LEFT (1u << 6)
#define TITLE_DEBUG_BUTTON_D_RIGHT (1u << 7)
#define TITLE_DEBUG_BUTTON_L (1u << 10)
#define TITLE_DEBUG_BUTTON_R (1u << 11)
#define TITLE_DEBUG_BUTTON_C_UP (1u << 12)
#define TITLE_DEBUG_BUTTON_C_DOWN (1u << 13)
#define TITLE_DEBUG_BUTTON_C_LEFT (1u << 14)
#define TITLE_DEBUG_BUTTON_C_RIGHT (1u << 15)

typedef enum {
    TITLE_DEBUG_KIND_BACKGROUND = 1,
    TITLE_DEBUG_KIND_SPRITE = 2,
    TITLE_DEBUG_KIND_QUAD = 3,
    TITLE_DEBUG_KIND_FACET = 4,
} title_debug_kind_t;

typedef struct {
    uint16_t key;
    uint16_t ordinal;
    uint8_t kind;
    uint8_t opcode;
    uint8_t asset;
    uint8_t visible;
    int16_t x;
    int16_t y;
    uint16_t palette;
    uint16_t color;
    uint8_t vertex_count;
    int16_t vertices[4][2];
} title_debug_draw_t;

typedef struct {
    uint16_t key;
    uint8_t used;
    uint8_t hidden;
    uint8_t kind;
    uint8_t has_position;
    uint8_t has_geometry;
    uint8_t has_palette;
    int16_t x;
    int16_t y;
    int16_t original_x;
    int16_t original_y;
    int16_t geometry_dx;
    int16_t geometry_dy;
    uint16_t palette;
    uint16_t original_palette;
} title_debug_override_t;

typedef struct {
    uint32_t frame_count;
    uint32_t selected_frame;
    uint32_t table_crc;
    uint32_t last_vblank;
    uint16_t inspectable_count;
    uint16_t selected_ordinal;
    uint16_t selected_key;
    uint8_t active;
    uint8_t paused;
    uint8_t page;
    uint8_t selected_valid;
    uint8_t selected_kind;
    uint8_t selected_visible;
    uint8_t selected_vertex_count;
    uint8_t change_pending;
    uint8_t activation_latched;
    int16_t selected_x;
    int16_t selected_y;
    uint16_t selected_palette;
    uint16_t selected_color;
    int16_t selected_vertices[4][2];
    char selected_label[TITLE_DEBUG_SELECTED_LABEL];
    title_debug_override_t overrides[TITLE_DEBUG_MAX_OVERRIDES];
} title_animation_debugger_t;

typedef enum {
    TITLE_DEBUG_COMMAND_PAUSE_TOGGLE = 1,
    TITLE_DEBUG_COMMAND_FRAME_SET = 2,
    TITLE_DEBUG_COMMAND_FRAME_STEP = 3,
    TITLE_DEBUG_COMMAND_OBJECT_SELECT = 4,
    TITLE_DEBUG_COMMAND_VISIBILITY_TOGGLE = 5,
    TITLE_DEBUG_COMMAND_POSITION_DELTA = 6,
    TITLE_DEBUG_COMMAND_PALETTE_DELTA = 7,
    TITLE_DEBUG_COMMAND_RESET_SELECTED = 8,
    TITLE_DEBUG_COMMAND_RESET_ALL = 9,
} title_debug_command_operation_t;

typedef struct {
    uint8_t operation;
    uint16_t target;
    int16_t value_x;
    int16_t value_y;
} title_debugger_command_t;

/* 64 overrides remain below the persistent 6 KiB Phase 2 budget. */
_Static_assert(sizeof(title_animation_debugger_t) <= 6144,
               "title animation debugger exceeds the 6 KiB state budget");

#if TITLE_ANIMATION_DEBUGGER

void title_debugger_init(title_animation_debugger_t *debugger,
                         uint32_t frame_count, uint32_t table_crc);
bool title_debugger_apply_command(title_animation_debugger_t *debugger,
                                  const title_debugger_command_t *command);
void title_debugger_controller(title_animation_debugger_t *debugger,
                               uint16_t pressed_raw, uint16_t held_raw,
                               uint32_t production_frame,
                               uint16_t inspectable_count,
                               uint32_t vblank);
bool title_debugger_is_active(const title_animation_debugger_t *debugger);
bool title_debugger_is_paused(const title_animation_debugger_t *debugger);
uint32_t title_debugger_selected_frame(
    const title_animation_debugger_t *debugger);
uint32_t title_debugger_frame_for_draw(
    const title_animation_debugger_t *debugger, uint32_t production_frame);
uint32_t title_debugger_next_frame(const title_animation_debugger_t *debugger,
                                   uint32_t rendered_frame);
void title_debugger_begin_draw(title_animation_debugger_t *debugger,
                               uint32_t frame);
void title_debugger_visit(title_animation_debugger_t *debugger,
                          title_debug_draw_t *draw);
void title_debugger_draw_hud(const title_animation_debugger_t *debugger,
                             uint16_t font_id);

#else

static inline void title_debugger_init(title_animation_debugger_t *debugger,
                                       uint32_t frame_count,
                                       uint32_t table_crc)
{
    (void)debugger;
    (void)frame_count;
    (void)table_crc;
}

static inline bool title_debugger_apply_command(
    title_animation_debugger_t *debugger,
    const title_debugger_command_t *command)
{
    (void)debugger;
    (void)command;
    return false;
}

static inline void title_debugger_controller(title_animation_debugger_t *debugger,
                                             uint16_t pressed_raw,
                                             uint16_t held_raw,
                                             uint32_t production_frame,
                                             uint16_t inspectable_count,
                                             uint32_t vblank)
{
    (void)debugger;
    (void)pressed_raw;
    (void)held_raw;
    (void)production_frame;
    (void)inspectable_count;
    (void)vblank;
}

static inline bool title_debugger_is_active(
    const title_animation_debugger_t *debugger)
{
    (void)debugger;
    return false;
}

static inline bool title_debugger_is_paused(
    const title_animation_debugger_t *debugger)
{
    (void)debugger;
    return false;
}

static inline uint32_t title_debugger_selected_frame(
    const title_animation_debugger_t *debugger)
{
    (void)debugger;
    return 0;
}

static inline uint32_t title_debugger_frame_for_draw(
    const title_animation_debugger_t *debugger, uint32_t production_frame)
{
    (void)debugger;
    return production_frame;
}

static inline uint32_t title_debugger_next_frame(
    const title_animation_debugger_t *debugger, uint32_t rendered_frame)
{
    (void)debugger;
    return rendered_frame;
}

static inline void title_debugger_begin_draw(
    title_animation_debugger_t *debugger, uint32_t frame)
{
    (void)debugger;
    (void)frame;
}

static inline void title_debugger_visit(title_animation_debugger_t *debugger,
                                        title_debug_draw_t *draw)
{
    (void)debugger;
    (void)draw;
}

static inline void title_debugger_draw_hud(
    const title_animation_debugger_t *debugger, uint16_t font_id)
{
    (void)debugger;
    (void)font_id;
}

#endif

#endif
