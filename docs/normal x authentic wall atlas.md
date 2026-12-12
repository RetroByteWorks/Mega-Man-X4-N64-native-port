# Normal X authentic wall atlas

## Result

Normal X now has an independent full-raster wall atlas built from:

`assets/X/Normal X/normal X ps1 disc/`

The runtime asset is:

`rom:/X/Normal X/wall_authentic/x_wall_atlas.sprite`

The former Normal X atlas and layered component files remain in place as
reference assets, but the runtime no longer selects the layered package.
Fourth Armor and Zero rendering paths were not changed.

## Origin validation

The new PNGs are cropped complete rasters and contain no origin metadata. The
original descriptor-assembled frames under
`output/full_game_extraction/character_resources/x/normal/frames` provide the
PS1 canvas bounds and anchor offsets.

For each required frame, the tool
`tools/build_normal_x_authentic_wall_atlas.py` registers the binary alpha mask
of the authentic raster against its descriptor-assembled counterpart. The
derived crop-local anchor is:

`descriptor_anchor - source_to_descriptor_translation`

All 14 unique frames registered with alpha IoU from 0.772 to 0.900. The
authentic raster is placed in an 80x80 atlas cell so its derived anchor lands
at the common cell origin `(40, 40)`. This keeps the player origin stable while
allowing frame-specific transparent crops.

The alignment sheet is:

`assets/X/Normal X/wall/authentic/authentic_wall_origin_alignment.png`

The machine-readable validation is:

`assets/X/Normal X/wall/authentic/origin_validation.json`

## Frame mappings and anchors

| Animation | Step | Frame | Duration | Crop translation | Anchor |
| --- | ---: | ---: | ---: | ---: | ---: |
| `0x0D` | 0 | 55 | 3 | `(9,-8)` | `(19,32)` |
| `0x0D` | 1 | 61 | 3 | `(8,-7)` | `(16,33)` |
| `0x0D` | 2 | 63 | 96 | `(2,2)` | `(15,30)` |
| `0x0E` | 0 | 55 | 3 | `(9,-8)` | `(19,32)` |
| `0x0E` | 1 | 57 | 3 | `(4,0)` | `(22,24)` |
| `0x0E` | 2 | 59 | 3 | `(0,-1)` | `(19,25)` |
| `0x0E` | 3 | 39 | 96 | `(-6,-5)` | `(19,32)` |
| `0x0F` | 0 | 65 | 96 | `(0,-6)` | `(18,38)` |
| `0x7D` | 0 | 56 | 3 | `(-6,-8)` | `(34,32)` |
| `0x7D` | 1 | 62 | 3 | `(2,-7)` | `(25,33)` |
| `0x7D` | 2 | 64 | 96 | `(2,2)` | `(25,30)` |
| `0x7E` | 0 | 56 | 3 | `(-6,-8)` | `(34,32)` |
| `0x7E` | 1 | 58 | 3 | `(-9,0)` | `(35,24)` |
| `0x7E` | 2 | 60 | 3 | `(-10,-1)` | `(35,25)` |
| `0x7E` | 3 | 40 | 96 | `(2,-5)` | `(22,32)` |
| `0x7F` | 0 | 66 | 96 | `(0,-6)` | `(26,38)` |

Frames repeated by multiple animation families use the same raster and anchor.
The timing remains the original PS1 timing:

- `0x0D`: `3, 3, 96`
- `0x0E`: `3, 3, 3, 96`
- `0x0F`: `96`
- `0x7D`: `3, 3, 96`
- `0x7E`: `3, 3, 3, 96`
- `0x7F`: `96`

## Facing

The renderer continues to use the existing `flip_x` path. For an unflipped
frame, the draw origin is `player_center_x - anchor_x`; for a flipped frame it
uses `width - anchor_x`. This mirrors the raster around the same PS1 character
origin rather than around the crop edge.

## Sources

- PS1 animation table: `/home/ricardo/mmx4-git/src/main/player_animations.c`,
  `D_80119724`, `D_80119730`, `D_80119740`, `D_80119744`, `D_80119750`, and
  `D_80119760`.
- PS1 wall-entry setup: `/home/ricardo/mmx4-git/src/main/player_enter.c`,
  `player_enter_wall_cling`, `func_800349F4`, and
  `player_enter_wall_slide`.
- Existing coordinate research: `docs/normal x wall sprite correction.md`
  and `docs/wall animation audit.md`.
- Runtime atlas selection: `src/main.c`.

No player simulation, movement, collision, controller, camera, Fourth Armor,
or Zero code was changed.
