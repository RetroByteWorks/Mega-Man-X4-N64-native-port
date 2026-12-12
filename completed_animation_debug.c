#include <libdragon.h>
#include <stdbool.h>

#include "completed_animation_debug_assets.h"

enum {
    FONT_DEBUG = 1,
    PREVIEW_X = 112,
    PREVIEW_Y = 62,
    PREVIEW_SCALE = 2,
};

typedef enum {
    TRACK_NORMAL_X,
    TRACK_FOURTH_ARMOR,
} DebugTrack;

static volatile uint32_t display_vblank_count;
static sprite_t *normal_layers[COMPLETED_NORMAL_LAYER_COUNT];
static sprite_t *fourth_sprite;
static int category_index;
static int pose_index;
static int fourth_pose_index;
static int animation_ticks;
static bool playing = true;
static DebugTrack track = TRACK_NORMAL_X;

static void count_display_vblank(void) {
    display_vblank_count++;
}

static const completed_normal_pose_t *normal_pose(void) {
    return &completed_normal_poses[pose_index];
}

static const completed_fourth_pose_t *fourth_pose(void) {
    return &completed_fourth_poses[fourth_pose_index];
}

static void unload_sprites(void) {
    rspq_wait();
    for (int i = 0; i < COMPLETED_NORMAL_LAYER_COUNT; i++) {
        if (normal_layers[i]) {
            sprite_free(normal_layers[i]);
            normal_layers[i] = NULL;
        }
    }
    if (fourth_sprite) {
        sprite_free(fourth_sprite);
        fourth_sprite = NULL;
    }
}

static void load_normal_pose(void) {
    for (int i = 0; i < COMPLETED_NORMAL_LAYER_COUNT; i++) {
        normal_layers[i] = sprite_load(normal_pose()->layer_paths[i]);
    }
}

static void load_fourth_pose(void) {
    fourth_sprite = sprite_load(fourth_pose()->path);
}

static void load_current_pose(void) {
    unload_sprites();
    animation_ticks = 0;
    if (track == TRACK_NORMAL_X) {
        load_normal_pose();
    } else {
        load_fourth_pose();
    }
}

static void select_normal_category(int next_category) {
    category_index = (next_category + COMPLETED_NORMAL_CATEGORY_COUNT) %
                     COMPLETED_NORMAL_CATEGORY_COUNT;
    pose_index = completed_normal_categories[category_index].first_pose;
    load_current_pose();
}

static void select_normal_pose(int delta) {
    const completed_normal_category_t *category =
        &completed_normal_categories[category_index];
    int local = pose_index - category->first_pose;
    local = (local + delta + category->pose_count) % category->pose_count;
    pose_index = category->first_pose + local;
    load_current_pose();
}

static void select_fourth_pose(int delta) {
    fourth_pose_index = (fourth_pose_index + delta + COMPLETED_FOURTH_POSE_COUNT) %
                        COMPLETED_FOURTH_POSE_COUNT;
    load_current_pose();
}

static void process_input(void) {
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);

    if (pressed.a) {
        track = track == TRACK_NORMAL_X ? TRACK_FOURTH_ARMOR : TRACK_NORMAL_X;
        load_current_pose();
        return;
    }
    if (pressed.start) {
        playing = !playing;
        return;
    }

    if (track == TRACK_NORMAL_X) {
        if (pressed.d_up) {
            select_normal_category(category_index - 1);
        } else if (pressed.d_down) {
            select_normal_category(category_index + 1);
        } else if (pressed.d_left) {
            select_normal_pose(-1);
        } else if (pressed.d_right) {
            select_normal_pose(1);
        }
    } else if (pressed.d_left) {
        select_fourth_pose(-1);
    } else if (pressed.d_right) {
        select_fourth_pose(1);
    }
}

static void advance_animation(uint32_t elapsed_vblanks) {
    if (!playing || elapsed_vblanks == 0) {
        return;
    }
    const int duration = track == TRACK_NORMAL_X
        ? normal_pose()->duration : fourth_pose()->duration;
    animation_ticks += (int)elapsed_vblanks;
    if (animation_ticks < duration) {
        return;
    }
    animation_ticks = 0;
    if (track == TRACK_NORMAL_X) {
        select_normal_pose(1);
    } else {
        select_fourth_pose(1);
    }
}

static void draw_current_pose(void) {
    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);
    if (track == TRACK_NORMAL_X) {
        /* Every layer is a full original pose canvas. Drawing at one shared
         * origin retains the approved source positioning and alignment. */
        for (int i = 0; i < COMPLETED_NORMAL_LAYER_COUNT; i++) {
            if (!normal_layers[i]) {
                continue;
            }
            rdpq_sprite_blit(normal_layers[i], PREVIEW_X, PREVIEW_Y,
                             &(rdpq_blitparms_t){
                                 .scale_x = PREVIEW_SCALE,
                                 .scale_y = PREVIEW_SCALE,
                             });
        }
    } else if (fourth_sprite) {
        rdpq_sprite_blit(fourth_sprite, PREVIEW_X, PREVIEW_Y,
                         &(rdpq_blitparms_t){
                             .scale_x = PREVIEW_SCALE,
                             .scale_y = PREVIEW_SCALE,
                         });
    }
}

static void draw_interface(void) {
    if (track == TRACK_NORMAL_X) {
        const completed_normal_pose_t *pose = normal_pose();
        const completed_normal_category_t *category =
            &completed_normal_categories[category_index];
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 8,
                         "COMPLETED NORMAL X - %s", pose->category);
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 20,
                         "ANIM 0x%02X STEP %d FRAME %03d",
                         pose->animation_id, pose->step, pose->frame_id);
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 32,
                         "DURATION %d EVENT %d  POSE %d/%d",
                         pose->duration, pose->event,
                         pose_index - category->first_pose + 1,
                         category->pose_count);
    } else {
        const completed_fourth_pose_t *pose = fourth_pose();
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 8,
                         "CLEAN FOURTH ARMOR - %s", pose->category);
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 20,
                         "ANIM 0x%02X STEP %d FRAME %03d",
                         pose->animation_id, pose->step, pose->frame_id);
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 32,
                         "DURATION %d EVENT %d  POSE %d/%d",
                         pose->duration, pose->event,
                         fourth_pose_index + 1, COMPLETED_FOURTH_POSE_COUNT);
    }
    rdpq_text_print(NULL, FONT_DEBUG, 8, 52,
                    track == TRACK_NORMAL_X ? "A Fourth Armor  START pause"
                                            : "A Normal X      START pause");
    rdpq_text_print(NULL, FONT_DEBUG, 8, 220,
                    track == TRACK_NORMAL_X ? "U/D category  L/R step"
                                            : "L/R step        Zero assets preserved");
    rdpq_text_printf(NULL, FONT_DEBUG, 8, 232,
                     "%s  SCALE %d  SOURCE CANVAS",
                     playing ? "PLAY" : "PAUSE", PREVIEW_SCALE);
}

int main(void) {
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2,
                 GAMMA_NONE, FILTERS_RESAMPLE);
    register_VI_handler(count_display_vblank);
    rdpq_init();
    joypad_init();
    dfs_init(DFS_DEFAULT_LOCATION);
    rdpq_text_register_font(FONT_DEBUG,
                            rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));
    load_current_pose();

    uint32_t last_vblank = display_vblank_count;
    while (true) {
        joypad_poll();
        process_input();
        uint32_t current_vblank = display_vblank_count;
        uint32_t elapsed_vblanks = current_vblank - last_vblank;
        last_vblank = current_vblank;
        advance_animation(elapsed_vblanks);

        surface_t *display = display_get();
        rdpq_attach(display, NULL);
        rdpq_clear(RGBA32(8, 10, 18, 255));
        draw_current_pose();
        draw_interface();
        rdpq_detach_show();
    }

    unload_sprites();
    return 0;
}
