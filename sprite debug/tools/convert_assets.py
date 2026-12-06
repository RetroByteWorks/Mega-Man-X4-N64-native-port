#!/usr/bin/env python3
"""Convert the immutable PS1 Normal X assets into raw N64 debug assets."""

from __future__ import annotations

import argparse
import struct
from pathlib import Path


SOURCE = Path("/mnt/c/Users/Ricardo/Desktop/n64_exported_sprites")
ATLAS_SPECS = {
    "atlas0": (SOURCE / "PL00_U.ARC_TEX00.bmp", 256, 880),
    "atlas1": (SOURCE / "PL00_U.ARC_TEX01.bmp", 256, 256),
}
CLUT_PATH = SOURCE / "pl00_u_clut.bin"


def read_bmp_indices(path: Path, expected_width: int, expected_height: int) -> bytes:
    data = path.read_bytes()
    if data[:2] != b"BM":
        raise ValueError(f"{path}: not a Windows BMP")
    pixel_offset = struct.unpack_from("<I", data, 10)[0]
    dib_size = struct.unpack_from("<I", data, 14)[0]
    if dib_size < 40:
        raise ValueError(f"{path}: unsupported DIB header size {dib_size}")
    width, signed_height = struct.unpack_from("<ii", data, 18)
    planes, bpp, compression = struct.unpack_from("<HHI", data, 26)
    if (width, abs(signed_height), planes, bpp, compression) != (
        expected_width, expected_height, 1, 4, 0
    ):
        raise ValueError(
            f"{path}: expected {expected_width}x{expected_height} 4bpp BI_RGB, "
            f"got {width}x{signed_height}, planes={planes}, bpp={bpp}, "
            f"compression={compression}"
        )

    row_bytes = (width + 1) // 2
    row_stride = (row_bytes + 3) & ~3
    if pixel_offset + row_stride * expected_height > len(data):
        raise ValueError(f"{path}: pixel data exceeds file bounds")

    # Normalize bottom-up BMP rows to top-down rows. BMP 4bpp pixels already
    # use the same high-nibble-first pairing expected by libdragon CI4.
    output = bytearray(row_bytes * expected_height)
    for y in range(expected_height):
        source_y = y if signed_height < 0 else expected_height - 1 - y
        source = data[pixel_offset + source_y * row_stride:]
        output[y * row_bytes:(y + 1) * row_bytes] = source[:row_bytes]
        if width & 1:
            output[y * row_bytes + row_bytes - 1] &= 0xF0
    return bytes(output)


def ps1_to_rgba5551(word: int, entry_index: int) -> int:
    # PS1 source layout: R[4:0], G[9:5], B[14:10], STP[15].
    r = word & 0x1F
    g = (word >> 5) & 0x1F
    b = (word >> 10) & 0x1F
    # Index zero is the explicit indexed-texture transparency convention.
    # STP is preserved in the sidecar rather than silently becoming alpha.
    alpha = 0 if entry_index == 0 else 1
    return (r << 11) | (g << 6) | (b << 1) | alpha


def convert_clut(output: Path) -> None:
    raw = CLUT_PATH.read_bytes()
    if len(raw) != 77 * 16 * 2:
        raise ValueError(f"unexpected CLUT size: {len(raw)}")
    words = struct.unpack(f"<{len(raw) // 2}H", raw)
    rgba5551 = bytearray()
    stp = bytearray()
    for entry_index, word in enumerate(words):
        rgba5551 += struct.pack("<H", ps1_to_rgba5551(word, entry_index % 16))
        stp.append(1 if word & 0x8000 else 0)
    (output / "clut_rgba5551.bin").write_bytes(rgba5551)
    (output / "clut_stp.bin").write_bytes(stp)
    (output / "clut_source_ps1.bin").write_bytes(raw)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--filesystem", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    args.filesystem.mkdir(parents=True, exist_ok=True)

    for name, (source, width, height) in ATLAS_SPECS.items():
        pixels = read_bmp_indices(source, width, height)
        out = args.output / f"{name}.ci4"
        out.write_bytes(pixels)
        (args.filesystem / f"{name}.ci4").write_bytes(pixels)

    convert_clut(args.output)
    for name in ("clut_rgba5551", "clut_stp", "clut_source_ps1"):
        (args.filesystem / f"{name}.bin").write_bytes(
            (args.output / f"{name}.bin").read_bytes()
        )

    (args.output / "manifest.txt").write_text(
        "atlas0=256x880 CI4\n"
        "atlas1=256x256 CI4\n"
        "clut_records=77\n"
        "clut_entries_per_record=16\n"
        "atlas_ids_present=0,1\n"
        "atlas_ids_unsupported=2,3\n"
        "palette_alpha_policy=index_zero_only;stp_sidecar_preserved\n",
        encoding="ascii",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
