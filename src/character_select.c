#include "character_select.h"

#include <libdragon.h>
#include <stdint.h>

#include "directional_input.h"
#include "character_select_audio.h"
#include "sprite_ownership.h"
#include "title_screen.h"

#ifndef CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
#define CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC 0
#endif

#ifndef MMX4_STARTUP_CHARACTER
#define MMX4_STARTUP_CHARACTER CHARACTER_NORMAL_X
#endif

#define CHARACTER_SELECT_WIDTH 320
#define CHARACTER_SELECT_HEIGHT 240

#define CHARACTER_SELECT_BACKGROUND "rom:/character_select/background_active.sprite"
#define CHARACTER_SELECT_PLAYER_SELECT "rom:/character_select/player_select.sprite"
#define CHARACTER_SELECT_X_NAME "rom:/character_select/x_name.sprite"
#define CHARACTER_SELECT_ZERO_NAME "rom:/character_select/zero_name.sprite"
#define CHARACTER_SELECT_X_DEMO_IDLE "rom:/character_select/x_demo_idle.sprite"
#define CHARACTER_SELECT_ZERO_DEMO_IDLE "rom:/character_select/zero_demo_idle.sprite"
#define CHARACTER_SELECT_X_PORTRAIT "rom:/character_select/x_portrait.sprite"
#define CHARACTER_SELECT_ZERO_PORTRAIT "rom:/character_select/zero_portrait.sprite"
#define CHARACTER_SELECT_CURSOR_X "rom:/character_select/cursor_x.sprite"
#define CHARACTER_SELECT_CURSOR_X_FRAME9 "rom:/character_select/cursor_x_frame9.sprite"
#define CHARACTER_SELECT_CURSOR_X_FRAME10 "rom:/character_select/cursor_x_frame10.sprite"
#define CHARACTER_SELECT_CURSOR_ZERO "rom:/character_select/cursor_zero.sprite"
#define CHARACTER_SELECT_CURSOR_ZERO_FRAME12 "rom:/character_select/cursor_zero_frame12.sprite"
#define CHARACTER_SELECT_CURSOR_ZERO_FRAME13 "rom:/character_select/cursor_zero_frame13.sprite"
#ifndef CHARACTER_SELECT_FADE_DURATION_TICKS
#define CHARACTER_SELECT_FADE_DURATION_TICKS 120
#endif
#ifndef CHARACTER_SELECT_GREEN_SCENE_HOLD_TICKS
#define CHARACTER_SELECT_GREEN_SCENE_HOLD_TICKS 20
#endif

static const char *const character_select_x_demo_frame_paths[17] = {
    "rom:/character_select/x_demo_frame_01.sprite",
    "rom:/character_select/x_demo_frame_02.sprite",
    "rom:/character_select/x_demo_frame_03.sprite",
    "rom:/character_select/x_demo_frame_04.sprite",
    "rom:/character_select/x_demo_frame_05.sprite",
    "rom:/character_select/x_demo_frame_06.sprite",
    "rom:/character_select/x_demo_frame_07.sprite",
    "rom:/character_select/x_demo_frame_08.sprite",
    "rom:/character_select/x_demo_frame_09.sprite",
    "rom:/character_select/x_demo_frame_0A.sprite",
    "rom:/character_select/x_demo_frame_0B.sprite",
    "rom:/character_select/x_demo_frame_0C.sprite",
    "rom:/character_select/x_demo_frame_0D.sprite",
    "rom:/character_select/x_demo_frame_0E.sprite",
    "rom:/character_select/x_demo_frame_0F.sprite",
    "rom:/character_select/x_demo_frame_10.sprite",
    "rom:/character_select/x_demo_frame_11.sprite",
};

static const char *const character_select_zero_demo_frame_paths[26] = {
    "rom:/character_select/zero_demo_frame_01.sprite",
    "rom:/character_select/zero_demo_frame_02.sprite",
    "rom:/character_select/zero_demo_frame_03.sprite",
    "rom:/character_select/zero_demo_frame_04.sprite",
    "rom:/character_select/zero_demo_frame_05.sprite",
    "rom:/character_select/zero_demo_frame_06.sprite",
    "rom:/character_select/zero_demo_frame_07.sprite",
    "rom:/character_select/zero_demo_frame_08.sprite",
    "rom:/character_select/zero_demo_frame_09.sprite",
    "rom:/character_select/zero_demo_frame_0A.sprite",
    "rom:/character_select/zero_demo_frame_0B.sprite",
    "rom:/character_select/zero_demo_frame_0C.sprite",
    "rom:/character_select/zero_demo_frame_0D.sprite",
    "rom:/character_select/zero_demo_frame_0E.sprite",
    "rom:/character_select/zero_demo_frame_0F.sprite",
    "rom:/character_select/zero_demo_frame_10.sprite",
    "rom:/character_select/zero_demo_frame_11.sprite",
    "rom:/character_select/zero_demo_frame_12.sprite",
    "rom:/character_select/zero_demo_frame_13.sprite",
    "rom:/character_select/zero_demo_frame_14.sprite",
    "rom:/character_select/zero_demo_frame_15.sprite",
    "rom:/character_select/zero_demo_frame_16.sprite",
    "rom:/character_select/zero_demo_frame_17.sprite",
    "rom:/character_select/zero_demo_frame_18.sprite",
    "rom:/character_select/zero_demo_frame_19.sprite",
    "rom:/character_select/zero_demo_frame_1A.sprite",
};

static const char *const character_select_x_exit_frame_paths[7] = {
    "rom:/character_select/x_exit_frame_12.sprite",
    "rom:/character_select/x_exit_frame_13.sprite",
    "rom:/character_select/x_exit_frame_14.sprite",
    "rom:/character_select/x_exit_frame_15.sprite",
    "rom:/character_select/x_exit_frame_16.sprite",
    "rom:/character_select/x_exit_frame_17.sprite",
    "rom:/character_select/x_exit_frame_18.sprite",
};

static const char *const character_select_zero_exit_frame_paths[14] = {
    "rom:/character_select/zero_exit_frame_1B.sprite",
    "rom:/character_select/zero_exit_frame_1C.sprite",
    "rom:/character_select/zero_exit_frame_1D.sprite",
    "rom:/character_select/zero_exit_frame_1E.sprite",
    "rom:/character_select/zero_exit_frame_1F.sprite",
    "rom:/character_select/zero_exit_frame_20.sprite",
    "rom:/character_select/zero_exit_frame_21.sprite",
    "rom:/character_select/zero_exit_frame_22.sprite",
    "rom:/character_select/zero_exit_frame_23.sprite",
    "rom:/character_select/zero_exit_frame_24.sprite",
    "rom:/character_select/zero_exit_frame_25.sprite",
    "rom:/character_select/zero_exit_frame_26.sprite",
    "rom:/character_select/zero_exit_frame_27.sprite",
    "rom:/character_select/zero_exit_frame_28.sprite",
};

#define CHARACTER_SELECT_X_START (-112)
#define CHARACTER_SELECT_X_SETTLED 96
#define CHARACTER_SELECT_ZERO_START 432
#define CHARACTER_SELECT_ZERO_SETTLED 224
#define CHARACTER_SELECT_ORIGIN_Y 120
#define CHARACTER_SELECT_STEP 16

typedef enum {
    CHARACTER_SELECT_ENTRANCE,
    CHARACTER_SELECT_ACTIVE,
    CHARACTER_SELECT_EXIT_ANIMATION,
    CHARACTER_SELECT_EXIT_HOLD,
    CHARACTER_SELECT_EXIT_FADE,
} character_select_state_t;

typedef struct {
    sprite_t *background;
    sprite_t *player_select;
    sprite_t *x_name;
    sprite_t *zero_name;
    sprite_t *x_demo_idle;
    sprite_t *zero_demo_idle;
    sprite_t *x_demo_frames[17];
    sprite_t *zero_demo_frames[26];
    sprite_t *x_exit_frames[7];
    sprite_t *zero_exit_frames[14];
    sprite_t *x_portrait;
    sprite_t *zero_portrait;
    sprite_t *cursor_x[3];
    sprite_t *cursor_zero[3];
} character_select_resources_t;

typedef struct {
    int x;
    int y;
} character_select_origin_t;

typedef struct {
    uint8_t frame_slot;
    uint8_t duration_ticks;
    uint8_t event;
    int8_t relative_step;
} character_select_selector_step_t;

typedef struct {
    const character_select_selector_step_t *steps;
    uint8_t step_index;
    uint8_t ticks_remaining;
    bool event_consumed;
} character_select_selector_animation_t;

typedef struct {
    int x;
    int y;
} character_select_selector_frame_origin_t;

typedef struct {
    int32_t x_fixed;
    int32_t y_fixed;
    int32_t x_velocity_fixed;
    bool upper;
} character_select_scroll_text_t;

typedef struct {
    character_select_selector_animation_t animation;
    uint16_t blast_timer;
    uint8_t blast_cycle;
    bool firing;
} character_select_x_demo_state_t;

typedef struct {
    character_select_selector_animation_t animation;
    uint16_t blast_timer;
    uint8_t blast_cycle;
    bool firing;
} character_select_zero_demo_state_t;

typedef struct {
    character_select_selector_animation_t animation;
    int x;
    int y;
    bool active;
} character_select_x_effect_state_t;

typedef struct {
    character_select_selector_animation_t animation;
    uint8_t phase;
    bool phase1_ready;
    int x;
    int y;
    bool visible;
} character_select_exit_actor_t;

#define CHARACTER_SELECT_ZERO_SABER_DIAGNOSTIC_MAX_FRAMES 96
#define CHARACTER_SELECT_ZERO_SABER_DIAGNOSTIC_MAX_EVENTS 8

typedef struct {
    uint32_t submitted_display_frame;
    uint32_t logical_tick;
    uint32_t vblank_at_draw;
    uint32_t vblank_delta;
    uint32_t wait_us;
    uint32_t submit_interval_us;
    uint16_t body_width;
    uint16_t body_height;
    uint16_t saber_width;
    uint16_t saber_height;
    uint8_t body_frame;
    uint8_t body_remaining;
    uint8_t body_firing;
    uint8_t body_drawn;
    uint8_t saber_frame;
    uint8_t saber_remaining;
    uint8_t saber_active;
    uint8_t saber_drawn;
    uint16_t body_updates;
    uint16_t saber_updates;
    int16_t body_x;
    int16_t body_y;
    int16_t body_origin_x;
    int16_t body_origin_y;
    int16_t saber_x;
    int16_t saber_y;
    int16_t saber_origin_x;
    int16_t saber_origin_y;
    const char *body_resource;
    const char *saber_resource;
} character_select_zero_saber_diagnostic_frame_t;

typedef struct {
    const char *name;
    uint32_t logical_tick;
    uint8_t body_frame;
    uint8_t saber_frame;
    uint8_t saber_active;
} character_select_zero_saber_diagnostic_event_t;

typedef struct {
    bool active;
    bool overflow;
    uint32_t logical_tick;
    uint16_t frame_count;
    uint8_t event_count;
    uint16_t body_updates_since_draw;
    uint16_t saber_updates_since_draw;
    character_select_zero_saber_diagnostic_frame_t frames[
        CHARACTER_SELECT_ZERO_SABER_DIAGNOSTIC_MAX_FRAMES];
    character_select_zero_saber_diagnostic_event_t events[
        CHARACTER_SELECT_ZERO_SABER_DIAGNOSTIC_MAX_EVENTS];
} character_select_zero_saber_diagnostic_t;

static void character_select_zero_saber_diagnostic_begin(
    character_select_zero_saber_diagnostic_t *diagnostic,
    uint32_t logical_tick,
    const character_select_zero_demo_state_t *demo)
{
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
    if (diagnostic->active) {
        return;
    }
    diagnostic->active = true;
    diagnostic->logical_tick = logical_tick;
    diagnostic->frame_count = 0;
    diagnostic->event_count = 0;
    diagnostic->overflow = false;
    diagnostic->body_updates_since_draw = 0;
    diagnostic->saber_updates_since_draw = 0;
    (void)demo;
#else
    (void)diagnostic;
    (void)logical_tick;
    (void)demo;
#endif
}

static void character_select_zero_saber_diagnostic_event(
    character_select_zero_saber_diagnostic_t *diagnostic,
    const char *name,
    uint32_t logical_tick,
    const character_select_zero_demo_state_t *demo,
    const character_select_x_effect_state_t *saber)
{
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
    if (!diagnostic->active) {
        return;
    }
    if (diagnostic->event_count >= CHARACTER_SELECT_ZERO_SABER_DIAGNOSTIC_MAX_EVENTS) {
        diagnostic->overflow = true;
        return;
    }
    character_select_zero_saber_diagnostic_event_t *event =
        &diagnostic->events[diagnostic->event_count++];
    event->name = name;
    event->logical_tick = logical_tick;
    event->body_frame = demo->animation.steps[demo->animation.step_index].frame_slot;
    event->saber_frame = saber && saber->active
        ? saber->animation.steps[saber->animation.step_index].frame_slot : 0;
    event->saber_active = saber && saber->active ? 1 : 0;
#else
    (void)diagnostic;
    (void)name;
    (void)logical_tick;
    (void)demo;
    (void)saber;
#endif
}

static character_select_zero_saber_diagnostic_frame_t *
character_select_zero_saber_diagnostic_begin_frame(
    character_select_zero_saber_diagnostic_t *diagnostic,
    uint32_t submitted_display_frame,
    uint32_t logical_tick,
    uint32_t vblank_at_draw,
    uint32_t vblank_delta,
    uint32_t wait_us,
    uint32_t submit_interval_us,
    const character_select_zero_demo_state_t *demo,
    const character_select_x_effect_state_t *saber)
{
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
    if (!diagnostic->active) {
        return NULL;
    }
    if (diagnostic->frame_count >= CHARACTER_SELECT_ZERO_SABER_DIAGNOSTIC_MAX_FRAMES) {
        diagnostic->overflow = true;
        return NULL;
    }
    character_select_zero_saber_diagnostic_frame_t *frame =
        &diagnostic->frames[diagnostic->frame_count++];
    *frame = (character_select_zero_saber_diagnostic_frame_t){
        .submitted_display_frame = submitted_display_frame,
        .logical_tick = logical_tick,
        .vblank_at_draw = vblank_at_draw,
        .vblank_delta = vblank_delta,
        .wait_us = wait_us,
        .submit_interval_us = submit_interval_us,
        .body_frame = demo->animation.steps[demo->animation.step_index].frame_slot,
        .body_remaining = demo->animation.ticks_remaining,
        .body_firing = demo->firing ? 1 : 0,
        .saber_frame = saber->active
            ? saber->animation.steps[saber->animation.step_index].frame_slot : 0,
        .saber_remaining = saber->active ? saber->animation.ticks_remaining : 0,
        .saber_active = saber->active ? 1 : 0,
        .body_updates = diagnostic->body_updates_since_draw,
        .saber_updates = diagnostic->saber_updates_since_draw,
        .body_resource = "none",
        .saber_resource = "none",
    };
    diagnostic->body_updates_since_draw = 0;
    diagnostic->saber_updates_since_draw = 0;
    return frame;
#else
    (void)diagnostic;
    (void)submitted_display_frame;
    (void)logical_tick;
    (void)vblank_at_draw;
    (void)vblank_delta;
    (void)wait_us;
    (void)submit_interval_us;
    (void)demo;
    (void)saber;
    return NULL;
#endif
}

static void character_select_zero_saber_diagnostic_record_sprite(
    character_select_zero_saber_diagnostic_frame_t *frame,
    bool body,
    const char *resource,
    const sprite_t *sprite,
    uint8_t sprite_frame,
    character_select_selector_frame_origin_t origin,
    int x,
    int y)
{
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
    if (!frame || !sprite) {
        return;
    }
    if (body) {
        frame->body_drawn = 1;
        frame->body_resource = resource;
        frame->body_frame = sprite_frame;
        frame->body_width = sprite->width;
        frame->body_height = sprite->height;
        frame->body_x = (int16_t)x;
        frame->body_y = (int16_t)y;
        frame->body_origin_x = (int16_t)origin.x;
        frame->body_origin_y = (int16_t)origin.y;
    } else {
        frame->saber_drawn = 1;
        frame->saber_resource = resource;
        frame->saber_frame = sprite_frame;
        frame->saber_width = sprite->width;
        frame->saber_height = sprite->height;
        frame->saber_x = (int16_t)x;
        frame->saber_y = (int16_t)y;
        frame->saber_origin_x = (int16_t)origin.x;
        frame->saber_origin_y = (int16_t)origin.y;
    }
#else
    (void)frame;
    (void)body;
    (void)resource;
    (void)sprite;
    (void)sprite_frame;
    (void)origin;
    (void)x;
    (void)y;
#endif
}

static void character_select_zero_saber_diagnostic_note_body_update(
    character_select_zero_saber_diagnostic_t *diagnostic)
{
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
    if (diagnostic->active) {
        diagnostic->body_updates_since_draw++;
    }
#else
    (void)diagnostic;
#endif
}

#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
static void character_select_zero_saber_diagnostic_note_saber_update(
    character_select_zero_saber_diagnostic_t *diagnostic)
{
    if (diagnostic->active) {
        diagnostic->saber_updates_since_draw++;
    }
}
#endif

static void character_select_zero_saber_diagnostic_flush(
    character_select_zero_saber_diagnostic_t *diagnostic)
{
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
    if (!diagnostic->active) {
        return;
    }
    debugf("diagnostic:zero-saber summary frames=%u events=%u overflow=%u\n",
           (unsigned)diagnostic->frame_count, (unsigned)diagnostic->event_count,
           diagnostic->overflow ? 1u : 0u);
    for (uint8_t index = 0; index < diagnostic->event_count; index++) {
        const character_select_zero_saber_diagnostic_event_t *event =
            &diagnostic->events[index];
        debugf("diagnostic:zero-saber event=%s logical_tick=%u body_frame=%u "
               "saber_frame=%u saber_active=%u\n",
               event->name, (unsigned)event->logical_tick,
               (unsigned)event->body_frame, (unsigned)event->saber_frame,
               (unsigned)event->saber_active);
    }
    for (uint16_t index = 0; index < diagnostic->frame_count; index++) {
        const character_select_zero_saber_diagnostic_frame_t *frame =
            &diagnostic->frames[index];
        debugf("diagnostic:zero-saber frame=%u logical_tick=%u vblank=%u "
               "vblank_delta=%u missed_vblank=%u wait_us=%u "
               "submit_interval_us=%u body_frame=%u body_remaining=%u "
               "body_firing=%u body_updates=%u body_drawn=%u "
               "body_resource=%s body_xy=(%d,%d) body_origin=(%d,%d) "
               "body_dimensions=%ux%u saber_frame=%u saber_remaining=%u "
               "saber_active=%u saber_updates=%u saber_drawn=%u "
               "saber_resource=%s saber_xy=(%d,%d) saber_origin=(%d,%d) "
               "saber_dimensions=%ux%u\n",
               (unsigned)frame->submitted_display_frame,
               (unsigned)frame->logical_tick, (unsigned)frame->vblank_at_draw,
               (unsigned)frame->vblank_delta,
               frame->vblank_delta > 1 ? 1u : 0u, (unsigned)frame->wait_us,
               (unsigned)frame->submit_interval_us, (unsigned)frame->body_frame,
               (unsigned)frame->body_remaining, (unsigned)frame->body_firing,
               (unsigned)frame->body_updates, (unsigned)frame->body_drawn,
               frame->body_resource, (int)frame->body_x, (int)frame->body_y,
               (int)frame->body_origin_x, (int)frame->body_origin_y,
               (unsigned)frame->body_width, (unsigned)frame->body_height,
               (unsigned)frame->saber_frame, (unsigned)frame->saber_remaining,
               (unsigned)frame->saber_active, (unsigned)frame->saber_updates,
               (unsigned)frame->saber_drawn, frame->saber_resource,
               (int)frame->saber_x, (int)frame->saber_y,
               (int)frame->saber_origin_x, (int)frame->saber_origin_y,
               (unsigned)frame->saber_width, (unsigned)frame->saber_height);
    }
    diagnostic->active = false;
#else
    (void)diagnostic;
#endif
}

static const character_select_selector_step_t character_select_x_selector_steps[4] = {
    { 0, 3, 0, 1 },
    { 1, 3, 0, 1 },
    { 0, 3, 0, 1 },
    { 2, 3, 0, -3 },
};

static const character_select_selector_step_t character_select_zero_selector_steps[4] = {
    { 0, 3, 0, 1 },
    { 1, 3, 0, 1 },
    { 0, 3, 0, 1 },
    { 2, 3, 0, -3 },
};

static const character_select_selector_step_t character_select_x_idle_steps[1] = {
    { 0, 8, 0, 0 },
};

static const character_select_selector_step_t character_select_x_charge_steps[8] = {
    { 1, 1, 0, 1 },
    { 2, 1, 0, 1 },
    { 3, 2, 0, 1 },
    { 4, 2, 0, 1 },
    { 5, 12, 0, 1 },
    { 6, 5, 0, 1 },
    { 7, 4, 0, 1 },
    { 8, 3, 0, 0 },
};

static const character_select_selector_step_t character_select_x_blast_steps[7] = {
    { 9, 2, 0, 1 },
    { 10, 2, 0, 1 },
    { 11, 2, 0, 1 },
    { 12, 1, 0, 1 },
    { 12, 1, 1, 1 },
    { 13, 2, 0, 1 },
    { 14, 2, 0, 0 },
};

static const character_select_selector_step_t character_select_x_projectile_steps[3] = {
    { 15, 3, 1, 1 },
    { 16, 3, 1, 1 },
    { 17, 3, 1, -2 },
};

static const character_select_selector_step_t character_select_zero_saber_steps[18] = {
    { 1, 4, 0, 1 },
    { 2, 2, 0, 1 },
    { 3, 1, 1, 1 },
    { 5, 1, 0, 1 },
    { 7, 2, 0, 1 },
    { 9, 2, 0, 1 },
    { 11, 2, 0, 1 },
    { 13, 2, 0, 1 },
    { 15, 3, 0, 1 },
    { 17, 3, 0, 1 },
    { 19, 4, 0, 1 },
    { 21, 2, 0, 1 },
    { 22, 2, 0, 1 },
    { 23, 2, 0, 1 },
    { 24, 4, 0, 1 },
    { 25, 6, 0, 1 },
    { 26, 4, 0, 1 },
    { 0, 6, 0, 0 },
};

static const character_select_selector_step_t character_select_zero_idle_steps[1] = {
    { 0, 1, 0, 0 },
};

/* These are the source select_char_character_exit tables.  The frame slot is
 * the SP_MENU_FRAMES ID; it is deliberately not an array index. */
static const character_select_selector_step_t character_select_x_exit_phase1_steps[2] = {
    { 18, 10, 0, 1 }, { 18, 1, 0, 0 },
};

static const character_select_selector_step_t character_select_x_exit_phase2_steps[5] = {
    { 19, 3, 0, 1 }, { 20, 3, 0, 1 }, { 21, 3, 0, 1 },
    { 22, 3, 0, 1 }, { 23, 3, 0, 0 },
};

static const character_select_selector_step_t character_select_x_exit_phase3_steps[1] = {
    { 24, 3, 0, 0 },
};

static const character_select_selector_step_t character_select_zero_exit_phase1_steps[9] = {
    { 0, 1, 0, 1 }, { 27, 1, 0, 1 }, { 28, 1, 0, 1 },
    { 29, 1, 0, 1 }, { 30, 1, 0, 1 }, { 31, 3, 0, 1 },
    { 32, 6, 0, 1 }, { 33, 17, 0, 1 }, { 33, 1, 0, 0 },
};

static const character_select_selector_step_t character_select_zero_exit_phase2_steps[6] = {
    { 30, 4, 0, 1 }, { 34, 3, 0, 1 }, { 35, 2, 0, 1 },
    { 36, 2, 0, 1 }, { 37, 2, 0, 1 }, { 38, 2, 0, 0 },
};

static const character_select_selector_step_t character_select_zero_exit_phase3_steps[2] = {
    { 39, 2, 0, 1 }, { 40, 2, 0, -1 },
};

static const character_select_selector_step_t character_select_zero_saber_effect_steps[9] = {
    { 4, 1, 0, 1 },
    { 6, 1, 0, 1 },
    { 8, 2, 0, 1 },
    { 10, 2, 0, 1 },
    { 12, 2, 0, 1 },
    { 14, 2, 0, 1 },
    { 16, 3, 0, 1 },
    { 18, 3, 0, 1 },
    { 20, 4, 0, 0 },
};

static const character_select_selector_frame_origin_t character_select_x_selector_origins[3] = {
    { -109, -90 },
    { -109, -90 },
    { -109, -90 },
};

static const character_select_selector_frame_origin_t character_select_zero_selector_origins[3] = {
    { -105, -90 },
    { -105, -90 },
    { -105, -90 },
};

static const character_select_selector_frame_origin_t character_select_x_demo_origins[18] = {
    { -35, -25 }, { -24, -25 }, { -24, -25 }, { -39, -25 },
    { -27, -33 }, { -27, -33 }, { -25, -41 }, { -24, -25 },
    { -24, -25 }, { 0, -40 }, { -5, -40 }, { -16, -56 },
    { -16, -56 }, { -16, -48 }, { -16, -48 }, { -32, -16 },
    { -32, -16 }, { -32, -16 },
};

static const uint16_t character_select_x_demo_dimensions[17][2] = {
    { 48, 48 }, { 48, 48 }, { 63, 48 }, { 50, 56 }, { 50, 56 },
    { 48, 64 }, { 48, 48 }, { 48, 48 }, { 32, 64 }, { 32, 64 },
    { 48, 96 }, { 48, 96 }, { 32, 96 }, { 32, 80 }, { 64, 32 },
    { 64, 32 }, { 64, 32 },
};

static const character_select_selector_frame_origin_t character_select_zero_demo_origins[27] = {
    { -24, -24 }, { -24, -24 }, { -24, -24 }, { -40, -24 },
    { -24, -40 }, { -32, -24 }, { -56, -40 }, { -24, -24 },
    { -64, -40 }, { -24, -24 }, { -64, -24 }, { -24, -40 },
    { -64, 8 }, { -24, -24 }, { -56, 8 }, { -24, -24 },
    { -56, 8 }, { -24, -24 }, { -40, 8 }, { -24, -24 },
    { -40, 8 }, { -24, -24 }, { -24, -24 }, { -24, -24 },
    { -24, -24 }, { -24, -24 }, { -24, -24 },
};

static const uint16_t character_select_zero_demo_dimensions[26][2] = {
    { 48, 48 }, { 48, 48 }, { 64, 48 }, { 32, 32 }, { 64, 48 },
    { 56, 48 }, { 64, 48 }, { 48, 64 }, { 64, 48 }, { 48, 48 },
    { 48, 64 }, { 48, 16 }, { 48, 48 }, { 48, 16 }, { 48, 48 },
    { 48, 16 }, { 48, 48 }, { 32, 16 }, { 48, 48 }, { 16, 16 },
    { 48, 48 }, { 64, 48 }, { 56, 48 }, { 56, 48 }, { 56, 48 },
    { 56, 48 },
};

static const character_select_selector_frame_origin_t character_select_x_exit_origins[25] = {
    [18] = { -27, -41 }, [19] = { -16, -24 }, [20] = { -24, -21 },
    [21] = { -32, -48 }, [22] = { -32, -49 }, [23] = { -24, -49 },
    [24] = { -9, -50 },
};

static const uint16_t character_select_x_exit_dimensions[7][2] = {
    { 48, 64 }, { 48, 48 }, { 48, 48 }, { 64, 80 },
    { 64, 80 }, { 48, 64 }, { 16, 64 },
};

static const character_select_selector_frame_origin_t character_select_zero_exit_origins[41] = {
    [27] = { -24, -32 }, [28] = { -24, -32 }, [29] = { -24, -32 },
    [30] = { -24, -33 }, [31] = { -24, -33 }, [32] = { -24, -33 },
    [33] = { -24, -33 }, [34] = { -22, -37 }, [35] = { -22, -37 },
    [36] = { -30, -53 }, [37] = { -30, -61 }, [38] = { -30, -69 },
    [39] = { -6, -64 }, [40] = { -6, -64 },
};

static const uint16_t character_select_zero_exit_dimensions[14][2] = {
    { 56, 64 }, { 56, 64 }, { 48, 64 }, { 48, 64 },
    { 48, 64 }, { 56, 64 }, { 48, 64 }, { 48, 64 },
    { 48, 64 }, { 64, 80 }, { 64, 96 }, { 64, 96 },
    { 16, 80 }, { 16, 80 },
};

#define CHARACTER_SELECT_FIXED_ONE 65536
#define CHARACTER_SELECT_PLAYER_SELECT_ORIGIN_X (-112)
#define CHARACTER_SELECT_PLAYER_SELECT_ORIGIN_Y (-16)
#define CHARACTER_SELECT_PLAYER_SELECT_UPPER_X 432
#define CHARACTER_SELECT_PLAYER_SELECT_UPPER_Y 21
#define CHARACTER_SELECT_PLAYER_SELECT_LOWER_X (-112)
#define CHARACTER_SELECT_PLAYER_SELECT_LOWER_Y 208
#define CHARACTER_SELECT_PLAYER_SELECT_UPPER_VELOCITY (-98304)
#define CHARACTER_SELECT_PLAYER_SELECT_LOWER_VELOCITY 98304

void character_select_log_heap(const char *boundary)
{
    heap_stats_t stats;
    sys_get_heap_stats(&stats);
    int largest_contiguous_estimate = stats.free - stats.fragmented;
    if (largest_contiguous_estimate < 0) {
        largest_contiguous_estimate = 0;
    }
    debugf("character-select: heap boundary=%s total=%u used=%u free=%u "
           "fragmented=%u largest_contiguous_estimate=%u\n",
           boundary ? boundary : "unknown",
           (unsigned)stats.total, (unsigned)stats.used, (unsigned)stats.free,
           (unsigned)stats.fragmented,
           (unsigned)largest_contiguous_estimate);
}

static sprite_t *character_select_load_sprite(const char *path)
{
    character_select_log_heap("before_sprite_load");
    sprite_t *sprite = sprite_load(path);
    if (!sprite) {
        debugf("character-select: sprite path=%s result=FAIL "
               "allocation_size=unavailable\n", path ? path : "(null)");
        character_select_log_heap("after_sprite_load_failure");
        return NULL;
    }

    surface_t pixels = sprite_get_pixels(sprite);
    int palette_colors = sprite_get_palette_used_colors(sprite);
    uint32_t surface_bytes = (uint32_t)pixels.stride *
                             (uint32_t)pixels.height;
    uint32_t palette_bytes = palette_colors > 0
        ? (uint32_t)palette_colors * 2u : 0u;
    debugf("character-select: sprite path=%s result=OK width=%u height=%u "
           "stride=%u decoded_surface_bytes=%u decoded_palette_bytes=%u "
           "allocation_size=unavailable\n",
           path ? path : "(null)", (unsigned)sprite->width,
           (unsigned)sprite->height, (unsigned)pixels.stride,
           (unsigned)surface_bytes, (unsigned)palette_bytes);
    character_select_log_heap("after_sprite_load_success");
    return sprite;
}

static void character_select_free_resources(character_select_resources_t *resources)
{
    if (!resources) {
        return;
    }
    sprite_free_and_clear(&resources->zero_portrait);
    sprite_free_and_clear(&resources->x_portrait);
    sprite_free_and_clear(&resources->zero_name);
    sprite_free_and_clear(&resources->x_name);
    sprite_free_and_clear(&resources->zero_demo_idle);
    sprite_free_and_clear(&resources->x_demo_idle);
    for (int i = 0; i < 17; i++) {
        sprite_free_and_clear(&resources->x_demo_frames[i]);
    }
    for (int i = 0; i < 26; i++) {
        sprite_free_and_clear(&resources->zero_demo_frames[i]);
    }
    for (int i = 0; i < 7; i++) {
        sprite_free_and_clear(&resources->x_exit_frames[i]);
    }
    for (int i = 0; i < 14; i++) {
        sprite_free_and_clear(&resources->zero_exit_frames[i]);
    }
    sprite_free_and_clear(&resources->player_select);
    sprite_free_and_clear(&resources->background);
    for (int i = 0; i < 3; i++) {
        sprite_free_and_clear(&resources->cursor_zero[i]);
        sprite_free_and_clear(&resources->cursor_x[i]);
    }
}

static bool character_select_load_resources(character_select_resources_t *resources)
{
    if (!resources) {
        return false;
    }
    resources->background = character_select_load_sprite(CHARACTER_SELECT_BACKGROUND);
    resources->player_select = character_select_load_sprite(CHARACTER_SELECT_PLAYER_SELECT);
    resources->x_name = character_select_load_sprite(CHARACTER_SELECT_X_NAME);
    resources->zero_name = character_select_load_sprite(CHARACTER_SELECT_ZERO_NAME);
    resources->x_demo_idle = character_select_load_sprite(CHARACTER_SELECT_X_DEMO_IDLE);
    resources->zero_demo_idle = character_select_load_sprite(CHARACTER_SELECT_ZERO_DEMO_IDLE);
    for (int i = 0; i < 17; i++) {
        resources->x_demo_frames[i] =
            character_select_load_sprite(character_select_x_demo_frame_paths[i]);
    }
    for (int i = 0; i < 26; i++) {
        resources->zero_demo_frames[i] =
            character_select_load_sprite(character_select_zero_demo_frame_paths[i]);
    }
    for (int i = 0; i < 7; i++) {
        resources->x_exit_frames[i] =
            character_select_load_sprite(character_select_x_exit_frame_paths[i]);
    }
    for (int i = 0; i < 14; i++) {
        resources->zero_exit_frames[i] =
            character_select_load_sprite(character_select_zero_exit_frame_paths[i]);
    }
    resources->x_portrait = character_select_load_sprite(CHARACTER_SELECT_X_PORTRAIT);
    resources->zero_portrait = character_select_load_sprite(CHARACTER_SELECT_ZERO_PORTRAIT);
    resources->cursor_x[0] = character_select_load_sprite(CHARACTER_SELECT_CURSOR_X);
    resources->cursor_x[1] = character_select_load_sprite(CHARACTER_SELECT_CURSOR_X_FRAME9);
    resources->cursor_x[2] = character_select_load_sprite(CHARACTER_SELECT_CURSOR_X_FRAME10);
    resources->cursor_zero[0] = character_select_load_sprite(CHARACTER_SELECT_CURSOR_ZERO);
    resources->cursor_zero[1] = character_select_load_sprite(CHARACTER_SELECT_CURSOR_ZERO_FRAME12);
    resources->cursor_zero[2] = character_select_load_sprite(CHARACTER_SELECT_CURSOR_ZERO_FRAME13);
    if (!resources->background || !resources->player_select ||
        !resources->x_name || !resources->zero_name ||
        !resources->x_demo_idle || !resources->zero_demo_idle ||
        !resources->x_portrait ||
        !resources->zero_portrait || !resources->cursor_x[0] ||
        !resources->cursor_x[1] || !resources->cursor_x[2] ||
        !resources->cursor_zero[0] || !resources->cursor_zero[1] ||
        !resources->cursor_zero[2]) {
        character_select_free_resources(resources);
        return false;
    }
    for (int i = 0; i < 17; i++) {
        if (!resources->x_demo_frames[i]) {
            character_select_free_resources(resources);
            return false;
        }
    }
    for (int i = 0; i < 26; i++) {
        if (!resources->zero_demo_frames[i]) {
            character_select_free_resources(resources);
            return false;
        }
    }
    for (int i = 0; i < 7; i++) {
        if (!resources->x_exit_frames[i]) {
            character_select_free_resources(resources);
            return false;
        }
    }
    for (int i = 0; i < 14; i++) {
        if (!resources->zero_exit_frames[i]) {
            character_select_free_resources(resources);
            return false;
        }
    }
    return true;
}

static void character_select_selector_animation_reset(
    character_select_selector_animation_t *animation,
    Character selected_character)
{
    animation->steps = selected_character == CHARACTER_ZERO ?
        character_select_zero_selector_steps : character_select_x_selector_steps;
    animation->step_index = 0;
    animation->ticks_remaining = animation->steps[0].duration_ticks;
    animation->event_consumed = false;
}

static void character_select_selector_animation_advance(
    character_select_selector_animation_t *animation)
{
    if (--animation->ticks_remaining != 0) {
        return;
    }
    int next_step = (int)animation->step_index +
        animation->steps[animation->step_index].relative_step;
    animation->step_index = (uint8_t)next_step;
    animation->ticks_remaining =
        animation->steps[animation->step_index].duration_ticks;
    animation->event_consumed = false;
}

static void character_select_animation_reset_steps(
    character_select_selector_animation_t *animation,
    const character_select_selector_step_t *steps)
{
    animation->steps = steps;
    animation->step_index = 0;
    animation->ticks_remaining = steps[0].duration_ticks;
    animation->event_consumed = false;
}

static void character_select_draw_sprite(const sprite_t *sprite, int x, int y);

static void character_select_exit_actor_reset(
    character_select_exit_actor_t *actor, bool zero, bool selected)
{
    actor->phase = 1;
    actor->phase1_ready = false;
    actor->x = zero ? 288 : 32;
    actor->y = 160;
    actor->visible = true;
    if (!selected) {
        character_select_animation_reset_steps(
            &actor->animation,
            zero ? character_select_zero_idle_steps : character_select_x_idle_steps);
    } else if (zero) {
        character_select_animation_reset_steps(
            &actor->animation, character_select_zero_exit_phase1_steps);
    } else {
        character_select_animation_reset_steps(
            &actor->animation, character_select_x_exit_phase1_steps);
    }
}

static void character_select_exit_actor_advance(
    character_select_exit_actor_t *actor, bool zero)
{
    if (!actor->visible) {
        return;
    }
    const character_select_selector_step_t *step =
        &actor->animation.steps[actor->animation.step_index];
    bool terminal = step->relative_step == 0 &&
                    actor->animation.ticks_remaining == 1;
    character_select_selector_animation_advance(&actor->animation);
    if (actor->phase == 1 && terminal) {
        /* The PS1 object sets its low completion bit here and waits for the
         * shared state-4 barrier before either character enters animation 4. */
        actor->phase1_ready = true;
    } else if (actor->phase == 2 && terminal) {
        actor->phase = 3;
        character_select_animation_reset_steps(
            &actor->animation,
            zero ? character_select_zero_exit_phase3_steps :
                   character_select_x_exit_phase3_steps);
    } else if (actor->phase == 3) {
        actor->y -= 8;
        if (actor->y < -32) {
            actor->visible = false;
        }
    }
}

static void character_select_exit_start_phase2(
    character_select_exit_actor_t *actor, bool zero)
{
    actor->phase = 2;
    actor->phase1_ready = false;
    character_select_animation_reset_steps(
        &actor->animation,
        zero ? character_select_zero_exit_phase2_steps :
               character_select_x_exit_phase2_steps);
}

static void character_select_exit_portraits_advance(
    character_select_origin_t *x_origin,
    character_select_origin_t *zero_origin,
    bool *x_visible,
    bool *zero_visible)
{
    if (*x_visible) {
        x_origin->x -= CHARACTER_SELECT_STEP;
        if (x_origin->x < -32) {
            *x_visible = false;
        }
    }
    if (*zero_visible) {
        zero_origin->x += CHARACTER_SELECT_STEP;
        if (zero_origin->x >= 352) {
            *zero_visible = false;
        }
    }
}

static void character_select_draw_exit_actor(
    const character_select_resources_t *resources,
    const character_select_exit_actor_t *actor, bool zero)
{
    if (!actor->visible) {
        return;
    }
    uint8_t frame = actor->animation.steps[
        actor->animation.step_index].frame_slot;
    if (zero) {
        character_select_selector_frame_origin_t origin =
            frame == 0 ? character_select_zero_demo_origins[0] :
                         character_select_zero_exit_origins[frame];
        const sprite_t *sprite = frame == 0 ? resources->zero_demo_idle :
            resources->zero_exit_frames[frame - 27];
        character_select_draw_sprite(sprite, actor->x + origin.x,
                                     actor->y + origin.y);
    } else {
        character_select_selector_frame_origin_t origin =
            frame == 0 ? character_select_x_demo_origins[0] :
                         character_select_x_exit_origins[frame];
        const sprite_t *sprite = frame == 0 ? resources->x_demo_idle :
            resources->x_exit_frames[frame - 18];
        character_select_draw_sprite(sprite, actor->x + origin.x,
                                     actor->y + origin.y);
    }
}

static void character_select_x_demo_reset_idle(
    character_select_x_demo_state_t *demo)
{
    character_select_animation_reset_steps(&demo->animation,
                                           character_select_x_idle_steps);
    demo->firing = false;
}

static void character_select_x_demo_start_charge(
    character_select_x_demo_state_t *demo,
    character_select_x_effect_state_t *blast)
{
    character_select_animation_reset_steps(&demo->animation,
                                           character_select_x_charge_steps);
    demo->firing = true;
    blast->x = 32;
    blast->y = 160;
    blast->active = true;
    character_select_animation_reset_steps(&blast->animation,
                                           character_select_x_blast_steps);
}

static bool character_select_effect_advance(
    character_select_x_effect_state_t *effect)
{
    if (!effect->active) {
        return false;
    }
    const character_select_selector_step_t *step =
        &effect->animation.steps[effect->animation.step_index];
    bool terminal = step->relative_step == 0 &&
                    effect->animation.ticks_remaining == 1;
    character_select_selector_animation_advance(&effect->animation);
    if (effect->animation.steps[effect->animation.step_index].event != 0 &&
        !effect->animation.event_consumed) {
        effect->animation.event_consumed = true;
        return true;
    }
    if (terminal) {
        effect->active = false;
    }
    return false;
}

static void character_select_x_demo_update(
    character_select_x_demo_state_t *demo,
    character_select_x_effect_state_t *blast,
    Character selected_character)
{
    if (demo->firing) {
        const character_select_selector_step_t *step =
            &demo->animation.steps[demo->animation.step_index];
        bool terminal = step->relative_step == 0 &&
                        demo->animation.ticks_remaining == 1;
        character_select_selector_animation_advance(&demo->animation);
        if (terminal) {
            character_select_x_demo_reset_idle(demo);
            if (selected_character == CHARACTER_NORMAL_X) {
                demo->blast_timer = (demo->blast_cycle & 1) ? 0x96 : 0x5A;
                demo->blast_cycle++;
            } else {
                demo->blast_timer = 0;
            }
        }
        return;
    }
    if (selected_character != CHARACTER_NORMAL_X) {
        demo->blast_timer = 0;
        return;
    }
    if (demo->blast_timer != 0) {
        demo->blast_timer--;
        return;
    }
    character_select_x_demo_start_charge(demo, blast);
}

static void character_select_x_effects_update(
    character_select_x_effect_state_t *blast,
    character_select_x_effect_state_t *projectile)
{
    if (character_select_effect_advance(blast)) {
        projectile->x = blast->x + 3;
        projectile->y = blast->y - 7;
        projectile->active = true;
        character_select_animation_reset_steps(
            &projectile->animation, character_select_x_projectile_steps);
    }
    if (projectile->active) {
        character_select_selector_animation_advance(&projectile->animation);
        projectile->x += 10;
        if (projectile->x > 160) {
            projectile->active = false;
        }
    }
}

static void character_select_zero_demo_reset_idle(
    character_select_zero_demo_state_t *demo)
{
    character_select_animation_reset_steps(&demo->animation,
                                           character_select_zero_idle_steps);
    demo->firing = false;
}

static void character_select_zero_demo_start_saber(
    character_select_zero_demo_state_t *demo,
    character_select_zero_saber_diagnostic_t *diagnostic,
    uint32_t logical_tick)
{
    character_select_animation_reset_steps(
        &demo->animation, character_select_zero_saber_steps);
    demo->firing = true;
    character_select_zero_saber_diagnostic_begin(diagnostic, logical_tick, demo);
    character_select_zero_saber_diagnostic_event(
        diagnostic, "slash_start", logical_tick, demo, NULL);
    character_select_zero_saber_diagnostic_note_body_update(diagnostic);
}

static void character_select_zero_demo_update(
    character_select_zero_demo_state_t *demo,
    character_select_x_effect_state_t *saber,
    Character selected_character,
    character_select_zero_saber_diagnostic_t *diagnostic,
    uint32_t logical_tick)
{
    if (demo->firing) {
        character_select_zero_saber_diagnostic_note_body_update(diagnostic);
        const character_select_selector_step_t *step =
            &demo->animation.steps[demo->animation.step_index];
        bool terminal = step->relative_step == 0 &&
                        demo->animation.ticks_remaining == 1;
        character_select_selector_animation_advance(&demo->animation);
        const character_select_selector_step_t *entered =
            &demo->animation.steps[demo->animation.step_index];
        if (entered->event != 0 && !demo->animation.event_consumed) {
            demo->animation.event_consumed = true;
            /* The source Zero character animation creates subtype 11 at its
             * fixed demonstration origin.  Subtype 11 then owns the saber
             * burst animation and has no further spawn event in table 2. */
            saber->x = 288;
            saber->y = 160;
            saber->active = true;
            character_select_animation_reset_steps(
                &saber->animation, character_select_zero_saber_effect_steps);
            character_select_zero_saber_diagnostic_event(
                diagnostic, "saber_spawn", logical_tick, demo, saber);
        }
        if (terminal) {
            character_select_zero_demo_reset_idle(demo);
            if (selected_character == CHARACTER_ZERO) {
                demo->blast_timer = (demo->blast_cycle & 1) ? 0x96 : 0x5A;
                demo->blast_cycle++;
            } else {
                demo->blast_timer = 0;
            }
            character_select_zero_saber_diagnostic_event(
                diagnostic, "slash_complete", logical_tick, demo, saber);
            character_select_zero_saber_diagnostic_flush(diagnostic);
        }
        return;
    }
    if (selected_character != CHARACTER_ZERO) {
        demo->blast_timer = 0;
        return;
    }
    if (demo->blast_timer != 0) {
        demo->blast_timer--;
        return;
    }
    character_select_zero_demo_start_saber(demo, diagnostic, logical_tick);
}

#if !CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
static void character_select_zero_effect_update(
    character_select_x_effect_state_t *saber)
{
    (void)character_select_effect_advance(saber);
}
#endif

#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
static void character_select_zero_effect_update_diagnostic(
    character_select_x_effect_state_t *saber,
    character_select_zero_saber_diagnostic_t *diagnostic,
    const character_select_zero_demo_state_t *demo,
    uint32_t logical_tick)
{
    character_select_zero_saber_diagnostic_note_saber_update(diagnostic);
    bool terminal = saber->active &&
        saber->animation.steps[saber->animation.step_index].relative_step == 0 &&
        saber->animation.ticks_remaining == 1;
    if (terminal) {
        character_select_zero_saber_diagnostic_event(
            diagnostic, "saber_terminate", logical_tick, demo, saber);
    }
    (void)character_select_effect_advance(saber);
}
#endif

static void character_select_scroll_text_reset(
    character_select_scroll_text_t *upper,
    character_select_scroll_text_t *lower)
{
    *upper = (character_select_scroll_text_t){
        CHARACTER_SELECT_PLAYER_SELECT_UPPER_X * CHARACTER_SELECT_FIXED_ONE,
        CHARACTER_SELECT_PLAYER_SELECT_UPPER_Y * CHARACTER_SELECT_FIXED_ONE,
        CHARACTER_SELECT_PLAYER_SELECT_UPPER_VELOCITY,
        true,
    };
    *lower = (character_select_scroll_text_t){
        CHARACTER_SELECT_PLAYER_SELECT_LOWER_X * CHARACTER_SELECT_FIXED_ONE,
        CHARACTER_SELECT_PLAYER_SELECT_LOWER_Y * CHARACTER_SELECT_FIXED_ONE,
        CHARACTER_SELECT_PLAYER_SELECT_LOWER_VELOCITY,
        false,
    };
}

static int character_select_scroll_text_x(const character_select_scroll_text_t *text)
{
    return (int)(text->x_fixed >> 16);
}

static void character_select_scroll_text_advance(
    character_select_scroll_text_t *text)
{
    text->x_fixed += text->x_velocity_fixed;
    if (text->upper) {
        if (character_select_scroll_text_x(text) < -112) {
            text->x_fixed = 432 * CHARACTER_SELECT_FIXED_ONE;
        }
    } else if (character_select_scroll_text_x(text) > 432) {
        text->x_fixed = -112 * CHARACTER_SELECT_FIXED_ONE;
    }
}

static void character_select_wait_next_vblank(uint32_t submitted_vblank)
{
    while (mmx4_display_vblank_count() == submitted_vblank) {
        /* The VI callback advances the selector's one-tick update clock. */
    }
}

static void character_select_clear_framebuffer(void)
{
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
    rdpq_fill_rectangle(0, 0, CHARACTER_SELECT_WIDTH, CHARACTER_SELECT_HEIGHT);
    rdpq_set_mode_standard();
}

static void character_select_draw_sprite(const sprite_t *sprite, int x, int y)
{
    if (!sprite) {
        return;
    }
    rdpq_sprite_blit((sprite_t *)sprite, (float)x, (float)y, NULL);
}

static void character_select_draw_fade(uint16_t elapsed_ticks)
{
    if (elapsed_ticks > CHARACTER_SELECT_FADE_DURATION_TICKS) {
        elapsed_ticks = CHARACTER_SELECT_FADE_DURATION_TICKS;
    }
    uint8_t alpha = (uint8_t)(((uint32_t)elapsed_ticks * 255u) /
                              CHARACTER_SELECT_FADE_DURATION_TICKS);
    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(0);
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_set_prim_color(RGBA32(0, 0, 0, alpha));
    rdpq_fill_rectangle(0, 0, CHARACTER_SELECT_WIDTH, CHARACTER_SELECT_HEIGHT);
    rdpq_mode_blender(0);
    rdpq_set_mode_standard();
}

static void character_select_draw(const character_select_resources_t *resources,
                                  Character selected_character,
                                  character_select_origin_t x_origin,
                                  character_select_origin_t zero_origin,
                                  const character_select_selector_animation_t *selector_animation,
                                  const character_select_x_demo_state_t *x_demo,
                                  const character_select_x_effect_state_t *blast,
                                  const character_select_x_effect_state_t *projectile,
                                  const character_select_zero_demo_state_t *zero_demo,
                                  const character_select_x_effect_state_t *saber,
                                  character_select_zero_saber_diagnostic_t *diagnostic,
                                  uint32_t submitted_display_frame,
                                  uint32_t logical_tick,
                                  uint32_t vblank_at_draw,
                                  uint32_t vblank_delta,
                                  uint32_t wait_us,
                                  uint32_t submit_interval_us,
                                  character_select_state_t state,
                                  const character_select_scroll_text_t *upper_text,
                                  const character_select_scroll_text_t *lower_text,
                                  const character_select_exit_actor_t *x_exit,
                                  const character_select_exit_actor_t *zero_exit,
                                  bool x_portrait_visible,
                                  bool zero_portrait_visible,
                                  uint16_t fade_elapsed_ticks)
{
    /* The active PS1 layer is the verified native 320x240 composition at
     * (0,0); no crop, stretch, repetition or mirroring is applied here. */
    character_select_clear_framebuffer();
    /* Binary-alpha selector sprites use alpha-zero texels for PS1-transparent
     * pixels. Standard mode does not reject those texels by itself. */
    rdpq_mode_alphacompare(1);
    character_select_zero_saber_diagnostic_frame_t *diagnostic_frame =
        character_select_zero_saber_diagnostic_begin_frame(
            diagnostic, submitted_display_frame, logical_tick, vblank_at_draw,
            vblank_delta, wait_us, submit_interval_us, zero_demo, saber);
    character_select_draw_sprite(resources->background, 0, 0);

    /* The verified PS1 ordering-table traversal is effectively 9 -> 5 -> 4
     * -> 3 -> 2 -> 0.  Lower priorities are submitted later and appear on
     * top.  For the currently implemented objects, draw priority-5 portraits
     * before the priority-4 selector so the selector remains visible. */
    if (x_portrait_visible) {
        character_select_draw_sprite(resources->x_portrait,
                                     x_origin.x - 96, x_origin.y - 80);
    }
    if (zero_portrait_visible) {
        character_select_draw_sprite(resources->zero_portrait,
                                     zero_origin.x - 96, zero_origin.y - 80);
    }
    if (state < CHARACTER_SELECT_EXIT_ANIMATION &&
        selected_character == CHARACTER_ZERO) {
        uint8_t frame_slot = selector_animation->steps[
            selector_animation->step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_zero_selector_origins[frame_slot];
        character_select_draw_sprite(resources->cursor_zero[frame_slot],
                                     224 + origin.x, 120 + origin.y);
    } else if (state < CHARACTER_SELECT_EXIT_ANIMATION) {
        uint8_t frame_slot = selector_animation->steps[
            selector_animation->step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_x_selector_origins[frame_slot];
        character_select_draw_sprite(resources->cursor_x[frame_slot],
                                     96 + origin.x, 120 + origin.y);
    }
    /* Subtypes 7/8 and the X subtype-9/10 effects share priority 3. */
    if (state >= CHARACTER_SELECT_EXIT_ANIMATION) {
        character_select_draw_exit_actor(resources, x_exit, false);
        character_select_draw_exit_actor(resources, zero_exit, true);
    } else if (x_demo->firing) {
        uint8_t frame = x_demo->animation.steps[
            x_demo->animation.step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_x_demo_origins[frame];
        character_select_draw_sprite(resources->x_demo_frames[frame - 1],
                                     32 + origin.x, 160 + origin.y);
    } else {
        character_select_draw_sprite(resources->x_demo_idle, 32 - 35, 160 - 25);
    }
    if (state < CHARACTER_SELECT_EXIT_ANIMATION && blast->active) {
        uint8_t frame = blast->animation.steps[
            blast->animation.step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_x_demo_origins[frame];
        character_select_draw_sprite(resources->x_demo_frames[frame - 1],
                                     blast->x + origin.x, blast->y + origin.y);
    }
    if (state < CHARACTER_SELECT_EXIT_ANIMATION && projectile->active) {
        uint8_t frame = projectile->animation.steps[
            projectile->animation.step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_x_demo_origins[frame];
        character_select_draw_sprite(resources->x_demo_frames[frame - 1],
                                     projectile->x + origin.x,
                                     projectile->y + origin.y);
    }
    if (state < CHARACTER_SELECT_EXIT_ANIMATION && zero_demo->firing) {
        uint8_t frame = zero_demo->animation.steps[
            zero_demo->animation.step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_zero_demo_origins[frame];
        if (frame == 0) {
            character_select_zero_saber_diagnostic_record_sprite(
                diagnostic_frame, true, CHARACTER_SELECT_ZERO_DEMO_IDLE,
                resources->zero_demo_idle, frame, origin,
                288 + origin.x, 160 + origin.y);
            character_select_draw_sprite(resources->zero_demo_idle,
                                         288 + origin.x, 160 + origin.y);
        } else {
            character_select_zero_saber_diagnostic_record_sprite(
                diagnostic_frame, true,
                character_select_zero_demo_frame_paths[frame - 1],
                resources->zero_demo_frames[frame - 1], frame, origin,
                288 + origin.x, 160 + origin.y);
            character_select_draw_sprite(resources->zero_demo_frames[frame - 1],
                                         288 + origin.x, 160 + origin.y);
        }
    } else if (state < CHARACTER_SELECT_EXIT_ANIMATION) {
        character_select_zero_saber_diagnostic_record_sprite(
            diagnostic_frame, true, CHARACTER_SELECT_ZERO_DEMO_IDLE,
            resources->zero_demo_idle, 0,
            character_select_zero_demo_origins[0], 288 - 24, 160 - 24);
        character_select_draw_sprite(resources->zero_demo_idle, 288 - 24, 160 - 24);
    }
    if (state < CHARACTER_SELECT_EXIT_ANIMATION && saber->active) {
        uint8_t frame = saber->animation.steps[
            saber->animation.step_index].frame_slot;
        character_select_selector_frame_origin_t origin =
            character_select_zero_demo_origins[frame];
        character_select_zero_saber_diagnostic_record_sprite(
            diagnostic_frame, false,
            character_select_zero_demo_frame_paths[frame - 1],
            resources->zero_demo_frames[frame - 1], frame, origin,
            saber->x + origin.x, saber->y + origin.y);
        character_select_draw_sprite(resources->zero_demo_frames[frame - 1],
                                     saber->x + origin.x, saber->y + origin.y);
    }
    if (state == CHARACTER_SELECT_ACTIVE) {
        character_select_draw_sprite(
            resources->player_select,
            character_select_scroll_text_x(upper_text) +
                CHARACTER_SELECT_PLAYER_SELECT_ORIGIN_X,
            (upper_text->y_fixed >> 16) + CHARACTER_SELECT_PLAYER_SELECT_ORIGIN_Y);
        character_select_draw_sprite(
            resources->player_select,
            character_select_scroll_text_x(lower_text) +
                CHARACTER_SELECT_PLAYER_SELECT_ORIGIN_X,
            (lower_text->y_fixed >> 16) + CHARACTER_SELECT_PLAYER_SELECT_ORIGIN_Y);
    }
    /* Names and scrolling PLAYER SELECT objects are selector-scene objects;
     * the source despawns them as confirmation takes ownership of the scene. */
    if (state < CHARACTER_SELECT_EXIT_ANIMATION) {
        character_select_draw_sprite(resources->x_name, 85 - 48, 120 + 48);
        character_select_draw_sprite(resources->zero_name, 229 - 8, 120 + 48);
    }
    if (state == CHARACTER_SELECT_EXIT_FADE) {
        character_select_draw_fade(fade_elapsed_ticks);
    }
    rdpq_mode_alphacompare(0);
}

static Character character_select_default_character(const Character *selected)
{
    if (selected && (*selected == CHARACTER_NORMAL_X ||
                     *selected == CHARACTER_ZERO)) {
        return *selected;
    }
#if MMX4_STARTUP_CHARACTER == CHARACTER_ZERO
    return CHARACTER_ZERO;
#else
    return CHARACTER_NORMAL_X;
#endif
}

static bool character_select_validate_sprite(
    const char *label, const char *path, const sprite_t *sprite,
    uint16_t expected_width, uint16_t expected_height)
{
    if (!sprite) {
        debugf("character-select: validation failure condition=missing_sprite "
               "label=%s path=%s\n", label, path);
        return false;
    }
    if (sprite->width != expected_width || sprite->height != expected_height) {
        debugf("character-select: validation failure condition=dimensions "
               "label=%s path=%s actual=%ux%u expected=%ux%u\n",
               label, path, (unsigned)sprite->width, (unsigned)sprite->height,
               (unsigned)expected_width, (unsigned)expected_height);
        return false;
    }
    return true;
}

static bool character_select_x_demo_resources_are_valid(
    const character_select_resources_t *resources)
{
    bool valid = true;
    for (int i = 0; i < 17; i++) {
        valid &= character_select_validate_sprite(
            "x_demo_frame", character_select_x_demo_frame_paths[i],
            resources->x_demo_frames[i], character_select_x_demo_dimensions[i][0],
            character_select_x_demo_dimensions[i][1]);
    }
    return valid;
}

static bool character_select_zero_demo_resources_are_valid(
    const character_select_resources_t *resources)
{
    bool valid = true;
    for (int i = 0; i < 26; i++) {
        valid &= character_select_validate_sprite(
            "zero_demo_frame", character_select_zero_demo_frame_paths[i],
            resources->zero_demo_frames[i],
            character_select_zero_demo_dimensions[i][0],
            character_select_zero_demo_dimensions[i][1]);
    }
    return valid;
}

static bool character_select_x_exit_resources_are_valid(
    const character_select_resources_t *resources)
{
    bool valid = true;
    for (int i = 0; i < 7; i++) {
        valid &= character_select_validate_sprite(
            "x_exit_frame", character_select_x_exit_frame_paths[i],
            resources->x_exit_frames[i], character_select_x_exit_dimensions[i][0],
            character_select_x_exit_dimensions[i][1]);
    }
    return valid;
}

static bool character_select_zero_exit_resources_are_valid(
    const character_select_resources_t *resources)
{
    bool valid = true;
    for (int i = 0; i < 14; i++) {
        valid &= character_select_validate_sprite(
            "zero_exit_frame", character_select_zero_exit_frame_paths[i],
            resources->zero_exit_frames[i],
            character_select_zero_exit_dimensions[i][0],
            character_select_zero_exit_dimensions[i][1]);
    }
    return valid;
}

static bool character_select_resources_are_valid(
    const character_select_resources_t *resources)
{
    if (!resources) {
        debugf("character-select: validation failure condition=null_resources\n");
        return false;
    }
    bool valid = true;
    valid &= character_select_validate_sprite(
        "background", CHARACTER_SELECT_BACKGROUND, resources->background, 320, 240);
    valid &= character_select_validate_sprite(
        "player_select", CHARACTER_SELECT_PLAYER_SELECT,
        resources->player_select, 208, 32);
    valid &= character_select_validate_sprite(
        "x_name", CHARACTER_SELECT_X_NAME, resources->x_name, 128, 32);
    valid &= character_select_validate_sprite(
        "zero_name", CHARACTER_SELECT_ZERO_NAME, resources->zero_name, 64, 32);
    valid &= character_select_validate_sprite(
        "x_demo_idle", CHARACTER_SELECT_X_DEMO_IDLE,
        resources->x_demo_idle, 51, 48);
    valid &= character_select_validate_sprite(
        "zero_demo_idle", CHARACTER_SELECT_ZERO_DEMO_IDLE,
        resources->zero_demo_idle, 48, 48);
    valid &= character_select_validate_sprite(
        "x_portrait", CHARACTER_SELECT_X_PORTRAIT,
        resources->x_portrait, 192, 160);
    valid &= character_select_validate_sprite(
        "zero_portrait", CHARACTER_SELECT_ZERO_PORTRAIT,
        resources->zero_portrait, 192, 160);
    for (int i = 0; i < 3; i++) {
        valid &= character_select_validate_sprite(
            "cursor_x", i == 0 ? CHARACTER_SELECT_CURSOR_X :
                (i == 1 ? CHARACTER_SELECT_CURSOR_X_FRAME9 :
                           CHARACTER_SELECT_CURSOR_X_FRAME10),
            resources->cursor_x[i], 212, 180);
        valid &= character_select_validate_sprite(
            "cursor_zero", i == 0 ? CHARACTER_SELECT_CURSOR_ZERO :
                (i == 1 ? CHARACTER_SELECT_CURSOR_ZERO_FRAME12 :
                           CHARACTER_SELECT_CURSOR_ZERO_FRAME13),
            resources->cursor_zero[i], 212, 180);
    }
    valid &= character_select_x_demo_resources_are_valid(resources);
    valid &= character_select_zero_demo_resources_are_valid(resources);
    valid &= character_select_x_exit_resources_are_valid(resources);
    valid &= character_select_zero_exit_resources_are_valid(resources);
    return valid;
}

bool character_select_run(Character *selected_character_out)
{
    character_select_audio_t audio = { 0 };
    character_select_resources_t resources = { 0 };
    if (!character_select_audio_init(&audio)) {
        debugf("character-select: initialization failure condition=audio_init\n");
        return false;
    }
    character_select_log_heap("before_selector_initialization");
    if (!character_select_load_resources(&resources)) {
        debugf("character-select: initialization failure condition=resource_load\n");
        character_select_free_resources(&resources);
        character_select_audio_shutdown(&audio);
        character_select_log_heap("after_selector_failure_cleanup");
        return false;
    }
    if (!character_select_resources_are_valid(&resources)) {
        debugf("character-select: initialization failure condition=resource_validation\n");
        character_select_free_resources(&resources);
        character_select_audio_shutdown(&audio);
        character_select_log_heap("after_selector_failure_cleanup");
        return false;
    }
    character_select_log_heap("after_selector_initialization");

    Character selected_character = character_select_default_character(
        selected_character_out);
    character_select_origin_t x_origin = {
        CHARACTER_SELECT_X_START, CHARACTER_SELECT_ORIGIN_Y
    };
    character_select_origin_t zero_origin = {
        CHARACTER_SELECT_ZERO_START, CHARACTER_SELECT_ORIGIN_Y
    };
    character_select_state_t state = CHARACTER_SELECT_ENTRANCE;
    character_select_selector_animation_t selector_animation;
    character_select_selector_animation_reset(&selector_animation,
                                              selected_character);
    character_select_x_demo_state_t x_demo = { 0 };
    character_select_x_effect_state_t blast = { 0 };
    character_select_x_effect_state_t projectile = { 0 };
    character_select_zero_demo_state_t zero_demo = { 0 };
    character_select_x_effect_state_t saber = { 0 };
    character_select_x_demo_reset_idle(&x_demo);
    character_select_zero_demo_reset_idle(&zero_demo);
    character_select_exit_actor_t x_exit = { 0 };
    character_select_exit_actor_t zero_exit = { 0 };
    bool x_portrait_visible = true;
    bool zero_portrait_visible = true;
    uint16_t green_scene_hold_ticks = 0;
    uint16_t fade_elapsed_ticks = 0;
    static character_select_zero_saber_diagnostic_t zero_saber_diagnostic;
    zero_saber_diagnostic = (character_select_zero_saber_diagnostic_t){ 0 };
    uint32_t logical_tick = 0;
    uint32_t submitted_display_frame = 0;
    uint32_t last_submit_ticks = TICKS_READ();
    uint32_t last_wait_vblank_delta = 0;
    uint32_t last_wait_us = 0;
    character_select_scroll_text_t upper_text;
    character_select_scroll_text_t lower_text;
    character_select_scroll_text_reset(&upper_text, &lower_text);
    directional_input_state_t direction_state = { 0 };

    joypad_poll();
    directional_input_reset(
        &direction_state,
        joypad_get_buttons_held(JOYPAD_PORT_1),
        joypad_get_inputs(JOYPAD_PORT_1).stick_x);

    for (;;) {
        joypad_poll();
        character_select_audio_service(&audio);
        joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
        joypad_buttons_t released = joypad_get_buttons_released(JOYPAD_PORT_1);
        joypad_inputs_t inputs = joypad_get_inputs(JOYPAD_PORT_1);
        directional_input_t direction = directional_input_update(
            &direction_state, held, pressed, released, inputs.stick_x);

        if (state == CHARACTER_SELECT_ACTIVE) {
            Character previous_character = selected_character;
            int direction_pressed =
                directional_input_pressed_direction(&direction);
            if (direction_pressed < 0) {
                selected_character = CHARACTER_NORMAL_X;
            } else if (direction_pressed > 0) {
                selected_character = CHARACTER_ZERO;
            }
            if (selected_character != previous_character) {
                character_select_selector_animation_reset(
                    &selector_animation, selected_character);
                character_select_audio_play_navigation(&audio);
            }
            if (pressed.a) {
                character_select_audio_play_confirmation(&audio);
                if (selected_character_out) {
                    *selected_character_out = selected_character;
                }
                debugf("character-select: character selected=%s\n",
                       selected_character == CHARACTER_ZERO ? "ZERO" :
                                                               "NORMAL_X");
                /* Confirmation owns the scene immediately.  The selected
                 * character is locked by leaving ACTIVE; no later input is
                 * interpreted until the handoff completes. */
                character_select_exit_actor_reset(
                    &x_exit, false, selected_character == CHARACTER_NORMAL_X);
                character_select_exit_actor_reset(
                    &zero_exit, true, selected_character == CHARACTER_ZERO);
                x_portrait_visible = true;
                zero_portrait_visible = true;
                blast.active = false;
                projectile.active = false;
                saber.active = false;
                x_demo.firing = false;
                zero_demo.firing = false;
                state = CHARACTER_SELECT_EXIT_ANIMATION;
            }
        }

        surface_t *display = display_get();
        uint32_t draw_ticks = TICKS_READ();
        uint32_t vblank_at_draw = mmx4_display_vblank_count();
        uint32_t submit_interval_us = submitted_display_frame == 0 ? 0 :
            (uint32_t)TICKS_TO_US(TICKS_DISTANCE(last_submit_ticks, draw_ticks));
        rdpq_attach(display, NULL);
        character_select_draw(&resources, selected_character,
                              x_origin, zero_origin, &selector_animation,
                              &x_demo, &blast, &projectile, &zero_demo, &saber,
                              &zero_saber_diagnostic, submitted_display_frame,
                              logical_tick, vblank_at_draw,
                              last_wait_vblank_delta, last_wait_us,
                              submit_interval_us,
                              state, &upper_text, &lower_text,
                              &x_exit, &zero_exit, x_portrait_visible,
                              zero_portrait_visible, fade_elapsed_ticks);
        last_submit_ticks = draw_ticks;
        rdpq_detach_show();
        uint32_t wait_start_ticks = TICKS_READ();
        uint32_t submitted_vblank = mmx4_display_vblank_count();
        if (state == CHARACTER_SELECT_EXIT_FADE &&
            fade_elapsed_ticks >= CHARACTER_SELECT_FADE_DURATION_TICKS) {
            /* This iteration has submitted the fully black frame.  Wait for
             * the RSP before releasing any sprite referenced by the frame. */
            rspq_wait();
            character_select_free_resources(&resources);
            character_select_audio_shutdown(&audio);
            character_select_log_heap("after_selector_cleanup");
            return true;
        }
        character_select_wait_next_vblank(submitted_vblank);
        uint32_t wait_end_ticks = TICKS_READ();
        uint32_t after_wait_vblank = mmx4_display_vblank_count();
        last_wait_vblank_delta = after_wait_vblank - submitted_vblank;
        last_wait_us = (uint32_t)TICKS_TO_US(
            TICKS_DISTANCE(wait_start_ticks, wait_end_ticks));

        logical_tick++;
        if (state < CHARACTER_SELECT_EXIT_ANIMATION) {
            character_select_x_effects_update(&blast, &projectile);
#if CHARACTER_SELECT_ZERO_SABER_RUNTIME_DIAGNOSTIC
            character_select_zero_effect_update_diagnostic(
                &saber, &zero_saber_diagnostic, &zero_demo, logical_tick);
#else
            character_select_zero_effect_update(&saber);
#endif
            character_select_x_demo_update(&x_demo, &blast, selected_character);
            character_select_zero_demo_update(&zero_demo, &saber,
                                              selected_character,
                                              &zero_saber_diagnostic, logical_tick);
        }
        submitted_display_frame++;

        if (state == CHARACTER_SELECT_ENTRANCE) {
            if (x_origin.x < CHARACTER_SELECT_X_SETTLED) {
                x_origin.x += CHARACTER_SELECT_STEP;
            }
            if (zero_origin.x > CHARACTER_SELECT_ZERO_SETTLED) {
                zero_origin.x -= CHARACTER_SELECT_STEP;
            }
            if (x_origin.x == CHARACTER_SELECT_X_SETTLED &&
                zero_origin.x == CHARACTER_SELECT_ZERO_SETTLED) {
                state = CHARACTER_SELECT_ACTIVE;
                character_select_selector_animation_reset(
                    &selector_animation, selected_character);
                debugf("character-select: portraits settled at X=%d Zero=%d\n",
                       x_origin.x, zero_origin.x);
            }
        } else if (state == CHARACTER_SELECT_ACTIVE) {
            character_select_selector_animation_advance(&selector_animation);
            character_select_scroll_text_advance(&upper_text);
            character_select_scroll_text_advance(&lower_text);
        } else if (state == CHARACTER_SELECT_EXIT_ANIMATION) {
            character_select_exit_actor_advance(&x_exit, false);
            character_select_exit_actor_advance(&zero_exit, true);
            if (x_exit.phase1_ready && zero_exit.phase1_ready) {
                character_select_exit_start_phase2(&x_exit, false);
                character_select_exit_start_phase2(&zero_exit, true);
            }
            character_select_exit_portraits_advance(
                &x_origin, &zero_origin, &x_portrait_visible,
                &zero_portrait_visible);
            if (!x_exit.visible && !zero_exit.visible &&
                !x_portrait_visible && !zero_portrait_visible) {
                state = CHARACTER_SELECT_EXIT_HOLD;
                green_scene_hold_ticks = CHARACTER_SELECT_GREEN_SCENE_HOLD_TICKS;
                debugf("character-select: exit animation complete hold_ticks=%u\n",
                       (unsigned)green_scene_hold_ticks);
            }
        } else if (state == CHARACTER_SELECT_EXIT_HOLD) {
            if (green_scene_hold_ticks != 0) {
                green_scene_hold_ticks--;
            } else {
                state = CHARACTER_SELECT_EXIT_FADE;
                fade_elapsed_ticks = 0;
                debugf("character-select: fade begin duration_ticks=%u\n",
                       (unsigned)CHARACTER_SELECT_FADE_DURATION_TICKS);
            }
        } else if (state == CHARACTER_SELECT_EXIT_FADE) {
            if (fade_elapsed_ticks < CHARACTER_SELECT_FADE_DURATION_TICKS) {
                fade_elapsed_ticks++;
            }
        }
    }
}
