#include "stage_entry_controller.h"

#include <string.h>

static void stage_entry_set_phase(stage_entry_controller_t *controller,
                                  stage_entry_phase_t phase)
{
    if (!controller) {
        return;
    }
    controller->phase = phase;
    controller->gameplay_locked =
        controller->enabled && phase != STAGE_ENTRY_INACTIVE &&
        phase != STAGE_ENTRY_ACTIVE;
    controller->player_visible =
        !controller->enabled || phase == STAGE_ENTRY_BEAM_IN ||
        phase == STAGE_ENTRY_LANDING || phase == STAGE_ENTRY_ACTIVE;
    controller->player_collision_eligible =
        !controller->enabled || phase == STAGE_ENTRY_ACTIVE;
}

void stage_entry_controller_init(stage_entry_controller_t *controller,
                                 bool enabled)
{
    if (!controller) {
        return;
    }
    memset(controller, 0, sizeof(*controller));
    controller->enabled = enabled;
    stage_entry_controller_reset(controller);
}

void stage_entry_controller_reset(stage_entry_controller_t *controller)
{
    if (!controller) {
        return;
    }
    controller->fixed_ticks = 0;
    stage_entry_set_phase(controller, controller->enabled
        ? STAGE_ENTRY_READY : STAGE_ENTRY_INACTIVE);
}

void stage_entry_controller_ready_complete(
    stage_entry_controller_t *controller)
{
    if (!controller || !controller->enabled ||
        controller->phase != STAGE_ENTRY_READY) {
        return;
    }
    stage_entry_set_phase(controller, STAGE_ENTRY_READY_COMPLETE);
}

void stage_entry_controller_beam_in_started(
    stage_entry_controller_t *controller)
{
    if (!controller || !controller->enabled ||
        controller->phase != STAGE_ENTRY_READY_COMPLETE) {
        return;
    }
    stage_entry_set_phase(controller, STAGE_ENTRY_BEAM_IN);
}

void stage_entry_controller_landing_started(
    stage_entry_controller_t *controller)
{
    if (!controller || !controller->enabled ||
        controller->phase != STAGE_ENTRY_BEAM_IN) {
        return;
    }
    stage_entry_set_phase(controller, STAGE_ENTRY_LANDING);
}

void stage_entry_controller_landing_complete(
    stage_entry_controller_t *controller)
{
    if (!controller || !controller->enabled ||
        (controller->phase != STAGE_ENTRY_BEAM_IN &&
         controller->phase != STAGE_ENTRY_LANDING)) {
        return;
    }
    stage_entry_set_phase(controller, STAGE_ENTRY_ACTIVE);
}

bool stage_entry_controller_begin_tick(
    stage_entry_controller_t *controller)
{
    if (!controller) {
        return false;
    }
    controller->fixed_ticks++;
    return controller->gameplay_locked;
}

bool stage_entry_controller_gameplay_locked(
    const stage_entry_controller_t *controller)
{
    return controller && controller->gameplay_locked;
}

bool stage_entry_controller_player_visible(
    const stage_entry_controller_t *controller)
{
    return !controller || controller->player_visible;
}

bool stage_entry_controller_player_collision_eligible(
    const stage_entry_controller_t *controller)
{
    return !controller || controller->player_collision_eligible;
}

stage_entry_phase_t stage_entry_controller_phase(
    const stage_entry_controller_t *controller)
{
    return controller ? controller->phase : STAGE_ENTRY_INACTIVE;
}

void stage_entry_controller_filter_edges(
    const stage_entry_controller_t *controller,
    joypad_buttons_t *pressed, joypad_buttons_t *released,
    int *move_left, int *move_right, int *moving)
{
    if (!controller || !controller->gameplay_locked) {
        return;
    }
    if (pressed) {
        pressed->raw = 0;
    }
    if (released) {
        released->raw = 0;
    }
    if (move_left) {
        *move_left = 0;
    }
    if (move_right) {
        *move_right = 0;
    }
    if (moving) {
        *moving = 0;
    }
}
