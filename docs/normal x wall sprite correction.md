# Normal X wall sprite correction

## Result

Normal X wall poses now use the extracted Normal X component sprites at
runtime.  The movement/state implementation is unchanged.  Fourth Armor and
Zero continue to use their existing paths.

The visual verification sheet is:

`assets/X/Normal X/wall/normal_wall_comparison.png`

Each row compares the extracted Normal X reference, the existing Fourth Armor
composition, and the corrected Normal X component composition.

## PS1 mapping

The original animation table is `D_80119DF0[144]` in
`/home/ricardo/mmx4-git/include/main/player_animations.h` and the extracted
frame records are under
`output/full_game_extraction/character_resources/x/normal/frames`.

| State | Animation ID | Steps | Frame IDs | Durations |
| --- | --- | --- | --- | --- |
| Wall cling | `0x0D` | 0, 1, 2 | 55, 61, 63 | 3, 3, 96 |
| Wall-jump push/rise | `0x0E` | 0, 1, 2, 3 | 55, 57, 59, 39 | 3, 3, 3, 96 |
| Wall slide | `0x0F` | 0 | 65 | 96 |

The runtime origins are the extracted canvas anchors, not newly calculated
character offsets:

| Frame | Canvas bounds | Anchor offset |
| ---: | --- | --- |
| 55 | `[-28, -24, 21, 31]` | `[28, 24]` |
| 57 | `[-26, -24, 21, 31]` | `[26, 24]` |
| 59 | `[-19, -24, 15, 32]` | `[19, 24]` |
| 61 | `[-24, -26, 25, 31]` | `[24, 26]` |
| 63 | `[-17, -32, 31, 31]` | `[17, 32]` |
| 39 | `[-13, -27, 26, 32]` | `[13, 27]` |
| 65 | `[-18, -32, 22, 35]` | `[18, 32]` |

The component order is the PS1 draw order `8, 5, 7, 6`:

1. legs (`subtable 8`)
2. helmet/head (`subtable 5`)
3. hands, arms, and buster (`subtable 7`)
4. torso (`subtable 6`)

All Normal X components use CLUT `0x7843`.  The corresponding Fourth Armor
records use the same frame coordinates and draw order, but use CLUT `0x7844`
for subtable 7 (the arm/weapon component); the other components remain on
`0x7843`.  This is why the PS1 data does not support substituting a separate
Fourth-body geometry table.

The extraction preserves the source texture-page VRAM rectangles in each
frame JSON under `pieces[].texture_vram_rect`.  These wall poses draw from
the shared X texture region at `x_word` 320–380 and `y` 0 or 16, in 4-word by
16-row tiles; the exact tile coordinates remain per-piece in the source JSON.
The palette resource is slot 9, with source index 0.  The N64 package bakes
those extracted page/CLUT results into transparent component PNGs; it does not
replace them with a new texture page or palette.

## Root cause and correction

The source audit found no direct Normal-X-to-Fourth-Armor asset reference in
the current tree.  The prior production path represented Normal wall poses as
a single composed atlas, which made the source-specific component selection
implicit and provided no runtime validation of the Normal component package.
The extracted Normal and Fourth records are geometrically identical; the
observable armor distinction is the component CLUT selection.

The correction packages the authentic Normal pieces from the existing PS1
extraction, reassembles each frame byte-for-byte, and loads the four Normal
layers from:

`rom:/X/Normal X/wall_layers/frame_<id>/{legs,head,hands_arms,torso}.sprite`

`src/main.c` validates every loaded layer against the audited frame canvas and
uses the layered path for Normal X.  The atlas remains only as a validated
fallback.  `src/wall_animation_runtime.h` retains the original animation
timing, frame IDs, anchors, and facing-flip behavior.

The extraction/package implementation is in
`tools/build_normal_wall_layers.py`; its manifest is
`assets/X/Normal X/wall/layered_wall_animation_mapping.json`.

No collision, controller, movement, state-transition, stage, camera, Fourth
Armor, or Zero code was changed.

## ROM filesystem packaging fix

The first ROM containing the layered renderer still had an old DFS image.  The
files existed on the host filesystem, but the Makefile only tracked broad
top-level filesystem prerequisites, so nested `Normal X/wall_layers` files did
not invalidate `build/mmx4.dfs`.

The Makefile now names every required component explicitly:

`filesystem/X/Normal X/wall_layers/frame_{039,055,057,059,061,063,065}/{legs,head,hands_arms,torso}.sprite`

The rebuilt DFS was checked byte-path-by-byte-path: all 28 paths exist on disk
and in the ROM filesystem image.  No missing or empty PS1 component is being
silently replaced; every listed component has source descriptor pixels.
