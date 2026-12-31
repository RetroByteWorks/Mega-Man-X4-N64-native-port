#ifndef MMX4_STAGE_ENTRY_BEAM_IN_H
#define MMX4_STAGE_ENTRY_BEAM_IN_H

#include <stdbool.h>
#include <stdint.h>

#include "stage_entry_controller.h"

enum {
    STAGE_ENTRY_BEAM_CHARACTER_X = 0,
    STAGE_ENTRY_BEAM_CHARACTER_ZERO = 2,
};

typedef bool (*stage_entry_beam_ground_probe_fn)(
    int previous_player_top, int player_top, int *surface_top, void *context);

typedef struct {
    bool enabled;
    uint8_t character;
    uint8_t phase;
    uint8_t animation_index;
    uint8_t animation_step;
    uint16_t animation_ticks;
    uint32_t fixed_ticks;
    int player_top_fp;
    int ground_top_fp;
    bool visible;
    bool collision_eligible;
    bool completion_signaled;
} stage_entry_beam_in_t;

void stage_entry_beam_in_init(stage_entry_beam_in_t *beam, bool enabled,
                              uint8_t character);
void stage_entry_beam_in_reset(stage_entry_beam_in_t *beam, bool enabled,
                               uint8_t character);

/* Starts only after READY has signalled READY_COMPLETE. */
void stage_entry_beam_in_start(stage_entry_beam_in_t *beam,
                               stage_entry_controller_t *controller,
                               int *player_top_fp, int ground_top_fp);

/* Advances exactly one fixed simulation tick.  The probe is called after the
 * PS1-equivalent downward movement and may replace the flat fallback with the
 * existing stage terrain result. */
void stage_entry_beam_in_fixed_tick(
    stage_entry_beam_in_t *beam, stage_entry_controller_t *controller,
    int *player_top_fp, int ground_top_fp,
    stage_entry_beam_ground_probe_fn ground_probe, void *ground_context);

bool stage_entry_beam_in_active(const stage_entry_beam_in_t *beam);
bool stage_entry_beam_in_draw_active(const stage_entry_beam_in_t *beam);
uint8_t stage_entry_beam_in_frame(const stage_entry_beam_in_t *beam);
uint8_t stage_entry_beam_in_animation_step(
    const stage_entry_beam_in_t *beam);
int8_t stage_entry_beam_in_relative_step(
    const stage_entry_beam_in_t *beam);
bool stage_entry_beam_in_bounds(uint8_t character, uint8_t frame,
                                int *min_x, int *min_y,
                                int *width, int *height);

/* Convert a PS1 descriptor-relative vertical offset from the N64 player
 * rectangle bottom to the original player-object origin. */
int stage_entry_beam_in_draw_y(int player_y, int player_height,
                               int collision_bottom_offset, int min_y);

#endif
