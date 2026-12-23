#ifndef MMX4_GAMEPLAY_CLOCK_TRACE_H
#define MMX4_GAMEPLAY_CLOCK_TRACE_H

#include <stdbool.h>
#include <stdint.h>

#ifndef GAMEPLAY_CLOCK_TRACE
#define GAMEPLAY_CLOCK_TRACE 0
#endif

/*
 * The trace is deliberately bounded around one deterministic interaction.
 * The projectile session budget is:
 *
 *   96 frames * (1 frame + 8 projectiles * (1 before + 4 intermediate +
 *                                      1 after + 1 collision))
 *   = 5,472 records.
 *
 * The core session budget is:
 *
 *   96 frames * (1 frame + 4 simulation ticks * 10 palette updates +
 *                4 cores * 2 snapshots + 8 projectile attacks * 2 records +
 *                1 effect summary)
 *   = 6,336 records.
 *
 * A record is 32 bytes. Two 8,192-record buffers therefore consume 512 KiB
 * only in the enabled diagnostic build. Overflow is recorded explicitly.
 */
#define GAMEPLAY_CLOCK_TRACE_CAPTURE_VBLANKS 96u
#define GAMEPLAY_CLOCK_TRACE_MAX_OUTER_FRAMES 96u
#define GAMEPLAY_CLOCK_TRACE_MAX_PROJECTILES 8u
#define GAMEPLAY_CLOCK_TRACE_EXPECTED_INTERMEDIATE_POSITIONS 4u
#define GAMEPLAY_CLOCK_TRACE_MAX_SIMULATION_TICKS 4u
#define GAMEPLAY_CLOCK_TRACE_PALETTE_ANIMATORS 10u
#define GAMEPLAY_CLOCK_TRACE_BUFFER_CAPACITY 8192u

#define GAMEPLAY_CLOCK_TRACE_PROJECTILE_RECORDS_PER_FRAME \
    (1u + GAMEPLAY_CLOCK_TRACE_MAX_PROJECTILES * \
        (1u + GAMEPLAY_CLOCK_TRACE_EXPECTED_INTERMEDIATE_POSITIONS + 1u + 1u))
#define GAMEPLAY_CLOCK_TRACE_CORE_RECORDS_PER_FRAME \
    (1u + GAMEPLAY_CLOCK_TRACE_MAX_SIMULATION_TICKS * \
        GAMEPLAY_CLOCK_TRACE_PALETTE_ANIMATORS + \
        4u * 2u + GAMEPLAY_CLOCK_TRACE_MAX_PROJECTILES * 2u + 1u)
#define GAMEPLAY_CLOCK_TRACE_REQUIRED_RECORDS \
    (GAMEPLAY_CLOCK_TRACE_MAX_OUTER_FRAMES * \
        GAMEPLAY_CLOCK_TRACE_CORE_RECORDS_PER_FRAME)

_Static_assert(GAMEPLAY_CLOCK_TRACE_BUFFER_CAPACITY >=
                   GAMEPLAY_CLOCK_TRACE_REQUIRED_RECORDS,
               "clock trace buffer is smaller than the calculated event budget");

typedef enum {
    GAMEPLAY_CLOCK_TRACE_SESSION_PROJECTILE = 0,
    GAMEPLAY_CLOCK_TRACE_SESSION_CORE = 1,
} gameplay_clock_trace_session_t;

typedef enum {
    GAMEPLAY_CLOCK_TRACE_EVENT_SESSION_BEGIN = 0,
    GAMEPLAY_CLOCK_TRACE_EVENT_FRAME,
    GAMEPLAY_CLOCK_TRACE_EVENT_PROJECTILE_POSITION,
    GAMEPLAY_CLOCK_TRACE_EVENT_PROJECTILE_COLLISION,
    GAMEPLAY_CLOCK_TRACE_EVENT_CORE_ATTACK,
    GAMEPLAY_CLOCK_TRACE_EVENT_CORE_FRAME,
    GAMEPLAY_CLOCK_TRACE_EVENT_PALETTE,
    GAMEPLAY_CLOCK_TRACE_EVENT_EFFECTS,
    GAMEPLAY_CLOCK_TRACE_EVENT_SESSION_END,
} gameplay_clock_trace_event_t;

#if GAMEPLAY_CLOCK_TRACE

void gameplay_clock_trace_init(void);

void gameplay_clock_trace_frame(uint32_t outer_frame,
                                uint32_t vblank,
                                uint32_t elapsed_vblanks,
                                uint32_t simulation_ticks);

void gameplay_clock_trace_projectile_motion(
    uint32_t outer_frame, uint32_t vblank, uint32_t slot,
    uint32_t token, int32_t x_before_fp, int32_t y_before_fp,
    int32_t velocity_x_fp, int32_t velocity_y_fp,
    uint32_t elapsed_vblanks, int32_t x_after_fp, int32_t y_after_fp,
    bool was_launched, bool active_after);

void gameplay_clock_trace_projectile_collision(
    uint32_t outer_frame, uint32_t vblank, uint32_t slot,
    uint32_t token, int32_t x_fp, int32_t y_fp, bool consumed);

void gameplay_clock_trace_set_context(uint32_t outer_frame,
                                      uint32_t vblank,
                                      uint32_t simulation_ticks);

void gameplay_clock_trace_core_attack(uint32_t core_index,
                                      uint32_t token,
                                      int damage,
                                      int result,
                                      int hp_before,
                                      int hp_after,
                                      int state_before,
                                      int state_after,
                                      int destruction_timer);

void gameplay_clock_trace_core_frame(uint32_t core_index,
                                     int hp,
                                     int state,
                                     int destruction_timer,
                                     uint32_t feedback_ticks,
                                     uint32_t palette_serial);

void gameplay_clock_trace_palette(uint32_t tick_index,
                                  uint32_t tick_count,
                                  uint32_t animator_index,
                                  uint32_t frame,
                                  uint32_t timer);

void gameplay_clock_trace_effects(uint32_t active_count,
                                  uint32_t first_index,
                                  uint32_t first_frame,
                                  uint32_t first_ticks,
                                  uint32_t dropped_spawns);

void gameplay_clock_trace_flush_if_ready(uint32_t outer_frame,
                                         uint32_t vblank);

bool gameplay_clock_trace_capture_active(void);

#else

static inline void gameplay_clock_trace_init(void) {}
static inline void gameplay_clock_trace_frame(uint32_t outer_frame,
                                              uint32_t vblank,
                                              uint32_t elapsed_vblanks,
                                              uint32_t simulation_ticks)
{
    (void)outer_frame;
    (void)vblank;
    (void)elapsed_vblanks;
    (void)simulation_ticks;
}
static inline void gameplay_clock_trace_projectile_motion(
    uint32_t outer_frame, uint32_t vblank, uint32_t slot,
    uint32_t token, int32_t x_before_fp, int32_t y_before_fp,
    int32_t velocity_x_fp, int32_t velocity_y_fp,
    uint32_t elapsed_vblanks, int32_t x_after_fp, int32_t y_after_fp,
    bool was_launched, bool active_after)
{
    (void)outer_frame;
    (void)vblank;
    (void)slot;
    (void)token;
    (void)x_before_fp;
    (void)y_before_fp;
    (void)velocity_x_fp;
    (void)velocity_y_fp;
    (void)elapsed_vblanks;
    (void)x_after_fp;
    (void)y_after_fp;
    (void)was_launched;
    (void)active_after;
}
static inline void gameplay_clock_trace_projectile_collision(
    uint32_t outer_frame, uint32_t vblank, uint32_t slot,
    uint32_t token, int32_t x_fp, int32_t y_fp, bool consumed)
{
    (void)outer_frame;
    (void)vblank;
    (void)slot;
    (void)token;
    (void)x_fp;
    (void)y_fp;
    (void)consumed;
}
static inline void gameplay_clock_trace_set_context(uint32_t outer_frame,
                                                    uint32_t vblank,
                                                    uint32_t simulation_ticks)
{
    (void)outer_frame;
    (void)vblank;
    (void)simulation_ticks;
}
static inline void gameplay_clock_trace_core_attack(uint32_t core_index,
                                                    uint32_t token,
                                                    int damage, int result,
                                                    int hp_before, int hp_after,
                                                    int state_before,
                                                    int state_after,
                                                    int destruction_timer)
{
    (void)core_index;
    (void)token;
    (void)damage;
    (void)result;
    (void)hp_before;
    (void)hp_after;
    (void)state_before;
    (void)state_after;
    (void)destruction_timer;
}
static inline void gameplay_clock_trace_core_frame(uint32_t core_index,
                                                   int hp, int state,
                                                   int destruction_timer,
                                                   uint32_t feedback_ticks,
                                                   uint32_t palette_serial)
{
    (void)core_index;
    (void)hp;
    (void)state;
    (void)destruction_timer;
    (void)feedback_ticks;
    (void)palette_serial;
}
static inline void gameplay_clock_trace_palette(uint32_t tick_index,
                                                uint32_t tick_count,
                                                uint32_t animator_index,
                                                uint32_t frame,
                                                uint32_t timer)
{
    (void)tick_index;
    (void)tick_count;
    (void)animator_index;
    (void)frame;
    (void)timer;
}
static inline void gameplay_clock_trace_effects(uint32_t active_count,
                                                uint32_t first_index,
                                                uint32_t first_frame,
                                                uint32_t first_ticks,
                                                uint32_t dropped_spawns)
{
    (void)active_count;
    (void)first_index;
    (void)first_frame;
    (void)first_ticks;
    (void)dropped_spawns;
}
static inline void gameplay_clock_trace_flush_if_ready(uint32_t outer_frame,
                                                       uint32_t vblank)
{
    (void)outer_frame;
    (void)vblank;
}
static inline bool gameplay_clock_trace_capture_active(void)
{
    return false;
}

#endif

#endif
