#include "stage_entry_beam_in.h"

#include <string.h>

typedef struct {
    uint8_t frame;
    int8_t relative_step;
    uint8_t duration;
} beam_animation_step_t;

/* D_80119504 / D_80119508, decoded from the verified PS1 initializer. */
static const beam_animation_step_t x_beam_steps[] = {
    { 126, 0, 96 },
};
static const beam_animation_step_t x_landing_steps[] = {
    { 127, 1, 4 }, { 128, 1, 4 }, { 129, 1, 3 }, { 130, 1, 2 },
    { 131, 1, 2 }, { 130, 1, 2 }, { 132, 1, 2 }, { 134, 1, 2 },
    { 133, 1, 2 }, { 135, 1, 4 }, { 136, 1, 4 }, { 137, 1, 4 },
    { 138, 1, 5 }, { 139, 1, 8 }, { 140, 1, 3 }, { 141, 1, 3 },
    { 142, 1, 33 }, { 142, 0, 96 },
};

/* D_8011A248 / D_8011A250, including the signed -1 loop. */
static const beam_animation_step_t zero_beam_steps[] = {
    { 53, 1, 2 }, { 54, -1, 2 },
};
static const beam_animation_step_t zero_landing_steps[] = {
    { 55, 1, 2 }, { 56, 1, 2 }, { 57, 1, 2 }, { 58, 1, 2 },
    { 59, 1, 2 }, { 60, 1, 2 }, { 247, 1, 2 }, { 248, 1, 2 },
    { 249, 1, 2 }, { 250, 1, 3 }, { 251, 1, 12 }, { 252, 1, 3 },
    { 253, 1, 3 }, { 253, 0, 96 },
};

static const beam_animation_step_t *beam_steps(uint8_t character,
                                                uint8_t animation,
                                                uint8_t *count)
{
    if (character == STAGE_ENTRY_BEAM_CHARACTER_ZERO) {
        if (animation == 1) {
            *count = (uint8_t)(sizeof(zero_landing_steps) /
                               sizeof(zero_landing_steps[0]));
            return zero_landing_steps;
        }
        *count = (uint8_t)(sizeof(zero_beam_steps) /
                           sizeof(zero_beam_steps[0]));
        return zero_beam_steps;
    }
    if (animation == 1) {
        *count = (uint8_t)(sizeof(x_landing_steps) /
                           sizeof(x_landing_steps[0]));
        return x_landing_steps;
    }
    *count = (uint8_t)(sizeof(x_beam_steps) / sizeof(x_beam_steps[0]));
    return x_beam_steps;
}

static const beam_animation_step_t *current_step(
    const stage_entry_beam_in_t *beam)
{
    uint8_t count = 0;
    const beam_animation_step_t *steps =
        beam_steps(beam->character, beam->animation_index, &count);
    return beam->animation_step < count ? &steps[beam->animation_step] : NULL;
}

static void set_animation(stage_entry_beam_in_t *beam, uint8_t animation)
{
    uint8_t count = 0;
    const beam_animation_step_t *steps =
        beam_steps(beam->character, animation, &count);
    beam->animation_index = animation;
    beam->animation_step = 0;
    beam->animation_ticks = count != 0 ? steps[0].duration : 0;
}

void stage_entry_beam_in_init(stage_entry_beam_in_t *beam, bool enabled,
                              uint8_t character)
{
    if (!beam) {
        return;
    }
    memset(beam, 0, sizeof(*beam));
    stage_entry_beam_in_reset(beam, enabled, character);
}

void stage_entry_beam_in_reset(stage_entry_beam_in_t *beam, bool enabled,
                               uint8_t character)
{
    if (!beam) {
        return;
    }
    beam->enabled = enabled;
    beam->character = character;
    beam->phase = 0;
    beam->animation_index = 0;
    beam->animation_step = 0;
    beam->animation_ticks = 0;
    beam->fixed_ticks = 0;
    beam->player_top_fp = 0;
    beam->ground_top_fp = 0;
    beam->visible = false;
    beam->collision_eligible = false;
    beam->completion_signaled = false;
}

void stage_entry_beam_in_start(stage_entry_beam_in_t *beam,
                               stage_entry_controller_t *controller,
                               int *player_top_fp, int ground_top_fp)
{
    if (!beam || !beam->enabled || beam->phase != 0 ||
        !controller || stage_entry_controller_phase(controller) !=
            STAGE_ENTRY_READY_COMPLETE || !player_top_fp) {
        return;
    }
    beam->phase = 1;
    beam->visible = true;
    beam->collision_eligible = false;
    beam->ground_top_fp = ground_top_fp;
    /* The PS1 entry starts 96 fixed ticks above the ground and descends at
     * eight pixels per tick (move_object subtracts y_vel). */
    beam->player_top_fp = ground_top_fp - 96 * 8 * 256;
    *player_top_fp = beam->player_top_fp;
    set_animation(beam, 0);
    stage_entry_controller_beam_in_started(controller);
}

static bool beam_reached_ground(stage_entry_beam_in_t *beam,
                                int previous_top, int current_top,
                                stage_entry_beam_ground_probe_fn probe,
                                void *context)
{
    int surface_top = beam->ground_top_fp;
    if (probe && probe(previous_top, current_top, &surface_top, context)) {
        beam->ground_top_fp = surface_top;
        return true;
    }
    return current_top >= beam->ground_top_fp;
}

void stage_entry_beam_in_fixed_tick(
    stage_entry_beam_in_t *beam, stage_entry_controller_t *controller,
    int *player_top_fp, int ground_top_fp,
    stage_entry_beam_ground_probe_fn ground_probe, void *ground_context)
{
    if (!beam || !beam->enabled || !controller || !player_top_fp ||
        (beam->phase != 1 && beam->phase != 2)) {
        return;
    }
    beam->fixed_ticks++;
    if (beam->phase == 1) {
        beam->ground_top_fp = ground_top_fp;
    }
    int previous_top = *player_top_fp;
    if (beam->phase == 1) {
        *player_top_fp += 8 * 256;
    }
    beam->player_top_fp = *player_top_fp;

    const beam_animation_step_t *step = current_step(beam);
    if (!step) {
        return;
    }
    if (beam->animation_ticks > 0) {
        beam->animation_ticks--;
    }
    if (beam->animation_ticks == 0) {
        uint8_t count = 0;
        const beam_animation_step_t *steps =
            beam_steps(beam->character, beam->animation_index, &count);
        int next = (int)beam->animation_step + step->relative_step;
        if (next < 0) {
            next = 0;
        } else if (next >= count) {
            next = count - 1;
        }
        beam->animation_step = (uint8_t)next;
        beam->animation_ticks = steps[beam->animation_step].duration;
        if (beam->phase == 2 &&
            steps[beam->animation_step].relative_step == 0) {
            beam->phase = 3;
            beam->visible = true;
            beam->collision_eligible = true;
            beam->completion_signaled = true;
            *player_top_fp = beam->ground_top_fp;
            beam->player_top_fp = *player_top_fp;
            stage_entry_controller_landing_complete(controller);
        }
    }

    if (beam->phase == 1 && beam_reached_ground(
            beam, previous_top, *player_top_fp, ground_probe, ground_context)) {
        *player_top_fp = beam->ground_top_fp;
        beam->player_top_fp = *player_top_fp;
        beam->phase = 2;
        set_animation(beam, 1);
        stage_entry_controller_landing_started(controller);
    }
}

bool stage_entry_beam_in_active(const stage_entry_beam_in_t *beam)
{
    return beam && beam->enabled && beam->phase != 0 && beam->phase != 3;
}

bool stage_entry_beam_in_draw_active(const stage_entry_beam_in_t *beam)
{
    return stage_entry_beam_in_active(beam);
}

uint8_t stage_entry_beam_in_frame(const stage_entry_beam_in_t *beam)
{
    const beam_animation_step_t *step = beam ? current_step(beam) : NULL;
    return step ? step->frame : 0;
}

uint8_t stage_entry_beam_in_animation_step(
    const stage_entry_beam_in_t *beam)
{
    return beam ? beam->animation_step : 0;
}

int8_t stage_entry_beam_in_relative_step(
    const stage_entry_beam_in_t *beam)
{
    const beam_animation_step_t *step = beam ? current_step(beam) : NULL;
    return step ? step->relative_step : 0;
}

bool stage_entry_beam_in_bounds(uint8_t character, uint8_t frame,
                                int *min_x, int *min_y,
                                int *width, int *height)
{
    int x0, y0, x1, y1;
    if (character == STAGE_ENTRY_BEAM_CHARACTER_ZERO) {
        if (frame == 53 || frame == 54) { x0 = -6; y0 = -54; x1 = 10; y1 = 26; }
        else if (frame == 55) { x0 = -14; y0 = -30; x1 = 18; y1 = 34; }
        else if (frame == 56) { x0 = -14; y0 = -6; x1 = 18; y1 = 26; }
        else if (frame == 248) { x0 = -30; y0 = -38; x1 = 18; y1 = 26; }
        else if (frame >= 249 && frame <= 253) { x0 = -22; y0 = -38; x1 = 26; y1 = 26; }
        else if (frame == 57 || frame == 58 || frame == 59 ||
                 frame == 60 || frame == 247) { x0 = -30; y0 = -38; x1 = 34; y1 = 26; }
        else return false;
    } else if (frame == 126) {
        x0 = -8; y0 = -56; x1 = 8; y1 = 24;
    } else if (frame == 127) {
        x0 = -16; y0 = -40; x1 = 16; y1 = 24;
    } else if (frame == 128) {
        x0 = -34; y0 = -9; x1 = 30; y1 = 23;
    } else if (frame == 129 || frame == 130 || frame == 131 ||
               frame == 132 || frame == 134) {
        x0 = -34; y0 = -25; x1 = 30; y1 = 39;
    } else if (frame == 133) {
        x0 = -26; y0 = -17; x1 = 22; y1 = 31;
    } else if (frame == 135 || frame == 136) {
        x0 = -18; y0 = -25; x1 = 30; y1 = 23;
    } else if (frame == 137) {
        x0 = -19; y0 = -25; x1 = 29; y1 = 23;
    } else if (frame == 138 || frame == 139) {
        x0 = -12; y0 = -33; x1 = 20; y1 = 31;
    } else if (frame == 140) {
        x0 = -32; y0 = -24; x1 = 36; y1 = 24;
    } else if (frame == 141) {
        x0 = -34; y0 = -25; x1 = 35; y1 = 23;
    } else if (frame == 142) {
        x0 = -19; y0 = -25; x1 = 29; y1 = 23;
    } else return false;
    if (min_x) *min_x = x0;
    if (min_y) *min_y = y0;
    if (width) *width = x1 - x0;
    if (height) *height = y1 - y0;
    return true;
}

int stage_entry_beam_in_draw_y(int player_y, int player_height,
                               int collision_bottom_offset, int min_y)
{
    return player_y + player_height - collision_bottom_offset + min_y;
}
