#ifndef MMX4_DIRECTIONAL_INPUT_H
#define MMX4_DIRECTIONAL_INPUT_H

#include <stdint.h>

#include <joypad.h>

/* Preserve the existing Normal X movement thresholds. */
#define DIRECTIONAL_INPUT_STICK_LEFT_THRESHOLD (-20)
#define DIRECTIONAL_INPUT_STICK_RIGHT_THRESHOLD 20

typedef struct {
    int dpad_left_latched;
    int dpad_right_latched;
    int logical_left_held;
    int logical_right_held;
} directional_input_state_t;

typedef struct {
    int left_held;
    int right_held;
    int left_pressed;
    int right_pressed;
    int left_released;
    int right_released;
} directional_input_t;

void directional_input_reset(directional_input_state_t *state,
                             joypad_buttons_t held, int8_t stick_x);

directional_input_t directional_input_update(
    directional_input_state_t *state,
    joypad_buttons_t held,
    joypad_buttons_t pressed,
    joypad_buttons_t released,
    int8_t stick_x);

/* Return a direction only when exactly one logical direction was newly
 * pressed and the resulting logical held state is unambiguous. */
int directional_input_pressed_direction(const directional_input_t *input);

#endif
