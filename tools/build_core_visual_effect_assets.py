#!/usr/bin/env python3
"""Extract original PS1 sprite resources with active-flag texture mapping.

The PS1 generic sprite primitive selects its texture-page mapping from the
object active flags.  Bit 0x20 selects an 80-tile-wide logical atlas and bit
0x40 selects a 176-tile-wide logical atlas.  The ST00_00 core explosion is
spawned with active=0x21, so this builder intentionally selects the 80-tile
path.  Other extraction callers can request the 176-tile path explicitly.

PS1 indexed transparency is based on the sampled CLUT word being 0x0000, not
on the texture index being zero.  No replacement art is created.
"""

from __future__ import annotations

import argparse
import shutil
import struct
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

from extract_pl00_non_x_resources import descriptor_inventory, parse_archive
from ps1_clut import archive_palette_word_offset, decode_clut_address


SECTOR = 0x800
FRAME_IDS = ((0, tuple(range(0x12, 0x19))), (1, tuple(range(0x19, 0x21))))
BLAST_FRAME_IDS = tuple(range(0x00, 0x12))
CORE_ACTIVE_FLAGS = 0x21
CORE_BASE_CLUT_ID = 0x7805
CORE_BLAST_CLUT_ID = 0x7804
CORE_TEXTURE_VRAM_X_WORDS = 0x140
CORE_TEXTURE_VRAM_Y = 0xB0
CORE_PALETTE_VRAM_Y = 480
CORE_PALETTE_ROW_WORDS = 256
VRAM_WIDTH_WORDS = 1024


@dataclass(frozen=True)
class TextureMapping:
    """Logical atlas selected by the original func_80024334 path."""

    active_bit: int
    tile_width: int
    texture_base: int

    def map_texture_index(self, index: int) -> int:
        return ((index // self.tile_width) << 8) + (index % self.tile_width) + self.texture_base


TEXTURE_MAPPING_80 = TextureMapping(0x20, 80, 0x5B0)
TEXTURE_MAPPING_176 = TextureMapping(0x40, 176, 0x600)


def texture_mapping_for_active(active: int) -> TextureMapping:
    """Return the mutually-exclusive mapping selected by PS1 active flags.

    The original routine tests both bits, but the resulting double remap is
    not a standalone upload layout.  Rejecting both bits prevents an asset
    extractor from silently associating a resource with the wrong atlas.
    """
    has_80 = bool(active & TEXTURE_MAPPING_80.active_bit)
    has_176 = bool(active & TEXTURE_MAPPING_176.active_bit)
    if has_80 and has_176:
        raise ValueError(f"ambiguous PS1 texture mapping flags: {active:#x}")
    if has_80:
        return TEXTURE_MAPPING_80
    if has_176:
        return TEXTURE_MAPPING_176
    raise ValueError(f"unsupported PS1 texture mapping flags: {active:#x}")


def record_payload(data: bytes, records: list[dict[str, int | str]],
                   handler: int, argument: int) -> bytes:
    for record in records:
        if record["handler"] == handler and record["arg"] == argument:
            start = int(record["payload_offset"])
            end = int(record["payload_end"])
            return data[start:end]
    raise ValueError(f"missing handler {handler} argument {argument}")


def parse_palette_archive(path: Path) -> tuple[bytes, list[dict[str, int | str]]]:
    """Read the one-transfer COL archive used as the active SP_PALETTE."""
    data = path.read_bytes()
    count, declared = struct.unpack_from("<II", data)
    if declared != len(data) or count < 1 or count > 16:
        raise ValueError("unexpected palette archive header")
    records: list[dict[str, int | str]] = []
    cursor = SECTOR
    for record in range(count):
        ident, length = struct.unpack_from("<II", data, 8 + record * 8)
        padded = (length + SECTOR - 1) & ~(SECTOR - 1)
        records.append({
            "record": record, "ident": ident, "handler": ident >> 16,
            "arg": ident & 0xFF, "op": (ident >> 8) & 0xFF,
            "payload_offset": cursor, "payload_end": cursor + length,
        })
        cursor += padded
    if cursor != len(data):
        raise ValueError("palette archive payload does not end at archive size")
    return data, records


def decode_weapon_atlas(raw: bytes, active: int = CORE_ACTIVE_FLAGS) -> Image.Image:
    if len(raw) % SECTOR != 0:
        raise ValueError("weapon upload is not sector aligned")
    mapping = texture_mapping_for_active(active)
    if len(raw) // SECTOR != 55:
        raise ValueError("unexpected weapon upload sector count")
    if mapping is TEXTURE_MAPPING_80:
        atlas = Image.new("L", (80 * 16, 11 * 16), 0)
        placement = lambda sector: (sector % 5, sector // 5)
    else:
        atlas = Image.new("L", (176 * 16, 5 * 16), 0)
        placement = lambda sector: (sector // 5, sector % 5)
    for sector in range(len(raw) // SECTOR):
        block = raw[sector * SECTOR:(sector + 1) * SECTOR]
        words = struct.unpack("<1024H", block)
        column, row = placement(sector)
        for y in range(16):
            for word_x in range(64):
                word = words[y * 64 + word_x]
                for nibble in range(4):
                    atlas.putpixel(
                        (column * 256 + word_x * 4 + nibble, row * 16 + y),
                        (word >> (nibble * 4)) & 0xF,
                    )
    return atlas


def bgr555(word: int) -> tuple[int, int, int]:
    return tuple(((word >> shift) & 0x1F) * 255 // 31
                 for shift in (0, 5, 10))


def captured_weapon_upload(path: Path) -> bytes:
    """Reconstruct the PL00 upload's archive sector order from PS1 VRAM."""
    data = path.read_bytes()
    if len(data) != VRAM_WIDTH_WORDS * 512 * 2:
        raise ValueError(f"unexpected VRAM dump size: {path}")
    upload = bytearray()
    for sector in range(55):
        column, row = divmod(sector, 5)
        for y in range(16):
            start_word = ((CORE_TEXTURE_VRAM_Y + row * 16 + y) * VRAM_WIDTH_WORDS
                          + CORE_TEXTURE_VRAM_X_WORDS + column * 64)
            upload.extend(data[start_word * 2:(start_word + 64) * 2])
    return bytes(upload)


def captured_palette(path: Path) -> tuple[int, ...]:
    """Read the independently captured 256x8-word palette upload."""
    data = path.read_bytes()
    words = struct.unpack("<%dH" % (len(data) // 2), data)
    palette: list[int] = []
    for row in range(8):
        start = ((CORE_PALETTE_VRAM_Y + row) * VRAM_WIDTH_WORDS)
        palette.extend(words[start:start + CORE_PALETTE_ROW_WORDS])
    return tuple(palette)


def frame_image(atlas: Image.Image, row: dict[str, object],
                palette: tuple[int, ...], mapping: TextureMapping,
                base_clut_id: int = CORE_BASE_CLUT_ID) -> Image.Image:
    image = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    for piece in row["pieces"]:  # type: ignore[index]
        tile_index = int(piece["tile"])
        tile_column = tile_index % mapping.tile_width
        tile_row = tile_index // mapping.tile_width
        tile = atlas.crop((
            tile_column * 16,
            tile_row * 16,
            (tile_column + 1) * 16,
            (tile_row + 1) * 16,
        ))
        flags = int(piece["flags"])
        if flags & 0x80:
            tile = tile.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        if flags & 0x40:
            tile = tile.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        pixels = tile.load()
        colored = Image.new("RGBA", tile.size, (0, 0, 0, 0))
        output = colored.load()
        clut_delta = (flags & 0x0C) >> 2
        clut_id = base_clut_id + clut_delta
        clut_address = decode_clut_address(clut_id)
        palette_start = archive_palette_word_offset(clut_id)
        clut = palette[palette_start:palette_start + 16]
        if len(clut) != 16:
            raise ValueError(
                f"incomplete effect CLUT {clut_id:#06x} at archive word "
                f"{palette_start} (physical {clut_address.x_words},{clut_address.y})")
        for y in range(16):
            for x in range(16):
                index = pixels[x, y]
                clut_word = clut[index]
                # The PS1 GPU's opaque indexed-texture path discards a
                # sampled CLUT word only when that word is 0x0000.  With the
                # corrected physical CLUT, entry zero is the transparent
                # word and every nonzero entry is opaque.  The explosion
                # object is active as 0x21, so STP is not used for
                # semi-transparency.
                if clut_word == 0:
                    continue
                output[x, y] = (*bgr555(clut_word), 255)
        image.alpha_composite(colored,
                              (32 + int(piece["dx"]), 32 + int(piece["dy"])))
    return image


def build(args: argparse.Namespace) -> None:
    archive_data, records = parse_archive(args.pl00_archive)
    frames = record_payload(archive_data, records, 0, 3)
    weapon_upload = record_payload(archive_data, records, 1, 6)
    descriptors = descriptor_inventory(frames, 0)
    rows = {(int(row["subtable"]), int(row["frame_id"])): row
            for row in descriptors}

    palette_data, palette_records = parse_palette_archive(args.palette_archive)
    palette = struct.unpack(
        "<%dH" % (len(record_payload(palette_data, palette_records, 0, 5)) // 2),
        record_payload(palette_data, palette_records, 0, 5),
    )
    mapping = texture_mapping_for_active(args.active)
    atlas = decode_weapon_atlas(weapon_upload, args.active)
    if mapping is not TEXTURE_MAPPING_80:
        raise ValueError("core explosion extraction must use active flags with bit 0x20")
    for row in rows.values():
        if int(row["subtable"]) == 2 and 0x12 <= int(row["frame_id"]) <= 0x20:
            deltas = {(int(piece["flags"]) & 0x0C) >> 2
                      for piece in row["pieces"]}  # type: ignore[index]
            if {CORE_BASE_CLUT_ID + delta for delta in deltas} != {0x7806}:
                raise ValueError("core explosion descriptor does not resolve to CLUT 0x7806")
            if {archive_palette_word_offset(CORE_BASE_CLUT_ID + delta)
                    for delta in deltas} != {96}:
                raise ValueError("core explosion CLUT does not resolve to archive word 96")
    for frame_id in BLAST_FRAME_IDS:
        row = rows[(2, frame_id)]
        if not 1 <= int(row["piece_count"]) <= 16:
            raise ValueError(f"unexpected blast descriptor piece count at 0x{frame_id:02X}")
        deltas = {(int(piece["flags"]) & 0x0C) >> 2
                  for piece in row["pieces"]}  # type: ignore[index]
        if {CORE_BLAST_CLUT_ID + delta for delta in deltas} != {CORE_BLAST_CLUT_ID}:
            raise ValueError(f"blast descriptor does not resolve to CLUT 0x7804 at 0x{frame_id:02X}")
        if {archive_palette_word_offset(CORE_BLAST_CLUT_ID + delta)
                for delta in deltas} != {64}:
            raise ValueError(f"blast CLUT does not resolve to archive word 64 at 0x{frame_id:02X}")

    # This is deliberately before output creation and mksprite packaging:
    # archive reconstruction must agree pixel-for-pixel with the independent
    # DuckStation VRAM capture before any primary sprite can be emitted.
    reference_atlas = decode_weapon_atlas(
        captured_weapon_upload(args.vram_reference), args.active)
    reference_palette = captured_palette(args.vram_reference)
    for frame, frame_id in enumerate(BLAST_FRAME_IDS):
        row = rows[(2, frame_id)]
        archive_image = frame_image(atlas, row, palette, mapping,
                                    CORE_BLAST_CLUT_ID)
        reference_image = frame_image(
            reference_atlas, row, reference_palette, mapping,
            CORE_BLAST_CLUT_ID)
        if archive_image.tobytes() != reference_image.tobytes():
            raise ValueError(
                f"archive and captured VRAM differ before packaging: "
                f"blast frame {frame} PS1 frame 0x{frame_id:02X}")
    for variant, frame_ids in FRAME_IDS:
        for frame, frame_id in enumerate(frame_ids):
            row = rows[(2, frame_id)]
            archive_image = frame_image(atlas, row, palette, mapping)
            reference_image = frame_image(
                reference_atlas, row, reference_palette, mapping)
            if archive_image.tobytes() != reference_image.tobytes():
                raise ValueError(
                    f"archive and captured VRAM differ before packaging: "
                    f"variant {variant} frame {frame} PS1 frame 0x{frame_id:02X}")
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="core-effects-") as temporary:
        temporary_path = Path(temporary)
        manifest_lines = [
            "source=PL00_U handler1 argument6 operation2",
            "frames=SP_SPRITE_FRAMES subtable2",
            "active_flags=0x21",
            "texture_mapping=active bit 0x20; 80 tiles; base 0x5B0",
            "clut=COL00_0X effective 0x7806 physical_xy=(96,480) archive_word_offset=96",
            "transparency=sampled CLUT word 0x0000 (PS1 active 0x21 opaque path)",
            "atlas_width_tiles=80",
            f"reference_vram={args.vram_reference}",
            "reference_gate=pixel_exact_before_packaging",
            "blast=visual_04_blast independent VisualObj id4",
            "blast_frames=SP_SPRITE_FRAMES subtable2 0x00-0x11",
            "blast_clut=COL00_0X effective 0x7804 physical_xy=(64,480) archive_word_offset=64",
        ]
        blast_dir = args.output / "blast"
        blast_dir.mkdir(exist_ok=True)
        for frame, frame_id in enumerate(BLAST_FRAME_IDS):
            row = rows[(2, frame_id)]
            png = temporary_path / f"blast_{frame:02d}.png"
            frame_image(atlas, row, palette, mapping, CORE_BLAST_CLUT_ID).save(png)
            subprocess.run([
                str(args.mksprite), "-f", "RGBA32", "-o", str(temporary_path),
                str(png),
            ], check=True)
            generated = temporary_path / png.name.replace(".png", ".sprite")
            if not generated.is_file():
                raise RuntimeError(f"mksprite did not create {generated}")
            shutil.copy2(generated, blast_dir / f"frame_{frame:02d}.sprite")
            manifest_lines.append(
                f"blast_frame={frame} ps1_frame=0x{frame_id:02X} "
                f"pieces={rows[(2, frame_id)]['piece_count']} clut=0x7804 "
                f"archive_word_offset=64"
            )
        for variant, frame_ids in FRAME_IDS:
            variant_dir = args.output / f"variant_{variant}"
            variant_dir.mkdir(exist_ok=True)
            for frame, frame_id in enumerate(frame_ids):
                row = rows[(2, frame_id)]
                png = temporary_path / f"frame_{variant}_{frame:02d}.png"
                frame_image(atlas, row, palette, mapping).save(png)
                subprocess.run([
                    str(args.mksprite), "-f", "RGBA32", "-o", str(temporary_path),
                    str(png),
                ], check=True)
                generated = temporary_path / png.name.replace(".png", ".sprite")
                if not generated.is_file():
                    raise RuntimeError(f"mksprite did not create {generated}")
                target = variant_dir / f"frame_{frame:02d}.sprite"
                shutil.copy2(generated, target)
                manifest_lines.append(
                    f"variant={variant} frame={frame} ps1_frame=0x{frame_id:02X}"
                )
        (args.output / "manifest.txt").write_text(
            "\n".join(manifest_lines) + "\n", encoding="ascii")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--pl00-archive", type=Path, required=True)
    parser.add_argument("--palette-archive", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--active", type=lambda value: int(value, 0), default=CORE_ACTIVE_FLAGS,
        help="original PS1 object active flags selecting the texture mapping (default: 0x21)",
    )
    parser.add_argument("--mksprite", type=Path,
                        default=Path("/opt/libdragon/bin/mksprite"))
    parser.add_argument(
        "--vram-reference", type=Path,
        default=Path("references/duckstation_dumps/vram/baseline_vram.bin"),
        help="independent 1024x512 PS1 VRAM capture used as the pre-packaging gate",
    )
    args = parser.parse_args()
    if not args.mksprite.is_file():
        raise SystemExit(f"missing mksprite: {args.mksprite}")
    build(args)


if __name__ == "__main__":
    main()
