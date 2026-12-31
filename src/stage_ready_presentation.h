#ifndef MMX4_STAGE_READY_PRESENTATION_H
#define MMX4_STAGE_READY_PRESENTATION_H

#include <stdbool.h>
#include <stdint.h>

#include "stage_entry_controller.h"

#define STAGE_READY_SHUTTER_COUNT 10u
#define STAGE_READY_STREAK_COUNT 8u
#define STAGE_READY_TEXT_COUNT 5u

typedef enum {
    STAGE_READY_PRESENTATION_INACTIVE = 0,
    STAGE_READY_PRESENTATION_ACTIVE,
    STAGE_READY_PRESENTATION_LEAVE,
    STAGE_READY_PRESENTATION_COMPLETE,
} stage_ready_presentation_phase_t;

typedef struct {
    int x;
    int top_y;
    int bottom_y;
    int vertices[4][2];
    uint8_t phase;
    uint8_t ticks;
    bool created;
} stage_ready_shutter_t;

typedef struct {
    int x;
    int y;
    int velocity_x;
    uint16_t width;
    uint8_t height;
    uint8_t delay;
    bool active;
    bool created;
} stage_ready_streak_t;

typedef struct {
    int x_fp;
    int y_fp;
    int velocity_x_fp;
    int velocity_y_fp;
    uint8_t frame;
    bool shadow;
    bool visible;
} stage_ready_text_t;

/* This is a presentation clock, not an entry-state authority.  It only
 * reports READY's terminal boundary to stage_entry_controller. */
typedef struct {
    stage_ready_presentation_phase_t phase;
    bool enabled;
    bool completion_signaled;
    uint32_t fixed_ticks;
    int sweep_x;
    bool sweep_complete;
    stage_ready_shutter_t shutters[STAGE_READY_SHUTTER_COUNT];
    stage_ready_streak_t streaks[STAGE_READY_STREAK_COUNT];
    stage_ready_text_t text[STAGE_READY_TEXT_COUNT];
    uint8_t palette_cycle_cursor;
    uint8_t palette_position;
    bool palette_cycle_done;
    uint8_t bounce_count;
    uint8_t bounce_ticks;
    uint8_t stay_up_ticks;
    bool owner_complete;
    uint32_t owner_complete_tick;
    uint8_t fade_alpha;
    uint8_t fade_amount;
    uint8_t fade_phase;
    bool fade_active;
    bool fade_cleanup;
    bool shutters_created;
    bool streaks_created;
    uint32_t random_state;
} stage_ready_presentation_t;

void stage_ready_presentation_init(stage_ready_presentation_t *presentation,
                                   bool enabled);
void stage_ready_presentation_reset(stage_ready_presentation_t *presentation);

/* Call exactly once for every owed fixed simulation tick. */
void stage_ready_presentation_fixed_tick(
    stage_ready_presentation_t *presentation,
    stage_entry_controller_t *entry_controller);

bool stage_ready_presentation_active(
    const stage_ready_presentation_t *presentation);
/* The shadow remains black until the existing bounce/return state establishes
 * the PS1 departure transition. */
bool stage_ready_presentation_shadow_black(
    const stage_ready_presentation_t *presentation);
bool stage_ready_presentation_text_visible(
    const stage_ready_presentation_t *presentation, uint32_t index);
const stage_ready_text_t *stage_ready_presentation_text(
    const stage_ready_presentation_t *presentation, uint32_t index);
const stage_ready_shutter_t *stage_ready_presentation_shutter(
    const stage_ready_presentation_t *presentation, uint32_t index);
const stage_ready_streak_t *stage_ready_presentation_streak(
    const stage_ready_presentation_t *presentation, uint32_t index);
uint8_t stage_ready_presentation_palette_position(
    const stage_ready_presentation_t *presentation);
int stage_ready_presentation_sweep_x(
    const stage_ready_presentation_t *presentation);
uint8_t stage_ready_presentation_fade_alpha(
    const stage_ready_presentation_t *presentation);
bool stage_ready_presentation_fade_active(
    const stage_ready_presentation_t *presentation);
bool stage_ready_presentation_fade_cleanup(
    const stage_ready_presentation_t *presentation);

#endif
