# ST00_00 Destructible Core Visual Effects Audit

Date: 2026-12-11

This audit covers the visual feedback restored for PS1 object `item_04_destructible_core` (object ID `0x04`). The original PS1 decompilation in `/home/ricardo/mmx4-git` is authoritative. The combat and dynamic stage-update paths remain separate from this effect path; no synchronous renderer-cache rebuild was added.

## Original PS1 behavior

### Damage flash

The damage path is in:

`src/main/items/item_04_destructible_core.c`, `destructible_core_main()` and `destructible_core_flash_palette()`.

When `func_8002DD04()` reports a lower HP value, or the object's alternating feedback flag is set, `destructible_core_flash_palette()` copies `0x38` 32-bit words (`0xE0` bytes / 112 palette words) into the object's palette region at `SP_PALETTE_WORDS + 0x3B8` and sets `need_palette_load |= 1`. The source alternates between:

| Feedback phase | PS1 source |
| --- | --- |
| phase 0 | `SP_ARC_30 + 0x2A0` |
| phase 1 | `SP_ARC_30 + 0x268` |

For ST00_00, `SP_ARC_30` is archive slot 13, extracted as `output/full_game_extraction/general_resources/archives/records/ST00_00/record_009_h0_a13_o0.bin`. This is object-local palette data; the original routine does not tint the full background.

The N64 core keeps the original two-rendered-frame feedback lifetime
(`feedback_ticks == 2`). Because the production loop advances object clocks
before drawing, a newly accepted hit is marked as started for the current
frame; the next update consumes the first frame and the following update
expires the second. A later accepted hit resets the clock and phase.

The second source differs from the normal palette at only 26 entries, which
become `0xFFFF`; the remaining entries retain the dark crack and metal colors.
They are the following local indices in stage palette banks 119..125:

| Bank | White indices |
| --- | --- |
| 119 | 8, 9, A, F |
| 121 | 5, 6, 7, E |
| 122 | 1, 4 |
| 123 | 1, 2, 4, 8, A |
| 124 | 2, 3, 4, 6, 7, 8, 9, E, F |
| 125 | C, D |

The production renderer consumes that state after both stage phases. It
redraws only the exact layer-0 panel tile region (80x160 for subtype 0 and
96x144 for subtypes 1..3), using a reusable silhouette pass with palette index
zero transparent and every other indexed pixel opaque white. This converts the
entire visible damageable sprite to a solid white silhouette while preserving
its original transparent shape and excluding unrelated background tiles. It
does not mutate the shared stage palette or invalidate unrelated background
tiles. Once the state expires, the normal stage draw remains unchanged, so the
original colors return immediately.

The exact PS1 palette words and copy range are retained in the reference
mapping above. The current N64 stage renderer draws the core as part of stage
tile data rather than as an independently CLUT-backed object, so directly
swapping those 112 words would affect shared stage resources. The reusable
`stage_renderer_draw_silhouette_target()` path instead reuses the cached tile
metadata and source texture pages without rebuilding the stage renderer. This
matches the PS1 routine's object-local palette replacement scope while making
the N64 silhouette behavior reusable for future enemy sprites.

### Destruction explosion

The destruction state in the same PS1 source emits the shared explosion-puff object through `func_800AF878(self, 1, range_x, range_y)` every four weapon-frame ticks while the destruction timer is active. The first argument selects the shared explosion object; the final argument alternates its visual variant. The core uses:

- object/effect implementation: `src/main/misc/misc_23_explosion_puff.c` (misc object update-function ID 23);
- spawn type: `1`;
- alternating variants: `0` and `1` (the PS1 toggle is `((toggle & 1) ^ 1)`);
- random offsets: `x = +/- (random & 0x20)` and `y = +/- (random & 0x30)` for subtypes 1–3, or `y = +/- (random & 0x70)` for subtype 0;
- emission cadence: `(WEAPON_FRAME_COUNTER & 3) == 0`;
- core destruction timers: `0x1E` for subtypes 1–3 and `0x50` for subtype 0.

The core's separate rubble/debris animation table (`SP_MENU_FRAMES[6]`, frame IDs `4, 5, 6, 7, 14, 15, 16, 17, 12, 13, 8, 9, 10, 11`) is not the shared explosion-puff animation and is not used as a substitute for it.

The shared explosion-puff table is:

| N64/PS1 variant | PS1 frame IDs | Durations |
| --- | --- | --- |
| 0 | `0x12..0x18` | `2, 2, 2, 3, 4, 5, 6` |
| 1 | `0x19..0x20` | `4, 4, 4, 5, 6, 7, 7, 7` |

The original descriptors are `SP_SPRITE_FRAMES` subtable 2. The source pixels are the original `PL00_U.ARC` handler 1, argument 6, operation 2 upload. The explosion spawn flags are `active = 0x21`, so the original `0x20` mapping selects an 80-tile-wide logical atlas. The N64 extraction now preserves that mapping; the separate 176-tile path remains available for resources whose active flags select `0x40`. The palette is from `COL00_0X.ARC`, with base CLUT `0x7805` plus each descriptor's CLUT delta. The effect descriptors use the delta that selects the effective `0x7806` range used by these frames.

The extraction and conversion are reproducible with `tools/build_core_visual_effect_assets.py`. It writes the original-derived RGBA32 frames to `filesystem/effects/core_explosion/variant_0` and `variant_1`, with a 64x64 canvas whose `(32,32)` point is the PS1 object origin. No replacement art was generated.

### Palette audit and correction

The palette source is the original `COL00_0X.ARC` handler 0, argument 5
transfer (`SP_PALETTE`, 4096 bytes). The PS1 object requests base CLUT
`0x7805`; the descriptor flags for every core frame are `0x05`, so the
descriptor CLUT delta is one PS1 palette word and the effective sampled range
starts at `0x7806`. Variants 0 and 1 therefore use the same palette range for
every frame. Variant 2 in the shared explosion object also resolves to
`0x7806` because its base request is `0x7806` and its descriptors have zero
delta. No explosion animation frame changes palette.

The VRAM words at the relevant range are:

```text
0x7805: D306 B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4 0000 90BC 8CAC ADFA C6BB
0x7806: B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4 0000 90BC 8CAC ADFA C6BB D306
```

The local PS1 renderer implementation confirms that its opaque indexed path
discards only a sampled CLUT word equal to `0x0000`; palette index zero is not
implicitly transparent. The explosion object is spawned with `active = 0x21`,
so `setSemiTrans(sprite, active & 0x10)` is disabled and PS1 STP bits do not
select a blend pass. Consequently the transparent entry is palette index 10
in the effective `0x7806` range; all other entries are opaque, including index
zero. The previous N64 converter incorrectly discarded every texture pixel
with index zero and rendered the `0x0000` entry opaque. The converter now uses
the sampled CLUT word for transparency and retains the exact PS1 low-bit
R/G/B extraction when producing RGBA32 pixels. The N64 runtime assets are
RGBA32, not indexed textures, so no explosion TLUT is uploaded or inherited
from the stage; the draw boundary still explicitly sets `TLUT_NONE`.

The 4bpp source upload is decoded low-nibble first within each little-endian
PS1 texture word, preserving the source pixel order. Descriptor X/Y flips are
applied before palette lookup, matching the original sprite descriptor path;
no palette-dependent pixel reordering was introduced.

The source PS1 words use the standard low-bit R/G/B layout (`R = word &
0x1F`, `G = (word >> 5) & 0x1F`, `B = (word >> 10) & 0x1F`) with STP in bit
15. The runtime effect assets are intentionally `RGBA32`, as requested by
`mksprite -f RGBA32`; they do not pass through an N64 RGBA5551 texture. The
equivalent audited packed conversion is
`(R5 << 11) | (G5 << 6) | (B5 << 1) | alpha`, where `alpha` is one for a
nonzero sampled CLUT word and zero for `0x0000`. Thus the RGBA32 path preserves
the same 5-bit colors without an additional 5551 quantization step.

The audit artifact
`output/core_explosion_palette_comparison_contact_sheet.png` compares PS1
VRAM semantics, the checked-in pre-correction conversion, and the corrected
N64 RGBA32 output for all 15 frames. Its JSON companion records the CLUT
words, transparent index, and per-frame source hashes. The corrected view is
pixel-identical to the PS1-semantic view; the previous conversion differs on
frames that use index zero or the actual zero CLUT word.

## N64 implementation

`src/combat_effects.c/.h` contains a reusable fixed-capacity world-space visual-effect pool:

- 48 effect instances, no allocation during combat or destruction;
- variant, frame, remaining ticks, world position, and serial per instance;
- bounded spawn failure that drops an effect rather than stalling gameplay;
- table-driven PS1 frame IDs and durations;
- update before consuming new stage events, so a newly spawned effect receives its full first-frame duration;
- rendering after the complete stage pre-player, character, and stage post-player composition, so the explosion remains visible after the core's graphics/collision state changes.

`stage_objects.c` emits renderer-independent `STAGE_VISUAL_EVENT_EXPLOSION` records into a bounded queue. `main.c` consumes those records at the frame boundary and spawns effect-pool instances. Positions remain world-space until the final sprite draw subtracts the interpolated camera position. This keeps combat, stage mutation, and effect rendering independent.

The stage-object effect clock mirrors the PS1 global `WEAPON_FRAME_COUNTER`, so consecutive cores share the same four-frame explosion/debris phase and sixteen-frame sound phase. The random offset generator is fixed-state and bounded; it never allocates or waits on the renderer.

The core graphics are still removed by the existing targeted stage tile-effect synchronization. That synchronization happens after `rdpq_attach()` at the safe draw point and does not call `rspq_wait()`, free renderer metadata, or rebuild the stage renderer. Explosion sprites are submitted afterward and therefore do not depend on the destroyed stage tile region remaining visible.

## Production rendering audit and fix

The complete path is:

1. `stage_objects_update()` emits a bounded `STAGE_VISUAL_EVENT_EXPLOSION` for the destroyed core.
2. The main simulation loop consumes the event and calls `combat_effects_spawn_explosion()`.
3. `combat_effects_update()` advances only already-active instances; newly spawned instances retain their initial frame duration.
4. The main renderer loads all 15 packaged sprites from `rom:/effects/core_explosion/...` and selects the frame by variant/frame index.
5. The final draw subtracts the interpolated world camera from the effect's world position and preserves the extracted `(32,32)` origin.
6. `rdpq_sprite_blit()` submits the RGBA32 sprite after the stage post-player pass.

The confirmed visibility bug was render ordering. Previously, `draw_stage_combat_effects()` ran after player submission but before `stage_renderer_draw_phase(...POST_PLAYER)`. ST00_00's post-player pass can draw opaque/dynamic CI4 tiles over the destroyed-core region, so the effect commands were submitted but subsequently covered. The effect and damage-feedback draws now run after the post-player stage pass and immediately before display detach.

The stage renderer leaves CI4/TLUT state active while drawing its indexed tiles. Libdragon's `rdpq_sprite_blit()` calls `sprite_upload_palette()` and derives `TLUT_NONE` from an RGBA32 sprite, so the TLUT state was not the primary failure. The effect boundary now explicitly sets `rdpq_mode_tlut(TLUT_NONE)` and alpha compare before blitting, making the dependency safe even if the sprite implementation changes or a prior stage path leaves indexed state active. No placeholder texture or synchronous wait was added.

The generated effect assets are present in the DFS: all 15 expected frame paths are embedded in `build/mmx4.dfs`. An opt-in `STAGE_EFFECT_RUNTIME_DIAGNOSTICS=1` build logs each asset's load/format/size, each destruction spawn result, and active/submitted effect counts through ISViewer. The default build keeps this disabled.

There is no effect-specific viewport culling that can discard a valid event: every active pool instance is consumed by the final draw loop, and RDP clips the resulting camera-relative sprite rectangle at the viewport. The only coordinate conversion is `screen = world - interpolated_camera - (32,32)`, matching the extracted canvas origin. The effect pass uses the original-derived RGBA32 sprite format, `TLUT_NONE`, standard texture combiner, and alpha compare 1; transparent pixels are carried by the RGBA32 alpha channel. It does not inherit the stage's CI4 palette or additive stage blender.

## Regression coverage

`tests/combat_effects_test.c` verifies:

- exact original frame IDs and duration tables;
- invalid variant/frame rejection;
- bounded effect-pool capacity and dropped-spawn behavior;
- world-space position retention;
- destruction event variant and subtype-specific offset bounds;
- consecutive destruction of all four cores and four queued effect events.

`make host-tests` also continues to run the existing movement, wall-jump, stage collision, combat, and production ST00 regression suites. The host suites passed after the effect changes.

The ROM build completed with:

```text
make -B -j2 mmx4.z64
SHA-256: e872d8d964e8aafdba15261a0450475325ad02793d30358d833751b3a8db6fdf
size:    1,687,552 bytes
```

The Windows Desktop copy was replaced with this build and verified identical:

```text
path:     /mnt/c/Users/Ricardo/Desktop/mmx4.z64
SHA-256:  e872d8d964e8aafdba15261a0450475325ad02793d30358d833751b3a8db6fdf
size:     1,687,552 bytes
```

The local and Desktop files also passed a byte-for-byte `cmp` check. The
palette comparison self-test ran as part of `make host-tests`, followed by the
existing movement, wall-jump, collision, combat, and ST00 production suites.

No emulator was launched.

## Remaining uncertainty

The exact PS1 hardware timing of palette upload versus object draw is represented by the two-frame phase state, but the N64 renderer does not expose an equivalent per-object PS1 CLUT. The implementation therefore uses an isolated overlay rather than changing shared stage palette data. This avoids a speculative global palette mutation and preserves the validated dynamic tile/cache lifetime behavior. The ISViewer diagnostics are available if gameplay still reports a missing frame after this ordering fix; no synchronization change is being inferred from that remaining palette limitation.
