#ifndef FOURTH_ARMOR_FULL_FRAME_ASSETS_H
#define FOURTH_ARMOR_FULL_FRAME_ASSETS_H

/*
 * Complete, tight-cropped Fourth Armor frames derived from the validated
 * extracted assemblies. origin_x locates the original shared player origin
 * inside each sprite; foot_anchor_y is the exclusive bottom row measured from
 * the sprite's alpha bounds. Keeping those separate is necessary because the
 * cropped full-frame assets retain the source origin above the visible feet.
 * mirror_origin_x preserves asymmetric pivots when the sprite is flipped for
 * the opposite facing direction.
 */
typedef struct {
    const char *path;
    int width;
    int height;
    int origin_x;
    int foot_anchor_y;
    int mirror_origin_x;
    int animation_id;
    int step;
    int source_frame_id;
    int duration;
} FourthArmorFullFrame;

#define FOURTH_ARMOR_FULL_FRAME_COUNT 52

static const FourthArmorFullFrame fourth_armor_full_frames[
    FOURTH_ARMOR_FULL_FRAME_COUNT
] = {
    {"rom:/X/Fourth Armor/full frames/pose_000.sprite", 48, 58, 19, 46, 1, 0x05, 0, 0, 11},
    {"rom:/X/Fourth Armor/full frames/pose_001.sprite", 40, 53, 19, 45, 1, 0x05, 1, 115, 13},
    {"rom:/X/Fourth Armor/full frames/pose_002.sprite", 48, 58, 19, 46, 1, 0x05, 2, 0, 11},
    {"rom:/X/Fourth Armor/full frames/pose_003.sprite", 50, 58, 19, 46, 1, 0x05, 3, 119, 13},
    {"rom:/X/Fourth Armor/full frames/pose_004.sprite", 48, 58, 19, 46, 1, 0x05, 4, 0, 11},
    {"rom:/X/Fourth Armor/full frames/pose_005.sprite", 40, 53, 19, 45, 1, 0x05, 5, 115, 13},
    {"rom:/X/Fourth Armor/full frames/pose_006.sprite", 48, 58, 19, 46, 1, 0x05, 6, 0, 11},
    {"rom:/X/Fourth Armor/full frames/pose_007.sprite", 50, 58, 19, 46, 1, 0x05, 7, 119, 13},
    {"rom:/X/Fourth Armor/full frames/pose_008.sprite", 48, 58, 19, 46, 1, 0x05, 8, 0, 11},
    {"rom:/X/Fourth Armor/full frames/pose_009.sprite", 40, 53, 19, 45, 1, 0x05, 9, 116, 4},
    {"rom:/X/Fourth Armor/full frames/pose_010.sprite", 40, 53, 19, 45, 1, 0x05, 10, 117, 5},
    {"rom:/X/Fourth Armor/full frames/pose_011.sprite", 40, 53, 19, 45, 1, 0x05, 11, 118, 4},
    {"rom:/X/Fourth Armor/full frames/pose_012.sprite", 48, 58, 19, 46, 1, 0x05, 12, 0, 11},
    {"rom:/X/Fourth Armor/full frames/pose_013.sprite", 50, 58, 19, 46, 1, 0x05, 13, 119, 13},

    {"rom:/X/Fourth Armor/full frames/pose_014.sprite", 33, 48, 14, 47, 1, 0x08, 0, 29, 2},
    {"rom:/X/Fourth Armor/full frames/pose_015.sprite", 43, 49, 21, 47, 1, 0x08, 1, 31, 2},
    {"rom:/X/Fourth Armor/full frames/pose_016.sprite", 56, 56, 21, 46, 1, 0x08, 2, 5, 2},
    {"rom:/X/Fourth Armor/full frames/pose_017.sprite", 56, 56, 29, 47, 1, 0x08, 3, 7, 3},
    {"rom:/X/Fourth Armor/full frames/pose_018.sprite", 48, 56, 21, 47, 1, 0x08, 4, 9, 2},
    {"rom:/X/Fourth Armor/full frames/pose_019.sprite", 35, 48, 15, 47, 1, 0x08, 5, 11, 2},
    {"rom:/X/Fourth Armor/full frames/pose_020.sprite", 32, 56, 21, 47, 1, 0x08, 6, 13, 3},
    {"rom:/X/Fourth Armor/full frames/pose_021.sprite", 40, 56, 21, 46, 1, 0x08, 7, 15, 2},
    {"rom:/X/Fourth Armor/full frames/pose_022.sprite", 44, 49, 21, 47, 1, 0x08, 8, 17, 2},
    {"rom:/X/Fourth Armor/full frames/pose_023.sprite", 57, 48, 21, 47, 1, 0x08, 9, 19, 2},
    {"rom:/X/Fourth Armor/full frames/pose_024.sprite", 56, 49, 21, 49, 1, 0x08, 10, 21, 3},
    {"rom:/X/Fourth Armor/full frames/pose_025.sprite", 43, 50, 21, 48, 1, 0x08, 11, 23, 2},
    {"rom:/X/Fourth Armor/full frames/pose_026.sprite", 41, 48, 21, 48, 1, 0x08, 12, 25, 2},
    {"rom:/X/Fourth Armor/full frames/pose_027.sprite", 26, 48, 14, 48, 1, 0x08, 13, 27, 3},

    /* Animation 0x10: current runtime dash slots 52..57 use source steps 0..5. */
    {"rom:/X/Fourth Armor/full frames/pose_028.sprite", 37, 54, 19, 46, 1, 0x10, 0, 1, 1},
    {"rom:/X/Fourth Armor/full frames/pose_029.sprite", 36, 55, 19, 47, 1, 0x10, 1, 3, 1},
    {"rom:/X/Fourth Armor/full frames/pose_030.sprite", 40, 42, 20, 42, 0, 0x10, 2, 67, 2},
    {"rom:/X/Fourth Armor/full frames/pose_031.sprite", 50, 40, 28, 39, 1, 0x10, 3, 69, 1},
    {"rom:/X/Fourth Armor/full frames/pose_032.sprite", 50, 40, 28, 39, 1, 0x10, 4, 69, 1},
    {"rom:/X/Fourth Armor/full frames/pose_033.sprite", 56, 40, 35, 39, 1, 0x10, 5, 71, 1},
    /* Source steps 6..10 remain available for later runtime expansion. */
    {"rom:/X/Fourth Armor/full frames/pose_034.sprite", 56, 41, 35, 41, 1, 0x10, 6, 75, 1},
    {"rom:/X/Fourth Armor/full frames/pose_035.sprite", 56, 40, 35, 39, 1, 0x10, 7, 73, 1},
    {"rom:/X/Fourth Armor/full frames/pose_036.sprite", 56, 40, 35, 39, 1, 0x10, 8, 71, 1},
    {"rom:/X/Fourth Armor/full frames/pose_037.sprite", 56, 41, 35, 41, 1, 0x10, 9, 75, 1},
    {"rom:/X/Fourth Armor/full frames/pose_038.sprite", 56, 40, 35, 39, 1, 0x10, 10, 73, 1},

    /* Animation 0x11: current runtime dash-end slots 63..67. */
    {"rom:/X/Fourth Armor/full frames/pose_039.sprite", 40, 51, 22, 43, 1, 0x11, 0, 77, 3},
    {"rom:/X/Fourth Armor/full frames/pose_040.sprite", 34, 45, 11, 44, 1, 0x11, 1, 79, 2},
    {"rom:/X/Fourth Armor/full frames/pose_041.sprite", 56, 43, 27, 43, 1, 0x11, 2, 81, 7},
    {"rom:/X/Fourth Armor/full frames/pose_042.sprite", 48, 43, 27, 43, 1, 0x11, 3, 83, 5},
    {"rom:/X/Fourth Armor/full frames/pose_043.sprite", 48, 43, 27, 43, 1, 0x11, 4, 83, 96},

    /* Animation 0x0A: original Fourth Armor jump sequence. */
    {"rom:/X/Fourth Armor/full frames/pose_044.sprite", 42, 49, 19, 49, 1, 0x0A, 0, 33, 2},
    {"rom:/X/Fourth Armor/full frames/pose_045.sprite", 40, 57, 19, 52, 1, 0x0A, 1, 35, 4},
    {"rom:/X/Fourth Armor/full frames/pose_046.sprite", 40, 56, 19, 54, 1, 0x0A, 2, 37, 6},
    {"rom:/X/Fourth Armor/full frames/pose_047.sprite", 39, 59, 13, 57, 1, 0x0A, 3, 39, 96},

    /* Animation 0x0B: original Fourth Armor falling sequence. */
    {"rom:/X/Fourth Armor/full frames/pose_048.sprite", 40, 57, 19, 53, 1, 0x0B, 0, 41, 4},
    {"rom:/X/Fourth Armor/full frames/pose_049.sprite", 40, 56, 19, 51, 1, 0x0B, 1, 43, 4},
    {"rom:/X/Fourth Armor/full frames/pose_050.sprite", 41, 56, 20, 53, 1, 0x0B, 2, 45, 4},
    {"rom:/X/Fourth Armor/full frames/pose_051.sprite", 43, 56, 22, 55, 1, 0x0B, 3, 47, 96},
};

#endif
