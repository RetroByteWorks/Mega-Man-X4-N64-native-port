#include "player_simulation.h"

#include "stage_camera.h"
#include "stage_collision.h"

#define JUMP_FRAME_COUNT 4
#define FALL_FRAME_COUNT 4

/* D_801197A4 / D_80119764 shared cursor timing. */
static const int normal_x_dash_cursor_durations[] = {
    1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
};
static const int normal_x_dash_end_cursor_durations[] = {
    3, 2, 7, 5,
};

static void advance_normal_x_dash_cursor(
    DashAnimationState *animation_state, int *animation_step,
    int *animation_ticks)
{
    if (*animation_state == DASH_ANIMATION_START ||
        *animation_state == DASH_ANIMATION_LOOP) {
        (*animation_ticks)++;
        if (*animation_ticks < normal_x_dash_cursor_durations[
                *animation_step]) {
            return;
        }
        *animation_ticks = 0;
        (*animation_step)++;
        if (*animation_step >= 11) {
            /* D_801197A4 step 10 has relative_step -2: loop steps 8..10. */
            *animation_step = 8;
            *animation_state = DASH_ANIMATION_LOOP;
        } else if (*animation_step >= 3) {
            *animation_state = DASH_ANIMATION_LOOP;
        }
        return;
    }

    if (*animation_state == DASH_ANIMATION_END) {
        (*animation_ticks)++;
        if (*animation_ticks < normal_x_dash_end_cursor_durations[
                *animation_step]) {
            return;
        }
        *animation_ticks = 0;
        (*animation_step)++;
        /* D_801197D0 step 4 is a negative relative-step sentinel. */
        if (*animation_step >= 4) {
            *animation_state = DASH_ANIMATION_NONE;
            *animation_step = 0;
        }
    }
}

static const int jump_frame_durations[] = { 2, 4, 6, 96 };
static const int fall_frame_durations[] = { 4, 4, 4, 96 };

/*
 * Query both sides without changing the player's position.  The existing
 * horizontal resolver is intentionally used for this probe so wall solidity,
 * spike handling, and the 0x38/0x39 attribute distinction stay in one place.
 */
static player_wall_contact_t player_wall_contact(
    const player_simulation_input_t *input,
    const player_simulation_config_t *config,
    int player_x_fp, int player_y_fp)
{
    player_wall_contact_t contact = { 0, 0, 0, 0 };

    if (!input->collision_ready || !input->stage ||
        !input->collision_bounds || !config) {
        return contact;
    }

    int player_left = player_x_fp / PHYSICS_ONE;
    int player_top = player_y_fp / PHYSICS_ONE;
    uint8_t right_flags = stage_collision_sample_wall_contact(
        input->stage, player_left, player_top, config->player_width,
        config->player_height, input->collision_bounds, 1);
    uint8_t left_flags = stage_collision_sample_wall_contact(
        input->stage, player_left, player_top, config->player_width,
        config->player_height, input->collision_bounds, -1);

    contact.right = (right_flags & STAGE_COLLISION_RIGHT_WALL) != 0;
    contact.left = (left_flags & STAGE_COLLISION_LEFT_WALL) != 0;
    contact.right_climbable =
        (right_flags & STAGE_COLLISION_CLIMBABLE_WALL) != 0;
    contact.left_climbable =
        (left_flags & STAGE_COLLISION_CLIMBABLE_WALL) != 0;
    return contact;
}

static int player_wall_is_pushing(const player_wall_contact_t *contact,
                                  int move_left, int move_right,
                                  int wall_side)
{
    if (!contact) {
        return 0;
    }
    return wall_side > 0 ? (contact->right && move_right)
                         : (contact->left && move_left);
}

static int player_wall_is_climbable(const player_wall_contact_t *contact,
                                    int wall_side)
{
    return wall_side > 0 ? contact->right_climbable
                         : contact->left_climbable;
}

/* Match func_800349F4/player_enter_wall_cling: the character faces the
 * contacted wall, while the kick velocity points away from it. */
static void player_start_wall_jump(player_simulation_state_t *state,
                                   const player_simulation_input_t *input,
                                   int wall_side)
{
    *state->wall_state = WALL_STATE_JUMP_PUSH;
    *state->wall_timer = 10;
    *state->wall_side = wall_side;
    *state->vertical_velocity_fp = -1440;
    *state->grounded = 0;
    *state->air_animation = AIR_ANIMATION_NONE;
    *state->air_frame_index = 0;
    *state->air_animation_ticks = 0;
    *state->ground_dash_active = 0;
    *state->ground_dash_velocity_fp = 0;
    *state->dash_animation_state = DASH_ANIMATION_NONE;
    *state->dash_animation_step = 0;
    *state->dash_animation_ticks = 0;
    *state->dash_animation_just_started = 0;
    *state->ground_dash_direction =
        player_wall_jump_horizontal_direction(wall_side);
    *state->ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    *state->ground_dash_started_with_direction = 0;
    *state->ground_dash_velocity_fp =
        player_wall_jump_horizontal_direction(wall_side) *
        ((input->held.z) ? 1056 : 512);
    *state->facing_left = wall_side < 0;
}

/* PS1 player_enter_wall_cling zeroes x_vel and dash_momentum before entering
 * PLAYER_WALL_CLING. Do the equivalent for every N64 wall-cling entry so a
 * stale ground-dash or wall-kick value cannot be mistaken for wall-jump
 * propulsion or keep a dash animation active over the cling/slide pose. */
static void player_enter_wall_cling_state(player_simulation_state_t *state,
                                          int wall_side)
{
    *state->wall_state = WALL_STATE_CLING;
    *state->wall_side = wall_side;
    *state->wall_timer = 8;
    *state->vertical_velocity_fp = 0;
    *state->ground_dash_active = 0;
    *state->ground_dash_direction = 0;
    *state->ground_dash_started_with_direction = 0;
    *state->ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    *state->ground_dash_velocity_fp = 0;
    *state->ground_dash_ticks = 0;
    *state->dash_animation_state = DASH_ANIMATION_NONE;
    *state->dash_animation_step = 0;
    *state->dash_animation_ticks = 0;
    *state->dash_animation_just_started = 0;
    *state->air_animation = AIR_ANIMATION_NONE;
    *state->air_frame_index = 0;
    *state->air_animation_ticks = 0;
    *state->facing_left = wall_side < 0;
}

player_simulation_tick_result_t player_simulation_tick(
    player_simulation_state_t *state,
    const player_simulation_config_t *config,
    const player_simulation_input_t *input)
{
    player_simulation_tick_result_t result = { 0, 0, 0 };
    const int previous_player_x_fp = *state->player_x_fp;
    const int previous_player_y_fp = *state->player_y_fp;
    const int zero_saber_movement_locked =
        input->selected_character == CHARACTER_ZERO && input->zero_saber_active &&
        !input->zero_saber_airborne;
    const int player_world_min_x = input->camera ? input->camera->min_x : 0;
    player_wall_contact_t contact_before = player_wall_contact(
        input, config, *state->player_x_fp, *state->player_y_fp);
    int wall_vertical_integrate = 0;
    int wall_gravity_enabled = 1;
    int wall_release_finished = 0;
    int landed = 0;
    int jump_started_this_tick = 0;
    int dash_started_this_tick = 0;
    int dash_ended_this_tick = 0;
    int jump_wall_check_grace_active = 0;
    int pending_wall_jump_side = 0;
    int pending_wall_cling_side = 0;

    /* A queued D-pad request is still consumed only by its original tick.
     * This marker merely prevents that tick's stale held snapshot from
     * ending the newly active dash during same-VBlank catch-up ticks. */
    if (!*state->ground_dash_active ||
        (*state->ground_dash_dpad_activation_vblank_count != UINT32_MAX &&
         *state->ground_dash_dpad_activation_vblank_count !=
             input->vblank_count)) {
        *state->ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    }

    /* Match the PS1 ordering: a grounded A edge starts a normal jump before
     * any wall-state processing.  This also prevents a stale wall state from
     * consuming the first ground-jump press. */
    if (player_wall_ground_jump_priority(*state->grounded, input->pressed.a)) {
        jump_started_this_tick = 1;
        if ((input->selected_character == CHARACTER_NORMAL_X ||
             input->selected_character == CHARACTER_ZERO) &&
            *state->ground_dash_active) {
            /* player_dash_move calls player_enter_jump and leaves the dash
             * state. Preserve the dash-momentum mode for air steering, but do
             * not let ground-dash physics continue underneath jump. */
            if (state->air_dash_momentum_direction) {
                *state->air_dash_momentum_direction =
                    *state->ground_dash_direction;
            }
            *state->ground_dash_active = 0;
            *state->ground_dash_velocity_fp = 0;
            *state->ground_dash_ticks = 0;
            *state->dash_animation_state = DASH_ANIMATION_NONE;
            *state->dash_animation_step = 0;
            *state->dash_animation_ticks = 0;
            *state->dash_animation_just_started = 0;
        } else if (state->air_dash_momentum_direction) {
            *state->air_dash_momentum_direction = 0;
        }
        *state->wall_state = WALL_STATE_NONE;
        *state->wall_side = 0;
        *state->wall_timer = 0;
        *state->vertical_velocity_fp = config->jump_velocity_fp;
        *state->grounded = 0;
        /* PS1 player_enter_jump: unk8A.bytes.high = 0xA. */
        *state->jump_wall_check_grace_ticks = 10;
        *state->air_animation = AIR_ANIMATION_JUMP;
        *state->air_frame_index = 0;
        *state->air_animation_ticks = 0;
    } else if (*state->wall_state == WALL_STATE_NONE) {
        if ((input->pressed.z || input->dpad_dash_requested ||
                    input->zero_dpad_dash_requested) && *state->grounded &&
                   !*state->ground_dash_active && !zero_saber_movement_locked) {
            *state->ground_dash_direction = input->dpad_dash_requested
                ? input->dpad_dash_direction
                : input->zero_dpad_dash_requested
                    ? input->zero_dpad_dash_direction
                    : (input->facing_left ? -1 : 1);
            *state->ground_dash_started_with_direction = input->moving;
            *state->ground_dash_active = 1;
            *state->ground_dash_velocity_fp =
                *state->ground_dash_direction * config->ground_dash_launch_velocity_fp;
            *state->ground_dash_ticks = config->ground_dash_duration_ticks;
            *state->dash_animation_state = DASH_ANIMATION_START;
            *state->dash_animation_step = 0;
            *state->dash_animation_ticks = 0;
            *state->dash_animation_just_started = 1;
            *state->last_dash_vblank_count = input->vblank_count;
            *state->ground_dash_dpad_activation_vblank_count =
                input->dpad_dash_requested
                    ? input->vblank_count : UINT32_MAX;
            if (state->air_dash_momentum_direction) {
                *state->air_dash_momentum_direction = 0;
            }
            dash_started_this_tick = 1;
        }
    } else {
        int wall_side = *state->wall_side;
        int wall_climbable = player_wall_is_climbable(&contact_before, wall_side);
        int wall_contacted = wall_side > 0 ? contact_before.right
                                          : contact_before.left;
        if (player_wall_should_drop(*state->wall_state, *state->grounded,
                                     wall_contacted, wall_climbable)) {
            *state->wall_state = WALL_STATE_NONE;
            *state->wall_timer = 0;
            if (!*state->grounded) {
                *state->vertical_velocity_fp = 0;
                *state->air_animation = AIR_ANIMATION_FALL;
                *state->air_frame_index = 0;
                *state->air_animation_ticks = 0;
            }
        } else if (player_wall_jump_allowed(*state->wall_state,
                                             input->pressed.a,
                                             wall_climbable)) {
            /* PS1 func_800349F4: jump off the contacted side.  Z held at
             * entry selects the original dash wall-kick velocity. */
            player_start_wall_jump(state, input, wall_side);
            wall_vertical_integrate = 1;
        } else if (*state->wall_state == WALL_STATE_CLING) {
            /* player_wall_cling does not call move_with_gravity on PS1:
             * keep the eight-tick entry pose fixed instead of accumulating
             * ordinary airborne gravity while the wall contact is held. */
            wall_vertical_integrate = 1;
            wall_gravity_enabled = 0;
            (*state->wall_timer)--;
            if (player_wall_cling_should_slide(*state->wall_state,
                                                *state->wall_timer)) {
                *state->wall_state = WALL_STATE_SLIDE;
                /* The slide state applies its 1.4375 px/tick movement on its
                 * first update, matching player_enter_wall_slide followed by
                 * player_wall_slide_down. */
                *state->vertical_velocity_fp = 0;
            }
        } else if (*state->wall_state == WALL_STATE_SLIDE) {
            if (player_wall_is_pushing(&contact_before, input->move_left,
                                       input->move_right, wall_side)) {
                /* func_80034B64 is not entered while the player is pressing
                 * into the wall: the slide velocity remains 1.4375 px/tick. */
                *state->vertical_velocity_fp = 368;
                wall_vertical_integrate = 1;
                wall_gravity_enabled = 0;
            } else {
                *state->wall_state = WALL_STATE_SLIDE_RELEASE;
                *state->wall_timer = 4;
                *state->ground_dash_velocity_fp =
                    (wall_side > 0 ? -1 : 1) * 512;
                *state->vertical_velocity_fp = 0;
                /* func_80034B64 switches to animation 0x0B while the
                 * four-tick release movement is still active. */
                *state->air_animation = AIR_ANIMATION_FALL;
                *state->air_frame_index = 0;
                *state->air_animation_ticks = 0;
                wall_vertical_integrate = 1;
            }
        } else if (*state->wall_state == WALL_STATE_SLIDE_RELEASE) {
            wall_vertical_integrate = 1;
            if (*state->wall_timer > 0) {
                (*state->wall_timer)--;
            }
            if (*state->wall_timer <= 0) {
                wall_release_finished = 1;
            }
        } else if (*state->wall_state == WALL_STATE_JUMP_PUSH) {
            wall_vertical_integrate = 1;
            if (*state->wall_timer > 0) {
                (*state->wall_timer)--;
            }
            if (*state->wall_timer <= 0) {
                *state->wall_state = WALL_STATE_JUMP_RISE;
                *state->ground_dash_velocity_fp = 0;
            }
        } else if (*state->wall_state == WALL_STATE_JUMP_RISE) {
            wall_vertical_integrate = 1;
            if ((!input->held.a || input->released.a) &&
                *state->vertical_velocity_fp < 0) {
                *state->vertical_velocity_fp += config->jump_cut_strength_fp;
            }
        }
    }

    /* PS1 player_jump checks unk8A.bytes.high before player_check_wall and
     * decrements it once per jump update. This gates wall-state activation,
     * not physical horizontal collision resolution. */
    if (!jump_started_this_tick && *state->wall_state == WALL_STATE_NONE &&
        *state->air_animation == AIR_ANIMATION_JUMP &&
        *state->jump_wall_check_grace_ticks > 0) {
        jump_wall_check_grace_active = 1;
        (*state->jump_wall_check_grace_ticks)--;
    }

    if (*state->wall_state == WALL_STATE_JUMP_PUSH ||
        *state->wall_state == WALL_STATE_SLIDE_RELEASE) {
        *state->player_x_fp += *state->ground_dash_velocity_fp;
    } else if (*state->wall_state == WALL_STATE_JUMP_RISE &&
               !zero_saber_movement_locked) {
        if (input->move_left) {
            *state->player_x_fp -= config->movement_speed * PHYSICS_ONE;
        }
        if (input->move_right) {
            *state->player_x_fp += config->movement_speed * PHYSICS_ONE;
        }
    } else if (*state->wall_state == WALL_STATE_NONE &&
               *state->ground_dash_active && !zero_saber_movement_locked) {
        int hit_screen_edge = 0;
        result.dash_stepped = 1;
        *state->player_x_fp += *state->ground_dash_velocity_fp;

        if (*state->player_x_fp < player_world_min_x * PHYSICS_ONE) {
            *state->player_x_fp = player_world_min_x * PHYSICS_ONE;
            hit_screen_edge = 1;
        } else if (*state->player_x_fp >
                   config->player_world_max_x * PHYSICS_ONE) {
            *state->player_x_fp = config->player_world_max_x * PHYSICS_ONE;
            hit_screen_edge = 1;
        }

        if (*state->ground_dash_direction > 0) {
            *state->ground_dash_velocity_fp -=
                config->ground_dash_deceleration_fp;
            if (*state->ground_dash_velocity_fp <
                config->ground_dash_min_velocity_fp) {
                *state->ground_dash_velocity_fp =
                    config->ground_dash_min_velocity_fp;
            }
        } else {
            *state->ground_dash_velocity_fp +=
                config->ground_dash_deceleration_fp;
            if (*state->ground_dash_velocity_fp >
                -config->ground_dash_min_velocity_fp) {
                *state->ground_dash_velocity_fp =
                    -config->ground_dash_min_velocity_fp;
            }
        }

        (*state->ground_dash_ticks)--;
        int dash_direction_held = *state->ground_dash_direction > 0
            ? input->move_right : input->move_left;
        int opposite_direction_held = *state->ground_dash_direction > 0
            ? input->move_left : input->move_right;
        int direction_released =
            *state->ground_dash_started_with_direction && !dash_direction_held;
        int all_dash_inputs_released =
            !input->move_left && !input->move_right && !input->held.z &&
            /* The activation VBlank may have a stale held snapshot. */
            *state->ground_dash_dpad_activation_vblank_count == UINT32_MAX;
        if (hit_screen_edge || *state->ground_dash_ticks <= 0 ||
            direction_released || opposite_direction_held ||
            all_dash_inputs_released) {
            *state->ground_dash_active = 0;
            *state->ground_dash_velocity_fp = 0;
            *state->dash_animation_state = DASH_ANIMATION_END;
            *state->dash_animation_step = 0;
            *state->dash_animation_ticks = 0;
            *state->dash_animation_just_started = 1;
            *state->last_dash_vblank_count = input->vblank_count;
            *state->ground_dash_dpad_activation_vblank_count = UINT32_MAX;
            dash_ended_this_tick = 1;
        }
    } else if (*state->wall_state == WALL_STATE_NONE &&
               !zero_saber_movement_locked) {
        if (!*state->grounded && state->air_dash_momentum_direction &&
            *state->air_dash_momentum_direction != 0) {
            /* player_enter_jump zeroes x_vel, then player_air_steer restores
             * dash-momentum speed only when a direction is held. */
            if (input->move_left) {
                *state->player_x_fp -= config->ground_dash_min_velocity_fp;
                *state->facing_left = 1;
            } else if (input->move_right) {
                *state->player_x_fp += config->ground_dash_min_velocity_fp;
                *state->facing_left = 0;
            }
        } else {
            if (input->move_left) {
                *state->player_x_fp -= config->movement_speed * PHYSICS_ONE;
            }
            if (input->move_right) {
                *state->player_x_fp += config->movement_speed * PHYSICS_ONE;
            }
        }

        if (*state->player_x_fp < player_world_min_x * PHYSICS_ONE) {
            *state->player_x_fp = player_world_min_x * PHYSICS_ONE;
        }
        if (*state->player_x_fp > config->player_world_max_x * PHYSICS_ONE) {
            *state->player_x_fp = config->player_world_max_x * PHYSICS_ONE;
        }
    }

    uint8_t horizontal_collision_flags = 0;
    if (input->collision_ready && input->stage && input->collision_bounds) {
        int player_left = *state->player_x_fp / PHYSICS_ONE;
        int horizontal_delta = *state->player_x_fp / PHYSICS_ONE -
                               previous_player_x_fp / PHYSICS_ONE;
        horizontal_collision_flags = stage_collision_resolve_horizontal(
            input->stage, &player_left,
            *state->player_y_fp / PHYSICS_ONE,
            config->player_width, config->player_height,
            input->collision_bounds, horizontal_delta);
        if (horizontal_collision_flags & (STAGE_COLLISION_LEFT_WALL |
                               STAGE_COLLISION_RIGHT_WALL)) {
            /* Collision corrections are pixel-aligned in the original
             * terrain routines. Convert the resolved pixel position back to
             * the simulation's 8.8 representation; preserve the existing
             * fractional position when no wall was hit. */
            *state->player_x_fp = player_left * PHYSICS_ONE;
        }
    }

    /* The PS1's player_check_wall runs after collision has published the
     * current left/right flags. Capture a jump pressed on the same tick as a
     * swept wall impact, then apply the state change after vertical collision
     * resolution below. This preserves the existing movement step while not
     * losing the one-tick jump input. */
    if (!jump_wall_check_grace_active && !*state->grounded &&
        *state->wall_state == WALL_STATE_NONE) {
        player_wall_contact_t contact_after_horizontal = player_wall_contact(
            input, config, *state->player_x_fp, *state->player_y_fp);
        /* Keep the authoritative swept impact when the corrected position is
         * exactly on the resolver's exclusive edge.  This is the same
         * collision snapshot the PS1 passes to player_check_wall. */
        if (horizontal_collision_flags & STAGE_COLLISION_RIGHT_WALL) {
            if (!contact_after_horizontal.right) {
                contact_after_horizontal.right = 1;
                contact_after_horizontal.right_climbable =
                    (horizontal_collision_flags &
                     STAGE_COLLISION_CLIMBABLE_WALL) != 0;
            }
        }
        if (horizontal_collision_flags & STAGE_COLLISION_LEFT_WALL) {
            if (!contact_after_horizontal.left) {
                contact_after_horizontal.left = 1;
                contact_after_horizontal.left_climbable =
                    (horizontal_collision_flags &
                     STAGE_COLLISION_CLIMBABLE_WALL) != 0;
            }
        }
        int candidate_side = contact_after_horizontal.right ? 1
            : contact_after_horizontal.left ? -1 : 0;
        if (candidate_side != 0 &&
            player_wall_is_climbable(&contact_after_horizontal,
                                     candidate_side)) {
            if (player_wall_jump_contact_allowed(
                    input->pressed.a,
                    player_wall_is_climbable(&contact_after_horizontal,
                                             candidate_side),
                    jump_started_this_tick)) {
                pending_wall_jump_side = candidate_side;
            } else if (player_wall_cling_allowed(
                           WALL_STATE_NONE, input->pressed.a,
                           player_wall_is_pushing(
                           &contact_after_horizontal, input->move_left,
                           input->move_right, candidate_side),
                           player_wall_is_climbable(&contact_after_horizontal,
                                                    candidate_side))) {
                pending_wall_cling_side = candidate_side;
            }
        }
    }

    if (*state->wall_state == WALL_STATE_JUMP_PUSH) {
        player_wall_contact_t contact_after_horizontal = player_wall_contact(
            input, config, *state->player_x_fp, *state->player_y_fp);
        int opposite_wall_hit = *state->wall_side > 0
            ? contact_after_horizontal.left
            : contact_after_horizontal.right;
        if (opposite_wall_hit) {
            *state->wall_state = WALL_STATE_NONE;
            *state->wall_timer = 0;
            *state->vertical_velocity_fp = 0;
            *state->air_animation = AIR_ANIMATION_FALL;
            *state->air_frame_index = 0;
            *state->air_animation_ticks = 0;
            wall_vertical_integrate = 0;
        }
    }

    if (!*state->grounded) {
        *state->player_y_fp += *state->vertical_velocity_fp;
        if (wall_vertical_integrate) {
            if (wall_gravity_enabled) {
                *state->vertical_velocity_fp += config->gravity_fp;
            }
        } else {
            if ((!input->held.a || input->released.a) &&
                *state->vertical_velocity_fp < 0) {
                if (input->selected_character == CHARACTER_ZERO &&
                    input->zero_saber_airborne) {
                    /* player_zero_jump_slash/player_zero_fall_slash clear
                     * y velocity when the jump button is released; the
                     * ordinary controller's partial jump-cut is separate. */
                    *state->vertical_velocity_fp = 0;
                } else {
                    *state->vertical_velocity_fp += config->jump_cut_strength_fp;
                }
            }
            *state->vertical_velocity_fp += config->gravity_fp;
        }
        if (*state->vertical_velocity_fp > config->max_fall_velocity_fp) {
            *state->vertical_velocity_fp = config->max_fall_velocity_fp;
        }

        if (input->collision_ready && input->stage && input->collision_bounds &&
            *state->vertical_velocity_fp < 0) {
            /* Ceiling collision is kept separate from downward ground
             * resolution so the existing jump/gravity timing is unchanged. */
            int player_top = *state->player_y_fp / PHYSICS_ONE;
            int player_left = *state->player_x_fp / PHYSICS_ONE;
            int vertical_delta = player_top -
                                 previous_player_y_fp / PHYSICS_ONE;
            if (stage_collision_resolve_ceiling(
                    input->stage, &player_top, player_left,
                    config->player_width,
                    config->player_height, input->collision_bounds,
                    vertical_delta) & STAGE_COLLISION_CEILING) {
                *state->player_y_fp = player_top * PHYSICS_ONE;
                *state->vertical_velocity_fp = 0;
                if (*state->wall_state == WALL_STATE_JUMP_PUSH ||
                    *state->wall_state == WALL_STATE_JUMP_RISE) {
                    *state->wall_state = WALL_STATE_NONE;
                    *state->wall_timer = 0;
                    *state->air_animation = AIR_ANIMATION_FALL;
                    *state->air_frame_index = 0;
                    *state->air_animation_ticks = 0;
                }
            }
        }

        if (input->collision_ready && input->stage && input->collision_bounds &&
            *state->vertical_velocity_fp >= 0) {
            int surface_y;
            uint8_t surface_attribute;
            if (stage_collision_find_ground(
                    input->stage,
                    *state->player_x_fp / PHYSICS_ONE,
                    previous_player_y_fp / PHYSICS_ONE,
                    *state->player_y_fp / PHYSICS_ONE,
                    config->player_width, config->player_height,
                    input->collision_bounds, true, &surface_y,
                    &surface_attribute)) {
                *state->player_y_fp =
                    (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                     config->player_height) * PHYSICS_ONE;
                *state->vertical_velocity_fp = 0;
                *state->grounded = 1;
                *state->jump_wall_check_grace_ticks = 0;
                *state->wall_state = WALL_STATE_NONE;
                *state->wall_timer = 0;
                landed = 1;
                *state->air_animation = AIR_ANIMATION_NONE;
                (void)surface_attribute;
            }
        }

        if (!landed && !input->collision_ready &&
            *state->player_y_fp >= config->ground_y_fp) {
            *state->player_y_fp = config->ground_y_fp;
            *state->vertical_velocity_fp = 0;
            *state->grounded = 1;
            *state->jump_wall_check_grace_ticks = 0;
            *state->wall_state = WALL_STATE_NONE;
            *state->wall_timer = 0;
            *state->air_animation = AIR_ANIMATION_NONE;
        }
        if (!*state->grounded && !landed &&
            *state->air_animation == AIR_ANIMATION_JUMP &&
            *state->vertical_velocity_fp >= 0) {
            *state->air_animation = AIR_ANIMATION_FALL;
            *state->air_frame_index = 0;
            *state->air_animation_ticks = 0;
        }
    }

    if (!*state->grounded && *state->wall_state == WALL_STATE_NONE) {
        if (pending_wall_jump_side != 0) {
            player_start_wall_jump(state, input, pending_wall_jump_side);
        } else if (pending_wall_cling_side != 0) {
            player_enter_wall_cling_state(state, pending_wall_cling_side);
        }
    }

    if (*state->wall_state == WALL_STATE_JUMP_RISE &&
        *state->vertical_velocity_fp >= 0) {
        *state->wall_state = WALL_STATE_NONE;
        *state->wall_timer = 0;
        *state->air_animation = AIR_ANIMATION_FALL;
        *state->air_frame_index = 0;
        *state->air_animation_ticks = 0;
    }

    if (wall_release_finished) {
        *state->wall_state = WALL_STATE_NONE;
        *state->wall_timer = 0;
        *state->ground_dash_velocity_fp = 0;
    }

    /* A rise that reaches another climbable wall re-enters the original
     * contact state, enabling repeated wall jumps without a special-case
     * gameplay path. */
    if (!jump_wall_check_grace_active && !jump_started_this_tick &&
        !*state->grounded &&
        (*state->wall_state == WALL_STATE_NONE ||
         *state->wall_state == WALL_STATE_JUMP_RISE)) {
        player_wall_contact_t contact_after = player_wall_contact(
            input, config, *state->player_x_fp, *state->player_y_fp);
        int candidate_side = contact_after.right_climbable ? 1
            : contact_after.left_climbable ? -1 : 0;
        if (candidate_side != 0 &&
            player_wall_is_pushing(&contact_after, input->move_left,
                                   input->move_right, candidate_side)) {
            player_enter_wall_cling_state(state, candidate_side);
        }
    }

    if (input->collision_ready && input->stage && input->collision_bounds &&
        *state->grounded) {
        int surface_y;
        uint8_t surface_attribute;
        if (stage_collision_find_ground(
                input->stage,
                *state->player_x_fp / PHYSICS_ONE,
                *state->player_y_fp / PHYSICS_ONE,
                *state->player_y_fp / PHYSICS_ONE,
                config->player_width, config->player_height,
                input->collision_bounds, false, &surface_y,
                &surface_attribute)) {
            *state->player_y_fp =
                (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                 config->player_height) * PHYSICS_ONE;
            (void)surface_attribute;
        } else {
            *state->grounded = 0;
            *state->vertical_velocity_fp = 0;
            if (*state->air_animation == AIR_ANIMATION_NONE) {
                *state->air_animation = AIR_ANIMATION_FALL;
                *state->air_frame_index = 0;
                *state->air_animation_ticks = 0;
            }
        }
    }

    /* Match the PS1 order: camera progression follows horizontal movement,
     * vertical integration and all vertical collision resolution. */
    if (input->camera) {
        int player_world_x = *state->player_x_fp / PHYSICS_ONE;
        stage_camera_update(input->camera,
                            player_world_x + config->player_width / 2,
                            *state->player_y_fp / PHYSICS_ONE);
    }

    if (state->air_dash_momentum_direction &&
        (*state->grounded || *state->air_animation == AIR_ANIMATION_FALL)) {
        *state->air_dash_momentum_direction = 0;
    }

    if (input->selected_character == CHARACTER_NORMAL_X &&
        !dash_started_this_tick && !dash_ended_this_tick) {
        advance_normal_x_dash_cursor(
            state->dash_animation_state, state->dash_animation_step,
            state->dash_animation_ticks);
    }

    if (!*state->grounded && *state->air_animation != AIR_ANIMATION_NONE) {
        const int *durations = *state->air_animation == AIR_ANIMATION_JUMP
            ? jump_frame_durations : fall_frame_durations;
        int frame_count = *state->air_animation == AIR_ANIMATION_JUMP
            ? JUMP_FRAME_COUNT : FALL_FRAME_COUNT;
        if (*state->air_frame_index < frame_count - 1) {
            (*state->air_animation_ticks)++;
            if (*state->air_animation_ticks >=
                durations[*state->air_frame_index]) {
                *state->air_animation_ticks = 0;
                (*state->air_frame_index)++;
            }
        }
    }

    result.horizontal_position_changed =
        *state->player_x_fp / PHYSICS_ONE !=
        previous_player_x_fp / PHYSICS_ONE;
    result.landed = landed;
    return result;
}

player_simulation_tick_result_t player_damage_simulation_tick(
    player_simulation_state_t *state,
    const player_simulation_config_t *config,
    const player_simulation_input_t *input,
    int *horizontal_velocity_fp,
    int horizontal_deceleration_fp,
    int *damage_vertical_velocity_fp,
    int damage_gravity_fp)
{
    player_simulation_tick_result_t result = { 0, 0, 0 };
    int previous_player_x_fp;
    int previous_player_y_fp;

    if (!state || !config || !input || !horizontal_velocity_fp ||
        !damage_vertical_velocity_fp) {
        return result;
    }
    previous_player_x_fp = *state->player_x_fp;
    previous_player_y_fp = *state->player_y_fp;

    *state->ground_dash_active = 0;
    *state->ground_dash_velocity_fp = 0;
    *state->ground_dash_ticks = 0;
    *state->dash_animation_state = DASH_ANIMATION_NONE;
    *state->dash_animation_step = 0;
    *state->dash_animation_ticks = 0;
    *state->dash_animation_just_started = 0;
    *state->wall_state = WALL_STATE_NONE;
    *state->wall_side = 0;
    *state->wall_timer = 0;

    *state->player_x_fp += *horizontal_velocity_fp;
    if (*horizontal_velocity_fp > 0) {
        *horizontal_velocity_fp -= horizontal_deceleration_fp;
        if (*horizontal_velocity_fp < 0) {
            *horizontal_velocity_fp = 0;
        }
    } else if (*horizontal_velocity_fp < 0) {
        *horizontal_velocity_fp += horizontal_deceleration_fp;
        if (*horizontal_velocity_fp > 0) {
            *horizontal_velocity_fp = 0;
        }
    }

    int player_world_min_x = input->camera ? input->camera->min_x : 0;
    if (*state->player_x_fp < player_world_min_x * PHYSICS_ONE) {
        *state->player_x_fp = player_world_min_x * PHYSICS_ONE;
        *horizontal_velocity_fp = 0;
    } else if (*state->player_x_fp > config->player_world_max_x * PHYSICS_ONE) {
        *state->player_x_fp = config->player_world_max_x * PHYSICS_ONE;
        *horizontal_velocity_fp = 0;
    }

    if (input->collision_ready && input->stage && input->collision_bounds) {
        int player_left = *state->player_x_fp / PHYSICS_ONE;
        int horizontal_delta = *state->player_x_fp / PHYSICS_ONE -
                               previous_player_x_fp / PHYSICS_ONE;
        uint8_t flags = stage_collision_resolve_horizontal(
            input->stage, &player_left, *state->player_y_fp / PHYSICS_ONE,
            config->player_width, config->player_height,
            input->collision_bounds, horizontal_delta);
        if (flags & (STAGE_COLLISION_LEFT_WALL | STAGE_COLLISION_RIGHT_WALL)) {
            *state->player_x_fp = player_left * PHYSICS_ONE;
            *horizontal_velocity_fp = 0;
        }
    }

    if (!*state->grounded) {
        *state->player_y_fp += *damage_vertical_velocity_fp;
        *damage_vertical_velocity_fp += damage_gravity_fp;
        if (*damage_vertical_velocity_fp > config->max_fall_velocity_fp) {
            *damage_vertical_velocity_fp = config->max_fall_velocity_fp;
        }

        if (input->collision_ready && input->stage && input->collision_bounds &&
            *damage_vertical_velocity_fp < 0) {
            int player_top = *state->player_y_fp / PHYSICS_ONE;
            int player_left = *state->player_x_fp / PHYSICS_ONE;
            if (stage_collision_resolve_ceiling(
                    input->stage, &player_top, player_left,
                    config->player_width, config->player_height,
                    input->collision_bounds, player_top -
                        previous_player_y_fp / PHYSICS_ONE) &
                STAGE_COLLISION_CEILING) {
                *state->player_y_fp = player_top * PHYSICS_ONE;
                *damage_vertical_velocity_fp = 0;
            }
        }

        if (input->collision_ready && input->stage && input->collision_bounds &&
            *damage_vertical_velocity_fp >= 0) {
            int surface_y;
            uint8_t surface_attribute;
            if (stage_collision_find_ground(
                    input->stage, *state->player_x_fp / PHYSICS_ONE,
                    previous_player_y_fp / PHYSICS_ONE,
                    *state->player_y_fp / PHYSICS_ONE,
                    config->player_width, config->player_height,
                    input->collision_bounds, true, &surface_y,
                    &surface_attribute)) {
                *state->player_y_fp =
                    (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                     config->player_height) * PHYSICS_ONE;
                *damage_vertical_velocity_fp = 0;
                *state->grounded = 1;
                result.landed = 1;
                (void)surface_attribute;
            }
        }
        if (!result.landed && !input->collision_ready &&
            *state->player_y_fp >= config->ground_y_fp) {
            *state->player_y_fp = config->ground_y_fp;
            *damage_vertical_velocity_fp = 0;
            *state->grounded = 1;
            result.landed = 1;
        }
    } else if (input->collision_ready && input->stage && input->collision_bounds) {
        int surface_y;
        uint8_t surface_attribute;
        if (stage_collision_find_ground(
                input->stage, *state->player_x_fp / PHYSICS_ONE,
                *state->player_y_fp / PHYSICS_ONE,
                *state->player_y_fp / PHYSICS_ONE,
                config->player_width, config->player_height,
                input->collision_bounds, false, &surface_y,
                &surface_attribute)) {
            *state->player_y_fp =
                (surface_y + STAGE_COLLISION_VISUAL_FOOT_OFFSET -
                 config->player_height) * PHYSICS_ONE;
            (void)surface_attribute;
        }
    }

    if (input->camera) {
        stage_camera_update(
            input->camera, *state->player_x_fp / PHYSICS_ONE +
                config->player_width / 2,
            *state->player_y_fp / PHYSICS_ONE);
    }
    result.horizontal_position_changed =
        *state->player_x_fp / PHYSICS_ONE != previous_player_x_fp / PHYSICS_ONE;
    return result;
}

