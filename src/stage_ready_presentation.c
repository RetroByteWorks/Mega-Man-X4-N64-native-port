#include "stage_ready_presentation.h"

#include <string.h>

#define READY_FIXED_ONE 256
#define READY_SWEEP_START (-320)
#define READY_SWEEP_VELOCITY 32
#define READY_SWEEP_END 320
#define READY_TEXT_ANCHOR_X 160
#define READY_TEXT_ANCHOR_Y 120
#define READY_BOUNCE_TICKS 8u
#define READY_STAY_UP_TICKS 30u
#define READY_FADE_START 255u
#define READY_FADE_STEP 8u
#define READY_EFFECT_RANDOM_SEED 0x4D595DFDu

static const uint8_t ready_palette_cycle[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 11,
};

static const int ready_shutter_open[10][4][2] = {
    {{64,120},{96,120},{64,0},{0,0}},
    {{104,120},{136,120},{128,0},{64,0}},
    {{144,120},{176,120},{192,0},{128,0}},
    {{184,120},{216,120},{256,0},{192,0}},
    {{224,120},{256,120},{320,0},{256,0}},
    {{64,120},{96,120},{64,240},{0,240}},
    {{104,120},{136,120},{128,240},{64,240}},
    {{144,120},{176,120},{192,240},{128,240}},
    {{184,120},{216,120},{256,240},{192,240}},
    {{224,120},{256,120},{320,240},{256,240}},
};
static const int ready_shutter_close[10][4][2] = {
    {{64,120},{96,120},{96,120},{64,120}},
    {{104,120},{136,120},{136,120},{104,120}},
    {{144,120},{176,120},{176,120},{144,120}},
    {{184,120},{216,120},{216,120},{184,120}},
    {{224,120},{256,120},{256,120},{224,120}},
    {{64,120},{96,120},{96,120},{64,120}},
    {{104,120},{136,120},{136,120},{104,120}},
    {{144,120},{176,120},{176,120},{144,120}},
    {{184,120},{216,120},{216,120},{184,120}},
    {{224,120},{256,120},{256,120},{224,120}},
};

static uint32_t ready_effect_random(stage_ready_presentation_t *presentation)
{
    uint32_t value = presentation->random_state;
    if (value == 0) {
        value = READY_EFFECT_RANDOM_SEED;
    }
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    presentation->random_state = value;
    return value;
}

static void ready_init_geometry(stage_ready_presentation_t *presentation)
{
    presentation->sweep_x = READY_SWEEP_START;
    for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
        stage_ready_shutter_t *shutter = &presentation->shutters[index];
        shutter->x = (int)(index % 5u) * 64;
        shutter->top_y = 0;
        shutter->bottom_y = 240;
        shutter->phase = 0;
        shutter->ticks = 8;
        shutter->created = false;
        if (index >= 5u) {
            shutter->x = (int)(index - 5u) * 64;
        }
        for (uint32_t vertex = 0; vertex < 4u; vertex++) {
            shutter->vertices[vertex][0] = shutter->x +
                (vertex == 1u || vertex == 2u ? 63 : 0);
            shutter->vertices[vertex][1] = index < 5u ? 0 : 240;
        }
    }
    for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
        stage_ready_streak_t *streak = &presentation->streaks[index];
        streak->x = index & 1u ? 496 : -176;
        streak->y = 104;
        static const uint16_t streak_widths[3] = {176, 128, 96};
        static const uint8_t streak_heights[3] = {3, 2, 1};
        uint32_t shape = index % 3u;
        uint32_t speed = (index & 2u) ? 48u : 24u;
        streak->width = streak_widths[shape];
        streak->height = streak_heights[shape];
        streak->velocity_x = index & 1u ? -(int)speed : (int)speed;
        streak->delay = (uint8_t)(index << 3);
        streak->active = false;
        streak->created = false;
    }
    for (uint32_t index = 0; index < STAGE_READY_TEXT_COUNT; index++) {
        stage_ready_text_t *text = &presentation->text[index];
        text->x_fp = READY_TEXT_ANCHOR_X * READY_FIXED_ONE;
        text->y_fp = READY_TEXT_ANCHOR_Y * READY_FIXED_ONE;
        text->frame = (uint8_t)index;
        text->shadow = index == 1u;
        /* Normal stage entry creates objects 0/1 when the sweep reaches the
         * center. PS1 objects 2..4 belong to the replay/demo path and remain
         * inactive until a future attract-mode owner is implemented. */
        text->visible = false;
    }
}

static void ready_init_fade(stage_ready_presentation_t *presentation)
{
    presentation->fade_alpha = READY_FADE_START;
    presentation->fade_amount = READY_FADE_STEP;
    presentation->fade_phase = 0;
    presentation->fade_active = true;
    presentation->fade_cleanup = false;
}

void stage_ready_presentation_init(stage_ready_presentation_t *presentation,
                                   bool enabled)
{
    if (!presentation) {
        return;
    }
    memset(presentation, 0, sizeof(*presentation));
    presentation->enabled = enabled;
    stage_ready_presentation_reset(presentation);
}

void stage_ready_presentation_reset(stage_ready_presentation_t *presentation)
{
    if (!presentation) {
        return;
    }
    presentation->fixed_ticks = 0;
    presentation->completion_signaled = false;
    presentation->phase = presentation->enabled
        ? STAGE_READY_PRESENTATION_ACTIVE
        : STAGE_READY_PRESENTATION_INACTIVE;
    presentation->sweep_complete = false;
    presentation->palette_position = 0;
    presentation->palette_cycle_cursor = 0;
    presentation->palette_cycle_done = false;
    presentation->bounce_count = 0;
    presentation->bounce_ticks = 0;
    presentation->stay_up_ticks = 0;
    presentation->owner_complete = false;
    presentation->owner_complete_tick = 0;
    presentation->shutters_created = false;
    presentation->streaks_created = false;
    presentation->random_state = READY_EFFECT_RANDOM_SEED;
    ready_init_geometry(presentation);
    ready_init_fade(presentation);
    if (!presentation->enabled) {
        presentation->fade_active = false;
        presentation->fade_alpha = 0;
    }
}

static void ready_update_fade(stage_ready_presentation_t *presentation)
{
    if (!presentation->fade_active) {
        return;
    }
    if (presentation->fade_alpha != 0) {
        uint8_t amount = presentation->fade_amount;
        presentation->fade_alpha = presentation->fade_alpha > amount
            ? (uint8_t)(presentation->fade_alpha - amount) : 0;
        if (presentation->fade_alpha == 0) {
            /* Matches func_800129F0/func_80012A3C's terminal internal phase:
             * alpha reaches zero first, then cleanup runs after the two
             * source transition phases rather than blocking the frame loop. */
            presentation->fade_amount = 2;
            presentation->fade_phase++;
        }
        return;
    }
    presentation->fade_phase++;
    if (presentation->fade_phase >= 2u) {
        presentation->fade_amount = 0;
        presentation->fade_active = false;
        presentation->fade_cleanup = true;
    }
}

static void ready_create_shutters(stage_ready_presentation_t *presentation)
{
    presentation->shutters_created = true;
    for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
        presentation->shutters[index].created = true;
    }
}

static void ready_create_streaks(stage_ready_presentation_t *presentation)
{
    static const uint16_t streak_widths[3] = {176, 128, 96};
    static const uint8_t streak_heights[3] = {3, 2, 1};

    presentation->streaks_created = true;
    for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
        stage_ready_streak_t *streak = &presentation->streaks[index];
        uint32_t shape = ready_effect_random(presentation) & 0xFu;
        uint32_t speed = 1u;
        shape = (shape == 1u || shape == 4u || shape == 7u ||
                 shape == 10u || shape == 13u) ? 1u :
                (shape == 2u || shape == 5u || shape == 8u ||
                 shape == 11u || shape == 14u) ? 2u : 0u;
        if (ready_effect_random(presentation) & 1u) {
            speed = 2u;
        }
        if (ready_effect_random(presentation) & 1u) {
            streak->x = -176;
            streak->velocity_x = (int)(speed * 24u);
        } else {
            streak->x = 496;
            streak->velocity_x = -(int)(speed * 24u);
        }
        streak->y = (int)((ready_effect_random(presentation) & 7u) * 4u) + 104;
        streak->width = streak_widths[shape];
        streak->height = streak_heights[shape];
        streak->delay = (uint8_t)(index << 3);
        streak->active = true;
        streak->created = true;
    }
}

static void ready_update_quads(stage_ready_presentation_t *presentation)
{
    if (!presentation->sweep_complete) {
        presentation->sweep_x += READY_SWEEP_VELOCITY;
        if (presentation->sweep_x >= READY_SWEEP_END) {
            presentation->sweep_x = READY_SWEEP_END;
            presentation->sweep_complete = true;
        }
        if (presentation->sweep_x >= 0 && presentation->sweep_x <= 2) {
            presentation->text[0].visible = true;
            presentation->text[1].visible = true;
        }
    }

    if (presentation->sweep_complete && !presentation->shutters_created) {
        ready_create_shutters(presentation);
        return;
    }

    for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
        stage_ready_shutter_t *shutter = &presentation->shutters[index];
        if (!shutter->created) {
            continue;
        }
        if (shutter->ticks != 0) {
            const int (*target)[2] = shutter->phase == 0
                ? ready_shutter_open[index] : ready_shutter_close[index];
            int remaining = shutter->ticks;
            for (uint32_t vertex = 0; vertex < 4u; vertex++) {
                for (uint32_t axis = 0; axis < 2u; axis++) {
                    int delta = target[vertex][axis] -
                        shutter->vertices[vertex][axis];
                    shutter->vertices[vertex][axis] += delta / remaining;
                }
            }
            shutter->ticks--;
            if (shutter->ticks == 0) {
                shutter->phase++;
                shutter->ticks = shutter->phase == 1u ? 8 : 16;
            }
        }
        shutter->top_y = shutter->vertices[0][1];
        shutter->bottom_y = shutter->vertices[2][1];
    }

    if (presentation->shutters_created && !presentation->streaks_created) {
        bool shutters_done = true;
        for (uint32_t index = 0; index < STAGE_READY_SHUTTER_COUNT; index++) {
            if (presentation->shutters[index].phase < 2u) {
                shutters_done = false;
                break;
            }
        }
        if (shutters_done) {
            ready_create_streaks(presentation);
            return;
        }
    }

    bool streaks_done = presentation->streaks_created;
    for (uint32_t index = 0; index < STAGE_READY_STREAK_COUNT; index++) {
        stage_ready_streak_t *streak = &presentation->streaks[index];
        if (!streak->created) {
            continue;
        }
        if (streak->delay != 0) {
            streak->delay--;
        } else if (streak->active) {
            streak->x += streak->velocity_x;
            if (streak->x < -176 || streak->x > 496) {
                streak->active = false;
            }
        }
        if (streak->active) {
            streaks_done = false;
        }
    }
    if (presentation->sweep_complete && presentation->shutters_created &&
        presentation->streaks_created && streaks_done &&
        presentation->shutters[0].phase >= 2u) {
        presentation->owner_complete = true;
        if (presentation->owner_complete_tick == 0) {
            presentation->owner_complete_tick = presentation->fixed_ticks;
        }
    }
}

static void ready_update_text(stage_ready_presentation_t *presentation,
                              stage_entry_controller_t *entry_controller)
{
    if (!presentation->owner_complete) {
        /* PS1 starts the blue CLUT cycle only after the sweep creates the
         * READY text object.  Keep the initial CLUT unchanged beforehand. */
        if (!presentation->text[0].visible) {
            return;
        }
        if (!presentation->palette_cycle_done) {
            presentation->palette_position = ready_palette_cycle[
                presentation->palette_cycle_cursor];
            /* The source consumes one palette position per update and resets
             * after position 13; the N64 state retains that observable index. */
            static const uint8_t last_position = 13;
            if (presentation->palette_cycle_cursor == last_position) {
                presentation->palette_cycle_done = true;
            } else {
                presentation->palette_cycle_cursor++;
            }
        }
        return;
    }
    if (presentation->phase == STAGE_READY_PRESENTATION_ACTIVE) {
        presentation->phase = STAGE_READY_PRESENTATION_LEAVE;
        presentation->bounce_ticks = READY_BOUNCE_TICKS;
        presentation->text[0].velocity_x_fp = -64;
        /* PS1 stores the blue object's +0.5 y velocity, then
         * move_with_gravity() subtracts it from screen-space y.  The N64
         * presentation state applies its stored delta directly, so retain
         * the same visual direction with -0.5 here. */
        presentation->text[0].velocity_y_fp = -128;
        presentation->text[1].velocity_x_fp = 64;
        presentation->text[1].velocity_y_fp = 128;
        return;
    }
    if (presentation->phase == STAGE_READY_PRESENTATION_LEAVE) {
        if (presentation->stay_up_ticks != 0) {
            presentation->stay_up_ticks--;
            return;
        }
        if (presentation->bounce_count == 0) {
            if (presentation->bounce_ticks != 0) {
                presentation->bounce_ticks--;
                if (presentation->bounce_ticks != 0) {
                    for (uint32_t index = 0; index < 2u; index++) {
                        stage_ready_text_t *text = &presentation->text[index];
                        text->x_fp += text->velocity_x_fp;
                        text->y_fp += text->velocity_y_fp;
                    }
                } else {
                    presentation->bounce_count = 1;
                    presentation->bounce_ticks = READY_BOUNCE_TICKS;
                    presentation->stay_up_ticks = READY_STAY_UP_TICKS;
                    presentation->text[0].velocity_x_fp = 64;
                    presentation->text[0].velocity_y_fp = 128;
                    presentation->text[1].velocity_x_fp = -64;
                    presentation->text[1].velocity_y_fp = -128;
                }
                return;
            }
        } else if (presentation->bounce_ticks != 0) {
            presentation->bounce_ticks--;
            if (presentation->bounce_ticks != 0) {
                for (uint32_t index = 0; index < 2u; index++) {
                    stage_ready_text_t *text = &presentation->text[index];
                    text->x_fp += text->velocity_x_fp;
                    text->y_fp += text->velocity_y_fp;
                }
            } else {
                presentation->text[0].velocity_x_fp = 16 * READY_FIXED_ONE;
                presentation->text[1].velocity_x_fp = -16 * READY_FIXED_ONE;
                presentation->text[0].velocity_y_fp = 0;
                presentation->text[1].velocity_y_fp = 0;
                presentation->text[0].x_fp = READY_TEXT_ANCHOR_X * READY_FIXED_ONE;
                presentation->text[1].x_fp = READY_TEXT_ANCHOR_X * READY_FIXED_ONE;
            }
            return;
        }
        for (uint32_t index = 0; index < 2u; index++) {
            stage_ready_text_t *text = &presentation->text[index];
            text->x_fp += text->velocity_x_fp;
            if (text->x_fp < -320 * READY_FIXED_ONE ||
                text->x_fp > 320 * READY_FIXED_ONE) {
                text->visible = false;
            }
        }
        if (!presentation->text[0].visible && !presentation->text[1].visible) {
            presentation->phase = STAGE_READY_PRESENTATION_COMPLETE;
            if (!presentation->completion_signaled) {
                presentation->completion_signaled = true;
                stage_entry_controller_ready_complete(entry_controller);
            }
        }
    }
}

void stage_ready_presentation_fixed_tick(
    stage_ready_presentation_t *presentation,
    stage_entry_controller_t *entry_controller)
{
    if (!presentation || !presentation->enabled ||
        presentation->phase == STAGE_READY_PRESENTATION_INACTIVE ||
        presentation->phase == STAGE_READY_PRESENTATION_COMPLETE) {
        return;
    }
    presentation->fixed_ticks++;
    ready_update_fade(presentation);
    ready_update_text(presentation, entry_controller);
    ready_update_quads(presentation);
}

bool stage_ready_presentation_active(
    const stage_ready_presentation_t *presentation)
{
    return presentation && presentation->enabled &&
        presentation->phase != STAGE_READY_PRESENTATION_INACTIVE &&
        presentation->phase != STAGE_READY_PRESENTATION_COMPLETE;
}

bool stage_ready_presentation_shadow_black(
    const stage_ready_presentation_t *presentation)
{
    if (!presentation || !stage_ready_presentation_active(presentation)) {
        return false;
    }
    /* bounce_count becomes 1 at the first reversal.  The existing second
     * bounce reaches departure when its ticks become zero; that same update
     * establishes the departure velocities and anchor reset below. */
    return presentation->bounce_count != 1u ||
        presentation->bounce_ticks != 0u;
}

bool stage_ready_presentation_text_visible(
    const stage_ready_presentation_t *presentation, uint32_t index)
{
    return presentation && index < STAGE_READY_TEXT_COUNT &&
        presentation->text[index].visible;
}

const stage_ready_text_t *stage_ready_presentation_text(
    const stage_ready_presentation_t *presentation, uint32_t index)
{
    return presentation && index < STAGE_READY_TEXT_COUNT
        ? &presentation->text[index] : NULL;
}

const stage_ready_shutter_t *stage_ready_presentation_shutter(
    const stage_ready_presentation_t *presentation, uint32_t index)
{
    return presentation && index < STAGE_READY_SHUTTER_COUNT
        ? &presentation->shutters[index] : NULL;
}

const stage_ready_streak_t *stage_ready_presentation_streak(
    const stage_ready_presentation_t *presentation, uint32_t index)
{
    return presentation && index < STAGE_READY_STREAK_COUNT
        ? &presentation->streaks[index] : NULL;
}

uint8_t stage_ready_presentation_palette_position(
    const stage_ready_presentation_t *presentation)
{
    return presentation ? presentation->palette_position : 0;
}

int stage_ready_presentation_sweep_x(
    const stage_ready_presentation_t *presentation)
{
    return presentation ? presentation->sweep_x : READY_SWEEP_START;
}

uint8_t stage_ready_presentation_fade_alpha(
    const stage_ready_presentation_t *presentation)
{
    return presentation ? presentation->fade_alpha : 0;
}

bool stage_ready_presentation_fade_active(
    const stage_ready_presentation_t *presentation)
{
    return presentation && presentation->fade_active;
}

bool stage_ready_presentation_fade_cleanup(
    const stage_ready_presentation_t *presentation)
{
    return presentation && presentation->fade_cleanup;
}
