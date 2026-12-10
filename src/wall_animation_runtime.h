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
    int width;
    int height;
    int anchor_x;
    int anchor_y;
} WallSpriteFrameDef;

/* Normal X and Fourth Armor share the generated wall atlas geometry. */
static const WallAtlasFrameDef x_wall_0d_frames[] = {
    { 55,  3,  15, 12, 49, 55, 28, 24 },
    { 61,  3,  95, 11, 49, 57, 24, 26 },
    { 63, 96, 176,  8, 48, 63, 17, 32 },
};
static const WallAtlasFrameDef x_wall_0e_frames[] = {
    { 55,  3, 255, 12, 49, 55, 28, 24 },
    { 57,  3, 336, 12, 47, 55, 26, 24 },
    { 59,  3, 423, 12, 34, 56, 19, 24 },
    { 39, 96, 500, 10, 39, 59, 13, 27 },
};
static const WallAtlasFrameDef x_wall_0f_frames[] = {
    { 65, 96, 580,  6, 40, 67, 18, 32 },
};

static const WallAtlasAnimationDef x_wall_animations[3] = {
    { x_wall_0d_frames, (int)(sizeof(x_wall_0d_frames) / sizeof(x_wall_0d_frames[0])) },
    { x_wall_0e_frames, (int)(sizeof(x_wall_0e_frames) / sizeof(x_wall_0e_frames[0])) },
    { x_wall_0f_frames, (int)(sizeof(x_wall_0f_frames) / sizeof(x_wall_0f_frames[0])) },
};

/* Zero's wall bodies are tight sprites with the audited ground anchor. */
static const WallSpriteFrameDef zero_wall_0d_frames[] = {
    { 35,  2, 48, 64, 16, 32 },
    { 38,  2, 48, 64, 29, 32 },
    { 39,  2, 48, 64, 21, 32 },
    { 40, 96, 48, 64, 21, 32 },
};
static const WallSpriteFrameDef zero_wall_0e_frames[] = {
    { 35, 3, 48, 64, 16, 32 },
    { 36, 3, 48, 64, 24, 32 },
    { 37, 3, 56, 64, 24, 32 },
    { 22, 4, 55, 64, 24, 32 },
    { 23, 3, 55, 64, 24, 32 },
};
static const WallSpriteFrameDef zero_wall_0f_frames[] = {
    { 41, 2, 48, 64, 33, 33 },
    { 42, 2, 48, 64, 33, 33 },
    { 43, 2, 48, 64, 33, 33 },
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
