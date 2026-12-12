# ST00_00 destructible-door combat audit

Status: read-only investigation. This document records the PS1 reference behavior and the current N64 reuse boundary. No production source, ROM, build output, or emulator state was changed for this audit.

## Executive result

The four destructible “doors” in Sky Lagoon `ST00_00` are implemented by the PS1 decompilation as item ID `0x04`, named `item_04_destructible_core`. They are not `item_08_boss_door` and not effect `0x20`/`proximity_door`.

Each core has a combat hurtbox and health, but `item_04_destructible_core.c` explicitly sets its object-level physical/terrain collision pointer to `NULL`. Destruction instead calls `apply_tile_effect()` to rewrite the stage’s layer-0 tile map. That tile mutation is the environmental collision transition and must remain separate from combat hit detection.

The original shared weapon collision table gives the target these direct buster results:

| PS1 weapon ID | Attack | Hitbox `(x, y, width, height)` | Target-table result | Damage |
|---:|---|---|---:|---:|
| `0x00` | Normal X buster pellet | `(-10, -6, 0x12, 0x0B)` | kind `0` | `3` |
| `0x09` | Partially charged buster | `(-13, -7, 0x1D, 0x0D)` | kind `0` | `15` |
| `0x12` | Fully charged X buster | `(-34, -19, 0x40, 0x24)` | kind `0` | `8` |

These are gameplay boxes, not the size of the extracted N64 art. The N64 projectile state already uses world-space fixed-point positions and should retain that ownership model when combat is added.

## 1. Stage records and object dispatch

The PS1 stage record is:

```c
struct StageObjectRecord {
    u8 flags, id, subtype, object_type;
    s16 x, y;
};
```

The generic stage loader in `src/main/195B4.c` scans the records, dispatches `object_type` through `g_MakeObjectFuncs`, copies `id`, `subtype`, `x`, and `y`, then lets the object initializer establish its real data. Item objects are `object_type == 4`; item update slot 4 is `destructible_core` (`src/main/object_update.c:970-999`).

The first four `ST00_00` records are the targets (`src/main/stage_object_records.c:119-124`):

| Record | flags | id | subtype | object type | X | Y | Hex position |
|---:|---:|---:|---:|---:|---:|---:|---|
| 0 | `0x00` | `0x04` | `0` | `0x04` | `3264` | `360` | `(0x0CC0, 0x0168)` |
| 1 | `0x00` | `0x04` | `1` | `0x04` | `1736` | `408` | `(0x06C8, 0x0198)` |
| 2 | `0x00` | `0x04` | `2` | `0x04` | `2248` | `408` | `(0x08C8, 0x0198)` |
| 3 | `0x00` | `0x04` | `3` | `0x04` | `2760` | `408` | `(0x0AC8, 0x0198)` |

`item_04_destructible_core.c` repeats these four positions in `destructible_core_data[4]` and uses the record subtype as the data index (`src/main/items/item_04_destructible_core.c:24-29, 52-70`). The additional record at `(4848,544)` is item ID `0x08`, not one of these four cores.

### Not the target: boss/proximity doors

`item_08_boss_door.c` is a proximity/transition door with an open/close animation and a terrain box; it has no health or weapon damage path. The proximity door effect is dispatched separately at effect slot 32. It should not be used as the combat-door reference.

## 2. Door resources, hurtboxes, health, and state machine

Initialization in `func_800C0864()` (`src/main/items/item_04_destructible_core.c:52-86`) establishes:

| Field | PS1 value/behavior |
|---|---|
| Animation table | `dragon_rubble_animations[14]` |
| Animation steps | One-step entries using frame indices `4,5,6,7,14,15,16,17,12,13,8,9,10,11` (`src/main/misc/misc_04_dragon_rubble.c:258-276`) |
| Texture resource | `OBJECT_STAGE_TEXTURE(6)` |
| Sprite-frame archive | `SP_ARCHIVE_ENTRY(SP_MENU_FRAMES, 6)` |
| Palette | `OBJECT_CLUT(0x78C0)` |
| Hurtbox | `destructible_core_boxes[subtype]` |
| Physical/terrain box | `NULL` |
| Damage table | `D_80108504` |
| Health subtype 0 | `0x50` (80) |
| Health subtypes 1–3 | `0x20` (32) |

The hurtbox bytes are `struct Unk_unk68 { s8 x, s8 y, u8 width, u8 height; }` (`include/obj.h:1306-1311`):

| Subtype | Raw bytes | Signed/semantic box |
|---:|---|---|
| 0 | `{ 0xE8, 0xA8, 0x18, 0xA0 }` | `(-24, -88, 24, 160)` |
| 1 | `{ 0xE8, 0xD8, 0x18, 0x50 }` | `(-24, -40, 24, 80)` |
| 2 | same as subtype 1 | `(-24, -40, 24, 80)` |
| 3 | same as subtype 1 | `(-24, -40, 24, 80)` |

The first two bytes are origin offsets from the object’s world position; the latter two are extents. The shared PS1 overlap routine applies facing to the X offset and compares these extents in world coordinates (`src/main/collision.c:39-114, 117-271`).

The object update copies its position into a stable previous-position field, then dispatches four states (`src/main/items/item_04_destructible_core.c:40-45, 228-233`):

1. Init: resource/hurtbox/HP setup.
2. Main: test active weapons, apply damage, flash palette, emit damaged-core effects, and transition on death.
3. Destroyed: timed explosion/debris/sound feedback.
4. Finish: final stage/background cleanup and object removal.

## 3. Shared PS1 damage and repeated-hit behavior

`func_8002DD04()` (`src/main/1E1BC.c:309-338`) iterates active weapon objects and calls `func_8002BD58()` for world-space attack/hurtbox overlap. On overlap it calls `func_8002DE30()`.

`func_8002DE30()` (`src/main/1E1BC.c:340-398`) does the following:

- Reads the attacker’s weapon ID and target collision table.
- Uses the weapon’s `unk64` hit token against the target’s `unk65` previous token.
- Returns `0x7E` and skips damage when a nonzero token repeats on the same target.
- Treats target-table kind `2` as non-damaging.
- Treats kind `-1` as a rejected/deflected interaction and returns `0x7F`.
- Subtracts the table’s second byte from target HP.
- Sets the target palette-flash bit.
- Clamps HP to zero and returns `-1` on death.
- For nonzero hit kinds, resets target animation state to create hit response.
- Calls `func_8002DF7C()` for hit/death feedback.

This is not a time-based global invulnerability timer. It is a per-target repeated-token guard plus weapon-specific hit response. Saber weapons assign `unk64` from the current saber event; ordinary projectile weapons leave it at zero during object reset, and their hit response normally hides/deflects the projectile through `unk98`/`buster_shot_hide()`.

The reusable N64 design should preserve both concepts: a projectile attack should normally become spent after a successful target hit, while a persistent melee attack should be allowed to hit again only when its attack event/token changes.

## 4. Buster projectile mapping

### Spawn/type mapping

`player_update_shot_types()` (`src/main/player_weapon.c:546-581`) maps X’s ordinary charged buster to weapon IDs `0x09` for partial charge and `0x12` for full charge. Normal X uses weapon ID `0x00`. Stock-charge shot ID `0x13` is a separate shot and is not the normal/partial/full mapping requested here.

The weapon initializers are:

- `weapon_00_lemon.c:20-47, 54-82`: normal pellet and `lemon_hit_box`.
- `weapon_09_charge_shot.c:31-50`: ID `0x09` selects box 0 and ID `0x12` selects box 1 from `D_80108708`.
- `weapon_19_stock_shot.c:22-52`: separate stock shot with `stock_shot_hit_box`.

The target’s shared `D_80108504` damage table is (`src/main/collision_bounds.c:2933-2966`):

| ID | Table kind | Damage byte | Door result |
|---:|---:|---:|---|
| `0x00` | `0` | `3` | subtract 3 |
| `0x09` | `0` | `15` | subtract 15 |
| `0x12` | `0` | `8` | subtract 8 |
| `0x13` | `-1` | `0` | rejected/deflected |

The target collision table is therefore the authoritative place to keep door-specific weapon compatibility, not a hard-coded branch in the future N64 projectile update.

### Hit feedback

The common feedback table `D_800F460C` maps normal and partial buster IDs to visual ID `3`, effect type `0`, and animation/sound ID `0x0C`; full charge ID `0x12` uses visual ID `4` with the same effect class (`src/main/1E1BC.c:105-170`). The common handler spawns the feedback at the overlap point stored by `func_8002BD58()` (`src/main/1E1BC.c:400-512`).

## 5. Zero saber geometry and active frames

Normal Zero saber object IDs `0x18`, `0x19`, and `0x1A` select weapon animations `0x70`, `0x71`, and `0x72` (`src/main/weapons/weapon_24_zero_saber.c:308-321`). The corresponding PS1 animation tables are the Zero-player animation entries `D_8011A970`, `D_8011A998`, and `D_8011A9C8` (`src/main/player_animations_2.c:1208-1248`, table index mapping at `1921-2047`).

`zero_saber_follow()` follows Zero’s world position and assigns `zero_saber_hit_boxes[event]` when the current weapon animation event is nonzero (`src/main/weapons/weapon_24_zero_saber.c:112-130`). The relevant hitbox entries are `src/main/weapons/weapon_24_zero_saber.c:244-306`:

| Hitbox index | `(x, y, width, height)` |
|---:|---|
| 1 | `(-23,-43,0x1F,0x1F)` |
| 2 | `(-57,-43,0x33,0x36)` |
| 3 | `(-60,-39,0x28,0x3A)` |
| 4 | `(-59,-16,0x26,0x24)` |
| 5 | `(-57,5,0x25,0x10)` |
| 6 | `(-48,-9,0x1E,0x11)` |
| 7 | `(-66,-8,0x49,0x11)` |
| 8 | `(-67,-6,0x69,0x13)` |
| 9 | `(18,-6,0x20,0x14)` |
| 10 | `(20,-6,0x1E,0x0F)` |
| 11 | `(-13,-41,0x2C,0x1D)` |
| 12 | `(-81,-44,0x5B,0x3E)` |
| 13 | `(-83,-44,0x4B,0x4E)` |
| 14 | `(-83,-34,0x4C,0x44)` |
| 15 | `(-83,-8,0x4C,0x29)` |
| 16 | `(-50,6,0x28,0x1B)` |

The active weapon steps are:

| Saber animation | Weapon step durations | Active steps and event/hitbox IDs |
|---|---|---|
| `0x70` | `1,1,1,1,2,2,2,3,4,96` | steps `0–4`: IDs `1,2,3,4,5`; steps `5–8` inactive; step 9 terminates |
| `0x71` | `2,1,2,2,1,2,2,2,2,3,4,96` | step 0 inactive; steps `1–5`: IDs `6,7,8,9,10`; steps `6–10` inactive; step 11 terminates |
| `0x72` | `1,1,1,1,2,1,1,1,2,2,3,4,96` | steps `0–1` inactive; steps `2–7`: IDs `11,12,13,14,15,16`; steps `8–11` inactive; step 12 terminates |

The PS1 player-side animation events that start and chain these attacks are retained in the current N64 timing arrays, but the N64 weapon timing currently stores durations only. It does not yet attach the per-step saber hitbox event IDs.

Important target-specific result: in `D_80108504`, IDs `0x18–0x1B` are kind `-1`, so the ordinary saber IDs `0x18`, `0x19`, and `0x1A` do not subtract health from this core under the shared PS1 routine. The saber hitboxes still need to be represented accurately for the reusable combat system because other targets and later saber IDs use them; target compatibility must come from the collision/damage profile.

## 6. Health feedback, destruction, collision removal, progression

### Damage feedback

Every accepted hit sets the target palette-flash bit through the common damage routine. The core additionally tracks its previous HP and calls `destructible_core_flash_palette()` when HP falls or a flash flag is set (`item_04_destructible_core.c:88-99, 199-225`). The flash copies `0x38` words from the stage resource palette area and requests a palette load.

Subtype 0 emits extra damaged-core effects every five frames once HP passes thresholds `0x50`, `0x3C`, and `0x28` (`item_04_destructible_core.c:100-113`).

### Destruction animation

On HP zero, the core immediately applies its tile effect and sets `engine_obj.character_state.bytes[subtype] = 1` (`item_04_destructible_core.c:116-131`). It then runs a timed destroyed state:

- subtypes 1–3: `0x1E` frames;
- subtype 0: `0x50` frames;
- hit/explosion effect every 4 frames;
- debris every 4 frames for subtypes 1–3 and every 8 frames for subtype 0;
- random explosion sound every 16 frames (`item_04_destructible_core.c:155-184`).

The object is removed in finish. There is no separate removal of an object-level terrain box because init set that pointer to `NULL`. The environmental barrier is removed by the tile rewrite at the start of destruction.

### Door health bar

There is no door-specific HUD health bar in this implementation. The core’s `unk5C` is internal HP/max-HP state used by the damage routine and damaged-core effects. The core never assigns a HUD target or calls the player/boss health-bar path. The N64 implementation should not add a visible door health bar unless a separate design decision explicitly requests one.

### Stage tile/physical boundaries

For `engine_obj.stage * 2 + substage == 0`, `tile_effect_tables[0]` maps effect IDs 0–3 to `D_8011600C`, `D_80116070`, `D_80116124`, and `D_801161D8` (`src/main/tile_effects.c:4293-4333, 5449-5454, 5736-5764`). The records rewrite layer 0 in 16-pixel tile increments:

| Effect ID | Region written by the effect records |
|---:|---|
| 0 | Five vertical columns at X `0x0C90–0x0CD0`, Y `0x0120–0x01B0` (10 tiles per column) |
| 1 | Six horizontal tiles per row at X `0x0680–0x06D0`, rows Y `0x0130–0x01B0` |
| 2 | Same `6 x 9` shape at X `0x0880–0x08D0` |
| 3 | Same `6 x 9` shape at X `0x0A80–0x0AD0` |

`apply_tile_effect()` writes both the visible tile data and the runtime tile-map state used by collision (`src/main/CB184.c:339-369, 374-387`). This is the exact PS1 “physical collision boundary” transition for these doors; it should be modeled as a mutable stage-terrain operation, not as a combat hurtbox or a player collision-box hack.

### Progression events

The four destruction flags are persistent stage-local state:

- core subtype 0 sets `character_state.bytes[0]`;
- subtype 1 sets byte 1;
- subtype 2 sets byte 2;
- subtype 3 sets byte 3.

The background dragon reads byte 0 to enter its exit mode (`main_00_background_dragon.c:147-168`) and uses bytes 1–3 to gate/record its related attack routes (`main_00_background_dragon.c:229-243, 460-501`). The core’s main state also skips redundant destroyed animation for subtypes 1–3 when the corresponding persistent flag is already set (`item_04_destructible_core.c:140-152`). On checkpoint `>= 2`, subtype 0 reapplies effect 0 and despawns during init (`item_04_destructible_core.c:54-57`). Finally, subtype 0 finish moves background object 0 to `0x11C0` (`item_04_destructible_core.c:187-196`).

## 7. Current N64 audit and reuse boundary

### Reuse directly

- `src/main.c:144-208, 442-547`: the projectile pool, charge classification, fixed-point world position, velocity, launch timing, and camera-relative culling are useful foundations. Combat must query the projectile’s world box before camera conversion.
- `src/main.c:926-987, 3010-3094`: Zero’s three saber animation IDs, step counts, and current player/weapon timing are already ported. Add PS1 weapon event/hitbox IDs without changing movement or rendering timing.
- `src/stage_camera.c:138-178` and `src/stage_camera.h:22-45`: world-to-screen conversion is already explicit. Combat should not use screen coordinates.
- `src/stage_collision.c` and `src/stage_collision.h`: player terrain probes, wall contacts, ceiling/ground resolution, and the validated X/Zero collision bounds remain the environmental-collision system. Do not fold combat hurtboxes into these routines.
- `src/main.c:1962-1987, 4413-4420`: current saber/projectile art loading and rendering can remain the presentation layer once combat state is attached.

### Missing or not reusable as combat behavior

- The N64 projectile struct has no attack box, damage profile, owner/attack token, target hit record, or successful-hit response. Its art dimensions must not be substituted for PS1 hitbox dimensions.
- The current Zero saber weapon state has no hitbox/event array. The current player-side event bytes are used for attack start and combo chaining, but do not perform target overlap or damage.
- There is no current N64 stage-object allocator/record dispatcher for item objects. `stage_camera.c:148-150` explicitly notes that stage-object allocation is not present yet.
- `stage_loader`/`stage_collision` currently resolve immutable packaged terrain. They need a separate mutable tile-effect layer or equivalent collision override for the four door regions; combat should only request the transition.
- No N64 door HP/state machine, palette feedback, debris/explosion state, persistent `character_state` equivalent, or stage progression callback currently exists.

## 8. Proposed reusable N64 combat model

Implement combat as a separate world-space subsystem, for example `combat.h/.c`, with no dependency on camera coordinates or player terrain resolution.

```c
typedef struct {
    int16_t x, y;
    uint16_t width, height;
} combat_box_t;

typedef struct {
    combat_box_t box;       /* local offset + extents */
    int damage;
    uint16_t attack_id;
    uint32_t instance_id;
    uint8_t owner;
    uint8_t active;
    uint8_t single_hit;     /* projectile-style spend-on-hit */
} combat_attack_t;

typedef struct {
    combat_box_t hurtbox;
    int hp;
    int max_hp;
    uint16_t last_hit_token;
    uint8_t invulnerable;
} combat_hurt_target_t;
```

Recommended tick order:

1. Update player/projectile/saber world positions and animation events.
2. Build active attack boxes in world pixels or a shared fixed-point representation.
3. Test attack boxes against combat hurtboxes only.
4. Apply the target’s weapon compatibility/damage profile and per-target repeated-hit token.
5. Emit hit/death callbacks for feedback and object state changes.
6. Separately process environmental tile-effect requests and feed the mutable stage collision layer.
7. Convert surviving world positions to screen coordinates only during rendering/culling.

For the door implementation, use a stage-object definition containing:

- record ID `0x04`, subtype, world origin, resource/animation ID;
- PS1 hurtbox and max HP;
- a target damage profile indexed by weapon ID, initially the validated `D_80108504` mapping;
- `destroyed`/`destroy_timer`/`flash` state;
- tile-effect ID and persistent progression-byte index;
- callbacks for palette flash, debris/explosion feedback, tile mutation, and stage progression.

The environmental API should be separate, such as `stage_terrain_apply_effect(effect_id)`, and should update the collision query’s mutable tile map. Do not represent the door’s barrier as the combat hurtbox, and do not modify the validated player collision bounds to accommodate it.

## 9. Validation gates for the future implementation

Before production integration, validate in isolation:

1. A normal shot overlaps the subtype-1 hurtbox and subtracts exactly 3.
2. Partial and full charge subtract exactly 15 and 8.
3. The four world origins and all hurtbox extents match the PS1 data independent of camera position.
4. A saber animation exposes only the active step/event pairs listed above.
5. Ordinary saber IDs follow the target table’s kind `-1` behavior for these cores.
6. A projectile cannot damage the same door repeatedly after its accepted hit; a persistent saber can only re-hit when its PS1 event/token changes.
7. Door destruction immediately requests the correct tile effect and progression byte, while existing stage collision queries observe the changed terrain.
8. Destruction feedback and final object removal do not alter player movement, wall jumping, sprite offsets, camera behavior, or existing terrain probes.

## Primary reference files

- PS1 target object: `/home/ricardo/mmx4-git/src/main/items/item_04_destructible_core.c`
- PS1 target data definition: `/home/ricardo/mmx4-git/include/main/items/item_04_destructible_core.h`
- ST00_00 object records: `/home/ricardo/mmx4-git/src/main/stage_object_records.c`
- Stage object dispatch: `/home/ricardo/mmx4-git/src/main/195B4.c`
- Item dispatch: `/home/ricardo/mmx4-git/src/main/object_update.c`
- Shared attack overlap/damage: `/home/ricardo/mmx4-git/src/main/collision.c`, `/home/ricardo/mmx4-git/src/main/1E1BC.c`
- Weapon boxes/damage table: `/home/ricardo/mmx4-git/src/main/weapons/weapon_00_lemon.c`, `/home/ricardo/mmx4-git/src/main/weapons/weapon_09_charge_shot.c`, `/home/ricardo/mmx4-git/src/main/collision_bounds.c`
- Zero saber: `/home/ricardo/mmx4-git/src/main/weapons/weapon_24_zero_saber.c`, `/home/ricardo/mmx4-git/src/main/player_animations_2.c`
- ST00_00 tile effects: `/home/ricardo/mmx4-git/src/main/tile_effects.c`, `/home/ricardo/mmx4-git/src/main/CB184.c`
- Current N64 projectile/saber: `/home/ricardo/mmx4-n64/src/main.c`
- Current N64 stage camera/collision: `/home/ricardo/mmx4-n64/src/stage_camera.c`, `/home/ricardo/mmx4-n64/src/stage_collision.c`

## 10. Implemented destructible core pass

The audited core combat slice is now implemented in the N64 port without
changing `player_simulation.c`, the wall-jump logic, camera code, or the
existing terrain probe bounds.

### Reusable combat layer

`src/combat.h/.c` is a camera-independent world-pixel layer.  A combat box is
the PS1 origin-plus-extent representation, and `combat_world_box()` mirrors
the local X origin around a facing direction.  `combat_boxes_overlap()` is
strict AABB overlap, matching the PS1 attack/hurt intersection boundary.

Targets retain the last accepted weapon token.  An identical token cannot hit
the same target again; a later saber animation event receives a new token.
This is separate from terrain collision and does not alter player position
resolution.

### ST00_00 core objects

`src/stage_objects.h/.c` implements item `0x04` with the four authoritative
records:

| subtype | world origin | hurtbox `(x,y,w,h)` | max HP | effect/progression |
|---:|---:|---:|---:|---:|
| 0 | `(0x0CC0,0x0168)` = `(3264,360)` | `(-24,-88,24,160)` | `0x50` | `0`, byte 0 |
| 1 | `(0x06C8,0x0198)` = `(1736,408)` | `(-24,-40,24,80)` | `0x20` | `1`, byte 1 |
| 2 | `(0x08C8,0x0198)` = `(2248,408)` | `(-24,-40,24,80)` | `0x20` | `2`, byte 2 |
| 3 | `(0x0AC8,0x0198)` = `(2760,408)` | `(-24,-40,24,80)` | `0x20` | `3`, byte 3 |

The stage-object state tracks HP, a 0–100 health-bar value, palette-feedback
ticks, destruction duration, debris cadence, sound cadence, progression
bytes, the dragon exit request, and the subtype-0 background relocation.  The
PS1 target damage table is preserved: weapon `0x00` does 3, `0x09` does 15,
and `0x12` does 8.  Saber IDs `0x18`–`0x1B` are geometrically tested but are
rejected by the original core damage table, as they are on PS1.

The original 14-frame rubble animation order is retained in the object state
and advances during destruction.  The PS1 has no separate player HUD bar for
these cores; the N64 `health_bar_fill` is the reusable object health-bar state
(0–100) and is updated on every accepted hit, without adding a non-original
HUD element.

The original rubble animation resource mapping remains the authoritative
resource definition: `dragon_rubble_animations[14]` uses frames
`4,5,6,7,14,15,16,17,12,13,8,9,10,11`, with one tick per frame.  The N64
object state emits the original feedback/debris/sound cadence and removes the
object after the subtype-specific destruction timer.  The current stage
renderer already supplies the intact core artwork from STG0; no duplicate
core sprite is drawn over it.

### X and Zero integration

The existing Normal X projectile state now supplies the original boxes and
weapon IDs:

| shot | box | damage | behavior |
|---|---|---:|---|
| normal | `(-10,-6,0x12,0x0B)` | 3 | consumed after accepted hit |
| partial | `(-13,-7,0x1D,0x0D)` | 15 | consumed after accepted hit |
| full | `(-34,-19,0x40,0x24)` | 8 | consumed after accepted hit |

Projectile combat origins are world-space logical projectile centers, distinct
from the upper-left render canvas.  Full charge therefore cannot repeatedly
damage one core while it overlaps across frames: the projectile has a stable
token and is consumed on its first accepted core hit, matching the PS1
`unk64`/`unk65` prevention plus buster feedback hide path.  It may still be
tested against later targets if a target rejects it.

Zero uses the current weapon-animation timing and the audited active event
groups.  Animation `0x70` exposes saber box indices 1–5, `0x71` exposes 6–10,
and `0x72` exposes 11–16.  The complete PS1 local boxes are retained in
`stage_zero_saber_hitbox()`.  Facing is applied only by combat-box mirroring;
the player sprite/render coordinates remain unchanged.  A stable animation
step token prevents a persistent active saber frame from repeatedly damaging
the same target.

### Mutable stage terrain

`stage_asset_t` now owns a sparse mutable world-tile overlay.  The four
authoritative ST00 tile effects from `tile_effects.c` are copied into that
overlay by `stage_asset_apply_tile_effect()`.  Both
`stage_collision_attribute()` and the stage renderer read the same overlay,
so destruction changes the physical blocking boundary and visible tile map
without making a combat hurtbox part of player collision.  The renderer
rebuilds its cached metadata after a destruction effect.  The validated
camera/world conversion remains render-only.

### Reuse audit

Reused unchanged: `stage_camera`, `stage_collision` probe/resolution rules,
`player_simulation`, wall-state logic, existing X/Zero sprite timing, and the
stage renderer's world-space culling.  Added only: `combat`, `stage_objects`,
STG0 mutable tile entries, and a renderer cache refresh hook.  Enemy AI,
player damage, and unrelated weapon systems remain out of scope.

## 11. Validation performed

- `make host-tests`: existing stage-collision, production wall-state, and
  actual ST00 wall regression tests pass; new combat tests pass for world-box
  overlap, projectile damage/token rejection, subtype HP, saber event gates,
  and saber damage-profile rejection.
- `make -j2`: completed and produced `mmx4.z64`.
- Local ROM SHA-256: `17a25841a36f7946f1c88788220b72766d84c47ec04c1ef16446be6a0d10c5ae`.
- Existing Windows Desktop ROM was read-only checked at
  `C:\Users\Ricardo\Desktop\mmx4.z64`; SHA-256 is
  `fb0404a51931285dd4f45e5fe1faab1652462277f3b72ad7812ce14997094408`.
  It does not match the newly compiled local ROM because the Desktop copy was
  not overwritten during this implementation pass.
- Gopher64 was not launched.
