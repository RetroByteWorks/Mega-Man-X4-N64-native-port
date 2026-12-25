#ifndef MMX4_TITLE_SCREEN_H
#define MMX4_TITLE_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

#include "player_simulation.h"

/* Runs the native 320x240 title state, then the provisional X/Zero selector,
 * and returns after a new Start press followed by a fresh A confirmation.
 * When non-NULL, start_ticks receives the timestamp of the Start press and
 * selected_character receives the existing authoritative character ID. */
bool title_screen_run(uint32_t *start_ticks, Character *selected_character);

/* Diagnostic overlays may reuse the title's registered debug font after the
 * title-to-gameplay handoff.  This reports ownership, not font contents. */
bool title_screen_debug_font_available(void);

/* Main owns the VI callback because gameplay also uses this counter. */
uint32_t mmx4_display_vblank_count(void);

#endif
