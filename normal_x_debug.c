#include <libdragon.h>
#include <stdbool.h>

#include "normal_x_debug_assets.h"

/* Original Normal X debug preview origin and base-first layer flow. */
enum {
    FONT_DEBUG = 1,
    PREVIEW_X = 70,
    PREVIEW_Y = 48,
    PREVIEW_SCALE = 2,
    SHOOTING_SPRITE_OFFSET_Y = 48,
};

static sprite_t *loaded_base;
static sprite_t *loaded_layers[NORMAL_X_DEBUG_LAYER_COUNT];
static bool layer_enabled[NORMAL_X_DEBUG_LAYER_COUNT] = {
    true, true, true, true,
};
static int highlighted_layer = 0;
static int current_pose = 0;
static bool menu_open = false;
static bool pose_left_held = false;
static bool pose_right_held = false;
static int shooting_alignment_candidate = 0;
/* Selected frame-085 legs position before the shared sprite translation. */
static int shooting_legs_adjust_screen_x = 4;
static int shooting_legs_adjust_screen_y = 1;

/* Frame-085 A/B candidates. Candidate zero is the unchanged baseline. */
static const int shooting_alignment_delta[5][2] = {
    { 0,  0 }, /* baseline: (66,48) */
    { 0, -1 }, /* Test A: one pixel up */
    { 0,  1 }, /* Test A: one pixel down */
    {-1,  0 }, /* Test B: one pixel left */
    { 1,  0 }, /* Test B: one pixel right */
};

static const char *shooting_alignment_name[5] = {
    "BASELINE",
    "A UP",
    "A DOWN",
    "B LEFT",
    "B RIGHT",
};

static const normal_x_debug_pose_t *active_pose(void) {
    return &normal_x_debug_poses[current_pose];
}

static bool is_shooting_frame_085(void) {
    return active_pose()->animation_id == 88 &&
        active_pose()->frame_id == 85;
}

static int sprite_origin_y(void) {
    return PREVIEW_Y +
        (is_shooting_frame_085() ? SHOOTING_SPRITE_OFFSET_Y : 0);
}

static int overlay_base_anchor_x(void) {
    const normal_x_debug_pose_t *pose = active_pose();
    return pose->base_is_sheet ? pose->base_canvas_offset_x : pose->base_trim_x;
}

static int overlay_base_anchor_y(void) {
    const normal_x_debug_pose_t *pose = active_pose();
    return pose->base_is_sheet ? pose->base_canvas_offset_y : pose->base_trim_y;
}

static int overlay_origin_x(void) {
    int origin = PREVIEW_X +
        (overlay_base_anchor_x() - active_pose()->overlay_trim_x) * PREVIEW_SCALE;
    if (active_pose()->animation_id == 88 && active_pose()->frame_id == 85) {
        origin += shooting_alignment_delta[shooting_alignment_candidate][0];
    }
    return origin;
}

static int overlay_origin_y(void) {
    int origin = sprite_origin_y() +
        (overlay_base_anchor_y() - active_pose()->overlay_trim_y) * PREVIEW_SCALE;
    if (active_pose()->animation_id == 88 && active_pose()->frame_id == 85) {
        origin += shooting_alignment_delta[shooting_alignment_candidate][1];
    }
    return origin;
}

static void blit_sheet_crop(sprite_t *sheet, const normal_x_debug_pose_t *pose,
                            int draw_x, int draw_y) {
    if (!sheet || !pose) {
        return;
    }
    rdpq_blitparms_t parms = {
        .s0 = pose->base_src_x,
        .t0 = pose->base_src_y - pose->base_src_y_offset,
        .width = pose->base_src_width,
        .height = pose->base_src_height,
        .scale_x = PREVIEW_SCALE,
        .scale_y = PREVIEW_SCALE,
    };

    /* The shooting atlas is rendered the same way as gameplay's
     * idle_shoot_crisp.sprite path. The jump/fall atlas is cropped through
     * its surface because its source coordinates use the original atlas Y
     * position minus JUMP_FALL_ATLAS_SOURCE_Y. */
    if (pose->base_src_y_offset == 0) {
        rdpq_sprite_blit(sheet, draw_x, draw_y, &parms);
    } else {
        surface_t surface = sprite_get_pixels(sheet);
        rdpq_tex_blit(&surface, draw_x, draw_y, &parms);
    }
}

static void unload_pose(void) {
    rspq_wait();
    if (loaded_base) {
        sprite_free(loaded_base);
        loaded_base = NULL;
    }
    for (int layer = 0; layer < NORMAL_X_DEBUG_LAYER_COUNT; layer++) {
        if (loaded_layers[layer]) {
            sprite_free(loaded_layers[layer]);
            loaded_layers[layer] = NULL;
        }
    }
}

static void load_pose(int pose_index) {
    current_pose = pose_index;
    shooting_legs_adjust_screen_x = 4;
    shooting_legs_adjust_screen_y = 1;
    unload_pose();
    loaded_base = sprite_load(active_pose()->base_path);
    for (int layer = 0; layer < NORMAL_X_DEBUG_LAYER_COUNT; layer++) {
        loaded_layers[layer] = sprite_load(active_pose()->layer_paths[layer]);
    }
}

static void process_input(void) {
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
    joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
    bool pose_left_pressed = pressed.d_left ||
        (held.d_left && !pose_left_held);
    bool pose_right_pressed = pressed.d_right ||
        (held.d_right && !pose_right_held);

    /* Keep a debounced edge for backends that expose D-pad state as held input. */
    pose_left_held = held.d_left;
    pose_right_held = held.d_right;

    if (pressed.r) {
        menu_open = !menu_open;
        return;
    }

    if (!menu_open && pressed.l &&
        is_shooting_frame_085()) {
        shooting_alignment_candidate =
            (shooting_alignment_candidate + 1) % 5;
        return;
    }

    if (is_shooting_frame_085()) {
        if (pressed.c_left) {
            shooting_legs_adjust_screen_x--;
        } else if (pressed.c_right) {
            shooting_legs_adjust_screen_x++;
        } else if (pressed.c_up) {
            shooting_legs_adjust_screen_y--;
        } else if (pressed.c_down) {
            shooting_legs_adjust_screen_y++;
        } else {
            /* No temporary leg adjustment this frame. */
            goto process_pose_navigation;
        }
        return;
    }

process_pose_navigation:

    if (pose_left_pressed) {
        load_pose((current_pose + NORMAL_X_DEBUG_POSE_COUNT - 1) %
                  NORMAL_X_DEBUG_POSE_COUNT);
        return;
    }
    if (pose_right_pressed) {
        load_pose((current_pose + 1) % NORMAL_X_DEBUG_POSE_COUNT);
        return;
    }

    if (!menu_open) {
        return;
    }

    if (pressed.d_up) {
        highlighted_layer =
            (highlighted_layer + NORMAL_X_DEBUG_LAYER_COUNT - 1) %
            NORMAL_X_DEBUG_LAYER_COUNT;
    } else if (pressed.d_down) {
        highlighted_layer =
            (highlighted_layer + 1) % NORMAL_X_DEBUG_LAYER_COUNT;
    }
    if (pressed.a) {
        layer_enabled[highlighted_layer] = !layer_enabled[highlighted_layer];
    }
}

static void draw_pose(void) {
    const int overlay_x = overlay_origin_x();
    const int overlay_y = overlay_origin_y();

    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);

    /* Exactly one visible base for the selected debug pose. */
    if (loaded_base) {
        if (active_pose()->base_is_sheet) {
            /* Match gameplay: crop the existing runtime atlas rather than
             * baking a second copy of the pose into the debug filesystem. */
            blit_sheet_crop(
                loaded_base,
                active_pose(),
                PREVIEW_X + active_pose()->base_canvas_offset_x * PREVIEW_SCALE,
                sprite_origin_y() + active_pose()->base_canvas_offset_y * PREVIEW_SCALE);
        } else {
            rdpq_sprite_blit(loaded_base, PREVIEW_X, sprite_origin_y(),
                             &(rdpq_blitparms_t){
                                 .scale_x = PREVIEW_SCALE,
                                 .scale_y = PREVIEW_SCALE,
                             });
        }
    }

    /* Anatomical layers use their original full-canvas coordinates. */
    for (int order = 0; order < NORMAL_X_DEBUG_LAYER_COUNT; order++) {
        int layer = active_pose()->draw_order[order];
        if (!layer_enabled[layer] || !loaded_layers[layer]) {
            continue;
        }
        int layer_x = overlay_x +
            active_pose()->layer_offset_x[layer] * PREVIEW_SCALE;
        int layer_y = overlay_y +
            active_pose()->layer_offset_y[layer] * PREVIEW_SCALE;
        if (layer == 3 && is_shooting_frame_085()) {
            layer_x += shooting_legs_adjust_screen_x;
            layer_y += shooting_legs_adjust_screen_y;
        }
        rdpq_sprite_blit(loaded_layers[layer],
                         layer_x,
                         layer_y,
                         &(rdpq_blitparms_t){
                             .scale_x = PREVIEW_SCALE,
                             .scale_y = PREVIEW_SCALE,
                         });
    }
}

static void draw_interface(void) {
    const int overlay_x = overlay_origin_x();
    const int overlay_y = overlay_origin_y();

    rdpq_text_printf(NULL, FONT_DEBUG, 8, 8, "%s", active_pose()->name);
    rdpq_text_printf(NULL, FONT_DEBUG, 8, 20,
                     "ANIM %s STEP %d FRAME %03d DUR %d EVENT %d",
                     active_pose()->animation_id_hex, active_pose()->step,
                     active_pose()->frame_id, active_pose()->duration,
                     active_pose()->event);
    rdpq_text_printf(NULL, FONT_DEBUG, 8, 32,
                     "BASE TRIM (%d,%d) OVERLAY TRIM (%d,%d)",
                     active_pose()->base_trim_x, active_pose()->base_trim_y,
                     active_pose()->overlay_trim_x, active_pose()->overlay_trim_y);
    rdpq_text_printf(NULL, FONT_DEBUG, 8, 44,
                     "OVERLAY ORIGIN (%d,%d) SCALE %d",
                     overlay_x, overlay_y, PREVIEW_SCALE);
    rdpq_text_print(NULL, FONT_DEBUG, 8, 56,
                    "L align A/B  L/R pose  R menu  A toggle  U/D layer");
    if (is_shooting_frame_085()) {
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 68,
                         "ALIGN %d/5 %s DELTA (%d,%d)",
                         shooting_alignment_candidate + 1,
                         shooting_alignment_name[shooting_alignment_candidate],
                         shooting_alignment_delta[shooting_alignment_candidate][0],
                         shooting_alignment_delta[shooting_alignment_candidate][1]);
        rdpq_text_printf(NULL, FONT_DEBUG, 8, 80,
                         "LEGS ORIGIN (%d,%d) C-PAD MOVE (%d,%d)",
                         overlay_x + active_pose()->layer_offset_x[3] * PREVIEW_SCALE +
                             shooting_legs_adjust_screen_x,
                         overlay_y + active_pose()->layer_offset_y[3] * PREVIEW_SCALE +
                             shooting_legs_adjust_screen_y,
                         shooting_legs_adjust_screen_x,
                         shooting_legs_adjust_screen_y);
    }
    rdpq_text_printf(NULL, FONT_DEBUG, 8, 220,
                     "POSE %d/%d  %s", current_pose + 1,
                     NORMAL_X_DEBUG_POSE_COUNT, menu_open ? "MENU OPEN" : "MENU CLOSED");
    if (!menu_open) {
        return;
    }

    rdpq_text_print(NULL, FONT_DEBUG, 220, 72, "ANATOMICAL LAYERS");
    for (int layer = 0; layer < NORMAL_X_DEBUG_LAYER_COUNT; layer++) {
        rdpq_text_printf(NULL, FONT_DEBUG, 220, 86 + layer * 12,
                         "%c %-12s %s",
                         layer == highlighted_layer ? '>' : ' ',
                         active_pose()->layer_names[layer],
                         layer_enabled[layer] ? "ON" : "OFF");
    }
}

int main(void) {
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2,
                 GAMMA_NONE, FILTERS_RESAMPLE);
    rdpq_init();
    joypad_init();
    dfs_init(DFS_DEFAULT_LOCATION);
    rdpq_text_register_font(FONT_DEBUG,
                            rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO));
    load_pose(0);

    while (true) {
        joypad_poll();
        process_input();

        surface_t *display = display_get();
        rdpq_attach(display, NULL);
        rdpq_clear(RGBA32(8, 10, 18, 255));
        draw_pose();
        draw_interface();
        rdpq_detach_show();
    }

    unload_pose();
    return 0;
}
