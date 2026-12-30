#ifndef MMX4_TITLE_SCREEN_H
#define MMX4_TITLE_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

#include "player_simulation.h"

/* Runs only the native 320x240 title state and releases title-owned resources
 * before returning. Character selection is an explicit next presentation
 * owner in character_select.c. The selected_character parameter remains for
 * the established gameplay handoff API; character_select_run updates it. */
bool title_screen_run(uint32_t *start_ticks, Character *selected_character);

/* Diagnostic overlays may reuse the title's registered debug font after the
 * title-to-gameplay handoff.  This reports ownership, not font contents. */
bool title_screen_debug_font_available(void);

/* Main owns the VI callback because gameplay also uses this counter. */
uint32_t mmx4_display_vblank_count(void);

#endif
