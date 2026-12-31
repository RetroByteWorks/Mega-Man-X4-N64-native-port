#ifndef MMX4_STAGE_READY_RENDER_H
#define MMX4_STAGE_READY_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include <libdragon.h>

#define STAGE_READY_BLUE_SPRITE_COUNT 4u
#define STAGE_READY_PS1_LAYER_COUNT 4u
#define STAGE_READY_PS1_PRIMITIVE_COLOR_INDEX 5u

const uint16_t *stage_ready_blue_palette(uint8_t palette_position);
void stage_ready_set_blue_palette(sprite_t *const *sprites,
                                  uint8_t palette_position);
void stage_ready_set_shadow_palette(sprite_t *const *sprites,
                                    uint8_t palette_position, bool black);
const uint8_t *stage_ready_ps1_layer_order(void);

void stage_ready_render_draw_ready_quad(const int vertices[4][2]);
void stage_ready_render_draw_sweep(int x);

void stage_ready_render_begin_geometry(void);
void stage_ready_render_begin_sprites(void);
void stage_ready_render_end_sprites(void);
void stage_ready_render_begin_fade(void);
void stage_ready_render_end_fade(void);
void stage_ready_render_end_geometry(void);
void stage_ready_render_diag_frame(uint32_t outer_frame, bool enabled);

/* Compile-time-gated Phase 6N rendering isolation.  This is an overlay
 * diagnostic only; the normal READY path remains owned by main.c. */
void stage_ready_render_isolation_draw(
    sprite_t *const *blue_sprites, sprite_t *const *shadow_sprites,
    uint32_t outer_frame);

/* Compile-time-gated Phase 6O packaging comparison.  The three sprites are
 * drawn at native dimensions under one identical RDP state scope. */
void stage_ready_render_packaging_draw(
    sprite_t *const *custom_ready, sprite_t *const *standard_ready,
    sprite_t *known_good_gameplay, uint32_t outer_frame);

/* Compile-time-gated Phase 6V palette/TLUT and submission-order isolation. */
void stage_ready_render_palette_isolation_draw(
    sprite_t *const *blue_sprites, sprite_t *const *shadow_sprites,
    uint32_t outer_frame);

/* Compile-time-gated Phase 6Z production-path boundary capture. */
void stage_ready_production_render_diag_begin_frame(
    void *display_surface, uint32_t outer_frame);
bool stage_ready_production_render_diag_active(void);
bool stage_ready_production_render_diag_suppress_subsequent(void);
uint8_t stage_ready_production_render_diag_palette_position(void);
void stage_ready_production_render_diag_submission(
    sprite_t *shadow, sprite_t *blue, int x, int y);
void stage_ready_production_render_diag_boundary(const char *boundary);

#endif
