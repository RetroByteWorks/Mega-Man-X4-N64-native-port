#ifndef NORMAL_X_DEBUG_ASSETS_H
#define NORMAL_X_DEBUG_ASSETS_H

#define NORMAL_X_DEBUG_LAYER_COUNT 4
#define NORMAL_X_DEBUG_POSE_COUNT 3

typedef struct {
    const char *name;
    const char *category;
    const char *animation_id_hex;
    int animation_id;
    int step;
    int frame_id;
    int duration;
    int event;
    int width;
    int height;
    int facing_left;
    int base_trim_x;
    int base_trim_y;
    int overlay_trim_x;
    int overlay_trim_y;
    int base_is_sheet;
    int base_src_x;
    int base_src_y;
    int base_src_width;
    int base_src_height;
    int base_src_y_offset;
    int base_canvas_offset_x;
    int base_canvas_offset_y;
    int layer_offset_x[NORMAL_X_DEBUG_LAYER_COUNT];
    int layer_offset_y[NORMAL_X_DEBUG_LAYER_COUNT];
    const char *source_frame;
    const char *base_path;
    int draw_order[NORMAL_X_DEBUG_LAYER_COUNT];
    const char *layer_names[NORMAL_X_DEBUG_LAYER_COUNT];
    const char *layer_paths[NORMAL_X_DEBUG_LAYER_COUNT];
} normal_x_debug_pose_t;

static const normal_x_debug_pose_t normal_x_debug_poses[NORMAL_X_DEBUG_POSE_COUNT] = {
    {"Fourth Armor idle frame 000", "Fourth Armor idle", "idle", 0, 0, 0, 0, 0, 39, 49, 1, 2, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, {-1, 0, 0, 0}, {0, 0, 0, 0}, "/home/ricardo/mmx4-n64/assets/X/Normal X/idle/sprite_001.png", "rom:/normal_x_debug/pose_00/base.sprite", {3, 0, 2, 1}, {"HEAD", "TORSO", "HANDS/ARMS", "LEGS"}, {"rom:/normal_x_debug/pose_00/layer_00.sprite", "rom:/normal_x_debug/pose_00/layer_01.sprite", "rom:/normal_x_debug/pose_00/layer_02.sprite", "rom:/normal_x_debug/pose_00/layer_03.sprite"}},
    {"Normal X SHOOTING 0x58 step 0 frame 085", "Shooting", "0x58", 88, 0, 85, 2, 0, 48, 48, 1, 6, 4, 6, 4, 1, 204, 16, 40, 44, 0, 4, 4, {0, 0, 0, -4}, {0, 0, 0, 0}, "output/normal_x_reconstruction_export/frames/frame_085.json", "rom:/normal_x_debug/sheets/idle_shoot_crisp.sprite", {3, 0, 2, 1}, {"HEAD", "TORSO", "HANDS/ARMS", "LEGS"}, {"rom:/normal_x_debug/pose_01/layer_00.sprite", "rom:/normal_x_debug/pose_01/layer_01.sprite", "rom:/normal_x_debug/pose_01/layer_02.sprite", "rom:/normal_x_debug/pose_01/layer_03.sprite"}},
    {"Normal X JUMPING 0x0A step 0 frame 033", "Jumping", "0x0A", 10, 0, 33, 2, 0, 42, 49, 1, 3, 1, 3, 1, 1, 4, 572, 25, 48, 548, 3, 1, {0, 0, 0, 0}, {0, 0, 0, 0}, "output/character_asset_extraction/x/normal/frames/frame_033/jumping.json", "rom:/normal_x_debug/sheets/jump-fall-sheet.sprite", {3, 0, 2, 1}, {"HEAD", "TORSO", "HANDS/ARMS", "LEGS"}, {"rom:/normal_x_debug/pose_02/layer_00.sprite", "rom:/normal_x_debug/pose_02/layer_01.sprite", "rom:/normal_x_debug/pose_02/layer_02.sprite", "rom:/normal_x_debug/pose_02/layer_03.sprite"}},
};

#endif
