#include "stage_camera.h"

#include "stage_loader.h"

#include <stddef.h>

/* STG0 accepts an 8-block-high layout with 16 tiles per block and 16 pixels
 * per tile.  stage_loader.c validates those dimensions when loading the
 * asset; the camera uses the same validated geometric envelope here. */
#define STAGE_CAMERA_WORLD_HEIGHT ((int)STG0_LAYOUT_HEIGHT * 16 * 16)

typedef struct {
    int16_t trigger_x;
    int16_t min_x;
    int16_t max_x;
    int16_t min_y;
    int16_t max_y;
} stage_camera_checkpoint_t;

/* These are the original checkpoint-trigger X positions and the checkpoint
 * camera profiles from D_800F3314. */
static const stage_camera_checkpoint_t st00_checkpoints[] = {
    { 1360, 1200, 2976, 256, 256 },
    { 3440, 3280, 4544, 256, 256 },
};

static const stage_camera_checkpoint_t st01_checkpoints[] = {
    { 1616, 1456, 4528, 256, 256 },
    { 3936, 3856, 4528, 256, 256 },
};

static const int st00_checkpoint_player_x[] = {
    200, 1360, 3328,
};

static const int st01_checkpoint_player_x[] = {
    144, 1616, 3936,
};

/* These are the verified effect-00 scripts from
 * effect_00_camera_trigger.c.  target_min_y/target_max_y correspond to PS1
 * unk2A/unk28; -1 means that field is not changed by the script. */
static const stage_camera_trigger_t st00_triggers[] = {
    { 3008, 3024, 256, 432, -1,   2976,  -1,  -1 },
    { 3824, 3839, 256, 448, -1,   -1,    256, 256 },
    { 3840, 3856, 256, 463, -1,   -1,    256, 360 },
    { 4336, 4351, 384, 608, -1,   -1,    256, 360 },
    { 4352, 4368, 384, 608, -1,   -1,    360,  -1 },
    { 4528, 4544, 384, 608, 4368, -1,  -1,  -1 },
};

/* Verified effect-00 scripts for ST00_01. */
static const stage_camera_trigger_t st01_triggers[] = {
    { 3616, 3744, 464, 480, -1, -1, -1, 768 },
    { 3616, 3744, 448, 463, -1, -1, -1, 256 },
    { 4412, 4428, 256, 496, 4444, -1, -1, -1 },
    { 3744, 3856, 464, 480, -1, -1, -1, 768 },
    { 3744, 3856, 448, 463, -1, -1, -1, 256 },
};

static int clamp_camera_x(const stage_camera_t *camera, int world_x)
{
    if (world_x < camera->min_x) {
        return camera->min_x;
    }
    if (world_x > camera->max_x) {
        return camera->max_x;
    }
    return world_x;
}

static int clamp_camera_y(const stage_camera_t *camera, int world_y)
{
    if (world_y < camera->min_y) {
        return camera->min_y;
    }
    if (world_y > camera->max_y) {
        return camera->max_y;
    }
    return world_y;
}

void stage_camera_init(stage_camera_t *camera, int substage)
{
    if (!camera) {
        return;
    }

    int max_x = substage == 0 ? 2976 : 4528;
    *camera = (stage_camera_t){
        .world_x = substage == 0 ? 40 : 0,
        .world_y = STAGE_CAMERA_WORLD_Y,
        .min_x = 0,
        .max_x = max_x,
        .min_y = 0,
        .max_y = STAGE_CAMERA_WORLD_HEIGHT - STAGE_CAMERA_VIEWPORT_HEIGHT,
        .target_min_x = 0,
        .target_max_x = max_x,
        .active_min_y = STAGE_CAMERA_WORLD_Y,
        .active_max_y = STAGE_CAMERA_WORLD_Y,
        .target_min_y = STAGE_CAMERA_WORLD_Y,
        .target_max_y = STAGE_CAMERA_WORLD_Y,
        .player_checkpoint_y = STAGE_CAMERA_WORLD_Y,
        .player_reference_y = STAGE_CAMERA_WORLD_Y,
        .previous_player_world_y = STAGE_CAMERA_WORLD_Y,
        .viewport_width = STAGE_CAMERA_VIEWPORT_WIDTH,
        .viewport_height = STAGE_CAMERA_VIEWPORT_HEIGHT,
        .substage = (uint8_t)substage,
        .checkpoint = 0,
        .trigger_mask = 0,
        .player_reference_valid = 0,
    };
}

void stage_camera_set_player_reference(stage_camera_t *camera,
                                       int settled_player_world_y)
{
    if (!camera) {
        return;
    }

    camera->player_reference_y = (int16_t)settled_player_world_y;
    camera->player_reference_valid = 1;
}

int stage_camera_player_origin_y(const stage_camera_t *camera,
                                int player_world_y)
{
    if (!camera) {
        return player_world_y;
    }

    if (!camera->player_reference_valid) {
        return camera->player_checkpoint_y;
    }

    return camera->player_checkpoint_y + player_world_y -
           camera->player_reference_y;
}

static int approach_bound(int current, int target)
{
    if (current < target) {
        current += STAGE_CAMERA_BOUND_STEP;
        return current > target ? target : current;
    }
    if (current > target) {
        current -= STAGE_CAMERA_BOUND_STEP;
        return current < target ? target : current;
    }
    return current;
}

static const stage_camera_checkpoint_t *checkpoint_profiles(int substage,
                                                            int *count)
{
    if (substage == 0) {
        *count = (int)(sizeof(st00_checkpoints) /
                       sizeof(st00_checkpoints[0]));
        return st00_checkpoints;
    }
    *count = (int)(sizeof(st01_checkpoints) /
                   sizeof(st01_checkpoints[0]));
    return st01_checkpoints;
}

static void update_checkpoint_index(stage_camera_t *camera,
                                     int substage,
                                     int player_center_world_x)
{
    int checkpoint_count;
    const stage_camera_checkpoint_t *checkpoints = checkpoint_profiles(
        substage, &checkpoint_count);

    while (camera->checkpoint < checkpoint_count &&
           player_center_world_x >=
               checkpoints[camera->checkpoint].trigger_x) {
        camera->checkpoint++;
    }
}

static void update_camera_triggers(stage_camera_t *camera,
                                   int player_center_world_x,
                                   int player_world_y)
{
    const stage_camera_trigger_t *triggers = camera->substage == 0
        ? st00_triggers : st01_triggers;
    const size_t trigger_count = camera->substage == 0
        ? sizeof(st00_triggers) / sizeof(st00_triggers[0])
        : sizeof(st01_triggers) / sizeof(st01_triggers[0]);

    for (uint8_t index = 0;
         index < (uint8_t)trigger_count;
         index++) {
        const stage_camera_trigger_t *trigger = &triggers[index];
        if (camera->trigger_mask & (uint8_t)(1u << index)) {
            continue;
        }
        if (player_center_world_x >= trigger->x_min &&
            player_center_world_x <= trigger->x_max &&
            player_world_y >= trigger->y_min &&
            player_world_y <= trigger->y_max) {
            if (trigger->target_min_x >= 0) {
                camera->target_min_x = trigger->target_min_x;
            }
            if (trigger->target_max_x >= 0) {
                camera->target_max_x = trigger->target_max_x;
            }
            if (trigger->target_min_y >= 0) {
                camera->target_min_y = trigger->target_min_y;
            }
            if (trigger->target_max_y >= 0) {
                camera->target_max_y = trigger->target_max_y;
            }
            camera->trigger_mask |= (uint8_t)(1u << index);
        }
    }
}

static void ease_camera_bounds(stage_camera_t *camera)
{
    camera->min_x = (int16_t)approach_bound(camera->min_x,
                                            camera->target_min_x);
    camera->max_x = (int16_t)approach_bound(camera->max_x,
                                            camera->target_max_x);
}

static void ease_vertical_camera_bounds(stage_camera_t *camera,
                                        int player_world_y)
{
    const int origin = camera->world_y;
    const int previous_player_world_y = camera->previous_player_world_y;
    const int step = STAGE_CAMERA_BOUND_STEP;
    int next;

    /* This is the vertical portion of func_80028690().  The player delta is
     * retained because the PS1 uses g_Player.unk1C during bound transitions. */
    if (camera->active_min_y != camera->target_min_y) {
        if (camera->target_min_y >= origin) {
            next = origin + step;
            camera->active_min_y = (int16_t)(next < camera->target_min_y
                ? next : camera->target_min_y);
        } else {
            next = player_world_y - origin -
                   STAGE_CAMERA_VERTICAL_DEADBAND_TOP + 2;
            if (next < 4) {
                int delta = player_world_y - previous_player_world_y;
                if (delta >= 0) {
                    delta = 0;
                }
                next = delta + origin - step;
                if (next < camera->target_min_y) {
                    next = camera->target_min_y;
                }
            }
            camera->active_min_y = (int16_t)next;
        }
    }

    if (camera->active_max_y != camera->target_max_y) {
        if (camera->target_max_y < origin) {
            next = origin - step;
            camera->active_max_y = (int16_t)(next < camera->target_max_y
                ? camera->target_max_y : next);
        } else if (player_world_y - origin -
                   STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM + 2 >= 4) {
            camera->active_max_y = camera->target_max_y;
        } else {
            int delta = player_world_y - previous_player_world_y;
            if (delta < 0) {
                delta = 0;
            }
            next = delta + origin + step;
            camera->active_max_y = (int16_t)(next < camera->target_max_y
                ? next : camera->target_max_y);
        }
    }
}

void stage_camera_update(stage_camera_t *camera,
                         int player_center_world_x,
                         int player_world_y)
{
    int target_x;

    if (!camera) {
        return;
    }

    /* Convert the N64 canvas top-left into the stable PS1 player-origin
     * coordinate using the settled spawn reference. */
    if (!camera->player_reference_valid) {
        camera->player_reference_y = (int16_t)player_world_y;
        camera->player_reference_valid = 1;
    }
    player_world_y = stage_camera_player_origin_y(camera, player_world_y);

    update_checkpoint_index(camera, camera->substage,
                            player_center_world_x);

    update_camera_triggers(camera, player_center_world_x, player_world_y);

    /* The original ST00 camera keeps the player around the horizontal center.
     * With the checkpoint-0 origin, X's initial center is exactly at this
     * threshold, so the camera remains still until movement crosses it. */
    target_x = player_center_world_x - STAGE_CAMERA_FOLLOW_SCREEN_X;
    if (target_x != camera->world_x) {
        camera->world_x = (int16_t)clamp_camera_x(camera, target_x);
    }
    ease_camera_bounds(camera);

    /* Apply the PS1 deadband, then clamp against the active checkpoint/trigger
     * bounds and finally against the generic STG0 safety envelope. */
    {
        int player_delta = player_world_y - camera->world_y;
        int target_y = camera->world_y;
        if (player_delta < STAGE_CAMERA_VERTICAL_DEADBAND_TOP) {
            target_y = player_world_y - STAGE_CAMERA_VERTICAL_DEADBAND_TOP;
        } else if (player_delta > STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM) {
            target_y = player_world_y - STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM;
        }
        if (target_y < camera->active_min_y) {
            target_y = camera->active_min_y;
        }
        if (target_y > camera->active_max_y) {
            target_y = camera->active_max_y;
        }
        camera->world_y = (int16_t)clamp_camera_y(camera, target_y);
    }

    ease_vertical_camera_bounds(camera, player_world_y);
    camera->previous_player_world_y = (int16_t)player_world_y;
}

void stage_camera_release_after_core(stage_camera_t *camera)
{
    if (!camera || camera->substage != 0) {
        return;
    }

    /* The PS1 finishing state writes both the current and target upper
     * horizontal bounds.  Mark the approach trigger consumed so a delayed
     * trigger check cannot restore the pre-core bound. */
    camera->max_x = STAGE_CAMERA_CORE_RELEASE_X;
    camera->target_max_x = STAGE_CAMERA_CORE_RELEASE_X;
    camera->trigger_mask |= 1u;
}

void stage_camera_reconstruct_checkpoint(stage_camera_t *camera,
                                         uint8_t checkpoint)
{
    int checkpoint_count;
    const stage_camera_checkpoint_t *checkpoints;
    int min_x = 0;
    int max_x = camera && camera->substage == 0 ? 2976 : 4528;
    int min_y = STAGE_CAMERA_WORLD_Y;
    int max_y = STAGE_CAMERA_WORLD_Y;

    if (!camera) {
        return;
    }
    checkpoints = checkpoint_profiles(camera->substage, &checkpoint_count);
    if (checkpoint > (uint8_t)checkpoint_count) {
        checkpoint = (uint8_t)checkpoint_count;
    }
    for (uint8_t index = 0; index < checkpoint; index++) {
        min_x = checkpoints[index].min_x;
        max_x = checkpoints[index].max_x;
        min_y = checkpoints[index].min_y;
        max_y = checkpoints[index].max_y;
    }

    camera->checkpoint = checkpoint;
    camera->min_x = (int16_t)min_x;
    camera->max_x = (int16_t)max_x;
    camera->target_min_x = (int16_t)min_x;
    camera->target_max_x = (int16_t)max_x;
    camera->active_min_y = (int16_t)min_y;
    camera->active_max_y = (int16_t)max_y;
    camera->target_min_y = (int16_t)min_y;
    camera->target_max_y = (int16_t)max_y;
    camera->world_x = (int16_t)(checkpoint == 0 ?
        (camera->substage == 0 ? 40 : 0) : min_x);
    camera->world_y = (int16_t)STAGE_CAMERA_WORLD_Y;
    camera->player_checkpoint_y = (int16_t)STAGE_CAMERA_WORLD_Y;
    camera->previous_player_world_y = (int16_t)STAGE_CAMERA_WORLD_Y;
    camera->trigger_mask = 0;
}

int stage_camera_checkpoint_player_x(const stage_camera_t *camera,
                                     uint8_t checkpoint)
{
    const int *positions;
    size_t count;

    if (!camera || camera->substage != 0) {
        positions = st01_checkpoint_player_x;
        count = sizeof(st01_checkpoint_player_x) /
                sizeof(st01_checkpoint_player_x[0]);
    } else {
        positions = st00_checkpoint_player_x;
        count = sizeof(st00_checkpoint_player_x) /
                sizeof(st00_checkpoint_player_x[0]);
    }
    if (checkpoint >= count) {
        checkpoint = (uint8_t)(count - 1);
    }
    return positions[checkpoint];
}

int stage_camera_world_to_screen_x(const stage_camera_t *camera, int world_x)
{
    return camera ? world_x - camera->world_x : world_x;
}

int stage_camera_world_to_screen_y(const stage_camera_t *camera, int world_y)
{
    return camera ? world_y - camera->world_y : world_y;
}
