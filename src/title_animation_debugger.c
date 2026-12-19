#include "title_animation_debugger.h"

#if TITLE_ANIMATION_DEBUGGER

#include <libdragon.h>
#include <stdio.h>
#include <string.h>

#define DEBUG_PAGE_FRAME 0u
#define DEBUG_PAGE_OBJECT 1u
#define DEBUG_PAGE_GEOMETRY 2u
#define DEBUG_PAGE_PALETTE 3u
#define DEBUG_PAGE_RDP 4u
#define DEBUG_PAGE_COUNT 5u

#define DEBUG_BTN_A TITLE_DEBUG_BUTTON_A
#define DEBUG_BTN_B TITLE_DEBUG_BUTTON_B
#define DEBUG_BTN_Z TITLE_DEBUG_BUTTON_Z
#define DEBUG_BTN_START TITLE_DEBUG_BUTTON_START
#define DEBUG_BTN_D_UP TITLE_DEBUG_BUTTON_D_UP
#define DEBUG_BTN_D_DOWN TITLE_DEBUG_BUTTON_D_DOWN
#define DEBUG_BTN_D_LEFT TITLE_DEBUG_BUTTON_D_LEFT
#define DEBUG_BTN_D_RIGHT TITLE_DEBUG_BUTTON_D_RIGHT
#define DEBUG_BTN_L TITLE_DEBUG_BUTTON_L
#define DEBUG_BTN_R TITLE_DEBUG_BUTTON_R
#define DEBUG_BTN_C_UP TITLE_DEBUG_BUTTON_C_UP
#define DEBUG_BTN_C_DOWN TITLE_DEBUG_BUTTON_C_DOWN
#define DEBUG_BTN_C_LEFT TITLE_DEBUG_BUTTON_C_LEFT
#define DEBUG_BTN_C_RIGHT TITLE_DEBUG_BUTTON_C_RIGHT

#define DEBUG_ENTRY_CHORD (DEBUG_BTN_L | DEBUG_BTN_R | DEBUG_BTN_Z)

static title_debug_override_t *find_override(
    title_animation_debugger_t *debugger, uint16_t key, bool create,
    uint8_t kind)
{
    title_debug_override_t *free_slot = NULL;
    for (uint32_t index = 0; index < TITLE_DEBUG_MAX_OVERRIDES; index++) {
        title_debug_override_t *slot = &debugger->overrides[index];
        if (slot->used && slot->key == key) {
            return slot;
        }
        if (!slot->used && !free_slot) {
            free_slot = slot;
        }
    }
    if (!create || !free_slot) {
        return NULL;
    }
    memset(free_slot, 0, sizeof(*free_slot));
    free_slot->used = 1;
    free_slot->key = key;
    free_slot->kind = kind;
    return free_slot;
}

static uint32_t override_count(const title_animation_debugger_t *debugger)
{
    uint32_t count = 0;
    for (uint32_t index = 0; index < TITLE_DEBUG_MAX_OVERRIDES; index++) {
        count += debugger->overrides[index].used != 0;
    }
    return count;
}

static void emit_state(const title_animation_debugger_t *debugger,
                       const char *event)
{
    debugf("titledbg: event=%s active=%u paused=%u frame=%u frames=%u "
           "selected_ordinal=%u selected_key=%04X page=%u overrides=%u "
           "vblank=%u crc32=%08X\n",
           event, (unsigned)debugger->active, (unsigned)debugger->paused,
           (unsigned)debugger->selected_frame, (unsigned)debugger->frame_count,
           (unsigned)debugger->selected_ordinal,
           (unsigned)debugger->selected_key, (unsigned)debugger->page,
           (unsigned)override_count(debugger), (unsigned)debugger->last_vblank,
           (unsigned)debugger->table_crc);
}

static void emit_override(const title_animation_debugger_t *debugger,
                          const title_debug_override_t *slot,
                          const char *event)
{
    debugf("titledbg: event=%s key=%04X kind=%u x=%d y=%d "
           "original_x=%d original_y=%d geometry_dx=%d geometry_dy=%d "
           "palette=%04X original_palette=%04X hidden=%u frame=%u\n",
           event, (unsigned)slot->key, (unsigned)slot->kind, (int)slot->x,
           (int)slot->y, (int)slot->original_x, (int)slot->original_y,
           (int)slot->geometry_dx, (int)slot->geometry_dy,
           (unsigned)slot->palette, (unsigned)slot->original_palette,
           (unsigned)slot->hidden, (unsigned)debugger->selected_frame);
}

static void remove_override(title_animation_debugger_t *debugger, uint16_t key)
{
    title_debug_override_t *slot = find_override(debugger, key, false, 0);
    if (!slot) {
        return;
    }
    memset(slot, 0, sizeof(*slot));
    emit_state(debugger, "reset_selected");
}

static void reset_all(title_animation_debugger_t *debugger)
{
    memset(debugger->overrides, 0, sizeof(debugger->overrides));
    emit_state(debugger, "reset_all");
}

static uint32_t clamp_frame(const title_animation_debugger_t *debugger,
                            int64_t frame)
{
    if (frame < 0) {
        return 0;
    }
    if ((uint64_t)frame >= debugger->frame_count) {
        return debugger->frame_count - 1u;
    }
    return (uint32_t)frame;
}

static void adjust_frame(title_animation_debugger_t *debugger, int32_t delta)
{
    debugger->selected_frame = clamp_frame(
        debugger, (int64_t)debugger->selected_frame + delta);
    debugger->change_pending = 1;
    emit_state(debugger, "frame_select");
}

static void adjust_position(title_animation_debugger_t *debugger,
                            int16_t dx, int16_t dy)
{
    title_debug_override_t *slot;
    if (!debugger->selected_valid) {
        return;
    }
    slot = find_override(debugger, debugger->selected_key, true,
                         debugger->selected_kind);
    if (!slot) {
        return;
    }
    if (debugger->selected_kind == TITLE_DEBUG_KIND_SPRITE ||
        debugger->selected_kind == TITLE_DEBUG_KIND_BACKGROUND) {
        if (!slot->has_position) {
            slot->original_x = debugger->selected_x;
            slot->original_y = debugger->selected_y;
            slot->x = debugger->selected_x;
            slot->y = debugger->selected_y;
            slot->has_position = 1;
        }
        slot->x += dx;
        slot->y += dy;
    } else {
        slot->geometry_dx += dx;
        slot->geometry_dy += dy;
        slot->has_geometry = 1;
    }
    debugger->change_pending = 1;
    emit_override(debugger, slot, "override_position");
}

static void adjust_palette(title_animation_debugger_t *debugger,
                           int16_t delta)
{
    title_debug_override_t *slot;
    if (!debugger->selected_valid) {
        return;
    }
    slot = find_override(debugger, debugger->selected_key, true,
                         debugger->selected_kind);
    if (!slot) {
        return;
    }
    if (!slot->has_palette) {
        slot->original_palette = debugger->selected_kind == TITLE_DEBUG_KIND_FACET ||
                                 debugger->selected_kind == TITLE_DEBUG_KIND_QUAD ?
                                 debugger->selected_color : debugger->selected_palette;
        slot->palette = slot->original_palette;
        slot->has_palette = 1;
    }
    slot->palette = (uint16_t)((int32_t)slot->palette + delta);
    debugger->change_pending = 1;
    emit_override(debugger, slot, "override_palette");
}

static void select_object(title_animation_debugger_t *debugger, int32_t delta)
{
    if (!debugger->inspectable_count) {
        debugger->selected_ordinal = 0;
        return;
    }
    int32_t next = (int32_t)debugger->selected_ordinal + delta;
    while (next < 0) {
        next += debugger->inspectable_count;
    }
    debugger->selected_ordinal = (uint16_t)(next % debugger->inspectable_count);
    debugger->change_pending = 1;
    emit_state(debugger, "object_select");
}

static void toggle_selected(title_animation_debugger_t *debugger)
{
    title_debug_override_t *slot;
    if (!debugger->selected_valid) {
        return;
    }
    slot = find_override(debugger, debugger->selected_key, true,
                         debugger->selected_kind);
    if (!slot) {
        return;
    }
    slot->hidden = (uint8_t)!slot->hidden;
    debugger->change_pending = 1;
    emit_override(debugger, slot, "override_visibility");
}

void title_debugger_init(title_animation_debugger_t *debugger,
                         uint32_t frame_count, uint32_t table_crc)
{
    memset(debugger, 0, sizeof(*debugger));
    debugger->frame_count = frame_count;
    debugger->table_crc = table_crc;
    debugger->selected_label[0] = '\0';
}

bool title_debugger_apply_command(title_animation_debugger_t *debugger,
                                  const title_debugger_command_t *command)
{
    if (!debugger || !command || !debugger->active) {
        return false;
    }
    switch (command->operation) {
    case TITLE_DEBUG_COMMAND_PAUSE_TOGGLE:
        debugger->paused = (uint8_t)!debugger->paused;
        emit_state(debugger, debugger->paused ? "pause" : "resume");
        return true;
    case TITLE_DEBUG_COMMAND_FRAME_SET:
        debugger->selected_frame = clamp_frame(debugger, command->value_x);
        emit_state(debugger, "frame_select");
        return true;
    case TITLE_DEBUG_COMMAND_FRAME_STEP:
        adjust_frame(debugger, command->value_x);
        return true;
    case TITLE_DEBUG_COMMAND_OBJECT_SELECT:
        select_object(debugger, command->value_x);
        return true;
    case TITLE_DEBUG_COMMAND_VISIBILITY_TOGGLE:
        if (debugger->selected_key != command->target) {
            return false;
        }
        toggle_selected(debugger);
        return true;
    case TITLE_DEBUG_COMMAND_POSITION_DELTA:
        adjust_position(debugger, command->value_x, command->value_y);
        return true;
    case TITLE_DEBUG_COMMAND_PALETTE_DELTA:
        adjust_palette(debugger, command->value_x);
        return true;
    case TITLE_DEBUG_COMMAND_RESET_SELECTED:
        remove_override(debugger, command->target);
        return true;
    case TITLE_DEBUG_COMMAND_RESET_ALL:
        reset_all(debugger);
        return true;
    default:
        return false;
    }
}

void title_debugger_controller(title_animation_debugger_t *debugger,
                               uint16_t pressed_raw, uint16_t held_raw,
                               uint32_t production_frame,
                               uint16_t inspectable_count,
                               uint32_t vblank)
{
    const uint16_t current_buttons = (uint16_t)(held_raw | pressed_raw);
    const bool chord_candidate =
        (current_buttons & DEBUG_ENTRY_CHORD) == DEBUG_ENTRY_CHORD;
    const bool entry = chord_candidate && !debugger->activation_latched;
    /* pressed is an edge set and held is the current down-state. Keep the
     * complete-chord latch set until any member is released so a held chord
     * cannot repeatedly toggle the debugger. */
    debugger->activation_latched = (uint8_t)chord_candidate;
    debugger->inspectable_count = inspectable_count;
    debugger->last_vblank = vblank;

    if (entry) {
        debugger->active = (uint8_t)!debugger->active;
        if (debugger->active) {
            debugger->selected_frame = production_frame;
            debugger->paused = 1;
            debugger->page = DEBUG_PAGE_FRAME;
            debugger->selected_ordinal = 0;
            emit_state(debugger, "enter");
        } else {
            debugger->paused = 0;
            emit_state(debugger, "exit");
        }
        return;
    }
    if (!debugger->active) {
        return;
    }

    if (!debugger->paused) {
        debugger->selected_frame = production_frame;
    }
    if (pressed_raw & DEBUG_BTN_START) {
        debugger->paused = (uint8_t)!debugger->paused;
        emit_state(debugger, debugger->paused ? "pause" : "resume");
    }
    if (pressed_raw & DEBUG_BTN_Z) {
        debugger->page = (uint8_t)((debugger->page + 1u) % DEBUG_PAGE_COUNT);
        emit_state(debugger, "page");
    }

    if (debugger->page == DEBUG_PAGE_FRAME) {
        if (pressed_raw & DEBUG_BTN_D_LEFT) adjust_frame(debugger, -1);
        if (pressed_raw & DEBUG_BTN_D_RIGHT) adjust_frame(debugger, 1);
        if (pressed_raw & DEBUG_BTN_C_LEFT) adjust_frame(debugger, -10);
        if (pressed_raw & DEBUG_BTN_C_RIGHT) adjust_frame(debugger, 10);
        if (pressed_raw & DEBUG_BTN_C_UP) adjust_frame(debugger, 100);
        if (pressed_raw & DEBUG_BTN_C_DOWN) adjust_frame(debugger, -100);
        if (pressed_raw & DEBUG_BTN_L) adjust_frame(debugger, -60);
        if (pressed_raw & DEBUG_BTN_R) adjust_frame(debugger, 60);
    } else if (debugger->page == DEBUG_PAGE_OBJECT) {
        if (pressed_raw & DEBUG_BTN_D_UP) select_object(debugger, -1);
        if (pressed_raw & DEBUG_BTN_D_DOWN) select_object(debugger, 1);
        if (pressed_raw & DEBUG_BTN_A) toggle_selected(debugger);
        if (pressed_raw & DEBUG_BTN_B) remove_override(debugger, debugger->selected_key);
    } else if (debugger->page == DEBUG_PAGE_GEOMETRY) {
        if (pressed_raw & DEBUG_BTN_D_LEFT) adjust_position(debugger, -1, 0);
        if (pressed_raw & DEBUG_BTN_D_RIGHT) adjust_position(debugger, 1, 0);
        if (pressed_raw & DEBUG_BTN_D_UP) adjust_position(debugger, 0, -1);
        if (pressed_raw & DEBUG_BTN_D_DOWN) adjust_position(debugger, 0, 1);
        if (pressed_raw & DEBUG_BTN_C_LEFT) adjust_position(debugger, -16, 0);
        if (pressed_raw & DEBUG_BTN_C_RIGHT) adjust_position(debugger, 16, 0);
        if (pressed_raw & DEBUG_BTN_C_UP) adjust_position(debugger, 0, -16);
        if (pressed_raw & DEBUG_BTN_C_DOWN) adjust_position(debugger, 0, 16);
        if (pressed_raw & DEBUG_BTN_B) remove_override(debugger, debugger->selected_key);
    } else if (debugger->page == DEBUG_PAGE_PALETTE) {
        if (pressed_raw & DEBUG_BTN_D_LEFT) adjust_palette(debugger, -1);
        if (pressed_raw & DEBUG_BTN_D_RIGHT) adjust_palette(debugger, 1);
        if (pressed_raw & DEBUG_BTN_C_LEFT) adjust_palette(debugger, -0x10);
        if (pressed_raw & DEBUG_BTN_C_RIGHT) adjust_palette(debugger, 0x10);
        if (pressed_raw & DEBUG_BTN_B) remove_override(debugger, debugger->selected_key);
    } else if (debugger->page == DEBUG_PAGE_RDP) {
        if (pressed_raw & DEBUG_BTN_B) remove_override(debugger, debugger->selected_key);
    }
    if ((pressed_raw & (DEBUG_BTN_L | DEBUG_BTN_R | DEBUG_BTN_B)) ==
        (DEBUG_BTN_L | DEBUG_BTN_R | DEBUG_BTN_B)) {
        reset_all(debugger);
    }
}

bool title_debugger_is_active(const title_animation_debugger_t *debugger)
{
    return debugger->active != 0;
}

bool title_debugger_is_paused(const title_animation_debugger_t *debugger)
{
    return debugger->paused != 0;
}

uint32_t title_debugger_selected_frame(
    const title_animation_debugger_t *debugger)
{
    return debugger->selected_frame;
}

uint32_t title_debugger_frame_for_draw(
    const title_animation_debugger_t *debugger, uint32_t production_frame)
{
    return debugger->active ? debugger->selected_frame : production_frame;
}

uint32_t title_debugger_next_frame(const title_animation_debugger_t *debugger,
                                   uint32_t rendered_frame)
{
    if (!debugger->active || debugger->paused) {
        return rendered_frame;
    }
    return rendered_frame + 1u < debugger->frame_count ? rendered_frame + 1u : rendered_frame;
}

void title_debugger_begin_draw(title_animation_debugger_t *debugger,
                               uint32_t frame)
{
    debugger->selected_frame = frame;
    debugger->selected_valid = 0;
}

void title_debugger_visit(title_animation_debugger_t *debugger,
                          title_debug_draw_t *draw)
{
    title_debug_override_t *slot = find_override(debugger, draw->key, false, draw->kind);
    draw->visible = 1;
    if (slot) {
        if (slot->hidden) {
            draw->visible = 0;
        }
        if (slot->has_position) {
            draw->x = slot->x;
            draw->y = slot->y;
        }
        if (slot->has_geometry) {
            for (uint32_t index = 0; index < draw->vertex_count; index++) {
                draw->vertices[index][0] += slot->geometry_dx;
                draw->vertices[index][1] += slot->geometry_dy;
            }
        }
        if (slot->has_palette) {
            if (draw->kind == TITLE_DEBUG_KIND_FACET ||
                draw->kind == TITLE_DEBUG_KIND_QUAD) {
                draw->color = slot->palette;
            } else {
                draw->palette = slot->palette;
            }
        }
    }
    if (draw->ordinal != debugger->selected_ordinal) {
        return;
    }
    debugger->selected_valid = 1;
    debugger->selected_key = draw->key;
    debugger->selected_kind = draw->kind;
    debugger->selected_visible = draw->visible;
    debugger->selected_x = draw->x;
    debugger->selected_y = draw->y;
    debugger->selected_palette = draw->palette;
    debugger->selected_color = draw->color;
    debugger->selected_vertex_count = draw->vertex_count;
    memcpy(debugger->selected_vertices, draw->vertices,
           sizeof(debugger->selected_vertices));
    snprintf(debugger->selected_label, sizeof(debugger->selected_label),
             "%s:%u", draw->kind == TITLE_DEBUG_KIND_BACKGROUND ? "BG" :
             draw->kind == TITLE_DEBUG_KIND_SPRITE ? "SPRITE" :
             draw->kind == TITLE_DEBUG_KIND_QUAD ? "QUAD" : "FACET",
             (unsigned)draw->key);
}

void title_debugger_draw_hud(const title_animation_debugger_t *debugger,
                             uint16_t font_id)
{
    const char *status = debugger->paused ? "PAUSED" : "PLAY";
    const char *visible = debugger->selected_visible ? "VISIBLE" : "HIDDEN";
    uint16_t value = debugger->selected_kind == TITLE_DEBUG_KIND_FACET ||
                     debugger->selected_kind == TITLE_DEBUG_KIND_QUAD ?
                     debugger->selected_color : debugger->selected_palette;
    rdpq_set_prim_color(RGBA32(255, 255, 255, 255));
    rdpq_text_printf(NULL, font_id, 4, 4, "DBG TXCT %u/%u %s OVR:%u",
                     (unsigned)debugger->selected_frame,
                     (unsigned)(debugger->frame_count - 1u), status,
                     (unsigned)override_count(debugger));
    rdpq_text_printf(NULL, font_id, 4, 16, "OBJ %s %s POS %d,%d",
                     debugger->selected_label[0] ? debugger->selected_label : "NONE",
                     visible, (int)debugger->selected_x, (int)debugger->selected_y);
    rdpq_text_printf(NULL, font_id, 4, 28, "PAL/COL %04X PAGE:%u",
                     (unsigned)value, (unsigned)debugger->page);
    rdpq_text_print(NULL, font_id, 4, 40,
                    "Z PAGE  START PAUSE  D-PAD/ C FRAME  L/R +/-60");
}

#endif
