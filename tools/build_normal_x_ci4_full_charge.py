#!/usr/bin/env python3
"""Build exact Normal X animation-0x5B CI4 frame resources.

The full-charge poses use the regular four-subtable X assembly.  Unlike the
isolated idle frame, they do not use the seven-piece table-0 base layer, and
their graphics payloads and descriptor counts vary by frame.
"""

from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path

from build_normal_x_ci4_frame0 import (
    archive_sections,
    decompress_gfx,
    ps1_to_rgba5551,
    words_to_ci4,
)


FRAME_IDS = (85, 86, 88, 89, 90, 91, 92)
SUBTABLES = (8, 5, 7, 6)
PALETTE_RECORD = 0x29  # Normal X full-charge flash palette; descriptors remain CLUT 0x7843.


def frame_gfx(gfx: bytes, frame_id: int) -> tuple[bytes, int, int]:
    gfx_table = struct.unpack_from("<I", gfx, 0)[0]
    packed = struct.unpack_from("<I", gfx, gfx_table + frame_id * 4)[0]
    tile_count = packed >> 20
    compressed_offset = packed & 0xFFFFF
    decoded_words = decompress_gfx(
        gfx[gfx_table + compressed_offset:], tile_count * 64
    )
    return words_to_ci4(decoded_words, tile_count), tile_count, compressed_offset


def frame_pieces(frames: bytes, frame_id: int) -> bytes:
    frame_tables = struct.unpack_from("<14I", frames, 0)
    records = bytearray()
    for subtable in SUBTABLES:
        table = frame_tables[subtable]
        count, relative_words = struct.unpack_from(
            "<HH", frames, table + frame_id * 4
        )
        piece_offset = table + relative_words * 4
        records.extend(frames[piece_offset:piece_offset + count * 4])
    return bytes(records)


def normal_palette(palette_bank: bytes) -> bytes:
    source_palette = palette_bank[PALETTE_RECORD * 32:(PALETTE_RECORD + 1) * 32]
    if len(source_palette) != 32:
        raise ValueError("Normal X palette record is incomplete")
    source_words = struct.unpack("<16H", source_palette)
    output = bytearray()
    for index, word in enumerate(source_words):
        output.extend(struct.pack(">H", ps1_to_rgba5551(word, index)))
    return bytes(output)


def build(archive_path: Path, output: Path, filesystem: Path) -> None:
    data = archive_path.read_bytes()
    sections = archive_sections(data)
    gfx_file, gfx_size = sections[2]
    frames_file, frames_size = sections[3]
    palette_file, palette_size = sections[9]
    gfx = data[gfx_file:gfx_file + gfx_size]
    frames = data[frames_file:frames_file + frames_size]
    palette_bank = data[palette_file:palette_file + palette_size]

    output.mkdir(parents=True, exist_ok=True)
    filesystem.mkdir(parents=True, exist_ok=True)
    palette = normal_palette(palette_bank)
    (output / "full_charge_palette_rgba5551.bin").write_bytes(palette)
    (filesystem / "full_charge_palette_rgba5551.bin").write_bytes(palette)

    manifest = {
        "archive": str(archive_path),
        "animation": "0x5B",
        "frame_ids": list(FRAME_IDS),
        "subtables": list(SUBTABLES),
        "palette_record": PALETTE_RECORD,
        "clut": "0x7843",
        "palette_format": "N64 RGBA5551 big-endian bytes",
        "frames": [],
    }

    for frame_id in FRAME_IDS:
        ci4, tile_count, compressed_offset = frame_gfx(gfx, frame_id)
        pieces = frame_pieces(frames, frame_id)
        if len(pieces) == 0 or len(pieces) % 4:
            raise ValueError(f"frame {frame_id}: invalid descriptor size {len(pieces)}")
        if tile_count < 17 or tile_count > 19:
            raise ValueError(f"frame {frame_id}: unexpected tile count {tile_count}")

        gfx_name = f"frame_{frame_id:03d}_gfx.ci4"
        pieces_name = f"frame_{frame_id:03d}_pieces.bin"
        (output / gfx_name).write_bytes(ci4)
        (output / pieces_name).write_bytes(pieces)
        (filesystem / gfx_name).write_bytes(ci4)
        (filesystem / pieces_name).write_bytes(pieces)
        manifest["frames"].append({
            "frame_id": frame_id,
            "tile_count": tile_count,
            "gfx_bytes": len(ci4),
            "piece_count": len(pieces) // 4,
            "piece_bytes": len(pieces),
            "gfx_compressed_offset": f"0x{compressed_offset:x}",
            "gfx_layout": [16, tile_count - 16],
            "gfx_file": gfx_name,
            "pieces_file": pieces_name,
        })

    manifest_text = json.dumps(manifest, indent=2) + "\n"
    (output / "full_charge_manifest.json").write_text(manifest_text, encoding="ascii")
    (filesystem / "full_charge_manifest.json").write_text(manifest_text, encoding="ascii")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--archive",
        type=Path,
        default=Path("output/full_game_extraction/general_resources/archives/originals/PL00_U.ARC"),
    )
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--filesystem", type=Path, required=True)
    args = parser.parse_args()
    build(args.archive, args.output, args.filesystem)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
