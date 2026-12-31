#ifndef MMX4_STAGE_ENTRY_CONTROLLER_H
#define MMX4_STAGE_ENTRY_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#include <joypad.h>

/* The entry phases are presentation-owned transition boundaries.  This
 * controller deliberately does not advance animation tables: READY and beam-
 * in presentation code will call the explicit boundary functions once their
 * terminal-step behavior is verified. */
typedef enum {
    STAGE_ENTRY_INACTIVE = 0,
    STAGE_ENTRY_READY,
    STAGE_ENTRY_READY_COMPLETE,
    STAGE_ENTRY_BEAM_IN,
    STAGE_ENTRY_LANDING,
    STAGE_ENTRY_ACTIVE,
} stage_entry_phase_t;

typedef struct {
    stage_entry_phase_t phase;
    bool enabled;
    bool player_visible;
    bool player_collision_eligible;
    bool gameplay_locked;
    uint32_t fixed_ticks;
} stage_entry_controller_t;

/* A disabled controller is the production default until READY and beam-in
 * assets/audio are integrated.  Reset is safe for fresh stage initialization
 * and does not alter the existing player spawn when disabled. */
void stage_entry_controller_init(stage_entry_controller_t *controller,
                                 bool enabled);
void stage_entry_controller_reset(stage_entry_controller_t *controller);

void stage_entry_controller_ready_complete(
    stage_entry_controller_t *controller);
void stage_entry_controller_beam_in_started(
    stage_entry_controller_t *controller);
void stage_entry_controller_landing_started(
    stage_entry_controller_t *controller);
void stage_entry_controller_landing_complete(
    stage_entry_controller_t *controller);

/* Call exactly once for every owed fixed simulation tick. */
bool stage_entry_controller_begin_tick(
    stage_entry_controller_t *controller);

bool stage_entry_controller_gameplay_locked(
    const stage_entry_controller_t *controller);
bool stage_entry_controller_player_visible(
    const stage_entry_controller_t *controller);
bool stage_entry_controller_player_collision_eligible(
    const stage_entry_controller_t *controller);
stage_entry_phase_t stage_entry_controller_phase(
    const stage_entry_controller_t *controller);

/* Held input remains available to the scheduler.  Only transient edges and
 * movement intent are filtered while the entry lock is active. */
void stage_entry_controller_filter_edges(
    const stage_entry_controller_t *controller,
    joypad_buttons_t *pressed, joypad_buttons_t *released,
    int *move_left, int *move_right, int *moving);

#endif
