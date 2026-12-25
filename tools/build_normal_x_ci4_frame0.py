#!/usr/bin/env python3
"""Build the exact Normal X animation-5/frame-0 runtime assets.

The source ARC is immutable input. The generated frame graphics are kept in
the PS1 upload layout: a 256x16 CI4 block followed by a 16x16 CI4 residual
block. The ten piece records remain the original four-byte records, reordered
in the game's draw order [8, 5, 7, 6].
"""

from __future__ import annotations

import argparse
import struct
from pathlib import Path


DEFAULT_ARCHIVE = Path(
    "output/full_game_extraction/general_resources/archives/originals/PL00_U.ARC"
)
FRAME_INDEX = 0
SUBTABLES = (8, 5, 7, 6)
BASE_TABLE = 0
BASE_PALETTE_RECORD = 0
OVERLAY_PALETTE_RECORD = 1


def archive_sections(data: bytes) -> dict[int, tuple[int, int]]:
    record_count, archive_size = struct.unpack_from("<II", data, 0)
    if archive_size != len(data):
        raise ValueError(f"archive declares {archive_size:#x}, got {len(data):#x}")

    cursor = 0x800
    sections: dict[int, tuple[int, int]] = {}
    for record_index in range(record_count):
        command, size = struct.unpack_from("<II", data, 8 + record_index * 8)
        arg = command & 0xFF
        handler = command >> 16
        if handler == 0 and arg in (2, 3, 9):
            sections[arg] = (cursor, size)
        cursor = (cursor + size + 0x7FF) & ~0x7FF

    if set(sections) != {2, 3, 9}:
        raise ValueError(f"missing expected sections: {sections}")
    return sections


def decompress_gfx(source: bytes, output_words: int) -> list[int]:
    """Bounded port of the game's decompress_gfx routine."""
    words: list[int] = []
    cursor = 0
    while len(words) < output_words:
        control = struct.unpack_from("<H", source, cursor)[0]
        cursor += 2
        mask = 0x8000
        for _ in range(16):
            if len(words) >= output_words:
                break
            if not control & mask:
                words.append(struct.unpack_from("<H", source, cursor)[0])
                cursor += 2
                mask >>= 1
                continue

            argument = struct.unpack_from("<H", source, cursor)[0]
            cursor += 2
            count = (argument & 0xF800) >> 11
            distance = argument & 0x7FF
            if count == 0:
                count = struct.unpack_from("<H", source, cursor)[0]
                cursor += 2
            if count == 0 and distance == 0:
                raise ValueError("compressed stream terminated early")
            if distance == 0:
                words.extend([0] * count)
            else:
                for _ in range(count):
                    words.append(words[-distance])
            mask >>= 1

    return words


def words_to_ci4(words: list[int], strip_size: int) -> bytes:
    """Convert PS1 low-nibble-first words to CI4 high-nibble-first bytes."""
    expected = strip_size * 64
    if len(words) != expected:
        raise ValueError(f"decoded {len(words)} words, expected {expected}")

    output = bytearray()
    for word in words:
        p0 = word & 0xF
        p1 = (word >> 4) & 0xF
        p2 = (word >> 8) & 0xF
        p3 = (word >> 12) & 0xF
        output.append((p0 << 4) | p1)
        output.append((p2 << 4) | p3)
    return bytes(output)


def ps1_to_rgba5551(word: int, entry_index: int) -> int:
    red = word & 0x1F
    green = (word >> 5) & 0x1F
    blue = (word >> 10) & 0x1F
    alpha = 0 if entry_index == 0 or word == 0 else 1
    return (red << 11) | (green << 6) | (blue << 1) | alpha


def build(archive_path: Path, output: Path, filesystem: Path) -> None:
    data = archive_path.read_bytes()
    sections = archive_sections(data)
    gfx_file, gfx_size = sections[2]
    frames_file, frames_size = sections[3]
    palette_file, palette_size = sections[9]
    gfx = data[gfx_file:gfx_file + gfx_size]
    frames = data[frames_file:frames_file + frames_size]
    palette_bank = data[palette_file:palette_file + palette_size]

    gfx_table = struct.unpack_from("<I", gfx, 0)[0]
    packed = struct.unpack_from("<I", gfx, gfx_table + FRAME_INDEX * 4)[0]
    strip_size = packed >> 20
    compressed_offset = packed & 0xFFFFF
    decoded_words = decompress_gfx(
        gfx[gfx_table + compressed_offset:], strip_size * 64
    )
    if strip_size != 0x11:
        raise ValueError(f"unexpected frame-0 strip size: {strip_size:#x}")
    decoded_ci4 = words_to_ci4(decoded_words, strip_size)
    if len(decoded_ci4) != 2176:
        raise ValueError(f"unexpected decoded CI4 size: {len(decoded_ci4)}")

    frame_pieces = bytearray()
    piece_counts: list[int] = []
    frame_tables = struct.unpack_from("<14I", frames, 0)
    for subtable in SUBTABLES:
        table = frame_tables[subtable]
        count, relative_words = struct.unpack_from(
            "<HH", frames, table + FRAME_INDEX * 4
        )
        piece_counts.append(count)
        piece_offset = table + relative_words * 4
        frame_pieces.extend(frames[piece_offset:piece_offset + count * 4])

    if piece_counts != [5, 1, 2, 2] or len(frame_pieces) != 40:
        raise ValueError(f"unexpected frame pieces: {piece_counts}")

    base_table = frame_tables[BASE_TABLE]
    base_count, base_relative_words = struct.unpack_from(
        "<HH", frames, base_table + FRAME_INDEX * 4
    )
    base_piece_offset = base_table + base_relative_words * 4
    base_pieces = frames[base_piece_offset:base_piece_offset + base_count * 4]
    if base_count != 7 or len(base_pieces) != 28:
        raise ValueError(f"unexpected base frame pieces: {base_count}")

    def convert_palette(record: int) -> tuple[bytes, bytes]:
        source_palette = palette_bank[record * 32:(record + 1) * 32]
        if len(source_palette) != 32:
            raise ValueError(f"palette record {record} is incomplete")
        source_words = struct.unpack("<16H", source_palette)
        rgba5551 = bytearray()
        stp = bytearray()
        for index, word in enumerate(source_words):
            rgba5551.extend(struct.pack(">H", ps1_to_rgba5551(word, index)))
            stp.append(1 if word & 0x8000 else 0)
        return bytes(rgba5551), bytes(stp)

    base_palette, base_stp = convert_palette(BASE_PALETTE_RECORD)
    overlay_palette, overlay_stp = convert_palette(OVERLAY_PALETTE_RECORD)

    output.mkdir(parents=True, exist_ok=True)
    filesystem.mkdir(parents=True, exist_ok=True)
    assets = {
        "frame0_gfx.ci4": decoded_ci4,
        "frame0_base_pieces.bin": bytes(base_pieces),
        "frame0_base_palette_rgba5551.bin": base_palette,
        "frame0_base_palette_stp.bin": base_stp,
        "frame0_pieces.bin": bytes(frame_pieces),
        "frame0_palette_rgba5551.bin": overlay_palette,
        "frame0_palette_stp.bin": overlay_stp,
    }
    for name, payload in assets.items():
        (output / name).write_bytes(payload)
        (filesystem / name).write_bytes(payload)

    manifest = (
        f"archive={archive_path}\n"
        f"frame_index={FRAME_INDEX}\n"
        f"animation=5\n"
        f"subtables={','.join(map(str, SUBTABLES))}\n"
        f"piece_counts={','.join(map(str, piece_counts))}\n"
        f"base_table={BASE_TABLE}\n"
        f"base_piece_count={base_count}\n"
        f"gfx_file_offset={gfx_file + gfx_table + compressed_offset:#x}\n"
        f"strip_size={strip_size:#x}\n"
        f"decoded_ci4_bytes={len(decoded_ci4)}\n"
        f"base_palette_record={BASE_PALETTE_RECORD}\n"
        f"overlay_palette_record={OVERLAY_PALETTE_RECORD}\n"
        "palette_source_format=PS1 little-endian BGR555+STP\n"
        "palette_output_format=N64 RGBA5551 big-endian bytes\n"
        "gfx_layout=256x16 CI4 block followed by 16x16 CI4 residual block\n"
    )
    (output / "frame0_manifest.txt").write_text(manifest, encoding="ascii")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--archive", type=Path, default=DEFAULT_ARCHIVE)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--filesystem", type=Path, required=True)
    args = parser.parse_args()
    build(args.archive, args.output, args.filesystem)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
