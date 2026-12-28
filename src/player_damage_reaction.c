#include "player_damage_reaction.h"
typedef struct { uint8_t duration, frame_id; int8_t relative_step; } frame_t;
typedef struct {
    const frame_t *frames;
    uint8_t count;
    uint8_t animation_id;
} reaction_profile_t;

static const frame_t x1[]={{3,106,1},{1,109,1},{2,107,1},{2,108,1},{1,109,1},{3,106,-4}};
static const frame_t x2[]={{4,106,1},{2,110,1},{2,112,1},{2,113,1},{2,110,1},{2,112,1},{2,113,1},{2,114,1},{4,111,1},{2,110,1},{2,112,1},{2,113,1},{2,114,1},{4,111,1},{2,110,1},{96,106,0}};
static const frame_t x3[]={{3,233,1},{2,234,1},{2,236,1},{2,235,1},{2,234,-2}};
static const frame_t x4[]={{96,106,0}};
static const frame_t z1[]={{2,135,1},{2,138,1},{2,136,1},{2,137,-3}};
static const frame_t z2[]={{2,135,1},{2,139,1},{2,142,1},{2,143,1},{2,140,1},{2,144,1},{2,142,1},{2,145,1},{2,141,1},{2,139,1},{2,142,1},{2,143,1},{2,140,1},{2,144,1},{2,142,1},{2,145,1},{2,141,1},{2,139,1},{2,142,1},{96,135,0}};
static const frame_t z3[]={{21,0,1},{12,146,1},{42,147,1},{12,148,1},{54,0,1},{12,146,1},{42,147,1},{12,148,1},{24,0,1},{3,1,1},{3,2,1},{3,1,-11}};
static const frame_t z4[]={{96,135,0}};
/* The PS1 damage type order is 1=0x21, 2=0x22, 3=0x24, 4=0x23.
 * Keep the type-to-profile mapping explicit so animation IDs are not inferred
 * from the damage-type number.  Zero retains its existing numeric mapping. */
static const reaction_profile_t normal_x_profiles[5] = {
    [1] = { x1, 6, 0x21 },
    [2] = { x2, 16, 0x22 },
    [3] = { x4, 1, 0x24 },
    [4] = { x3, 5, 0x23 },
};

static const reaction_profile_t zero_profiles[5] = {
    [1] = { z1, 4, 0x21 },
    [2] = { z2, 20, 0x22 },
    [3] = { z3, 12, 0x23 },
    [4] = { z4, 1, 0x24 },
};

static const reaction_profile_t *profile(uint8_t c, uint8_t t)
{
    if (t > 4) {
        return 0;
    }
    if (c == 0) {
        return normal_x_profiles[t].frames ? &normal_x_profiles[t] : 0;
    }
    if (c == 2) {
        return zero_profiles[t].frames ? &zero_profiles[t] : 0;
    }
    return 0;
}

static const frame_t *get(uint8_t c, uint8_t t, uint8_t *n)
{
    const reaction_profile_t *p = profile(c, t);
    if (n) {
        *n = p ? p->count : 0;
    }
    return p ? p->frames : 0;
}

uint8_t player_damage_reaction_animation_id(uint8_t c, uint8_t t)
{
    const reaction_profile_t *p = profile(c, t);
    return p ? p->animation_id : 0;
}

bool player_damage_reaction_origin_at(uint8_t c, uint8_t t, uint8_t step,
                                      int *origin_x, int *origin_y)
{
    uint8_t frame_id = player_damage_reaction_frame_id_at(c, t, step);
    if (c != 0 || t != 1 || (frame_id < 106 || frame_id > 109)) {
        return false;
    }
    int x = 22;
    int y;
    switch (frame_id) {
    case 106:
    case 108:
        y = 53;
        break;
    case 107:
        y = 60;
        break;
    case 109:
        x = 24;
        y = 64;
        break;
    default:
        return false;
    }
    if (origin_x) {
        *origin_x = x;
    }
    if (origin_y) {
        *origin_y = y;
    }
    return true;
}

int player_damage_reaction_mirrored_origin_x(int sprite_width, int origin_x,
                                             bool flip_x)
{
    return flip_x ? sprite_width - origin_x : origin_x;
}

uint8_t player_damage_reaction_classify_normal_x(uint8_t source_type,
                                                 uint8_t damage,
                                                 uint8_t armor_parts,
                                                 bool armor_reaction_eligible)
{
    if (source_type > 4) {
        return 0;
    }
    if (source_type == 0) {
        if (armor_reaction_eligible &&
            (armor_parts & PLAYER_DAMAGE_REACTION_NORMAL_X_ARMOR_PART_BIT)) {
            return 4;
        }
        return damage < 5 ? 1 : 2;
    }
    return source_type;
}

static uint8_t normal_x_immunity_timer(uint8_t hurt_type)
{
    switch (hurt_type) {
    case 1:
    case 4:
        return 0x4B;
    case 2:
        return 0x64;
    default:
        return 0;
    }
}

void player_damage_reaction_init(player_damage_reaction_state_t *s)
{
    if (s) {
        *s = (player_damage_reaction_state_t){0};
    }
}

void player_damage_reaction_begin(player_damage_reaction_state_t *s,
                                  uint8_t c, uint8_t t, bool hf, bool air)
{
    const reaction_profile_t *p = profile(c, t);
    int x_velocity_fp = hf ? -640 : 640;
    int x_acceleration_fp = 48;
    int y_velocity_fp = t == 2 ? -704 : 0;
    int gravity_fp = t == 2 ? 66 : 0;

    if (!s || !p) {
        return;
    }

    /* These are the PS1 values converted to the N64 simulation's 8.8 scale:
     * 0x28000/0x3000 => 640/48, 0xC000/0x2C000/0x4200 =>
     * 192/704/66.  Keep Zero on its pre-Phase-4 initialization path. */
    if (c == 0) {
        switch (t) {
        case 1:
        case 4:
            break;
        case 2:
            x_velocity_fp = hf ? -192 : 192;
            x_acceleration_fp = 0;
            break;
        case 3:
            x_velocity_fp = 0;
            x_acceleration_fp = 0;
            y_velocity_fp = 0;
            gravity_fp = 0;
            break;
        default:
            return;
        }
    }

    *s = (player_damage_reaction_state_t){
        .active = true,
        .character_id = c,
        .hurt_type = t,
        .animation_id = p->animation_id,
        .hit_facing = hf,
        /* The PS1 initializer marks launch and stun reactions as air-state
         * reactions even when damage arrived while grounded. */
        .airborne = air || (c == 0 && (t == 2 || t == 3)),
        .flash_visible = true,
        .stun_timer = c == 0 && t == 3 ? 1 : 0,
        .immunity_timer = c == 0 ? normal_x_immunity_timer(t) : 0,
        .flash_delay = 0,
        .phase = PLAYER_DAMAGE_REACTION_PHASE_ACTIVE,
        .exit_state = PLAYER_DAMAGE_REACTION_EXIT_NONE,
        .flash_palette_active = false,
        .x_velocity_fp = x_velocity_fp,
        .x_acceleration_fp = x_acceleration_fp,
        .y_velocity_fp = y_velocity_fp,
        .gravity_fp = gravity_fp,
    };
}
void player_damage_reaction_normal_x_pre_tick(
    player_damage_reaction_state_t *s)
{
    if (!s || !s->active || s->character_id != 0) {
        return;
    }
    player_damage_reaction_animation_tick(s);
    if (s->immunity_timer != 0) {
        s->immunity_timer--;
    }
}
void player_damage_reaction_normal_x_entry_tick(
    player_damage_reaction_state_t *s)
{
    if (!s || !s->active || s->character_id != 0 || s->hurt_type != 1) {
        return;
    }
    player_damage_reaction_animation_tick(s);
}
bool player_damage_reaction_normal_x_recovery_ready(
    const player_damage_reaction_state_t *s)
{
    if (!s || !s->active || s->character_id != 0) {
        return false;
    }
    if (s->hurt_type == 3) {
        return s->stun_timer == 0;
    }
    return (s->hurt_type == 1 || s->hurt_type == 2 || s->hurt_type == 4) &&
           s->immunity_timer == 0x3C;
}
bool player_damage_reaction_normal_x_recover(
    player_damage_reaction_state_t *s, bool grounded)
{
    if (!player_damage_reaction_normal_x_recovery_ready(s)) {
        return false;
    }
    s->active = false;
    s->airborne = !grounded;
    s->phase = PLAYER_DAMAGE_REACTION_PHASE_RECOVERED;
    s->exit_state = grounded ? PLAYER_DAMAGE_REACTION_EXIT_IDLE
                             : PLAYER_DAMAGE_REACTION_EXIT_FALL;
    return true;
}
void player_damage_reaction_normal_x_flash_tick(
    player_damage_reaction_state_t *s)
{
    if (!s || s->character_id != 0 ||
        s->phase != PLAYER_DAMAGE_REACTION_PHASE_RECOVERED ||
        s->immunity_timer == 0) {
        return;
    }

    /* PS1 player_update_flash() applies the flash palette immediately, then
     * alternates palette/reset every two player updates via flash_delay=1.
     * The RGBA32 N64 assets cannot consume a PS1 palette bank, so this state
     * records the exact cadence without changing sprite colors or opacity. */
    if (s->flash_delay != 0) {
        s->flash_delay--;
    } else {
        s->flash_palette_active = !s->flash_palette_active;
        s->flash_delay = 1;
    }
    s->immunity_timer--;
    if (s->immunity_timer == 0) {
        s->flash_palette_active = false;
        s->flash_visible = true;
    }
}
void player_damage_reaction_animation_tick(player_damage_reaction_state_t *s){uint8_t n;const frame_t *f;if(!s||!s->active)return;f=get(s->character_id,s->hurt_type,&n);if(!f||s->animation_step>=n)return;s->animation_ticks++;if(s->animation_ticks>=f[s->animation_step].duration){int next=s->animation_step+f[s->animation_step].relative_step;s->animation_ticks=0;if(next<0||next>=n)next=n-1;s->animation_step=(uint8_t)next;}s->elapsed_ticks++;}
void player_damage_reaction_complete(player_damage_reaction_state_t *s){if(s){s->active=false;s->airborne=false;s->stun_timer=0;s->phase=PLAYER_DAMAGE_REACTION_PHASE_COMPLETED;s->exit_state=PLAYER_DAMAGE_REACTION_EXIT_NONE;s->flash_visible=true;}}
uint8_t player_damage_reaction_frame_id(const player_damage_reaction_state_t *s){return s?player_damage_reaction_frame_id_at(s->character_id,s->hurt_type,s->animation_step):0;}
uint8_t player_damage_reaction_step_count(uint8_t c,uint8_t t){uint8_t n;get(c,t,&n);return n;}
uint8_t player_damage_reaction_frame_id_at(uint8_t c,uint8_t t,uint8_t step){uint8_t n;const frame_t *f=get(c,t,&n);return f&&step<n?f[step].frame_id:0;}
uint8_t player_damage_reaction_duration_at(uint8_t c,uint8_t t,uint8_t step){uint8_t n;const frame_t *f=get(c,t,&n);return f&&step<n?f[step].duration:0;}
int8_t player_damage_reaction_relative_step_at(uint8_t c,uint8_t t,uint8_t step){uint8_t n;const frame_t *f=get(c,t,&n);return f&&step<n?f[step].relative_step:0;}
bool player_damage_reaction_is_flashing(const player_damage_reaction_state_t *s){return s&&s->character_id==0&&s->phase==PLAYER_DAMAGE_REACTION_PHASE_RECOVERED&&s->flash_palette_active;}
