#include "gameplay_clock_trace.h"

#if GAMEPLAY_CLOCK_TRACE

#include <libdragon.h>

#include "combat_effects.h"

typedef struct {
    uint32_t vblank;
    uint32_t outer_frame;
    uint32_t token;
    int32_t value0;
    int32_t value1;
    int32_t value2;
    int32_t value3;
    uint8_t session;
    uint8_t event;
    uint8_t slot;
    uint8_t tick;
} gameplay_clock_trace_record_t;

_Static_assert(sizeof(gameplay_clock_trace_record_t) == 32,
               "clock trace record size changed; recalculate memory overhead");

typedef struct {
    gameplay_clock_trace_record_t records[GAMEPLAY_CLOCK_TRACE_BUFFER_CAPACITY];
    uint32_t count;
    uint32_t overflow;
    uint32_t start_vblank;
    uint32_t end_vblank;
    bool active;
    bool flush_pending;
} gameplay_clock_trace_session_state_t;

static gameplay_clock_trace_session_state_t trace_sessions[2];
static uint32_t trace_outer_frame;
static uint32_t trace_vblank;
static uint32_t trace_simulation_ticks;

extern uint32_t mmx4_display_vblank_count(void);

static gameplay_clock_trace_session_state_t *session_state(
    gameplay_clock_trace_session_t session)
{
    return &trace_sessions[(unsigned)session];
}

static void begin_session(gameplay_clock_trace_session_t session,
                          uint32_t vblank, uint32_t outer_frame)
{
    gameplay_clock_trace_session_state_t *state = session_state(session);
    if (state->active || state->flush_pending) {
        return;
    }
    state->count = 0;
    state->overflow = 0;
    state->start_vblank = vblank;
    state->end_vblank = vblank + GAMEPLAY_CLOCK_TRACE_CAPTURE_VBLANKS;
    state->active = true;
    state->flush_pending = false;
    if (state->count < GAMEPLAY_CLOCK_TRACE_BUFFER_CAPACITY) {
        state->records[state->count++] = (gameplay_clock_trace_record_t){
            .vblank = vblank,
            .outer_frame = outer_frame,
            .session = (uint8_t)session,
            .event = GAMEPLAY_CLOCK_TRACE_EVENT_SESSION_BEGIN,
        };
    }
}

static void push_record(gameplay_clock_trace_session_t session,
                        gameplay_clock_trace_event_t event,
                        uint32_t token, uint32_t outer_frame,
                        uint32_t vblank, uint32_t slot,
                        uint32_t tick, int32_t value0, int32_t value1,
                        int32_t value2, int32_t value3)
{
    gameplay_clock_trace_session_state_t *state = session_state(session);
    if (!state->active || state->count >= GAMEPLAY_CLOCK_TRACE_BUFFER_CAPACITY) {
        if (state->active) {
            state->overflow++;
        }
        return;
    }
    state->records[state->count++] = (gameplay_clock_trace_record_t){
        .vblank = vblank,
        .outer_frame = outer_frame,
        .token = token,
        .value0 = value0,
        .value1 = value1,
        .value2 = value2,
        .value3 = value3,
        .session = (uint8_t)session,
        .event = (uint8_t)event,
        .slot = (uint8_t)slot,
        .tick = (uint8_t)tick,
    };
}

static void finish_ready_sessions(uint32_t vblank)
{
    for (unsigned session = 0; session < 2; session++) {
        gameplay_clock_trace_session_state_t *state = &trace_sessions[session];
        if (state->active && (uint32_t)(vblank - state->end_vblank) < 0x80000000u) {
            state->active = false;
            state->flush_pending = true;
        }
    }
}

void gameplay_clock_trace_init(void)
{
    trace_sessions[0] = (gameplay_clock_trace_session_state_t){ 0 };
    trace_sessions[1] = (gameplay_clock_trace_session_state_t){ 0 };
    trace_outer_frame = 0;
    trace_vblank = 0;
    trace_simulation_ticks = 0;
}

void gameplay_clock_trace_frame(uint32_t outer_frame,
                                uint32_t vblank,
                                uint32_t elapsed_vblanks,
                                uint32_t simulation_ticks)
{
    trace_outer_frame = outer_frame;
    trace_vblank = vblank;
    trace_simulation_ticks = simulation_ticks;
    finish_ready_sessions(vblank);
    for (unsigned session = 0; session < 2; session++) {
        gameplay_clock_trace_session_state_t *state = &trace_sessions[session];
        if (state->active) {
            push_record((gameplay_clock_trace_session_t)session,
                        GAMEPLAY_CLOCK_TRACE_EVENT_FRAME, 0, outer_frame,
                        vblank, 0, (uint32_t)simulation_ticks,
                        (int32_t)elapsed_vblanks,
                        (int32_t)simulation_ticks, 0, 0);
        }
    }
}

void gameplay_clock_trace_projectile_motion(
    uint32_t outer_frame, uint32_t vblank, uint32_t slot,
    uint32_t token, int32_t x_before_fp, int32_t y_before_fp,
    int32_t velocity_x_fp, int32_t velocity_y_fp,
    uint32_t elapsed_vblanks, int32_t x_after_fp, int32_t y_after_fp,
    bool was_launched, bool active_after)
{
    if (!was_launched && !active_after) {
        return;
    }
    begin_session(GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE,
                  vblank, outer_frame);
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE,
                GAMEPLAY_CLOCK_TRACE_EVENT_PROJECTILE_POSITION, token,
                outer_frame, vblank, slot, 0, x_before_fp, y_before_fp,
                (int32_t)elapsed_vblanks, was_launched ? 1 : 0);
    if (was_launched) {
        for (uint32_t step = 1; step <= elapsed_vblanks; step++) {
            int32_t x = x_before_fp + velocity_x_fp * (int32_t)step;
            int32_t y = y_before_fp + velocity_y_fp * (int32_t)step;
            push_record(GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE,
                        GAMEPLAY_CLOCK_TRACE_EVENT_PROJECTILE_POSITION,
                        token, outer_frame, vblank, slot, step, x, y,
                        velocity_x_fp, velocity_y_fp);
        }
    }
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE,
                GAMEPLAY_CLOCK_TRACE_EVENT_PROJECTILE_POSITION, token,
                outer_frame, vblank, slot, 0, x_after_fp, y_after_fp,
                (int32_t)elapsed_vblanks, active_after ? 1 : 0);
}

void gameplay_clock_trace_projectile_collision(
    uint32_t outer_frame, uint32_t vblank, uint32_t slot,
    uint32_t token, int32_t x_fp, int32_t y_fp, bool consumed)
{
    begin_session(GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE,
                  vblank, outer_frame);
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE,
                GAMEPLAY_CLOCK_TRACE_EVENT_PROJECTILE_COLLISION, token,
                outer_frame, vblank, slot, 0, x_fp, y_fp,
                consumed ? 1 : 0, 0);
}

void gameplay_clock_trace_set_context(uint32_t outer_frame,
                                      uint32_t vblank,
                                      uint32_t simulation_ticks)
{
    trace_outer_frame = outer_frame;
    trace_vblank = vblank;
    trace_simulation_ticks = simulation_ticks;
}

void gameplay_clock_trace_core_attack(uint32_t core_index,
                                      uint32_t token,
                                      int damage,
                                      int result,
                                      int hp_before,
                                      int hp_after,
                                      int state_before,
                                      int state_after,
                                      int destruction_timer)
{
    begin_session(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                  trace_vblank, trace_outer_frame);
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                GAMEPLAY_CLOCK_TRACE_EVENT_CORE_ATTACK, token,
                trace_outer_frame, trace_vblank, core_index,
                trace_simulation_ticks, damage, result, hp_before,
                hp_after);
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                GAMEPLAY_CLOCK_TRACE_EVENT_CORE_FRAME, token,
                trace_outer_frame, trace_vblank, core_index,
                trace_simulation_ticks, state_before, state_after,
                destruction_timer, 0);
}

void gameplay_clock_trace_core_frame(uint32_t core_index,
                                     int hp,
                                     int state,
                                     int destruction_timer,
                                     uint32_t feedback_ticks,
                                     uint32_t palette_serial)
{
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                GAMEPLAY_CLOCK_TRACE_EVENT_CORE_FRAME, 0,
                trace_outer_frame, trace_vblank, core_index,
                trace_simulation_ticks, hp, state, destruction_timer,
                (int32_t)feedback_ticks);
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                GAMEPLAY_CLOCK_TRACE_EVENT_CORE_FRAME, palette_serial,
                trace_outer_frame, trace_vblank, core_index,
                trace_simulation_ticks, 0, 0, 0, 0);
}

void gameplay_clock_trace_palette(uint32_t tick_index,
                                  uint32_t tick_count,
                                  uint32_t animator_index,
                                  uint32_t frame,
                                  uint32_t timer)
{
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                GAMEPLAY_CLOCK_TRACE_EVENT_PALETTE, 0,
                trace_outer_frame, trace_vblank, animator_index,
                tick_index, (int32_t)frame, (int32_t)timer,
                (int32_t)tick_count, 0);
}

void gameplay_clock_trace_effects(uint32_t active_count,
                                  uint32_t first_index,
                                  uint32_t first_frame,
                                  uint32_t first_ticks,
                                  uint32_t dropped_spawns)
{
    push_record(GAMEPLAY_CLOCK_TRACE_SESSION_CORE,
                GAMEPLAY_CLOCK_TRACE_EVENT_EFFECTS, dropped_spawns,
                trace_outer_frame, trace_vblank, first_index,
                trace_simulation_ticks, (int32_t)active_count,
                (int32_t)first_frame, (int32_t)first_ticks, 0);
}

static const char *session_name(unsigned session)
{
    return session == GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE
        ? "projectile" : "core";
}

static void flush_session(unsigned session, uint32_t outer_frame,
                          uint32_t vblank)
{
    gameplay_clock_trace_session_state_t *state = &trace_sessions[session];
    (void)vblank;
    uint32_t flush_start_vblank = mmx4_display_vblank_count();
    debugf("clock-trace flush-begin session=%s records=%u overflow=%u "
           "capture=[%u,%u] flush_start_vblank=%u flush_start_frame=%u\n",
           session_name(session), (unsigned)state->count,
           (unsigned)state->overflow, (unsigned)state->start_vblank,
           (unsigned)state->end_vblank, (unsigned)flush_start_vblank,
           (unsigned)outer_frame);
    for (uint32_t index = 0; index < state->count; index++) {
        const gameplay_clock_trace_record_t *record = &state->records[index];
        debugf("clock-trace rec session=%u event=%u vblank=%u frame=%u "
               "slot=%u tick=%u token=%u v0=%d v1=%d v2=%d v3=%d\n",
               (unsigned)record->session, (unsigned)record->event,
               (unsigned)record->vblank, (unsigned)record->outer_frame,
               (unsigned)record->slot, (unsigned)record->tick,
               (unsigned)record->token, (int)record->value0,
               (int)record->value1, (int)record->value2,
               (int)record->value3);
    }
    uint32_t flush_end_vblank = mmx4_display_vblank_count();
    debugf("clock-trace flush-end session=%s flush_vblank=[%u,%u] "
           "flush_frames_start=%u end_frame=%u excluded=1\n",
           session_name(session), (unsigned)flush_start_vblank,
           (unsigned)flush_end_vblank, (unsigned)outer_frame,
           (unsigned)(outer_frame + (flush_end_vblank - flush_start_vblank)));
    state->count = 0;
    state->overflow = 0;
    state->flush_pending = false;
}

void gameplay_clock_trace_flush_if_ready(uint32_t outer_frame,
                                         uint32_t vblank)
{
    finish_ready_sessions(vblank);
    for (unsigned session = 0; session < 2; session++) {
        if (trace_sessions[session].flush_pending) {
            flush_session(session, outer_frame, vblank);
        }
    }
}

bool gameplay_clock_trace_capture_active(void)
{
    return trace_sessions[0].active || trace_sessions[1].active;
}

#endif
