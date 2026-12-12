# Wall-jump restoration

Updated 2026-12-10 after comparison with the PS1 decompilation in
`/home/ricardo/mmx4-git`.

## Root cause

The swept horizontal resolver correctly stopped the player at a solid wall,
but the N64 wall-action code then re-used that resolver as a synthetic one
pixel probe. A right-wall correction leaves the inclusive player edge at the
pixel immediately before the wall tile. The follow-up `+1` call started at
that same corrected position, so it sampled the outside pixel and cleared the
right contact before `player_check_wall`-equivalent logic ran. Wall cling,
wall slide, and the second jump press therefore never activated against a
real `0x38` wall.

The PS1 performs a separate post-correction side-probe pass. The N64 now has
the equivalent `stage_collision_sample_wall_contact()` query. It samples the
corrected left/right boundary with the PS1 top/center/bottom ordering and
preserves the first solid attribute's climbability. The authoritative swept
impact flags are also retained for the same tick, so high-speed horizontal
movement cannot lose a newly contacted climbable wall.

## State behavior restored

- `0x38`, `0x3A`, and `0x3C` remain climbable; `0x39` remains solid but
  non-climbable.
- Airborne contact while holding toward a climbable wall enters cling.
- Cling uses the original 8-tick timer without accumulating airborne gravity,
  then enters slide at the original `1.4375 px/tick` downward velocity on the
  slide state's first update.
- A new jump press during cling or slide enters the wall-jump push. Contact
  alone never starts a wall jump, and the jump edge used to leave the ground
  is not reused if the same swept movement tick reaches a wall. Holding jump
  therefore cannot repeatedly trigger wall jumps.
- Grounded jump selection is evaluated before every wall-state branch. The
  first A press always clears any stale wall state and starts the normal jump;
  only a later A edge can wall-jump from either the left or right wall.
- Wall-jump velocity remains PS1-compatible: `2 px/tick` away from the wall,
  or `4.125 px/tick` with dash input; vertical launch is `5.625 px/tick`
  upward in the N64 coordinate convention.
- Right-wall contact faces right and left-wall contact faces left.
- Animation IDs remain PS1-compatible: cling `0x0D`, wall jump `0x0E`, slide
  `0x0F`, and ordinary falling `0x0B` after slide release. Existing Normal X,
  Fourth Armor, and Zero descriptors/timing are retained and are selected by
  the repaired state transitions.

## Input-order correction

The earlier host test only exercised wall predicates, so it could pass while
the ROM's complete update routine still had a transition defect. The
production routine is now shared by the ROM and host test as
`src/player_simulation.c:94-594`; `src/main.c` calls that same routine.

The remaining discrepancy was the post-vertical wall re-probe: it could enter
cling on the same tick that a grounded A edge had already started a normal
jump. `jump_started_this_tick` now suppresses only that same-tick re-entry;
the next airborne tick can still enter cling normally. This is the N64
equivalent of the PS1 state transition ordering, not a cooldown or extra
gameplay state.

The PS1 comparison is:

- `src/main/player_common.c:855-867` derives `pressed_input` from a held-input
  edge;
- `src/main/player_check.c:152-180` gives the new jump edge to
  `player_enter_jump` before airborne wall checks;
- `src/main/player_enter.c:235-253` assigns normal jump velocity and enters
  `PLAYER_JUMP`;
- `src/main/player.c:236-289` performs airborne movement and then checks the
  wall path;
- `src/main/player_check.c:419-465` checks a newly pressed jump before held
  directional pushing, with climbability required;
- `src/main/player.c:304-476` and `355-428` implement cling, slide, wall-jump
  push, and wall-jump rise in that order.

The corresponding `mmx4-collision-audit.z64` build is retained under
`build/collision_audit/`; its object still contains the shared
`player_wall_contact` symbol. No collision geometry, sweep, slope, ceiling,
or sprite path was changed for this input-order correction.

## PS1 jump grace period and Fourth Armor input

The PS1 jump-entry routine writes `unk8A.bytes.high = 0xA` in
`/home/ricardo/mmx4-git/src/main/player_enter.c:235-253`. The jump state in
`/home/ricardo/mmx4-git/src/main/player.c:236-275` does not call
`player_check_wall` while that byte is nonzero; it decrements the byte once
per subsequent `PLAYER_JUMP` update and resumes wall checking only when it
reaches zero. The N64 state now follows that ordering: entry initializes ten
ticks, the entry tick is not consumed, and the next ten jump updates suppress
only cling/slide/jump state activation. Swept physical wall resolution still
runs. Landing clears the counter, while entering another jump overwrites it;
falling is not gated by the jump counter, matching the PS1 state split.

The production input path now combines analog-stick movement with D-pad
left/right for all three characters. This restores Fourth Armor's missing
D-pad movement without changing its analog behavior or its existing dash and
armor-input handling.

The ST00 production test loads `filesystem/stages/ST00_00_X.stg`, uses the
production 48x49 simulation dimensions and per-character collision bounds,
routes edges through `player_simulation_scheduler`, and calls
`player_simulation_tick` for both wall sides and all three characters. It
holds the direction continuously before, during, and after the initial jump,
checks the ten-update grace period, then checks cling and a separately
pressed wall jump. Candidate locations that would immediately hit a ceiling
are excluded so the test isolates the requested wall transition.

The PS1 wall handlers confirm that `player_check_wall_jump` is called only
with `pressed_input & PLAYER_INPUT_JUMP`; held left/right is used only by
`player_is_pushing_wall` to enter cling or maintain slide. The long production
sequence in `tests/player_wall_stage_test.c` releases A after the initial
jump and holds the wall direction for 60 further simulation updates. It
rejects both wall-jump states and the PS1 wall-kick velocity throughout.
Wall-cling entry now also mirrors `player_enter_wall_cling` by clearing stale
dash/kick velocity and dash animation state before selecting the cling pose.

## Sprite composition correction

The Normal X and Fourth Armor wall atlases are separate indexed assets. Their
PS1-derived frame tables use the same wall animation IDs and geometry, but
Normal X selects the Normal X atlas while Fourth Armor selects its own armor
atlas. The atlas crops are CI4/CI8 sprites with an indexed transparent entry.
The crop renderer previously disabled TLUT and sent these sprites through the
generic surface blitter, which made the indexed pixels appear as the wrong
shadow-like composition. Cropped sprites now use the existing
`rdpq_sprite_blit()` path, preserving the asset CLUT, transparency, origin,
draw order, and horizontal mirroring. Zero's working full-sprite path is
unchanged.

## Tests and build

`tests/player_wall_state_test.c` and `tests/player_wall_stage_test.c` call the
production player tick, not isolated predicates. `make host-tests` covers the
consecutive grounded-jump, airborne-contact, grace period, cling, slide, and
second-A wall-jump sequence for Normal X, Fourth Armor X, and Zero on both
wall sides, including adjacent-wall first-A priority and `0x39` rejection.
The existing STG0 validator also continues to pass.

The ROM was rebuilt with:

```text
make -j2 ROM_OUTPUT=mmx4.z64
```

No movement constants, collision geometry, slopes, ceiling handling, or
ordinary sprite rendering were changed. Gopher64 was not launched.

The rebuilt ROM was copied to `C:\Users\Ricardo\Desktop\mmx4.z64`. Both
copies are 1,638,400 bytes and have SHA-256
`bd8556ccf148c66261e0d27b797a994a2db329a8260eccbf27de092bd0c34528`.

## Remaining limitations

The automated tests cover the production state routine and collision contact
decisions, but they do not capture emulator framebuffer output. A live
Gopher64 visual check is still required for the previously unresolved Normal X
wall sprite issue; that rendering issue was intentionally left untouched.
No temporary rendering diagnostics were added.
