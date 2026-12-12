# Wall-slide and wall-jump animation audit

Updated 2026-12-10 against the PS1 decompilation in
`/home/ricardo/mmx4-git` and the extracted wall manifests under `assets/`.

## State and animation mapping

The PS1 player states and animation IDs are:

| N64 state | PS1 transition/state | Animation | Runtime behavior |
| --- | --- | --- | --- |
| `WALL_STATE_CLING` | `player_enter_wall_cling`, `player_wall_cling` | `0x0D` | 8-tick cling entry, then slide |
| `WALL_STATE_JUMP_PUSH` / `WALL_STATE_JUMP_RISE` | `func_800349F4`, `player_wall_jump_push/rise` | `0x0E` | wall-kick push and rise |
| `WALL_STATE_SLIDE` | `player_enter_wall_slide`, `player_wall_slide_down` | `0x0F` | held-direction wall slide |
| `WALL_STATE_SLIDE_RELEASE` | `func_80034B64`, `player_wall_slide_release` | `0x0B` | ordinary falling pose during the 4-tick release |

The collision flags remain the PS1 ordering (`right=1`, `left=2`). A
climbable contact starts cling only when the matching direction is held; a
pressed jump uses a climbable left/right contact directly, including a jump
pressed on the same tick as a swept horizontal wall impact. The character is
turned toward the wall: right-wall contact faces right and left-wall contact
faces left. Wall-kick velocity still points away from the wall.

## Frame and timing verification

Normal X and Fourth Armor X use the validated 640x160 wall atlases:

- `0x0D`: frames `55, 61, 63`, durations `3, 3, 96`;
- `0x0E`: frames `55, 57, 59, 39`, durations `3, 3, 3, 96`;
- `0x0F`: frame `65`, duration `96`.

Zero uses the extracted resource-0 sprites and ground anchors:

- `0x0D`: frames `35, 38, 39, 40`, durations `2, 2, 2, 96`;
- `0x0E`: frames `35, 36, 37, 22, 23`, durations `3, 3, 3, 4, 3`, with the
  terminal `-1` relative step looping back to frame `22`;
- `0x0F`: frames `41, 42, 43`, durations `2, 2, 2`, with the terminal `-2`
  relative step looping back to frame `41`.

The previous N64 wall timer stopped every Zero sequence on its final frame.
The runtime records now retain the PS1 relative-step values, so Zero’s wall
jump and slide loops animate correctly. The atlas/sprite anchors are the
extracted canvas anchors; X crops use the atlas anchor and Zero uses each
48/55/56-pixel frame’s source anchor. Both paths mirror horizontally through
the same facing flag.

## Rendering versus state failures

Wall state selection is independent from asset availability. Normal X and
Fourth Armor fall back to their ordinary airborne renderer if the wall atlas
is absent; Zero falls back if its selected wall sprite is absent. This avoids a
blank player being mistaken for a collision/state failure. The default ROM
filesystem contains the validated atlas and Zero frame files, and the runtime
checks their dimensions against the metadata before selecting them.

## Validation

The collision implementation was not changed by this restoration. The
existing host collision tests and STG0 validator pass, including swept left and
right wall impacts, slope handling, ceiling crossing, tile boundaries, and all
three character bounds. `make -j2 ROM_OUTPUT=mmx4.z64` also completes and
produces a stage-enabled `mmx4.z64`; use `STAGE_LOADING_ENABLED=0` explicitly
for the character-only prototype screen.

No emulator launch or temporary rendering diagnostic was used for this audit.

## Remaining limitations

The wall asset and transition checks are static/runtime-source validation; a
pixel-level comparison against an emulator capture remains outstanding. The
N64 port still models only the loaded static STG0 terrain, so moving or dynamic
wall objects and exact PS1 scheduler/subpixel timing remain outside this
implementation.
