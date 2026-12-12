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
/* Render the isolated ST00_00 glass blend test. The function returns with no
 * RDP attachment active; the caller owns display_show(). */
void stage_glass_blend_diagnostic_run(stage_renderer_t *renderer,
                                      surface_t *display);
#endif

#endif
