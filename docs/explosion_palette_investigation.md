# ST00_00 destructible-core explosion palette investigation

Date: 2026-12-11

This was a read-only investigation. No production C source, ROM, checked-in
effect asset, or emulator state was modified. The original PS1 decompilation
in `/home/ricardo/mmx4-git` is authoritative.

## Result

The palette discrepancy is caused by extraction/index addressing, not by the
selected CLUT or by N64 runtime palette state.

The original explosion is spawned with `active = 0x21`. In the original
generic sprite primitive, bit `0x20` selects the 80-tile texture-page mapping:

```c
texture_index = ((index / 80) << 8) + (index % 80) + 0x5B0;
```

The current extraction path instead reconstructs a 176-tile-wide atlas, which
corresponds to the primitive's separate `active & 0x40` mapping. The same raw
upload is therefore indexed through the wrong tile-page arrangement before the
CLUT is sampled. The previous change to transparency and CLUT-word conversion
could not correct that earlier texture association error.

The original effective explosion CLUT is `0x7806` for every core explosion
variant and frame. The palette is not dynamically changing between frames, and
the current N64 effect draw does not inherit a stage or character TLUT.

## Evidence artifact

The generated comparison sheet includes the raw indexed frame compositions,
the 80- and 176-tile interpretations, every relevant candidate PS1 palette,
the effective PS1 render, and the current N64 source-equivalent render:

[explosion palette comparison contact sheet](../output/explosion_palette_investigation/explosion_palette_comparison_contact_sheet.png)

[machine-readable measurements](../output/explosion_palette_investigation/investigation_measurements.json)

The read-only generator is [investigate_explosion_palette.py](../tools/investigate_explosion_palette.py).

## Original PS1 execution path

### Initialization and animation

The object implementation is:

`/home/ricardo/mmx4-git/src/main/misc/misc_23_explosion_puff.c`

`explosion_puff_init()` performs the following setup:

| Field | Original value/source |
| --- | --- |
| sprite descriptor table | `SP_SPRITE_FRAMES + SP_SPRITE_FRAMES[2]` |
| animation table | `explosion_animations` |
| base texture | `WEAPON_TEXTURE_BASE` |
| variant 0/1 base CLUT | `OBJECT_CLUT(0x7805)` |
| variant 2 base CLUT | `OBJECT_CLUT(0x7806)` |
| object active flags | set by `spawn_explosion_at()` to `0x21` |
| visual layer | `VISUAL_SATURN_LAYER(1)` in the spawn helper |

The core destruction routine in
`src/main/items/item_04_destructible_core.c` emits the shared object through
`func_800AF878()` every four weapon frames, alternating variants 0 and 1.
The core uses variant 2 only through the shared explosion object's general
animation facility, not for the normal ST00_00 destruction cadence.

The animation table is unchanged from the earlier audit:

| Variant | PS1 frame IDs | Durations in frames |
| --- | --- | --- |
| 0 | `0x12..0x18` | `2, 2, 2, 3, 4, 5, 6` |
| 1 | `0x19..0x20` | `4, 4, 4, 5, 6, 7, 7, 7` |
| 2 | `0x02..0x11`, then hold `0x11` | `2,2,2,2,2,2,2,2,2,2,2,3,3,4,5,6,96` |

The frame descriptor source is `PL00_U.ARC` record 9, handler 0, argument 3,
which contains `SP_SPRITE_FRAMES`; the explosion descriptors are subtable 2.
The texture upload is `PL00_U.ARC` record 1, handler 1, argument 6,
operation 2: 112,640 bytes, 55 `0x800`-byte sectors.

### Sprite descriptors and CLUT selection

The core frame descriptors use these tile ranges:

| Frame IDs | Descriptor tile range | Piece behavior |
| --- | --- | --- |
| `0x12..0x18` | `391..397` | one piece for each frame |
| `0x19..0x1A` | `398..410` with the descriptor-defined gap | one piece for each frame |
| `0x1B` | `411..413` | three pieces |
| `0x1C` | `414..417` | four pieces |
| `0x1D` | `418..421` | four pieces |
| `0x1E` | `422..425` | four pieces |
| `0x1F` | `426..428` | three pieces |
| `0x20` | `429..430` | two pieces |

Every core explosion piece has descriptor flags `0x05`:

- low two bits `01` contribute to the texture index;
- bits `0x0C` produce a CLUT delta of `1`;
- flip bits `0x40` and `0x80` are not set;
- there are no per-piece CLUT differences in these frames.

The primitive routine is in `src/main/14A60.c` and its authoritative assembly
is `asm/us/main/nonmatchings/14A60/func_80024334.s`. It first forms:

```c
index = WEAPON_TEXTURE_BASE + frame_data[1] + ((flags & 3) << 8);
```

For `active & 0x40`, it remaps through 176 tiles and adds `0x600`. For this
object, `active & 0x20` is true, so the selected remap is instead:

```c
texture_index = ((index / 80) << 8) + (index % 80) + 0x5B0;
```

It then computes the primitive CLUT as:

```c
primitive_clut = base_clut + ((flags & 0x0C) >> 2);
if (primitive_clut & 0x30)
    primitive_clut += 0x30;
```

For the core frames, variants 0/1 use `0x7805 + 1 = 0x7806`; variant 2
uses `0x7806 + 0 = 0x7806`. Therefore all three variants use the same
effective 16-word palette range, and no frame selects a different palette.

The UV values are derived from that remapped index (`u = texture_index * 16`,
`v = texture_index & 0xF0`), and the page command is derived from its high
byte (`(texture_index >> 8) | 0x20`). This is why changing only the palette
cannot repair a texture that was associated with the wrong tile-page layout.

## Palette source and candidate comparison

`COL00_0X.ARC` is the stage-common palette archive listed by
`src/main/archive_stage_data.c`. Its one relevant record is handler 0,
argument 5, a 4096-byte transfer into `SP_PALETTE`.

The relevant little-endian PS1 palette words are:

```text
0x7800: 0000 90BC 8CAC ADFA C6BB D306 B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4
0x7805: D306 B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4 0000 90BC 8CAC ADFA C6BB
0x7806: B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4 0000 90BC 8CAC ADFA C6BB D306
0x7810: 0000 90BC 8CAC ADFA C6BB D306 B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4
```

The comparison sheet renders every frame with candidate ranges beginning at
`0x7800`, `0x7805`, `0x7806`, and `0x7810`, and labels each 16-entry swatch.
Only `0x7806` is selected by the original object/descriptor combination.

The PS1 software GPU path confirms that its opaque indexed CLUT variant maps a
nonzero sampled CLUT word to an opaque color and maps only sampled word
`0x0000` to transparent. In the effective `0x7806` range, that transparent
word is palette index 10; index zero is the visible word `0xB623`.

The conversion order is also verified: the original words are BGR555, and the
N64 conversion uses the low 5-bit red, green, and blue fields in the same
order, expanded to 8-bit channels. STP is present in some 16-bit palette words,
but it is not used as a blend selector for this object because semitransparency
is disabled below.

## RGB modulation, semitransparency, and additive behavior

The PS1 generic primitive calls:

```c
setShadeTex(primitive, 1);
setSemiTrans(primitive, object->active & 0x10);
```

`setShadeTex(…, 1)` sets the PS1 texture-gouraud/modulation code bit. The
generic explosion path does not assign a special explosion RGB value; it uses
the primitive RGB fields supplied by the shared primitive buffer lifecycle.
The PS1 SDK's `setSprt16` macro itself only sets length and opcode, so source
inspection cannot reduce that shared-buffer initialization to a unique literal
white value. This is a potential historical modulation detail, but it is not
the current N64 palette source: the N64 effect draw uses baked RGBA32 sprites
and does not set an RDPQ combiner color or per-sprite color modulation.

The object active value is `0x21`, so bit `0x10` is clear. The PS1 primitive
therefore uses the opaque sprite opcode path, not the semitransparent path.
No additive blend mode is selected for the core explosion. The palette's STP
bits do not turn on blending when the primitive's ABE/semitransparency bit is
clear.

## Extraction and N64 runtime audit

The previous extraction script, `tools/build_core_visual_effect_assets.py`,
builds an atlas with dimensions `176 * 16` by `5 * 16` and resolves tile
coordinates with `tile_index % 176` and `tile_index // 176`. That is the
`active & 0x40` arrangement, not the arrangement selected by this object.

The investigation tool reconstructs both arrangements from the same 55-sector
upload:

- 176-tile interpretation: 11 sector columns by 5 upload rows;
- 80-tile interpretation: 5 sector columns by 11 logical rows, matching the
  original `index / 80` and `index % 80` remap.

The contact sheet shows that the 80-tile interpretation produces the coherent
explosion pixel composition under `0x7806`, while the current 176-tile
source-equivalent render samples unrelated portions of the upload. The N64
assets are compressed RGBA32 `.sprite` files generated from that current
176-layout source image; they do not carry a CI4 palette themselves.

The production draw path in `src/main.c` explicitly establishes:

```c
rdpq_set_mode_standard();
rdpq_mode_tlut(TLUT_NONE);
rdpq_mode_alphacompare(1);
rdpq_sprite_blit(...);
```

Thus the stage's CI4/TLUT state is not inherited by these RGBA32 explosion
sprites, and no character palette can override their colors at runtime. The
runtime cannot repair the wrong indexed source association because the index
lookup has already been baked into RGBA32 pixels.

Known PS1 palette writes audited during this investigation do not overlap the
explosion range: the destructible-core flash routine writes its object-local
palette area at `SP_PALETTE_WORDS + 0x3B8`, and the known character/stage
palette animations target their own banked regions. There is no evidence that
the explosion CLUT is dynamically replaced between animation frames.

## Conclusion and scope boundary

The discrepancy originates in extraction/texture-page association:

1. The original object selects the 80-tile mapping through `active = 0x21`.
2. The current asset extraction uses the 176-tile mapping.
3. The original effective CLUT is already correctly identified as `0x7806`.
4. N64 rendering uses non-indexed RGBA32 assets with TLUT disabled, so it does
   not inherit a stage or character palette.

No speculative production fix was applied. The verified next implementation
change would be to regenerate only the explosion source images using the
authoritative 80-tile mapping, preserve the existing animation, geometry,
spawn offsets, and runtime effect pool, then validate the resulting assets.
