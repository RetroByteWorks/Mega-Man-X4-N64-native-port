#ifndef MMX4_TITLE_SCREEN_H
#define MMX4_TITLE_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

/* Runs the native 320x240 title state and returns after a new Start press.
 * When non-NULL, start_ticks receives the timestamp of that new press. */
bool title_screen_run(uint32_t *start_ticks);

/* Main owns the VI callback because gameplay also uses this counter. */
uint32_t mmx4_display_vblank_count(void);

#endif
