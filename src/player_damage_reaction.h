#ifndef MMX4_PLAYER_DAMAGE_REACTION_H
#define MMX4_PLAYER_DAMAGE_REACTION_H
#include <stdbool.h>
#include <stdint.h>

#define PLAYER_DAMAGE_REACTION_RECOVERY_TICKS 15u
#define PLAYER_DAMAGE_REACTION_HURT_TYPE_COUNT 4u
#define PLAYER_DAMAGE_REACTION_MAX_STEPS 20u
typedef struct {
    bool active;
    uint8_t character_id, hurt_type, animation_step, animation_ticks;
    uint16_t elapsed_ticks;
    bool hit_facing, airborne, flash_visible;
    int x_velocity_fp, x_acceleration_fp, y_velocity_fp, gravity_fp;
} player_damage_reaction_state_t;
void player_damage_reaction_init(player_damage_reaction_state_t *state);
void player_damage_reaction_begin(player_damage_reaction_state_t *state,
                                  uint8_t character_id, uint8_t hurt_type,
                                  bool hit_facing, bool airborne);
void player_damage_reaction_animation_tick(player_damage_reaction_state_t *state);
void player_damage_reaction_complete(player_damage_reaction_state_t *state);
uint8_t player_damage_reaction_frame_id(const player_damage_reaction_state_t *state);
uint8_t player_damage_reaction_step_count(uint8_t character_id, uint8_t hurt_type);
uint8_t player_damage_reaction_frame_id_at(uint8_t character_id, uint8_t hurt_type, uint8_t step);
uint8_t player_damage_reaction_duration_at(uint8_t character_id, uint8_t hurt_type, uint8_t step);
int8_t player_damage_reaction_relative_step_at(uint8_t character_id, uint8_t hurt_type, uint8_t step);
bool player_damage_reaction_is_flashing(const player_damage_reaction_state_t *state);
#endif
