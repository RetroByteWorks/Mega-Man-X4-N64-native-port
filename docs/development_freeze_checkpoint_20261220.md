# Mega Man X4 N64 development freeze checkpoint

Date: 2026-12-20
Status: development frozen pending physical N64 validation
Scope: current source, renderer behavior, performance evidence, and ROM identity

## Checkpoint identity

The active worktree is `/home/ricardo/mmx4-n64`. The local Git repository has
no commits yet; `git status` therefore reports the project as untracked rather
than providing a meaningful `HEAD` diff. The current source delta is compared
against the preserved pre-optimization snapshot
`backups/shared_visibility_baseline_20261220`.

The current ROM was preserved separately at:

`backups/development_freeze_20261220/mmx4-current.z64`

| Artifact | Size | SHA-256 |
|---|---:|---|
| Current `mmx4.z64` | 2,097,152 bytes | `49f2aa67aadd2b95229f99414890794504d1ab995535d5032cda9949645c9ff4` |
| Preserved freeze copy | 2,097,152 bytes | `49f2aa67aadd2b95229f99414890794504d1ab995535d5032cda9949645c9ff4` |
| Pre-shared-visibility ROM | 2,097,152 bytes | `9e0abbb028459042f64d28923d4a2ef28263daf86fb83eba93fb9f46b6199026` |

The previous slope checkpoints remain separate and untouched:

- `backups/descending_slope_baseline_20261219/mmx4.z64`
  (`4e68ff0bbff0dbd750b919167dad4da3228d2d9fb320f90e39dd72781cb0bac3`)
- `backups/slope_flat_baseline_20261219/mmx4.z64`
  (`ed9139cf342254d430c5e522a0a35f949a5cff0c6d78d99ecdf55a4ef2ad4330`)
- `backups/adjacent_slope_baseline_20261219/mmx4.z64`
  (`462b9294f74d7cb9c105baf8567259f9fdff124a235044fa35901d8f0df1c617`)
- `backups/vertical_camera_baseline_20261219/mmx4.z64`
  (`f65b46df872cb6afaa67120780a813b7e0320f913f4a5b730c26d2e35a7455f8`)
- `backups/vertical_camera_diagnostics_baseline_20261219/mmx4.z64`
  (`f07dcf4b895c45cdecc0571899afd689f291c5dd02541652eb77ac272fc827a8`)

The freeze directory also contains:

- [`shared_visibility.patch`](../backups/development_freeze_20261220/shared_visibility.patch), the exact source/test delta against the prior snapshot;
- [`mmx4-current.z64`](../backups/development_freeze_20261220/mmx4-current.z64), the preserved current ROM.

## Current renderer architecture

The production stage path is owned by [`src/stage_renderer.c`](../src/stage_renderer.c)
and [`src/stage_renderer.h`](../src/stage_renderer.h).

1. STG0 v2 loads the validated renderer cache when available. The cache
   contains canonical tile metadata, spatial bucket offsets, spatial indices,
   and converted TLUT data. Invalid or absent cache data falls back to the
   runtime cache builder.
2. The renderer keeps native metadata and a fixed visible-candidate buffer.
   Camera movement rebuilds the visible candidate list by traversing spatial
   buckets, deduplicating indices, clipping to the viewport, and restoring
   canonical metadata order.
3. Effective layer camera coordinates are computed once through the existing
   cache. Layers 0 and 1 share one spatial query when their effective cameras
   match. Layer 2 remains independent when its coordinates differ.
4. Stage rendering preserves the fixed pre-player and post-player phases.
   Searchlights, player sprites, combat effects, and damage feedback retain
   their existing phase ownership and ordering.
5. CI4 stage drawing retains one local TILE0 texture resident at a time.
   Palette data uses the existing bounded 16-slot TLUT cache. No multi-tile
   TMEM residency was added.
6. Dynamic tile changes use the existing bounded synchronization path and do
   not rebuild or reallocate the complete renderer cache during gameplay.

## Performance work and results

### Offline STG0 renderer cache

The serialized RCCH cache removes startup-time metadata sorting and spatial
index construction from the normal path. It still decodes into the existing
native structures and preserves runtime fallback. The cache validator recorded
`tiles=8336`, `spatial_refs=8336`, and `section_bytes=188600`.

### Character-scoped and CI4 startup loading

The current defaults initialize Normal X only and skip unused CI4 support at
startup:

```text
STARTUP_CHARACTER=NORMAL_X
STARTUP_CHARACTER_SCOPED_INIT=1
STARTUP_SKIP_CI4_SUPPORT=1
```

This avoids eagerly loading unrelated character groups and the disabled CI4
frame-0 path in the normal startup configuration.

### Offline allocation-order correction

The earlier offline-cache comparison showed a smooth runtime-cache ROM and a
choppy offline-cache ROM under the same Gopher64 input sequence. Reproducing
the runtime allocation order for the offline RCCH path restored smooth manual
gameplay. The evidence showed changed code/data/heap placement and swapped
visibility-buffer allocation order, not changed metadata, spatial ordering,
TLUT values, or normal tile submissions.

This is a historical controlled result, not a new run of the current ROM.

### Shared visibility queries and effective-camera caching

The current source groups layers 0 and 1 when their effective camera
coordinates match, while retaining an independent layer-2 query when needed.
The regression tests cover identity and transformed cameras, horizontal,
vertical, and diagonal scrolling, bucket boundaries, deduplication, dynamic
metadata, and fallback behavior.

Against the preserved pre-optimization source, the delta is:

| File | Change |
|---|---:|
| `src/stage_layer_transform.c` | 76 insertions, 18 deletions |
| `src/stage_layer_transform.h` | 1 insertion, 1 deletion |
| `tests/stage_layer_transform_test.c` | 170 insertions, 59 deletions |

No player, collision, camera behavior, parallax ratio, asset, transparency,
or render-phase code was changed by this optimization. No runtime frame-time
measurement isolating its benefit is recorded; its retained benefit is one
fewer spatial query where effective coordinates match, with unchanged
candidate ordering.

### Multi-texture TMEM residency

The read-only TMEM audit found that bounded multi-texture residency is
technically possible but not appropriate for this freeze. The current
canonical order has long reuse distances and only modest modeled savings:

| Scope | Current uploads | Four-texture LRU | Seven-texture LRU |
|---|---:|---:|---:|
| Pre-player | 6,108 | 5,908 | 5,880 |
| Post-player | 1,549 | 1,524 | 1,518 |
| Combined | 7,657 | 7,432 | 7,398 |

These are canonical-order simulations, not hardware timings. A multi-texture
implementation would add fixed descriptor assignment, TMEM synchronization,
TLUT rebinding, and invalidation at player/searchlight/render-phase boundaries.
The existing single-TILE0 model is simpler and already has known ownership
boundaries. Multi-texture residency is deferred until after physical testing.

## Latest performance measurements

The latest numeric runtime evidence available in the repository is the
ISViewer capture documented in [`docs/stage_loading_performance_audit.md`](stage_loading_performance_audit.md).
It uses the N64 CP0 counter, not host wall-clock time:

| Phase | N64-timer measurement |
|---|---:|
| Start press to first playable frame | 2,397,295 us (2.397 s) |
| Stage initialization | 2,142,195 us (2.142 s) |
| Renderer-cache construction | 1,602,647 us (1.603 s) |
| Normal X resources | 111,132 us |
| Combat effects | 65,582 us |

The same report observed roughly 21–22 seconds of host execution in Gopher64,
approximately 8.8–9.2 times slower than the N64-timer interval. That host
multiplier is not a hardware performance measurement and was not attributed to
one routine.

The existing manual Gopher64 A/B evidence recorded:

- runtime-cache ROM: smooth;
- original offline-cache allocation order: choppy;
- corrected offline allocation-order diagnostic: smooth;
- eager profiling baseline: smooth.

The current `mmx4.z64` was not relaunched during this checkpoint. No new
emulator or hardware measurement is claimed here.

## Current build configuration

The active `Makefile` defaults used for the current ROM are:

```text
STAGE_LOADING_ENABLED=1
STAGE_SUBSTAGE=00
STAGE_CHUNK_CACHE_EXPERIMENTAL=0
STAGE_CHUNK_COMPOSITION_ENABLED=1
STAGE_RUNTIME_DIAGNOSTICS=0
STAGE_CAMERA_RUNTIME_DIAGNOSTICS=0
STAGE_EFFECT_RUNTIME_DIAGNOSTICS=0
STAGE_GLASS_BLEND_DIAGNOSTIC=0
STAGE_GLASS_CPU_DIAGNOSTIC=0
STAGE_GLASS_SPAN_CPU_DIAGNOSTIC=0
STAGE_RENDERER_OFFLINE_CACHE=1
STAGE_RENDERER_CACHE_COMPARE=0
STAGE_RENDERER_OFFLINE_RUNTIME_ALLOC_ORDER=1
STAGE_RENDERER_MEMORY_DIAGNOSTICS=0
STAGE_RENDERER_FRAME_PROFILING=1
STAGE_RENDERER_FRAME_PROFILING_LOG=1
STAGE_RENDERER_DIAGNOSTIC_PATH=0
STAGE_PALETTE_ANIMATION_DIAGNOSTICS=0
TITLE_RUNTIME_DIAGNOSTICS=0
NORMAL_X_DASH_INPUT_DIAGNOSTICS=0
TITLE_ANIMATION_DEBUGGER=0
STARTUP_CHARACTER=NORMAL_X
STARTUP_CHARACTER_SCOPED_INIT=1
STARTUP_SKIP_CI4_SUPPORT=1
STARTUP_PROFILE=1
```

The current ROM is `mmx4.z64`, 2,097,152 bytes, SHA-256
`49f2aa67aadd2b95229f99414890794504d1ab995535d5032cda9949645c9ff4`.
This checkpoint did not rebuild it.

## Outstanding rendering and gameplay defects

These remain open or require runtime confirmation; they are not addressed by
the freeze delta:

- The reported double-tap dash behavior still requires emulator/physical
  runtime confirmation even though host dash and wall-state tests exist.
- Horizontal camera behavior and the missing background-repeat behavior remain
  open investigation items.
- Exact physical-N64 frame pacing and the relationship between profiling,
  code placement, heap placement, and smooth gameplay remain unverified.
- Title-screen fidelity still has unresolved source/ROM identity, facet-state,
  shared-edge coverage, global filter/STP, and final X4 phase/overlap questions.
- Glass transparency fidelity remains deferred.
- Damage-flash fidelity is implemented within the current stage-core scope but
  is not a complete proof of PS1-wide transparency/palette behavior.
- Some Zero timing/effect behaviors and broader gameplay-system coverage remain
  outside this freeze checkpoint.
- The current implementation is stage-focused; broader stage-object/enemy
  lifecycle integration remains unfinished.

No item above authorizes a post-freeze engine or asset change.

## Physical N64 validation requirements

Use the preserved freeze ROM, not a newly rebuilt variant, and record the
cartridge/flash workflow and ROM hash before testing.

Required checks:

1. Confirm the physical ROM hash is
   `49f2aa67aadd2b95229f99414890794504d1ab995535d5032cda9949645c9ff4`.
2. Exercise idle, horizontal scrolling, vertical scrolling, diagonal scrolling,
   layer/parallax transitions, searchlights, player rendering, dynamic tile
   destruction, damage flash, and transparency boundaries.
3. Repeat the double-tap dash sequence and the slope-transition cases covered
   by the host tests.
4. Observe frame pacing, missed VBlanks, catch-up ticks, visible stalls, and
   controller timing on physical hardware. Emulator smoothness is not hardware
   proof.
5. Confirm no texture/TLUT corruption occurs after player rendering, palette
   changes, combat effects, or phase transitions.
6. Record the exact test sequence, display mode, cartridge configuration,
   observed behavior, and whether each item worked, partially worked, failed,
   or regressed.

No multi-texture residency should be introduced before these checks complete.

## Proposed repository checkpoint

No commit or push was performed. Because the repository has no commits, the
candidate source diff is the three-file patch in
[`backups/development_freeze_20261220/shared_visibility.patch`](../backups/development_freeze_20261220/shared_visibility.patch)
relative to the preserved shared-visibility baseline. The freeze document and
ROM copy are additional checkpoint artifacts only.

Proposed commit message:

```text
stage: retain shared visibility queries for development freeze
```

The commit should not be created until Ricardo reviews the patch, the
checkpoint document, and the separated ROM artifacts.

## Validation status

This checkpoint preparation performed read-only inspection, hashing, copying
of the current ROM, and patch/document generation. It did not modify engine
logic or assets, build a ROM, launch an emulator, run host tests, commit, or
push.
