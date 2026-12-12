#ifndef MMX4_PLAYER_WALL_LOGIC_H
#define MMX4_PLAYER_WALL_LOGIC_H

typedef enum {
    WALL_STATE_NONE,
    WALL_STATE_CLING,
    WALL_STATE_JUMP_PUSH,
    WALL_STATE_JUMP_RISE,
    WALL_STATE_SLIDE,
    WALL_STATE_SLIDE_RELEASE,
} WallMovementState;

/* These predicates mirror the PS1 player_check_wall ordering. */
int player_wall_ground_jump_priority(int grounded, int pressed_jump);
int player_wall_jump_horizontal_direction(int wall_side);
int player_wall_jump_allowed(WallMovementState state, int pressed_jump,
                             int climbable);
int player_wall_jump_contact_allowed(int pressed_jump, int climbable,
                                     int jump_started_this_tick);
int player_wall_cling_allowed(WallMovementState state, int pressed_jump,
                              int pushing, int climbable);
int player_wall_should_drop(WallMovementState state, int grounded,
                            int contacted, int climbable);
int player_wall_cling_should_slide(WallMovementState state, int timer);

#endif
