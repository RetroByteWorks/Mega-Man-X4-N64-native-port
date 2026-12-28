#include "player_damage_reaction.h"
typedef struct { uint8_t duration, frame_id; int8_t relative_step; } frame_t;
static const frame_t x1[]={{3,106,1},{1,109,1},{2,107,1},{2,108,1},{1,109,1},{3,106,-4}};
static const frame_t x2[]={{4,106,1},{2,110,1},{2,112,1},{2,113,1},{2,110,1},{2,112,1},{2,113,1},{2,114,1},{4,111,1},{2,110,1},{2,112,1},{2,113,1},{2,114,1},{4,111,1},{2,110,1},{96,106,0}};
static const frame_t x3[]={{3,233,1},{2,234,1},{2,236,1},{2,235,1},{2,234,-2}};
static const frame_t x4[]={{96,106,0}};
static const frame_t z1[]={{2,135,1},{2,138,1},{2,136,1},{2,137,-3}};
static const frame_t z2[]={{2,135,1},{2,139,1},{2,142,1},{2,143,1},{2,140,1},{2,144,1},{2,142,1},{2,145,1},{2,141,1},{2,139,1},{2,142,1},{2,143,1},{2,140,1},{2,144,1},{2,142,1},{2,145,1},{2,141,1},{2,139,1},{2,142,1},{96,135,0}};
static const frame_t z3[]={{21,0,1},{12,146,1},{42,147,1},{12,148,1},{54,0,1},{12,146,1},{42,147,1},{12,148,1},{24,0,1},{3,1,1},{3,2,1},{3,1,-11}};
static const frame_t z4[]={{96,135,0}};
static const frame_t *get(uint8_t c,uint8_t t,uint8_t *n){const frame_t *f=0;uint8_t l=0;if(c==0){if(t==1){f=x1;l=6;}else if(t==2){f=x2;l=16;}else if(t==3){f=x3;l=5;}else if(t==4){f=x4;l=1;}}else if(c==2){if(t==1){f=z1;l=4;}else if(t==2){f=z2;l=20;}else if(t==3){f=z3;l=12;}else if(t==4){f=z4;l=1;}}if(n)*n=l;return f;}
void player_damage_reaction_init(player_damage_reaction_state_t *s){if(s)*s=(player_damage_reaction_state_t){0};}
void player_damage_reaction_begin(player_damage_reaction_state_t *s,uint8_t c,uint8_t t,bool hf,bool air){if(!s||!get(c,t,0))return;*s=(player_damage_reaction_state_t){.active=true,.character_id=c,.hurt_type=t,.hit_facing=hf,.airborne=air,.flash_visible=true,.x_velocity_fp=hf?-640:640,.x_acceleration_fp=48,.y_velocity_fp=t==2?-704:0,.gravity_fp=t==2?66:0};}
void player_damage_reaction_animation_tick(player_damage_reaction_state_t *s){uint8_t n;const frame_t *f;if(!s||!s->active)return;f=get(s->character_id,s->hurt_type,&n);if(!f||s->animation_step>=n)return;s->animation_ticks++;if(s->animation_ticks>=f[s->animation_step].duration){int next=s->animation_step+f[s->animation_step].relative_step;s->animation_ticks=0;if(next<0||next>=n)next=n-1;s->animation_step=(uint8_t)next;}s->elapsed_ticks++;if(!(s->elapsed_ticks&1))s->flash_visible=!s->flash_visible;}
void player_damage_reaction_complete(player_damage_reaction_state_t *s){if(s){s->active=false;s->airborne=false;s->flash_visible=true;}}
uint8_t player_damage_reaction_frame_id(const player_damage_reaction_state_t *s){return s?player_damage_reaction_frame_id_at(s->character_id,s->hurt_type,s->animation_step):0;}
uint8_t player_damage_reaction_step_count(uint8_t c,uint8_t t){uint8_t n;get(c,t,&n);return n;}
uint8_t player_damage_reaction_frame_id_at(uint8_t c,uint8_t t,uint8_t step){uint8_t n;const frame_t *f=get(c,t,&n);return f&&step<n?f[step].frame_id:0;}
uint8_t player_damage_reaction_duration_at(uint8_t c,uint8_t t,uint8_t step){uint8_t n;const frame_t *f=get(c,t,&n);return f&&step<n?f[step].duration:0;}
int8_t player_damage_reaction_relative_step_at(uint8_t c,uint8_t t,uint8_t step){uint8_t n;const frame_t *f=get(c,t,&n);return f&&step<n?f[step].relative_step:0;}
bool player_damage_reaction_is_flashing(const player_damage_reaction_state_t *s){return s&&s->active&&!s->flash_visible;}
