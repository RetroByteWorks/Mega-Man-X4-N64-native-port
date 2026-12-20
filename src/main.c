#include <libdragon.h>
#include <stdio.h>
#include <stdint.h>
#include "../output/fourth_armor_new_atlas/fourth_armor_atlas_frames.h"
#include "../output/fourth_armor_pl00_component_atlas_native_20261203/fourth_armor_pl00_component_atlas.h"
#include "fourth_armor_full_frame_assets.h"
#include "normal_x_ci4_frame0.h"
#include "render_queue.h"
#include "stage_camera.h"
#include "stage_collision.h"
#include "stage_loader.h"
#include "combat.h"
#include "combat_effects.h"
#include "stage_objects.h"
#include "stage_renderer.h"
#include "stage_palette_animator.h"
#include "stage_searchlight.h"
#include "stage_glass_diagnostic.h"
#include "title_screen.h"
#include "player_wall_logic.h"
#include "player_simulation.h"
#include "player_simulation_scheduler.h"
#include "directional_input.h"
#include "wall_animation_runtime.h"

/* Keep stage loading compiled but inactive until runtime rendering is ready. */
#ifndef STAGE_LOADING_ENABLED
#define STAGE_LOADING_ENABLED 0
#endif

#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0
static void stage_draw_st00_sky(void)
{
    /*
     * PS1 func_80026720() emits a direct-color TILE at (0, 0) with a
     * 320x96 extent and setRGB0(sprt, 8, 0x18, 0x31).  libdragon's
     * RGBA32/color_t path uses the same 8-bit channel range, so preserve
     * those direct-color values without routing the sky through stage data
     * or a palette.
     */
    rdpq_mode_push();
    rdpq_set_mode_fill(RGBA32(8, 0x18, 0x31, 255));
    rdpq_fill_rectangle(0, 0, 320, 96);
    rdpq_mode_pop();
}
#endif

#if STAGE_LOADING_ENABLED && STAGE_SUBSTAGE == 0
static void stage_configure_st00_visual_layers(stage_renderer_config_t *config)
{
    if (!config) {
        return;
    }

    stage_layer_transform_identity(&config->layer_transforms[0]);
    stage_layer_transform_identity(&config->layer_transforms[1]);
    stage_layer_transform_identity(&config->layer_transforms[2]);
    config->layer_transforms[2].x_scale_fp =
        STAGE_LAYER_TRANSFORM_FIXED_ONE / 2;
}
#endif

/*
 * ST00 stage startup placement.  The stage renderer remains a fixed viewport;
 * the constants provide the initial visual anchor while the runtime collision
 * module confirms the same surface from the loaded layer-0 descriptors.
 * The source checkpoint's X coordinate is treated as the sprite center; the
 * physics coordinate below remains the existing left edge.
 */
#if STAGE_LOADING_ENABLED
#if STAGE_SUBSTAGE == 1
/* PS1 ST00_01 checkpoint 0: x=144; level-layer 0x38 floor begins at Y=464. */
#define ST00_STAGE_VISUAL_PLAYER_WORLD_X 144
#define ST00_STAGE_PLATFORM_WORLD_Y 464
#else
/* PS1 ST00_00 checkpoint 0: x=200; level-layer 0x38 floor begins at Y=448. */
#define ST00_STAGE_VISUAL_PLAYER_WORLD_X 200
#define ST00_STAGE_PLATFORM_WORLD_Y 448
#endif
/*
 * The original level layer's flat solid tile begins two pixels above the
 * shared N64 exclusive sprite-bottom anchor.  This is the same source
 * probe/artwork bridge established for ST00_00 and keeps the existing physics
 * bounds and character-specific sprite origins unchanged.
 */
#define ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y \
    (ST00_STAGE_PLATFORM_WORLD_Y + 2)
#else
/* Character-only prototype mode has no stage viewport to convert through. */
#define ST00_STAGE_PROTOTYPE_PLAYER_SCREEN_X 120
#endif

/* Set to 1 only for the isolated bucket-ordering overlay test. */
#ifndef PLAYER_RENDER_QUEUE_BUCKET_TEST
#define PLAYER_RENDER_QUEUE_BUCKET_TEST 0
#endif

/* Set to 0 to restore fixed-order Normal X rendering for comparison. */
#ifndef PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED
#define PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED 0
#endif

/* Set to 0 to restore fixed-order Fourth Armor standard rendering. */
#ifndef PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED
#define PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED 0
#endif

/*
 * Isolated Fourth Armor component-crop diagnostic.
 *
 * 0 keeps the normal renderer unchanged. 1 submits only the first component
 * of PL00 pose 0 through the queue. 2 draws that same crop immediately using
 * the existing crop helper.  This is intentionally a diagnostic switch, not a
 * production rendering option.
 */
#ifndef FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
#define FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE 0
#endif

#ifndef FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_POSE_COMPONENT
#define FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_POSE_COMPONENT 0
#endif

/* Set to 0 to compare the retained modular idle path with full-frame output. */
#ifndef FOURTH_ARMOR_FULL_FRAME_RENDERING
#define FOURTH_ARMOR_FULL_FRAME_RENDERING 1
#endif

/* Set to 1 only for targeted Fourth Armor shooting-path log diagnostics. */
#ifndef FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
#define FOURTH_ARMOR_SHOOTING_DIAGNOSTIC 0
#endif

/* Set to 1 for one-time ISViewer diagnostics of the production core-effect
 * load/spawn/draw path.  It does not alter the default render path. */
#ifndef STAGE_EFFECT_RUNTIME_DIAGNOSTICS
#define STAGE_EFFECT_RUNTIME_DIAGNOSTICS 0
#endif

/* Set to 1 for event-based ISViewer tracing of Normal X's existing D-pad
 * double-tap dash path.  This observes the path without changing it. */
#ifndef NORMAL_X_DASH_INPUT_DIAGNOSTICS
#define NORMAL_X_DASH_INPUT_DIAGNOSTICS 0
#endif

/* Set to 1 for event-based ISViewer tracing of simultaneous camera movement,
 * deadband transitions, and final rendered camera coordinates. */
#ifndef STAGE_CAMERA_RUNTIME_DIAGNOSTICS
#define STAGE_CAMERA_RUNTIME_DIAGNOSTICS 0
#endif

#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
static const char *stage_camera_diagnostic_deadband_label(int status)
{
    if (status < 0) {
        return "above";
    }
    if (status > 0) {
        return "below";
    }
    return "inside";
}
#endif

/* Startup character selection is a build-time development configuration. */
#ifndef MMX4_STARTUP_CHARACTER
#define MMX4_STARTUP_CHARACTER 0
#endif

#ifndef MMX4_CHARACTER_SCOPED_INIT
#define MMX4_CHARACTER_SCOPED_INIT 1
#endif

#ifndef MMX4_STARTUP_PROFILE
#define MMX4_STARTUP_PROFILE 0
#endif

#ifndef MMX4_SKIP_CI4_SUPPORT
#define MMX4_SKIP_CI4_SUPPORT 1
#endif

/* Character switching remains in the source for later re-enablement, but is
 * intentionally disabled while initialization is character-scoped. */
#ifndef MMX4_LIVE_CHARACTER_SWITCHING
#define MMX4_LIVE_CHARACTER_SWITCHING 0
#endif

#if MMX4_STARTUP_CHARACTER != 0 && MMX4_STARTUP_CHARACTER != 2
#error "MMX4_STARTUP_CHARACTER must select Normal X (0) or Zero (2)"
#endif

// ============================================================================
// STAGE 1: CONSTANTS, TYPES, AND SPRITE COORDINATE TABLES
// ============================================================================
// #define creates named constants so magic numbers aren't scattered through code.
#define IDLE_FRAME_COUNT 10
#define WALK_FRAME_COUNT 16
#define WALK_ANIMATION_STEP_COUNT 16
#define WALK_START_STEP_COUNT 2
#define WALK_LOOP_STEP_COUNT 14
#define NORMAL_X_WALK_SHOOT_FRAME_COUNT 16
#define NORMAL_X_WALK_SHOOT_START_STEP_COUNT 3
#define NORMAL_X_WALK_SHOOT_LOOP_STEP_COUNT 14
#define NORMAL_X_WALK_SHOOT_GRACE_VBLANKS 30
#define NORMAL_X_WALK_SHEET_WIDTH 214
#define NORMAL_X_WALK_SHEET_HEIGHT 218
#define NORMAL_X_WALK_CANVAS_SIZE 60
#define NORMAL_X_WALK_VISIBLE_LEFT 13
#define JUMP_FRAME_COUNT 4
#define FALL_FRAME_COUNT 4
#define SHOOT_FRAME_COUNT 7
#define FULL_CHARGE_FRAME_COUNT 7
#define DASH_FRAME_COUNT 9
#define ZERO_IDLE_FRAME_COUNT 6
#define ZERO_IDLE_STEP_COUNT 12
#define ZERO_MOVEMENT_FRAME_COUNT 32
#define ZERO_DASH_FRAME_FIRST 44
#define ZERO_DASH_FRAME_COUNT 9
#define SHOOT_ATTACK_POSE_TICKS 20
#define PARTIAL_SHOOT_ATTACK_POSE_TICKS 25
#define FULL_SHOOT_ATTACK_POSE_TICKS 34
#define BUSTER_CHARGE_MAX_TICKS 99
#define BUSTER_CHARGE_PARTIAL_TICKS 25
#define BUSTER_CHARGE_FULL_TICKS 90
#define NORMAL_X_PROJECTILE_COUNT 8
#define NORMAL_X_PROJECTILE_SPEED_NORMAL_PIXELS 5
#define NORMAL_X_PROJECTILE_SPEED_MID_PIXELS 7
#define NORMAL_X_PROJECTILE_SPEED_FULL_PIXELS 9
#define NORMAL_X_BUSTER_FRAME_COUNT 4
#define NORMAL_X_BUSTER_FRAME_WIDTH 32
#define NORMAL_X_BUSTER_FRAME_HEIGHT 32
#define NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS 15
#define NORMAL_X_MID_BUSTER_FRAME_COUNT 4
#define NORMAL_X_FULL_BUSTER_FRAME_COUNT 3
#define NORMAL_X_FULL_RING_FRAME_COUNT 6
#define NORMAL_X_MID_MUZZLE_TICKS 4
#define NORMAL_X_FULL_RING_FRAME_TICKS 2
#define NORMAL_X_FULL_RING_TICKS (NORMAL_X_FULL_RING_FRAME_COUNT * NORMAL_X_FULL_RING_FRAME_TICKS)
#define NORMAL_X_MID_PROJECTILE_FRAME_TICKS 3
#define NORMAL_X_FULL_PROJECTILE_FRAME_TICKS 3
// Animation 0x15 uses 0x77, 0x78, 0x79, then 0x7A.  The event on the
// fourth animation step releases the shot from the muzzle.
#define NORMAL_X_PROJECTILE_LAUNCH_TICKS 4
#define IDLE_FRAME_TICKS 8
#define JUMP_FALL_ATLAS_SOURCE_Y 548

typedef enum {
    NORMAL_X_BUSTER_EFFECT_LOW,
    NORMAL_X_BUSTER_EFFECT_MID,
    NORMAL_X_BUSTER_EFFECT_FULL,
} NormalXBusterEffect;

typedef enum {
    FOURTH_ANIMATION_IDLE,
    FOURTH_ANIMATION_WALK,
    FOURTH_ANIMATION_JUMP,
    FOURTH_ANIMATION_FALL,
    FOURTH_ANIMATION_DASH,
    FOURTH_ANIMATION_DASH_END,
} FourthArmorAnimation;

// A struct groups related variables together into one single record.
typedef struct {
    int x;
    int y;
    int width;
    int height;
} SpriteRect;

typedef struct {
    int active;
    int launched;
    int launch_ticks;
    int animation_frame;
    int animation_ticks;
    int effect_ticks;
    NormalXBusterEffect effect;
    int facing_left;
    int muzzle_x;
    int muzzle_y;
    int effect_x_fp;
    int effect_y_fp;
    int x_fp;
    int y_fp;
    int velocity_x_fp;
    uint32_t combat_token;
} NormalXBusterProjectile;

typedef struct {
    int source_frame;
    int left_x;
    int right_x;
    int y;
} NormalXBusterMuzzleOffset;

// D_8011B230 supplies (-21,-9) for the PS1 basic-shot frames 0x55, 0x56,
// 0x55, 0x57, and 0x5C.  These native values are the measured cannon-tip
// pixels in the tight shooting-pose crops, relative to the native player
// canvas (P=player_x, Q=player_y).  The right values are the mirrored tip;
// keeping both values avoids deriving a second anchor from the projectile.
static const NormalXBusterMuzzleOffset normal_x_buster_muzzle_offsets[] = {
    { 0x55,  4, 43, 17 },
    { 0x56,  3, 43, 17 },
    { 0x55,  4, 43, 17 },
    { 0x57,  5, 42, 15 },
    { 0x5C,  7, 40, 17 },
};

// The cleaned 32x32 projectile frames have these measured cannon-facing
// edges: frame 0x77 starts at x=2 (or x=29 after mirroring), while frames
// 0x78-0x7A start at x=1 (or x=30 after mirroring).  These are artwork
// bounds, not gameplay movement constants.
static const int normal_x_buster_art_front_x_right[] = { 2, 1, 1, 1 };
static const int normal_x_buster_art_front_x_left[] = { 29, 30, 30, 30 };
#define NORMAL_X_BUSTER_ART_CENTER_Y 19
static const int normal_x_buster_art_center_y[] = { 19, 19, 19, 16 };
static const int normal_x_full_buster_art_front_x_right[] = { 4, 3, 3 };
static const int normal_x_full_buster_art_front_x_left[] = { 59, 60, 60 };
#define NORMAL_X_FULL_BUSTER_ART_CENTER_Y 16

typedef struct {
    SpriteRect rect;
    int origin_x;
    int origin_y;
} ChargedShotFrame;

typedef struct {
    uint8_t tile_index;
    int8_t dx;
    int8_t dy;
    uint8_t flags;
    uint8_t draw_order;
    uint16_t clut;
    const char *path;
    sprite_t *sprite;
} FourthBusterPiece;

typedef struct {
    int frame_id;
    int piece_count;
    FourthBusterPiece pieces[3];
} FourthBusterFrame;

typedef struct {
    int frame_id;
    int width;
    int height;
    int origin_x;
    int origin_y;
    int mirror_origin_x;
    const char *before_path;
    const char *after_path;
    sprite_t *before_sprite;
    sprite_t *after_sprite;
} FourthBusterLayerFrame;

// PL00 subtable 7 metadata; original offsets and piece order are unchanged.
static FourthBusterFrame fourth_buster_frames[] = {
    { 85, 2, { { 9,-27,-17,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_85_piece_00.sprite",NULL }, { 10,-11,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_85_piece_01.sprite",NULL } } },
    { 86, 2, { { 9,-27,-17,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_86_piece_00.sprite",NULL }, { 10,-11,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_86_piece_01.sprite",NULL } } },
    { 87, 2, { { 9,-26,-17,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_87_piece_00.sprite",NULL }, { 10,-10,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_87_piece_01.sprite",NULL } } },
    { 88, 1, { { 12,6,-28,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_88_piece_00.sprite",NULL } } },
    { 89, 1, { { 12,7,-28,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_89_piece_00.sprite",NULL } } },
    { 90, 2, { { 11,-10,-33,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_90_piece_00.sprite",NULL }, { 12,-10,-17,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_90_piece_01.sprite",NULL } } },
    { 91, 2, { { 11,-13,-15,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_91_piece_00.sprite",NULL }, { 10,-21,-23,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_91_piece_01.sprite",NULL } } },
    { 92, 3, { { 8,-20,-15,0,6,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_92_piece_00.sprite",NULL }, { 9,-4,-15,0,7,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_92_piece_01.sprite",NULL }, { 10,-4,1,0,8,0x7844,"rom:/X/Fourth Armor/Buster debug/frame_92_piece_02.sprite",NULL } } },
};

// Full-canvas base layers retain the shared PL00 origin. They are submitted
// around the independent subtable 7 Buster: subtable 8/5, then 7, then 6.
static FourthBusterLayerFrame fourth_buster_layer_frames[] = {
    { 85,48,48,27,25,1,"rom:/X/Fourth Armor/Buster layers/frame_85_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_85_after.sprite",NULL,NULL },
    { 86,48,48,27,25,1,"rom:/X/Fourth Armor/Buster layers/frame_86_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_86_after.sprite",NULL,NULL },
    { 87,48,48,27,25,1,"rom:/X/Fourth Armor/Buster layers/frame_87_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_87_after.sprite",NULL,NULL },
    { 88,49,51,26,28,1,"rom:/X/Fourth Armor/Buster layers/frame_88_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_88_after.sprite",NULL,NULL },
    { 89,49,51,25,28,1,"rom:/X/Fourth Armor/Buster layers/frame_89_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_89_after.sprite",NULL,NULL },
    { 90,48,56,26,33,1,"rom:/X/Fourth Armor/Buster layers/frame_90_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_90_after.sprite",NULL,NULL },
    { 91,48,48,26,25,1,"rom:/X/Fourth Armor/Buster layers/frame_91_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_91_after.sprite",NULL,NULL },
    { 92,48,48,26,25,1,"rom:/X/Fourth Armor/Buster layers/frame_92_before.sprite","rom:/X/Fourth Armor/Buster layers/frame_92_after.sprite",NULL,NULL },
};

// Tracks which optional Fourth Armor overlays are currently active
// (0 = off, 1 = on). These flags are intentionally independent. They only
// affect draw_fourth_armor_overlays(); the complete Fourth Armor atlas and
// complete shooting-pose branches remain separate rendering paths.
typedef struct {
    int head;
    int body;
    int arm;
    int leg;
} FourthArmorFlags;

// display_show presents queued buffers on VI interrupts. Count those VBlanks
// so walking animation time follows display refreshes instead of loop speed.
static volatile uint32_t display_vblank_count;
static volatile uint32_t display_last_vblank_ticks;

uint32_t mmx4_display_vblank_count(void)
{
    return display_vblank_count;
}

typedef struct {
    const char *name;
    uint32_t start_ticks;
    uint32_t elapsed_ticks;
    uint32_t requested_count;
    uint32_t loaded_count;
    uint32_t failed_count;
    uint32_t decoded_surface_bytes;
    uint32_t decoded_palette_bytes;
} startup_profile_phase_t;

static startup_profile_phase_t *startup_profile_active_phase;

static void startup_profile_begin(startup_profile_phase_t *phase,
                                  const char *name)
{
    if (!phase) {
        return;
    }
    memset(phase, 0, sizeof(*phase));
    phase->name = name;
    phase->start_ticks = TICKS_READ();
    startup_profile_active_phase = phase;
}

static void startup_profile_end(startup_profile_phase_t *phase)
{
    if (!phase) {
        return;
    }
    phase->elapsed_ticks = TICKS_DISTANCE(phase->start_ticks, TICKS_READ());
    if (startup_profile_active_phase == phase) {
        startup_profile_active_phase = NULL;
    }
#if MMX4_STARTUP_PROFILE
    debugf("startup-profile: phase=%s elapsed_us=%u requested=%u loaded=%u "
           "failed=%u decoded_surface_bytes=%u decoded_palette_bytes=%u\n",
           phase->name ? phase->name : "unknown",
           (unsigned)TICKS_TO_US(phase->elapsed_ticks),
           (unsigned)phase->requested_count,
           (unsigned)phase->loaded_count,
           (unsigned)phase->failed_count,
           (unsigned)phase->decoded_surface_bytes,
           (unsigned)phase->decoded_palette_bytes);
#else
    (void)phase;
#endif
}

static void startup_profile_report_skipped(const char *name)
{
#if MMX4_STARTUP_PROFILE
    debugf("startup-profile: phase=%s skipped=1 requested=0 loaded=0 "
           "failed=0 decoded_surface_bytes=0 decoded_palette_bytes=0\n",
           name ? name : "unknown");
#else
    (void)name;
#endif
}

/* sprite_load returns the final uncompressed sprite allocation.  The
 * profiler records its decoded texture/palette surfaces without changing the
 * loader or adding a second DFS read.  Allocator metadata and extended sprite
 * sections are intentionally not guessed here. */
static sprite_t *startup_profile_sprite_load(const char *path)
{
    uint32_t load_start = TICKS_READ();
    sprite_t *sprite = sprite_load(path);
    startup_profile_phase_t *phase = startup_profile_active_phase;

    if (!phase) {
        return sprite;
    }
    phase->requested_count++;
    if (!sprite) {
        phase->failed_count++;
    } else {
        surface_t pixels = sprite_get_pixels(sprite);
        int palette_colors = sprite_get_palette_used_colors(sprite);
        phase->loaded_count++;
        phase->decoded_surface_bytes +=
            (uint32_t)pixels.stride * (uint32_t)pixels.height;
        if (palette_colors > 0) {
            phase->decoded_palette_bytes += (uint32_t)palette_colors * 2u;
        }
    }
    phase->elapsed_ticks += TICKS_DISTANCE(load_start, TICKS_READ());
    return sprite;
}

/* Keep the production call sites unchanged while allowing the startup
 * profiler to observe every sprite load from this translation unit. */
#define sprite_load(path) startup_profile_sprite_load(path)

static void count_display_vblank(void) {
    display_vblank_count++;
    display_last_vblank_ticks = TICKS_READ();
}

#define RENDER_CAMERA_VBLANK_HZ 60u
#define RENDER_CAMERA_FRACTION_ONE 256u
#define RENDER_CAMERA_MAX_INTERPOLATED_STEP 16

static uint32_t render_camera_interpolation_fraction(
    uint32_t simulation_vblank_ticks)
{
    const uint32_t vblank_period_ticks =
        TICKS_PER_SECOND / RENDER_CAMERA_VBLANK_HZ;
    int32_t elapsed_ticks = TICKS_DISTANCE(simulation_vblank_ticks,
                                           TICKS_READ());

    if (elapsed_ticks <= 0 || vblank_period_ticks == 0) {
        return 0;
    }
    if ((uint32_t)elapsed_ticks >= vblank_period_ticks) {
        return RENDER_CAMERA_FRACTION_ONE;
    }
    return (uint32_t)(((uint64_t)(uint32_t)elapsed_ticks *
                       RENDER_CAMERA_FRACTION_ONE) /
                      vblank_period_ticks);
}

static int render_camera_interpolate_coordinate(int previous,
                                                int current,
                                                uint32_t fraction)
{
    int64_t numerator = (int64_t)(current - previous) * fraction;

    if (numerator >= 0) {
        numerator += RENDER_CAMERA_FRACTION_ONE / 2;
    } else {
        numerator -= RENDER_CAMERA_FRACTION_ONE / 2;
    }
    return previous + (int)(numerator / RENDER_CAMERA_FRACTION_ONE);
}

static int render_camera_coordinate_delta(int previous, int current)
{
    int delta = current - previous;
    return delta < 0 ? -delta : delta;
}

static const NormalXBusterMuzzleOffset *normal_x_buster_muzzle_offset(
    int shoot_step)
{
    int index = shoot_step;
    if (index < 0) index = 0;
    if (index >= (int)(sizeof(normal_x_buster_muzzle_offsets) /
                       sizeof(normal_x_buster_muzzle_offsets[0]))) {
        index = (int)(sizeof(normal_x_buster_muzzle_offsets) /
                      sizeof(normal_x_buster_muzzle_offsets[0])) - 1;
    }
    return &normal_x_buster_muzzle_offsets[index];
}

static NormalXBusterEffect normal_x_buster_effect_for_charge(int charge_ticks)
{
    if (charge_ticks == BUSTER_CHARGE_MAX_TICKS) {
        return NORMAL_X_BUSTER_EFFECT_FULL;
    }
    if (charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS) {
        return NORMAL_X_BUSTER_EFFECT_MID;
    }
    return NORMAL_X_BUSTER_EFFECT_LOW;
}

static int normal_x_buster_projectile_speed_pixels(NormalXBusterEffect effect)
{
    if (effect == NORMAL_X_BUSTER_EFFECT_FULL) {
        return NORMAL_X_PROJECTILE_SPEED_FULL_PIXELS;
    }
    if (effect == NORMAL_X_BUSTER_EFFECT_MID) {
        return NORMAL_X_PROJECTILE_SPEED_MID_PIXELS;
    }
    return NORMAL_X_PROJECTILE_SPEED_NORMAL_PIXELS;
}

static combat_box_t normal_x_projectile_combat_box(
    NormalXBusterEffect effect)
{
    switch (effect) {
    case NORMAL_X_BUSTER_EFFECT_MID:
        return (combat_box_t){ -13, -7, 0x1D, 0x0D };
    case NORMAL_X_BUSTER_EFFECT_FULL:
        return (combat_box_t){ -34, -19, 0x40, 0x24 };
    default:
        return (combat_box_t){ -10, -6, 0x12, 0x0B };
    }
}

static int normal_x_projectile_combat_origin_x(
    const NormalXBusterProjectile *projectile)
{
    /* The render position is the upper-left of the native projectile canvas;
     * PS1 weapon boxes are anchored at that canvas' logical center. */
    return projectile->x_fp / PHYSICS_ONE +
        (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL ? 32 : 16);
}

static int normal_x_projectile_combat_origin_y(
    const NormalXBusterProjectile *projectile)
{
    return projectile->y_fp / PHYSICS_ONE +
        (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL ? 16 : 19);
}

static int normal_x_projectile_front_x(
    const NormalXBusterProjectile *projectile, int animation_frame)
{
    if (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL) {
        if (animation_frame < 0) animation_frame = 0;
        if (animation_frame >= NORMAL_X_FULL_BUSTER_FRAME_COUNT) {
            animation_frame = NORMAL_X_FULL_BUSTER_FRAME_COUNT - 1;
        }
        return projectile->facing_left
            ? normal_x_full_buster_art_front_x_left[animation_frame]
            : normal_x_full_buster_art_front_x_right[animation_frame];
    }

    if (animation_frame < 0) animation_frame = 0;
    if (animation_frame >= NORMAL_X_BUSTER_FRAME_COUNT) {
        animation_frame = NORMAL_X_BUSTER_FRAME_COUNT - 1;
    }
    return projectile->facing_left
        ? normal_x_buster_art_front_x_left[animation_frame]
        : normal_x_buster_art_front_x_right[animation_frame];
}

static void normal_x_projectile_place_at_muzzle(
    NormalXBusterProjectile *projectile,
    int player_x_fp, int player_y_fp,
    int facing_left)
{
    int animation_frame = projectile->animation_frame;
    if (animation_frame < 0) {
        animation_frame = 0;
    }
    projectile->facing_left = facing_left;
    int projectile_front_x = normal_x_projectile_front_x(
        projectile, animation_frame);
    projectile->x_fp = player_x_fp +
        (projectile->muzzle_x - projectile_front_x) * PHYSICS_ONE;
    projectile->y_fp = player_y_fp +
        (projectile->muzzle_y - NORMAL_X_BUSTER_ART_CENTER_Y) * PHYSICS_ONE;
}

static int spawn_normal_x_projectile(
    NormalXBusterProjectile *projectiles,
    int player_x_fp, int player_y_fp,
    int shoot_step, int facing_left, int walking_shooting,
    int charge_ticks)
{
    static uint32_t next_combat_token = 1;
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
        NormalXBusterProjectile *projectile = &projectiles[i];
        if (projectile->active) {
            continue;
        }

        projectile->active = 1;
        projectile->launched = 0;
        projectile->launch_ticks = 0;
        projectile->animation_frame = 0;
        projectile->animation_ticks = 0;
        projectile->effect_ticks = 0;
        projectile->effect = normal_x_buster_effect_for_charge(charge_ticks);
        projectile->combat_token = next_combat_token++;
        if (next_combat_token == 0) {
            next_combat_token = 1;
        }
        projectile->facing_left = facing_left;
        const NormalXBusterMuzzleOffset *offset =
            normal_x_buster_muzzle_offset(shoot_step);
        projectile->muzzle_x = facing_left ? offset->left_x : offset->right_x;
        projectile->muzzle_y = walking_shooting ? 12 : offset->y;
        projectile->effect_x_fp = player_x_fp + projectile->muzzle_x * PHYSICS_ONE;
        projectile->effect_y_fp = player_y_fp + projectile->muzzle_y * PHYSICS_ONE;
        projectile->velocity_x_fp = (facing_left ? -1 : 1) *
            normal_x_buster_projectile_speed_pixels(projectile->effect) *
            PHYSICS_ONE;
        normal_x_projectile_place_at_muzzle(
            projectile, player_x_fp, player_y_fp,
            facing_left);
        return 1;
    }
    return 0;
}

static void update_normal_x_projectiles(
    NormalXBusterProjectile *projectiles, uint32_t elapsed_vblanks,
    int player_x_fp, int player_y_fp, int camera_world_x)
{
    if (elapsed_vblanks == 0) {
        return;
    }

    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
        NormalXBusterProjectile *projectile = &projectiles[i];
        if (!projectile->active) {
            continue;
        }

        if (!projectile->launched) {
            projectile->effect_ticks += (int)elapsed_vblanks;
            projectile->launch_ticks += (int)elapsed_vblanks;
            if (projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW) {
                if (projectile->launch_ticks < 2) {
                    projectile->animation_frame = 0;
                } else if (projectile->launch_ticks < 3) {
                    projectile->animation_frame = 1;
                } else {
                    // Animation steps 2 and 3 both use source frame 0x79.  The
                    // event on step 3 releases the shot, but 0x7A is not shown
                    // until the next update when independent motion begins.
                    projectile->animation_frame = 2;
                }
            } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID) {
                projectile->animation_frame = projectile->launch_ticks;
                if (projectile->animation_frame >= NORMAL_X_MID_BUSTER_FRAME_COUNT) {
                    projectile->animation_frame = NORMAL_X_MID_BUSTER_FRAME_COUNT - 1;
                }
            } else {
                projectile->animation_frame = projectile->launch_ticks / 2;
                if (projectile->animation_frame >= NORMAL_X_FULL_BUSTER_FRAME_COUNT) {
                    projectile->animation_frame = NORMAL_X_FULL_BUSTER_FRAME_COUNT - 1;
                }
            }
            if (projectile->launch_ticks >= NORMAL_X_PROJECTILE_LAUNCH_TICKS) {
                projectile->launched = 1;
            }
            normal_x_projectile_place_at_muzzle(
                projectile, player_x_fp, player_y_fp,
                projectile->facing_left);
            continue;
        }

        projectile->effect_ticks += (int)elapsed_vblanks;
        if (projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW) {
            projectile->animation_frame = 3;
        } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID) {
            projectile->animation_ticks += (int)elapsed_vblanks;
            projectile->animation_frame =
                (projectile->animation_ticks / NORMAL_X_MID_PROJECTILE_FRAME_TICKS) %
                NORMAL_X_MID_BUSTER_FRAME_COUNT;
        } else {
            projectile->animation_ticks += (int)elapsed_vblanks;
            projectile->animation_frame =
                (projectile->animation_ticks / NORMAL_X_FULL_PROJECTILE_FRAME_TICKS) %
                NORMAL_X_FULL_BUSTER_FRAME_COUNT;
        }
        projectile->x_fp += projectile->velocity_x_fp * (int)elapsed_vblanks;
        int screen_x = projectile->x_fp / PHYSICS_ONE - camera_world_x;
        if (screen_x + NORMAL_X_BUSTER_FRAME_WIDTH < 0 || screen_x > 320) {
            projectile->active = 0;
        }
    }
}

static bool submit_player_sprite_full_with_order(
    render_queue_t *queue, const render_queue_order_t *order,
    sprite_t *sprite, int draw_x, int draw_y, int flip_x);

static void draw_normal_x_projectiles(
    render_queue_t *queue,
    const NormalXBusterProjectile *projectiles,
    sprite_t *const *low_frames,
    sprite_t *const *mid_projectile_frames,
    sprite_t *const *mid_muzzle_frames,
    sprite_t *const *full_projectile_frames,
    sprite_t *const *full_ring_frames,
    int camera_world_x, int camera_world_y)
{
    for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
        const NormalXBusterProjectile *projectile = &projectiles[i];
        sprite_t *frame = NULL;
        if (!projectile->active) {
            continue;
        }

        if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID &&
            !projectile->launched && mid_muzzle_frames) {
            int muzzle_frame = projectile->launch_ticks;
            if (muzzle_frame >= NORMAL_X_MID_MUZZLE_TICKS) {
                muzzle_frame = NORMAL_X_MID_MUZZLE_TICKS - 1;
            }
            sprite_t *muzzle = mid_muzzle_frames[muzzle_frame];
            if (muzzle) {
                submit_player_sprite_full_with_order(
                    queue,
                    &(render_queue_order_t){
                        .group = 0,
                        .priority = 2,
                        .fixed_ot_slot = -1,
                        .object_id = (uint16_t)i,
                        .piece_serial = 0,
                        .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
                    },
                    muzzle,
                    projectile->effect_x_fp / PHYSICS_ONE - camera_world_x - 16,
                    projectile->effect_y_fp / PHYSICS_ONE - camera_world_y - 16,
                    projectile->facing_left);
            }
        } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL &&
                   projectile->effect_ticks < NORMAL_X_FULL_RING_TICKS &&
                   full_ring_frames) {
            int ring_frame = projectile->effect_ticks / NORMAL_X_FULL_RING_FRAME_TICKS;
            if (ring_frame >= NORMAL_X_FULL_RING_FRAME_COUNT) {
                ring_frame = NORMAL_X_FULL_RING_FRAME_COUNT - 1;
            }
            sprite_t *ring = full_ring_frames[ring_frame];
            if (ring) {
                submit_player_sprite_full_with_order(
                    queue,
                    &(render_queue_order_t){
                        .group = 0,
                        .priority = 2,
                        .fixed_ot_slot = -1,
                        .object_id = (uint16_t)i,
                        .piece_serial = 0,
                        .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
                    },
                    ring,
                    projectile->effect_x_fp / PHYSICS_ONE - camera_world_x - 32,
                    projectile->effect_y_fp / PHYSICS_ONE - camera_world_y - 40,
                    projectile->facing_left);
            }
        }

        if (projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW) {
            frame = low_frames[projectile->animation_frame];
        } else if (projectile->effect == NORMAL_X_BUSTER_EFFECT_MID) {
            frame = mid_projectile_frames[projectile->animation_frame];
        } else {
            frame = full_projectile_frames[projectile->animation_frame];
        }
        if (!frame) {
            continue;
        }
        // Frame 0x7A's extracted artwork is three pixels higher within its
        // 32x32 canvas.  Keep its visible center on the same muzzle anchor;
        // this changes only the render offset, not projectile movement.
        int frame_y = projectile->effect == NORMAL_X_BUSTER_EFFECT_FULL
            ? NORMAL_X_FULL_BUSTER_ART_CENTER_Y
            : projectile->effect == NORMAL_X_BUSTER_EFFECT_MID
                ? NORMAL_X_BUSTER_ART_CENTER_Y
                : normal_x_buster_art_center_y[projectile->animation_frame];
        // The extracted green projectile art is authored in the opposite
        // horizontal orientation from the existing low-charge frames.  Keep
        // the low-charge flip unchanged, but invert only the mid/full shot
        // projectile draw so it points along X's firing direction.
        int projectile_flip_x = projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW
            ? projectile->facing_left : !projectile->facing_left;
        submit_player_sprite_full_with_order(
            queue,
            &(render_queue_order_t){
                .group = 0,
                .priority = 2,
                .fixed_ot_slot = -1,
                .object_id = (uint16_t)i,
                .piece_serial = 1,
                .category = RENDER_QUEUE_CATEGORY_PROJECTILE,
            },
            frame,
            projectile->x_fp / PHYSICS_ONE - camera_world_x,
            projectile->y_fp / PHYSICS_ONE - camera_world_y +
                NORMAL_X_BUSTER_ART_CENTER_Y - frame_y,
            projectile_flip_x);
    }
}

static void draw_stage_combat_effects(
    const combat_effect_system_t *effects,
    sprite_t *const *blast_frames,
    sprite_t *const *smoke_frames,
    int camera_world_x, int camera_world_y)
{
    combat_effect_draw_item_t draw_items[COMBAT_EFFECT_CAPACITY];
    size_t draw_count;
    bool any = false;
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
    uint32_t diagnostic_active = 0;
    uint32_t diagnostic_submitted = 0;
#endif

    if (!effects || !blast_frames || !smoke_frames) {
        return;
    }
    draw_count = combat_effects_build_render_list(
        effects, draw_items, COMBAT_EFFECT_CAPACITY);
    for (size_t index = 0; index < draw_count; index++) {
        const combat_effect_draw_item_t *item = &draw_items[index];
        sprite_t *sprite;
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        diagnostic_active++;
#endif
        sprite = item->kind == COMBAT_EFFECT_KIND_BLAST
            ? blast_frames[item->frame_id]
            : smoke_frames[item->variant == 0 ? item->frame_id - 0x12 :
                          7 + item->frame_id - 0x19];
        if (!sprite) {
            continue;
        }
        if (!any) {
            rdpq_set_mode_standard();
            /* ST00_00 leaves the stage in CI4/TLUT_RGBA16 mode.  The
             * extracted effect sprites are RGBA32; establish the non-indexed
             * state before issuing the draw, even though sprite_blit also
             * derives this from the sprite format. */
            rdpq_mode_tlut(TLUT_NONE);
            rdpq_mode_alphacompare(1);
            any = true;
        }
        /* The extracted 64x64 canvas keeps the PS1 object origin at (32,32).
         * The effect position remains world-space until this final draw. */
        rdpq_sprite_blit(sprite,
                         item->world_x - camera_world_x - 32,
                         item->world_y - camera_world_y - 32,
                         NULL);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        diagnostic_submitted++;
#endif
    }
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
    if (diagnostic_active != 0) {
        debugf("core effect draw: active=%u submitted=%u camera=(%d,%d)\n",
               (unsigned)diagnostic_active,
               (unsigned)diagnostic_submitted,
               camera_world_x, camera_world_y);
    }
#endif
}

static void draw_stage_core_damage_flash(
    const stage_objects_t *objects, stage_renderer_t *renderer)
{
    if (!objects || !renderer) {
        return;
    }
    for (int index = 0; index < ST00_DESTRUCTIBLE_CORE_COUNT; index++) {
        const stage_destructible_core_t *core =
            stage_objects_core(objects, index);
        if (!core || core->state != STAGE_CORE_INTACT ||
            core->feedback_ticks == 0 || core->flash_palette_phase == 0) {
            continue;
        }
        /* These are the exact layer-0 panel tile regions replaced by the
         * corresponding PS1 core object. The combat box is intentionally
         * narrower and is not a visual bound. */
        stage_flash_target_t target = {
            .world_x = (int16_t)(core->world_x -
                                 (core->subtype == 0 ? 0x30 : 0x48)),
            .world_y = (int16_t)(core->world_y -
                                 (core->subtype == 0 ? 0x48 : 0x68)),
            .width = (uint16_t)(core->subtype == 0 ? 80 : 96),
            .height = (uint16_t)(core->subtype == 0 ? 160 : 144),
            .layer = 0,
        };
        stage_renderer_draw_silhouette_target(renderer, &target);
    }
}

// Visible-pixel bounds for each pose in assets/X/idle/idle sheet/X idle.png.
static const SpriteRect idle_frame_rects[IDLE_FRAME_COUNT] = {
    {   0, 2, 35, 45 },
    {  49, 3, 35, 44 },
    {  98, 2, 35, 45 },
    { 147, 1, 35, 46 },
    { 198, 2, 35, 45 },
    { 247, 3, 35, 44 },
    { 296, 3, 35, 44 },
    { 345, 3, 35, 44 },
    { 394, 2, 35, 45 },
    { 443, 1, 35, 46 },
};

// Legacy walk-atlas crops retained as a fallback if the dash atlas is missing.
static const SpriteRect walk_frame_rects[WALK_FRAME_COUNT] = {
    {   1, 6, 33, 45 },
    {  51, 5, 31, 46 },
    {  85, 4, 32, 46 },
    { 119, 0, 40, 49 },
    { 168, 6, 48, 43 },
    { 267, 6, 39, 44 },
    { 267, 6, 39, 44 },
    { 341, 4, 27, 46 },
    { 372, 4, 35, 45 },
    { 409, 5, 40, 45 },
    { 453, 6, 42, 44 },
    { 505, 7, 42, 44 },
    { 566, 6, 38, 45 },
    { 611, 5, 32, 46 },
    { 654, 4, 27, 47 },
};

// Tight alpha bounds in the row-major 3x3 Normal X dash atlas.
static const SpriteRect dash_frame_rects[DASH_FRAME_COUNT] = {
    { 15,  18, 34, 42 }, { 72,  24, 47, 36 }, { 133, 29, 53, 31 },
    {  5,  93, 53, 31 }, { 67,  93, 57, 31 }, { 141, 81, 38, 43 },
    { 17, 144, 30, 44 }, { 75, 145, 41, 43 }, { 143,145, 34, 43 },
};

// PS1 animation 0x10's available atlas startup poses: frames 67, 69, 69.
static const int dash_start_frames[] = { 0, 1, 1 };
static const int dash_start_durations[] = { 2, 1, 1 };
static const int dash_loop_frames[] = { 2, 4, 3 };
static const int dash_loop_durations[] = { 1, 1, 1 };
// PS1 animation 0x11 dash-end frames 77,79,81,83.
static const int dash_end_frames[] = { 5, 6, 7, 8 };
static const int dash_end_durations[] = { 3, 2, 7, 5 };
#define DASH_START_LEN ((int)(sizeof(dash_start_frames) / sizeof(dash_start_frames[0])))
#define DASH_LOOP_LEN ((int)(sizeof(dash_loop_frames) / sizeof(dash_loop_frames[0])))
#define DASH_END_LEN ((int)(sizeof(dash_end_frames) / sizeof(dash_end_frames[0])))

static const int walk_frame_sequence[WALK_ANIMATION_STEP_COUNT] = {
    0, 1, 2, 3, 4, 5, 6, 7,
    8, 9, 10, 11, 12, 13, 14, 15
};

static const int walk_frame_durations[WALK_ANIMATION_STEP_COUNT] = {
    2, 2,                 // Experimental starting poses
    2, 2, 2, 3, 2, 2, 3, // PS1 walking loop
    2, 2, 2, 3, 2, 2, 3
};

// Tight alpha bounds for sheet poses 3-16, preserving the existing PS1 order.
// The source sheet is a 4x4 grid with 54x55 cell pitch; the pose 4 rect also
// retains its isolated source pixel above the character.
static const SpriteRect normal_x_walk_sheet_rects[WALK_ANIMATION_STEP_COUNT] = {
    {   0,   0, 32, 46 }, // frame 0
    {  54,   0, 32, 46 }, // frame 1
    { 108,   0, 32, 46 }, // frame 2
    { 162,   0, 40, 49 }, // frame 3
    {   0,  55, 48, 43 }, // frame 4
    {  54,  55, 48, 43 }, // frame 5
    { 108,  55, 39, 44 }, // frame 6
    { 162,  55, 30, 45 }, // frame 7
    {   0, 110, 27, 46 }, // frame 8
    {  54, 110, 35, 45 }, // frame 9
    { 108, 110, 40, 45 }, // frame 10
    { 162, 110, 42, 44 }, // frame 11
    {   0, 165, 42, 44 }, // frame 12
    {  54, 165, 38, 45 }, // frame 13
    { 108, 165, 32, 46 }, // frame 14
    { 162, 165, 27, 47 }, // frame 15
};

// Normal X PS1 walking-while-shooting frames.  The frame IDs are kept
// explicit because they are PS1 AnimationStep frame IDs, not local pose
// indices.  The startup's final frame-004 entry is a terminal transition
// marker, not an additional visible hold.
static const int normal_x_walk_shoot_source_frame_ids[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
    2, 4, 6, 8, 10, 12, 14, 16,
    18, 20, 22, 24, 26, 28, 30, 32,
};
// Crop bounds measured from the RGBA source copies.  These are kept separate
// from the player anchor because the extracted sprites retain frame-specific
// transparent margins.
static const SpriteRect normal_x_walk_shoot_visible_rects[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
    { 0, 3, 45, 45 },  // 002
    { 0, 2, 44, 46 },  // 004
    { 1, 2, 54, 43 },  // 006
    { 0, 3, 53, 43 },  // 008
    { 0, 1, 48, 44 },  // 010
    { 0, 0, 43, 45 },  // 012
    { 1, 1, 39, 46 },  // 014
    { 0, 1, 46, 45 },  // 016
    { 0, 0, 49, 45 },  // 018
    { 0, 4, 53, 44 },  // 020
    { 0, 1, 52, 44 },  // 022
    { 0, 1, 50, 45 },  // 024
    { 0, 1, 44, 46 },  // 026
    { 0, 1, 41, 47 },  // 028
    { 1, 1, 45, 46 },  // 030
    { 3, 1, 50, 44 },  // 032
};
// Provisional torso-proxy anchors measured from the existing organized PNG
// artwork. Values are relative to player_x/player_y and intentionally do not
// depend on each frame's alpha bounds.
static const int normal_x_walk_shoot_anchor_x[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
    2,  2,  0,  2,  1,  2,  1, -1,
   -1,  0, -1, -1,  0,  0,  0, -4,
};
static const int normal_x_walk_shoot_anchor_y[
    NORMAL_X_WALK_SHOOT_FRAME_COUNT
] = {
   -1, -1, -2, -2, -2,  2,  2,  0,
    2,  0,  1,  1,  3,  0, -1, -2,
};
static const int normal_x_walk_shoot_start_frame_indices[3] = { 0, 1, 1 };
static const int normal_x_walk_shoot_start_durations[3] = { 3, 3, 96 };
static const int normal_x_walk_shoot_loop_frame_indices[14] = {
    14, 15, 2, 3, 4, 5, 6,
    7,  8,  9, 10, 11, 12, 13,
};
static const int normal_x_walk_shoot_loop_durations[14] = {
    2, 2, 2, 3, 2, 2, 3,
    2, 2, 2, 3, 2, 2, 3,
};

// Coordinates refer to assets/MMX4 X.png; subtract JUMP_FALL_ATLAS_SOURCE_Y
// when blitting from the cropped runtime atlas.
static const SpriteRect jump_frame_rects[JUMP_FRAME_COUNT] = {
    {   4, 572, 25, 48 },
    {  39, 565, 23, 51 },
    {  81, 565, 23, 53 },
    { 124, 561, 23, 57 },
};

static const SpriteRect fall_frame_rects[FALL_FRAME_COUNT] = {
    { 157, 556, 27, 53 },
    { 197, 557, 34, 50 },
    { 236, 565, 32, 52 },
    { 277, 566, 29, 54 },
};

// Visible-pixel bounds from the seven poses in the Normal X idle-shoot sheet.
// The sheet lays poses 1-4 across the top, then poses 7-5 across the bottom.
static const SpriteRect shoot_frame_rects[SHOOT_FRAME_COUNT] = {
    {  15, 15, 34, 45 }, // idle_01
    {  77, 16, 38, 44 }, // idle_02
    { 139, 16, 41, 44 }, // idle_03
    { 204, 16, 40, 44 }, // idle_04
    { 143, 79, 34, 45 }, // idle_07
    {  77, 80, 38, 44 }, // idle_06
    {  11, 80, 41, 44 }, // idle_05
};

// Standing normal Buster fire uses the fixed idle_04 firing pose.  Projectile
// animation is separate and must not drive the body/hand pose.
static const int shoot_seq[] = { 3 };
static const int shoot_seq_ticks[] = { SHOOT_ATTACK_POSE_TICKS };
static const int partial_shoot_seq_ticks[] = { 2, 3, 12, 4, 96 };
static const int full_shoot_seq_ticks[] = { 2, 5, 3, 8, 7, 5, 96 };
// Partial follows the five-step Normal X shot sequence. Full follows the
// seven-step PS1 animation 0x5B using the prepared sheet's crop anchors.
static const int partial_shoot_frame_indices[5] = { 3, 2, 3, 1, 0 };
// PS1 Normal X animation 0x5B mapped by pose to cells in the prepared 4x4
// full-charge sheet. Each 48x48 cell uses a centered bottom origin.
static const ChargedShotFrame full_shoot_frames[FULL_CHARGE_FRAME_COUNT] = {
    { {   0,  0, 48, 48 }, 24, 48 }, // frame 85: cell 0
    { {  48,  0, 48, 48 }, 24, 48 }, // frame 86: cell 1
    { { 144, 48, 48, 48 }, 24, 48 }, // frame 88: cell 7
    { {   0, 96, 48, 48 }, 24, 48 }, // frame 89: cell 8
    { {  48, 96, 48, 48 }, 24, 48 }, // frame 90: cell 9
    { {  96, 96, 48, 48 }, 24, 48 }, // frame 91: cell 10
    { { 144, 96, 48, 48 }, 24, 48 }, // frame 92: cell 11
};
#define NORMAL_SHOOT_SEQ_LEN ((int)(sizeof(shoot_seq) / sizeof(shoot_seq[0])))
#define PARTIAL_SHOOT_SEQ_LEN ((int)(sizeof(partial_shoot_seq_ticks) / sizeof(partial_shoot_seq_ticks[0])))

// Zero PS1 animation 0x00 (D_8011A2F8); step 11 loops to step 1.
static const int zero_idle_frame_indices[ZERO_IDLE_STEP_COUNT] = {
    0, 1, 2, 3, 0, 1, 2, 3, 0, 4, 5, 4,
};
static const int zero_idle_frame_durations[ZERO_IDLE_STEP_COUNT] = {
    21, 12, 42, 12, 54, 12, 42, 12, 24, 3, 3, 3,
};

// PL01 animation IDs and durations from output/character_asset_extraction.
// Negative relative_step terminal rows are state transitions, not visible holds.
static const int zero_walk_start_frames[] = { 3, 4 };
static const int zero_walk_start_durations[] = { 3, 3 };
static const int zero_walk_frames[] = { 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
static const int zero_walk_durations[] = { 2, 3, 2, 2, 2, 3, 2, 2, 3, 2, 2, 2, 3, 2 };
static const int zero_jump_frames[] = { 21, 22, 23, 22, 23 };
static const int zero_jump_durations[] = { 1, 4, 3, 4, 3 };
static const int zero_fall_frames[] = { 24, 25, 26, 27, 28, 29, 30, 31, 32 };
static const int zero_fall_durations[] = { 3, 3, 3, 3, 3, 4, 3, 4, 3 };
static const int zero_land_frames[] = { 33, 34 };
static const int zero_land_durations[] = { 4, 5 };
static const int zero_settle_frames[] = { 5, 6 };
static const int zero_settle_durations[] = { 4, 4 };

// Zero PS1 ground dash animations 0x10 and 0x11 (D_8011A454/ D_8011A480).
static const int zero_dash_start_loop_frames[] = {
    3, 4, 44, 45, 45, 46, 47, 48, 46, 47, 48,
};
static const int zero_dash_start_loop_durations[] = {
    1, 1, 2, 1, 1, 2, 2, 2, 2, 2, 2,
};
static const int zero_dash_end_frames[] = { 49, 50, 51, 52 };
static const int zero_dash_end_durations[] = { 3, 2, 7, 5 };

typedef struct {
    int min_x;
    int min_y;
    int max_x;
    int max_y;
} ZeroDashFrameBounds;

// PS1-relative canvas_bounds for extracted frames 44-52. The player anchor
// convention is (24,40) on Zero's existing 64x64 movement canvas.
static const ZeroDashFrameBounds zero_dash_frame_bounds[] = {
    {-20, -24, 28, 28}, {-33, -32, 31, 32}, {-32, -26, 32, 26},
    {-32, -26, 32, 26}, {-32, -26, 32, 26}, {-20, -24, 28, 24},
    {-26, -24, 22, 24}, {-23, -22, 25, 26}, {-24, -22, 24, 26},
};

static void zero_animation_sequence(int animation_id, const int **frames,
                                   const int **durations, int *count) {
    switch (animation_id) {
        case 0x07: *frames = zero_walk_start_frames; *durations = zero_walk_start_durations; *count = 2; break;
        case 0x08: *frames = zero_walk_frames; *durations = zero_walk_durations; *count = 14; break;
        case 0x0A: *frames = zero_jump_frames; *durations = zero_jump_durations; *count = 5; break;
        case 0x0B: *frames = zero_fall_frames; *durations = zero_fall_durations; *count = 9; break;
        case 0x0C: *frames = zero_land_frames; *durations = zero_land_durations; *count = 2; break;
        case 0x09: *frames = zero_settle_frames; *durations = zero_settle_durations; *count = 2; break;
        default: *frames = NULL; *durations = NULL; *count = 0; break;
    }
}

#define ZERO_SABER_ANIMATION_COUNT 3
#define ZERO_SABER_MAX_PLAYER_STEPS 19
#define ZERO_SABER_MAX_WEAPON_STEPS 13
#define ZERO_SABER_CANVAS_WIDTH 256
#define ZERO_SABER_CANVAS_HEIGHT 96
#define ZERO_SABER_CANVAS_ORIGIN_X 128
#define ZERO_SABER_CANVAS_ORIGIN_Y 40
#define ZERO_SABER_BASE_CANVAS_ORIGIN_X 24

static const int zero_saber_animation_ids[ZERO_SABER_ANIMATION_COUNT] = {
    0x58, 0x59, 0x5A,
};
static const int zero_saber_player_step_counts[ZERO_SABER_ANIMATION_COUNT] = {
    18, 17, 19,
};
static const int zero_saber_weapon_animation_ids[ZERO_SABER_ANIMATION_COUNT] = {
    0x70, 0x71, 0x72,
};
static const int zero_saber_weapon_step_counts[ZERO_SABER_ANIMATION_COUNT] = {
    10, 12, 13,
};

// PL01 D_8011A898, D_8011A8E0, and D_8011A924.
static const int zero_saber_58_durations[18] = {
    1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 4, 2, 2, 2, 4, 6, 4, 96,
};
static const uint8_t zero_saber_58_events[18] = {
    0, 0, 0x80, 0, 0, 0, 0, 0x20, 0x20, 0x20, 0x20, 0,
    0x40, 0x40, 0x40, 0x40, 0x40, 0x40,
};
static const int zero_saber_59_durations[17] = {
    2, 1, 2, 2, 1, 2, 2, 2, 2, 3, 4, 2, 2, 4, 6, 4, 96,
};
static const uint8_t zero_saber_59_events[17] = {
    0, 0, 0, 0, 0, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0,
    0x40, 0x40, 0x40, 0x40, 0x40,
};
static const int zero_saber_5a_durations[19] = {
    1, 1, 1, 1, 2, 1, 1, 1, 2, 2, 3, 4, 6, 4, 2, 4, 6, 4, 96,
};
static const uint8_t zero_saber_5a_events[19] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x40, 0x40, 0x40,
    0x40, 0x40, 0x40,
};
static const int zero_saber_weapon_70_durations[10] = {
    1, 1, 1, 1, 2, 2, 2, 3, 4, 96,
};
static const int zero_saber_weapon_71_durations[12] = {
    2, 1, 2, 2, 1, 2, 2, 2, 2, 3, 4, 96,
};
static const int zero_saber_weapon_72_durations[13] = {
    1, 1, 1, 1, 2, 1, 1, 1, 2, 2, 3, 4, 96,
};

static void zero_saber_player_timing(int animation_index, const int **durations,
                                     const uint8_t **events, int *count) {
    switch (animation_index) {
        case 0: *durations = zero_saber_58_durations; *events = zero_saber_58_events; *count = 18; break;
        case 1: *durations = zero_saber_59_durations; *events = zero_saber_59_events; *count = 17; break;
        default: *durations = zero_saber_5a_durations; *events = zero_saber_5a_events; *count = 19; break;
    }
}

static void zero_saber_weapon_timing(int animation_index, const int **durations,
                                     int *count) {
    switch (animation_index) {
        case 0: *durations = zero_saber_weapon_70_durations; *count = 10; break;
        case 1: *durations = zero_saber_weapon_71_durations; *count = 12; break;
        default: *durations = zero_saber_weapon_72_durations; *count = 13; break;
    }
}


// Fourth Armor frame indices and durations come from the generated atlas manifest.
// The validated PL00 metadata contains all 14 standard-idle pose records, but
// the current runtime schedule deliberately visits only 0..8, 12, and 13.
// Entry 9 (legacy frame 116) and records 10/11 remain unscheduled here, along
// with dash poses 58, 59, 61, and 62; the animation timing is unchanged.
static const int fourth_idle_frames[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 13 };
// Keep the omitted records' 5+4 source ticks on the last available blink pose
// instead of shortening the idle loop by nine ticks.
static const int fourth_idle_durations[] = { 11, 13, 11, 13, 11, 13, 11, 13, 11, 11, 13 };
static const int fourth_walk_frames[] = {
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43,
};
static const int fourth_walk_durations[] = { 2, 2, 2, 3, 2, 2, 3, 2, 2, 2, 3, 2, 2, 3 };
static const int fourth_jump_frames[] = { 44, 45, 46, 47 };
static const int fourth_jump_durations[] = { 2, 4, 6, 96 };
static const int fourth_fall_frames[] = { 48, 49, 50, 51 };
static const int fourth_fall_durations[] = { 4, 4, 4, 96 };
// Slots 52..62 are the complete source AnimationStep sequence for 0x10:
// 1, 3, 67, 69, 69, 71, 75, 73, 71, 75, 73. The source's final
// relative_step=-2 repeats source steps 8..10, which are slots 60..62.
static const int fourth_dash_start_frames[] = {
    52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62,
};
static const int fourth_dash_start_durations[] = {
    1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
};
static const int fourth_dash_loop_frames[] = { 60, 61, 62 };
static const int fourth_dash_loop_durations[] = { 1, 1, 1 };
static const int fourth_dash_end_frames[] = { 63, 64, 65, 66, 67 };
static const int fourth_dash_end_durations[] = { 3, 2, 7, 5, 96 };
// Fourth Armor Buster sequences use the existing manifest's global step IDs.
static const int fourth_buster_58_frames[] = { 68, 69, 70, 71, 72 };
static const int fourth_buster_58_durations[] = { 2, 4, 6, 4, 96 };
static const int fourth_buster_5a_frames[] = { 76, 77, 78, 79, 80 };
static const int fourth_buster_5a_durations[] = { 2, 3, 12, 4, 96 };
static const int fourth_buster_5b_frames[] = { 81, 82, 83, 84, 85, 86, 87 };
static const int fourth_buster_5b_durations[] = { 2, 5, 3, 8, 7, 5, 96 };
static const int fourth_buster_58_source_frames[] = { 85, 86, 85, 87, 92 };
static const int fourth_buster_5a_source_frames[] = { 85, 86, 85, 87, 92 };
static const int fourth_buster_5b_source_frames[] = { 85, 86, 88, 89, 90, 91, 92 };

// Supplied Fourth Armor shooting canvases. These are complete pose images,
// separate from Normal X assets and from the legacy split Buster components.
// The atlas frame table below supplies the original canvas dimensions/origin.
static sprite_t *fourth_buster_58_shooting_sprites[5];
static sprite_t *fourth_buster_5a_shooting_sprites[5];
static sprite_t *fourth_buster_5b_shooting_sprites[7];

/* The supplied shooting sprites are complete tight-cropped canvases. Their
 * native dimensions and origins come from the verified frame metadata; they
 * do not depend on the unavailable 88-entry complete-atlas compatibility
 * table. */
static const FourthArmorAtlasFrame fourth_buster_shooting_frame_metadata[8] = {
    { 0, 0, 48, 48, 27, 25, 1 }, /* frame 85 */
    { 0, 0, 48, 48, 27, 25, 1 }, /* frame 86 */
    { 0, 0, 48, 48, 27, 25, 1 }, /* frame 87 */
    { 0, 0, 49, 51, 26, 28, 1 }, /* frame 88 */
    { 0, 0, 49, 51, 25, 28, 1 }, /* frame 89 */
    { 0, 0, 48, 56, 26, 33, 1 }, /* frame 90 */
    { 0, 0, 48, 48, 26, 25, 1 }, /* frame 91 */
    { 0, 0, 48, 48, 26, 25, 1 }, /* frame 92 */
};

static sprite_t *fourth_buster_shooting_sprite(int animation, int step)
{
    if (animation == 0x58 && step >= 0 && step < 5) {
        return fourth_buster_58_shooting_sprites[step];
    }
    if (animation == 0x5A && step >= 0 && step < 5) {
        return fourth_buster_5a_shooting_sprites[step];
    }
    if (animation == 0x5B && step >= 0 && step < 7) {
        return fourth_buster_5b_shooting_sprites[step];
    }
    return NULL;
}

static const FourthArmorAtlasFrame *fourth_buster_shooting_atlas_frame(
    int animation, int step)
{
    int source_frame = -1;
    if (animation == 0x58 && step >= 0 && step < 5) {
        source_frame = fourth_buster_58_source_frames[step];
    } else if (animation == 0x5A && step >= 0 && step < 5) {
        source_frame = fourth_buster_5a_source_frames[step];
    } else if (animation == 0x5B && step >= 0 && step < 7) {
        source_frame = fourth_buster_5b_source_frames[step];
    }
    if (source_frame < 85 || source_frame > 92) {
        return NULL;
    }
    return &fourth_buster_shooting_frame_metadata[source_frame - 85];
}

static int load_frames(sprite_t **frames, int frame_count, const char *animation) {
    int loaded_count = 0;

    for (int i = 0; i < frame_count; i++) {
        char path[48];
        snprintf(path, sizeof(path), "rom:/X/%s/%s %02d.sprite",
                 animation, animation, i + 1);
        sprite_t *frame = sprite_load(path);
        if (!frame) {
            continue;
        }
        frames[loaded_count++] = frame;
    }

    return loaded_count;
}

// Helper to draw one sprite sheet crop using alpha transparency.
static void blit_sprite_crop(sprite_t *sheet, const SpriteRect *rect,
                             int src_y_offset, int draw_x, int draw_y, int flip_x) {
    if (!sheet || !rect) return;
    rdpq_set_mode_standard();
    /* Wall atlases are indexed CI4/CI8 sprites.  Use the sprite-aware blit so
     * the atlas CLUT and its transparent palette entry are uploaded and
     * selected for every crop, just as they are for the working Zero path. */
    rdpq_mode_alphacompare(1);
    rdpq_sprite_blit(sheet, draw_x, draw_y, &(rdpq_blitparms_t){
        .s0     = rect->x,
        .t0     = rect->y - src_y_offset,
        .width  = rect->width,
        .height = rect->height,
        .flip_x = flip_x,
    });
}

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
static int fourth_component_diagnostic_active;
static uint32_t fourth_component_diagnostic_submitted;
static uint32_t fourth_component_diagnostic_immediate;
static uint32_t fourth_component_diagnostic_emitted;

static void draw_fourth_component_diagnostic(
    render_queue_t *queue, const CharacterSpriteSet *set, sprite_t *atlas,
    const SpritePoseDef *pose, int pose_component_index, int ground_x,
    int ground_y, int facing_left)
{
    if (!set || !atlas || !pose || !pose->components ||
        pose_component_index < 0 ||
        pose_component_index >= pose->component_count) {
        debugf("fourth component diagnostic: invalid pose/component\n");
        return;
    }

    const SpritePoseComponentDef *pose_component =
        &pose->components[pose_component_index];
    if (pose_component->component_id >= set->component_count) {
        debugf("fourth component diagnostic: invalid component id %u\n",
               (unsigned)pose_component->component_id);
        return;
    }

    const SpriteComponentDef *component =
        &set->components[pose_component->component_id];
    if (!component->width || !component->height) {
        debugf("fourth component diagnostic: empty component\n");
        return;
    }

    int anchor_x = ground_x + set->ground_pivot_offset_x;
    int draw_x = facing_left
        ? anchor_x + pose_component->screen_relative_x
        : anchor_x - pose_component->screen_relative_x - component->width;
    int draw_y = ground_y + set->ground_pivot_offset_y +
                 pose_component->screen_relative_y;
    int flip_x = pose_component->horizontal_flip ^ !facing_left;
    SpriteRect source_rect = {
        component->atlas_x,
        component->atlas_y,
        component->width,
        component->height,
    };

    debugf("fourth component diagnostic: mode=%d sprite=%p pose_component=%d "
           "component_id=%u source=(%d,%d,%d,%d) dest=(%d,%d) flip=%d\n",
           FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE, (void *)atlas,
           pose_component_index, (unsigned)pose_component->component_id,
           source_rect.x, source_rect.y, source_rect.width,
           source_rect.height, draw_x, draw_y, flip_x);

    if (FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE == 2) {
        blit_sprite_crop(atlas, &source_rect, 0, draw_x, draw_y, flip_x);
        fourth_component_diagnostic_immediate++;
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };
    render_queue_rect_t source = {
        source_rect.x,
        source_rect.y,
        source_rect.width,
        source_rect.height,
    };
    if (render_queue_submit_cropped_sprite(
            queue, &order, atlas, &source, draw_x, draw_y, flip_x)) {
        fourth_component_diagnostic_submitted++;
    } else {
        debugf("fourth component diagnostic: queue rejected; immediate fallback\n");
        blit_sprite_crop(atlas, &source_rect, 0, draw_x, draw_y, flip_x);
        fourth_component_diagnostic_immediate++;
    }
    debugf("fourth component diagnostic: queue_count=%u\n",
           (unsigned)render_queue_count(queue));
}
#endif

/*
 * The queue currently covers the standard player sprite paths. The existing
 * helper above remains the immediate fallback used by excluded special paths.
 */
static void emit_player_render_item(const render_queue_item_t *item,
                                    void *context)
{
    (void)context;

    if (!item) {
        return;
    }

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
    if (fourth_component_diagnostic_active) {
        fourth_component_diagnostic_emitted++;
        if (item->command.type == RENDER_QUEUE_COMMAND_CROPPED_SPRITE) {
            const render_queue_cropped_sprite_command_t *command =
                &item->command.data.cropped_sprite;
            debugf("fourth component diagnostic: emit=%u sprite=%p "
                   "source=(%d,%d,%d,%d) dest=(%d,%d) flip=%d\n",
                   (unsigned)fourth_component_diagnostic_emitted,
                   (void *)command->sprite, command->source.x,
                   command->source.y, command->source.width,
                   command->source.height, command->x, command->y,
                   command->flip_x);
        }
    }
#endif

#if PLAYER_RENDER_QUEUE_BUCKET_TEST
    if (item->order.object_id == 0x7E) {
        static const color_t marker_colors[] = {
            RGBA32(255, 64, 64, 255),
            RGBA32(64, 255, 64, 255),
            RGBA32(64, 128, 255, 255),
            RGBA32(255, 224, 64, 255),
            RGBA32(255, 64, 224, 255),
            RGBA32(64, 255, 224, 255),
            RGBA32(255, 160, 64, 255),
            RGBA32(224, 224, 224, 255),
        };
        int x;
        int y;
        int width;
        int height;

        if (item->command.type == RENDER_QUEUE_COMMAND_FULL_SPRITE) {
            const render_queue_full_sprite_command_t *command =
                &item->command.data.full_sprite;
            x = command->x;
            y = command->y;
            width = command->sprite ? command->sprite->width : 0;
            height = command->sprite ? command->sprite->height : 0;
        } else if (item->command.type == RENDER_QUEUE_COMMAND_CROPPED_SPRITE) {
            const render_queue_cropped_sprite_command_t *command =
                &item->command.data.cropped_sprite;
            x = command->x;
            y = command->y;
            width = command->source.width;
            height = command->source.height;
        } else {
            x = 0;
            y = 0;
            width = 0;
            height = 0;
        }

        if (width > 0 && height > 0) {
            color_t color = marker_colors[item->order.piece_serial %
                                          (sizeof(marker_colors) /
                                           sizeof(marker_colors[0]))];
            rdpq_set_mode_fill(color);
            rdpq_fill_rectangle(x, y, x + width, y + 3);
            rdpq_fill_rectangle(x, y + height - 3, x + width, y + height);
            rdpq_fill_rectangle(x, y, x + 3, y + height);
            rdpq_fill_rectangle(x + width - 3, y, x + width, y + height);
        }
    }
#endif

    if (item->command.type == RENDER_QUEUE_COMMAND_FULL_SPRITE) {
        const render_queue_full_sprite_command_t *command =
            &item->command.data.full_sprite;
        if (!command->sprite) {
            return;
        }
        rdpq_set_mode_standard();
        rdpq_mode_alphacompare(1);
        rdpq_sprite_blit(command->sprite, command->x, command->y,
                         &(rdpq_blitparms_t){
                             .flip_x = command->flip_x,
                         });
        return;
    }

    if (item->command.type == RENDER_QUEUE_COMMAND_CROPPED_SPRITE) {
        const render_queue_cropped_sprite_command_t *command =
            &item->command.data.cropped_sprite;
        SpriteRect source = {
            command->source.x,
            command->source.y,
            command->source.width,
            command->source.height,
        };
        blit_sprite_crop(command->sprite, &source, 0, command->x, command->y,
                         command->flip_x);
    }
}

static void submit_player_sprite_crop_with_order(
    render_queue_t *queue, const render_queue_order_t *order,
    sprite_t *sheet, const SpriteRect *rect, int src_y_offset,
    int draw_x, int draw_y, int flip_x)
{
    render_queue_rect_t source = {
        rect->x,
        rect->y - src_y_offset,
        rect->width,
        rect->height,
    };

    if (!render_queue_submit_cropped_sprite(
            queue, order, sheet, &source, draw_x, draw_y, flip_x)) {
        /* Preserve a visible sprite if the queue rejects this submission. */
        blit_sprite_crop(sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
}

static void queue_player_sprite_crop(
    render_queue_t *queue, sprite_t *sheet, const SpriteRect *rect,
    int src_y_offset, int draw_x, int draw_y, int flip_x)
{
    if (!sheet || !rect) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };
    submit_player_sprite_crop_with_order(
        queue, &order, sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
}

static void queue_normal_x_sprite_crop(
    render_queue_t *queue, sprite_t *sheet, const SpriteRect *rect,
    int src_y_offset, int draw_x, int draw_y, int flip_x)
{
    if (!sheet || !rect) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };
    submit_player_sprite_crop_with_order(
        queue, &order, sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
}

static bool submit_player_sprite_full_with_order(
    render_queue_t *queue, const render_queue_order_t *order,
    sprite_t *sprite, int draw_x, int draw_y, int flip_x)
{
    if (!render_queue_submit_full_sprite(
            queue, order, sprite, draw_x, draw_y, flip_x)) {
        /* Preserve a visible sprite if the queue rejects this submission. */
        if (sprite) {
            rdpq_set_mode_standard();
            rdpq_mode_alphacompare(1);
            rdpq_sprite_blit(sprite, draw_x, draw_y, &(rdpq_blitparms_t){
                .flip_x = flip_x,
            });
        }
        return false;
    }
    return true;
}

static void queue_normal_x_sprite_full(
    render_queue_t *queue, sprite_t *sprite, int draw_x, int draw_y,
    int flip_x)
{
    if (!sprite) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 2,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };

    submit_player_sprite_full_with_order(
        queue, &order, sprite, draw_x, draw_y, flip_x);
}

/*
 * Zero remains on the queue's fixed-order path.  The metadata is deliberately
 * kept separate from the draw command; fixed-order mode preserves the exact
 * submission sequence used by the existing Zero renderer.
 */
static void queue_zero_sprite_full(
    render_queue_t *queue, sprite_t *sprite, int draw_x, int draw_y,
    int flip_x)
{
    if (!sprite) {
        return;
    }

    render_queue_order_t order = {
        .group = 0,
        .priority = 0,
        .fixed_ot_slot = -1,
        .object_id = 0,
        .piece_serial = 0,
        .category = RENDER_QUEUE_CATEGORY_CHARACTER,
    };

    submit_player_sprite_full_with_order(
        queue, &order, sprite, draw_x, draw_y, flip_x);
}

static render_queue_t player_render_queue;

// Draw a metadata-defined component pose around the native player ground
// pivot. The generated PL00 set records the conversion from its shared-origin
// coordinates to the existing player anchor, so this helper contains no
// pose-specific component coordinates or component-count assumptions.
static void draw_component_pose(render_queue_t *queue,
                                const CharacterSpriteSet *set,
                                sprite_t *atlas,
                                const SpritePoseDef *pose,
                                int ground_x, int ground_y,
                                int facing_left)
{
    if (!set || !atlas || !pose || !set->components || !pose->components) {
        return;
    }
    for (int i = 0; i < pose->component_count; i++) {
        const SpritePoseComponentDef *pose_component = &pose->components[i];
        if (pose_component->component_id >= set->component_count) {
            continue;
        }
        const SpriteComponentDef *component =
            &set->components[pose_component->component_id];
        if (!component->width || !component->height) {
            continue;
        }

        int anchor_x = ground_x + set->ground_pivot_offset_x;
        int draw_x = facing_left
            ? anchor_x + pose_component->screen_relative_x
            : anchor_x - pose_component->screen_relative_x - component->width;
        int draw_y = ground_y + set->ground_pivot_offset_y +
                     pose_component->screen_relative_y;
        int flip_x = pose_component->horizontal_flip ^ !facing_left;
        SpriteRect source_rect = {
            component->atlas_x,
            component->atlas_y,
            component->width,
            component->height,
        };
        queue_player_sprite_crop(queue, atlas, &source_rect, 0,
                                 draw_x, draw_y, flip_x);
    }
}

/*
 * The generated PL00 pose table is in standard-idle source-step order.
 * Keep the lookup bounded by that table so only validated idle records can
 * replace the legacy complete-atlas path. The current runtime schedule visits
 * frame IDs 0..8, 12, and 13; records 9..11 remain available here without
 * changing that schedule or its timing.
 */
static const SpritePoseDef *fourth_pl00_idle_pose_for_frame(int frame_index)
{
    if (frame_index < 0 || frame_index >= FOURTH_ARMOR_PL00_POSE_COUNT) {
        return NULL;
    }
    return &fourth_armor_pl00_sprite_set.poses[frame_index];
}

static sprite_t *fourth_armor_full_frame_sprites[
    FOURTH_ARMOR_FULL_FRAME_COUNT
];

static const FourthArmorFullFrame *fourth_full_frame_for_state(
    FourthArmorAnimation animation, int animation_step, int frame_index)
{
    if (animation == FOURTH_ANIMATION_IDLE &&
        frame_index >= 0 && frame_index < 14) {
        return &fourth_armor_full_frames[frame_index];
    }
    if (animation == FOURTH_ANIMATION_WALK &&
        animation_step >= 0 && animation_step < 14) {
        return &fourth_armor_full_frames[14 + animation_step];
    }
    if (animation == FOURTH_ANIMATION_JUMP &&
        frame_index >= 44 && frame_index <= 47) {
        return &fourth_armor_full_frames[44 + frame_index - 44];
    }
    if (animation == FOURTH_ANIMATION_FALL &&
        frame_index >= 48 && frame_index <= 51) {
        return &fourth_armor_full_frames[48 + frame_index - 48];
    }
    if (animation == FOURTH_ANIMATION_DASH &&
        frame_index >= 52 && frame_index <= 62) {
        return &fourth_armor_full_frames[28 + frame_index - 52];
    }
    if (animation == FOURTH_ANIMATION_DASH_END &&
        frame_index >= 63 && frame_index <= 67) {
        return &fourth_armor_full_frames[39 + frame_index - 63];
    }
    return NULL;
}

/* The compatibility frame table is zero-filled in this checkout. Never treat
 * a zero rectangle as a valid Fourth Armor sprite crop. */
static int fourth_armor_atlas_frame_is_valid(
    const FourthArmorAtlasFrame *frame, const sprite_t *atlas)
{
    if (!frame || !atlas || frame->width <= 0 || frame->height <= 0 ||
        frame->x < 0 || frame->y < 0) {
        return 0;
    }
    return frame->x <= atlas->width - frame->width &&
           frame->y <= atlas->height - frame->height;
}

// Helper to layer active Fourth Armor pieces over the exact same base X frame.
static void draw_fourth_armor_overlays(
    sprite_t *leg_sheet, sprite_t *body_sheet,
    sprite_t *head_sheet, sprite_t *arm_sheet,
    const FourthArmorFlags *flags, const SpriteRect *rect,
    int src_y_offset, int draw_x, int draw_y, int flip_x)
{
    if (!flags || !rect) return;

    // Order matters: legs -> body -> head -> arm so upper/front pieces layer cleanly.
    if (flags->leg && leg_sheet) {
        blit_sprite_crop(leg_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
    if (flags->body && body_sheet) {
        blit_sprite_crop(body_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
    if (flags->head && head_sheet) {
        blit_sprite_crop(head_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
    if (flags->arm && arm_sheet) {
        blit_sprite_crop(arm_sheet, rect, src_y_offset, draw_x, draw_y, flip_x);
    }
}

static void draw_fourth_buster_components(
    FourthBusterFrame *frame, int origin_x, int origin_y, int facing_left)
{
    if (!frame) return;
    for (int i = 0; i < frame->piece_count; i++) {
        FourthBusterPiece *piece = &frame->pieces[i];
        if (!piece->sprite) continue;
        int draw_x = origin_x + (facing_left ? piece->dx : -piece->dx - 16);
        int draw_y = origin_y + piece->dy;
        int flip_x = ((piece->flags & 0x40) != 0) ^ !facing_left;
        SpriteRect piece_rect = { 0, 0, 16, 16 };
        blit_sprite_crop(piece->sprite, &piece_rect, 0, draw_x, draw_y, flip_x);
    }
}

static FourthBusterFrame *find_fourth_buster_frame(int frame_id);

static FourthBusterLayerFrame *find_fourth_buster_layer_frame(int frame_id)
{
    for (int i = 0; i < 8; i++) {
        if (fourth_buster_layer_frames[i].frame_id == frame_id) {
            return &fourth_buster_layer_frames[i];
        }
    }
    return NULL;
}

static FourthBusterFrame *find_fourth_buster_frame(int frame_id)
{
    for (int i = 0; i < 8; i++) {
        if (fourth_buster_frames[i].frame_id == frame_id) {
            return &fourth_buster_frames[i];
        }
    }
    return NULL;
}

static int current_fourth_buster_source_frame(int animation, int step)
{
    if (animation == 0x5B && step >= 0 && step < 7) {
        return fourth_buster_5b_source_frames[step];
    }
    if (animation == 0x5A && step >= 0 && step < 5) {
        return fourth_buster_5a_source_frames[step];
    }
    if (animation == 0x58 && step >= 0 && step < 5) {
        return fourth_buster_58_source_frames[step];
    }
    return -1;
}

int main(void) {
    // ========================================================================
    // STAGE 2: HARDWARE INIT, ASSET LOADING, AND SHARED FRAME SIZE
    // ========================================================================
    /* Enable libdragon's emulator debug channel so one-time loader diagnostics
     * can be captured through Gopher64's ISViewer interface. */
    debug_init(DEBUG_FEATURE_LOG_EMU);
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2,
                 GAMMA_NONE, FILTERS_RESAMPLE);
    register_VI_handler(count_display_vblank);

    rdpq_init();
    joypad_init();
    dfs_init(DFS_DEFAULT_LOCATION);

    /* Keep the first visible frame independent of stage, character, combat,
     * and gameplay asset loading. The title state owns and releases its two
     * temporary sprites before this block begins. */
    uint32_t title_start_ticks = 0;
    bool title_screen_completed = title_screen_run(&title_start_ticks);
    if (title_screen_completed) {
        debugf("title: Start -> Sky Lagoon intro initialization\n");
    } else {
        debugf("title: ERROR title initialization failed; proceeding to gameplay initialization\n");
    }

    uint32_t gameplay_init_start_ticks = TICKS_READ();
    Character selected_character = (Character)MMX4_STARTUP_CHARACTER;
    startup_profile_phase_t stage_load_phase;
    startup_profile_phase_t stage_renderer_phase;
    startup_profile_phase_t normal_x_phase;
    startup_profile_phase_t fourth_armor_phase;
    startup_profile_phase_t zero_phase;
    startup_profile_phase_t combat_effect_phase;
#if !MMX4_SKIP_CI4_SUPPORT
    startup_profile_phase_t ci4_phase;
#endif
    render_queue_init(&player_render_queue, RENDER_QUEUE_FIXED_ORDER, NULL);
    combat_effect_system_t combat_effects;
    combat_effects_init(&combat_effects);

#if STAGE_LOADING_ENABLED
    stage_camera_t st00_camera;
    stage_camera_init(&st00_camera, STAGE_SUBSTAGE);
    stage_asset_t st00_stage;
    stage_objects_t st00_objects;
    stage_renderer_t st00_renderer;
#if STAGE_SUBSTAGE == 0
    stage_searchlight_t st00_searchlight;
    stage_palette_animator_t st00_palette_animator;
    bool st00_palette_animator_ready = false;
#endif
    bool st00_renderer_ready = false;
    bool st00_collision_ready = false;
    stage_objects_init(&st00_objects, 0);
    stage_asset_init(&st00_stage);
    startup_profile_begin(&stage_load_phase, "stage_load_parse");
    bool stage_asset_ready = stage_asset_load(&st00_stage);
    stage_load_phase.requested_count = 1;
    if (!stage_asset_ready) {
        stage_load_phase.failed_count = 1;
        startup_profile_report_skipped("stage_renderer_cache");
        debugf("stage: ST00_%02d_X.stg unavailable; continuing without stage data\n",
               STAGE_SUBSTAGE);
    } else {
        stage_load_phase.loaded_count = 1;
        st00_collision_ready = true;
        stage_renderer_config_t stage_config;
        stage_renderer_config_default(&stage_config);
        stage_config.world_x = st00_camera.world_x;
        stage_config.world_y = st00_camera.world_y;
#if STAGE_SUBSTAGE == 0
        stage_configure_st00_visual_layers(&stage_config);
#endif
        startup_profile_begin(&stage_renderer_phase,
                              "stage_renderer_cache");
        st00_renderer_ready = stage_renderer_init(&st00_renderer,
                                                  &st00_stage,
                                                  &stage_config);
        startup_profile_end(&stage_renderer_phase);
        if (!st00_renderer_ready) {
            debugf("stage renderer: initialization failed; continuing without background\n");
        } else {
#if STAGE_SUBSTAGE == 0
            stage_searchlight_init(&st00_searchlight);
            stage_searchlight_set_camera(&st00_searchlight,
                                         st00_camera.world_x,
                                         st00_camera.world_y);
            st00_palette_animator_ready =
                stage_palette_animator_init(&st00_palette_animator,
                                            &st00_renderer);
            if (!st00_palette_animator_ready) {
                debugf("stage palette anim: unavailable; keeping static palettes\n");
            }
#endif
        }
    }
    startup_profile_end(&stage_load_phase);
#else
    startup_profile_report_skipped("stage_load_parse");
    startup_profile_report_skipped("stage_renderer_cache");
#endif
    /* The CI4 frame-0 draw path is intentionally disabled in the active
     * renderer. Keep its source/assets intact, but do not pay its startup
     * load cost in optimized builds. The profiling baseline can restore the
     * old initialization with STARTUP_SKIP_CI4_SUPPORT=0. */
#if MMX4_SKIP_CI4_SUPPORT
    startup_profile_report_skipped("ci4_support");
#else
    startup_profile_begin(&ci4_phase, "ci4_support");
    bool ci4_ready = normal_x_ci4_frame0_init();
    ci4_phase.requested_count = 20;
    ci4_phase.loaded_count = ci4_ready ? 20 : 0;
    ci4_phase.failed_count = ci4_ready ? 0 : 1;
    startup_profile_end(&ci4_phase);
#endif

    sprite_t *walk_frames[WALK_FRAME_COUNT] = { 0 };
    sprite_t *walk_master = NULL;
    int walk_loaded_count = 0;
    sprite_t *normal_x_walk_sheet = NULL;
    int normal_x_walk_sheet_available = 0;
    sprite_t *normal_x_walk_shoot_frames[
        NORMAL_X_WALK_SHOOT_FRAME_COUNT
    ] = { 0 };
    int normal_x_walk_shoot_loaded_count = 0;
    int normal_x_walk_shoot_available = 0;
    sprite_t *idle_master = NULL;
    int idle_loaded_count = 0;
    sprite_t *jump_fall_master = NULL;
    sprite_t *shoot_master = NULL;
    sprite_t *normal_x_buster_frames[NORMAL_X_BUSTER_FRAME_COUNT] = { 0 };
    sprite_t *normal_x_mid_projectile_frames[
        NORMAL_X_MID_BUSTER_FRAME_COUNT] = { 0 };
    sprite_t *normal_x_mid_muzzle_frames[NORMAL_X_MID_MUZZLE_TICKS] = { 0 };
    sprite_t *normal_x_full_projectile_frames[
        NORMAL_X_FULL_BUSTER_FRAME_COUNT] = { 0 };
    sprite_t *normal_x_full_ring_frames[NORMAL_X_FULL_RING_FRAME_COUNT] = { 0 };
    sprite_t *stage_core_blast_frames[COMBAT_BLAST_FRAME_COUNT] = { 0 };
    sprite_t *stage_core_smoke_frames[15] = { 0 };
    sprite_t *charge_idle_master = NULL;
    sprite_t *partial_charge_master = NULL;
    sprite_t *full_charge_master = NULL;
    sprite_t *dash_master = NULL;
    sprite_t *fourth_armor_master = NULL;
    sprite_t *fourth_armor_pl00_component_atlas = NULL;
    sprite_t *zero_idle_frames[ZERO_IDLE_FRAME_COUNT] = { 0 };
    sprite_t *zero_movement_frames[ZERO_MOVEMENT_FRAME_COUNT] = { 0 };
    sprite_t *zero_movement_lower_frames[4] = { 0 };
    sprite_t *zero_dash_frames[ZERO_DASH_FRAME_COUNT] = { 0 };
    sprite_t *zero_saber_player_sprites[ZERO_SABER_ANIMATION_COUNT]
        [ZERO_SABER_MAX_PLAYER_STEPS] = { 0 };
    sprite_t *zero_saber_weapon_sprites[ZERO_SABER_ANIMATION_COUNT]
        [ZERO_SABER_MAX_WEAPON_STEPS] = { 0 };

    const bool normal_x_selected =
        !MMX4_CHARACTER_SCOPED_INIT || selected_character == CHARACTER_NORMAL_X;
    const bool zero_selected =
        !MMX4_CHARACTER_SCOPED_INIT || selected_character == CHARACTER_ZERO;

    if (normal_x_selected) {
        startup_profile_begin(&normal_x_phase, "normal_x_resources");
    } else {
        startup_profile_report_skipped("normal_x_resources");
    }

    // Retain the legacy walk sheet for dash rendering. Normal walking uses
    // the packed Normal X sheet below.
    if (normal_x_selected) {
        walk_master = sprite_load("rom:/X/walk/walk-sheet.sprite");
        walk_loaded_count = walk_master ? WALK_FRAME_COUNT : 0;
        if (!walk_master) {
            walk_loaded_count = load_frames(walk_frames, WALK_FRAME_COUNT, "walk");
        }

        normal_x_walk_sheet = sprite_load(
            "rom:/X/Normal X/walk animation/walk_sheet.sprite");
        normal_x_walk_sheet_available = normal_x_walk_sheet &&
            normal_x_walk_sheet->width == NORMAL_X_WALK_SHEET_WIDTH &&
            normal_x_walk_sheet->height == NORMAL_X_WALK_SHEET_HEIGHT;

        // Walking-while-shooting uses the extracted transparent frame copies
        // as explicit sprites. Do not load the labeled contact sheet.
        for (int i = 0; i < NORMAL_X_WALK_SHOOT_FRAME_COUNT; i++) {
            char path[64];
            snprintf(path, sizeof(path),
                     "rom:/X/Normal X/walk shoot/frame_%03d.sprite",
                     normal_x_walk_shoot_source_frame_ids[i]);
            normal_x_walk_shoot_frames[i] = sprite_load(path);
            if (normal_x_walk_shoot_frames[i]) {
                normal_x_walk_shoot_loaded_count++;
            }
        }
        normal_x_walk_shoot_available =
            normal_x_walk_shoot_loaded_count ==
                NORMAL_X_WALK_SHOOT_FRAME_COUNT;

        idle_master = sprite_load("rom:/X/idle/idle-sheet.sprite");
        idle_loaded_count = idle_master ? IDLE_FRAME_COUNT : 0;

        jump_fall_master = sprite_load("rom:/X/jump-fall-sheet.sprite");

        shoot_master = sprite_load(
            "rom:/X/Normal X/idle shoot/idle_shoot_crisp.sprite");
        static const char *normal_x_buster_frame_paths[NORMAL_X_BUSTER_FRAME_COUNT] = {
        "rom:/X/Normal X/buster/cleaned/frame_077.sprite",
        "rom:/X/Normal X/buster/cleaned/frame_078.sprite",
        "rom:/X/Normal X/buster/cleaned/frame_079.sprite",
        "rom:/X/Normal X/buster/cleaned/frame_07A.sprite",
    };
        for (int i = 0; i < NORMAL_X_BUSTER_FRAME_COUNT; i++) {
            normal_x_buster_frames[i] = sprite_load(normal_x_buster_frame_paths[i]);
            if (!normal_x_buster_frames[i] ||
                normal_x_buster_frames[i]->width != NORMAL_X_BUSTER_FRAME_WIDTH ||
                normal_x_buster_frames[i]->height != NORMAL_X_BUSTER_FRAME_HEIGHT) {
                normal_x_buster_frames[i] = NULL;
            }
        }
        static const char *normal_x_mid_projectile_paths[NORMAL_X_MID_BUSTER_FRAME_COUNT] = {
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P1.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P2.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P3.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_projectile/P4.sprite",
    };
        static const char *normal_x_mid_muzzle_paths[NORMAL_X_MID_MUZZLE_TICKS] = {
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M1.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M2.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M3.sprite",
        "rom:/X/Normal X/buster_charge_effects/mid_muzzle/M4.sprite",
    };
        static const char *normal_x_full_projectile_paths[NORMAL_X_FULL_BUSTER_FRAME_COUNT] = {
        "rom:/X/Normal X/buster_charge_effects/full_projectile/A.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_projectile/B.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_projectile/C.sprite",
    };
        static const char *normal_x_full_ring_paths[NORMAL_X_FULL_RING_FRAME_COUNT] = {
        "rom:/X/Normal X/buster_charge_effects/full_ring/R1.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R2.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R3.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R4.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R5.sprite",
        "rom:/X/Normal X/buster_charge_effects/full_ring/R6.sprite",
    };
        for (int i = 0; i < NORMAL_X_MID_BUSTER_FRAME_COUNT; i++) {
        normal_x_mid_projectile_frames[i] = sprite_load(normal_x_mid_projectile_paths[i]);
        if (!normal_x_mid_projectile_frames[i] ||
            normal_x_mid_projectile_frames[i]->width != 32 ||
            normal_x_mid_projectile_frames[i]->height != 32) {
            normal_x_mid_projectile_frames[i] = NULL;
        }
        normal_x_mid_muzzle_frames[i] = sprite_load(normal_x_mid_muzzle_paths[i]);
        if (!normal_x_mid_muzzle_frames[i] ||
            normal_x_mid_muzzle_frames[i]->width != 32 ||
            normal_x_mid_muzzle_frames[i]->height != 32) {
            normal_x_mid_muzzle_frames[i] = NULL;
        }
    }
        for (int i = 0; i < NORMAL_X_FULL_BUSTER_FRAME_COUNT; i++) {
        normal_x_full_projectile_frames[i] = sprite_load(normal_x_full_projectile_paths[i]);
        if (!normal_x_full_projectile_frames[i] ||
            normal_x_full_projectile_frames[i]->width != 64 ||
            normal_x_full_projectile_frames[i]->height != 32) {
            normal_x_full_projectile_frames[i] = NULL;
        }
    }
        for (int i = 0; i < NORMAL_X_FULL_RING_FRAME_COUNT; i++) {
        normal_x_full_ring_frames[i] = sprite_load(normal_x_full_ring_paths[i]);
        if (!normal_x_full_ring_frames[i] ||
            normal_x_full_ring_frames[i]->width != 64 ||
            normal_x_full_ring_frames[i]->height != 80) {
            normal_x_full_ring_frames[i] = NULL;
        }
        }
        charge_idle_master = sprite_load(
            "rom:/X/Normal X/charge shot idle/normal_x_aligned_crisp.sprite");
        if (!charge_idle_master || charge_idle_master->width != 256 ||
            charge_idle_master->height != 192) {
            charge_idle_master = NULL;
        }
        partial_charge_master = sprite_load(
            "rom:/X/Normal X/idle shoot/idle_shoot_partial_charge.sprite");
        if (!partial_charge_master || partial_charge_master->width != 256 ||
            partial_charge_master->height != 128) {
            partial_charge_master = NULL;
        }
        full_charge_master = sprite_load(
            "rom:/X/Normal X/full charge shooting/normal_x_full_charge_atlas.sprite");
        if (!full_charge_master || full_charge_master->width != 192 ||
            full_charge_master->height != 192) {
            full_charge_master = NULL;
        }
        dash_master = sprite_load("rom:/X/Normal X/dash/normal_dash.sprite");
        if (!dash_master || dash_master->width != 192 ||
            dash_master->height != 192) {
            dash_master = NULL;
        }
    }
    if (normal_x_selected) {
        startup_profile_end(&normal_x_phase);
    }

    startup_profile_begin(&combat_effect_phase, "combat_effect_resources");
    for (int frame = 0; frame < COMBAT_BLAST_FRAME_COUNT; frame++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/effects/core_explosion/blast/frame_%02d.sprite",
                 frame);
        stage_core_blast_frames[frame] = sprite_load(path);
        if (!stage_core_blast_frames[frame] ||
            stage_core_blast_frames[frame]->width != 64 ||
            stage_core_blast_frames[frame]->height != 64) {
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
            debugf("core blast load: frame=%d path=%s FAILED\n", frame, path);
#endif
            stage_core_blast_frames[frame] = NULL;
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
        } else {
            debugf("core blast load: frame=%d path=%s format=%u flags=0x%02X "
                   "size=%ux%u\n", frame, path,
                   (unsigned)sprite_get_format(stage_core_blast_frames[frame]),
                   (unsigned)stage_core_blast_frames[frame]->flags,
                   (unsigned)stage_core_blast_frames[frame]->width,
                   (unsigned)stage_core_blast_frames[frame]->height);
#endif
        }
    }
    for (int variant = 0; variant < COMBAT_EXPLOSION_VARIANT_COUNT;
         variant++) {
        uint8_t frame_count = combat_effects_frame_count((uint8_t)variant);
        for (int frame = 0; frame < frame_count; frame++) {
            int sprite_index = variant == 0 ? frame : 7 + frame;
            char path[96];
            snprintf(path, sizeof(path),
                     "rom:/effects/core_explosion/variant_%d/frame_%02d.sprite",
                     variant, frame);
            stage_core_smoke_frames[sprite_index] = sprite_load(path);
            if (!stage_core_smoke_frames[sprite_index] ||
                stage_core_smoke_frames[sprite_index]->width != 64 ||
                stage_core_smoke_frames[sprite_index]->height != 64) {
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
                debugf("core effect load: variant=%d frame=%d path=%s FAILED\n",
                       variant, frame, path);
#endif
                stage_core_smoke_frames[sprite_index] = NULL;
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
            } else {
                debugf("core effect load: variant=%d frame=%d path=%s "
                       "format=%u flags=0x%02X size=%ux%u\n",
                       variant, frame, path,
                       (unsigned)sprite_get_format(
                           stage_core_smoke_frames[sprite_index]),
                       (unsigned)stage_core_smoke_frames[sprite_index]->flags,
                       (unsigned)stage_core_smoke_frames[sprite_index]->width,
                       (unsigned)stage_core_smoke_frames[sprite_index]->height);
#endif
            }
        }
    }

    startup_profile_end(&combat_effect_phase);

    const bool fourth_selected =
        !MMX4_CHARACTER_SCOPED_INIT || selected_character == CHARACTER_FOURTH_ARMOR;
    if (fourth_selected) {
        startup_profile_begin(&fourth_armor_phase, "fourth_armor_resources");
    } else {
        startup_profile_report_skipped("fourth_armor_resources");
    }

    if (fourth_selected) {
    fourth_armor_master = sprite_load("rom:/X/x_sprite_atlas_fourth_armor.sprite");
    if (!fourth_armor_master || fourth_armor_master->width != 504 ||
        fourth_armor_master->height != 648) {
        fourth_armor_master = NULL;
    }

    // The PL00 component atlas is an independent modular path. Keep the
    // complete-pose atlas above available as the fallback for every other
    // Fourth Armor pose and animation.
    fourth_armor_pl00_component_atlas = sprite_load(
        fourth_armor_pl00_sprite_set.atlas_asset_path);
    if (!fourth_armor_pl00_component_atlas ||
        fourth_armor_pl00_component_atlas->width !=
            FOURTH_ARMOR_PL00_ATLAS_WIDTH ||
        fourth_armor_pl00_component_atlas->height !=
            FOURTH_ARMOR_PL00_ATLAS_HEIGHT) {
        fourth_armor_pl00_component_atlas = NULL;
    }

    for (int frame = 0; frame < FOURTH_ARMOR_FULL_FRAME_COUNT; frame++) {
        const FourthArmorFullFrame *metadata = &fourth_armor_full_frames[frame];
        fourth_armor_full_frame_sprites[frame] = sprite_load(metadata->path);
        if (!fourth_armor_full_frame_sprites[frame] ||
            fourth_armor_full_frame_sprites[frame]->width != metadata->width ||
            fourth_armor_full_frame_sprites[frame]->height != metadata->height) {
            fourth_armor_full_frame_sprites[frame] = NULL;
        }
    }

    for (int frame = 0; frame < 8; frame++) {
        FourthBusterFrame *buster_frame = &fourth_buster_frames[frame];
        for (int piece = 0; piece < buster_frame->piece_count; piece++) {
            FourthBusterPiece *component = &buster_frame->pieces[piece];
            component->sprite = sprite_load(component->path);
            if (!component->sprite || component->sprite->width != 16 ||
                component->sprite->height != 16) {
                component->sprite = NULL;
            }
        }
    }
    for (int frame = 0; frame < 8; frame++) {
        FourthBusterLayerFrame *layer = &fourth_buster_layer_frames[frame];
        layer->before_sprite = sprite_load(layer->before_path);
        layer->after_sprite = sprite_load(layer->after_path);
        if (!layer->before_sprite || !layer->after_sprite ||
            layer->before_sprite->width != layer->width ||
            layer->before_sprite->height != layer->height ||
            layer->after_sprite->width != layer->width ||
            layer->after_sprite->height != layer->height) {
            layer->before_sprite = NULL;
            layer->after_sprite = NULL;
        }
    }

    // Load the supplied complete Fourth Armor shooting poses. The existing
    // split component sprites remain available as a fallback if any new pose
    // is missing or has an unexpected canvas size.
    for (int step = 0; step < 5; step++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/X/Fourth Armor/shooting_corrected/animation_58/"
                 "step_%02d_frame_%03d.sprite",
                 step, fourth_buster_58_source_frames[step]);
        fourth_buster_58_shooting_sprites[step] = sprite_load(path);
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (!fourth_buster_58_shooting_sprites[step]) {
            debugf("fourth shooting diagnostic: asset-load-failure "
                   "animation=0x58 step=%d source=%d asset=%s\n",
                   step, fourth_buster_58_source_frames[step], path);
        }
#endif

        snprintf(path, sizeof(path),
                 "rom:/X/Fourth Armor/shooting_corrected/animation_5a/"
                 "step_%02d_frame_%03d.sprite",
                 step, fourth_buster_5a_source_frames[step]);
        fourth_buster_5a_shooting_sprites[step] = sprite_load(path);
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (!fourth_buster_5a_shooting_sprites[step]) {
            debugf("fourth shooting diagnostic: asset-load-failure "
                   "animation=0x5A step=%d source=%d asset=%s\n",
                   step, fourth_buster_5a_source_frames[step], path);
        }
#endif
    }
    for (int step = 0; step < 7; step++) {
        char path[96];
        snprintf(path, sizeof(path),
                 "rom:/X/Fourth Armor/shooting_corrected/animation_5b/"
                 "step_%02d_frame_%03d.sprite",
                 step, fourth_buster_5b_source_frames[step]);
        fourth_buster_5b_shooting_sprites[step] = sprite_load(path);
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (!fourth_buster_5b_shooting_sprites[step]) {
            debugf("fourth shooting diagnostic: asset-load-failure "
                   "animation=0x5B step=%d source=%d asset=%s\n",
                   step, fourth_buster_5b_source_frames[step], path);
        }
#endif
    }
    }
    if (fourth_selected) {
        startup_profile_end(&fourth_armor_phase);
    }

    static const char *zero_idle_frame_paths[ZERO_IDLE_FRAME_COUNT] = {
        "rom:/Zero/idle/frame_000.sprite",
        "rom:/Zero/idle/frame_146.sprite",
        "rom:/Zero/idle/frame_147.sprite",
        "rom:/Zero/idle/frame_148.sprite",
        "rom:/Zero/idle/frame_001.sprite",
        "rom:/Zero/idle/frame_002.sprite",
    };
    if (zero_selected) {
    startup_profile_begin(&zero_phase, "zero_resources");
    for (int i = 0; i < ZERO_IDLE_FRAME_COUNT; i++) {
        zero_idle_frames[i] = sprite_load(zero_idle_frame_paths[i]);
        if (!zero_idle_frames[i] || zero_idle_frames[i]->width != 64 ||
            zero_idle_frames[i]->height != 64) {
            zero_idle_frames[i] = NULL;
        }
    }
    for (int frame = 3; frame <= 34; frame++) {
        char path[64];
        if (frame >= 29 && frame <= 32) {
            snprintf(path, sizeof(path), "rom:/Zero/movement/frame_%03d_top.sprite", frame);
            char lower_path[64];
            snprintf(lower_path, sizeof(lower_path), "rom:/Zero/movement/frame_%03d_bottom.sprite", frame);
            zero_movement_lower_frames[frame - 29] = sprite_load(lower_path);
        } else {
            snprintf(path, sizeof(path), "rom:/Zero/movement/frame_%03d.sprite", frame);
        }
        zero_movement_frames[frame - 3] = sprite_load(path);
    }
    for (int i = 0; i < ZERO_DASH_FRAME_COUNT; i++) {
        char path[80];
        snprintf(path, sizeof(path), "rom:/Zero/dash/frame_%03d.sprite",
                 ZERO_DASH_FRAME_FIRST + i);
        zero_dash_frames[i] = sprite_load(path);
    }

    for (int animation = 0; animation < ZERO_SABER_ANIMATION_COUNT; animation++) {
        for (int step = 0; step < zero_saber_player_step_counts[animation]; step++) {
            char path[96];
            snprintf(path, sizeof(path), "rom:/Zero/saber/animation_%02x/step_%02d.sprite",
                     zero_saber_animation_ids[animation], step);
            sprite_t *sprite = sprite_load(path);
            if (!sprite || sprite->width != ZERO_SABER_CANVAS_WIDTH ||
                sprite->height != ZERO_SABER_CANVAS_HEIGHT) {
                sprite = NULL;
            }
            zero_saber_player_sprites[animation][step] = sprite;
        }
        for (int step = 0; step < zero_saber_weapon_step_counts[animation]; step++) {
            char path[96];
            snprintf(path, sizeof(path), "rom:/Zero/saber/weapon_%02x/step_%02d.sprite",
                     zero_saber_weapon_animation_ids[animation], step);
            sprite_t *sprite = sprite_load(path);
            if (!sprite || sprite->width != ZERO_SABER_CANVAS_WIDTH ||
                sprite->height != ZERO_SABER_CANVAS_HEIGHT) {
                sprite = NULL;
            }
            zero_saber_weapon_sprites[animation][step] = sprite;
        }
    }
    startup_profile_end(&zero_phase);
    } else {
        startup_profile_report_skipped("zero_resources");
    }

    debugf("startup: deferred gameplay initialization complete in %uus; "
           "Sky Lagoon intro resources ready\n",
           (unsigned)TICKS_TO_US(TICKS_DISTANCE(gameplay_init_start_ticks,
                                                TICKS_READ())));

    /* Wall assets are lazy-loaded by the active character path.  Normal X's
     * wall poses use the dedicated authentic-raster atlas.  The previously
     * generated component layers remain packaged for reference, but are not
     * selected by normal operation.  Fourth Armor and Zero keep their
     * existing paths unchanged. */
    sprite_t *normal_x_wall_atlas = NULL;
#if MMX4_LIVE_CHARACTER_SWITCHING
    sprite_t *normal_x_wall_layers[NORMAL_X_WALL_LAYER_FRAME_COUNT]
        [NORMAL_X_WALL_LAYER_COUNT] = { 0 };
#endif
    sprite_t *fourth_armor_wall_atlas = NULL;
    sprite_t *zero_wall_frame_sprites[66] = { 0 };
    static const int zero_wall_frame_ids[] = {
        22, 23, 35, 36, 37, 38, 39, 40, 41, 42, 43,
    };

    // Optional Fourth Armor overlay sheets (NULL until ready; base X still draws).
    sprite_t *armor_leg_sheet  = NULL;
    sprite_t *armor_body_sheet = NULL;
    sprite_t *armor_head_sheet = NULL;
    sprite_t *armor_arm_sheet  = NULL;

    int player_width = 0;
    int player_height = 0;
    for (int i = 0; i < idle_loaded_count; i++) {
        if (idle_frame_rects[i].width > player_width) player_width = idle_frame_rects[i].width;
        if (idle_frame_rects[i].height > player_height) player_height = idle_frame_rects[i].height;
    }
    for (int i = 0; i < walk_loaded_count; i++) {
        int width = walk_master ? walk_frame_rects[i].width : walk_frames[i]->width;
        int height = walk_master ? walk_frame_rects[i].height : walk_frames[i]->height;
        if (width > player_width) player_width = width;
        if (height > player_height) player_height = height;
    }
    if (selected_character == CHARACTER_ZERO && zero_idle_frames[0]) {
        player_width = zero_idle_frames[0]->width;
        player_height = zero_idle_frames[0]->height;
    }

    int idle_frame_index = 0;
    int walk_frame_index = 0;
    int walk_animation_step = 0;
    int walk_animation_ticks = 0;
    int animation_ticks = 0;
    uint32_t last_walk_vblank_count = display_vblank_count;
    int was_moving = 0;
    int was_walking_state = 0;
    // Dedicated Normal X moving-shot animation state.  This is intentionally
    // separate from shoot_active, which remains the finite standing-shot
    // animation state below.
    int normal_x_walk_shoot_active = 0;
    int normal_x_walk_shoot_starting = 0;
    int normal_x_walk_shoot_start_step = 0;
    int normal_x_walk_shoot_loop_step = 0;
    int normal_x_walk_shoot_ticks = 0;
    int normal_x_walk_shoot_grace_vblanks = 0;
    uint32_t last_normal_x_walk_shoot_vblank_count = display_vblank_count;
    FourthArmorAnimation fourth_animation = FOURTH_ANIMATION_IDLE;
    int fourth_animation_step = 0;
    int fourth_animation_ticks = 0;
    int fourth_dash_looping = 0;
    int fourth_animation_just_started = 1;
    uint32_t last_fourth_animation_vblank_count = display_vblank_count;
    int fourth_frame_index = 0;
    int zero_idle_step = 0;
    int zero_idle_ticks = 0;
    int zero_idle_just_started = 0;
    uint32_t last_zero_idle_vblank_count = display_vblank_count;
    int zero_animation_id = 0;
    int zero_animation_step = 0;
    int zero_animation_ticks = 0;
    int zero_dash_animation_id = 0;
    int zero_dash_animation_step = 0;
    int zero_dash_animation_ticks = 0;
    int zero_dash_animation_just_started = 0;
    uint32_t last_zero_dash_vblank_count = display_vblank_count;
    int zero_was_grounded = 1;
    int wall_animation_id = 0;
    int wall_animation_step = 0;
    int wall_animation_ticks = 0;
    uint32_t last_wall_animation_vblank_count = display_vblank_count;
    int zero_saber_active = 0;
    int zero_saber_animation_index = 0;
    int zero_saber_step = 0;
    int zero_saber_ticks = 0;
    int zero_saber_just_started = 0;
    uint32_t last_zero_saber_vblank_count = display_vblank_count;
    int zero_saber_weapon_active = 0;
    int zero_saber_weapon_animation_index = 0;
    int zero_saber_weapon_step = 0;
    int zero_saber_weapon_ticks = 0;
    int zero_saber_weapon_just_started = 0;
    uint32_t last_zero_saber_weapon_vblank_count = display_vblank_count;

    // Shoot sequence state (kept separate from walk/idle indices).
    int shoot_active = 0;
    int shoot_step = 0;
    int shoot_ticks = 0;
    int shoot_pose_ticks = 0;
    int shoot_pose_limit = SHOOT_ATTACK_POSE_TICKS;
    int shoot_just_started = 0;
    uint32_t last_shoot_vblank_count = display_vblank_count;
    int shoot_cooldown_ticks = 0;
    int charging_buster = 0;
    int charge_ticks = 0;
    uint32_t last_charge_vblank_count = display_vblank_count;
    int shoot_release_pending = 0;
    int pending_shot_charge_ticks = 0;
    int shoot_charge_ticks = 0;
    uint32_t last_shoot_input_vblank_count = display_vblank_count;
    NormalXBusterProjectile normal_x_projectiles[NORMAL_X_PROJECTILE_COUNT] = { 0 };
    uint32_t last_normal_x_projectile_vblank_count = display_vblank_count;

    // Fourth Armor has independent Buster charge, cooldown, and pose state.
    int fourth_charging_buster = 0;
    int fourth_charge_ticks = 0;
    uint32_t last_fourth_charge_vblank_count = display_vblank_count;
    int fourth_shoot_release_pending = 0;
    int fourth_pending_shot_charge_ticks = 0;
    int fourth_buster_shoot_active = 0;
    int fourth_buster_shoot_animation = 0;
    int fourth_buster_shoot_step = 0;
    int fourth_buster_shoot_ticks = 0;
    int fourth_buster_shoot_pose_ticks = 0;
    int fourth_buster_shoot_pose_limit = SHOOT_ATTACK_POSE_TICKS;
    uint32_t last_fourth_buster_shoot_vblank_count = display_vblank_count;
    int fourth_shoot_cooldown_ticks = 0;
    uint32_t last_fourth_shoot_input_vblank_count = display_vblank_count;
#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
    int fourth_shoot_diag_animation = -1;
    int fourth_shoot_diag_step = -1;
    int fourth_shoot_diag_source_frame = -1;
    int fourth_shoot_diag_facing_left = -1;
    int fourth_shoot_diag_path = -1;
#endif

    // Armor flags start at 0 (normal X).
    FourthArmorFlags armor_flags = { 0, 0, 0, 0 };

    // 8.8 fixed point: 1 pixel = PHYSICS_ONE (256).  In stage mode these
    // values remain in world space; screen coordinates are derived after the
    // shared camera has been updated below.
#if STAGE_LOADING_ENABLED
    int player_x_fp = (ST00_STAGE_VISUAL_PLAYER_WORLD_X - player_width / 2) *
                      PHYSICS_ONE;
#else
    int player_x_fp = ST00_STAGE_PROTOTYPE_PLAYER_SCREEN_X * PHYSICS_ONE;
#endif
    int facing_left = 0;
    int ground_dash_active = 0;
    int ground_dash_direction = 1;
    int ground_dash_started_with_direction = 0;
    DashAnimationState dash_animation_state = DASH_ANIMATION_NONE;
    int dash_animation_step = 0;
    int dash_animation_ticks = 0;
    int dash_animation_just_started = 0;
    uint32_t last_dash_vblank_count = display_vblank_count;
    uint32_t ground_dash_dpad_activation_vblank_count = UINT32_MAX;
    int ground_dash_velocity_fp = 0;
    int ground_dash_ticks = 0;
    int normal_x_dash_tap_direction = 0;
    int normal_x_dash_tap_ticks = 0;
    int normal_x_dash_tap_waiting_for_release = 0;
    uint32_t normal_x_dash_tap_vblank_count = display_vblank_count;
    int zero_dash_tap_direction = 0;
    int zero_dash_tap_ticks = 0;
    int zero_dash_tap_waiting_for_release = 0;
    uint32_t zero_dash_tap_vblank_count = display_vblank_count;
    /*
     * The original level-layer attributes mark the selected section's flat
     * floor tile as solid.  Source X/Fourth and Zero poses each put their last
     * visible boot row one pixel below their terrain probe; the current N64
     * canvas/draw convention makes the player bottom one further pixel below
     * that row.  This remains the startup fallback for character-only builds
     * or a missing stage asset; stage builds use layer-0 descriptor probes.
     */
#if STAGE_LOADING_ENABLED
    const int st00_platform_screen_y =
        ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y -
        st00_camera.world_y;
    const int ground_y_fp =
        (ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y - player_height) * PHYSICS_ONE;
    debugf("player: ST00_%02d platform_world_y=%d player_bottom_world_y=%d "
           "screen_bottom=(%d,%d) left=%d ground_top=%d sprite=%dx%d "
           "collision=%s\n",
           STAGE_SUBSTAGE,
           ST00_STAGE_PLATFORM_WORLD_Y,
           ST00_STAGE_VISUAL_PLAYER_BOTTOM_WORLD_Y,
           STAGE_CAMERA_FOLLOW_SCREEN_X,
           st00_platform_screen_y,
           player_x_fp / PHYSICS_ONE,
           ground_y_fp / PHYSICS_ONE,
           player_width, player_height,
           st00_collision_ready ? "STG0 layer-0 descriptors" : "fallback");
#else
    const int ground_y_fp = 100 * PHYSICS_ONE;
#endif
    const int player_world_max_x =
#if STAGE_LOADING_ENABLED
        STAGE_CAMERA_WORLD_WIDTH - player_width;
#else
        320 - player_width;
#endif
    int player_y_fp = ground_y_fp;
    int vertical_velocity_fp = 0;
    int grounded = 1;
    WallMovementState wall_state = WALL_STATE_NONE;
    int wall_side = 0;
    int wall_timer = 0;
    int jump_wall_check_grace_ticks = 0;
    AirAnimationState air_animation = AIR_ANIMATION_NONE;
    int air_frame_index = 0;
    int air_animation_ticks = 0;

    const int jump_velocity_fp = -1488;
    const int gravity_fp = 66;
    const int jump_cut_strength_fp = 66;
    const int max_fall_velocity_fp = 1664;
    const int movement_speed = 2;
    const int ground_dash_launch_velocity_fp = 1664;
    const int ground_dash_deceleration_fp = 48;
    const int ground_dash_min_velocity_fp = 1056;
    const int ground_dash_duration_ticks = 30;

    player_simulation_config_t simulation_config = {
        .jump_velocity_fp = jump_velocity_fp,
        .gravity_fp = gravity_fp,
        .jump_cut_strength_fp = jump_cut_strength_fp,
        .max_fall_velocity_fp = max_fall_velocity_fp,
        .movement_speed = movement_speed,
        .ground_dash_launch_velocity_fp = ground_dash_launch_velocity_fp,
        .ground_dash_deceleration_fp = ground_dash_deceleration_fp,
        .ground_dash_min_velocity_fp = ground_dash_min_velocity_fp,
        .ground_dash_duration_ticks = ground_dash_duration_ticks,
        .player_width = player_width,
        .player_height = player_height,
        .player_world_max_x = player_world_max_x,
        .ground_y_fp = ground_y_fp,
    };
    player_simulation_state_t simulation_state = {
        .player_x_fp = &player_x_fp,
        .player_y_fp = &player_y_fp,
        .vertical_velocity_fp = &vertical_velocity_fp,
        .grounded = &grounded,
        .facing_left = &facing_left,
        .air_animation = &air_animation,
        .air_frame_index = &air_frame_index,
        .air_animation_ticks = &air_animation_ticks,
        .ground_dash_active = &ground_dash_active,
        .ground_dash_direction = &ground_dash_direction,
        .ground_dash_started_with_direction =
            &ground_dash_started_with_direction,
        .dash_animation_state = &dash_animation_state,
        .dash_animation_step = &dash_animation_step,
        .dash_animation_ticks = &dash_animation_ticks,
        .dash_animation_just_started = &dash_animation_just_started,
        .last_dash_vblank_count = &last_dash_vblank_count,
        .ground_dash_dpad_activation_vblank_count =
            &ground_dash_dpad_activation_vblank_count,
        .ground_dash_velocity_fp = &ground_dash_velocity_fp,
        .ground_dash_ticks = &ground_dash_ticks,
        .jump_wall_check_grace_ticks = &jump_wall_check_grace_ticks,
        .wall_state = &wall_state,
        .wall_side = &wall_side,
        .wall_timer = &wall_timer,
    };
    uint32_t last_simulation_vblank_ticks = display_last_vblank_ticks;
    player_simulation_scheduler_t simulation_scheduler;
    player_simulation_scheduler_init(&simulation_scheduler,
                                     display_vblank_count);
#if STAGE_LOADING_ENABLED
    int16_t previous_simulation_camera_x = st00_camera.world_x;
    int16_t previous_simulation_camera_y = st00_camera.world_y;
    int16_t current_simulation_camera_x = st00_camera.world_x;
    int16_t current_simulation_camera_y = st00_camera.world_y;
    uint8_t simulation_camera_substage = st00_camera.substage;
    bool camera_interpolation_valid = false;
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
    int camera_diagnostic_last_deadband = 99;
    int camera_diagnostic_frame_event = 0;
#endif
#endif
    int pending_dpad_dash_requested = 0;
    int pending_dpad_dash_direction = 0;
    int pending_zero_dpad_dash_requested = 0;
    int pending_zero_dpad_dash_direction = 0;
    directional_input_state_t normal_x_directional_input_state = { 0 };
    int normal_x_directional_input_initialized = 0;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
    int normal_x_dash_diag_last_held_direction = 0;
    int normal_x_dash_diag_last_grounded = grounded;
    int normal_x_dash_diag_last_wall_state = wall_state;
    int normal_x_dash_diag_last_dash_active = ground_dash_active;
#endif
    const uint32_t startup_start_ticks = title_start_ticks
        ? title_start_ticks : gameplay_init_start_ticks;
    bool startup_first_playable_frame_reported = false;

    while (1) {
        // ====================================================================
        // STAGE 3: INPUT, PHYSICS, SHOOTING, AND ARMOR TOGGLES
        // ====================================================================
        joypad_poll();
        joypad_buttons_t buttons = joypad_get_buttons_held(JOYPAD_PORT_1);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
        joypad_buttons_t released = joypad_get_buttons_released(JOYPAD_PORT_1);
        joypad_inputs_t inputs = joypad_get_inputs(JOYPAD_PORT_1);
        player_simulation_scheduler_capture(&simulation_scheduler,
                                            pressed, released);
        uint32_t shoot_input_vblank_count = display_vblank_count;
        uint32_t shoot_input_elapsed_vblanks =
            shoot_input_vblank_count - last_shoot_input_vblank_count;
        last_shoot_input_vblank_count = shoot_input_vblank_count;
        if (shoot_input_elapsed_vblanks >= (uint32_t)shoot_cooldown_ticks) {
            shoot_cooldown_ticks = 0;
        } else {
            shoot_cooldown_ticks -= (int)shoot_input_elapsed_vblanks;
        }
        uint32_t fourth_shoot_input_elapsed_vblanks =
            shoot_input_vblank_count - last_fourth_shoot_input_vblank_count;
        last_fourth_shoot_input_vblank_count = shoot_input_vblank_count;
        if (fourth_shoot_input_elapsed_vblanks >=
            (uint32_t)fourth_shoot_cooldown_ticks) {
            fourth_shoot_cooldown_ticks = 0;
        } else {
            fourth_shoot_cooldown_ticks -=
                (int)fourth_shoot_input_elapsed_vblanks;
        }
        int stick_left = inputs.stick_x <
                         DIRECTIONAL_INPUT_STICK_LEFT_THRESHOLD;
        int stick_right = inputs.stick_x >
                          DIRECTIONAL_INPUT_STICK_RIGHT_THRESHOLD;
        int dpad_left_held = buttons.d_left;
        int dpad_right_held = buttons.d_right;
        int zero_dpad_left_held = buttons.d_left;
        int zero_dpad_right_held = buttons.d_right;
        int move_left = stick_left || dpad_left_held;
        int move_right = stick_right || dpad_right_held;
        int moving = move_left || move_right;
        directional_input_t normal_x_directional_input = { 0 };
        if (selected_character == CHARACTER_NORMAL_X) {
            if (!normal_x_directional_input_initialized) {
                directional_input_reset(&normal_x_directional_input_state,
                                        buttons, inputs.stick_x);
                normal_x_directional_input_initialized = 1;
            }
            normal_x_directional_input = directional_input_update(
                &normal_x_directional_input_state, buttons, pressed, released,
                inputs.stick_x);
        } else {
            directional_input_reset(&normal_x_directional_input_state,
                                    buttons, inputs.stick_x);
            normal_x_directional_input_initialized = 0;
        }

#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
        if (selected_character == CHARACTER_NORMAL_X) {
            int dpad_held_direction = dpad_left_held && !dpad_right_held
                ? -1 : dpad_right_held && !dpad_left_held ? 1 : 0;
            int dpad_pressed_direction = pressed.d_left && !pressed.d_right
                ? -1 : pressed.d_right && !pressed.d_left ? 1 : 0;
            int dpad_released_direction = released.d_left && !released.d_right
                ? -1 : released.d_right && !released.d_left ? 1 : 0;
            if (dpad_held_direction != normal_x_dash_diag_last_held_direction ||
                dpad_pressed_direction != 0 || dpad_released_direction != 0) {
                debugf("dash-diag: input vblank=%u held=(%d,%d) pressed=(%d,%d) "
                       "released=(%d,%d) direction=(held=%d pressed=%d "
                       "released=%d)\n",
                       (unsigned)display_vblank_count,
                       dpad_left_held, dpad_right_held,
                       pressed.d_left, pressed.d_right,
                       released.d_left, released.d_right,
                       dpad_held_direction, dpad_pressed_direction,
                       dpad_released_direction);
            }
            normal_x_dash_diag_last_held_direction = dpad_held_direction;
        }
#endif

        if (normal_x_dash_tap_ticks > 0) {
            uint32_t dash_tap_elapsed =
                display_vblank_count - normal_x_dash_tap_vblank_count;
            if (dash_tap_elapsed >=
                (uint32_t)NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS) {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                if (selected_character == CHARACTER_NORMAL_X) {
                    debugf("dash-diag: tap-expired vblank=%u direction=%d "
                           "remaining=%d waiting=%d\n",
                           (unsigned)display_vblank_count,
                           normal_x_dash_tap_direction,
                           normal_x_dash_tap_ticks,
                           normal_x_dash_tap_waiting_for_release);
                }
#endif
                normal_x_dash_tap_direction = 0;
                normal_x_dash_tap_ticks = 0;
                normal_x_dash_tap_waiting_for_release = 0;
            } else {
                normal_x_dash_tap_ticks =
                    NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS -
                    (int)dash_tap_elapsed;
            }
        }

        int dpad_dash_requested = 0;
        int dpad_dash_direction = 0;
        if (selected_character == CHARACTER_NORMAL_X) {
            /* Consume one normalized directional press. The normalizer has
             * already merged D-pad and analog sources and rejected conflicts. */
            int dpad_press_direction = directional_input_pressed_direction(
                &normal_x_directional_input);

            if (normal_x_dash_tap_waiting_for_release) {
                int tracked_direction_released =
                    normal_x_dash_tap_direction < 0
                        ? normal_x_directional_input.left_released
                        : normal_x_directional_input.right_released;
                if (tracked_direction_released) {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    debugf("dash-diag: release-edge-clears-wait vblank=%u "
                           "direction=%d remaining=%d waiting=1->0\n",
                           (unsigned)display_vblank_count,
                           normal_x_dash_tap_direction,
                           normal_x_dash_tap_ticks);
#endif
                    normal_x_dash_tap_waiting_for_release = 0;
                }
            }

            if (dpad_press_direction != 0) {
                if (normal_x_dash_tap_direction == dpad_press_direction &&
                    normal_x_dash_tap_ticks > 0 &&
                    !normal_x_dash_tap_waiting_for_release) {
                    dpad_dash_requested = 1;
                    dpad_dash_direction = dpad_press_direction;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    debugf("dash-diag: second-tap vblank=%u direction=%d "
                           "remaining=%d waiting=%d request=1\n",
                           (unsigned)display_vblank_count,
                           dpad_press_direction,
                           normal_x_dash_tap_ticks,
                           normal_x_dash_tap_waiting_for_release);
#endif
                    normal_x_dash_tap_direction = 0;
                    normal_x_dash_tap_ticks = 0;
                } else {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    if (normal_x_dash_tap_direction == dpad_press_direction &&
                        normal_x_dash_tap_ticks > 0) {
                        debugf("dash-diag: second-tap-rejected vblank=%u "
                               "direction=%d remaining=%d waiting=%d\n",
                               (unsigned)display_vblank_count,
                               dpad_press_direction,
                               normal_x_dash_tap_ticks,
                               normal_x_dash_tap_waiting_for_release);
                    }
#endif
                    normal_x_dash_tap_direction = dpad_press_direction;
                    normal_x_dash_tap_ticks =
                        NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS;
                    normal_x_dash_tap_vblank_count = display_vblank_count;
                    normal_x_dash_tap_waiting_for_release = 1;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
                    debugf("dash-diag: first-tap vblank=%u direction=%d "
                           "remaining=%d waiting=%d\n",
                           (unsigned)display_vblank_count,
                           normal_x_dash_tap_direction,
                           normal_x_dash_tap_ticks,
                           normal_x_dash_tap_waiting_for_release);
#endif
                }
            }

        } else {
            normal_x_dash_tap_direction = 0;
            normal_x_dash_tap_ticks = 0;
            normal_x_dash_tap_waiting_for_release = 0;
        }

        if (zero_dash_tap_ticks > 0) {
            uint32_t dash_tap_elapsed =
                display_vblank_count - zero_dash_tap_vblank_count;
            if (dash_tap_elapsed >=
                (uint32_t)NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS) {
                zero_dash_tap_direction = 0;
                zero_dash_tap_ticks = 0;
                zero_dash_tap_waiting_for_release = 0;
            } else {
                zero_dash_tap_ticks =
                    NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS -
                    (int)dash_tap_elapsed;
            }
        }

        int zero_dpad_dash_requested = 0;
        int zero_dpad_dash_direction = 0;
        if (selected_character == CHARACTER_ZERO) {
            int dpad_press_direction = 0;
            if (pressed.d_left && !pressed.d_right) {
                dpad_press_direction = -1;
            } else if (pressed.d_right && !pressed.d_left) {
                dpad_press_direction = 1;
            }

            if (dpad_press_direction != 0) {
                if (zero_dash_tap_direction == dpad_press_direction &&
                    zero_dash_tap_ticks > 0 &&
                    !zero_dash_tap_waiting_for_release) {
                    zero_dpad_dash_requested = 1;
                    zero_dpad_dash_direction = dpad_press_direction;
                    zero_dash_tap_direction = 0;
                    zero_dash_tap_ticks = 0;
                } else {
                    zero_dash_tap_direction = dpad_press_direction;
                    zero_dash_tap_ticks =
                        NORMAL_X_DASH_DOUBLE_TAP_WINDOW_TICKS;
                    zero_dash_tap_vblank_count = display_vblank_count;
                    zero_dash_tap_waiting_for_release = 1;
                }
            }

            if (zero_dash_tap_waiting_for_release) {
                int tracked_direction_held =
                    zero_dash_tap_direction < 0
                        ? zero_dpad_left_held : zero_dpad_right_held;
                if (!tracked_direction_held) {
                    zero_dash_tap_waiting_for_release = 0;
                }
            }
        } else {
            zero_dash_tap_direction = 0;
            zero_dash_tap_ticks = 0;
            zero_dash_tap_waiting_for_release = 0;
        }

        if (dpad_dash_requested) {
            pending_dpad_dash_requested = 1;
            pending_dpad_dash_direction = dpad_dash_direction;
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            debugf("dash-diag: pending-set vblank=%u direction=%d\n",
                   (unsigned)display_vblank_count, pending_dpad_dash_direction);
#endif
        }
        if (zero_dpad_dash_requested) {
            pending_zero_dpad_dash_requested = 1;
            pending_zero_dpad_dash_direction = zero_dpad_dash_direction;
        }

        // Preserve the original C-Left Normal X <-> Zero toggle. C-Right is
        // an additive path for exercising Fourth Armor without changing that
        // existing selection behavior: Normal X -> Fourth -> Zero.
#if MMX4_LIVE_CHARACTER_SWITCHING
        int character_selection_changed = 0;
        if (pressed.c_left) {
            if (selected_character == CHARACTER_NORMAL_X) {
                selected_character = CHARACTER_ZERO;
            } else {
                selected_character = CHARACTER_NORMAL_X;
            }
            character_selection_changed = 1;
        } else if (pressed.c_right) {
            if (selected_character == CHARACTER_NORMAL_X) {
                selected_character = CHARACTER_FOURTH_ARMOR;
            } else if (selected_character == CHARACTER_FOURTH_ARMOR) {
                selected_character = CHARACTER_ZERO;
            } else {
                selected_character = CHARACTER_FOURTH_ARMOR;
            }
            character_selection_changed = 1;
        }

        if (character_selection_changed) {
            if (selected_character != CHARACTER_NORMAL_X && normal_x_wall_atlas) {
                sprite_free(normal_x_wall_atlas);
                normal_x_wall_atlas = NULL;
            }
            if (selected_character != CHARACTER_NORMAL_X) {
                for (int frame = 0; frame < NORMAL_X_WALL_LAYER_FRAME_COUNT; frame++) {
                    for (int layer = 0; layer < NORMAL_X_WALL_LAYER_COUNT; layer++) {
                        if (normal_x_wall_layers[frame][layer]) {
                            sprite_free(normal_x_wall_layers[frame][layer]);
                            normal_x_wall_layers[frame][layer] = NULL;
                        }
                    }
                }
            }
            if (selected_character != CHARACTER_FOURTH_ARMOR &&
                fourth_armor_wall_atlas) {
                sprite_free(fourth_armor_wall_atlas);
                fourth_armor_wall_atlas = NULL;
            }
            if (selected_character != CHARACTER_ZERO) {
                for (size_t i = 0; i < sizeof(zero_wall_frame_ids) /
                                    sizeof(zero_wall_frame_ids[0]); i++) {
                    int frame_id = zero_wall_frame_ids[i];
                    if (zero_wall_frame_sprites[frame_id]) {
                        sprite_free(zero_wall_frame_sprites[frame_id]);
                        zero_wall_frame_sprites[frame_id] = NULL;
                    }
                }
            }
            /* Character switching is a debug presentation toggle; do not
             * carry a wall-specific state or animation across character
             * architectures.  Position and ordinary physics remain shared. */
            wall_state = WALL_STATE_NONE;
            wall_side = 0;
            wall_timer = 0;
            wall_animation_id = 0;
            wall_animation_step = 0;
            wall_animation_ticks = 0;
            if (selected_character == CHARACTER_ZERO) {
                zero_idle_step = 0;
                zero_idle_ticks = 0;
                zero_idle_just_started = 1;
                last_zero_idle_vblank_count = display_vblank_count;
                zero_animation_id = 0;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
                zero_was_grounded = grounded;
            } else if (selected_character == CHARACTER_NORMAL_X) {
                idle_frame_index = 0;
                walk_frame_index = 0;
                walk_animation_step = 0;
                walk_animation_ticks = 0;
                animation_ticks = 0;
                was_moving = 0;
                was_walking_state = 0;
                last_walk_vblank_count = display_vblank_count;
            } else {
                fourth_animation = FOURTH_ANIMATION_IDLE;
                fourth_animation_step = 0;
                fourth_animation_ticks = 0;
                fourth_dash_looping = 0;
                fourth_animation_just_started = 1;
                fourth_frame_index = fourth_idle_frames[0];
                last_fourth_animation_vblank_count = display_vblank_count;
                fourth_charging_buster = 0;
                fourth_charge_ticks = 0;
                last_fourth_charge_vblank_count = display_vblank_count;
                fourth_shoot_release_pending = 0;
                fourth_pending_shot_charge_ticks = 0;
                fourth_buster_shoot_active = 0;
                fourth_buster_shoot_animation = 0;
                fourth_buster_shoot_step = 0;
                fourth_buster_shoot_ticks = 0;
                fourth_buster_shoot_pose_ticks = 0;
                fourth_buster_shoot_pose_limit = SHOOT_ATTACK_POSE_TICKS;
                last_fourth_buster_shoot_vblank_count = display_vblank_count;
                fourth_shoot_cooldown_ticks = 0;
                last_fourth_shoot_input_vblank_count = display_vblank_count;
                armor_flags = (FourthArmorFlags){ 0, 0, 0, 0 };
            }
        }
#endif

        if (selected_character == CHARACTER_NORMAL_X && !normal_x_wall_atlas) {
            normal_x_wall_atlas = sprite_load(
                "rom:/X/Normal X/wall_authentic/x_wall_atlas.sprite");
            if (!normal_x_wall_atlas || normal_x_wall_atlas->width != 640 ||
                normal_x_wall_atlas->height != 160) {
                normal_x_wall_atlas = NULL;
            }
        }
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            !fourth_armor_wall_atlas) {
            fourth_armor_wall_atlas = sprite_load(
                "rom:/X/Fourth Armor/wall/x_wall_atlas.sprite");
            if (!fourth_armor_wall_atlas ||
                fourth_armor_wall_atlas->width != 640 ||
                fourth_armor_wall_atlas->height != 160) {
                fourth_armor_wall_atlas = NULL;
            }
        }
        if (selected_character == CHARACTER_ZERO) {
            for (size_t i = 0; i < sizeof(zero_wall_frame_ids) /
                                sizeof(zero_wall_frame_ids[0]); i++) {
                int frame_id = zero_wall_frame_ids[i];
                if (zero_wall_frame_sprites[frame_id]) {
                    continue;
                }
                char path[80];
                snprintf(path, sizeof(path),
                         "rom:/Zero/wall/resource_0/frame_%03d.sprite",
                         frame_id);
                zero_wall_frame_sprites[frame_id] = sprite_load(path);
                const WallSpriteFrameDef *metadata = NULL;
                for (int animation = 0; animation < 3 && !metadata; animation++) {
                    for (int step = 0;
                         step < zero_wall_animation_frame_counts[animation];
                         step++) {
                        const WallSpriteFrameDef *candidate =
                            &zero_wall_animation_frames[animation][step];
                        if (candidate->frame_id == frame_id) {
                            metadata = candidate;
                            break;
                        }
                    }
                }
                if (!metadata || !zero_wall_frame_sprites[frame_id] ||
                    zero_wall_frame_sprites[frame_id]->width != metadata->width ||
                    zero_wall_frame_sprites[frame_id]->height != metadata->height) {
                    zero_wall_frame_sprites[frame_id] = NULL;
                }
            }
        }

        if (move_left) {
            facing_left = 1;
        }
        if (move_right) {
            facing_left = 0;
        }

        // Optional modular-armor controls. D-pad buttons toggle one component
        // at a time and remain independent from character/animation state.
        // The complete Fourth Armor atlas and complete shooting sprites do not
        // expose separable component pixels, so these controls affect only
        // the split-overlay path below.
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            if (pressed.d_up) {
                armor_flags.head = !armor_flags.head;
            }
            if (pressed.d_down) {
                armor_flags.body = !armor_flags.body;
            }
            if (pressed.d_left) {
                armor_flags.arm = !armor_flags.arm;
            }
            if (pressed.d_right) {
                armor_flags.leg = !armor_flags.leg;
            }
        }

        // Holding B charges Normal X; its release queues exactly one shot.
        int shoot_held = buttons.b;
        int shoot_released = charging_buster && !shoot_held;
        uint32_t charge_vblank_count = display_vblank_count;
        if (selected_character == CHARACTER_NORMAL_X && shoot_held) {
            if (!charging_buster) {
                charging_buster = 1;
                charge_ticks = 0;
                last_charge_vblank_count = charge_vblank_count;
            } else {
                uint32_t elapsed_vblanks = charge_vblank_count - last_charge_vblank_count;
                last_charge_vblank_count = charge_vblank_count;
                charge_ticks += (int)elapsed_vblanks;
                if (charge_ticks > BUSTER_CHARGE_MAX_TICKS) {
                    charge_ticks = BUSTER_CHARGE_MAX_TICKS;
                }
            }

            // Enter the moving-shot pose once, then keep its frame/timer
            // state across repeated B presses. Holding B refreshes the grace
            // period; releasing B lets it expire without replaying 0x77.
            if (moving && grounded && !ground_dash_active &&
                normal_x_walk_shoot_available) {
                if (!normal_x_walk_shoot_active) {
                    normal_x_walk_shoot_active = 1;
                    normal_x_walk_shoot_starting = 1;
                    normal_x_walk_shoot_start_step = 0;
                    normal_x_walk_shoot_loop_step = 0;
                    normal_x_walk_shoot_ticks = 0;
                    last_normal_x_walk_shoot_vblank_count = display_vblank_count;
                }
                normal_x_walk_shoot_grace_vblanks =
                    NORMAL_X_WALK_SHOOT_GRACE_VBLANKS;
            }
        } else if (selected_character == CHARACTER_NORMAL_X && shoot_released) {
            uint32_t elapsed_vblanks = charge_vblank_count - last_charge_vblank_count;
            charge_ticks += (int)elapsed_vblanks;
            if (charge_ticks > BUSTER_CHARGE_MAX_TICKS) {
                charge_ticks = BUSTER_CHARGE_MAX_TICKS;
            }
            last_charge_vblank_count = charge_vblank_count;
            shoot_release_pending = 1;
            pending_shot_charge_ticks = charge_ticks;
            charge_ticks = 0;
            charging_buster = 0;
        } else if (selected_character != CHARACTER_NORMAL_X) {
            charge_ticks = 0;
            charging_buster = 0;
            shoot_release_pending = 0;
        }

        if (selected_character == CHARACTER_FOURTH_ARMOR && shoot_held) {
            if (!fourth_charging_buster) {
                fourth_charging_buster = 1;
                fourth_charge_ticks = 0;
                last_fourth_charge_vblank_count = charge_vblank_count;
            } else {
                uint32_t elapsed_vblanks =
                    charge_vblank_count - last_fourth_charge_vblank_count;
                last_fourth_charge_vblank_count = charge_vblank_count;
                fourth_charge_ticks += (int)elapsed_vblanks;
                if (fourth_charge_ticks > BUSTER_CHARGE_FULL_TICKS) {
                    fourth_charge_ticks = BUSTER_CHARGE_FULL_TICKS;
                }
            }
        } else if (selected_character == CHARACTER_FOURTH_ARMOR &&
                   fourth_charging_buster) {
            uint32_t elapsed_vblanks =
                charge_vblank_count - last_fourth_charge_vblank_count;
            fourth_charge_ticks += (int)elapsed_vblanks;
            if (fourth_charge_ticks > BUSTER_CHARGE_FULL_TICKS) {
                fourth_charge_ticks = BUSTER_CHARGE_FULL_TICKS;
            }
            last_fourth_charge_vblank_count = charge_vblank_count;
            fourth_shoot_release_pending = 1;
            fourth_pending_shot_charge_ticks = fourth_charge_ticks;
            fourth_charge_ticks = 0;
            fourth_charging_buster = 0;
        } else if (selected_character != CHARACTER_FOURTH_ARMOR) {
            fourth_charge_ticks = 0;
            fourth_charging_buster = 0;
            fourth_shoot_release_pending = 0;
        }

        // A release during cooldown stays queued until a shot can start.
        // Moving releases still spawn the projectile. The moving-shot pose
        // persists independently until its grace period expires.
        if (selected_character == CHARACTER_NORMAL_X && shoot_release_pending &&
            shoot_cooldown_ticks == 0 && grounded && !ground_dash_active) {
            shoot_release_pending = 0;
            shoot_charge_ticks = pending_shot_charge_ticks;
            shoot_cooldown_ticks = 6;
            last_shoot_input_vblank_count = display_vblank_count;

            if (moving) {
                spawn_normal_x_projectile(
                    normal_x_projectiles,
                    player_x_fp, player_y_fp, 0,
                    facing_left, 1, pending_shot_charge_ticks);
            } else {
                shoot_active = 1;
                shoot_step = 0;
                shoot_ticks = 0;
                shoot_pose_ticks = 0;
                shoot_pose_limit = pending_shot_charge_ticks == BUSTER_CHARGE_MAX_TICKS
                    ? FULL_SHOOT_ATTACK_POSE_TICKS
                    : pending_shot_charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS
                        ? PARTIAL_SHOOT_ATTACK_POSE_TICKS
                        : SHOOT_ATTACK_POSE_TICKS;
                shoot_just_started = 1;
                last_shoot_vblank_count = display_vblank_count;
                spawn_normal_x_projectile(
                    normal_x_projectiles,
                    player_x_fp, player_y_fp, shoot_step,
                    facing_left, 0, pending_shot_charge_ticks);
            }
        }

        if (selected_character == CHARACTER_ZERO && zero_saber_active && grounded &&
            (pressed.a || pressed.z)) {
            zero_saber_active = 0;
            zero_saber_weapon_active = 0;
            zero_animation_id = 0;
            zero_animation_step = 0;
            zero_animation_ticks = 0;
            last_zero_idle_vblank_count = display_vblank_count;
        }
        if (selected_character == CHARACTER_ZERO && pressed.b && grounded &&
            !ground_dash_active && !pressed.a && !pressed.z && !zero_saber_active) {
            zero_saber_active = 1;
            zero_saber_animation_index = 0;
            zero_saber_step = 0;
            zero_saber_ticks = 0;
            zero_saber_just_started = 1;
            last_zero_saber_vblank_count = display_vblank_count;
        }

        uint32_t simulation_vblank_count = display_vblank_count;
        uint32_t simulation_vblank_ticks = display_last_vblank_ticks;
        uint32_t simulation_ticks =
            player_simulation_scheduler_update(&simulation_scheduler,
                                               simulation_vblank_count);

        int frame_start_player_x_fp = player_x_fp;
        int batch_horizontal_position_changed = 0;
        int batch_dash_stepped = 0;
        stage_collision_bounds_t collision_bounds;
#if STAGE_LOADING_ENABLED && STAGE_CAMERA_RUNTIME_DIAGNOSTICS
        camera_diagnostic_frame_event = 0;
#endif
        stage_collision_bounds_for_character(selected_character,
                                              &collision_bounds);
        for (uint32_t simulation_tick = 0;
             simulation_tick < simulation_ticks; simulation_tick++) {
#if STAGE_LOADING_ENABLED
            int16_t camera_before_tick_x = st00_camera.world_x;
            int16_t camera_before_tick_y = st00_camera.world_y;
            uint8_t camera_before_tick_substage = st00_camera.substage;
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
            int16_t camera_before_tick_min_x = st00_camera.min_x;
            int16_t camera_before_tick_max_x = st00_camera.max_x;
            int16_t camera_before_tick_min_y = st00_camera.min_y;
            int16_t camera_before_tick_max_y = st00_camera.max_y;
            int camera_diagnostic_player_before_x =
                player_x_fp / PHYSICS_ONE;
            int camera_diagnostic_player_before_y =
                player_y_fp / PHYSICS_ONE;
            int camera_diagnostic_deadband_delta =
                camera_diagnostic_player_before_y - camera_before_tick_y;
            int camera_diagnostic_deadband =
                camera_diagnostic_deadband_delta <
                    STAGE_CAMERA_VERTICAL_DEADBAND_TOP ? -1 :
                camera_diagnostic_deadband_delta >
                    STAGE_CAMERA_VERTICAL_DEADBAND_BOTTOM ? 1 : 0;
            int camera_diagnostic_deadband_crossed =
                camera_diagnostic_last_deadband != 99 &&
                camera_diagnostic_last_deadband != camera_diagnostic_deadband;
#endif
#endif
            player_simulation_input_t simulation_input = {
                .selected_character = selected_character,
                .facing_left = facing_left,
                .zero_saber_active = zero_saber_active,
                .move_left = move_left,
                .move_right = move_right,
                .moving = moving,
                .dpad_dash_requested = simulation_tick == 0
                    ? pending_dpad_dash_requested : 0,
                .dpad_dash_direction = pending_dpad_dash_direction,
                .zero_dpad_dash_requested = simulation_tick == 0
                    ? pending_zero_dpad_dash_requested : 0,
                .zero_dpad_dash_direction = pending_zero_dpad_dash_direction,
                .held = buttons,
                .pressed = player_simulation_scheduler_pressed_for_tick(
                    &simulation_scheduler, simulation_tick),
                .released = player_simulation_scheduler_released_for_tick(
                    &simulation_scheduler, simulation_tick),
                .vblank_count = simulation_vblank_count,
#if STAGE_LOADING_ENABLED
                .camera = &st00_camera,
                .stage = &st00_stage,
                .collision_bounds = &collision_bounds,
                .collision_ready = st00_collision_ready,
#else
                .camera = NULL,
                .stage = NULL,
                .collision_bounds = NULL,
                .collision_ready = 0,
#endif
            };
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            int diagnostic_dash_active_before = ground_dash_active;
            if (selected_character == CHARACTER_NORMAL_X &&
                simulation_input.dpad_dash_requested) {
                int diagnostic_dash_eligible =
                    wall_state == WALL_STATE_NONE && grounded &&
                    !ground_dash_active;
                debugf("dash-diag: sim-request vblank=%u tick=%u/%u "
                       "direction=%d eligible=%d grounded=%d wall=%d "
                       "dash_active=%d zero_lock=0\n",
                       (unsigned)simulation_vblank_count,
                       (unsigned)simulation_tick,
                       (unsigned)simulation_ticks,
                       simulation_input.dpad_dash_direction,
                       diagnostic_dash_eligible, grounded, wall_state,
                       ground_dash_active);
            }
#endif
            player_simulation_tick_result_t tick_result =
                player_simulation_tick(&simulation_state, &simulation_config,
                                       &simulation_input);
#if STAGE_LOADING_ENABLED && STAGE_CAMERA_RUNTIME_DIAGNOSTICS
            int camera_diagnostic_player_after_x =
                player_x_fp / PHYSICS_ONE;
            int camera_diagnostic_player_after_y =
                player_y_fp / PHYSICS_ONE;
            int camera_diagnostic_delta_x =
                (int)st00_camera.world_x - (int)camera_before_tick_x;
            int camera_diagnostic_delta_y =
                (int)st00_camera.world_y - (int)camera_before_tick_y;
            if (camera_diagnostic_delta_x != 0 ||
                camera_diagnostic_delta_y != 0 ||
                camera_diagnostic_deadband_crossed) {
                debugf("camera-diag: sim vblank=%u tick=%u/%u "
                       "player_before=(%d,%d) player_after=(%d,%d) "
                       "deadband=%s delta=%d crossing=%d "
                       "camera_before=(%d,%d) camera_after=(%d,%d) "
                       "camera_delta=(%d,%d) "
                       "bounds_before=(%d,%d,%d,%d) "
                       "bounds_after=(%d,%d,%d,%d)\n",
                       (unsigned)simulation_vblank_count,
                       (unsigned)simulation_tick,
                       (unsigned)simulation_ticks,
                       camera_diagnostic_player_before_x,
                       camera_diagnostic_player_before_y,
                       camera_diagnostic_player_after_x,
                       camera_diagnostic_player_after_y,
                       stage_camera_diagnostic_deadband_label(
                           camera_diagnostic_deadband),
                       camera_diagnostic_deadband_delta,
                       camera_diagnostic_deadband_crossed,
                       (int)camera_before_tick_x,
                       (int)camera_before_tick_y,
                       (int)st00_camera.world_x,
                       (int)st00_camera.world_y,
                       camera_diagnostic_delta_x,
                       camera_diagnostic_delta_y,
                       (int)camera_before_tick_min_x,
                       (int)camera_before_tick_max_x,
                       (int)camera_before_tick_min_y,
                       (int)camera_before_tick_max_y,
                       (int)st00_camera.min_x,
                       (int)st00_camera.max_x,
                       (int)st00_camera.min_y,
                       (int)st00_camera.max_y);
                camera_diagnostic_frame_event = 1;
            }
            camera_diagnostic_last_deadband = camera_diagnostic_deadband;
#endif
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            if (selected_character == CHARACTER_NORMAL_X &&
                simulation_input.dpad_dash_requested) {
                if (!diagnostic_dash_active_before && ground_dash_active) {
                    debugf("dash-diag: dash-activated vblank=%u direction=%d "
                           "grounded=%d wall=%d\n",
                           (unsigned)simulation_vblank_count,
                           ground_dash_direction, grounded, wall_state);
                } else {
                    debugf("dash-diag: dash-rejected vblank=%u direction=%d "
                           "grounded=%d wall=%d dash_active_before=%d "
                           "dash_active_after=%d\n",
                           (unsigned)simulation_vblank_count,
                           simulation_input.dpad_dash_direction,
                           grounded, wall_state, diagnostic_dash_active_before,
                           ground_dash_active);
                }
            }
            if (selected_character == CHARACTER_NORMAL_X &&
                (grounded != normal_x_dash_diag_last_grounded ||
                 wall_state != normal_x_dash_diag_last_wall_state ||
                 ground_dash_active != normal_x_dash_diag_last_dash_active)) {
                debugf("dash-diag: state vblank=%u grounded=%d wall=%d "
                       "dash_active=%d\n",
                       (unsigned)simulation_vblank_count, grounded, wall_state,
                       ground_dash_active);
                normal_x_dash_diag_last_grounded = grounded;
                normal_x_dash_diag_last_wall_state = wall_state;
                normal_x_dash_diag_last_dash_active = ground_dash_active;
            }
#endif
            batch_horizontal_position_changed |=
                tick_result.horizontal_position_changed;
            batch_dash_stepped |= tick_result.dash_stepped;

#if STAGE_LOADING_ENABLED
            bool camera_transition =
                !camera_interpolation_valid ||
                camera_before_tick_substage != st00_camera.substage ||
                simulation_camera_substage != st00_camera.substage ||
                render_camera_coordinate_delta(camera_before_tick_x,
                                               st00_camera.world_x) >
                    RENDER_CAMERA_MAX_INTERPOLATED_STEP ||
                render_camera_coordinate_delta(camera_before_tick_y,
                                               st00_camera.world_y) >
                    RENDER_CAMERA_MAX_INTERPOLATED_STEP;
            if (camera_transition) {
                previous_simulation_camera_x = st00_camera.world_x;
                previous_simulation_camera_y = st00_camera.world_y;
            } else {
                previous_simulation_camera_x = camera_before_tick_x;
                previous_simulation_camera_y = camera_before_tick_y;
            }
            current_simulation_camera_x = st00_camera.world_x;
            current_simulation_camera_y = st00_camera.world_y;
            simulation_camera_substage = st00_camera.substage;
            camera_interpolation_valid = true;
#if STAGE_SUBSTAGE == 0
            if (st00_palette_animator_ready) {
                stage_palette_animator_update(&st00_palette_animator);
            }
#endif
#endif

            int tick_dash_animation =
                dash_animation_state != DASH_ANIMATION_NONE ||
                ground_dash_active || tick_result.dash_stepped;
            int tick_animation_moving = moving || tick_dash_animation;
            if (tick_animation_moving != was_moving) {
                animation_ticks = 0;
                was_moving = tick_animation_moving;
            }
            if (!dash_master && tick_dash_animation && walk_loaded_count > 0) {
                animation_ticks++;
                if (animation_ticks >= IDLE_FRAME_TICKS) {
                    animation_ticks = 0;
                    walk_frame_index =
                        (walk_frame_index + 1) % walk_loaded_count;
                }
            } else if (!tick_animation_moving && idle_loaded_count > 1) {
                animation_ticks++;
                if (animation_ticks >= IDLE_FRAME_TICKS) {
                    animation_ticks = 0;
                    idle_frame_index = (idle_frame_index + 1) % idle_loaded_count;
                }
            }
        }
        if (simulation_ticks != 0) {
#if NORMAL_X_DASH_INPUT_DIAGNOSTICS
            if (selected_character == CHARACTER_NORMAL_X &&
                pending_dpad_dash_requested) {
                debugf("dash-diag: pending-consume vblank=%u ticks=%u "
                       "direction=%d\n",
                       (unsigned)simulation_vblank_count,
                       (unsigned)simulation_ticks,
                       pending_dpad_dash_direction);
            }
#endif
            last_simulation_vblank_ticks = simulation_vblank_ticks;
            player_simulation_scheduler_consume(&simulation_scheduler,
                                                simulation_ticks);
            pending_dpad_dash_requested = 0;
            pending_dpad_dash_direction = 0;
            pending_zero_dpad_dash_requested = 0;
            pending_zero_dpad_dash_direction = 0;
        }

#if STAGE_LOADING_ENABLED
        int player_world_x = player_x_fp / PHYSICS_ONE;
        if (camera_interpolation_valid &&
            (simulation_camera_substage != st00_camera.substage ||
             render_camera_coordinate_delta(current_simulation_camera_x,
                                            st00_camera.world_x) >
                 RENDER_CAMERA_MAX_INTERPOLATED_STEP ||
             render_camera_coordinate_delta(current_simulation_camera_y,
                                            st00_camera.world_y) >
                 RENDER_CAMERA_MAX_INTERPOLATED_STEP)) {
            previous_simulation_camera_x = st00_camera.world_x;
            previous_simulation_camera_y = st00_camera.world_y;
            current_simulation_camera_x = st00_camera.world_x;
            current_simulation_camera_y = st00_camera.world_y;
            simulation_camera_substage = st00_camera.substage;
            camera_interpolation_valid = false;
        }

        int render_camera_world_x = st00_camera.world_x;
        int render_camera_world_y = st00_camera.world_y;
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
        uint32_t camera_diagnostic_interpolation_fraction = 0;
        int camera_diagnostic_interpolation_used = 0;
#endif
        if (camera_interpolation_valid) {
            uint32_t camera_fraction = render_camera_interpolation_fraction(
                last_simulation_vblank_ticks);
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
            camera_diagnostic_interpolation_fraction = camera_fraction;
            camera_diagnostic_interpolation_used = 1;
#endif
            render_camera_world_x = render_camera_interpolate_coordinate(
                previous_simulation_camera_x,
                current_simulation_camera_x,
                camera_fraction);
            render_camera_world_y = render_camera_interpolate_coordinate(
                previous_simulation_camera_y,
                current_simulation_camera_y,
                camera_fraction);
        }
        if (st00_renderer_ready &&
            !stage_renderer_set_camera(&st00_renderer,
                                       (int16_t)render_camera_world_x,
                                       (int16_t)render_camera_world_y)) {
            debugf("stage camera: renderer update failed at origin=(%d,%d)\n",
                   render_camera_world_x, render_camera_world_y);
        }
#if STAGE_CAMERA_RUNTIME_DIAGNOSTICS
        if (camera_diagnostic_frame_event) {
            debugf("camera-diag: render vblank=%u interp_used=%d "
                   "fraction=%u/%u previous=(%d,%d) current=(%d,%d) "
                   "final=(%d,%d) snap=%d\n",
                   (unsigned)simulation_vblank_count,
                   camera_diagnostic_interpolation_used,
                   (unsigned)camera_diagnostic_interpolation_fraction,
                   (unsigned)RENDER_CAMERA_FRACTION_ONE,
                   (int)previous_simulation_camera_x,
                   (int)previous_simulation_camera_y,
                   (int)current_simulation_camera_x,
                   (int)current_simulation_camera_y,
                   render_camera_world_x,
                   render_camera_world_y,
                   !camera_diagnostic_interpolation_used);
        }
#endif
#if STAGE_SUBSTAGE == 0
        stage_searchlight_set_camera(&st00_searchlight,
                                     (int16_t)render_camera_world_x,
                                     (int16_t)render_camera_world_y);
#endif
        int camera_world_x = render_camera_world_x;
        int camera_world_y = render_camera_world_y;
#else
        int player_world_x = player_x_fp / PHYSICS_ONE;
        int camera_world_x = 0;
        int camera_world_y = 0;
#endif
        int previous_player_world_x = frame_start_player_x_fp / PHYSICS_ONE;
        int player_x;
#if STAGE_LOADING_ENABLED
        player_x = player_world_x - camera_world_x;
#else
        player_x = player_world_x;
#endif
        int horizontal_position_changed = batch_horizontal_position_changed ||
            player_world_x != previous_player_world_x;
        int dash_animation = dash_animation_state != DASH_ANIMATION_NONE ||
                             ground_dash_active || batch_dash_stepped;
        int animation_moving = moving || dash_animation;
        int player_world_y = player_y_fp / PHYSICS_ONE;
        int player_y;
#if STAGE_LOADING_ENABLED
        player_y = player_world_y - camera_world_y;
#else
        player_y = player_world_y;
#endif

        uint32_t projectile_vblank_count = display_vblank_count;
        uint32_t projectile_elapsed_vblanks =
            projectile_vblank_count - last_normal_x_projectile_vblank_count;
        last_normal_x_projectile_vblank_count = projectile_vblank_count;
        if (selected_character == CHARACTER_NORMAL_X) {
            update_normal_x_projectiles(
                normal_x_projectiles, projectile_elapsed_vblanks,
                player_x_fp, player_y_fp, camera_world_x);
#if STAGE_LOADING_ENABLED
            if (st00_collision_ready) {
                for (int projectile_index = 0;
                     projectile_index < NORMAL_X_PROJECTILE_COUNT;
                     projectile_index++) {
                    NormalXBusterProjectile *projectile =
                        &normal_x_projectiles[projectile_index];
                    if (!projectile->active || !projectile->launched) {
                        continue;
                    }
                    combat_attack_t attack = {
                        .x = normal_x_projectile_combat_origin_x(projectile),
                        .y = normal_x_projectile_combat_origin_y(projectile),
                        .local_box = normal_x_projectile_combat_box(
                            projectile->effect),
                        .facing_left = projectile->facing_left != 0,
                        .token = projectile->combat_token,
                        .weapon_id = projectile->effect == NORMAL_X_BUSTER_EFFECT_LOW
                            ? 0x00 : projectile->effect == NORMAL_X_BUSTER_EFFECT_MID
                                ? 0x09 : 0x12,
                        .consumes_on_hit = true,
                    };
                    if (stage_objects_apply_attack(&st00_objects,
                                                   &st00_stage, &attack)) {
                        projectile->active = 0;
                    }
                }
            }
#endif
        } else {
            for (int i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++) {
                normal_x_projectiles[i].active = 0;
            }
        }
#if STAGE_LOADING_ENABLED
        /* Advance existing effects before consuming this frame's destruction
         * events.  Newly spawned PS1 explosions therefore retain their full
         * first-frame duration. */
        combat_effects_update(&combat_effects);
        if (st00_collision_ready) {
            stage_objects_update(&st00_objects, &st00_stage);
            stage_visual_event_t visual_event;
            while (stage_objects_pop_visual_event(&st00_objects,
                                                   &visual_event)) {
                if (visual_event.type == STAGE_VISUAL_EVENT_EXPLOSION) {
                    bool spawned = combat_effects_spawn_explosion(
                        &combat_effects, visual_event.world_x,
                        visual_event.world_y, visual_event.variant);
#if STAGE_EFFECT_RUNTIME_DIAGNOSTICS
                    debugf("core effect spawn: variant=%u world=(%d,%d) result=%s\n",
                           (unsigned)visual_event.variant,
                           visual_event.world_x, visual_event.world_y,
                           spawned ? "active" : "dropped");
#else
                    (void)spawned;
#endif
                }
            }
        }
#endif

        // ====================================================================
        // STAGE 4: ANIMATION TIMERS AND LAYERED RENDERING
        // ====================================================================
        int zero_frame_id = -1;
        int desired_wall_animation_id =
            wall_state == WALL_STATE_CLING ? 0x0D :
            (wall_state == WALL_STATE_JUMP_PUSH ||
             wall_state == WALL_STATE_JUMP_RISE) ? 0x0E :
            wall_state == WALL_STATE_SLIDE ? 0x0F : 0;
        if (desired_wall_animation_id != wall_animation_id) {
            wall_animation_id = desired_wall_animation_id;
            wall_animation_step = 0;
            wall_animation_ticks = 0;
            last_wall_animation_vblank_count = display_vblank_count;
        }
        if (wall_animation_id != 0) {
            uint32_t elapsed_vblanks = display_vblank_count -
                last_wall_animation_vblank_count;
            last_wall_animation_vblank_count = display_vblank_count;
            if (selected_character == CHARACTER_ZERO) {
                int frame_count = zero_wall_animation_frame_counts[
                    wall_animation_id - 0x0D];
                while (elapsed_vblanks-- > 0) {
                    const WallSpriteFrameDef *frame =
                        &zero_wall_animation_frames[wall_animation_id - 0x0D]
                            [wall_animation_step];
                    wall_animation_ticks++;
                    if (wall_animation_ticks >= frame->duration) {
                        wall_animation_ticks = 0;
                        if (frame->relative_step != 0) {
                            wall_animation_step += frame->relative_step;
                            if (wall_animation_step < 0 ||
                                wall_animation_step >= frame_count) {
                                /* The audited wall tables only use valid
                                 * relative steps. Keep a safe fallback if a
                                 * generated table is ever malformed. */
                                wall_animation_step = frame_count - 1;
                            }
                        }
                    }
                }
            } else {
                const WallAtlasAnimationDef *animation =
                    &x_wall_animations[wall_animation_id - 0x0D];
                while (elapsed_vblanks-- > 0) {
                    const WallAtlasFrameDef *frame =
                        &animation->frames[wall_animation_step];
                    wall_animation_ticks++;
                    if (wall_animation_ticks >= frame->duration) {
                        wall_animation_ticks = 0;
                        if (frame->relative_step != 0) {
                            wall_animation_step += frame->relative_step;
                            if (wall_animation_step < 0 ||
                                wall_animation_step >= animation->frame_count) {
                                wall_animation_step = animation->frame_count - 1;
                            }
                        }
                    }
                }
            }
        }
        if (selected_character == CHARACTER_ZERO) {
            uint32_t vblank_count = display_vblank_count;
            if (zero_saber_active) {
                const int *durations;
                const uint8_t *events;
                int sequence_count;
                if (zero_saber_just_started) {
                    last_zero_saber_vblank_count = vblank_count;
                    zero_saber_just_started = 0;
                } else {
                    uint32_t elapsed_vblanks = vblank_count - last_zero_saber_vblank_count;
                    last_zero_saber_vblank_count = vblank_count;
                    zero_saber_player_timing(zero_saber_animation_index, &durations,
                                             &events, &sequence_count);
                    while (elapsed_vblanks-- > 0 && zero_saber_active) {
                        zero_saber_ticks++;
                        if (zero_saber_ticks >= durations[zero_saber_step]) {
                            zero_saber_ticks = 0;
                            zero_saber_step++;
                            if (zero_saber_step >= sequence_count - 1) {
                                zero_saber_active = 0;
                                zero_saber_weapon_active = 0;
                                zero_animation_id = moving && !dash_animation ? 0x07 : 0;
                                zero_animation_step = 0;
                                zero_animation_ticks = 0;
                                zero_idle_step = 0;
                                zero_idle_ticks = 0;
                                last_zero_idle_vblank_count = vblank_count;
                                if (zero_animation_id == 0x07) {
                                    zero_frame_id = zero_walk_start_frames[0];
                                }
                                break;
                            }
                        }
                    }
                }
                if (zero_saber_active) {
                    zero_saber_player_timing(zero_saber_animation_index, &durations,
                                             &events, &sequence_count);
                    if ((events[zero_saber_step] & 0x80) && !zero_saber_weapon_active) {
                        zero_saber_weapon_active = 1;
                        zero_saber_weapon_animation_index = 0;
                        zero_saber_weapon_step = 0;
                        zero_saber_weapon_ticks = 0;
                        zero_saber_weapon_just_started = 1;
                        last_zero_saber_weapon_vblank_count = vblank_count;
                    }
                    if (pressed.b && (events[zero_saber_step] & 0x20) &&
                        zero_saber_animation_index < ZERO_SABER_ANIMATION_COUNT - 1) {
                        zero_saber_animation_index++;
                        zero_saber_step = 0;
                        zero_saber_ticks = 0;
                        zero_saber_just_started = 1;
                        last_zero_saber_vblank_count = vblank_count;
                        zero_saber_weapon_active = 1;
                        zero_saber_weapon_animation_index = zero_saber_animation_index;
                        zero_saber_weapon_step = 0;
                        zero_saber_weapon_ticks = 0;
                        zero_saber_weapon_just_started = 1;
                        last_zero_saber_weapon_vblank_count = vblank_count;
                    }
                }
                if (zero_saber_weapon_active) {
                    const int *weapon_durations;
                    int weapon_count;
                    if (zero_saber_weapon_just_started) {
                        last_zero_saber_weapon_vblank_count = vblank_count;
                        zero_saber_weapon_just_started = 0;
                    } else {
                        uint32_t elapsed_vblanks = vblank_count - last_zero_saber_weapon_vblank_count;
                        last_zero_saber_weapon_vblank_count = vblank_count;
                        zero_saber_weapon_timing(zero_saber_weapon_animation_index,
                                                 &weapon_durations, &weapon_count);
                        while (elapsed_vblanks-- > 0 && zero_saber_weapon_active) {
                            zero_saber_weapon_ticks++;
                            if (zero_saber_weapon_ticks >= weapon_durations[zero_saber_weapon_step]) {
                                zero_saber_weapon_ticks = 0;
                                zero_saber_weapon_step++;
                                if (zero_saber_weapon_step >= weapon_count - 1) {
                                    zero_saber_weapon_active = 0;
                                }
                            }
                        }
                    }
                }
            } else {
        if (!grounded) {
            int wanted_animation = air_animation == AIR_ANIMATION_FALL ? 0x0B : 0x0A;
            if (zero_animation_id != wanted_animation) {
                zero_animation_id = wanted_animation;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
                if (wanted_animation == 0x0A) {
                    last_zero_idle_vblank_count = vblank_count;
                }
            }
        } else if (!zero_was_grounded) {
            zero_animation_id = moving ? 0x07 : 0;
            zero_animation_step = 0;
            zero_animation_ticks = 0;
            if (!moving) {
                zero_idle_step = 0;
                zero_idle_ticks = 0;
            }
            last_zero_idle_vblank_count = vblank_count;
        } else if (moving && !dash_animation) {
            if (zero_animation_id == 0 || zero_animation_id == 0x09) {
                zero_animation_id = 0x07;
                zero_animation_step = 0;
                zero_animation_ticks = 0;
            }
        } else if (!moving && (zero_animation_id == 0x07 || zero_animation_id == 0x08)) {
            zero_animation_id = 0;
            zero_animation_step = 0;
            zero_animation_ticks = 0;
        }

        if (zero_animation_id == 0) {
            if (zero_idle_just_started) {
                last_zero_idle_vblank_count = vblank_count;
                zero_idle_just_started = 0;
            } else {
                uint32_t elapsed_vblanks = vblank_count - last_zero_idle_vblank_count;
                last_zero_idle_vblank_count = vblank_count;
                while (elapsed_vblanks-- > 0) {
                    zero_idle_ticks++;
                    if (zero_idle_ticks >= zero_idle_frame_durations[zero_idle_step]) {
                        zero_idle_ticks = 0;
                        zero_idle_step++;
                        if (zero_idle_step >= ZERO_IDLE_STEP_COUNT) zero_idle_step = 1;
                    }
                }
            }
        } else {
            const int *sequence_frames, *sequence_durations;
            int sequence_count;
            zero_animation_sequence(zero_animation_id, &sequence_frames,
                                    &sequence_durations, &sequence_count);
            uint32_t elapsed_vblanks = vblank_count - last_zero_idle_vblank_count;
            last_zero_idle_vblank_count = vblank_count;
            while (elapsed_vblanks-- > 0) {
                zero_animation_ticks++;
                if (zero_animation_ticks >= sequence_durations[zero_animation_step]) {
                    zero_animation_ticks = 0;
                    if (zero_animation_id == 0x07 && zero_animation_step == 1) {
                        zero_animation_id = 0x08;
                        zero_animation_step = 0;
                        break;
                    }
                    zero_animation_step++;
                    if (zero_animation_step >= sequence_count) {
                        if (zero_animation_id == 0x07) {
                            zero_animation_id = 0x08;
                            zero_animation_step = 0;
                        } else if (zero_animation_id == 0x08) {
                            zero_animation_step = 0;
                        } else if (zero_animation_id == 0x0A) {
                            zero_animation_step = 3;
                        } else if (zero_animation_id == 0x0B) {
                            zero_animation_step = 5;
                        } else if (zero_animation_id == 0x0C) {
                            zero_animation_id = 0x09;
                            zero_animation_step = 0;
                        } else {
                            zero_animation_id = 0;
                            zero_animation_step = 0;
                            zero_idle_step = 0;
                            zero_idle_ticks = 0;
                        }
                    }
                }
            }
            if (zero_animation_id != 0) {
                zero_animation_sequence(zero_animation_id, &sequence_frames,
                                        &sequence_durations, &sequence_count);
                zero_frame_id = sequence_frames[zero_animation_step];
            }
        }
            }
            if (ground_dash_active && zero_dash_animation_id != 0x10) {
                zero_dash_animation_id = 0x10;
                zero_dash_animation_step = 0;
                zero_dash_animation_ticks = 0;
                zero_dash_animation_just_started = 1;
            } else if (!ground_dash_active &&
                       dash_animation_state == DASH_ANIMATION_END &&
                       zero_dash_animation_id != 0x11) {
                zero_dash_animation_id = 0x11;
                zero_dash_animation_step = 0;
                zero_dash_animation_ticks = 0;
                zero_dash_animation_just_started = 1;
            }

            // Pause Zero's ground-dash sequence in the air so jump/fall poses
            // remain visible; resume the dash timing after landing if active.
            if (!grounded) {
                last_zero_dash_vblank_count = vblank_count;
            } else if (zero_dash_animation_id == 0x10 ||
                       zero_dash_animation_id == 0x11) {
                if (zero_dash_animation_just_started) {
                    last_zero_dash_vblank_count = vblank_count;
                    zero_dash_animation_just_started = 0;
                } else {
                    uint32_t elapsed_vblanks =
                        vblank_count - last_zero_dash_vblank_count;
                    last_zero_dash_vblank_count = vblank_count;
                    while (elapsed_vblanks-- > 0 &&
                           zero_dash_animation_id != 0) {
                        const int *durations = zero_dash_animation_id == 0x10
                            ? zero_dash_start_loop_durations
                            : zero_dash_end_durations;
                        int frame_count = zero_dash_animation_id == 0x10
                            ? (int)(sizeof(zero_dash_start_loop_frames) /
                                    sizeof(zero_dash_start_loop_frames[0]))
                            : (int)(sizeof(zero_dash_end_frames) /
                                    sizeof(zero_dash_end_frames[0]));
                        zero_dash_animation_ticks++;
                        if (zero_dash_animation_ticks >=
                            durations[zero_dash_animation_step]) {
                            zero_dash_animation_ticks = 0;
                            zero_dash_animation_step++;
                            if (zero_dash_animation_id == 0x10 &&
                                zero_dash_animation_step >= frame_count) {
                                zero_dash_animation_step = 8;
                            } else if (zero_dash_animation_id == 0x11 &&
                                       zero_dash_animation_step >= frame_count) {
                                zero_dash_animation_id = 0;
                                zero_dash_animation_step = 0;
                            }
                        }
                    }
                }
                if (grounded && zero_dash_animation_id == 0x10) {
                    zero_frame_id = zero_dash_start_loop_frames[
                        zero_dash_animation_step];
                } else if (grounded && zero_dash_animation_id == 0x11) {
                    zero_frame_id = zero_dash_end_frames[
                        zero_dash_animation_step];
                }
            }
            zero_was_grounded = grounded;
        }

        int walking_state = grounded && moving && horizontal_position_changed &&
                            !dash_animation;
        int entering_walking_state = walking_state && !was_walking_state;
        if (entering_walking_state) {
            walk_animation_step = 0;
            walk_frame_index = walk_frame_sequence[0];
            walk_animation_ticks = 0;
        }

        was_walking_state = walking_state;

        if (dash_animation_state != DASH_ANIMATION_NONE) {
            uint32_t vblank_count = display_vblank_count;
            if (dash_animation_just_started) {
                last_dash_vblank_count = vblank_count;
                dash_animation_just_started = 0;
            } else {
                uint32_t elapsed_vblanks = vblank_count - last_dash_vblank_count;
                last_dash_vblank_count = vblank_count;
                while (elapsed_vblanks-- > 0 &&
                       dash_animation_state != DASH_ANIMATION_NONE) {
                    const int *durations;
                    int frame_count;
                    if (dash_animation_state == DASH_ANIMATION_START) {
                        durations = dash_start_durations;
                        frame_count = DASH_START_LEN;
                    } else if (dash_animation_state == DASH_ANIMATION_LOOP) {
                        durations = dash_loop_durations;
                        frame_count = DASH_LOOP_LEN;
                    } else {
                        durations = dash_end_durations;
                        frame_count = DASH_END_LEN;
                    }
                    dash_animation_ticks++;
                    if (dash_animation_ticks >= durations[dash_animation_step]) {
                        dash_animation_ticks = 0;
                        dash_animation_step++;
                        if (dash_animation_step >= frame_count) {
                            if (dash_animation_state == DASH_ANIMATION_START) {
                                dash_animation_state = DASH_ANIMATION_LOOP;
                                dash_animation_step = 0;
                            } else if (dash_animation_state == DASH_ANIMATION_LOOP &&
                                       ground_dash_active) {
                                // Keep the active poses visible until dash
                                // physics ends and switches the phase to END.
                                dash_animation_step = 0;
                            } else {
                                dash_animation_state = DASH_ANIMATION_NONE;
                                dash_animation_step = 0;
                            }
                        }
                    }
                }
            }
        }
        dash_animation = dash_animation_state != DASH_ANIMATION_NONE ||
                        ground_dash_active || batch_dash_stepped;

        if (selected_character == CHARACTER_FOURTH_ARMOR && fourth_armor_master) {
            FourthArmorAnimation next_animation;
            if (!grounded) {
                next_animation = air_animation == AIR_ANIMATION_JUMP
                    ? FOURTH_ANIMATION_JUMP : FOURTH_ANIMATION_FALL;
            } else if (dash_animation_state == DASH_ANIMATION_END) {
                next_animation = FOURTH_ANIMATION_DASH_END;
            } else if (dash_animation) {
                next_animation = FOURTH_ANIMATION_DASH;
            } else if (walking_state) {
                next_animation = FOURTH_ANIMATION_WALK;
            } else {
                next_animation = FOURTH_ANIMATION_IDLE;
            }

            if (next_animation != fourth_animation) {
                fourth_animation = next_animation;
                fourth_animation_step = 0;
                fourth_animation_ticks = 0;
                fourth_dash_looping = 0;
                fourth_animation_just_started = 1;
            }

            uint32_t vblank_count = display_vblank_count;
            if (fourth_animation_just_started) {
                last_fourth_animation_vblank_count = vblank_count;
                fourth_animation_just_started = 0;
            } else {
                uint32_t elapsed_vblanks = vblank_count - last_fourth_animation_vblank_count;
                last_fourth_animation_vblank_count = vblank_count;

                while (elapsed_vblanks-- > 0) {
                    const int *durations;
                    int frame_count;
                    int looping = 0;
                    switch (fourth_animation) {
                        case FOURTH_ANIMATION_IDLE:
                            durations = fourth_idle_durations;
                            frame_count = (int)(sizeof(fourth_idle_frames) / sizeof(fourth_idle_frames[0]));
                            looping = 1;
                            break;
                        case FOURTH_ANIMATION_WALK:
                            durations = fourth_walk_durations;
                            frame_count = (int)(sizeof(fourth_walk_frames) / sizeof(fourth_walk_frames[0]));
                            looping = 1;
                            break;
                        case FOURTH_ANIMATION_JUMP:
                            durations = fourth_jump_durations;
                            frame_count = (int)(sizeof(fourth_jump_frames) / sizeof(fourth_jump_frames[0]));
                            break;
                        case FOURTH_ANIMATION_FALL:
                            durations = fourth_fall_durations;
                            frame_count = (int)(sizeof(fourth_fall_frames) / sizeof(fourth_fall_frames[0]));
                            break;
                        case FOURTH_ANIMATION_DASH_END:
                            durations = fourth_dash_end_durations;
                            frame_count = (int)(sizeof(fourth_dash_end_frames) / sizeof(fourth_dash_end_frames[0]));
                            break;
                        default:
                            if (fourth_dash_looping) {
                                durations = fourth_dash_loop_durations;
                                frame_count = (int)(sizeof(fourth_dash_loop_frames) / sizeof(fourth_dash_loop_frames[0]));
                                looping = 1;
                            } else {
                                durations = fourth_dash_start_durations;
                                frame_count = (int)(sizeof(fourth_dash_start_frames) / sizeof(fourth_dash_start_frames[0]));
                            }
                            break;
                    }

                    fourth_animation_ticks++;
                    if (fourth_animation_ticks >= durations[fourth_animation_step]) {
                        fourth_animation_ticks = 0;
                        fourth_animation_step++;
                        if (fourth_animation_step >= frame_count) {
                            if (fourth_animation == FOURTH_ANIMATION_DASH && !fourth_dash_looping) {
                                fourth_dash_looping = 1;
                                fourth_animation_step = 0;
                            } else if (looping) {
                                fourth_animation_step = 0;
                            } else {
                                fourth_animation_step = frame_count - 1;
                            }
                        }
                    }
                }
            }

            switch (fourth_animation) {
                case FOURTH_ANIMATION_IDLE:
                    fourth_frame_index = fourth_idle_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_WALK:
                    fourth_frame_index = fourth_walk_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_JUMP:
                    fourth_frame_index = fourth_jump_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_FALL:
                    fourth_frame_index = fourth_fall_frames[fourth_animation_step];
                    break;
                case FOURTH_ANIMATION_DASH_END:
                    fourth_frame_index = fourth_dash_end_frames[fourth_animation_step];
                    break;
                default:
                    fourth_frame_index = fourth_dash_looping
                        ? fourth_dash_loop_frames[fourth_animation_step]
                        : fourth_dash_start_frames[fourth_animation_step];
                    break;
            }
        }

        if (shoot_active && (!grounded || moving || ground_dash_active)) {
            shoot_active = 0;
            shoot_step = 0;
            shoot_ticks = 0;
            shoot_pose_ticks = 0;
            shoot_just_started = 0;
        }

        if (shoot_active) {
            uint32_t vblank_count = display_vblank_count;

            if (shoot_just_started) {
                last_shoot_vblank_count = vblank_count;
                shoot_just_started = 0;
            } else {
                uint32_t elapsed_vblanks =
                    vblank_count - last_shoot_vblank_count;

                if (elapsed_vblanks > 0) {
                    last_shoot_vblank_count = vblank_count;

                    while (elapsed_vblanks-- > 0 && shoot_active) {
                        shoot_pose_ticks++;
                        shoot_ticks++;

                        if (shoot_pose_ticks >= shoot_pose_limit) {
                            shoot_active = 0;
                            shoot_step = 0;
                            shoot_ticks = 0;
                            shoot_pose_ticks = 0;
                            shoot_charge_ticks = 0;
                        } else {
                            const int *sequence_ticks = shoot_seq_ticks;
                            int sequence_length = NORMAL_SHOOT_SEQ_LEN;
                            if (shoot_charge_ticks == BUSTER_CHARGE_MAX_TICKS) {
                                sequence_ticks = full_shoot_seq_ticks;
                                sequence_length = 7;
                            } else if (shoot_charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS) {
                                sequence_ticks = partial_shoot_seq_ticks;
                                sequence_length = PARTIAL_SHOOT_SEQ_LEN;
                            }
                            if (shoot_ticks >= sequence_ticks[shoot_step]) {
                                shoot_ticks = 0;
                                if (shoot_charge_ticks < BUSTER_CHARGE_PARTIAL_TICKS) {
                                    shoot_step = (shoot_step + 1) % sequence_length;
                                } else if (shoot_step < sequence_length - 1) {
                                    shoot_step++;
                                }
                            }
                        }
                    }
                }
            }

        }
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            if (fourth_shoot_release_pending && fourth_shoot_cooldown_ticks == 0 &&
                grounded && !moving && !dash_animation) {
                fourth_shoot_release_pending = 0;
                fourth_buster_shoot_animation =
                    fourth_pending_shot_charge_ticks >= BUSTER_CHARGE_FULL_TICKS
                        ? 0x5B
                        : fourth_pending_shot_charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS
                            ? 0x5A : 0x58;
                fourth_buster_shoot_active = 1;
                fourth_buster_shoot_step = 0;
                fourth_buster_shoot_ticks = 0;
                fourth_buster_shoot_pose_ticks = 0;
                fourth_buster_shoot_pose_limit =
                    fourth_buster_shoot_animation == 0x5B
                        ? FULL_SHOOT_ATTACK_POSE_TICKS
                        : fourth_buster_shoot_animation == 0x5A
                            ? PARTIAL_SHOOT_ATTACK_POSE_TICKS
                            : SHOOT_ATTACK_POSE_TICKS;
                last_fourth_buster_shoot_vblank_count = display_vblank_count;
                fourth_shoot_cooldown_ticks = 6;
                last_fourth_shoot_input_vblank_count = display_vblank_count;
            }

            if (fourth_buster_shoot_active &&
                (!grounded || moving || dash_animation)) {
                fourth_buster_shoot_active = 0;
                fourth_buster_shoot_step = 0;
                fourth_buster_shoot_ticks = 0;
                fourth_buster_shoot_pose_ticks = 0;
            }

            if (fourth_buster_shoot_active) {
                uint32_t elapsed_vblanks = display_vblank_count -
                    last_fourth_buster_shoot_vblank_count;
                last_fourth_buster_shoot_vblank_count = display_vblank_count;
                const int *durations;
                int frame_count;
                if (fourth_buster_shoot_animation == 0x5B) {
                    durations = fourth_buster_5b_durations;
                    frame_count = (int)(sizeof(fourth_buster_5b_frames) /
                                        sizeof(fourth_buster_5b_frames[0]));
                } else if (fourth_buster_shoot_animation == 0x5A) {
                    durations = fourth_buster_5a_durations;
                    frame_count = (int)(sizeof(fourth_buster_5a_frames) /
                                        sizeof(fourth_buster_5a_frames[0]));
                } else {
                    durations = fourth_buster_58_durations;
                    frame_count = (int)(sizeof(fourth_buster_58_frames) /
                                        sizeof(fourth_buster_58_frames[0]));
                }
                while (elapsed_vblanks-- > 0 && fourth_buster_shoot_active) {
                    fourth_buster_shoot_pose_ticks++;
                    if (fourth_buster_shoot_pose_ticks >=
                        fourth_buster_shoot_pose_limit) {
                        fourth_buster_shoot_active = 0;
                        fourth_buster_shoot_step = 0;
                        fourth_buster_shoot_ticks = 0;
                        fourth_buster_shoot_pose_ticks = 0;
                        break;
                    }
                    fourth_buster_shoot_ticks++;
                    if (fourth_buster_shoot_ticks >=
                        durations[fourth_buster_shoot_step]) {
                        fourth_buster_shoot_ticks = 0;
                        fourth_buster_shoot_step++;
                        if (fourth_buster_shoot_step >= frame_count) {
                            fourth_buster_shoot_active = 0;
                            fourth_buster_shoot_step = 0;
                        }
                    }
                }
            }
            if (fourth_buster_shoot_active) {
                if (fourth_buster_shoot_animation == 0x5B) {
                    fourth_frame_index =
                        fourth_buster_5b_frames[fourth_buster_shoot_step];
                } else if (fourth_buster_shoot_animation == 0x5A) {
                    fourth_frame_index =
                        fourth_buster_5a_frames[fourth_buster_shoot_step];
                } else {
                    fourth_frame_index =
                        fourth_buster_58_frames[fourth_buster_shoot_step];
                }
            }
        } else {
            fourth_buster_shoot_active = 0;
            fourth_buster_shoot_step = 0;
            fourth_buster_shoot_ticks = 0;
            fourth_buster_shoot_pose_ticks = 0;
        }
#if STAGE_LOADING_ENABLED
        if (st00_collision_ready && selected_character == CHARACTER_ZERO &&
            zero_saber_weapon_active) {
            bool saber_hitbox_active;
            combat_box_t saber_box = stage_zero_saber_hitbox(
                zero_saber_weapon_animation_index, zero_saber_weapon_step,
                &saber_hitbox_active);
            if (saber_hitbox_active) {
                combat_attack_t attack = {
                    .x = player_x_fp / PHYSICS_ONE,
                    .y = player_y_fp / PHYSICS_ONE,
                    .local_box = saber_box,
                    .facing_left = facing_left != 0,
                    .token = 0x100000u +
                        (uint32_t)zero_saber_weapon_animation_index * 0x100u +
                        (uint32_t)zero_saber_weapon_step,
                    .weapon_id = (uint8_t)(0x18 +
                        zero_saber_weapon_animation_index),
                    .consumes_on_hit = false,
                };
                (void)stage_objects_apply_attack(&st00_objects,
                                                 &st00_stage, &attack);
            }
        }
#endif
        surface_t *disp = display_get();
#if (STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING) && \
    STAGE_LOADING_ENABLED
        /* libdragon measures time since the last complete display frame.
         * This is sampled once per frame, immediately after display_get(). */
        uint32_t frame_duration_us = (uint32_t)(
            display_get_delta_time() * 1000000.0f + 0.5f);
#endif

        // Normal X walking animation: 2 startup poses, then 14-pose loop.
        // The dedicated moving-shot state owns its own timing below.
        if (walking_state && !normal_x_walk_shoot_active) {
            uint32_t vblank_count = display_vblank_count;

            if (entering_walking_state) {
                last_walk_vblank_count = vblank_count;
            } else {
                uint32_t elapsed_vblanks =
                    vblank_count - last_walk_vblank_count;

                if (elapsed_vblanks > 0) {
                    last_walk_vblank_count = vblank_count;

                    while (elapsed_vblanks-- > 0) {
                        walk_animation_ticks++;

                        if (walk_animation_ticks >=
                            walk_frame_durations[walk_animation_step]) {

                            walk_animation_ticks = 0;

                            if (walk_animation_step <
                                WALK_START_STEP_COUNT) {
                                walk_animation_step++;
                            } else {
                                walk_animation_step =
                                    WALK_START_STEP_COUNT +
                                    ((walk_animation_step -
                                      WALK_START_STEP_COUNT + 1) %
                                     WALK_LOOP_STEP_COUNT);
                            }

                            walk_frame_index =
                                walk_frame_sequence[walk_animation_step];
                        }
                    }
                }
            }
        } else if (!normal_x_walk_shoot_active) {
            last_walk_vblank_count = display_vblank_count;
        }

        if (normal_x_walk_shoot_active) {
            uint32_t vblank_count = display_vblank_count;
            uint32_t elapsed_vblanks = vblank_count -
                last_normal_x_walk_shoot_vblank_count;
            last_normal_x_walk_shoot_vblank_count = vblank_count;

            if (!shoot_held) {
                if (elapsed_vblanks >=
                    (uint32_t)normal_x_walk_shoot_grace_vblanks) {
                    normal_x_walk_shoot_grace_vblanks = 0;
                } else {
                    normal_x_walk_shoot_grace_vblanks -=
                        (int)elapsed_vblanks;
                }
            }

            if (selected_character != CHARACTER_NORMAL_X || !grounded ||
                !moving || normal_x_walk_shoot_grace_vblanks <= 0 ||
                ground_dash_active) {
                // Map the dedicated sequence back onto the ordinary walking
                // progression before leaving it.  The loop steps are
                // phase-aligned with normal walking; startup steps clamp to
                // the ordinary two-step startup.
                if (normal_x_walk_shoot_starting) {
                    walk_animation_step = normal_x_walk_shoot_start_step;
                    if (walk_animation_step > WALK_START_STEP_COUNT) {
                        walk_animation_step = WALK_START_STEP_COUNT;
                    }
                } else {
                    walk_animation_step = WALK_START_STEP_COUNT +
                        normal_x_walk_shoot_loop_step;
                }
                walk_frame_index = walk_frame_sequence[walk_animation_step];
                walk_animation_ticks = 0;
                normal_x_walk_shoot_active = 0;
                normal_x_walk_shoot_starting = 0;
                normal_x_walk_shoot_start_step = 0;
                normal_x_walk_shoot_loop_step = 0;
                normal_x_walk_shoot_ticks = 0;
                normal_x_walk_shoot_grace_vblanks = 0;
                last_normal_x_walk_shoot_vblank_count = display_vblank_count;
            } else {
                while (elapsed_vblanks-- > 0) {
                    const int *durations = normal_x_walk_shoot_starting
                        ? normal_x_walk_shoot_start_durations
                        : normal_x_walk_shoot_loop_durations;
                    int step_count = normal_x_walk_shoot_starting
                        ? NORMAL_X_WALK_SHOOT_START_STEP_COUNT
                        : NORMAL_X_WALK_SHOOT_LOOP_STEP_COUNT;

                    normal_x_walk_shoot_ticks++;
                    if (normal_x_walk_shoot_ticks <
                        durations[normal_x_walk_shoot_starting
                            ? normal_x_walk_shoot_start_step
                            : normal_x_walk_shoot_loop_step]) {
                        continue;
                    }

                    normal_x_walk_shoot_ticks = 0;
                    if (normal_x_walk_shoot_starting) {
                        // Animation 0x77's third entry repeats frame 004 with
                        // duration 96 and relative_step -1.  It is the PS1
                        // terminal transition marker: once visible startup
                        // steps 002/004 finish, enter animation 0x78 rather
                        // than displaying the marker as a long idle hold.
                        if (normal_x_walk_shoot_start_step < step_count - 2) {
                            normal_x_walk_shoot_start_step++;
                        } else {
                            normal_x_walk_shoot_starting = 0;
                            normal_x_walk_shoot_loop_step = 0;
                        }
                    } else {
                        normal_x_walk_shoot_loop_step =
                            (normal_x_walk_shoot_loop_step + 1) % step_count;
                    }
                }

                if (normal_x_walk_shoot_starting) {
                    walk_animation_step = normal_x_walk_shoot_start_step;
                } else {
                    walk_animation_step = WALK_START_STEP_COUNT +
                        normal_x_walk_shoot_loop_step;
                }
                walk_frame_index = walk_frame_sequence[walk_animation_step];
            }
        }

        rdpq_attach(disp, NULL);
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            rdpq_clear(RGBA32(0, 0, 0, 255));
        } else {
            rdpq_clear((color_t){0, 0, 0, 0});
        }

#if STAGE_LOADING_ENABLED
        /* Destruction changed CPU-side collision immediately.  Consume the
         * renderer notification only after attachment, before any stage draw;
         * this path never fences, frees, or reallocates RDP-owned resources. */
        if (st00_renderer_ready) {
            uint8_t pending_effects =
                stage_objects_pending_tile_effects(&st00_objects);
            if (pending_effects &&
                stage_renderer_sync_tile_effects(&st00_renderer,
                                                 pending_effects)) {
                stage_objects_clear_tile_effects(&st00_objects,
                                                pending_effects);
            }
        }
#endif

#if STAGE_GLASS_BLEND_DIAGNOSTIC && STAGE_LOADING_ENABLED && \
    STAGE_SUBSTAGE == 0
        if (st00_renderer_ready) {
            stage_glass_blend_diagnostic_run(&st00_renderer, disp);
            /* The isolated diagnostic fully detaches and synchronizes each
             * test target before returning.  There is no active attachment
             * left for rdpq_detach_show(); schedule the completed display
             * surface directly. */
            display_show(disp);
            continue;
        }
#endif

#if STAGE_LOADING_ENABLED
        if (st00_renderer_ready) {
#if STAGE_SUBSTAGE == 0
            stage_draw_st00_sky();
#endif
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING || \
    STAGE_RENDERER_DIAGNOSTIC_PATH
            stage_renderer_draw_phase_diagnostic(
                &st00_renderer, STAGE_RENDER_PHASE_PRE_PLAYER,
                0);
#else
            stage_renderer_draw_phase(
                &st00_renderer, STAGE_RENDER_PHASE_PRE_PLAYER);
#endif
#if STAGE_SUBSTAGE == 0
            stage_searchlight_draw(&st00_searchlight);
#endif
        }
#endif
        render_queue_reset(&player_render_queue);

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
        fourth_component_diagnostic_active =
            selected_character == CHARACTER_FOURTH_ARMOR;
        fourth_component_diagnostic_submitted = 0;
        fourth_component_diagnostic_immediate = 0;
        fourth_component_diagnostic_emitted = 0;
#endif
#if PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED || \
    PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED || PLAYER_RENDER_QUEUE_BUCKET_TEST
        if (selected_character == CHARACTER_ZERO) {
            /* Zero is intentionally kept on the legacy submission order. */
            player_render_queue.mode = RENDER_QUEUE_FIXED_ORDER;
        } else if (selected_character == CHARACTER_NORMAL_X &&
            (PLAYER_RENDER_QUEUE_NORMAL_X_BUCKETED ||
             PLAYER_RENDER_QUEUE_BUCKET_TEST)) {
            player_render_queue.mode = RENDER_QUEUE_BUCKETED_ORDER;
        } else if (selected_character == CHARACTER_FOURTH_ARMOR &&
                   PLAYER_RENDER_QUEUE_FOURTH_ARMOR_BUCKETED) {
            player_render_queue.mode = RENDER_QUEUE_BUCKETED_ORDER;
        } else {
            player_render_queue.mode = RENDER_QUEUE_FIXED_ORDER;
        }
#else
        player_render_queue.mode = RENDER_QUEUE_FIXED_ORDER;
#endif
        int selected_charge_ticks = charge_ticks;
        if (selected_character == CHARACTER_NORMAL_X && !shoot_held) {
            if (shoot_release_pending) {
                selected_charge_ticks = pending_shot_charge_ticks;
            } else if (shoot_active) {
                selected_charge_ticks = shoot_charge_ticks;
            }
        }

        int flip_x = !facing_left;
        sprite_t *base_sheet = NULL;
        const SpriteRect *active_rect = NULL;
        sprite_t *wall_x_sheet = NULL;
        const WallAtlasFrameDef *wall_x_frame = NULL;
        sprite_t *wall_x_layers[NORMAL_X_WALL_LAYER_COUNT] = { 0 };
        int wall_x_layered = 0;
        const WallSpriteFrameDef *wall_zero_frame = NULL;
        int wall_x_rendering = 0;
        int wall_rendering = wall_animation_id != 0;
        const FourthArmorAtlasFrame *fourth_active_frame = NULL;
        FourthBusterLayerFrame *fourth_buster_active_layers = NULL;
        FourthBusterFrame *fourth_buster_active_frame = NULL;
        int src_y_offset = 0;
        sprite_t *fallback_single_frame = NULL;
        sprite_t *zero_saber_weapon_sprite = NULL;
        int zero_saber_rendering = selected_character == CHARACTER_ZERO && zero_saber_active;
        int zero_dash_rendering = selected_character == CHARACTER_ZERO &&
                                  !zero_saber_rendering && zero_frame_id >= 44 &&
                                  zero_frame_id <= 52;
        int charged_shot_origin_active = 0;
        int charged_shot_origin_x = 0;
        int charged_shot_origin_y = 0;
        int normal_x_ci4_idle = selected_character == CHARACTER_NORMAL_X &&
            grounded && !animation_moving && !walking_state &&
            !normal_x_walk_shoot_active && !charging_buster &&
            !shoot_active && !shoot_release_pending;

        // Prepare the wall frame separately from the ordinary pose selection.
        // If a wall asset is absent or has failed its load validation, fall
        // through to the normal airborne renderer instead of drawing nothing.
        if (wall_rendering && selected_character != CHARACTER_ZERO) {
            wall_x_sheet = selected_character == CHARACTER_FOURTH_ARMOR
                ? fourth_armor_wall_atlas : normal_x_wall_atlas;
            const WallAtlasAnimationDef *animation =
                &x_wall_animations[wall_animation_id - 0x0D];
            if (wall_animation_step >= 0 &&
                wall_animation_step < animation->frame_count) {
                wall_x_frame = &animation->frames[wall_animation_step];
            }
            /* Normal X intentionally uses the authentic full-raster atlas;
             * the retained layered assets are reference-only. */
            wall_x_rendering = wall_x_frame != NULL &&
                (wall_x_layered || wall_x_sheet != NULL);
        } else if (wall_rendering && selected_character == CHARACTER_ZERO) {
            const WallSpriteFrameDef *frames =
                zero_wall_animation_frames[wall_animation_id - 0x0D];
            int frame_count = zero_wall_animation_frame_counts[
                wall_animation_id - 0x0D];
            if (wall_animation_step >= 0 && wall_animation_step < frame_count) {
                wall_zero_frame = &frames[wall_animation_step];
                fallback_single_frame = wall_zero_frame
                    ? zero_wall_frame_sprites[wall_zero_frame->frame_id] : NULL;
                if (!fallback_single_frame) {
                    wall_zero_frame = NULL;
                }
            }
        }

        // Choose the ordinary pose only when the validated wall pose is not
        // available. This keeps a missing/invalid wall sprite distinguishable
        // from a bad state transition while preserving a visible fallback.
        if (wall_x_rendering) {
            /* The wall X crop is selected below. */
        } else if (wall_rendering && wall_zero_frame) {
            /* The Zero wall sprite is selected below. */
        } else if (selected_character == CHARACTER_ZERO) {
            if (zero_saber_rendering) {
                fallback_single_frame = zero_saber_player_sprites
                    [zero_saber_animation_index][zero_saber_step];
                if (zero_saber_weapon_active) {
                    zero_saber_weapon_sprite = zero_saber_weapon_sprites
                        [zero_saber_weapon_animation_index][zero_saber_weapon_step];
                }
            } else if (zero_dash_rendering) {
                fallback_single_frame = zero_dash_frames
                    [zero_frame_id - ZERO_DASH_FRAME_FIRST];
            } else {
                fallback_single_frame = zero_frame_id >= 3
                    ? zero_movement_frames[zero_frame_id - 3]
                    : zero_idle_frames[zero_idle_frame_indices[zero_idle_step]];
            }
        } else if (selected_character == CHARACTER_FOURTH_ARMOR && fourth_armor_master) {
            if (fourth_frame_index >= 0 && fourth_frame_index < 88) {
                fourth_active_frame = &fourth_armor_atlas_frames[fourth_frame_index];
            }
        } else if (grounded && dash_animation && dash_master &&
                   dash_animation_state != DASH_ANIMATION_NONE) {
            int dash_frame = -1;
            if (dash_animation_state == DASH_ANIMATION_START) {
                dash_frame = dash_start_frames[dash_animation_step];
            } else if (dash_animation_state == DASH_ANIMATION_LOOP) {
                dash_frame = dash_loop_frames[dash_animation_step];
            } else if (dash_animation_state == DASH_ANIMATION_END) {
                dash_frame = dash_end_frames[dash_animation_step];
            }
            base_sheet = dash_master;
            active_rect = &dash_frame_rects[dash_frame];
        } else if (selected_character == CHARACTER_NORMAL_X &&
                   normal_x_walk_shoot_active && moving &&
                   normal_x_walk_shoot_available) {
            int frame_index;
            if (normal_x_walk_shoot_starting) {
                frame_index = normal_x_walk_shoot_start_frame_indices[
                    normal_x_walk_shoot_start_step];
            } else {
                frame_index = normal_x_walk_shoot_loop_frame_indices[
                    normal_x_walk_shoot_loop_step];
            }
            fallback_single_frame = normal_x_walk_shoot_frames[frame_index];
        } else if (selected_character == CHARACTER_NORMAL_X && charging_buster && grounded &&
                   !shoot_active && !shoot_release_pending && !walking_state &&
                   !dash_animation) {
            // Keep the regular standing idle pose visible for every held charge value.
            if (idle_master && idle_loaded_count > 0) {
                base_sheet = idle_master;
                active_rect = &idle_frame_rects[idle_frame_index];
            }
        } else if ((shoot_active || shoot_release_pending) && grounded && !walking_state &&
                   !dash_animation) {
            if (selected_charge_ticks == BUSTER_CHARGE_MAX_TICKS && full_charge_master) {
                const ChargedShotFrame *frame = &full_shoot_frames[shoot_step];
                base_sheet = full_charge_master;
                active_rect = &frame->rect;
                charged_shot_origin_active = 1;
                charged_shot_origin_x = frame->origin_x;
                charged_shot_origin_y = frame->origin_y;
            } else if (selected_charge_ticks >= BUSTER_CHARGE_PARTIAL_TICKS &&
                       partial_charge_master) {
                base_sheet = partial_charge_master;
                active_rect = &shoot_frame_rects[partial_shoot_frame_indices[shoot_step]];
            } else if (shoot_master) {
                int f_idx = shoot_seq[shoot_step];
                base_sheet = shoot_master;
                active_rect = &shoot_frame_rects[f_idx];
            }
        } else if (!grounded && jump_fall_master && air_animation != AIR_ANIMATION_NONE) {
            base_sheet = jump_fall_master;
            active_rect = (air_animation == AIR_ANIMATION_JUMP)
                ? &jump_frame_rects[air_frame_index]
                : &fall_frame_rects[air_frame_index];
            src_y_offset = JUMP_FALL_ATLAS_SOURCE_Y;
        } else if (walking_state && normal_x_walk_sheet_available) {
            int seq_index = walk_frame_sequence[walk_animation_step];
            if (seq_index < 0 || seq_index >= WALK_ANIMATION_STEP_COUNT) {
                seq_index = walk_animation_step % WALK_ANIMATION_STEP_COUNT;
            }
            base_sheet = normal_x_walk_sheet;
            active_rect = &normal_x_walk_sheet_rects[seq_index];
        } else if ((dash_animation ||
                    (walking_state && !normal_x_walk_sheet_available) ||
                    (!grounded && !jump_fall_master && animation_moving)) &&
                   walk_loaded_count > 0) {
            if (walk_master) {
                base_sheet = walk_master;
                active_rect = &walk_frame_rects[walk_frame_index];
            } else {
                fallback_single_frame = walk_frames[walk_frame_index];
            }
        } else if ((grounded || !jump_fall_master) && idle_master && idle_loaded_count > 0 &&
                   (!animation_moving || (grounded && !walking_state && !dash_animation))) {
            base_sheet = idle_master;
            active_rect = &idle_frame_rects[idle_frame_index];
        }

        // Fourth Armor shooting uses the source-frame mapping while the draw
        // path applies one stable horizontal player anchor.
        int fourth_shoot_source_frame = -1;
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_buster_shoot_active) {
            fourth_shoot_source_frame = current_fourth_buster_source_frame(
                fourth_buster_shoot_animation, fourth_buster_shoot_step);
            fourth_buster_active_layers = find_fourth_buster_layer_frame(
                fourth_shoot_source_frame);
            fourth_buster_active_frame = find_fourth_buster_frame(
                fourth_shoot_source_frame);
        }

        sprite_t *fourth_supplied_shooting_sprite = NULL;
        const FourthArmorAtlasFrame *fourth_supplied_shooting_frame = NULL;
        const FourthArmorFullFrame *fourth_full_frame = NULL;
        sprite_t *fourth_full_frame_sprite = NULL;
        const SpritePoseDef *fourth_pl00_idle_pose = NULL;
#if FOURTH_ARMOR_FULL_FRAME_RENDERING
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            !fourth_buster_shoot_active) {
            fourth_full_frame = fourth_full_frame_for_state(
                fourth_animation, fourth_animation_step, fourth_frame_index);
            if (fourth_full_frame) {
                int full_frame_index = (int)(fourth_full_frame -
                                             fourth_armor_full_frames);
                if (full_frame_index >= 0 &&
                    full_frame_index < FOURTH_ARMOR_FULL_FRAME_COUNT) {
                    fourth_full_frame_sprite =
                        fourth_armor_full_frame_sprites[full_frame_index];
                }
            }
        }
#endif
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_armor_pl00_component_atlas &&
            !fourth_buster_shoot_active &&
            fourth_animation == FOURTH_ANIMATION_IDLE) {
            fourth_pl00_idle_pose = fourth_pl00_idle_pose_for_frame(
                fourth_frame_index);
        }
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_buster_shoot_active) {
            fourth_supplied_shooting_sprite = fourth_buster_shooting_sprite(
                fourth_buster_shoot_animation, fourth_buster_shoot_step);
            fourth_supplied_shooting_frame = fourth_buster_shooting_atlas_frame(
                fourth_buster_shoot_animation, fourth_buster_shoot_step);
        }

        // Standalone reconstructed poses are eligible only when their loaded
        // surface dimensions match the atlas metadata used for the crop.
        // Otherwise let the existing split-component/original-atlas fallback
        // render the pose instead of requesting texels outside the sprite.
        int fourth_supplied_shooting_dimensions_match =
            fourth_supplied_shooting_sprite &&
            fourth_supplied_shooting_frame &&
            fourth_supplied_shooting_sprite->width ==
                fourth_supplied_shooting_frame->width &&
            fourth_supplied_shooting_sprite->height ==
                fourth_supplied_shooting_frame->height;

#if FOURTH_ARMOR_SHOOTING_DIAGNOSTIC
        if (selected_character == CHARACTER_FOURTH_ARMOR &&
            fourth_buster_shoot_active) {
            int diagnostic_path = fourth_supplied_shooting_dimensions_match
                ? 1
                : fourth_buster_active_layers && fourth_buster_active_frame &&
                    fourth_buster_active_layers->before_sprite &&
                    fourth_buster_active_layers->after_sprite
                    ? 2
                    : fourth_armor_atlas_frame_is_valid(
                        fourth_active_frame, fourth_armor_master)
                        ? 3 : 0;
            if (fourth_buster_shoot_animation != fourth_shoot_diag_animation ||
                fourth_buster_shoot_step != fourth_shoot_diag_step ||
                fourth_shoot_source_frame != fourth_shoot_diag_source_frame ||
                facing_left != fourth_shoot_diag_facing_left ||
                diagnostic_path != fourth_shoot_diag_path) {
                const char *animation_name = NULL;
                if (fourth_buster_shoot_animation == 0x58) {
                    animation_name = "58";
                } else if (fourth_buster_shoot_animation == 0x5A) {
                    animation_name = "5a";
                } else if (fourth_buster_shoot_animation == 0x5B) {
                    animation_name = "5b";
                }
                char asset_path[128] = "<unsupported>";
                if (animation_name && fourth_shoot_source_frame >= 0) {
                    snprintf(asset_path, sizeof(asset_path),
                             "rom:/X/Fourth Armor/shooting_corrected/"
                             "animation_%s/step_%02d_frame_%03d.sprite",
                             animation_name, fourth_buster_shoot_step,
                             fourth_shoot_source_frame);
                }
                int actual_width = fourth_supplied_shooting_sprite
                    ? fourth_supplied_shooting_sprite->width : 0;
                int actual_height = fourth_supplied_shooting_sprite
                    ? fourth_supplied_shooting_sprite->height : 0;
                int expected_width = fourth_supplied_shooting_frame
                    ? fourth_supplied_shooting_frame->width : 0;
                int expected_height = fourth_supplied_shooting_frame
                    ? fourth_supplied_shooting_frame->height : 0;
                const char *path_name = diagnostic_path == 1
                    ? "complete"
                    : diagnostic_path == 2
                        ? "legacy-layers-components"
                        : diagnostic_path == 3
                            ? "legacy-atlas" : "none";
                debugf("fourth shooting diagnostic: animation=0x%02X "
                       "step=%d source=%d asset=%s load=%s actual=%dx%d "
                       "expected=%dx%d facing=%s flip=%d path=%s\n",
                       fourth_buster_shoot_animation,
                       fourth_buster_shoot_step,
                       fourth_shoot_source_frame,
                       asset_path,
                       fourth_supplied_shooting_sprite ? "ok" : "failed",
                       actual_width, actual_height,
                       expected_width, expected_height,
                       facing_left ? "left" : "right", flip_x, path_name);
                fourth_shoot_diag_animation = fourth_buster_shoot_animation;
                fourth_shoot_diag_step = fourth_buster_shoot_step;
                fourth_shoot_diag_source_frame = fourth_shoot_source_frame;
                fourth_shoot_diag_facing_left = facing_left;
                fourth_shoot_diag_path = diagnostic_path;
            }
        } else {
            fourth_shoot_diag_animation = -1;
            fourth_shoot_diag_step = -1;
            fourth_shoot_diag_source_frame = -1;
            fourth_shoot_diag_facing_left = -1;
            fourth_shoot_diag_path = -1;
        }
#endif

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
        if (selected_character == CHARACTER_FOURTH_ARMOR) {
            const SpritePoseDef *diagnostic_pose =
                &fourth_armor_pl00_sprite_set.poses[0];
            draw_fourth_component_diagnostic(
                &player_render_queue,
                &fourth_armor_pl00_sprite_set,
                fourth_armor_pl00_component_atlas,
                diagnostic_pose,
                FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_POSE_COMPONENT,
                player_x + player_width / 2,
                player_y + player_height,
                facing_left);
        } else
#endif
        if (0 && normal_x_ci4_idle && normal_x_ci4_frame0_draw(
                player_x + player_width / 2,
                player_y + player_height,
                facing_left)) {
            /* Normal X idle frame 0 was submitted by the isolated CI4 path. */
        } else if (wall_x_rendering && wall_x_frame && wall_x_layered) {
            int origin_x = flip_x
                ? wall_x_frame->width - wall_x_frame->anchor_x
                : wall_x_frame->anchor_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height - wall_x_frame->anchor_y;
            SpriteRect layer_rect = {
                0, 0, wall_x_frame->width, wall_x_frame->height,
            };
            for (int layer = 0; layer < NORMAL_X_WALL_LAYER_COUNT; layer++) {
                queue_player_sprite_crop(
                    &player_render_queue, wall_x_layers[layer], &layer_rect, 0,
                    draw_x, draw_y, flip_x);
            }
        } else if (wall_x_rendering && wall_x_sheet && wall_x_frame) {
            SpriteRect wall_rect = {
                wall_x_frame->x,
                wall_x_frame->y,
                wall_x_frame->width,
                wall_x_frame->height,
            };
            int origin_x = flip_x
                ? wall_x_frame->width - wall_x_frame->anchor_x
                : wall_x_frame->anchor_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height - wall_x_frame->anchor_y;
            queue_player_sprite_crop(
                &player_render_queue, wall_x_sheet, &wall_rect, 0,
                draw_x, draw_y, flip_x);
        } else if (fourth_full_frame && fourth_full_frame_sprite) {
            int origin_x = flip_x && fourth_full_frame->mirror_origin_x
                ? fourth_full_frame->width - fourth_full_frame->origin_x
                : fourth_full_frame->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_full_frame->foot_anchor_y;
            SpriteRect full_frame_rect = {
                0, 0, fourth_full_frame->width, fourth_full_frame->height,
            };
            queue_player_sprite_crop(
                &player_render_queue, fourth_full_frame_sprite,
                &full_frame_rect, 0, draw_x, draw_y, flip_x);
        } else if (fourth_pl00_idle_pose) {
            draw_component_pose(
                &player_render_queue,
                &fourth_armor_pl00_sprite_set,
                fourth_armor_pl00_component_atlas,
                fourth_pl00_idle_pose,
                player_x + player_width / 2,
                player_y + player_height,
                facing_left);
        } else if (fourth_supplied_shooting_dimensions_match) {
            // The supplied frame is a complete Fourth Armor pose. Preserve
            // its native canvas and extracted anchor on the player ground
            // anchor. The per-frame anchor is important for the wider and
            // taller 0x5B shooting poses.
            int origin_x = (flip_x &&
                            fourth_supplied_shooting_frame->mirror_origin_x)
                ? fourth_supplied_shooting_frame->width -
                    fourth_supplied_shooting_frame->origin_x
                : fourth_supplied_shooting_frame->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_supplied_shooting_frame->origin_y;
            SpriteRect supplied_rect = {
                0, 0, fourth_supplied_shooting_frame->width,
                fourth_supplied_shooting_frame->height,
            };
            queue_player_sprite_crop(
                &player_render_queue, fourth_supplied_shooting_sprite,
                &supplied_rect, 0, draw_x, draw_y, flip_x);
        } else if (fourth_buster_active_layers && fourth_buster_active_frame &&
            fourth_buster_active_layers->before_sprite &&
            fourth_buster_active_layers->after_sprite) {
            int origin_x = (flip_x &&
                            fourth_buster_active_layers->mirror_origin_x)
                ? fourth_buster_active_layers->width -
                    fourth_buster_active_layers->origin_x
                : fourth_buster_active_layers->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_buster_active_layers->origin_y;
            SpriteRect layer_rect = {
                0, 0, fourth_buster_active_layers->width,
                fourth_buster_active_layers->height,
            };
            blit_sprite_crop(fourth_buster_active_layers->before_sprite,
                             &layer_rect, 0, draw_x, draw_y, flip_x);
            draw_fourth_buster_components(
                fourth_buster_active_frame,
                player_x + player_width / 2,
                player_y + player_height,
                facing_left);
            blit_sprite_crop(fourth_buster_active_layers->after_sprite,
                             &layer_rect, 0, draw_x, draw_y, flip_x);
        } else if (fourth_armor_atlas_frame_is_valid(
                       fourth_active_frame, fourth_armor_master)) {
            SpriteRect fourth_rect = {
                fourth_active_frame->x,
                fourth_active_frame->y,
                fourth_active_frame->width,
                fourth_active_frame->height,
            };
            int origin_x = flip_x && fourth_active_frame->mirror_origin_x
                    ? fourth_active_frame->width - fourth_active_frame->origin_x
                    : fourth_active_frame->origin_x;
            int draw_x = player_x + player_width / 2 - origin_x;
            int draw_y = player_y + player_height -
                         fourth_active_frame->origin_y;
            if (fourth_buster_shoot_active) {
                /* Keep the special buster fallback immediate in this stage. */
                blit_sprite_crop(fourth_armor_master, &fourth_rect, 0,
                                 draw_x, draw_y, flip_x);
            } else {
                queue_player_sprite_crop(
                    &player_render_queue, fourth_armor_master, &fourth_rect,
                    0, draw_x, draw_y, flip_x);
            }
        } else if (base_sheet && active_rect) {
            // Existing Normal X rendering path remains unchanged.
            int draw_x;
            int draw_y;
            if (charged_shot_origin_active) {
                int origin_x = charged_shot_origin_x;
                if (flip_x) {
                    origin_x = active_rect->width - origin_x;
                }
                draw_x = player_x + player_width / 2 - origin_x;
                draw_y = player_y + player_height - charged_shot_origin_y;
            } else {
                draw_x = player_x + (player_width - active_rect->width) / 2;
                draw_y = player_y + player_height - active_rect->height;
            }
            if (base_sheet == shoot_master || base_sheet == dash_master ||
                base_sheet == partial_charge_master || base_sheet == full_charge_master ||
                base_sheet == charge_idle_master) {
                // Use the sprite-aware blitter for cropped sprite-atlas poses.
                rdpq_set_mode_standard();
                rdpq_mode_alphacompare(1);
                rdpq_sprite_blit(base_sheet, draw_x, draw_y, &(rdpq_blitparms_t){
                    .s0     = active_rect->x,
                    .t0     = active_rect->y,
                    .width  = active_rect->width,
                    .height = active_rect->height,
                    .flip_x = flip_x,
                });
            } else {
                if (selected_character == CHARACTER_NORMAL_X) {
                    queue_normal_x_sprite_crop(
                        &player_render_queue, base_sheet, active_rect,
                        src_y_offset, draw_x, draw_y, flip_x);
                } else {
                    blit_sprite_crop(base_sheet, active_rect, src_y_offset,
                                     draw_x, draw_y, flip_x);
                }
            }

            // 2. Layer active Fourth Armor pieces over the exact same pose & position.
            draw_fourth_armor_overlays(
                armor_leg_sheet, armor_body_sheet,
                armor_head_sheet, armor_arm_sheet,
                &armor_flags, active_rect, src_y_offset, draw_x, draw_y, flip_x
            );
        } else if (fallback_single_frame) {
            int draw_x;
            int draw_y;
            int walk_shoot_visible = selected_character == CHARACTER_NORMAL_X &&
                normal_x_walk_shoot_active && normal_x_walk_shoot_available;
            const SpriteRect *walk_shoot_rect = NULL;
            if (wall_rendering && wall_zero_frame) {
                int origin_x = flip_x
                    ? wall_zero_frame->width - wall_zero_frame->anchor_x
                    : wall_zero_frame->anchor_x;
                draw_x = player_x + player_width / 2 - origin_x;
                draw_y = player_y + player_height - wall_zero_frame->anchor_y;
            } else if (walk_shoot_visible) {
                int frame_index = normal_x_walk_shoot_starting
                    ? normal_x_walk_shoot_start_frame_indices[
                        normal_x_walk_shoot_start_step]
                    : normal_x_walk_shoot_loop_frame_indices[
                        normal_x_walk_shoot_loop_step];
                walk_shoot_rect = &normal_x_walk_shoot_visible_rects[frame_index];
                draw_x = flip_x
                    ? player_x + player_width -
                        normal_x_walk_shoot_anchor_x[frame_index] -
                        walk_shoot_rect->width
                    : player_x + normal_x_walk_shoot_anchor_x[frame_index];
                draw_y = player_y + normal_x_walk_shoot_anchor_y[frame_index];
            } else if (zero_dash_rendering) {
                const ZeroDashFrameBounds *bounds =
                    &zero_dash_frame_bounds[zero_frame_id - ZERO_DASH_FRAME_FIRST];
                int canvas_left = player_x + (player_width - 64) / 2;
                int world_origin_x = canvas_left + ZERO_SABER_BASE_CANVAS_ORIGIN_X;
                int world_origin_y = player_y + player_height - 64 + ZERO_SABER_CANVAS_ORIGIN_Y;
                draw_x = world_origin_x + (flip_x ? -bounds->max_x : bounds->min_x);
                draw_y = world_origin_y + bounds->min_y;
            } else if (zero_saber_rendering) {
                draw_x = player_x + (player_width - 64) / 2 + ZERO_SABER_BASE_CANVAS_ORIGIN_X
                         - ZERO_SABER_CANVAS_ORIGIN_X;
                draw_y = player_y + player_height - 64;
            } else {
                draw_x = player_x + (player_width - fallback_single_frame->width) / 2;
                draw_y = player_y + player_height - fallback_single_frame->height;
                // PL01 uses origin (24,40) on both canvases. The 64x64
                // sprite is flipped when Zero faces right, moving its origin
                // to X=40; shift it back to the saber anchor at X=24.
                if (selected_character == CHARACTER_ZERO && !facing_left) {
                    draw_x -= 64 - 2 * ZERO_SABER_BASE_CANVAS_ORIGIN_X;
                }
            }
            if (!zero_saber_rendering && selected_character == CHARACTER_ZERO &&
                zero_frame_id >= 29 && zero_frame_id <= 32) {
                draw_y -= 32;
            }
            if (wall_rendering && wall_zero_frame) {
                queue_zero_sprite_full(
                    &player_render_queue, fallback_single_frame,
                    draw_x, draw_y, flip_x);
            } else if (walk_shoot_visible) {
                if (selected_character == CHARACTER_NORMAL_X) {
                    queue_normal_x_sprite_crop(
                        &player_render_queue, fallback_single_frame,
                        walk_shoot_rect, 0, draw_x, draw_y, flip_x);
                } else {
                    blit_sprite_crop(fallback_single_frame, walk_shoot_rect,
                                     0, draw_x, draw_y, flip_x);
                }
            } else {
                if (selected_character == CHARACTER_NORMAL_X) {
                    queue_normal_x_sprite_full(
                        &player_render_queue, fallback_single_frame,
                        draw_x, draw_y, flip_x);
                } else if (selected_character == CHARACTER_ZERO) {
                    queue_zero_sprite_full(
                        &player_render_queue, fallback_single_frame,
                        draw_x, draw_y, flip_x);
                } else {
                    rdpq_sprite_blit(fallback_single_frame, draw_x, draw_y,
                                     &(rdpq_blitparms_t){
                                         .flip_x = flip_x,
                                     });
                }
            }
            if (!zero_saber_rendering && selected_character == CHARACTER_ZERO &&
                zero_frame_id >= 29 && zero_frame_id <= 32) {
                sprite_t *lower = zero_movement_lower_frames[zero_frame_id - 29];
                if (lower) {
                    queue_zero_sprite_full(
                        &player_render_queue, lower, draw_x, draw_y + 64,
                        flip_x);
                }
            }
        }

#if PLAYER_RENDER_QUEUE_BUCKET_TEST
        /*
         * Controlled ordering overlay. Each pair overlaps at one location:
         *   x=24:  group 0, priority 7 before priority 0
         *   x=96:  group 1 versus group 0 using slots 4 versus 3
         *   x=168: group 3 versus group 2 using slots 6 versus 5
         *   x=240: same group/priority, submission order must win
         *
         * The two existing walk-shoot frames make the winning item visible.
         * This block is compiled out of the default fixed-order build.
         */
        if (selected_character == CHARACTER_NORMAL_X &&
            normal_x_walk_shoot_available) {
            typedef struct {
                uint8_t sprite_index;
                uint8_t group;
                uint8_t priority;
                int x;
                int y;
            } BucketTestItem;
            static const BucketTestItem bucket_test_items[] = {
                { 0, 0, 7, 24, 24 },
                { 1, 0, 0, 32, 24 },
                { 1, 1, 0, 96, 24 },
                { 0, 0, 0, 104, 24 },
                { 1, 3, 0, 168, 24 },
                { 0, 2, 0, 176, 24 },
                { 0, 1, 2, 240, 24 },
                { 1, 1, 2, 248, 24 },
            };
            const uint16_t expected_count =
                render_queue_count(&player_render_queue) +
                (uint16_t)(sizeof(bucket_test_items) /
                           sizeof(bucket_test_items[0]));

            for (size_t i = 0; i < sizeof(bucket_test_items) /
                                      sizeof(bucket_test_items[0]); i++) {
                const BucketTestItem *test_item =
                    &bucket_test_items[i];
                render_queue_order_t order = {
                    .group = test_item->group,
                    .priority = test_item->priority,
                    .fixed_ot_slot = -1,
                    .object_id = 0x7E,
                    .piece_serial = (uint16_t)i,
                    .category = RENDER_QUEUE_CATEGORY_CHARACTER,
                };
                submit_player_sprite_full_with_order(
                    &player_render_queue, &order,
                    normal_x_walk_shoot_frames[test_item->sprite_index],
                    test_item->x, test_item->y, false);
            }

            if (render_queue_count(&player_render_queue) != expected_count) {
                debugf("bucket test: command count mismatch\n");
            }
        }
#endif

        if (zero_saber_weapon_sprite) {
            int draw_x = player_x + (player_width - 64) / 2 + ZERO_SABER_BASE_CANVAS_ORIGIN_X
                         - ZERO_SABER_CANVAS_ORIGIN_X;
            int draw_y = player_y + player_height - 64;
            queue_zero_sprite_full(
                &player_render_queue, zero_saber_weapon_sprite,
                draw_x, draw_y, flip_x);
        }

        if (selected_character == CHARACTER_NORMAL_X) {
            /*
             * No projectile-specific PS1 ordering metadata is available yet.
             * Use the same bucket as Normal X and submit after the character;
             * stable serial order preserves the existing character-before-
             * projectile relationship while retaining each effect/body pair.
             */
            draw_normal_x_projectiles(
                &player_render_queue,
                normal_x_projectiles,
                normal_x_buster_frames,
                normal_x_mid_projectile_frames,
                normal_x_mid_muzzle_frames,
                normal_x_full_projectile_frames,
                normal_x_full_ring_frames,
                camera_world_x, camera_world_y);
        }

        render_queue_flush(&player_render_queue, emit_player_render_item, NULL);

#if STAGE_LOADING_ENABLED
        if (st00_renderer_ready) {
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING || \
    STAGE_RENDERER_DIAGNOSTIC_PATH
            stage_renderer_draw_phase_diagnostic(
                &st00_renderer, STAGE_RENDER_PHASE_POST_PLAYER,
#if STAGE_RUNTIME_DIAGNOSTICS || STAGE_RENDERER_FRAME_PROFILING
                frame_duration_us);
#else
                0);
#endif
#else
            stage_renderer_draw_phase(
                &st00_renderer, STAGE_RENDER_PHASE_POST_PLAYER);
#endif
        }
#endif

#if STAGE_LOADING_ENABLED
        if (st00_renderer_ready) {
            /* The stage post-player phase can contain opaque/dynamic tiles
             * covering the destroyed core region.  Submit combat feedback
             * after that phase and after the character queue so effects cannot
             * be overwritten by the stage's CI4 draw state. */
            draw_stage_combat_effects(&combat_effects,
                                      stage_core_blast_frames,
                                      stage_core_smoke_frames,
                                      camera_world_x, camera_world_y);
            draw_stage_core_damage_flash(&st00_objects, &st00_renderer);
        }
#endif

#if FOURTH_ARMOR_COMPONENT_DIAGNOSTIC_MODE
        if (fourth_component_diagnostic_active) {
            debugf("fourth component diagnostic: submitted=%u immediate=%u "
                   "emitted=%u final_queue_count=%u\n",
                   (unsigned)fourth_component_diagnostic_submitted,
                   (unsigned)fourth_component_diagnostic_immediate,
                   (unsigned)fourth_component_diagnostic_emitted,
                   (unsigned)render_queue_count(&player_render_queue));
            fourth_component_diagnostic_active = 0;
        }
#endif

        rdpq_detach_show();
        if (!startup_first_playable_frame_reported) {
            startup_first_playable_frame_reported = true;
#if MMX4_STARTUP_PROFILE
            debugf("startup-profile: total_start_to_first_playable_frame_us=%u "
                   "selected_character=%s\n",
                   (unsigned)TICKS_TO_US(TICKS_DISTANCE(
                       startup_start_ticks, TICKS_READ())),
                   selected_character == CHARACTER_ZERO ? "zero" : "normal_x");
#endif
        }
    }
}
