#!/usr/bin/env python3
"""Validate packaged core explosions against the authoritative 80-tile render."""

from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))

from build_core_visual_effect_assets import (  # noqa: E402
    CORE_BASE_CLUT_ID,
    CORE_BLAST_CLUT_ID,
    BLAST_FRAME_IDS,
    FRAME_IDS,
    TEXTURE_MAPPING_80,
    decode_weapon_atlas,
    frame_image,
    parse_palette_archive,
    record_payload,
    texture_mapping_for_active,
)
from extract_pl00_non_x_resources import descriptor_inventory, parse_archive  # noqa: E402
from regenerate_sprite_extensions import sprite_image, unpack_asset  # noqa: E402
from repack_libdragon_v3_assets import decode_lz4_block, read_varint  # noqa: E402


ROOT = Path(__file__).resolve().parents[1]
PL00 = ROOT / "output/full_game_extraction/general_resources/archives/originals/PL00_U.ARC"
PALETTE = ROOT / "output/full_game_extraction/general_resources/archives/originals/COL00_0X.ARC"
ASSET_ROOT = ROOT / "filesystem/effects/core_explosion"
VRAM_ROOT = ROOT / "references/duckstation_dumps/vram"
VRAM_REFERENCES = ("baseline_vram.bin", "fresh_vram.bin", "idle_vram.bin", "walking_vram.bin")
VRAM_WIDTH_WORDS = 1024
CORE_TEXTURE_X_WORDS = 0x140
CORE_TEXTURE_Y = 0xB0
CORE_TEXTURE_SECTOR_WORDS = 64
CORE_TEXTURE_SECTOR_ROWS = 5
CORE_PALETTE_X_WORDS = 0
CORE_PALETTE_Y = 480
CORE_PALETTE_ROW_WORDS = 256


def captured_palette(path: Path) -> tuple[int, ...]:
    """Read the independently captured 256x8-word palette upload."""
    data = path.read_bytes()
    words = struct.unpack("<%dH" % (len(data) // 2), data)
    palette: list[int] = []
    for row in range(8):
        start = ((CORE_PALETTE_Y + row) * VRAM_WIDTH_WORDS
                 + CORE_PALETTE_X_WORDS)
        palette.extend(words[start:start + CORE_PALETTE_ROW_WORDS])
    return tuple(palette)


def captured_weapon_upload(path: Path) -> bytes:
    """Reconstruct the archive upload's sector order from physical VRAM."""
    data = path.read_bytes()
    if len(data) != VRAM_WIDTH_WORDS * 512 * 2:
        raise AssertionError(f"unexpected VRAM dump size: {path}")
    upload = bytearray()
    for sector in range(55):
        # The PS1 upload is physically 11 sectors wide by 5 rows high, while
        # the active=0x21 decoder exposes it as the verified 80-tile atlas.
        column, row = divmod(sector, CORE_TEXTURE_SECTOR_ROWS)
        for y in range(16):
            start_word = ((CORE_TEXTURE_Y + row * 16 + y) * VRAM_WIDTH_WORDS
                          + CORE_TEXTURE_X_WORDS
                          + column * CORE_TEXTURE_SECTOR_WORDS)
            upload.extend(data[start_word * 2:(start_word + CORE_TEXTURE_SECTOR_WORDS) * 2])
    return bytes(upload)


def captured_frames(path: Path) -> dict[tuple[int, int], object]:
    palette = captured_palette(path)
    atlas = decode_weapon_atlas(captured_weapon_upload(path), active=0x21)
    rows = descriptor_rows()
    return {
        (variant, frame): frame_image(
            atlas, rows[(2, frame_id)], palette, TEXTURE_MAPPING_80,
            CORE_BASE_CLUT_ID)
        for variant, frame_ids in FRAME_IDS
        for frame, frame_id in enumerate(frame_ids)
    }


def captured_blast_frames(path: Path) -> dict[int, object]:
    palette = captured_palette(path)
    atlas = decode_weapon_atlas(captured_weapon_upload(path), active=0x21)
    rows = descriptor_rows()
    return {
        frame: frame_image(
            atlas, rows[(2, frame_id)], palette, TEXTURE_MAPPING_80,
            CORE_BLAST_CLUT_ID)
        for frame, frame_id in enumerate(BLAST_FRAME_IDS)
    }


def descriptor_rows() -> dict[tuple[int, int], dict[str, object]]:
    data, records = parse_archive(PL00)
    descriptors = record_payload(data, records, 0, 3)
    return {(int(row["subtable"]), int(row["frame_id"])): row
            for row in descriptor_inventory(descriptors, 0)}


def authoritative_frames() -> dict[tuple[int, int], object]:
    data, records = parse_archive(PL00)
    descriptors = record_payload(data, records, 0, 3)
    upload = record_payload(data, records, 1, 6)
    rows = descriptor_rows()
    pal_data, pal_records = parse_palette_archive(PALETTE)
    pal_payload = record_payload(pal_data, pal_records, 0, 5)
    palette = struct.unpack("<%dH" % (len(pal_payload) // 2), pal_payload)
    mapping = texture_mapping_for_active(0x21)
    assert mapping is TEXTURE_MAPPING_80
    atlas = decode_weapon_atlas(upload, active=0x21)
    expected = {}
    for variant, frame_ids in FRAME_IDS:
        for frame, frame_id in enumerate(frame_ids):
            row = rows[(2, frame_id)]
            expected[(variant, frame)] = frame_image(
                atlas, row, palette, mapping, CORE_BASE_CLUT_ID)
    return expected


def authoritative_blast_frames() -> dict[int, object]:
    data, records = parse_archive(PL00)
    descriptors = record_payload(data, records, 0, 3)
    upload = record_payload(data, records, 1, 6)
    rows = descriptor_rows()
    pal_data, pal_records = parse_palette_archive(PALETTE)
    pal_payload = record_payload(pal_data, pal_records, 0, 5)
    palette = struct.unpack("<%dH" % (len(pal_payload) // 2), pal_payload)
    atlas = decode_weapon_atlas(upload, active=0x21)
    return {
        frame: frame_image(
            atlas, rows[(2, frame_id)], palette, TEXTURE_MAPPING_80,
            CORE_BLAST_CLUT_ID)
        for frame, frame_id in enumerate(BLAST_FRAME_IDS)
    }


def main() -> None:
    expected = authoritative_frames()
    expected_blast = authoritative_blast_frames()
    captured = {name: captured_frames(VRAM_ROOT / name)
                for name in VRAM_REFERENCES}
    captured_blast = {name: captured_blast_frames(VRAM_ROOT / name)
                      for name in VRAM_REFERENCES}
    for name, frames in captured.items():
        for key, image in expected.items():
            if image.tobytes() != frames[key].tobytes():
                raise AssertionError(
                    f"archive reconstruction differs from captured PS1 VRAM: {name} {key}")
    for name, frames in captured_blast.items():
        for frame, image in expected_blast.items():
            if image.tobytes() != frames[frame].tobytes():
                raise AssertionError(
                    f"archive blast reconstruction differs from captured PS1 VRAM: "
                    f"{name} frame {frame:02d}")
    asset_tools = {
        "read_varint": read_varint,
        "decode_lz4_block": decode_lz4_block,
    }
    checked = 0
    for (variant, frame), image in expected.items():
        path = ASSET_ROOT / f"variant_{variant}" / f"frame_{frame:02d}.sprite"
        if not path.is_file():
            raise AssertionError(f"missing packaged explosion asset: {path}")
        decoded = unpack_asset(path, asset_tools)
        actual, fmt, _ = sprite_image(decoded)
        if fmt != 3 or actual.size != (64, 64):
            raise AssertionError(f"unexpected explosion format/dimensions: {path}")
        for name, frames in captured.items():
            if actual.tobytes() != frames[(variant, frame)].tobytes():
                raise AssertionError(
                    f"pixel mismatch against captured PS1 VRAM {name}: {path}")
        checked += 1
    blast_checked = 0
    for frame, image in expected_blast.items():
        path = ASSET_ROOT / "blast" / f"frame_{frame:02d}.sprite"
        if not path.is_file():
            raise AssertionError(f"missing packaged blast asset: {path}")
        decoded = unpack_asset(path, asset_tools)
        actual, fmt, _ = sprite_image(decoded)
        if fmt != 3 or actual.size != (64, 64):
            raise AssertionError(f"unexpected blast format/dimensions: {path}")
        for name, frames in captured_blast.items():
            if actual.tobytes() != frames[frame].tobytes():
                raise AssertionError(
                    f"pixel mismatch against captured PS1 VRAM {name}: {path}")
        blast_checked += 1
    manifest = (ASSET_ROOT / "manifest.txt").read_text(encoding="ascii")
    assert "active_flags=0x21" in manifest
    assert "atlas_width_tiles=80" in manifest
    assert "clut=COL00_0X effective 0x7806 physical_xy=(96,480) archive_word_offset=96" in manifest
    assert "blast_clut=COL00_0X effective 0x7804 physical_xy=(64,480) archive_word_offset=64" in manifest
    assert "reference_gate=pixel_exact_before_packaging" in manifest
    print(f"core explosion asset validation: PASS ({blast_checked} blast + {checked} smoke RGBA32 frames, "
          "80-tile mapping, CLUT 0x7806 -> VRAM (96,480) / archive word 96; "
          "4 captured dumps pixel-identical)")


if __name__ == "__main__":
    main()
