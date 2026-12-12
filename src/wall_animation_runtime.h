#ifndef MMX4_WALL_ANIMATION_RUNTIME_H
#define MMX4_WALL_ANIMATION_RUNTIME_H

/*
 * Runtime-facing subset of the audited PS1 wall animation tables.
 *
 * The PNG/JSON manifests remain the source of truth for extraction and
 * contact-sheet validation.  These compact records are the deliberately
 * copied runtime mapping: wall shooting (X 0x7D-0x7F) and Zero's 0x5E saber
 * effect stay packaged but are not selected by the movement implementation.
 */

typedef struct {
    int frame_id;
    int duration;
    int relative_step;
    int x;
    int y;
    int width;
    int height;
    int anchor_x;
    int anchor_y;
} WallAtlasFrameDef;

typedef struct {
    const WallAtlasFrameDef *frames;
    int frame_count;
} WallAtlasAnimationDef;

typedef struct {
    int frame_id;
    int duration;
    int relative_step;
    int width;
    int height;
    int anchor_x;
    int anchor_y;
} WallSpriteFrameDef;

/* Normal X and Fourth Armor keep separate runtime assets.  These Normal X
 * records use the authentic cropped PS1 raster atlas; each anchor was
 * derived from the descriptor-assembled PS1 canvas by integer alpha
 * registration. */
static const WallAtlasFrameDef x_wall_0d_frames[] = {
    { 55,  3,  1,  21,  8, 40, 64, 19, 32 },
    { 61,  3,  1, 104,  7, 41, 64, 16, 33 },
    { 63, 96,  0, 185, 10, 39, 64, 15, 30 },
};
static const WallAtlasFrameDef x_wall_0e_frames[] = {
    { 55,  3,  1, 261,  8, 40, 64, 19, 32 },
    { 57,  3,  1, 338, 16, 40, 64, 22, 24 },
    { 59,  3,  1, 421, 15, 40, 64, 19, 25 },
    { 39, 96,  0, 501,  8, 40, 64, 19, 32 },
};
static const WallAtlasFrameDef x_wall_0f_frames[] = {
    { 65, 96,  0, 582,  2, 41, 64, 18, 38 },
};

static const WallAtlasAnimationDef x_wall_animations[3] = {
    { x_wall_0d_frames, (int)(sizeof(x_wall_0d_frames) / sizeof(x_wall_0d_frames[0])) },
    { x_wall_0e_frames, (int)(sizeof(x_wall_0e_frames) / sizeof(x_wall_0e_frames[0])) },
    { x_wall_0f_frames, (int)(sizeof(x_wall_0f_frames) / sizeof(x_wall_0f_frames[0])) },
};

#define NORMAL_X_WALL_LAYER_FRAME_COUNT 7
#define NORMAL_X_WALL_LAYER_COUNT 4

static const int normal_x_wall_layer_frame_ids[NORMAL_X_WALL_LAYER_FRAME_COUNT] = {
    39, 55, 57, 59, 61, 63, 65,
};

static const char *const normal_x_wall_layer_names[NORMAL_X_WALL_LAYER_COUNT] = {
    "legs", "head", "hands_arms", "torso",
};

/* Zero's wall bodies are tight sprites with the audited ground anchor. */
static const WallSpriteFrameDef zero_wall_0d_frames[] = {
    { 35,  2,  1, 48, 64, 16, 32 },
    { 38,  2,  1, 48, 64, 29, 32 },
    { 39,  2,  1, 48, 64, 21, 32 },
    { 40, 96,  0, 48, 64, 21, 32 },
};
static const WallSpriteFrameDef zero_wall_0e_frames[] = {
    { 35, 3,  1, 48, 64, 16, 32 },
    { 36, 3,  1, 48, 64, 24, 32 },
    { 37, 3,  1, 56, 64, 24, 32 },
    { 22, 4,  1, 55, 64, 24, 32 },
    { 23, 3, -1, 55, 64, 24, 32 },
};
static const WallSpriteFrameDef zero_wall_0f_frames[] = {
    { 41, 2,  1, 48, 64, 33, 33 },
    { 42, 2,  1, 48, 64, 33, 33 },
    { 43, 2, -2, 48, 64, 33, 33 },
};

static const WallSpriteFrameDef *const zero_wall_animation_frames[3] = {
    zero_wall_0d_frames,
    zero_wall_0e_frames,
    zero_wall_0f_frames,
};
static const int zero_wall_animation_frame_counts[3] = {
    (int)(sizeof(zero_wall_0d_frames) / sizeof(zero_wall_0d_frames[0])),
    (int)(sizeof(zero_wall_0e_frames) / sizeof(zero_wall_0e_frames[0])),
    (int)(sizeof(zero_wall_0f_frames) / sizeof(zero_wall_0f_frames[0])),
};

#endif
