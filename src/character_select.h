#ifndef MMX4_CHARACTER_SELECT_H
#define MMX4_CHARACTER_SELECT_H

#include <stdbool.h>

#include "player_simulation.h"

/* Owns the selector presentation after title resources have been released.
 * The selected character remains the existing gameplay Character enum. */
void character_select_log_heap(const char *boundary);
bool character_select_run(Character *selected_character);

#endif
