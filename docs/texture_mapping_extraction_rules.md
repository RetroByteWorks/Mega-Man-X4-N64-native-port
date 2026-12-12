# PS1 texture mapping extraction rules

The original generic sprite primitive selects the logical texture-page layout
from object `active` flags. Extraction tools must carry those flags as part of
the resource specification; they must not assume one global weapon atlas.

| Active flag | Logical atlas | PS1 remap | Texture base |
| --- | ---: | --- | ---: |
| `active & 0x20` | 80 tiles wide | `((index / 80) << 8) + (index % 80)` | `0x5B0` |
| `active & 0x40` | 176 tiles wide | `((index / 176) << 8) + (index % 176)` | `0x600` |

The `0x20` and `0x40` layouts are distinct. A resource using one layout must
not be decoded with the other layout, even when both resources come from the
same PS1 upload archive. The extractor rejects objects with both bits set or
with neither mapping bit set until a resource-specific rule is established.

For `item_04_destructible_core` explosions, the original spawn helper sets
`active = 0x21`. The production extraction command therefore selects:

```text
--active 0x21
atlas_width_tiles=80
texture_mapping=active bit 0x20; 80 tiles; base 0x5B0
```

The builder preserves the 176-tile implementation for future resources by
accepting `--active 0x40` and retaining the `TEXTURE_MAPPING_176` path. The
mapping regression test covers both paths with tagged synthetic upload
sectors.

The mapping is applied before descriptor flips, CLUT lookup, transparency, or
RGBA32 conversion. This preserves PS1 indexed texels and keeps geometry,
origins, and palette behavior independent from atlas selection.

Authoritative implementation and references:

- `tools/build_core_visual_effect_assets.py`
- `tools/test_texture_mapping.py`
- `/home/ricardo/mmx4-git/src/main/14A60.c`
- `/home/ricardo/mmx4-git/asm/us/main/nonmatchings/14A60/func_80024334.s`
- `docs/explosion_palette_investigation.md`

## Implementation verification

The production core-effect assets were regenerated from the original
`PL00_U.ARC` and `COL00_0X.ARC` sources. All 15 packaged frames decode as
64x64 RGBA32 sprites and match the authoritative 80-tile render with effective
CLUT `0x7806`, including sampled-word transparency and the existing origin.

Regression coverage now includes:

- `tools/test_texture_mapping.py`: tagged synthetic upload checks for both
  80-tile (`0x20`) and 176-tile (`0x40`) paths;
- `tools/validate_core_explosion_assets.py`: decompressed pixel equality for
  all 15 packaged core frames;
- existing palette, movement, wall-jump, stage-collision, combat, and ST00
  production host tests.

`make host-tests` passed. The ROM was compiled with `make -B -j2 mmx4.z64`:

```text
SHA-256: e872d8d964e8aafdba15261a0450475325ad02793d30358d833751b3a8db6fdf
size:    1,687,552 bytes
```

The matching copy at `/mnt/c/Users/Ricardo/Desktop/mmx4.z64` has the same
SHA-256 and passed `cmp`. Gopher64 was not launched.
