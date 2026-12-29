#ifndef MMX4_STAGE_GLASS_DIAGNOSTIC_H
#define MMX4_STAGE_GLASS_DIAGNOSTIC_H

#include <libdragon.h>

#include "stage_renderer.h"

#ifndef STAGE_GLASS_BLEND_DIAGNOSTIC
#define STAGE_GLASS_BLEND_DIAGNOSTIC 0
#endif

#ifndef STAGE_GLASS_CPU_DIAGNOSTIC
#define STAGE_GLASS_CPU_DIAGNOSTIC 0
#endif

#if STAGE_GLASS_BLEND_DIAGNOSTIC
/* Diagnostic-only gameplay controls and overlay. Both operate on the
 * already-attached frame and never detach, wait, read back, allocate, or
 * upload texture/TLUT data. */
void stage_glass_blend_diagnostic_poll(stage_renderer_t *renderer,
                                       joypad_buttons_t pressed);
void stage_glass_blend_diagnostic_draw_overlay(
    stage_renderer_t *renderer, uint32_t frame_processing_us);
#endif

#endif
