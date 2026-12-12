# Destructible-core combat freeze audit

Date: 2026-12-10

## Scope and baseline

The opening sections record the read-only production-path audit that preceded
the fix.  The implementation and validation record is appended below;
Gopher64 was not launched.

The local `/home/ricardo/mmx4-n64/.git` repository has no commits, branches,
or reflog entries, so a local Git checkpoint cannot be diffed.  The comparison
baseline is therefore the pre-combat code path described in
`docs/door_combat_audit.md`, the existing pre-combat build artifacts under
`build/collision_audit`/`backups`, and the authoritative PS1 source under
`/home/ricardo/mmx4-git`.  This limitation is recorded rather than treating
an unrelated repository as the stable checkpoint.

## Execution path traced

The relevant current path is:

1. `spawn_normal_x_projectile()` allocates one of eight fixed stack-resident
   projectile slots and assigns a monotonically increasing combat token.
2. `update_normal_x_projectiles()` advances each active slot with a bounded
   `for (i = 0; i < NORMAL_X_PROJECTILE_COUNT; i++)` loop.  Off-screen slots
   are marked inactive.
3. The main loop constructs one world-space attack from the projectile’s
   charge-specific PS1 box and calls `stage_objects_apply_attack()`.
4. `stage_objects_apply_attack()` loops over exactly four item `0x04` cores,
   checks the AABB, applies the target damage profile, updates HP/health state,
   and returns projectile-consumption status.
5. An accepted buster hit marks that slot inactive in the same bounded loop.
   The loop does not compact or restart the array.
6. Only when HP reaches zero does `core_destroy()` request the mutable tile
   effect and increment `terrain_revision`.
7. The next statement calls `stage_objects_update()`.  If the revision
   changed, the main loop calls `stage_renderer_refresh()` before the current
   frame’s `rdpq_attach()`.
8. `stage_renderer_refresh()` calls `rspq_wait()`, frees the renderer’s cached
   metadata, rebuilds tile metadata and spatial indices with `malloc()`, then
   returns to the frame loop.

Zero’s path is equivalent through the target loop, but its PS1 saber IDs are
 rejected by the core’s authoritative damage table, so Zero cannot enter the
 destruction branch.

## Findings by subsystem

| Area | Finding | Freeze relevance |
|---|---|---|
| Intersection | Fixed four-core loop and strict bounded AABB checks; no loop depends on position or HP. | Not the cause. |
| Core indices | Core indices are `0..3`; projectile indices are `0..7`; saber event indices are `1..16` into a 17-entry table. | No invalid production index found. |
| Null access | Normal runtime passes the loaded stage and initialized core array. Tile overlays are allocated during stage load. | No null dereference found in the impact path. |
| Projectile removal | Accepted projectile hits set only `active=0`; iteration continues over the fixed array. | Safe; no use-after-remove path. |
| Damage/repeat | `combat_apply_hit()` stores one token per target. Reusing a token rejects the hit; new projectile tokens can damage later. | Host-tested; not the cause. |
| HP/health state | HP is clamped at zero and `health_bar_fill` is updated after accepted damage. There is no production health-bar draw call. | No health-bar rendering path exists to freeze. |
| Damage feedback | Current core feedback is counters/state only; it does not issue RDP/RSP work or allocate assets. | Not the cause. |
| Stage mutation | Tile effects use fixed `5x10` or `9x6` bounded writes into the allocated overlay. Collision observes the overlay. | Host-tested; no infinite loop or out-of-range write found. |
| Asset loading | No asset load occurs on impact. The only impact-time allocations are renderer-cache rebuild allocations after destruction. | Relevant only on destruction. |
| RDP/RSP | `stage_renderer_refresh()` unconditionally calls `rspq_wait()` from the gameplay update path, then frees/reallocates renderer metadata. | Root-cause boundary. |

## Root cause

The freeze is not in projectile intersection or damage application.  It occurs
when the final accepted hit destroys a core and execution enters the
destruction-only path:

```text
core_destroy()
  -> stage_asset_apply_tile_effect()
  -> terrain_revision++
  -> stage_renderer_refresh()
       -> rspq_wait()
       -> free(cached renderer metadata)
       -> malloc/rebuild tile and spatial metadata
```

`rspq_wait()` is a full RSP/RDP synchronization point in the installed
libdragon implementation: it fences the RDP and waits for the RSP queue.  The
call is made synchronously during gameplay simulation, before the current
frame attaches a display surface.  The pre-combat path had no mutable tile
transition and therefore never entered this wait/free/rebuild sequence during
projectile processing.

This is the only blocking operation reachable from a core impact.  The
renderer refresh also introduces a second allocator lifecycle into the live
frame path.  That makes the destruction transition the freeze boundary even
though the collision and damage code itself terminates correctly.  The
available evidence cannot distinguish whether the hardware hangs in the
full-sync wait or in the subsequent renderer-cache lifecycle without the
requested runtime instrumentation/emulator run; both are inside the same
destruction-only call and must be treated as one root-cause boundary until a
nonblocking refresh is designed.

## Production-path regression coverage added

`tests/combat_freeze_regression_test.c` links the production
`combat.c`, `stage_objects.c`, `stage_loader.c`, and `stage_collision.c`
implementations.  It uses the actual four ST00_00 core records and the
authoritative projectile boxes:

- normal `(-10,-6,0x12,0x0B)`, damage 3;
- partial `(-13,-7,0x1D,0x0D)`, damage 15;
- full `(-34,-19,0x40,0x24)`, damage 8.

The test covers accepted and repeated tokens, each charge class, complete
destruction of all four subtypes, HP and health-state depletion, progression
flags, destruction-state entry, and all four mutable tile-effect regions
becoming passable through the production collision query.  The existing
movement, wall-jump, and stage-collision tests remain in the same host test
target.

The host tests pass, including the new production-path regression.  An
AddressSanitizer/UBSan run of the combat module also reports no combat-module
invalid access; LeakSanitizer itself cannot run in this environment’s
ptrace-managed process, so leak detection was disabled for that isolated run.

## PS1 comparison

The PS1 `func_8002DD04()` also performs a bounded scan of the active weapon
array, and `func_8002DE30()` performs token rejection before HP subtraction.
The PS1 core applies its tile effect only when HP reaches zero.  Thus the N64
intersection/token/HP behavior matches the audited control flow.  The new
N64-only operation is the renderer cache refresh and full RDP/RSP wait needed
to make mutable STG0 tiles visible; that operation was the identified freeze
boundary addressed below.

## Implemented safe update path

The destruction transition now has two deliberately separate effects:

1. `core_destroy()` applies the mutable tile overlay immediately on the CPU,
   so stage collision removes the physical blocker in the same simulation
   path. It also sets one bit in `stage_objects_t::pending_tile_effects`.
2. The main loop consumes that bit mask only after `rdpq_attach()` and before
   the ST00_00 background draw. A successful
   `stage_renderer_sync_tile_effects()` clears the bits; a failed sync leaves
   them pending for a later frame.

The renderer no longer calls `stage_renderer_refresh()` for combat. It keeps a
fixed pool of 212 `stage_tile_metadata_t` entries, enough for the authoritative
`5x10 + 3*(6x9)` effect regions. Synchronization validates the complete
requested mask, fills the pool without allocation, and sorts only those
replacement entries. Static cached entries whose world tile is overridden are
skipped, so an old intact tile cannot remain visible; zero-valued effect cells
also correctly erase the old tile. Spatial indices, palette tables, texture
pages, chunk surfaces, and renderer metadata allocations are not freed or
rebuilt.

Dynamic effect entries use the original layer-0 ordering flags, descriptor,
texture page, palette bank, semitransparency bit, and PS1 ordering phase. They
are drawn through the existing indexed renderer in world coordinates and are
viewport-clipped only at draw time. With the optional chunk cache enabled,
existing cached surfaces remain allocated but are bypassed while dynamic
effects are active; no in-flight surface is reused or released.

The installed libdragon source was audited at
`/home/ricardo/libdragon/src/rspq/rspq.c:1256` and
`/home/ricardo/libdragon/include/rdpq_attach.h`: `rspq_wait()` fences RDP/RSP,
while `rdpq_detach_show()` schedules display presentation without waiting.
The new sync path does not remove or replace the wait used by renderer
shutdown, and it does not mutate framebuffers, texture pages, palette storage,
or chunk surfaces referenced by outstanding commands. The prior exact
hardware hang point therefore remains uncertain between the old `rspq_wait()`
and its live free/reallocation sequence, but neither operation is on the new
combat destruction path.

## New regression coverage and build

`tests/combat_freeze_regression_test.c` now also checks the pending effect mask,
repeated/idempotent tile mutation, and the override marker used to invalidate
static renderer entries. It still covers all four production cores, all charge
classes, repeated impacts, HP depletion, collision removal, and progression
state. `make host-tests` passes, and `git diff --check` reports no whitespace
errors.

The ROM was compiled with `make -j2 mmx4.z64`:

```text
mmx4.z64 SHA-256  8efc51253307278b1405febfca1093fb030fa072f9318f74e29c5e521e60e3fa
Desktop ROM      17a25841a36f7946f1c88788220b72766d84c47ec04c1ef16446be6a0d10c5ae
```

The Desktop ROM was read only and was not overwritten. Gopher64 was not
launched.
