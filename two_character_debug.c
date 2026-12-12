#include <libdragon.h>
#include <stdbool.h>

#include "two_character_debug_assets.h"

/* Same preview origin and base-first layer flow as normal_x_debug.c. */
enum {
    FONT_DEBUG = 1,
    PREVIEW_X = 70,
    PREVIEW_Y = 48,
    PREVIEW_SCALE = 2,
};

static sprite_t *loaded_base;
static sprite_t *loaded_layers[TWO_CHARACTER_MAX_PIECES];
static bool layer_enabled[TWO_CHARACTER_MAX_PIECES] = {
    true, true, true, true, true, true, true, true, true, true,
};
static int highlighted_layer = 0;
static bool menu_open = false;

static const two_character_asset_t *normal_asset = &two_character_assets[0];
static const two_character_asset_t *armor_asset = &two_character_assets[1];

static void unload_assets(void) {
    rspq_wait();
    if (loaded_base) {
        sprite_free(loaded_base);
        loaded_base = NULL;
    }
    for (int layer = 0; layer < TWO_CHARACTER_MAX_PIECES; layer++) {
        if (loaded_layers[layer]) {
            sprite_free(loaded_layers[layer]);
            loaded_layers[layer] = NULL;
        }
    }
}

static void load_assets(void) {
    loaded_base = sprite_load(normal_asset->base_path);
    for (int layer = 0; layer < armor_asset->piece_count; layer++) {
        loaded_layers[layer] = sprite_load(armor_asset->piece_paths[layer]);
    }
}

static void process_input(void) {
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);

    if (pressed.r) {
        menu_open = !menu_open;
        return;
    }

    if (!menu_open) {
        return;
    }

    if (pressed.d_up) {
        highlighted_layer =
            (highlighted_layer + armor_asset->piece_count - 1) % armor_asset->piece_count;
    } else if (pressed.d_down) {
        highlighted_layer = (highlighted_layer + 1) % armor_asset->piece_count;
    }
    if (pressed.a) {
        layer_enabled[highlighted_layer] = !layer_enabled[highlighted_layer];
    }
}

static void draw_overlay_test(void) {
    const int draw_x = PREVIEW_X;
    const int draw_y = PREVIEW_Y;

    rdpq_set_mode_standard();
    rdpq_mode_alphacompare(1);

    /* One visible character position: Normal X sprite_001 is always underneath. */
    if (loaded_base) {
        rdpq_sprite_blit(loaded_base, draw_x, draw_y,
                         &(rdpq_blitparms_t){
                             .scale_x = PREVIEW_SCALE,
                             .scale_y = PREVIEW_SCALE,
                         });
    }

    /* Fourth Armor pieces retain their original full-canvas offsets. */
    for (int order = 0; order < armor_asset->piece_count; order++) {
        int layer = armor_asset->draw_order[order];
        if (!layer_enabled[layer] || !loaded_layers[layer]) {
            continue;
        }
        rdpq_sprite_blit(loaded_layers[layer], draw_x, draw_y,
                         &(rdpq_blitparms_t){
                             .scale_x = PREVIEW_SCALE,
                             .scale_y = PREVIEW_SCALE,
                         });
    }
}

static void draw_interface(void) {
    rdpq_text_print(NULL, FONT_DEBUG, 8, 8,
                    "NORMAL X SPRITE 001 + FOURTH ARMOR PIECES");
    rdpq_text_printf(NULL, FONT_DEBUG, 8, 20,
                     "BASE %dx%d  ORIGIN (%d,%d)  SCALE %d",
                     normal_asset->width, normal_asset->height,
                     PREVIEW_X, PREVIEW_Y, PREVIEW_SCALE);
    rdpq_text_print(NULL, FONT_DEBUG, 8, 32,
                    "Normal X sprite_001 remains visible underneath");
    rdpq_text_print(NULL, FONT_DEBUG, 8, 220,
                    menu_open ? "R close  A toggle  U/D layer"
                              : "R menu  U/D inactive outside menu");

    if (!menu_open) {
        return;
    }

    rdpq_text_print(NULL, FONT_DEBUG, 220, 72, "ARMOR PIECES");
    for (int layer = 0; layer < armor_asset->piece_count; layer++) {
        rdpq_text_printf(NULL, FONT_DEBUG, 220, 86 + layer * 12,
                         "%c %-12s %s",
                         layer == highlighted_layer ? '>' : ' ',
                         armor_asset->piece_names[layer],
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
    load_assets();

    while (true) {
        joypad_poll();
        process_input();

        surface_t *display = display_get();
        rdpq_attach(display, NULL);
        rdpq_clear(RGBA32(8, 10, 18, 255));
        draw_overlay_test();
        draw_interface();
        rdpq_detach_show();
    }

    unload_assets();
    return 0;
}
