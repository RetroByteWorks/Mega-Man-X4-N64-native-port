#include "player_wall_logic.h"

int player_wall_ground_jump_priority(int grounded, int pressed_jump)
{
    /* player_jump is selected before player_check_wall on the PS1. */
    return grounded && pressed_jump;
}

int player_wall_jump_horizontal_direction(int wall_side)
{
    return wall_side > 0 ? -1 : 1;
}

int player_wall_jump_allowed(WallMovementState state, int pressed_jump,
                             int climbable)
{
    if (!pressed_jump || !climbable) {
        return 0;
    }
    return state == WALL_STATE_CLING || state == WALL_STATE_SLIDE ||
           state == WALL_STATE_JUMP_RISE;
}

int player_wall_jump_contact_allowed(int pressed_jump, int climbable,
                                     int jump_started_this_tick)
{
    /* A jump edge consumed by the grounded jump cannot also be a wall-jump
     * edge when the swept horizontal step reaches a wall in that tick. */
    return pressed_jump && climbable && !jump_started_this_tick;
}

int player_wall_cling_allowed(WallMovementState state, int pressed_jump,
                              int pushing, int climbable)
{
    return state == WALL_STATE_NONE && !pressed_jump && pushing && climbable;
}

int player_wall_should_drop(WallMovementState state, int grounded,
                            int contacted, int climbable)
{
    return grounded ||
           ((state == WALL_STATE_CLING || state == WALL_STATE_SLIDE) &&
            (!contacted || !climbable));
}

int player_wall_cling_should_slide(WallMovementState state, int timer)
{
    return state == WALL_STATE_CLING && timer <= 1;
}
