#include "directional_input.h"

#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

#undef assert
static void test_assert_failed(const char *expression, int line)
{
    (void)expression;
    (void)line;
    write(2, "directional input assertion failed\n", 35);
    abort();
}
#define assert(expression) do { \
    if (!(expression)) { \
        test_assert_failed(#expression, __LINE__); \
    } \
} while (0)

static joypad_buttons_t buttons(int left, int right)
{
    joypad_buttons_t value = { 0 };
    value.d_left = left != 0;
    value.d_right = right != 0;
    return value;
}

static directional_input_t update(
    directional_input_state_t *state,
    joypad_buttons_t held,
    joypad_buttons_t pressed,
    joypad_buttons_t released,
    int8_t stick_x)
{
    return directional_input_update(state, held, pressed, released, stick_x);
}

static void test_threshold_boundaries(void)
{
    directional_input_state_t state = { 0 };
    directional_input_reset(&state, buttons(0, 0), 0);

    directional_input_t value = update(&state, buttons(0, 0),
                                       buttons(0, 0), buttons(0, 0), -20);
    assert(!value.left_held);
    assert(!value.left_pressed);

    value = update(&state, buttons(0, 0), buttons(0, 0), buttons(0, 0), -21);
    assert(value.left_held);
    assert(value.left_pressed);
    assert(directional_input_pressed_direction(&value) == -1);

    value = update(&state, buttons(0, 0), buttons(0, 0), buttons(0, 0), -21);
    assert(value.left_held);
    assert(!value.left_pressed);

    value = update(&state, buttons(0, 0), buttons(0, 0), buttons(0, 0), -20);
    assert(!value.left_held);
    assert(value.left_released);

    value = update(&state, buttons(0, 0), buttons(0, 0), buttons(0, 0), 20);
    assert(!value.right_held);
    value = update(&state, buttons(0, 0), buttons(0, 0), buttons(0, 0), 21);
    assert(value.right_held);
    assert(value.right_pressed);
    assert(directional_input_pressed_direction(&value) == 1);
}

static void test_pressed_held_skew_waits_for_release_edge(void)
{
    directional_input_state_t state = { 0 };
    directional_input_reset(&state, buttons(0, 0), 0);

    joypad_buttons_t left_pressed = buttons(1, 0);
    directional_input_t value = update(&state, buttons(0, 0),
                                       left_pressed, buttons(0, 0), 0);
    assert(value.left_held);
    assert(value.left_pressed);
    assert(!value.left_released);

    value = update(&state, buttons(1, 0), buttons(0, 0), buttons(0, 0), 0);
    assert(value.left_held);
    assert(!value.left_pressed);
    assert(!value.left_released);

    value = update(&state, buttons(0, 0), buttons(0, 0),
                   buttons(1, 0), 0);
    assert(!value.left_held);
    assert(value.left_released);
}

static void test_simultaneous_sources_emit_one_event(void)
{
    directional_input_state_t state = { 0 };
    directional_input_reset(&state, buttons(0, 0), 0);

    directional_input_t value = update(&state, buttons(0, 0),
                                       buttons(1, 0), buttons(0, 0), -21);
    assert(value.left_held);
    assert(value.left_pressed);
    assert(!value.right_pressed);
    assert(directional_input_pressed_direction(&value) == -1);

    value = update(&state, buttons(1, 0), buttons(0, 0), buttons(0, 0), -30);
    assert(value.left_held);
    assert(!value.left_pressed);

    /* Releasing D-pad while analog remains left-held is not a logical
     * release, so the next analog sample cannot create a duplicate tap. */
    value = update(&state, buttons(0, 0), buttons(0, 0),
                   buttons(1, 0), -30);
    assert(value.left_held);
    assert(!value.left_released);

    value = update(&state, buttons(0, 0), buttons(0, 0),
                   buttons(0, 0), 0);
    assert(!value.left_held);
    assert(value.left_released);
}

static void test_conflict_suppresses_and_recovers(void)
{
    directional_input_state_t state = { 0 };
    directional_input_reset(&state, buttons(0, 0), 0);

    directional_input_t value = update(&state, buttons(0, 0),
                                       buttons(1, 1), buttons(0, 0), 0);
    assert(value.left_held && value.right_held);
    assert(value.left_pressed && value.right_pressed);
    assert(directional_input_pressed_direction(&value) == 0);

    value = update(&state, buttons(0, 0), buttons(0, 0),
                   buttons(1, 1), 0);
    assert(!value.left_held && !value.right_held);
    assert(value.left_released && value.right_released);

    value = update(&state, buttons(0, 1), buttons(0, 1),
                   buttons(0, 0), 0);
    assert(value.right_held);
    assert(value.right_pressed);
    assert(directional_input_pressed_direction(&value) == 1);
}

static void test_reset_discards_stale_state(void)
{
    directional_input_state_t state = { 0 };
    directional_input_reset(&state, buttons(0, 0), 0);
    (void)update(&state, buttons(1, 0), buttons(1, 0), buttons(0, 0), 0);
    assert(state.logical_left_held);

    directional_input_reset(&state, buttons(0, 0), 0);
    directional_input_t value = update(&state, buttons(0, 0),
                                       buttons(0, 0), buttons(0, 0), 0);
    assert(!value.left_held && !value.right_held);
    assert(!value.left_pressed && !value.left_released);
}

int main(void)
{
    test_threshold_boundaries();
    test_pressed_held_skew_waits_for_release_edge();
    test_simultaneous_sources_emit_one_event();
    test_conflict_suppresses_and_recovers();
    test_reset_discards_stale_state();
    return 0;
}
