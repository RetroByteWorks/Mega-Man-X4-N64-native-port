#!/usr/bin/env python3
"""Render a read-only contact sheet from the corrected TXCT and title assets."""

from __future__ import annotations

import json
import struct
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "filesystem/title/title_command_table.bin"
ASSET_DIR = ROOT / "output/title_screen/n64/animation"
OUT = ASSET_DIR / "title_correction_contact_sheet.png"
META = ASSET_DIR / "title_correction_contact_sheet.json"
W, H = 320, 240


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def i16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">h", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def ps1_color(word: int) -> tuple[int, int, int, int]:
    r, g, b = word & 31, (word >> 5) & 31, (word >> 10) & 31
    return (r * 8 + (r >> 2), g * 8 + (g >> 2), b * 8 + (b >> 2), 255)


def sprite_path(asset: int) -> Path | None:
    if asset == 0:
        return ASSET_DIR / "n64_title_settled_overlay.png"
    if asset == 1:
        return ASSET_DIR / "n64_title_megaman.png"
    if asset == 24:
        return ASSET_DIR / "n64_title_x4_four.png"
    if asset == 65:
        return ASSET_DIR / "n64_title_x4_face.png"
    if asset == 66:
        return ASSET_DIR / "n64_title_x4_flash_face.png"
    if 25 <= asset < 40:
        return ASSET_DIR / f"n64_title_x4_outline_left_phase_{asset - 25:02d}.png"
    if 40 <= asset < 55:
        return ASSET_DIR / f"n64_title_x4_outline_right_phase_{asset - 40:02d}.png"
    if 55 <= asset < 63:
        return ASSET_DIR / f"n64_title_sparkle_{asset - 55:02d}.png"
    if asset == 63:
        return ASSET_DIR / "n64_title_press_start_us.png"
    return None


def render(data: bytes, frame: int) -> Image.Image:
    record_size = u16(data, 16)
    object_size = u16(data, 18)
    records_offset = u32(data, 28)
    objects_offset = u32(data, 32)
    topology_offset = u32(data, 40)
    points_offset = u32(data, 44)
    record = records_offset + frame * record_size
    flags = data[record]
    object_count = data[record + 2]
    object_offset = u32(data, record + 10)
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    if flags & (1 << 3):
        canvas.alpha_composite(Image.open(ASSET_DIR / "n64_title_background.png").convert("RGBA"))

    if flags & (1 << 0):
        quad_offset = u32(data, 36) + data[record + 3] * 20
        points = [(i16(data, quad_offset + 4 + i * 4),
                   i16(data, quad_offset + 6 + i * 4)) for i in range(4)]
        color = ps1_color(u16(data, quad_offset))
        ImageDraw.Draw(canvas).polygon(points, fill=color)

    for index in range(object_count):
        obj = object_offset + index * object_size
        opcode, asset = data[obj], data[obj + 1]
        if opcode == 2:
            point_frame = u16(data, obj + 14)
            point_base = points_offset + point_frame * 18 * 4
            draw = ImageDraw.Draw(canvas)
            for facet in range(9):
                top = topology_offset + facet * 6
                indices = [data[top + i] for i in range(4)]
                points = [(i16(data, point_base + p * 4),
                           i16(data, point_base + p * 4 + 2)) for p in indices]
                draw.polygon(points, fill=ps1_color(u16(data, top + 4)))
            continue
        path = sprite_path(asset)
        if path is not None:
            sprite = Image.open(path).convert("RGBA")
            canvas.alpha_composite(sprite, (i16(data, obj + 8), i16(data, obj + 10)))
    return canvas.convert("RGB")


def main() -> int:
    data = TABLE.read_bytes()
    frames = [247, 248, 249, 250, 251, 252, 253, 353, 354, 359, 360, 376, 392]
    cell_w, cell_h = 320, 270
    sheet = Image.new("RGB", (cell_w * 2, cell_h * 7), (24, 24, 30))
    draw = ImageDraw.Draw(sheet)
    labels = []
    for index, frame in enumerate(frames):
        image = render(data, frame)
        x, y = (index % 2) * cell_w, (index // 2) * cell_h
        sheet.paste(image, (x, y + 28))
        label = f"command frame {frame}"
        if 193 <= frame <= 247:
            label += f" / facet point {frame - 193}"
        elif 248 <= frame <= 253:
            label += " / sparkle transition / no facets"
        elif frame == 353:
            label += " / DB9C endpoint predecessor"
        elif frame in (354, 359):
            label += " / E3FF final phase"
        elif frame == 360:
            label += " / settled, prompt hidden"
        elif frame == 376:
            label += " / settled, prompt visible"
        elif frame == 392:
            label += " / settled, prompt hidden"
        draw.text((x + 6, y + 8), label, fill=(255, 255, 255))
        labels.append({"frame": frame, "label": label})
    sheet.save(OUT)
    metadata = {
        "source_table": str(TABLE.relative_to(ROOT)),
        "source_assets": str(ASSET_DIR.relative_to(ROOT)),
        "frames": labels,
        "purpose": "pre-build verification of facet completion, E3FF endpoint, settled boundary, and prompt blink",
    }
    META.write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"contact_sheet": str(OUT), "frames": frames}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
