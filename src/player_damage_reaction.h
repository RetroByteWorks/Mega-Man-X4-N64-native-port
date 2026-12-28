#ifndef MMX4_PLAYER_DAMAGE_REACTION_H
#define MMX4_PLAYER_DAMAGE_REACTION_H
#include <stdbool.h>
#include <stdint.h>

#define PLAYER_DAMAGE_REACTION_RECOVERY_TICKS 15u
#define PLAYER_DAMAGE_REACTION_HURT_TYPE_COUNT 4u
#define PLAYER_DAMAGE_REACTION_MAX_STEPS 20u
#define PLAYER_DAMAGE_REACTION_NORMAL_X_ARMOR_PART_BIT 0x02u

typedef enum {
    PLAYER_DAMAGE_REACTION_PHASE_NONE = 0,
    PLAYER_DAMAGE_REACTION_PHASE_ACTIVE,
    PLAYER_DAMAGE_REACTION_PHASE_RECOVERED,
    PLAYER_DAMAGE_REACTION_PHASE_COMPLETED,
} player_damage_reaction_phase_t;

typedef enum {
    PLAYER_DAMAGE_REACTION_EXIT_NONE = 0,
    PLAYER_DAMAGE_REACTION_EXIT_IDLE,
    PLAYER_DAMAGE_REACTION_EXIT_FALL,
    PLAYER_DAMAGE_REACTION_EXIT_DEATH,
} player_damage_reaction_exit_t;

typedef struct {
    bool active;
    uint8_t character_id, hurt_type, animation_id;
    uint8_t animation_step, animation_ticks;
    uint16_t elapsed_ticks;
    uint8_t stun_timer;
    uint8_t immunity_timer;
    uint8_t flash_delay;
    uint8_t phase;
    uint8_t exit_state;
    bool hit_facing, airborne, flash_visible, flash_palette_active;
    int x_velocity_fp, x_acceleration_fp, y_velocity_fp, gravity_fp;
} player_damage_reaction_state_t;
void player_damage_reaction_init(player_damage_reaction_state_t *state);
void player_damage_reaction_begin(player_damage_reaction_state_t *state,
                                  uint8_t character_id, uint8_t hurt_type,
                                  bool hit_facing, bool airborne);
/* Mirror the PS1 shot-type classification for Normal X.  source_type 0 is
 * the generic damage path; types 1..4 are already classified reactions. */
uint8_t player_damage_reaction_classify_normal_x(uint8_t source_type,
                                                 uint8_t damage,
                                                 uint8_t armor_parts,
                                                 bool armor_reaction_eligible);
/* Advance the Normal X reaction in PS1 order: animation, source immunity
 * timer, then the caller's terrain-aware movement. */
void player_damage_reaction_normal_x_pre_tick(
    player_damage_reaction_state_t *state);
/* The Train Soldier contact path enters the reaction after the normal
 * simulation pre-tick.  Consume the PS1 animation tick at that entry point
 * without advancing movement, immunity, or recovery state. */
void player_damage_reaction_normal_x_entry_tick(
    player_damage_reaction_state_t *state);
bool player_damage_reaction_normal_x_recovery_ready(
    const player_damage_reaction_state_t *state);
bool player_damage_reaction_normal_x_recover(
    player_damage_reaction_state_t *state, bool grounded);
void player_damage_reaction_normal_x_flash_tick(
    player_damage_reaction_state_t *state);
void player_damage_reaction_animation_tick(player_damage_reaction_state_t *state);
void player_damage_reaction_complete(player_damage_reaction_state_t *state);
uint8_t player_damage_reaction_frame_id(const player_damage_reaction_state_t *state);
uint8_t player_damage_reaction_step_count(uint8_t character_id, uint8_t hurt_type);
uint8_t player_damage_reaction_frame_id_at(uint8_t character_id, uint8_t hurt_type, uint8_t step);
uint8_t player_damage_reaction_duration_at(uint8_t character_id, uint8_t hurt_type, uint8_t step);
int8_t player_damage_reaction_relative_step_at(uint8_t character_id, uint8_t hurt_type, uint8_t step);
bool player_damage_reaction_is_flashing(const player_damage_reaction_state_t *state);
uint8_t player_damage_reaction_animation_id(uint8_t character_id,
                                            uint8_t hurt_type);
bool player_damage_reaction_origin_at(uint8_t character_id, uint8_t hurt_type,
                                      uint8_t step, int *origin_x,
                                      int *origin_y);
int player_damage_reaction_mirrored_origin_x(int sprite_width, int origin_x,
                                             bool flip_x);
#endif
