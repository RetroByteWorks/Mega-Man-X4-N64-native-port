#include <assert.h>
#include <stdio.h>
#include <stdint.h>

#include "title_animation_debugger.h"

static void visit_sprite(title_animation_debugger_t *debugger,
                         int16_t x, int16_t y, uint16_t palette,
                         uint16_t ordinal)
{
    title_debug_draw_t draw = { 0 };
    draw.key = 0x1001;
    draw.ordinal = ordinal;
    draw.kind = TITLE_DEBUG_KIND_SPRITE;
    draw.visible = 1;
    draw.x = x;
    draw.y = y;
    draw.palette = palette;
    title_debugger_visit(debugger, &draw);
    assert(draw.visible);
}

int main(void)
{
    title_animation_debugger_t debugger;
    title_debug_draw_t draw = { 0 };

    title_debugger_init(&debugger, 960, 0x5BA3DAE7u);
    assert(!title_debugger_is_active(&debugger));

    /* L/R may already be held; Z is pressed later and still activates. */
    title_animation_debugger_t staggered;
    title_debugger_init(&staggered, 960, 0x5BA3DAE7u);
    title_debugger_controller(&staggered, 0,
                              TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R,
                              4, 1, 1);
    assert(!title_debugger_is_active(&staggered));
    title_debugger_controller(&staggered, TITLE_DEBUG_BUTTON_Z,
                              TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R |
                              TITLE_DEBUG_BUTTON_Z, 4, 1, 2);
    assert(title_debugger_is_active(&staggered));

    /* Exact captured sequence: Z is pressed with L/R held, then all remain held. */
    title_animation_debugger_t captured;
    title_debugger_init(&captured, 960, 0x5BA3DAE7u);
    title_debugger_controller(&captured, TITLE_DEBUG_BUTTON_Z,
                              TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R,
                              263, 1, 263);
    assert(title_debugger_is_active(&captured));
    title_debugger_controller(&captured, 0,
                              TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R |
                              TITLE_DEBUG_BUTTON_Z, 264, 1, 264);
    assert(title_debugger_is_active(&captured));
    title_debugger_controller(&captured, 0, 0, 265, 1, 265);
    assert(title_debugger_is_active(&captured));
    title_debugger_controller(&captured, TITLE_DEBUG_BUTTON_Z,
                              TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R,
                              266, 1, 266);
    assert(!title_debugger_is_active(&captured));

    /* Z can be held first; adding L/R completes the current chord. */
    title_animation_debugger_t held_first;
    title_debugger_init(&held_first, 960, 0x5BA3DAE7u);
    title_debugger_controller(&held_first, TITLE_DEBUG_BUTTON_Z,
                              TITLE_DEBUG_BUTTON_Z, 4, 1, 1);
    title_debugger_controller(&held_first, TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R,
                              TITLE_DEBUG_BUTTON_L | TITLE_DEBUG_BUTTON_R |
                              TITLE_DEBUG_BUTTON_Z, 4, 1, 2);
    assert(title_debugger_is_active(&held_first));

    /* Normal title rendering visits the debugger before activation. */
    visit_sprite(&debugger, 120, 80, 0x1234, 0);

    /* L+R+Z enters paused at the production frame. */
    title_debugger_controller(&debugger, (1u << 2),
                              (1u << 2) | (1u << 10) | (1u << 11),
                              12, 2, 100);
    assert(title_debugger_is_active(&debugger));
    assert(title_debugger_is_paused(&debugger));
    assert(title_debugger_frame_for_draw(&debugger, 12) == 12);

    /* Frame page: D-right, C-left, and clamping. */
    title_debugger_controller(&debugger, (1u << 7), (1u << 7), 12, 2, 101);
    assert(title_debugger_frame_for_draw(&debugger, 12) == 13);
    title_debugger_controller(&debugger, (1u << 14), (1u << 14), 12, 2, 102);
    assert(title_debugger_frame_for_draw(&debugger, 12) == 3);

    /* Z selects the object page; select and hide the first object. */
    title_debugger_controller(&debugger, (1u << 2), (1u << 2), 12, 2, 103);
    visit_sprite(&debugger, 120, 80, 0x1234, 0);
    title_debugger_controller(&debugger, (1u << 0), (1u << 0), 12, 2, 104);
    draw.key = 0x1001;
    draw.ordinal = 0;
    draw.kind = TITLE_DEBUG_KIND_SPRITE;
    draw.visible = 1;
    draw.x = 120;
    draw.y = 80;
    draw.palette = 0x1234;
    title_debugger_visit(&debugger, &draw);
    assert(!draw.visible);

    /* Geometry page translates the selected sprite without changing source data. */
    title_debugger_controller(&debugger, (1u << 2), (1u << 2), 12, 2, 105);
    title_debugger_controller(&debugger, (1u << 7), (1u << 7), 12, 2, 106);
    draw.visible = 1;
    draw.x = 120;
    draw.y = 80;
    draw.palette = 0x1234;
    title_debugger_visit(&debugger, &draw);
    assert(draw.x == 121);

    /* Reset selected removes the temporary override. */
    title_debugger_controller(&debugger, (1u << 1), (1u << 1), 12, 2, 107);
    draw.visible = 1;
    draw.x = 120;
    draw.y = 80;
    draw.palette = 0x1234;
    title_debugger_visit(&debugger, &draw);
    assert(draw.visible && draw.x == 120);

    /* Start resumes; the next VBlank advances exactly one selected frame. */
    title_debugger_controller(&debugger, (1u << 3), (1u << 3), 12, 2, 108);
    assert(!title_debugger_is_paused(&debugger));
    assert(title_debugger_next_frame(&debugger, 3) == 4);
    printf("CONFORMANCE frame=4 visible=1 x=120 paused=0 state_bytes=%zu draw_bytes=%zu\n",
           sizeof(debugger), sizeof(draw));
    return 0;
}
