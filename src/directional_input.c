#include "directional_input.h"

static int directional_input_update_dpad_latch(
    int previous, int held, int pressed, int released)
{
    /* A simultaneous press/release is ambiguous; preserve the prior source
     * state instead of manufacturing two logical transitions. */
    if (pressed && released) {
        return previous;
    }
    if (pressed) {
        return 1;
    }
    if (released) {
        return 0;
    }
    /* Do not clear from a transient held=0 sample. The verified input path can
     * publish the D-pad press edge one VBlank before its held level. */
    return previous || held;
}

static int directional_input_stick_left(int8_t stick_x)
{
    return stick_x < DIRECTIONAL_INPUT_STICK_LEFT_THRESHOLD;
}

static int directional_input_stick_right(int8_t stick_x)
{
    return stick_x > DIRECTIONAL_INPUT_STICK_RIGHT_THRESHOLD;
}

void directional_input_reset(directional_input_state_t *state,
                             joypad_buttons_t held, int8_t stick_x)
{
    if (!state) {
        return;
    }

    const int analog_left = directional_input_stick_left(stick_x);
    const int analog_right = directional_input_stick_right(stick_x);
    state->dpad_left_latched = held.d_left;
    state->dpad_right_latched = held.d_right;
    state->logical_left_held = held.d_left || analog_left;
    state->logical_right_held = held.d_right || analog_right;
}

directional_input_t directional_input_update(
    directional_input_state_t *state,
    joypad_buttons_t held,
    joypad_buttons_t pressed,
    joypad_buttons_t released,
    int8_t stick_x)
{
    directional_input_t result = { 0 };
    if (!state) {
        return result;
    }

    const int previous_left_held = state->logical_left_held;
    const int previous_right_held = state->logical_right_held;
    state->dpad_left_latched = directional_input_update_dpad_latch(
        state->dpad_left_latched, held.d_left, pressed.d_left,
        released.d_left);
    state->dpad_right_latched = directional_input_update_dpad_latch(
        state->dpad_right_latched, held.d_right, pressed.d_right,
        released.d_right);

    const int analog_left = directional_input_stick_left(stick_x);
    const int analog_right = directional_input_stick_right(stick_x);
    result.left_held = state->dpad_left_latched || analog_left;
    result.right_held = state->dpad_right_latched || analog_right;
    result.left_pressed = result.left_held && !previous_left_held;
    result.right_pressed = result.right_held && !previous_right_held;
    result.left_released = previous_left_held && !result.left_held;
    result.right_released = previous_right_held && !result.right_held;
    state->logical_left_held = result.left_held;
    state->logical_right_held = result.right_held;
    return result;
}

int directional_input_pressed_direction(const directional_input_t *input)
{
    if (!input || input->left_held == input->right_held) {
        return 0;
    }
    if (input->left_pressed && !input->right_pressed && input->left_held) {
        return -1;
    }
    if (input->right_pressed && !input->left_pressed && input->right_held) {
        return 1;
    }
    return 0;
}
