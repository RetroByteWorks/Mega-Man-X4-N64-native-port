#ifndef MMX4_STAGE_SEARCHLIGHT_H
#define MMX4_STAGE_SEARCHLIGHT_H

#include <stdbool.h>
#include <stdint.h>

#define STAGE_SEARCHLIGHT_VIEWPORT_WIDTH 320u
#define STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT 240u
#define STAGE_SEARCHLIGHT_DEFAULT_CAMERA_X 40
#define STAGE_SEARCHLIGHT_DEFAULT_CAMERA_Y 256
#define STAGE_SEARCHLIGHT_COUNT 11u
#define STAGE_SEARCHLIGHT_RECORD_ID_FONT 1u

typedef struct {
    int32_t top_x_fp;
    int32_t velocity_fp;
    int32_t acceleration_fp;
    int32_t base_speed_fp;
    uint8_t movement_state;
    uint8_t direction;
    uint8_t pause_timer;
    uint8_t active;
} stage_searchlight_beam_state_t;

typedef struct {
    int32_t simulation_camera_x[3];
    int32_t simulation_camera_y[3];
    int32_t previous_simulation_camera_x[3];
    int32_t previous_simulation_camera_y[3];
    int32_t render_camera_x[3];
    int32_t render_camera_y[3];
    uint32_t random_state;
    uint8_t visible_count;
    bool diagnostics_logged;
    bool initialized;
    stage_searchlight_beam_state_t beams[STAGE_SEARCHLIGHT_COUNT];
} stage_searchlight_t;

typedef enum {
    STAGE_SEARCHLIGHT_GROUP_BACKGROUND = 0,
    STAGE_SEARCHLIGHT_GROUP_FOREGROUND = 1,
} stage_searchlight_draw_group_t;

/* ST00_00's PS1 ordering lanes.  These are OT bucket numbers, not parallax
 * or semantic foreground/background labels. */
typedef enum {
    STAGE_SEARCHLIGHT_ORDERING_SLOT_3 = 3,
    STAGE_SEARCHLIGHT_ORDERING_SLOT_9 = 9,
    STAGE_SEARCHLIGHT_ORDERING_SLOT_10 = 10,
} stage_searchlight_ordering_lane_t;

void stage_searchlight_init(stage_searchlight_t *searchlight);

/* Updates only render-time camera values. It never advances movement or
 * lifecycle state and may therefore be called for an interpolated camera. */
void stage_searchlight_set_camera(stage_searchlight_t *searchlight,
                                  int16_t camera_world_x,
                                  int16_t camera_world_y);

/* Advance PS1-derived movement and lifecycle state exactly once. The caller
 * invokes this from the existing independent simulation-tick loop. */
void stage_searchlight_simulation_tick(stage_searchlight_t *searchlight,
                                       int16_t camera_world_x,
                                       int16_t camera_world_y);

/* Draw one ordered searchlight group with an independently scoped RDP state.
 * Background beams remain before the player; foreground beams are emitted
 * after the post-player terrain phase. Draw is side-effect free. */
void stage_searchlight_draw_group(
    const stage_searchlight_t *searchlight,
    stage_searchlight_draw_group_t group);

/* Draw exactly one PS1 ordering lane.  The function owns only the searchlight
 * RDP mode scope; it does not touch CI4 TMEM or TLUT residency. */
void stage_searchlight_draw_lane(
    const stage_searchlight_t *searchlight,
    stage_searchlight_ordering_lane_t lane);

void stage_searchlight_draw_background(const stage_searchlight_t *searchlight);
void stage_searchlight_draw_foreground(const stage_searchlight_t *searchlight);

/* Diagnostic-only labels. The implementation is compiled as a no-op unless
 * STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC is enabled. */
void stage_searchlight_draw_record_id_diagnostic(
    const stage_searchlight_t *searchlight);

#endif
