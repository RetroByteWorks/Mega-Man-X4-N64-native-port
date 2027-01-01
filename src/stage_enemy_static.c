#include "stage_enemy_static.h"

#include <stdio.h>
#include <string.h>

#include "stage_collision.h"
#include "zero_saber_runtime_diagnostic.h"

#ifndef STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
#define STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC 0
#endif

typedef struct {
    uint8_t frame_id;
    uint8_t duration;
    int8_t min_x;
    int8_t min_y;
    int8_t max_x;
    int8_t max_y;
    const char *path;
} stage_enemy_static_guard_frame_t;

typedef struct {
    uint8_t frame_id;
    int8_t min_x;
    int8_t min_y;
    int8_t max_x;
    int8_t max_y;
} stage_enemy_static_frame_metadata_t;

typedef struct {
    uint8_t frame_id;
    uint8_t duration;
    uint8_t next_step;
} stage_enemy_static_animation_frame_t;

/* Signed bounds from the shared Train Soldier decoder manifest.  The frame
 * id is also the resource index, so all 59 production resources can be
 * selected without a second asset table. */
static const stage_enemy_static_frame_metadata_t train_soldier_frame_metadata[
    STAGE_TRAIN_SOLDIER_FRAME_COUNT] = {
    { 0x00, -19, -40, 38, 32 }, { 0x01, -32, -40, 32, 16 },
    { 0x02, -32, -30, 16, 32 }, { 0x03, -32, -25, 16, 32 },
    { 0x04, -32, -40, 16, 24 }, { 0x05, -32, -48, 24, 16 },
    { 0x06, -32, -40, 16, 32 }, { 0x07, -32, -25, 16, 32 },
    { 0x08, -32, -30, 16, 32 }, { 0x09, -16, -40, 40, 24 },
    { 0x0A, -16, -41, 41, 24 }, { 0x0B, -40, -40, 24, 24 },
    { 0x0C, -40, -24, 24, 24 }, { 0x0D, -40, -24, 31, 24 },
    { 0x0E, -41, -26, 31, 22 }, { 0x0F, -40, -40, 24, 24 },
    { 0x10, -41, -40, 25, 24 }, { 0x11, -8, -8, 8, 8 },
    { 0x12, -19, -41, 37, 32 }, { 0x13, -19, -39, 39, 32 },
    { 0x14, -19, -40, 38, 32 }, { 0x15, -19, -40, 38, 32 },
    { 0x16, -19, -40, 38, 32 }, { 0x17, -33, -20, 31, 28 },
    { 0x18, -33, -21, 31, 28 }, { 0x19, -24, -33, 23, 23 },
    { 0x1A, -24, -34, 23, 22 }, { 0x1B, -38, -32, 26, 22 },
    { 0x1C, -38, -28, 36, 20 }, { 0x1D, -32, -18, 36, 28 },
    { 0x1E, -33, -18, 31, 28 }, { 0x1F, -19, -40, 38, 24 },
    { 0x20, -32, -24, 29, 24 }, { 0x21, -49, -26, 24, 24 },
    { 0x22, -48, -27, 24, 24 }, { 0x23, -32, -42, 14, 24 },
    { 0x24, -31, -42, 14, 24 }, { 0x25, -47, -24, 20, 24 },
    { 0x26, -47, -23, 20, 24 }, { 0x27, -37, -27, 35, 19 },
    { 0x28, -32, -32, 16, 32 }, { 0x29, -40, -34, 24, 40 },
    { 0x2A, -40, -36, 24, 39 }, { 0x2B, -40, -31, 32, 41 },
    { 0x2C, -40, -28, 32, 24 }, { 0x2D, -40, -22, 32, 24 },
    { 0x2E, -40, -22, 32, 24 }, { 0x2F, -40, -24, 32, 24 },
    { 0x30, -24, -24, 40, 24 }, { 0x31, -8, -8, 8, 8 },
    { 0x32, -8, -8, 8, 8 }, { 0x33, -8, -8, 8, 8 },
    { 0x34, -16, -8, 16, 24 }, { 0x35, -8, -16, 8, 16 },
    { 0x36, -13, -13, 11, 11 }, { 0x37, -8, -8, 8, 8 },
    { 0x38, -8, -8, 8, 8 }, { 0x39, -8, -8, 8, 8 },
    { 0x3A, -8, -8, 8, 8 },
};

/* Verified highway_trooper_animations entries used by the supported N64
 * states. next_step preserves the PS1 relative-step loop/hold behavior:
 * 0xFF is a terminal hold, while other values are the next cursor index. */
static const stage_enemy_static_animation_frame_t train_soldier_animation_0[] = {
    { 0x00, 1, 0xFF },
};
static const stage_enemy_static_animation_frame_t train_soldier_animation_1[] = {
    { 0x01, 4, 1 }, { 0x02, 3, 2 }, { 0x03, 3, 3 }, { 0x04, 3, 4 },
    { 0x05, 4, 5 }, { 0x06, 3, 6 }, { 0x07, 3, 7 }, { 0x08, 3, 0 },
};
static const stage_enemy_static_animation_frame_t train_soldier_animation_2[] = {
    { 0x09, 2, 1 }, { 0x0A, 4, 2 }, { 0x0B, 3, 3 }, { 0x0C, 2, 4 },
    { 0x0D, 18, 4 },
};
static const stage_enemy_static_animation_frame_t train_soldier_animation_3[] = {
    { 0x0D, 6, 1 }, { 0x0E, 4, 0 },
};
static const stage_enemy_static_animation_frame_t train_soldier_animation_4[] = {
    { 0x0F, 4, 1 }, { 0x10, 4, 0 },
};
static const stage_enemy_static_animation_frame_t train_soldier_animation_5[] = {
    { 0x10, 4, 0xFF },
};
static const stage_enemy_static_animation_frame_t train_soldier_animation_8[] = {
    { 0x00, 11, 1 }, { 0x14, 10, 2 }, { 0x15, 10, 3 },
    { 0x16, 11, 4 }, { 0x15, 10, 5 }, { 0x14, 10, 2 },
};

static const stage_enemy_static_animation_frame_t *animation_frames_for_id(
    uint8_t animation_id, uint8_t *step_count)
{
    switch (animation_id) {
    case 0: *step_count = sizeof(train_soldier_animation_0) /
                              sizeof(train_soldier_animation_0[0]);
            return train_soldier_animation_0;
    case 1: *step_count = sizeof(train_soldier_animation_1) /
                              sizeof(train_soldier_animation_1[0]);
            return train_soldier_animation_1;
    case 2: *step_count = sizeof(train_soldier_animation_2) /
                              sizeof(train_soldier_animation_2[0]);
            return train_soldier_animation_2;
    case 3: *step_count = sizeof(train_soldier_animation_3) /
                              sizeof(train_soldier_animation_3[0]);
            return train_soldier_animation_3;
    case 4: *step_count = sizeof(train_soldier_animation_4) /
                              sizeof(train_soldier_animation_4[0]);
            return train_soldier_animation_4;
    case 5: *step_count = sizeof(train_soldier_animation_5) /
                              sizeof(train_soldier_animation_5[0]);
            return train_soldier_animation_5;
    case 8: *step_count = sizeof(train_soldier_animation_8) /
                              sizeof(train_soldier_animation_8[0]);
            return train_soldier_animation_8;
    default: *step_count = 0; return NULL;
    }
}

typedef struct {
    int16_t world_x;
    int16_t world_y;
    uint8_t subtype;
    uint16_t palette_clut;
} stage_enemy_static_placement_t;

/* D_801076F8 from the PS1 Train Soldier initialization.  The table is
 * indexed by weapon ID, not by presentation frame. */
static const uint8_t train_soldier_damage_by_weapon[32] = {
    3, 1, 4, 2, 4, 4, 1, 2,
    1, 5, 4, 8, 3, 8, 6, 8,
    4, 6, 15, 8, 16, 2, 32, 0,
    4, 6, 4, 4, 4, 6, 4, 4,
};

/* ST00_00 records 44 through 52 in the verified PS1 object table.  The
 * record flags are all zero, so every placement belongs to checkpoint 0 and
 * is camera-activated through the normal strict-window path. */
static const stage_enemy_static_placement_t train_soldier_placements[
    STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT] = {
    { 872, 427, 0x05, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
    { 1042, 427, 0x04, STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT },
    { 1198, 427, 0x02, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
    { 3979, 462, 0x05, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
    { 4175, 522, 0x05, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
    { 4259, 534, 0x05, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
    { 4592, 555, 0x04, STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT },
    { 4696, 555, 0x05, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
    { 4784, 555, 0x05, STAGE_TRAIN_SOLDIER_NORMAL_CLUT },
};

/* PS1 animation 0x08, retained as fixed simulation ticks.  The bounds are
 * the signed descriptor bounds from the validated ST00_00 frame manifest;
 * they are deliberately not normalized to a common canvas size. */
static const stage_enemy_static_guard_frame_t guard_frames[
    STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT] = {
    { 0x00, 11, -19, -40, 38, 32,
      "rom:/enemies/train_soldier/frame_00.sprite" },
    { 0x14, 10, -19, -40, 38, 32,
      "rom:/enemies/train_soldier/frame_14.sprite" },
    { 0x15, 10, -33, -40, 21, 32,
      "rom:/enemies/train_soldier/frame_15.sprite" },
    { 0x16, 11, -33, -21, 31, 28,
      "rom:/enemies/train_soldier/frame_16.sprite" },
    { 0x15, 10, -33, -40, 21, 32,
      "rom:/enemies/train_soldier/frame_15.sprite" },
    { 0x14, 10, -19, -40, 38, 32,
      "rom:/enemies/train_soldier/frame_14.sprite" },
};

static const stage_enemy_static_guard_frame_t *guard_frame_at(uint32_t step)
{
    return step < STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT
        ? &guard_frames[step] : NULL;
}

static const stage_enemy_static_frame_metadata_t *frame_metadata_at(
    uint8_t frame_id)
{
    return frame_id < STAGE_TRAIN_SOLDIER_FRAME_COUNT
        ? &train_soldier_frame_metadata[frame_id] : NULL;
}

static void stage_enemy_static_set_animation(stage_enemy_static_t *enemy,
                                             uint8_t animation_id)
{
    uint8_t step_count = 0;
    const stage_enemy_static_animation_frame_t *frames;

    if (!enemy) {
        return;
    }
    frames = animation_frames_for_id(animation_id, &step_count);
    if (!frames || step_count == 0) {
        animation_id = 8;
        frames = animation_frames_for_id(animation_id, &step_count);
    }
    enemy->animation_id = animation_id;
    enemy->animation_step = 0;
    enemy->animation_ticks = 0;
    enemy->frame_id = frames[0].frame_id;
    if (animation_id == 8) {
        enemy->guard_step = 0;
        enemy->guard_ticks = 0;
    }
}

static void stage_enemy_static_animation_tick(stage_enemy_static_t *enemy)
{
    uint8_t step_count = 0;
    const stage_enemy_static_animation_frame_t *frames;
    const stage_enemy_static_animation_frame_t *frame;

    if (!enemy) {
        return;
    }
    frames = animation_frames_for_id(enemy->animation_id, &step_count);
    if (!frames || enemy->animation_step >= step_count) {
        stage_enemy_static_set_animation(enemy, 8);
        frames = animation_frames_for_id(enemy->animation_id, &step_count);
    }
    frame = &frames[enemy->animation_step];
    enemy->animation_ticks++;
    if (enemy->animation_ticks < frame->duration) {
        if (enemy->animation_id == 8) {
            enemy->guard_step = enemy->animation_step;
            enemy->guard_ticks = enemy->animation_ticks;
        }
        return;
    }
    enemy->animation_ticks = 0;
    if (frame->next_step != 0xFF && frame->next_step < step_count) {
        enemy->animation_step = frame->next_step;
        enemy->frame_id = frames[enemy->animation_step].frame_id;
    }
    if (enemy->animation_id == 8) {
        enemy->guard_step = enemy->animation_step;
        enemy->guard_ticks = 0;
    }
}

static void stage_enemy_static_select_base_animation(
    stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    stage_enemy_static_set_animation(enemy, enemy->patrol_enabled ? 1 : 8);
}

static void stage_enemy_static_reset_attack(stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    enemy->attack_state = STAGE_TRAIN_SOLDIER_ATTACK_IDLE;
    enemy->attack_flags = 0;
    enemy->attack_ticks = 0;
    enemy->attack_cooldown = 0;
    enemy->attack_release_attempted = false;
}

static bool stage_enemy_static_is_permanent_subtype(uint8_t subtype)
{
    /* This is the existing PS1 record-class rule used by the offscreen
     * lifecycle: subtype 0x09 is the reusable exception in the >= 0x06
     * range. */
    return subtype >= 6 && subtype != 9;
}

static void stage_enemy_static_reset_hurtbox(stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    enemy->hurtbox = (combat_hurtbox_t){
        .x = enemy->world_x_fp / 256,
        .y = enemy->world_y_fp / 256,
        .local_box = {
            STAGE_TRAIN_SOLDIER_HURTBOX_X,
            STAGE_TRAIN_SOLDIER_HURTBOX_Y,
            STAGE_TRAIN_SOLDIER_HURTBOX_WIDTH,
            STAGE_TRAIN_SOLDIER_HURTBOX_HEIGHT,
        },
        .hp = 6,
        .max_hp = 6,
        .damage_by_weapon = train_soldier_damage_by_weapon,
        .damage_table_count = sizeof(train_soldier_damage_by_weapon),
    };
}

static void stage_enemy_static_reset_combat(stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    stage_enemy_static_reset_hurtbox(enemy);
    enemy->destroyed = false;
    enemy->accepted_hit_count = 0;
    enemy->destruction_count = 0;
}

static void stage_enemy_static_sync_combat_position(
    stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    enemy->hurtbox.x = enemy->world_x_fp / 256;
    enemy->hurtbox.y = enemy->world_y_fp / 256;
}

void stage_enemy_static_init(stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    memset(enemy, 0, sizeof(*enemy));
    enemy->frame_id = STAGE_TRAIN_SOLDIER_IDLE_FRAME;
    enemy->object_id = STAGE_TRAIN_SOLDIER_OBJECT_ID;
    enemy->subtype = STAGE_TRAIN_SOLDIER_SUBTYPE;
    enemy->checkpoint = 0;
    enemy->record_flags = 0;
    enemy->palette_clut = STAGE_TRAIN_SOLDIER_NORMAL_CLUT;
    enemy->facing_left = true;
    enemy->active = true;
    enemy->permanently_despawned = false;
    stage_enemy_static_reset_attack(enemy);
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
    /* Keep the Phase B diagnostic actor's source scene independent from the
     * Phase C patrol actor. */
    enemy->world_x_fp = STAGE_TRAIN_SOLDIER_GUARD_WORLD_X * 256;
    enemy->world_y_fp = STAGE_TRAIN_SOLDIER_GUARD_WORLD_Y * 256;
    enemy->patrol_enabled = false;
#else
    enemy->world_x_fp = STAGE_TRAIN_SOLDIER_WORLD_X * 256;
    enemy->world_y_fp = STAGE_TRAIN_SOLDIER_WORLD_Y * 256;
    enemy->patrol_enabled = true;
#endif
    enemy->spawn_world_x_fp = enemy->world_x_fp;
    enemy->spawn_world_y_fp = enemy->world_y_fp;
    enemy->spawn_facing_left = enemy->facing_left;
    stage_enemy_static_reset_combat(enemy);
    enemy->loaded = false;
}

bool stage_enemy_static_load(stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return false;
    }

    enemy->loaded = true;
#if STAGE_TRAIN_SOLDIER_FRAMEBUFFER_DIAGNOSTIC
    for (uint32_t step = 0; step < STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT;
         step++) {
        const stage_enemy_static_guard_frame_t *frame = guard_frame_at(step);
        if (step > 0 && frame &&
            frame->frame_id == guard_frames[step - 1u].frame_id) {
            enemy->guard_frames[step] = enemy->guard_frames[step - 1u];
        } else {
            enemy->guard_frames[step] = frame ? sprite_load(frame->path) : NULL;
        }
        if (!enemy->guard_frames[step]) {
            enemy->loaded = false;
            debugf("stage enemy: missing Train Soldier subtype 0x%02X frame "
                   "0x%02X\n", STAGE_TRAIN_SOLDIER_SUBTYPE,
                   frame ? frame->frame_id : 0xFF);
        }
    }
#else
    enemy->idle_frame = sprite_load(
        "rom:/enemies/train_soldier/frame_00.sprite");
    enemy->guard_frames[0] = enemy->idle_frame;
    enemy->body_frame = enemy->idle_frame;
    if (!enemy->idle_frame) {
        enemy->loaded = false;
        debugf("stage enemy: missing Train Soldier subtype 0x%02X frame "
               "0x%02X\n", STAGE_TRAIN_SOLDIER_SUBTYPE,
               STAGE_TRAIN_SOLDIER_IDLE_FRAME);
    }
#endif
    return enemy->loaded;
}

void stage_enemy_static_simulation_tick(stage_enemy_static_t *enemy)
{
    if (!enemy) {
        return;
    }
    /* This standalone API remains the guard-animation test seam used by the
     * earlier static-render checkpoint.  When callers have manually selected
     * a guard cursor, mirror it into the generic PS1 animation cursor before
     * advancing one fixed simulation tick. */
    if (enemy->animation_id != 8 ||
        enemy->animation_step != enemy->guard_step ||
        enemy->animation_ticks != enemy->guard_ticks) {
        enemy->animation_id = 8;
        enemy->animation_step = enemy->guard_step;
        enemy->animation_ticks = enemy->guard_ticks;
    }
    stage_enemy_static_animation_tick(enemy);
}

void stage_enemy_static_pool_init(stage_enemy_static_pool_t *pool)
{
    if (!pool) {
        return;
    }
    memset(pool, 0, sizeof(*pool));
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        const stage_enemy_static_placement_t *placement =
            &train_soldier_placements[index];
        stage_enemy_static_t *enemy = &pool->actors[index];

        stage_enemy_static_init(enemy);
        enemy->object_id = STAGE_TRAIN_SOLDIER_OBJECT_ID;
        enemy->record_index = (uint8_t)index;
        enemy->subtype = placement->subtype;
        enemy->checkpoint = 0;
        enemy->record_flags = 0;
        enemy->palette_clut = placement->palette_clut;
        enemy->world_x_fp = placement->world_x * 256;
        enemy->world_y_fp = placement->world_y * 256;
        enemy->patrol_enabled = placement->subtype == STAGE_TRAIN_SOLDIER_SUBTYPE;
        enemy->spawn_world_x_fp = enemy->world_x_fp;
        enemy->spawn_world_y_fp = enemy->world_y_fp;
        enemy->spawn_facing_left = enemy->facing_left;
        stage_enemy_static_select_base_animation(enemy);
        enemy->active = false;
        enemy->loaded = false;
        stage_enemy_static_reset_combat(enemy);
    }
}

void stage_enemy_static_pool_reset_runtime(stage_enemy_static_pool_t *pool,
                                           int camera_world_x,
                                           int camera_world_y,
                                           uint8_t checkpoint)
{
    if (!pool) {
        return;
    }
    bool loaded = pool->loaded;
    sprite_t *normal_frames[STAGE_TRAIN_SOLDIER_FRAME_COUNT];
    sprite_t *alternate_frames[STAGE_TRAIN_SOLDIER_FRAME_COUNT];
    memcpy(normal_frames, pool->normal_frames, sizeof(normal_frames));
    memcpy(alternate_frames, pool->alternate_frames, sizeof(alternate_frames));
    stage_enemy_static_pool_init(pool);
    memcpy(pool->normal_frames, normal_frames, sizeof(normal_frames));
    memcpy(pool->alternate_frames, alternate_frames, sizeof(alternate_frames));
    pool->normal_frame = normal_frames[STAGE_TRAIN_SOLDIER_IDLE_FRAME];
    pool->alternate_frame = alternate_frames[STAGE_TRAIN_SOLDIER_IDLE_FRAME];
    pool->normal_projectile_frame =
        normal_frames[STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME];
    pool->alternate_projectile_frame =
        alternate_frames[STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME];
    pool->loaded = loaded;
    for (uint32_t frame = 0; frame < STAGE_TRAIN_SOLDIER_FRAME_COUNT; frame++) {
        pool->normal_frames[frame] = normal_frames[frame];
        pool->alternate_frames[frame] = alternate_frames[frame];
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        pool->actors[index].loaded = loaded;
        pool->actors[index].idle_frame = pool->actors[index].palette_clut ==
            STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT
            ? pool->alternate_frames[STAGE_TRAIN_SOLDIER_IDLE_FRAME]
            : pool->normal_frames[STAGE_TRAIN_SOLDIER_IDLE_FRAME];
        pool->actors[index].body_frame = pool->actors[index].idle_frame;
        pool->actors[index].guard_frames[0] = pool->actors[index].body_frame;
    }
    memset(pool->projectiles, 0, sizeof(pool->projectiles));
    pool->active_projectile_count = 0;
    pool->peak_projectile_count = 0;
    pool->projectile_allocation_failures = 0;
    pool->projectile_despawn_count = 0;
    stage_enemy_static_pool_activate_initial(pool, camera_world_x,
                                             camera_world_y, checkpoint);
}

static void stage_enemy_static_pool_update_body_frame(
    stage_enemy_static_pool_t *pool, stage_enemy_static_t *enemy)
{
    if (!pool || !enemy || enemy->frame_id >= STAGE_TRAIN_SOLDIER_FRAME_COUNT) {
        return;
    }
    enemy->idle_frame = enemy->palette_clut == STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT
        ? pool->alternate_frames[enemy->frame_id]
        : pool->normal_frames[enemy->frame_id];
    enemy->body_frame = enemy->idle_frame;
    /* Keep the legacy guard array populated for callers that still inspect
     * the static-render compatibility surface. */
    enemy->guard_frames[0] = enemy->body_frame;
}

static void stage_enemy_static_pool_reset_body_animation(
    stage_enemy_static_pool_t *pool, stage_enemy_static_t *enemy)
{
    if (!pool || !enemy) {
        return;
    }
    stage_enemy_static_select_base_animation(enemy);
    stage_enemy_static_pool_update_body_frame(pool, enemy);
}

static void stage_enemy_static_pool_restore_spawn_state(
    stage_enemy_static_pool_t *pool, stage_enemy_static_t *enemy)
{
    if (!pool || !enemy) {
        return;
    }
    enemy->world_x_fp = enemy->spawn_world_x_fp;
    enemy->world_y_fp = enemy->spawn_world_y_fp;
    enemy->facing_left = enemy->spawn_facing_left;
    stage_enemy_static_reset_attack(enemy);
    stage_enemy_static_reset_hurtbox(enemy);
    enemy->destroyed = false;
    stage_enemy_static_pool_reset_body_animation(pool, enemy);
    stage_enemy_static_sync_combat_position(enemy);
}

void stage_enemy_static_pool_bind_resources(stage_enemy_static_pool_t *pool,
                                            sprite_t *normal_frame,
                                            sprite_t *alternate_frame)
{
    if (!pool) {
        return;
    }
    pool->normal_frame = normal_frame;
    pool->alternate_frame = alternate_frame;
    for (uint32_t frame = 0; frame < STAGE_TRAIN_SOLDIER_FRAME_COUNT; frame++) {
        pool->normal_frames[frame] = normal_frame;
        pool->alternate_frames[frame] = alternate_frame;
    }
    pool->loaded = normal_frame != NULL && alternate_frame != NULL;
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        stage_enemy_static_t *enemy = &pool->actors[index];
        enemy->idle_frame = enemy->palette_clut == STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT
            ? alternate_frame : normal_frame;
        enemy->guard_frames[0] = enemy->idle_frame;
        enemy->body_frame = enemy->idle_frame;
        enemy->loaded = pool->loaded;
    }
}

bool stage_enemy_static_pool_load(stage_enemy_static_pool_t *pool)
{
    if (!pool) {
        return false;
    }
    for (uint32_t frame = 0; frame < STAGE_TRAIN_SOLDIER_FRAME_COUNT; frame++) {
        char normal_path[64];
        char alternate_path[72];
        snprintf(normal_path, sizeof(normal_path),
                 "rom:/enemies/train_soldier/frame_%02X.sprite",
                 (unsigned int)frame);
        snprintf(alternate_path, sizeof(alternate_path),
                 "rom:/enemies/train_soldier/alternate/frame_%02X.sprite",
                 (unsigned int)frame);
        pool->normal_frames[frame] = sprite_load(normal_path);
        pool->alternate_frames[frame] = sprite_load(alternate_path);
        if (!pool->normal_frames[frame] || !pool->alternate_frames[frame]) {
            pool->loaded = false;
            debugf("stage enemy: missing shared Train Soldier frame 0x%02X\n",
                   (unsigned int)frame);
            return false;
        }
    }
    pool->normal_frame = pool->normal_frames[STAGE_TRAIN_SOLDIER_IDLE_FRAME];
    pool->alternate_frame =
        pool->alternate_frames[STAGE_TRAIN_SOLDIER_IDLE_FRAME];
    pool->normal_projectile_frame =
        pool->normal_frames[STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME];
    pool->alternate_projectile_frame =
        pool->alternate_frames[STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME];
    pool->loaded = true;
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        pool->actors[index].loaded = true;
        stage_enemy_static_pool_update_body_frame(pool, &pool->actors[index]);
    }
    return true;
}

static bool stage_enemy_static_inside_scan(const stage_enemy_static_t *enemy,
                                           int left, int right, int top,
                                           int bottom, uint8_t checkpoint)
{
    int32_t world_x_fp;
    int32_t world_y_fp;

    if (!enemy || enemy->permanently_despawned ||
        (enemy->record_flags & 0x81u) != 0 ||
        enemy->checkpoint > checkpoint) {
        return false;
    }
    /* A destroyed reusable record is reintroduced at its original PS1
     * placement.  Test that placement for strip entry even though its live
     * world coordinates still contain the last combat position. */
    world_x_fp = enemy->destroyed ? enemy->spawn_world_x_fp : enemy->world_x_fp;
    world_y_fp = enemy->destroyed ? enemy->spawn_world_y_fp : enemy->world_y_fp;
    return left < world_x_fp / 256 && world_x_fp / 256 < right &&
           top < world_y_fp / 256 && world_y_fp / 256 < bottom;
}

static void stage_enemy_static_activate_scan(stage_enemy_static_pool_t *pool,
                                             int left, int right, int top,
                                             int bottom, uint8_t checkpoint)
{
    if (!pool) {
        return;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        stage_enemy_static_t *enemy = &pool->actors[index];
        if (stage_enemy_static_inside_scan(enemy, left, right, top, bottom,
                                           checkpoint)) {
            if (!enemy->active) {
                if (enemy->destroyed) {
                    stage_enemy_static_pool_restore_spawn_state(pool, enemy);
                } else {
                    /* Preserve the established living-enemy offscreen path:
                     * it re-enters at its current world position with a clean
                     * attack cursor, rather than reconstructing the record. */
                    stage_enemy_static_reset_attack(enemy);
                    stage_enemy_static_pool_reset_body_animation(pool, enemy);
                }
            }
            enemy->active = true;
            enemy->record_flags |= 1u;
        }
    }
}

void stage_enemy_static_pool_activate_initial(stage_enemy_static_pool_t *pool,
                                              int camera_world_x,
                                              int camera_world_y,
                                              uint8_t checkpoint)
{
    /* func_80028F58 calls func_80028FEC for the current 0x1D0 by 0x150
     * initial window, with strict interior comparisons. */
    stage_enemy_static_activate_scan(
        pool, camera_world_x - 0x30, camera_world_x + 0x170,
        camera_world_y - 0x30, camera_world_y + 0x120, checkpoint);
}

static void stage_enemy_static_pool_despawn_offscreen(
    stage_enemy_static_pool_t *pool, int camera_world_x, int camera_world_y)
{
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        stage_enemy_static_t *enemy = &pool->actors[index];
        int relative_x;
        int relative_y;

        if (!enemy->active) {
            continue;
        }
        relative_x = enemy->world_x_fp / 256 - camera_world_x;
        relative_y = enemy->world_y_fp / 256 - camera_world_y;
        /* func_8002B160: the reusable subtype-0x02/0x04/0x05 objects remain
         * alive within the 320x240 viewport expanded by 64 pixels. */
        if (relative_x >= -64 && relative_x < 384 &&
            relative_y >= -64 && relative_y < 304) {
            continue;
        }
        stage_enemy_static_pool_despawn(pool, index);
    }
}

void stage_enemy_static_pool_update_camera(stage_enemy_static_pool_t *pool,
                                           int previous_camera_world_x,
                                           int previous_camera_world_y,
                                           int camera_world_x,
                                           int camera_world_y,
                                           uint8_t checkpoint)
{
    if (!pool || !pool->loaded) {
        return;
    }
    if (previous_camera_world_x != camera_world_x) {
        if (previous_camera_world_x < camera_world_x) {
            stage_enemy_static_activate_scan(
                pool, camera_world_x + 0x150, camera_world_x + 0x170,
                camera_world_y - 0x30, camera_world_y + 0x120, checkpoint);
        } else {
            stage_enemy_static_activate_scan(
                pool, camera_world_x - 0x30, camera_world_x - 0x10,
                camera_world_y - 0x30, camera_world_y + 0x120, checkpoint);
        }
    }
    if (previous_camera_world_y != camera_world_y) {
        if (previous_camera_world_y < camera_world_y) {
            stage_enemy_static_activate_scan(
                pool, camera_world_x - 0x30, camera_world_x + 0x170,
                camera_world_y + 0x100, camera_world_y + 0x120, checkpoint);
        } else {
            stage_enemy_static_activate_scan(
                pool, camera_world_x - 0x30, camera_world_x + 0x170,
                camera_world_y - 0x30, camera_world_y - 0x10, checkpoint);
        }
    }
    stage_enemy_static_pool_despawn_offscreen(pool, camera_world_x,
                                              camera_world_y);
}

static bool stage_enemy_static_projectile_vertical_solid(uint8_t attribute)
{
    /* func_8002D41C(..., 1) accepts flat ground and wall classes for the
     * trooper bomb's vertical probes.  Slope-only attributes are not solid
     * for this shot. */
    return attribute == 0x21 || attribute == 0x22 ||
           stage_collision_is_wall(attribute);
}

static uint8_t stage_enemy_static_projectile_terrain_flags(
    const stage_asset_t *stage, int world_x, int world_y)
{
    uint8_t flags = 0;
    const int side_top = world_y - 4;
    const int side_bottom = world_y + 3;
    const int ground_y = world_y + 4;
    const int ceiling_y = world_y - 5;
    const int side_left = world_x - 5;
    const int side_right = world_x + 4;
    const int vertical_x[3] = { world_x, world_x - 4, world_x + 3 };

    if (!stage) {
        return 0;
    }
    for (int sample = 0; sample < 3; sample++) {
        int sample_y = sample == 0 ? side_top :
                       sample == 1 ? world_y : side_bottom;
        if (stage_collision_is_wall(stage_collision_attribute(
                stage, side_left, sample_y))) {
            flags |= STAGE_COLLISION_LEFT_WALL;
        }
        if (stage_collision_is_wall(stage_collision_attribute(
                stage, side_right, sample_y))) {
            flags |= STAGE_COLLISION_RIGHT_WALL;
        }
    }
    for (uint32_t sample = 0; sample < 3; sample++) {
        if (stage_enemy_static_projectile_vertical_solid(
                stage_collision_attribute(stage, vertical_x[sample],
                                          ground_y))) {
            flags |= STAGE_COLLISION_GROUND;
        }
        if (stage_enemy_static_projectile_vertical_solid(
                stage_collision_attribute(stage, vertical_x[sample],
                                          ceiling_y))) {
            flags |= STAGE_COLLISION_CEILING;
        }
    }
    return flags;
}

static void stage_enemy_static_projectile_despawn(
    stage_enemy_static_pool_t *pool,
    stage_enemy_static_projectile_t *projectile)
{
    if (!pool || !projectile || !projectile->active) {
        return;
    }
    projectile->active = false;
    projectile->state = STAGE_TRAIN_SOLDIER_PROJECTILE_INACTIVE;
    pool->projectile_despawn_count++;
}

static void stage_enemy_static_pool_update_projectiles(
    stage_enemy_static_pool_t *pool, const stage_asset_t *stage)
{
    uint16_t active_count = 0;

    if (!pool) {
        return;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PROJECTILE_POOL_CAPACITY; index++) {
        stage_enemy_static_projectile_t *projectile = &pool->projectiles[index];
        if (!projectile->active) {
            continue;
        }
        if (projectile->state == STAGE_TRAIN_SOLDIER_PROJECTILE_EXPLODING) {
            if (projectile->explosion_ticks > 0) {
                projectile->explosion_ticks--;
            }
            if (projectile->explosion_ticks == 0) {
                stage_enemy_static_projectile_despawn(pool, projectile);
                continue;
            }
            active_count++;
            continue;
        }

        if (!projectile->initialized) {
            /* func_8009CCB4 initializes the shot, then CollisionRelated
             * performs the first terrain probe without moving it. */
            projectile->initialized = true;
            projectile->terrain_flags =
                stage_enemy_static_projectile_terrain_flags(
                    stage, projectile->world_x_fp / 256,
                    projectile->world_y_fp / 256);
            active_count++;
            continue;
        }

        projectile->flight_ticks++;
        projectile->world_x_fp += projectile->x_velocity_fp;
        projectile->world_y_fp -= projectile->y_velocity_fp;
        projectile->y_velocity_fp -= STAGE_TRAIN_SOLDIER_PROJECTILE_GRAVITY_FP;
        if (projectile->y_velocity_fp <
            STAGE_TRAIN_SOLDIER_PROJECTILE_MAX_FALL_SPEED_FP) {
            projectile->y_velocity_fp =
                STAGE_TRAIN_SOLDIER_PROJECTILE_MAX_FALL_SPEED_FP;
        }
        if (projectile->terrain_flags != 0) {
            projectile->state = STAGE_TRAIN_SOLDIER_PROJECTILE_EXPLODING;
            projectile->explosion_ticks =
                STAGE_TRAIN_SOLDIER_PROJECTILE_EXPLOSION_TICKS;
            active_count++;
            continue;
        }
        projectile->terrain_flags =
            stage_enemy_static_projectile_terrain_flags(
                stage, projectile->world_x_fp / 256,
                projectile->world_y_fp / 256);
        if (projectile->flight_ticks >=
            STAGE_TRAIN_SOLDIER_PROJECTILE_MAX_FLIGHT_TICKS) {
            stage_enemy_static_projectile_despawn(pool, projectile);
            continue;
        }
        active_count++;
    }
    pool->active_projectile_count = active_count;
    if (active_count > pool->peak_projectile_count) {
        pool->peak_projectile_count = active_count;
    }
}

static bool stage_enemy_static_projectile_spawn(
    stage_enemy_static_pool_t *pool, const stage_enemy_static_t *enemy)
{
    stage_enemy_static_projectile_t *projectile = NULL;

    if (!pool || !enemy) {
        return false;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PROJECTILE_POOL_CAPACITY; index++) {
        if (!pool->projectiles[index].active) {
            projectile = &pool->projectiles[index];
            break;
        }
    }
    if (!projectile) {
        pool->projectile_allocation_failures++;
        return false;
    }
    *projectile = (stage_enemy_static_projectile_t){
        .active = true,
        .initialized = false,
        .facing_left = enemy->facing_left,
        .owner_record_index = enemy->record_index,
        .aim_flags = enemy->attack_flags,
        .terrain_flags = 0,
        .state = STAGE_TRAIN_SOLDIER_PROJECTILE_FLIGHT,
        .flight_ticks = 0,
        .explosion_ticks = 0,
        /* highway_trooper_attack_fire writes shot_19's origin as the
         * Highway Trooper origin minus 0x10/0x20 PS1 pixels.  Keep that
         * object-origin adjustment separate from the centered 0x11 canvas
         * bounds used by the renderer. */
        .world_x_fp = enemy->world_x_fp +
                      STAGE_TRAIN_SOLDIER_PROJECTILE_SPAWN_OFFSET_X * 256,
        .world_y_fp = enemy->world_y_fp +
                      STAGE_TRAIN_SOLDIER_PROJECTILE_SPAWN_OFFSET_Y * 256,
        /* These are the exact PS1 shot_19_trooper_bomb.c initial values
         * converted from 16.16 to the project's 8.8 simulation units. */
        .x_velocity_fp = STAGE_TRAIN_SOLDIER_PROJECTILE_X_SPEED_FP,
        .y_velocity_fp = STAGE_TRAIN_SOLDIER_PROJECTILE_Y_SPEED_FP,
        .sprite = enemy->palette_clut == STAGE_TRAIN_SOLDIER_ALTERNATE_CLUT
            ? pool->alternate_projectile_frame
            : pool->normal_projectile_frame,
    };
    return true;
}

static void stage_enemy_static_pool_despawn_owned_projectiles(
    stage_enemy_static_pool_t *pool, uint8_t owner_record_index)
{
    if (!pool) {
        return;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PROJECTILE_POOL_CAPACITY; index++) {
        stage_enemy_static_projectile_t *projectile = &pool->projectiles[index];
        if (!projectile->active ||
            projectile->owner_record_index != owner_record_index) {
            continue;
        }
        projectile->active = false;
        projectile->state = STAGE_TRAIN_SOLDIER_PROJECTILE_INACTIVE;
        pool->projectile_despawn_count++;
    }
}

static bool stage_enemy_static_horizontal_attack(const stage_enemy_static_t *enemy)
{
    return enemy && (enemy->subtype == 0x02 || enemy->subtype == 0x05);
}

static void stage_enemy_static_attack_start(stage_enemy_static_t *enemy,
                                            int player_world_x,
                                            int player_world_y)
{
    int x_distance;
    int y_distance;

    if (!enemy || !enemy->active || enemy->attack_state !=
        STAGE_TRAIN_SOLDIER_ATTACK_IDLE || enemy->attack_cooldown != 0) {
        return;
    }
    x_distance = enemy->world_x_fp / 256 - player_world_x;
    if (x_distance < 0) {
        x_distance = -x_distance;
    }
    if (x_distance > STAGE_TRAIN_SOLDIER_ATTACK_RANGE) {
        return;
    }
    enemy->facing_left = enemy->world_x_fp / 256 > player_world_x;
    if (stage_enemy_static_horizontal_attack(enemy)) {
        enemy->attack_flags = 0x40;
    } else {
        y_distance = enemy->world_y_fp / 256 - player_world_y;
        if (y_distance > 0x20) {
            enemy->attack_flags = 0x80;
        } else if (y_distance < -0x10) {
            enemy->attack_flags = 0x82;
        } else {
            enemy->attack_flags = 0x81;
        }
    }
    enemy->attack_state = STAGE_TRAIN_SOLDIER_ATTACK_AIM;
    enemy->attack_ticks = 0;
    enemy->attack_release_attempted = false;
}

static void stage_enemy_static_attack_tick(
    stage_enemy_static_pool_t *pool, stage_enemy_static_t *enemy,
    int player_world_x, int player_world_y)
{
    uint16_t fire_duration;

    if (!pool || !enemy || !enemy->active) {
        return;
    }
    if (enemy->attack_cooldown != 0) {
        enemy->attack_cooldown--;
        return;
    }
    if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_IDLE) {
        stage_enemy_static_attack_start(enemy, player_world_x,
                                        player_world_y);
        return;
    }
    enemy->attack_ticks++;
    if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_AIM) {
        if (enemy->attack_ticks >= 16) {
            enemy->attack_state = STAGE_TRAIN_SOLDIER_ATTACK_FIRE;
            enemy->attack_ticks = 0;
        }
        return;
    }
    if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_FIRE) {
        if (enemy->attack_ticks == 20 &&
            !enemy->attack_release_attempted) {
            enemy->attack_release_attempted = true;
            (void)stage_enemy_static_projectile_spawn(pool, enemy);
        }
        fire_duration = enemy->attack_flags == 0x40 ? 41 : 52;
        if (enemy->attack_ticks >= fire_duration) {
            enemy->attack_state = STAGE_TRAIN_SOLDIER_ATTACK_RECOIL;
            enemy->attack_ticks = 0;
        }
        return;
    }
    if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_RECOIL &&
        enemy->attack_ticks >= 16) {
        enemy->attack_state = STAGE_TRAIN_SOLDIER_ATTACK_IDLE;
        enemy->attack_ticks = 0;
        enemy->attack_flags = 0;
        enemy->attack_release_attempted = false;
        enemy->attack_cooldown = enemy->subtype == 0x02 ? 0xB4 : 0x5A;
    }
}

static void stage_enemy_static_animation_for_attack_state(
    stage_enemy_static_t *enemy, stage_enemy_static_attack_state_t previous)
{
    if (!enemy || previous == enemy->attack_state) {
        return;
    }
    if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_AIM) {
        stage_enemy_static_set_animation(enemy, 2);
    } else if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_RECOIL) {
        stage_enemy_static_set_animation(enemy, 4);
    } else if (enemy->attack_state == STAGE_TRAIN_SOLDIER_ATTACK_IDLE) {
        stage_enemy_static_select_base_animation(enemy);
    }
}

void stage_enemy_static_pool_simulation_tick(stage_enemy_static_pool_t *pool,
                                             const stage_asset_t *stage,
                                             int player_world_x,
                                             int player_world_y)
{
    if (!pool || !pool->loaded) {
        return;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        stage_enemy_static_attack_state_t previous_state;
        stage_enemy_static_t *enemy = &pool->actors[index];
        stage_enemy_static_sync_combat_position(&pool->actors[index]);
        previous_state = enemy->attack_state;
        stage_enemy_static_attack_tick(pool, enemy,
                                       player_world_x, player_world_y);
        stage_enemy_static_animation_for_attack_state(enemy, previous_state);
        stage_enemy_static_movement_tick(enemy, stage);
        if (enemy->active) {
            stage_enemy_static_animation_tick(enemy);
            stage_enemy_static_pool_update_body_frame(pool, enemy);
        }
    }
    stage_enemy_static_pool_update_projectiles(pool, stage);
}

size_t stage_enemy_static_pool_apply_attack(
    stage_enemy_static_pool_t *pool, combat_effect_system_t *effects,
    const combat_attack_t *attack)
{
    return stage_enemy_static_pool_apply_attack_outcome(
        pool, effects, attack).accepted_count;
}

stage_enemy_static_attack_outcome_t stage_enemy_static_pool_apply_attack_outcome(
    stage_enemy_static_pool_t *pool, combat_effect_system_t *effects,
    const combat_attack_t *attack)
{
    stage_enemy_static_attack_outcome_t aggregate = { 0 };

    if (!pool || !attack) {
        return aggregate;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        stage_enemy_static_t *enemy = &pool->actors[index];
        combat_contact_outcome_t outcome;
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
        int hp_before;
        uint32_t last_hit_token_before;
        bool had_last_hit_token;
#endif

        if (!enemy->active || enemy->destroyed) {
            continue;
        }
        stage_enemy_static_sync_combat_position(enemy);
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
        hp_before = enemy->hurtbox.hp;
        last_hit_token_before = enemy->hurtbox.last_hit_token;
        had_last_hit_token = enemy->hurtbox.has_last_hit_token;
#endif
        if (!combat_attack_intersects(attack, &enemy->hurtbox)) {
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
            zero_saber_runtime_diagnostic_target(
                "train", index, attack, &enemy->hurtbox,
                combat_target_damage(&enemy->hurtbox, attack),
                COMBAT_HIT_NONE, hp_before, enemy->hurtbox.hp,
                had_last_hit_token, last_hit_token_before);
#endif
            continue;
        }
        outcome = combat_apply_target_hit_outcome(&enemy->hurtbox, attack);
        aggregate.hitstop_requested |= outcome.hitstop_requested;
#if ZERO_SABER_RUNTIME_DIAGNOSTIC
        zero_saber_runtime_diagnostic_target(
            "train", index, attack, &enemy->hurtbox,
            combat_target_damage(&enemy->hurtbox, attack), outcome.result,
            hp_before,
            enemy->hurtbox.hp, had_last_hit_token, last_hit_token_before);
#endif
        if (outcome.result == COMBAT_HIT_REJECTED ||
            outcome.result == COMBAT_HIT_NONE ||
            outcome.result == COMBAT_HIT_IMMUNE) {
            continue;
        }
        enemy->accepted_hit_count++;
        if (outcome.result == COMBAT_HIT_DESTROYED) {
            enemy->destroyed = true;
            enemy->active = false;
            enemy->destruction_count++;
            stage_enemy_static_reset_attack(enemy);
            stage_enemy_static_pool_despawn_owned_projectiles(
                pool, enemy->record_index);
            if (stage_enemy_static_is_permanent_subtype(enemy->subtype)) {
                enemy->permanently_despawned = true;
                enemy->record_flags |= 0x80u;
            } else {
                /* Clear the active-record bit so this same stable pool slot
                 * can be found by a later camera-strip entry. */
                enemy->record_flags &= (uint8_t)~1u;
            }
            aggregate.destroyed = true;
            if (aggregate.destroyed_count <
                STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT) {
                aggregate.destroyed_world_x[aggregate.destroyed_count] =
                    (int16_t)enemy->hurtbox.x;
                aggregate.destroyed_world_y[aggregate.destroyed_count] =
                    (int16_t)enemy->hurtbox.y;
                aggregate.destroyed_count++;
            }
            /* The PS1 death path emits one explosion and five debris objects.
             * The native effect system owns the shared blast/smoke resources;
             * use it once here and keep the projectile/enemy presentation
             * unchanged. */
            if (effects) {
                (void)combat_effects_spawn_explosion(
                    effects, (int16_t)enemy->hurtbox.x,
                    (int16_t)enemy->hurtbox.y, 0);
            }
        }
        aggregate.accepted_count++;
        if (attack->consumes_on_hit) {
            break;
        }
    }
    return aggregate;
}

bool stage_enemy_static_pool_contact_attack_at(
    const stage_enemy_static_pool_t *pool, uint32_t index,
    combat_attack_t *attack_out)
{
    const stage_enemy_static_t *enemy;

    if (!pool || !attack_out ||
        index >= STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT) {
        return false;
    }
    enemy = &pool->actors[index];
    if (!enemy->active || enemy->destroyed) {
        return false;
    }
    *attack_out = (combat_attack_t){
        .x = enemy->world_x_fp / 256,
        .y = enemy->world_y_fp / 256,
        .local_box = {
            STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_X,
            STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_Y,
            STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_WIDTH,
            STAGE_TRAIN_SOLDIER_CONTACT_ATTACK_HEIGHT,
        },
        .facing_left = enemy->facing_left,
        .token = index,
        .weapon_id = 0,
        .damage = STAGE_TRAIN_SOLDIER_CONTACT_DAMAGE,
        .consumes_on_hit = false,
    };
    return true;
}

void stage_enemy_static_pool_movement_tick(stage_enemy_static_pool_t *pool,
                                           const stage_asset_t *stage)
{
    if (!pool) {
        return;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        stage_enemy_static_movement_tick(&pool->actors[index], stage);
    }
}

void stage_enemy_static_pool_despawn(stage_enemy_static_pool_t *pool,
                                     uint32_t index)
{
    stage_enemy_static_t *enemy;

    if (!pool || index >= STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT) {
        return;
    }
    enemy = &pool->actors[index];
    enemy->active = false;
    stage_enemy_static_reset_attack(enemy);
    if (stage_enemy_static_is_permanent_subtype(enemy->subtype)) {
        enemy->permanently_despawned = true;
        enemy->record_flags |= 0x80u;
    } else {
        enemy->record_flags &= (uint8_t)~1u;
    }
}

size_t stage_enemy_static_pool_active_count(
    const stage_enemy_static_pool_t *pool)
{
    size_t count = 0;
    if (!pool) {
        return 0;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        if (pool->actors[index].active) {
            count++;
        }
    }
    return count;
}

size_t stage_enemy_static_pool_submit(const stage_enemy_static_pool_t *pool,
                                      render_queue_t *queue,
                                      int camera_world_x,
                                      int camera_world_y)
{
    size_t submitted = 0;
    if (!pool || !queue) {
        return 0;
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PLACEMENT_COUNT; index++) {
        if (stage_enemy_static_submit(&pool->actors[index], queue,
                                      camera_world_x, camera_world_y)) {
            submitted++;
        }
    }
    for (uint32_t index = 0;
         index < STAGE_TRAIN_SOLDIER_PROJECTILE_POOL_CAPACITY; index++) {
        const stage_enemy_static_projectile_t *projectile =
            &pool->projectiles[index];
        const render_queue_order_t order = {
            .group = 0,
            .priority = 2,
            .fixed_ot_slot = -1,
            .object_id = STAGE_TRAIN_SOLDIER_PROJECTILE_OBJECT_ID,
            .piece_serial = (uint16_t)(0x100u + index),
            .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
        };
        if (!projectile->active ||
            projectile->state != STAGE_TRAIN_SOLDIER_PROJECTILE_FLIGHT ||
            !projectile->sprite) {
            continue;
        }
        bool flip_x = !projectile->facing_left;
        int world_x = projectile->world_x_fp / 256;
        int world_y = projectile->world_y_fp / 256;
        /* Frame 0x11 is the verified centered 16x16 bomb canvas, with PS1
         * local bounds (-8,-8)..(8,8).  Preserve the source facing
         * conversion: the unflipped canvas begins at min_x, while the
         * flipped canvas begins at -max_x. */
        int draw_x = (flip_x
            ? world_x - STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MAX_X
            : world_x + STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MIN_X) -
                     camera_world_x;
        int draw_y = world_y + STAGE_TRAIN_SOLDIER_PROJECTILE_FRAME_MIN_Y -
                     camera_world_y;
        if (render_queue_submit_full_sprite(
                queue, &order, projectile->sprite,
                draw_x, draw_y, flip_x)) {
            submitted++;
        }
    }
    return submitted;
}

size_t stage_enemy_static_pool_active_projectile_count(
    const stage_enemy_static_pool_t *pool)
{
    return pool ? pool->active_projectile_count : 0;
}

uint32_t stage_enemy_static_pool_projectile_allocation_failures(
    const stage_enemy_static_pool_t *pool)
{
    return pool ? pool->projectile_allocation_failures : 0;
}

uint32_t stage_enemy_static_pool_projectile_despawn_count(
    const stage_enemy_static_pool_t *pool)
{
    return pool ? pool->projectile_despawn_count : 0;
}

uint8_t stage_enemy_static_guard_frame_id_at(uint32_t step)
{
    const stage_enemy_static_guard_frame_t *frame = guard_frame_at(step);
    return frame ? frame->frame_id : 0xFF;
}

uint8_t stage_enemy_static_guard_duration_at(uint32_t step)
{
    const stage_enemy_static_guard_frame_t *frame = guard_frame_at(step);
    return frame ? frame->duration : 0;
}

uint8_t stage_enemy_static_animation_step_count(uint8_t animation_id)
{
    uint8_t step_count = 0;
    (void)animation_frames_for_id(animation_id, &step_count);
    return step_count;
}

uint8_t stage_enemy_static_animation_frame_id_at(uint8_t animation_id,
                                                uint32_t step)
{
    uint8_t step_count = 0;
    const stage_enemy_static_animation_frame_t *frames =
        animation_frames_for_id(animation_id, &step_count);
    return frames && step < step_count ? frames[step].frame_id : 0xFF;
}

uint8_t stage_enemy_static_animation_duration_at(uint8_t animation_id,
                                                 uint32_t step)
{
    uint8_t step_count = 0;
    const stage_enemy_static_animation_frame_t *frames =
        animation_frames_for_id(animation_id, &step_count);
    return frames && step < step_count ? frames[step].duration : 0;
}

uint8_t stage_enemy_static_animation_next_step_at(uint8_t animation_id,
                                                  uint32_t step)
{
    uint8_t step_count = 0;
    const stage_enemy_static_animation_frame_t *frames =
        animation_frames_for_id(animation_id, &step_count);
    return frames && step < step_count ? frames[step].next_step : 0xFF;
}

static bool stage_enemy_static_find_support(const stage_asset_t *stage,
                                            int player_left, int player_top,
                                            int *surface_y)
{
    stage_collision_bounds_t bounds;
    uint8_t attribute;

    if (!stage || !surface_y) {
        return false;
    }
    stage_collision_bounds_for_character(0, &bounds);
    return stage_collision_find_ground(
        stage, player_left, player_top - 16, player_top + 16,
        STAGE_TRAIN_SOLDIER_COLLISION_WIDTH,
        STAGE_TRAIN_SOLDIER_COLLISION_HEIGHT, &bounds, false,
        surface_y, &attribute);
}

void stage_enemy_static_movement_tick(stage_enemy_static_t *enemy,
                                      const stage_asset_t *stage)
{
    stage_collision_bounds_t bounds;
    int current_left;
    int current_top;
    int desired_left;
    int desired_delta;
    int support_y;
    uint8_t collision_flags;

    if (!enemy || !enemy->loaded || !enemy->active ||
        !enemy->patrol_enabled || !stage ||
        enemy->attack_state != STAGE_TRAIN_SOLDIER_ATTACK_IDLE) {
        return;
    }

    enemy->patrol_ticks++;
    current_left = enemy->world_x_fp / 256 -
                   STAGE_TRAIN_SOLDIER_COLLISION_CENTER_OFFSET;
    current_top = enemy->world_y_fp / 256;
    desired_delta = enemy->facing_left
        ? -(STAGE_TRAIN_SOLDIER_SPEED_FP / 256)
        : (STAGE_TRAIN_SOLDIER_SPEED_FP / 256);
    desired_left = current_left + desired_delta;

    stage_collision_bounds_for_character(0, &bounds);
    collision_flags = stage_collision_resolve_horizontal(
        stage, &desired_left, current_top,
        STAGE_TRAIN_SOLDIER_COLLISION_WIDTH,
        STAGE_TRAIN_SOLDIER_COLLISION_HEIGHT, &bounds, desired_delta);
    if ((enemy->facing_left &&
         (collision_flags & STAGE_COLLISION_LEFT_WALL)) ||
        (!enemy->facing_left &&
         (collision_flags & STAGE_COLLISION_RIGHT_WALL))) {
        enemy->facing_left = !enemy->facing_left;
        return;
    }

    /* The subtype walks only while the leading probes still have terrain
     * support. A missing support surface is the patrol endpoint and reverses
     * the facing without moving the actor over the ledge. */
    if (!stage_enemy_static_find_support(stage, desired_left, current_top,
                                         &support_y)) {
        enemy->facing_left = !enemy->facing_left;
        return;
    }

    enemy->world_x_fp = (desired_left +
                         STAGE_TRAIN_SOLDIER_COLLISION_CENTER_OFFSET) * 256;
    enemy->world_y_fp = (support_y -
                         STAGE_TRAIN_SOLDIER_COLLISION_HEIGHT + 2) * 256;
    stage_enemy_static_sync_combat_position(enemy);
}

void stage_enemy_static_draw_position_for_frame(
    uint8_t frame_id, int camera_world_x, int camera_world_y,
    int *draw_x, int *draw_y)
{
    const stage_enemy_static_frame_metadata_t *frame =
        frame_metadata_at(frame_id);
    if (!frame) {
        frame = &train_soldier_frame_metadata[STAGE_TRAIN_SOLDIER_IDLE_FRAME];
    }
    if (draw_x) {
        *draw_x = STAGE_TRAIN_SOLDIER_GUARD_WORLD_X - frame->max_x -
                  camera_world_x;
    }
    if (draw_y) {
        *draw_y = STAGE_TRAIN_SOLDIER_GUARD_WORLD_Y + frame->min_y -
                  camera_world_y;
    }
}

bool stage_enemy_static_submit(const stage_enemy_static_t *enemy,
                               render_queue_t *queue,
                               int camera_world_x, int camera_world_y)
{
    int draw_x;
    int draw_y;
    const render_queue_order_t order = {
        .group = 0,
        .priority = 1,
        .fixed_ot_slot = -1,
        .object_id = enemy ? enemy->object_id : STAGE_TRAIN_SOLDIER_OBJECT_ID,
        .piece_serial = enemy ? enemy->record_index : 0,
        .category = RENDER_QUEUE_CATEGORY_ENEMY,
    };

    const stage_enemy_static_frame_metadata_t *frame = enemy
        ? frame_metadata_at(enemy->frame_id) : NULL;
    sprite_t *body_frame = enemy ? enemy->body_frame : NULL;

    if (!enemy || !enemy->loaded || !enemy->active || !queue || !frame) {
        return false;
    }
    if (!body_frame) {
        if (enemy->guard_step >= STAGE_TRAIN_SOLDIER_GUARD_FRAME_COUNT) {
            return false;
        }
        body_frame = enemy->patrol_enabled
            ? enemy->idle_frame : enemy->guard_frames[enemy->guard_step];
    }
    if (!body_frame) {
        return false;
    }
    draw_x = enemy->world_x_fp / 256 - frame->max_x - camera_world_x;
    draw_y = enemy->world_y_fp / 256 + frame->min_y - camera_world_y;
    return render_queue_submit_full_sprite(
        queue, &order, body_frame,
        draw_x, draw_y, enemy->facing_left);
}
