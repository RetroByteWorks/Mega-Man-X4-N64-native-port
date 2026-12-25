#include <assert.h>
#include <stdint.h>

#include "player_simulation_scheduler.h"

#undef assert
#define assert(expression) do { \
    if (!(expression)) { \
        __builtin_trap(); \
    } \
} while (0)

static joypad_buttons_t buttons(int b)
{
    joypad_buttons_t value = { 0 };
    value.b = b != 0;
    return value;
}

static void update_and_capture(player_simulation_scheduler_t *scheduler,
                               uint32_t vblank, int held_b,
                               joypad_buttons_t pressed,
                               joypad_buttons_t released)
{
    (void)player_simulation_scheduler_update(scheduler, vblank);
    player_simulation_scheduler_capture_with_held_b(
        scheduler, pressed, released, held_b);
}

static void assert_edge_sequence(const player_simulation_b_input_t *input,
                                 const uint8_t *edges, uint8_t count)
{
    assert(input->event_count == count);
    for (uint8_t index = 0; index < count; index++) {
        assert(input->events[index] == edges[index]);
    }
}

static void test_zero_tick_edges_are_ordered(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 100);

    update_and_capture(&scheduler, 100, 1, buttons(1), buttons(0));
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).kind ==
           PLAYER_SIM_B_EVENT_NONE);

    update_and_capture(&scheduler, 100, 0, buttons(0), buttons(1));
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).kind ==
           PLAYER_SIM_B_EVENT_NONE);

    update_and_capture(&scheduler, 101, 0, buttons(0), buttons(0));
    player_simulation_b_input_t tap =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    const uint8_t edges[] = {
        PLAYER_SIM_B_EVENT_PRESS, PLAYER_SIM_B_EVENT_RELEASE,
    };
    assert(tap.kind == PLAYER_SIM_B_EVENT_PRESS);
    assert(!tap.held);
    assert_edge_sequence(&tap, edges, 2);
    player_simulation_scheduler_consume(&scheduler, 1);

    update_and_capture(&scheduler, 102, 0, buttons(0), buttons(0));
    player_simulation_b_input_t empty =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    assert(empty.kind == PLAYER_SIM_B_EVENT_NONE);
    assert(empty.event_count == 0);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_same_tick_release_then_press(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 110);

    update_and_capture(&scheduler, 110, 0, buttons(0), buttons(1));
    update_and_capture(&scheduler, 110, 1, buttons(1), buttons(0));
    update_and_capture(&scheduler, 111, 1, buttons(0), buttons(0));

    const player_simulation_b_input_t input =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    const uint8_t edges[] = {
        PLAYER_SIM_B_EVENT_RELEASE, PLAYER_SIM_B_EVENT_PRESS,
    };
    assert(input.kind == PLAYER_SIM_B_EVENT_RELEASE);
    assert(input.held);
    assert_edge_sequence(&input, edges, 2);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_multiple_edges_share_one_tick_in_order(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 120);

    update_and_capture(&scheduler, 120, 1, buttons(1), buttons(0));
    update_and_capture(&scheduler, 120, 0, buttons(0), buttons(1));
    update_and_capture(&scheduler, 120, 1, buttons(1), buttons(0));
    update_and_capture(&scheduler, 121, 1, buttons(0), buttons(0));

    const player_simulation_b_input_t input =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    const uint8_t edges[] = {
        PLAYER_SIM_B_EVENT_PRESS,
        PLAYER_SIM_B_EVENT_RELEASE,
        PLAYER_SIM_B_EVENT_PRESS,
    };
    assert(input.held);
    assert_edge_sequence(&input, edges, 3);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_historical_ticks_keep_previous_held_state(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 200);

    update_and_capture(&scheduler, 200, 0, buttons(0), buttons(0));
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).held ==
           0);

    update_and_capture(&scheduler, 202, 1, buttons(1), buttons(0));
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).kind ==
           PLAYER_SIM_B_EVENT_NONE);
    assert(!player_simulation_scheduler_b_input_for_tick(&scheduler, 0).held);
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 1).kind ==
           PLAYER_SIM_B_EVENT_NONE);
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 1).held ==
           0);
    player_simulation_scheduler_consume(&scheduler, 2);

    update_and_capture(&scheduler, 203, 1, buttons(0), buttons(0));
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).kind ==
           PLAYER_SIM_B_EVENT_PRESS);
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).held);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_four_tick_catch_up_and_single_consumption(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 300);

    update_and_capture(&scheduler, 300, 0, buttons(0), buttons(0));
    player_simulation_scheduler_capture_with_held_b(
        &scheduler, buttons(1), buttons(0), 1);
    assert(player_simulation_scheduler_update(&scheduler, 304) == 4);
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).kind ==
           PLAYER_SIM_B_EVENT_PRESS);
    for (uint32_t tick = 1; tick < 4; tick++) {
        assert(player_simulation_scheduler_b_input_for_tick(
                   &scheduler, tick).kind == PLAYER_SIM_B_EVENT_NONE);
    }
    player_simulation_scheduler_consume(&scheduler, 4);
    assert(player_simulation_scheduler_b_input_for_tick(&scheduler, 0).kind ==
           PLAYER_SIM_B_EVENT_NONE);
}

static void test_overflow_is_explicit(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 400);

    for (uint32_t i = 0; i < PLAYER_SIM_B_EVENT_QUEUE_CAPACITY + 2u; i++) {
        update_and_capture(&scheduler, 400, (i & 1u) != 0,
                           buttons((i & 1u) != 0),
                           buttons((i & 1u) == 0));
    }
    assert(player_simulation_scheduler_b_event_overflow_count(&scheduler) ==
           1);
}

static void fill_queue_with_stale_edges(player_simulation_scheduler_t *scheduler,
                                        uint32_t vblank)
{
    for (uint32_t index = 0;
         index < PLAYER_SIM_B_EVENT_QUEUE_CAPACITY - 1u; index++) {
        int pressed = (index & 1u) == 0;
        update_and_capture(scheduler, vblank, pressed,
                           buttons(pressed), buttons(!pressed));
    }
}

static void test_overflow_dropped_release_resynchronizes(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 600);

    fill_queue_with_stale_edges(&scheduler, 600);
    update_and_capture(&scheduler, 600, 1, buttons(1), buttons(0));
    update_and_capture(&scheduler, 600, 0, buttons(0), buttons(1));
    assert(player_simulation_scheduler_b_event_overflow_count(&scheduler) == 1);

    assert(player_simulation_scheduler_update(&scheduler, 601) == 1);
    player_simulation_b_input_t input =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    const uint8_t resync[] = { PLAYER_SIM_B_EVENT_HELD_STATE };
    assert(!input.held);
    assert_edge_sequence(&input, resync, 1);
    player_simulation_scheduler_consume(&scheduler, 1);

    update_and_capture(&scheduler, 602, 0, buttons(0), buttons(0));
    input = player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    assert(!input.held);
    assert(input.event_count == 0);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_overflow_dropped_press_resynchronizes(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 700);

    for (uint32_t index = 0;
         index < PLAYER_SIM_B_EVENT_QUEUE_CAPACITY; index++) {
        int pressed = (index & 1u) == 0;
        update_and_capture(&scheduler, 700, pressed,
                           buttons(pressed), buttons(!pressed));
    }
    update_and_capture(&scheduler, 700, 1, buttons(1), buttons(0));
    assert(player_simulation_scheduler_b_event_overflow_count(&scheduler) == 1);

    assert(player_simulation_scheduler_update(&scheduler, 701) == 1);
    player_simulation_b_input_t input =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    const uint8_t resync[] = { PLAYER_SIM_B_EVENT_HELD_STATE };
    assert(input.held);
    assert_edge_sequence(&input, resync, 1);
    player_simulation_scheduler_consume(&scheduler, 1);

    update_and_capture(&scheduler, 701, 0, buttons(0), buttons(1));
    assert(player_simulation_scheduler_update(&scheduler, 702) == 1);
    input = player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    const uint8_t release[] = { PLAYER_SIM_B_EVENT_RELEASE };
    assert(!input.held);
    assert_edge_sequence(&input, release, 1);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_repeated_overflow_recovery_and_stale_events(void)
{
    player_simulation_scheduler_t scheduler;
    player_simulation_scheduler_init(&scheduler, 800);

    fill_queue_with_stale_edges(&scheduler, 800);
    update_and_capture(&scheduler, 800, 1, buttons(1), buttons(0));
    update_and_capture(&scheduler, 800, 0, buttons(0), buttons(1));
    assert(player_simulation_scheduler_b_event_overflow_count(&scheduler) == 1);
    assert(player_simulation_scheduler_update(&scheduler, 801) == 1);
    player_simulation_b_input_t input =
        player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    assert(input.event_count == 1);
    assert(input.events[0] == PLAYER_SIM_B_EVENT_HELD_STATE);
    assert(!input.held);
    player_simulation_scheduler_consume(&scheduler, 1);

    for (uint32_t index = 0;
         index < PLAYER_SIM_B_EVENT_QUEUE_CAPACITY; index++) {
        int pressed = (index & 1u) == 0;
        update_and_capture(&scheduler, 801, pressed,
                           buttons(pressed), buttons(!pressed));
    }
    update_and_capture(&scheduler, 801, 1, buttons(1), buttons(0));
    assert(player_simulation_scheduler_b_event_overflow_count(&scheduler) == 2);
    assert(player_simulation_scheduler_update(&scheduler, 802) == 1);
    input = player_simulation_scheduler_b_input_for_tick(&scheduler, 0);
    assert(input.event_count == 1);
    assert(input.events[0] == PLAYER_SIM_B_EVENT_HELD_STATE);
    assert(input.held);
    player_simulation_scheduler_consume(&scheduler, 1);
}

static void test_render_partitions_deliver_same_edges(void)
{
    player_simulation_scheduler_t one_tick;
    player_simulation_scheduler_t two_ticks;
    player_simulation_scheduler_init(&one_tick, 500);
    player_simulation_scheduler_init(&two_ticks, 500);

    update_and_capture(&one_tick, 500, 1, buttons(1), buttons(0));
    update_and_capture(&one_tick, 501, 0, buttons(0), buttons(1));
    player_simulation_scheduler_capture_with_held_b(
        &two_ticks, buttons(1), buttons(0), 1);
    assert(player_simulation_scheduler_update(&two_ticks, 502) == 2);
    player_simulation_scheduler_capture_with_held_b(
        &two_ticks, buttons(0), buttons(1), 0);

    assert(player_simulation_scheduler_b_input_for_tick(&one_tick, 0).kind ==
           PLAYER_SIM_B_EVENT_PRESS);
    player_simulation_scheduler_consume(&one_tick, 1);
    assert(player_simulation_scheduler_update(&one_tick, 502) == 1);
    player_simulation_scheduler_capture_with_held_b(
        &one_tick, buttons(0), buttons(0), 0);
    assert(player_simulation_scheduler_b_input_for_tick(&one_tick, 0).kind ==
           PLAYER_SIM_B_EVENT_RELEASE);

    assert(player_simulation_scheduler_b_input_for_tick(&two_ticks, 0).kind ==
           PLAYER_SIM_B_EVENT_PRESS);
    assert(player_simulation_scheduler_b_input_for_tick(&two_ticks, 1).kind ==
           PLAYER_SIM_B_EVENT_NONE);
    player_simulation_scheduler_consume(&two_ticks, 2);
    assert(player_simulation_scheduler_update(&two_ticks, 503) == 1);
    player_simulation_scheduler_capture_with_held_b(
        &two_ticks, buttons(0), buttons(0), 0);
    assert(player_simulation_scheduler_b_input_for_tick(&two_ticks, 0).kind ==
           PLAYER_SIM_B_EVENT_RELEASE);
}

int main(void)
{
    test_zero_tick_edges_are_ordered();
    test_same_tick_release_then_press();
    test_multiple_edges_share_one_tick_in_order();
    test_historical_ticks_keep_previous_held_state();
    test_four_tick_catch_up_and_single_consumption();
    test_overflow_is_explicit();
    test_overflow_dropped_release_resynchronizes();
    test_overflow_dropped_press_resynchronizes();
    test_repeated_overflow_recovery_and_stale_events();
    test_render_partitions_deliver_same_edges();
    return 0;
}
