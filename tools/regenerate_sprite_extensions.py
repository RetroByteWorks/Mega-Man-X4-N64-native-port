#!/usr/bin/env python3
"""Regenerate runtime sprites with the installed libdragon mksprite."""

from __future__ import annotations

import os
import runpy
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


RUNTIME_EXTENSION_VERSION = 6
FORMAT_NAMES = {2: "RGBA16", 3: "RGBA32", 8: "CI4", 9: "CI8"}


def unpack_asset(path: Path, asset_tools: dict) -> bytes:
    data = path.read_bytes()
    if data[:4] != b"DCA5":
        raise ValueError(f"expected DCA5 asset: {path}")
    compressed_size, offset = asset_tools["read_varint"](data, 5)
    original_size, offset = asset_tools["read_varint"](data, offset)
    _, offset = asset_tools["read_varint"](data, offset)
    if offset & 1:
        offset += 1
    compressed = data[offset:]
    if len(compressed) != compressed_size:
        raise ValueError(f"invalid DCA5 compressed size: {path}")
    return asset_tools["decode_lz4_block"](compressed, original_size)


def rgba5551(value: int) -> tuple[int, int, int, int]:
    r, g, b = (value >> 11) & 31, (value >> 6) & 31, (value >> 1) & 31
    return ((r << 3) | (r >> 2), (g << 3) | (g >> 2),
            (b << 3) | (b >> 2), 255 if value & 1 else 0)


def sprite_image(raw: bytes) -> tuple[Image.Image, int, int]:
    width, height = struct.unpack(">HH", raw[:4])
    fmt = raw[5] & 31
    if fmt not in FORMAT_NAMES:
        raise ValueError(f"unsupported sprite format {fmt}")
    row_bytes = (width * (1 << ((fmt & 3) + 2)) + 7) // 8
    pixels = raw[8:8 + row_bytes * height]

    if fmt == 2:
        rgba = bytearray()
        for y in range(height):
            for x in range(width):
                pos = y * row_bytes + x * 2
                rgba.extend(rgba5551(int.from_bytes(pixels[pos:pos + 2], "big")))
    elif fmt == 3:
        rgba = bytearray()
        for y in range(height):
            rgba.extend(pixels[y * row_bytes:y * row_bytes + width * 4])
    else:
        ext_pos = 8 + ((row_bytes * height + 7) // 8 * 8)
        palette_pos = int.from_bytes(raw[ext_pos + 4:ext_pos + 8], "big")
        colors = 16 if fmt == 8 else 256
        palette = [rgba5551(int.from_bytes(raw[palette_pos + i * 2:palette_pos + i * 2 + 2], "big"))
                   for i in range(colors)]
        rgba = bytearray()
        for y in range(height):
            for x in range(width):
                packed = pixels[y * row_bytes + (x // 2 if fmt == 8 else x)]
                index = ((packed >> 4) & 15) if fmt == 8 and x % 2 == 0 else (packed & 15 if fmt == 8 else packed)
                rgba.extend(palette[index])

    return Image.frombytes("RGBA", (width, height), bytes(rgba)), fmt, height


def extension_version(raw: bytes) -> int:
    width, height = struct.unpack(">HH", raw[:4])
    fmt = raw[5] & 31
    row_bytes = (width * (1 << ((fmt & 3) + 2)) + 7) // 8
    ext_pos = 8 + ((row_bytes * height + 7) // 8 * 8)
    return int.from_bytes(raw[ext_pos + 2:ext_pos + 4], "big")


def main() -> int:
    root = Path("filesystem").resolve()
    mksprite = Path("/opt/libdragon/bin/mksprite").resolve()
    helper = Path("tools/repack_libdragon_v3_assets.py").resolve()
    if not mksprite.is_file():
        raise SystemExit(f"mksprite not found: {mksprite}")
    asset_tools = runpy.run_path(str(helper))
    files = sorted(root.rglob("*.sprite"))
    prepared: list[tuple[Path, Path]] = []

    with tempfile.TemporaryDirectory(prefix="libdragon-sprite-ext6-") as temp_name:
        temp_root = Path(temp_name)
        for index, target in enumerate(files):
            old_raw = unpack_asset(target, asset_tools)
            old_image, fmt, _ = sprite_image(old_raw)
            item = temp_root / str(index)
            item.mkdir()
            png = item / f"{target.stem}.png"
            old_image.save(png)
            subprocess.run([str(mksprite), "-f", FORMAT_NAMES[fmt], "-o", str(item), str(png)],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            generated = item / f"{target.stem}.sprite"
            new_raw = unpack_asset(generated, asset_tools)
            new_image, new_fmt, _ = sprite_image(new_raw)
            if extension_version(new_raw) != RUNTIME_EXTENSION_VERSION:
                raise ValueError(f"mksprite generated unexpected extension version: {target}")
            if new_fmt != fmt or new_image.size != old_image.size or new_image.tobytes() != old_image.tobytes():
                raise ValueError(f"regeneration changed sprite pixels, size, or format: {target}")
            prepared.append((target, generated))

        staged: list[tuple[Path, Path]] = []
        try:
            for target, generated in prepared:
                same_fs_staging = target.with_name(f".{target.name}.ext6tmp")
                shutil.copyfile(generated, same_fs_staging)
                staged.append((target, same_fs_staging))
            for target, staged_file in staged:
                os.replace(staged_file, target)
        except Exception:
            for _, staged_file in staged:
                staged_file.unlink(missing_ok=True)
            raise

    print(f"Regenerated {len(prepared)} sprites with extension version {RUNTIME_EXTENSION_VERSION}; dimensions, formats, and RGBA pixels verified unchanged.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
