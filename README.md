# Mega Man X4 CI4 sprite debug ROM

This is an independent libdragon project. It reads only from
`/mnt/c/Users/Ricardo/Desktop/n64_exported_sprites` and does not use or modify
the existing `mmx4-n64` or `mmx4-git` projects.

The first test proves that the two available Normal X indexed atlases render
through an external PS1 palette bank:

- `atlas0.ci4`: TEX00, 256x880
- `atlas1.ci4`: TEX01, 256x256
- `clut_rgba5551.bin`: 77 converted 16-color palette records
- `clut_stp.bin`: one STP flag byte for every source palette entry

The viewer uploads one 16-entry palette record to TLUT slot zero and uploads
only 64x32 CI4 tiles to TMEM. A and B switch atlases, L/R select palette
records, and the D-pad scrolls vertically. Palette record selection is
explicit and is not a claim about the unresolved frame-descriptor CLUT mapping.

Press START to toggle the Normal X base frame. The active test uses frame-table
entry 0, frame index 0, seven four-byte PS1 piece records, and palette-bank
record 0 for runtime CLUT `0x7800`.

The frame graphics asset is the original frame-local decompressed upload: a
256x16 CI4 block followed by a 16x16 CI4 residual block. Each 16x16 piece is
copied into a small temporary CI4 tile and uploaded to TMEM individually, so
the full TEX00/TEX01 atlases are never uploaded at once.

The ten-piece `[8, 5, 7, 6]` overlay pass and palette-bank record 1 remain
available as generated assets and renderer code, but are disabled for the
active base-frame test.

The atlas viewer remains available through the START toggle. Atlas IDs 2 and
3 and general animation metadata remain intentionally unimplemented.
