#include "stage_enemy_framebuffer_diagnostic.h"

#include <string.h>

#ifndef STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL
#define STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL 0
#endif

#define DIAGNOSTIC_SCREEN_WIDTH 320
#define DIAGNOSTIC_SCREEN_HEIGHT 240
#define DIAGNOSTIC_MAX_WIDTH 64
#define DIAGNOSTIC_MAX_HEIGHT 72
#define DIAGNOSTIC_MAX_PIXELS \
    (DIAGNOSTIC_MAX_WIDTH * DIAGNOSTIC_MAX_HEIGHT)
#define DIAGNOSTIC_POSE_COUNT 4
#define DIAGNOSTIC_PENDING_COUNT 32
#define DIAGNOSTIC_TMEM_TEXTURE_BYTES 2048
#define DIAGNOSTIC_ALL_POSES ((1u << DIAGNOSTIC_POSE_COUNT) - 1u)

typedef struct {
    bool valid;
    uint8_t frame_id;
    uint32_t captures;
    uint32_t opaque_mismatches;
    uint32_t transparent_mismatches;
    uint32_t cross_condition_mismatches;
    uint32_t cross_opaque_mismatches;
    uint32_t cross_transparent_mismatches;
    uint32_t static_mismatches;
    uint32_t static_opaque_mismatches;
    uint32_t static_transparent_mismatches;
    uint32_t expected_opaque_mismatches;
    int first_x;
    int first_y;
    int first_static_x;
    int first_static_y;
    int first_expected_x;
    int first_expected_y;
    uint16_t pitch;
    uint16_t rows_per_upload;
    uint8_t subdivisions;
    bool fits_tmem;
    sprite_t *sprite;
    int anchor_x;
    int anchor_y;
    uint32_t submissions;
} diagnostic_stats_t;

typedef struct {
    bool valid;
    surface_t *surface;
    uint8_t condition;
    uint8_t pose;
    uint8_t frame_id;
    sprite_t *sprite;
    int draw_x;
    int draw_y;
    int anchor_x;
    int anchor_y;
    uint16_t pitch;
    uint16_t rows_per_upload;
    uint8_t subdivisions;
    bool fits_tmem;
    uint32_t submissions;
    bool flip_x;
} diagnostic_pending_t;

typedef struct {
    bool valid;
    uint8_t frame_id;
    uint16_t pixels[DIAGNOSTIC_MAX_PIXELS];
} diagnostic_baseline_t;

typedef struct {
    bool active;
    bool fixed_scene_initialized;
    bool stop_requested;
    bool reported;
    uint8_t condition;
    uint8_t current_step;
    uint8_t last_step;
    bool have_last_step;
    uint32_t normal_loops;
    uint32_t no_post_loops;
    uint32_t pending_count;
    uint32_t sequence;
    surface_t *display_surface;
    sprite_t *sprite;
    uint8_t frame_id;
    int draw_x;
    int draw_y;
    int anchor_x;
    int anchor_y;
    int fixed_player_x_fp;
    int fixed_player_y_fp;
    int fixed_camera_x;
    int fixed_camera_y;
    uint16_t pitch;
    uint16_t rows_per_upload;
    uint8_t subdivisions;
    bool fits_tmem;
    uint32_t submissions;
    bool flip_x;
    bool capture_this_frame;
    uint8_t capture_pose;
    uint16_t scratch[DIAGNOSTIC_MAX_PIXELS];
    diagnostic_baseline_t completed_baseline[2][DIAGNOSTIC_POSE_COUNT];
    diagnostic_baseline_t intermediate_baseline[2][DIAGNOSTIC_POSE_COUNT];
    diagnostic_baseline_t last_completed[2];
    diagnostic_baseline_t last_intermediate[2];
    diagnostic_stats_t completed[2][DIAGNOSTIC_POSE_COUNT];
    diagnostic_stats_t intermediate[2][DIAGNOSTIC_POSE_COUNT];
    diagnostic_pending_t pending[DIAGNOSTIC_PENDING_COUNT];
} diagnostic_state_t;

static diagnostic_state_t diagnostic;

static int pose_index_for_frame(uint8_t frame_id)
{
    switch (frame_id) {
    case 0x00: return 0;
    case 0x14: return 1;
    case 0x15: return 2;
    case 0x16: return 3;
    default: return -1;
    }
}

static uint16_t aligned_pitch(const sprite_t *sprite)
{
    surface_t pixels;
    if (!sprite) {
        return 0;
    }
    pixels = sprite_get_pixels((sprite_t *)sprite);
    return pixels.stride;
}

static uint8_t upload_subdivisions(const sprite_t *sprite, uint16_t pitch)
{
    surface_t pixels;
    uint32_t rows_per_upload;
    if (!sprite || pitch == 0) {
        return 0;
    }
    pixels = sprite_get_pixels((sprite_t *)sprite);
    rows_per_upload = DIAGNOSTIC_TMEM_TEXTURE_BYTES / pitch;
    if (rows_per_upload == 0) {
        return 0;
    }
    return (uint8_t)((pixels.height + rows_per_upload - 1u) /
                     rows_per_upload);
}

static uint16_t upload_rows_per_strip(uint16_t pitch)
{
    return pitch ? (uint16_t)(DIAGNOSTIC_TMEM_TEXTURE_BYTES / pitch) : 0;
}

static uint8_t sprite_index_at(sprite_t *sprite, int x, int y)
{
    surface_t pixels;
    const uint8_t *row;
    if (!sprite || x < 0 || y < 0 || x >= sprite->width ||
        y >= sprite->height) {
        return 0;
    }
    pixels = sprite_get_pixels(sprite);
    row = (const uint8_t *)pixels.buffer + y * pixels.stride;
    return (x & 1) ? (row[x / 2] & 0x0Fu) : (row[x / 2] >> 4);
}

static bool sprite_pixel_opaque(sprite_t *sprite, int x, int y)
{
    uint16_t *palette;
    uint8_t index;

    if (!sprite || x < 0 || y < 0 || x >= sprite->width ||
        y >= sprite->height) {
        return false;
    }
    index = sprite_index_at(sprite, x, y);
    palette = sprite_get_palette(sprite);
    return palette ? ((palette[index] & 1u) != 0) : index != 0;
}

static bool destination_pixel_opaque(sprite_t *sprite, int x, int y)
{
    int source_x = diagnostic.flip_x ? sprite->width - 1 - x : x;
    return sprite_pixel_opaque(sprite, source_x, y);
}

static uint16_t framebuffer_pixel(surface_t *surface, int x, int y)
{
    const uint8_t *row;
    if (!surface || !surface->buffer || x < 0 || y < 0 ||
        x >= surface->width || y >= surface->height) {
        return 0;
    }
    row = (const uint8_t *)surface->buffer + y * surface->stride;
    return ((const uint16_t *)row)[x];
}

static uint32_t capture_roi(surface_t *surface, sprite_t *sprite,
                            int draw_x, int draw_y)
{
    int x;
    int y;
    uint32_t count = 0;

    if (!surface || !surface->buffer || !sprite || sprite->width >
            DIAGNOSTIC_MAX_WIDTH || sprite->height > DIAGNOSTIC_MAX_HEIGHT) {
        return 0;
    }
    data_cache_hit_invalidate(surface->buffer,
                              (unsigned long)surface->stride * surface->height);
    for (y = 0; y < sprite->height; y++) {
        for (x = 0; x < sprite->width; x++) {
            diagnostic.scratch[y * DIAGNOSTIC_MAX_WIDTH + x] =
                framebuffer_pixel(surface, draw_x + x, draw_y + y);
            count++;
        }
    }
    return count;
}

static void stats_metadata(diagnostic_stats_t *stats, uint8_t frame_id,
                           sprite_t *sprite, uint16_t pitch,
                           uint16_t rows_per_upload, uint8_t subdivisions,
                           bool fits_tmem,
                           int anchor_x, int anchor_y, uint32_t submissions)
{
    bool was_valid;
    if (!stats) {
        return;
    }
    was_valid = stats->valid;
    stats->valid = true;
    stats->frame_id = frame_id;
    stats->pitch = pitch;
    stats->rows_per_upload = rows_per_upload;
    stats->subdivisions = subdivisions;
    stats->fits_tmem = fits_tmem;
    stats->sprite = sprite;
    stats->anchor_x = anchor_x;
    stats->anchor_y = anchor_y;
    stats->submissions = submissions;
    if (!was_valid) {
        stats->first_x = -1;
        stats->first_y = -1;
        stats->first_static_x = -1;
        stats->first_static_y = -1;
        stats->first_expected_x = -1;
        stats->first_expected_y = -1;
    }
}

static void compare_pixels(diagnostic_stats_t *stats,
                           const diagnostic_baseline_t *baseline,
                           sprite_t *sprite, int draw_x, int draw_y,
                           bool cross_condition)
{
    int x;
    int y;

    if (!stats || !baseline || !baseline->valid || !sprite) {
        return;
    }
    for (y = 0; y < sprite->height; y++) {
        for (x = 0; x < sprite->width; x++) {
            uint32_t offset = (uint32_t)y * DIAGNOSTIC_MAX_WIDTH + x;
            int screen_x = draw_x + x;
            int screen_y = draw_y + y;
            if (screen_x < 0 || screen_y < 0 ||
                screen_x >= DIAGNOSTIC_SCREEN_WIDTH ||
                screen_y >= DIAGNOSTIC_SCREEN_HEIGHT) {
                continue;
            }
            if (diagnostic.scratch[offset] != baseline->pixels[offset]) {
                bool opaque = destination_pixel_opaque(sprite, x, y);
                if (cross_condition) {
                    stats->cross_condition_mismatches++;
                    if (opaque) {
                        stats->cross_opaque_mismatches++;
                    } else {
                        stats->cross_transparent_mismatches++;
                    }
                }
                if (opaque) {
                    stats->opaque_mismatches++;
                } else {
                    stats->transparent_mismatches++;
                }
                if (stats->first_x < 0) {
                    stats->first_x = screen_x;
                    stats->first_y = screen_y;
                }
            }
        }
    }
}

static void compare_static_pixels(diagnostic_stats_t *stats,
                                  const diagnostic_baseline_t *previous,
                                  sprite_t *sprite, int draw_x, int draw_y)
{
    int x;
    int y;

    if (!stats || !previous || !previous->valid || !sprite) {
        return;
    }
    for (y = 0; y < sprite->height; y++) {
        for (x = 0; x < sprite->width; x++) {
            uint32_t offset = (uint32_t)y * DIAGNOSTIC_MAX_WIDTH + x;
            int screen_x = draw_x + x;
            int screen_y = draw_y + y;
            if (screen_x < 0 || screen_y < 0 ||
                screen_x >= DIAGNOSTIC_SCREEN_WIDTH ||
                screen_y >= DIAGNOSTIC_SCREEN_HEIGHT) {
                continue;
            }
            if (diagnostic.scratch[offset] != previous->pixels[offset]) {
                bool opaque = destination_pixel_opaque(sprite, x, y);
                stats->static_mismatches++;
                if (opaque) {
                    stats->static_opaque_mismatches++;
                } else {
                    stats->static_transparent_mismatches++;
                }
                if (stats->first_static_x < 0) {
                    stats->first_static_x = screen_x;
                    stats->first_static_y = screen_y;
                }
            }
        }
    }
}

static void verify_expected_pixels(diagnostic_stats_t *stats,
                                   sprite_t *sprite, int draw_x, int draw_y,
                                   bool flip_x)
{
    uint16_t *palette;
    int x;
    int y;

    if (!stats || !sprite || !sprite_get_palette(sprite)) {
        return;
    }
    palette = sprite_get_palette(sprite);
    for (y = 0; y < sprite->height; y++) {
        for (x = 0; x < sprite->width; x++) {
            int source_x = flip_x ? sprite->width - 1 - x : x;
            uint8_t index = sprite_index_at(sprite, source_x, y);
            int screen_x = draw_x + x;
            int screen_y = draw_y + y;
            uint32_t offset = (uint32_t)y * DIAGNOSTIC_MAX_WIDTH + x;
            if (screen_x < 0 || screen_y < 0 ||
                screen_x >= DIAGNOSTIC_SCREEN_WIDTH ||
                screen_y >= DIAGNOSTIC_SCREEN_HEIGHT ||
                !(palette[index] & 1u)) {
                continue;
            }
            if (diagnostic.scratch[offset] != palette[index]) {
                stats->expected_opaque_mismatches++;
                if (stats->first_expected_x < 0) {
                    stats->first_expected_x = screen_x;
                    stats->first_expected_y = screen_y;
                }
            }
        }
    }
}

static void capture_compare(surface_t *surface, sprite_t *sprite,
                            int draw_x, int draw_y, uint8_t condition,
                            uint8_t pose, bool intermediate)
{
    diagnostic_baseline_t *baselines;
    diagnostic_stats_t *stats;
    uint32_t pixels;

    if (!surface || !sprite || pose >= DIAGNOSTIC_POSE_COUNT) {
        return;
    }
    pixels = capture_roi(surface, sprite, draw_x, draw_y);
    if (!pixels) {
        return;
    }
    baselines = intermediate ? diagnostic.intermediate_baseline[condition]
                             : diagnostic.completed_baseline[condition];
    stats = intermediate ? &diagnostic.intermediate[condition][pose]
                         : &diagnostic.completed[condition][pose];
    stats_metadata(stats, diagnostic.frame_id, sprite, diagnostic.pitch,
                   diagnostic.rows_per_upload, diagnostic.subdivisions,
                   diagnostic.fits_tmem,
                   diagnostic.anchor_x, diagnostic.anchor_y,
                   diagnostic.submissions);
    stats->captures++;
    if (!baselines[pose].valid) {
        memcpy(baselines[pose].pixels, diagnostic.scratch,
               pixels * sizeof(diagnostic.scratch[0]));
        baselines[pose].valid = true;
    } else {
        compare_pixels(stats, &baselines[pose], sprite, draw_x, draw_y,
                       false);
    }

    if (intermediate ? diagnostic.last_intermediate[condition].valid
                     : diagnostic.last_completed[condition].valid) {
        diagnostic_baseline_t *previous = intermediate
            ? &diagnostic.last_intermediate[condition]
            : &diagnostic.last_completed[condition];
        if (previous->frame_id == diagnostic.frame_id) {
            compare_static_pixels(stats, previous, sprite, draw_x, draw_y);
        }
    }
    if (intermediate) {
        verify_expected_pixels(stats, sprite, draw_x, draw_y,
                               diagnostic.flip_x);
    }
    {
        diagnostic_baseline_t *previous = intermediate
            ? &diagnostic.last_intermediate[condition]
            : &diagnostic.last_completed[condition];
        memcpy(previous->pixels, diagnostic.scratch,
               pixels * sizeof(diagnostic.scratch[0]));
        previous->frame_id = diagnostic.frame_id;
        previous->valid = true;
    }

    if (condition == 1 && !intermediate &&
        diagnostic.completed_baseline[0][pose].valid) {
        compare_pixels(stats, &diagnostic.completed_baseline[0][pose],
                       sprite, draw_x, draw_y, true);
    }
}

static void report_stats(const char *kind, uint8_t condition, uint8_t pose,
                         const diagnostic_stats_t *stats)
{
    if (!stats || !stats->valid) {
        return;
    }
    debugf("train-fb: %s cond=%u frame=0x%02X ptr=%p pitch=%u rows=%u "
           "strips=%u anchor=(%d,%d) submissions=%u captures=%u "
           "opaque=%u transparent=%u static=%u/%u/%u "
           "expected=%u cross=%u/%u/%u first=(%d,%d) "
           "static_first=(%d,%d) expected_first=(%d,%d) fits=%u\n",
           kind, (unsigned)condition, stats->frame_id, (void *)stats->sprite,
           (unsigned)stats->pitch, (unsigned)stats->rows_per_upload,
           (unsigned)stats->subdivisions,
           stats->anchor_x, stats->anchor_y, (unsigned)stats->submissions,
           (unsigned)stats->captures, (unsigned)stats->opaque_mismatches,
           (unsigned)stats->transparent_mismatches,
           (unsigned)stats->static_mismatches,
           (unsigned)stats->static_opaque_mismatches,
           (unsigned)stats->static_transparent_mismatches,
           (unsigned)stats->expected_opaque_mismatches,
           (unsigned)stats->cross_condition_mismatches,
           (unsigned)stats->cross_opaque_mismatches,
           (unsigned)stats->cross_transparent_mismatches,
           stats->first_x, stats->first_y,
           stats->first_static_x, stats->first_static_y,
           stats->first_expected_x, stats->first_expected_y,
           stats->fits_tmem ? 1u : 0u);
    (void)pose;
}

static void report_summary(void)
{
    static const char *const names[DIAGNOSTIC_POSE_COUNT] = {
        "0x00", "0x14", "0x15", "0x16"
    };
    uint8_t condition;
    uint8_t pose;

    if (diagnostic.reported) {
        return;
    }
    diagnostic.reported = true;
    debugf("train-fb: summary normal_loops=%u no_post_loops=%u "
           "sync_control=%u\n", (unsigned)diagnostic.normal_loops,
           (unsigned)diagnostic.no_post_loops,
           (unsigned)STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL);
    debugf("train-fb: completion=display_get_surface_returned "
           "cache_invalidate=full_surface intermediate_sync=%s\n",
           STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL
               ? "rdpq_sync_full+rspq_wait" : "not_used");
    for (condition = 0; condition < 2; condition++) {
        for (pose = 0; pose < DIAGNOSTIC_POSE_COUNT; pose++) {
            report_stats("completed", condition, pose,
                         &diagnostic.completed[condition][pose]);
            if (STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL) {
                report_stats("intermediate", condition, pose,
                             &diagnostic.intermediate[condition][pose]);
            }
            (void)names[pose];
        }
    }
    debugf("train-fb: end; completed comparisons classify framebuffer "
           "differences by the selected CI4/TLUT alpha mask; cross=normal "
           "versus post-player-disabled.\n");
}

static void process_pending(surface_t *surface)
{
    uint32_t i;
    for (i = 0; i < DIAGNOSTIC_PENDING_COUNT; i++) {
        diagnostic_pending_t *pending = &diagnostic.pending[i];
        if (!pending->valid || pending->surface != surface) {
            continue;
        }
        diagnostic.frame_id = pending->frame_id;
        diagnostic.sprite = pending->sprite;
        diagnostic.draw_x = pending->draw_x;
        diagnostic.draw_y = pending->draw_y;
        diagnostic.anchor_x = pending->anchor_x;
        diagnostic.anchor_y = pending->anchor_y;
        diagnostic.pitch = pending->pitch;
        diagnostic.rows_per_upload = pending->rows_per_upload;
        diagnostic.subdivisions = pending->subdivisions;
        diagnostic.fits_tmem = pending->fits_tmem;
        diagnostic.submissions = pending->submissions;
        diagnostic.flip_x = pending->flip_x;
        capture_compare(surface, pending->sprite, pending->draw_x,
                        pending->draw_y, pending->condition, pending->pose,
                        false);
        pending->valid = false;
        if (diagnostic.pending_count > 0) {
            diagnostic.pending_count--;
        }
    }
    if (diagnostic.stop_requested && diagnostic.pending_count == 0) {
        report_summary();
        diagnostic.active = false;
    }
}

void stage_enemy_framebuffer_diagnostic_begin_frame(
    surface_t *display_surface, const stage_enemy_static_t *enemy,
    int camera_world_x, int camera_world_y)
{
    uint16_t pitch;

    if (!display_surface || !enemy || !enemy->loaded ||
        enemy->guard_step >= STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT) {
        return;
    }
    if (!diagnostic.active && diagnostic.reported) {
        return;
    }
    if (!diagnostic.active) {
        memset(&diagnostic, 0, sizeof(diagnostic));
        diagnostic.active = true;
        diagnostic.last_step = 0xFFu;
    }
    process_pending(display_surface);
    if (!diagnostic.active) {
        return;
    }

    diagnostic.display_surface = display_surface;
    diagnostic.current_step = enemy->guard_step;
    if (diagnostic.have_last_step && diagnostic.last_step == 5u &&
        diagnostic.current_step == 0u) {
        if (diagnostic.condition == 0) {
            diagnostic.normal_loops++;
            if (diagnostic.normal_loops >= 2u) {
                diagnostic.condition = 1;
            }
        } else {
            diagnostic.no_post_loops++;
            if (diagnostic.no_post_loops >= 2u) {
                diagnostic.stop_requested = true;
            }
        }
    }
    diagnostic.last_step = diagnostic.current_step;
    diagnostic.have_last_step = true;
    diagnostic.capture_this_frame = pose_index_for_frame(enemy->frame_id) >= 0;
    diagnostic.capture_pose = (uint8_t)pose_index_for_frame(enemy->frame_id);
    diagnostic.frame_id = enemy->frame_id;
    diagnostic.sprite = enemy->guard_frames[enemy->guard_step];
    diagnostic.anchor_x = STAGE_TRAIN_SOLDIER_GUARD_WORLD_X;
    diagnostic.anchor_y = STAGE_TRAIN_SOLDIER_GUARD_WORLD_Y;
    stage_enemy_static_draw_position_for_frame(
        diagnostic.frame_id, camera_world_x, camera_world_y,
        &diagnostic.draw_x, &diagnostic.draw_y);
    pitch = aligned_pitch(diagnostic.sprite);
    diagnostic.pitch = pitch;
    diagnostic.rows_per_upload = upload_rows_per_strip(pitch);
    diagnostic.subdivisions = upload_subdivisions(diagnostic.sprite, pitch);
    diagnostic.fits_tmem = diagnostic.sprite &&
                           sprite_fits_tmem(diagnostic.sprite);
    diagnostic.submissions = 0;
}

void stage_enemy_framebuffer_diagnostic_enemy_emitted(
    const render_queue_item_t *item)
{
#if !STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL
    diagnostic_pending_t *pending;
    uint32_t i;
#endif

    if (!diagnostic.active || !diagnostic.capture_this_frame || !item ||
        item->order.object_id != STAGE_TRAIN_SOLDIER_OBJECT_ID ||
        item->command.type != RENDER_QUEUE_COMMAND_FULL_SPRITE) {
        return;
    }
    diagnostic.submissions++;
    diagnostic.sprite = item->command.data.full_sprite.sprite;
    diagnostic.draw_x = item->command.data.full_sprite.x;
    diagnostic.draw_y = item->command.data.full_sprite.y;
    diagnostic.flip_x = item->command.data.full_sprite.flip_x;
    diagnostic.pitch = aligned_pitch(diagnostic.sprite);
    diagnostic.rows_per_upload = upload_rows_per_strip(diagnostic.pitch);
    diagnostic.subdivisions = upload_subdivisions(diagnostic.sprite,
                                                   diagnostic.pitch);
    diagnostic.fits_tmem = diagnostic.sprite &&
                           sprite_fits_tmem(diagnostic.sprite);
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_SYNC_CONTROL
    rdpq_sync_full(NULL, NULL);
    rspq_wait();
    capture_compare(diagnostic.display_surface, diagnostic.sprite,
                    diagnostic.draw_x, diagnostic.draw_y, diagnostic.condition,
                    diagnostic.capture_pose, true);
#else
    for (i = 0; i < DIAGNOSTIC_PENDING_COUNT; i++) {
        if (!diagnostic.pending[i].valid) {
            pending = &diagnostic.pending[i];
            pending->valid = true;
            pending->surface = diagnostic.display_surface;
            pending->condition = diagnostic.condition;
            pending->pose = diagnostic.capture_pose;
            pending->frame_id = diagnostic.frame_id;
            pending->sprite = diagnostic.sprite;
            pending->draw_x = diagnostic.draw_x;
            pending->draw_y = diagnostic.draw_y;
            pending->anchor_x = diagnostic.anchor_x;
            pending->anchor_y = diagnostic.anchor_y;
            pending->pitch = diagnostic.pitch;
            pending->rows_per_upload = diagnostic.rows_per_upload;
            pending->subdivisions = diagnostic.subdivisions;
            pending->fits_tmem = diagnostic.fits_tmem;
            pending->submissions = diagnostic.submissions;
            pending->flip_x = diagnostic.flip_x;
            diagnostic.pending_count++;
            break;
        }
    }
#endif
}

bool stage_enemy_framebuffer_diagnostic_skip_post_player(void)
{
    return diagnostic.active && diagnostic.condition == 1 &&
           !diagnostic.stop_requested;
}

void stage_enemy_framebuffer_diagnostic_end_frame(void)
{
    diagnostic.capture_this_frame = false;
    if (diagnostic.stop_requested && diagnostic.pending_count == 0) {
        report_summary();
        diagnostic.active = false;
    }
}

bool stage_enemy_framebuffer_diagnostic_freeze_environment(void)
{
    return diagnostic.active && !diagnostic.reported;
}

void stage_enemy_framebuffer_diagnostic_freeze_scene(
    stage_camera_t *camera, int *player_x_fp, int *player_y_fp,
    int16_t *previous_camera_x, int16_t *previous_camera_y,
    int16_t *current_camera_x, int16_t *current_camera_y,
    bool *camera_interpolation_valid)
{
    if (!camera || !player_x_fp || !player_y_fp || diagnostic.reported) {
        return;
    }
    if (!diagnostic.fixed_scene_initialized) {
        memset(&diagnostic, 0, sizeof(diagnostic));
        diagnostic.active = true;
        diagnostic.fixed_scene_initialized = true;
        diagnostic.last_step = 0xFFu;
        diagnostic.fixed_player_x_fp = *player_x_fp;
        diagnostic.fixed_player_y_fp = *player_y_fp;
        diagnostic.fixed_camera_x = camera->world_x;
        diagnostic.fixed_camera_y = camera->world_y;
    }
    *player_x_fp = diagnostic.fixed_player_x_fp;
    *player_y_fp = diagnostic.fixed_player_y_fp;
    camera->world_x = (int16_t)diagnostic.fixed_camera_x;
    camera->world_y = (int16_t)diagnostic.fixed_camera_y;
    if (previous_camera_x) {
        *previous_camera_x = (int16_t)diagnostic.fixed_camera_x;
    }
    if (previous_camera_y) {
        *previous_camera_y = (int16_t)diagnostic.fixed_camera_y;
    }
    if (current_camera_x) {
        *current_camera_x = (int16_t)diagnostic.fixed_camera_x;
    }
    if (current_camera_y) {
        *current_camera_y = (int16_t)diagnostic.fixed_camera_y;
    }
    if (camera_interpolation_valid) {
        *camera_interpolation_valid = false;
    }
}
