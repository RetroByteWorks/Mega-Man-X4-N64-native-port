# STG0 player collision audit

Updated 2026-12-10 against the original PS1 decompilation in
`/home/ricardo/mmx4-git`.

## Authoritative PS1 routines

- `src/main/1CF60.c:48-68`, `func_8002C760`: copies the character bounds and
  establishes the collision origin. The terrain samples are the origin plus
  the bounds, not the camera-relative sprite rectangle.
- `src/main/1CF60.c:113-167`, `func_8002CA18`/`func_8002CB58`: horizontal
  probes. The left edge is `center - half_width`; the right edge is
  `center + half_width - 1`. Each side samples center, top, and bottom.
- `src/main/1CF60.c:169-201`, `func_8002CC98`: ceiling samples center, left,
  and right at `center_y - half_height`, and accepts only wall attributes.
- `src/main/1CF60.c:203-243`, `func_8002CDD4`: ground samples left, right,
  and center at the bottom probe. The center slope resolver has priority;
  side-slope fallback is used only while grounded, followed by flat terrain.
- `src/main/1CF60.c:245-356`, `func_8002CF98`/`func_8002D180`: the slope
  attribute tables, the `0x10` step special case, and the airborne slope
  acceptance condition.
- `src/main/1CF60.c:359-376`, `func_8002D1F8`: flat ground classes are
  `0x21`, `0x22`, `0x38`, `0x39`, `0x3A`, `0x3C`, `0x3E`, and `0x3F`.
- `src/main/1CF60.c:473-504`, `func_8002D5E4`/`func_8002D6BC`: wall contact
  flags, climbable-wall classes (`0x38`, `0x3A`, `0x3C`), and spike classes
  (`0x3E`, `0x3F`).
- `src/main/1CF60.c:538-561`, `func_8002D7E4`: signed block/tile lookup.
- `src/main/player_common.c:335-336`: X bounds `{0,2,0x0B,0x13}` and Zero
  bounds `{0,3,0x0A,0x13}`.
- `src/main/player_check.c:419-465`: wall jump requires a climbable wall;
  wall cling/slide requires an appropriate held direction and wall contact.

## N64 changes

`src/stage_collision.c` now:

- uses the PS1 side probe coordinates and the PS1 terrain flag bit ordering;
- sweeps every integer leading-edge pixel between the previous and current
  horizontal positions, preventing high-speed walk/dash penetration;
- sweeps upward movement between frames for ceilings using the same three X
  probes;
- ports the `0x01-0x0C` and `0x11-0x1C` slope height tables, center-slope
  priority, grounded side-slope fallback, and the `0x10` re-read behavior;
- selects the first crossed downward surface instead of an older tile row;
- keeps the STG0 layer-0 lookup in world coordinates, including block/tile
  boundaries and negative-coordinate rejection.

`src/main.c` passes the current airborne state into ground resolution. The
existing Zero/Normal X/Fourth Armor X bounds and the existing visual foot
bridge remain unchanged. The existing wall-state logic already follows the
PS1 order: wall jump first, then directional climbable-wall cling/slide, and
it uses the resolved left/right contact flags.

The wall-animation restoration is documented separately in
`docs/wall animation audit.md`. It changes only state-to-animation selection,
facing, wall-table timing, and missing-asset fallback; it does not change the
collision resolver, movement constants, or collision geometry.

## Automated validation

`tests/stage_collision_test.c` is a host-only test using a synthetic STG0
view and the production `src/stage_collision.c`. It covers:

- right and left high-speed wall impacts and pixel-correct separation;
- upward ceiling crossing;
- downward flat-ground crossing;
- slope height and center-probe priority;
- airborne rejection before the slope surface is reached;
- tile/block boundary and negative-world lookups;
- Zero and X character bounds.

Run:

```sh
cc -std=c11 -Wall -Wextra -Werror -Isrc \
  tests/stage_collision_test.c src/stage_collision.c \
  -o /tmp/mmx4-collision-tests/stage_collision_test
/tmp/mmx4-collision-tests/stage_collision_test
python3 tools/validate_stage_collision.py
```

The first command reports `stage collision host tests: PASS`. The STG0
validator also checks the clean asset against the extracted ARC records and
the coordinate boundary cases.

## Remaining limitations

The original PS1 performs collision and movement in 16-bit fixed-point state
and its exact call timing depends on the full game object scheduler. The N64
simulation still converts its per-tick movement to integer collision positions
at the existing API boundary; the new sweep prevents skipped tile contacts,
but subpixel contact timing can differ by at most the existing truncation
point. The `0x10` behavior is reproduced as an upper-tile re-read, while the
PS1 temporarily mutates the player Y before that re-read; unusual stacked
step cases should be validated against an emulator capture. Non-STG0 stages
and moving/dynamic collision objects remain outside this shared static terrain
module.
