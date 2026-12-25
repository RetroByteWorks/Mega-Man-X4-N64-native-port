#!/usr/bin/env python3
"""Regression tests for PS1 active-flag texture-page extraction."""

from __future__ import annotations

import struct

from build_core_visual_effect_assets import (
    SECTOR,
    TEXTURE_MAPPING_80,
    TEXTURE_MAPPING_176,
    decode_weapon_atlas,
    texture_mapping_for_active,
)


def synthetic_upload() -> bytes:
    """Make one visibly tagged nibble plane per physical upload sector."""
    blocks = []
    for sector in range(55):
        marker = sector & 0xF
        word = marker | marker << 4 | marker << 8 | marker << 12
        blocks.append(struct.pack("<1024H", *([word] * 1024)))
    return b"".join(blocks)


def expected_sector(tile_index: int, tile_width: int) -> int:
    tile_column = tile_index % tile_width
    tile_row = tile_index // tile_width
    sector_column = tile_column // 16
    if tile_width == 80:
        return tile_row * 5 + sector_column
    return sector_column * 5 + tile_row


def test_mapping_selection() -> None:
    assert texture_mapping_for_active(0x21) is TEXTURE_MAPPING_80
    assert texture_mapping_for_active(0x41) is TEXTURE_MAPPING_176
    assert TEXTURE_MAPPING_80.map_texture_index(391) == 0x9F7
    assert TEXTURE_MAPPING_176.map_texture_index(391) == 0x827
    for active in (0x00, 0x60):
        try:
            texture_mapping_for_active(active)
        except ValueError:
            pass
        else:
            raise AssertionError(f"ambiguous/unsupported flags accepted: {active:#x}")


def test_atlas_layouts() -> None:
    raw = synthetic_upload()
    assert len(raw) == 55 * SECTOR
    atlas80 = decode_weapon_atlas(raw, active=0x21)
    atlas176 = decode_weapon_atlas(raw, active=0x41)
    assert atlas80.size == (80 * 16, 11 * 16)
    assert atlas176.size == (176 * 16, 5 * 16)

    for tile_index in (0, 71, 176, 391, 429):
        for width, atlas in ((80, atlas80), (176, atlas176)):
            x = (tile_index % width) * 16
            y = (tile_index // width) * 16
            assert atlas.getpixel((x, y)) == expected_sector(tile_index, width) & 0xF

    # The core's first sampled tile is intentionally different between the
    # two mappings; this catches accidental reintroduction of the old 176 path.
    assert atlas80.getpixel((71 * 16, 4 * 16)) == 0x8
    assert atlas176.getpixel((39 * 16, 2 * 16)) == 0xC


def main() -> None:
    test_mapping_selection()
    test_atlas_layouts()
    print("PS1 texture mapping regression: PASS (0x20/80 and 0x40/176)")


if __name__ == "__main__":
    main()
