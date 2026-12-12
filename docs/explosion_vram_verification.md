# Primary Explosion DuckStation VRAM Verification

Date: 2026-12-11

This is an independent verification using the supplied DuckStation VRAM dump,
not a previously generated contact sheet. The requested directory was absent;
the matching dump was present at:

`/mnt/c/Users/Ricardo/Desktop/vram_explosion.bin`

No production code, production assets, ROM, or emulator state was modified.

## Result

The 80-tile texture mapping is correct. The captured indexed texture data
matches the `PL00_U.ARC` handler-1 argument-6 upload exactly.

The current production explosion colors are incorrect because the CLUT address
was converted to a palette-word offset incorrectly. PS1 CLUT IDs advance in
16-word VRAM blocks:

```text
CLUT 0x7805 -> VRAM x = 0x05 * 16 = 80 words
CLUT 0x7806 -> VRAM x = 0x06 * 16 = 96 words
```

The production extractor uses palette offsets `5 + delta`, which samples words
6 through 21 for the effective `0x7806` CLUT. The actual CLUT is words 96
through 111. This is a unit/addressing error, not a texture-mapping error and
not a runtime N64 palette override.

## Dump format

| Property | Verified value |
| --- | --- |
| File | `vram_explosion.bin` |
| Size | 1,048,576 bytes |
| Dimensions | 1,024 VRAM words × 512 rows |
| Word encoding | little-endian 16-bit PS1 words |
| Texture encoding | 4bpp indexed; low nibble first within each word |
| Color encoding | PS1 BGR555; bit 15 is STP |
| SHA-256 | `0bac37891d0900dd3fc9ac394c803b12eae7fb70713074a89c2b489133f6c499` |

## Texture verification

The original handler-1 argument-6 operation-2 upload is 55 sectors. The
original upload origin table places it at `(x=0x140, y=0x0B0)`. Operation 2
lays out five vertical 0x800-byte sectors per x position, producing this
physical rectangle:

```text
x       = 0x140 words (320)
y       = 0x0B0 rows  (176)
width   = 0x2C0 words (704)
height  = 0x50 rows   (80)
sectors = 55
```

The captured rectangle was reconstructed into archive-sector order and
compared with `PL00_U.ARC` record handler 1, argument 6, operation 2:

```text
matching words: 56,320 / 56,320
capture upload SHA-256: f292d07777d4fc0250c2b58b13e3ed8335423ad5176d1010989b069ca34a4a95
archive upload SHA-256:  f292d07777d4fc0250c2b58b13e3ed8335423ad5176d1010989b069ca34a4a95
```

The captured data therefore reproduces the same 80-tile logical atlas used by
the extraction. All indexed texels referenced by primary frames `0x12` through
`0x18` match exactly.

## CLUT `0x7806`

The PS1 CLUT field `0x7806` resolves to VRAM coordinates `(x=96, y=480)`. The
16 captured words there are:

```text
0000 FFFF F79C EB39 DAD6 D294 C631 B5CE
A56B 9D08 D318 C294 B631 ADCE A16B 9929
```

These words match `COL00_0X.ARC` exactly at palette word offset 96:

```text
capture:       0000 FFFF F79C EB39 DAD6 D294 C631 B5CE A56B 9D08 D318 C294 B631 ADCE A16B 9929
COL word 96:   0000 FFFF F79C EB39 DAD6 D294 C631 B5CE A56B 9D08 D318 C294 B631 ADCE A16B 9929
```

The current production palette selection instead uses offset 6:

```text
production:    B623 B124 EB17 D672 BD8A 9CC5 EE07 E5A6 D504 BCC4 0000 90BC 8CAC ADFA C6BB D306
```

All 16 entries differ. In the captured effective CLUT, index 0 is the
transparent `0x0000` entry and indices 1–15 are opaque grayscale colors. The
explosion active flags are `0x21`, so STP does not enable a semitransparent
draw path for this object.

## Primary frame reconstruction

Only the primary animation was reconstructed: variant 0, PS1 frames
`0x12..0x18`. Each frame was composed from the captured indexed texture and
captured CLUT `0x7806`, then compared with the current
`filesystem/effects/core_explosion/variant_0/frame_XX.sprite` files.

The captured render matches the archive render using the physically addressed
CLUT for all 7 frames. Every current N64 sprite differs.

The first verified discrepancy is primary frame `0x12`, canvas pixel `(24,24)`:

```text
captured PS1: transparent  (RGBA 0,0,0,0)
current N64:  0xB623       (RGBA 24,139,106,255)
```

The current sprite also treats the captured transparent entry incorrectly. For
frame `0x12`, the captured reconstruction has 34 nontransparent pixels while
the current N64 sprite has 253.

Comparison artifact:

[Captured VRAM / archive CLUT / current N64 primary explosion frames](/tmp/explosion-vram-verification/primary_explosion_captured_vram_vs_n64.png)

[Machine-readable verification report](/tmp/explosion-vram-verification/report.json)

## Underlying cause

The indexed texels are not the problem. The 80-tile extraction is independently
confirmed by the original PS1 VRAM capture.

The error is the interpretation of the encoded PS1 CLUT coordinate as a raw
palette-word index. `0x7806` means x=96 words in VRAM, not word offset 6 in the
4096-byte palette transfer. The descriptor delta from base `0x7805` advances by
one complete 16-color CLUT, or 16 palette words.

The same addressing mistake also affects the earlier palette investigation
renderer: it applies the descriptor delta to a raw word offset rather than to
the encoded CLUT's 16-word block coordinate.

## Sufficiency and remaining information

For primary explosion pixel and color verification, the single dump is
sufficient: it contains the complete texture upload, the complete effective
CLUT, and enough VRAM context to reconstruct all seven primary frames.

What it does not independently record is the exact animation frame displayed
at the instant of capture. That timing metadata is unnecessary for validating
the static texture/CLUT source because all primary frames use the same texture
upload and effective CLUT. A frame-numbered GPU draw capture would only be
needed to prove the temporal display state, not the pixel colors.
