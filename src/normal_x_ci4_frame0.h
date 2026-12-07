#ifndef NORMAL_X_CI4_FRAME0_H
#define NORMAL_X_CI4_FRAME0_H

#include <stdbool.h>

/* Load the verified Normal X CI4 resources. */
bool normal_x_ci4_frame0_init(void);

/*
 * Draw frame 0 at the existing player's screen-space center/ground anchor.
 * facing_left follows gameplay state: true is left-facing, false is right.
 */
bool normal_x_ci4_frame0_draw(int player_center_x, int player_ground_y,
                              bool facing_left);

/* Draw one step of Normal X PS1 animation 0x5B (full charge). */
bool normal_x_ci4_full_charge_draw(int step, int player_center_x,
                                   int player_ground_y, bool facing_left);

#endif
