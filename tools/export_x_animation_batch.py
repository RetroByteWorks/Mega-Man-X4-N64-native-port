#!/usr/bin/env python3
"""Batch-export representative assembled X animation frames from PL00_U.ARC.

The low-level archive, LZ decompressor, frame-table parser, palette conversion,
and CLUT choices are reused from export_x_frame.py. This frontend handles the
variable-width VRAM strips used by graphics frames with different tile counts.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(TOOLS))
import export_x_frame as base  # noqa: E402


# First frame indices from X's D_80119DF0 animations: idle=5, walk=8,
# jump=0xA, fall=0xB. Frame 67 is the established reconstruction case.
POSES = (("idle", 0), ("walking", 29), ("jumping", 33), ("falling", 41),
         ("frame_67", 67))
DEFAULT_OUT = base.ROOT / "output/x_animation_batch_test"


def pixel(words: list[int], tile: int, tile_count: int, x: int, y: int) -> int:
    strip, column = divmod(tile, 16)
    strip_tiles = min(16, tile_count - strip * 16)
    if strip_tiles <= 0:
        base.fail(f"tile {tile} has no corresponding VRAM strip")
    words_per_row = strip_tiles * 4
    offset = strip * 1024 + y * words_per_row + column * 4 + x // 4
    if offset < 0 or offset >= len(words):
        base.fail(f"tile {tile} pixel ({x},{y}) maps outside {len(words)} words")
    return (words[offset] >> ((x & 3) * 4)) & 0xF


def tile_rect(tile: int) -> dict[str, int]:
    strip, column = divmod(tile, 16)
    return {"x_word": 0x140 + column * 4, "y": strip * 16,
            "width_words": 4, "height_rows": 16}


def render_frame(gfx: bytes, frames: bytes, palette_bank: bytes, frame: int,
                 facing: str, arm_type: int, out_dir: Path) -> tuple[Image.Image, list[dict]]:
    gfx_off, tile_count = base.frame_entry(gfx, frame)
    word_count = tile_count * 64
    gfx_table_base = int.from_bytes(gfx[:4], "little")
    words = base.decompress_gfx(gfx, gfx_table_base + gfx_off, word_count)
    if len(words) != word_count:
        base.fail(f"frame {frame} decoded {len(words)} words, expected {word_count}")

    by_subtable = {sub: base.decode_frame_table(frames, sub, frame)
                   for sub in range(5, 9)}
    ordered = [(sub, piece) for sub in base.PARTS_DRAW_ORDER
               for piece in by_subtable[sub]]
    if not ordered:
        base.fail(f"frame {frame} has no pieces in subtables 5–8")
    for sub, piece in ordered:
        tile = piece["tile_index"]
        if not 0 <= tile < tile_count:
            base.fail(f"frame {frame} subtable {sub} references tile {tile}; tile count is {tile_count}")
        if piece["clut_delta"] > 1:
            base.fail(f"frame {frame} subtable {sub} has unsupported CLUT delta {piece['clut_delta']}")
        for py in (0, 15):
            for px in (0, 15):
                pixel(words, tile, tile_count, px, py)

    palette_words = [int.from_bytes(palette_bank[i:i + 2], "little")
                     for i in range(0, len(palette_bank) - 1, 2)]
    ys = [p["dy"] for _, p in ordered]
    if facing == "right":
        left, right = -max(p["dx"] for _, p in ordered) - 16, -min(p["dx"] for _, p in ordered)
    else:
        left, right = min(p["dx"] for _, p in ordered), max(p["dx"] + 16 for _, p in ordered)
    top, bottom = min(ys), max(p["dy"] + 16 for _, p in ordered)
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    stp_canvas = Image.new("L", canvas.size, 0)
    stp_pixels = stp_canvas.load()
    metadata = {"frame": frame, "pose": next((name for name, idx in POSES if idx == frame), None),
                "facing": facing, "shared_origin": [0, 0],
                "canvas_bounds": [left, top, right, bottom],
                "graphics_words": len(words), "tile_count": tile_count,
                "strip_layout": [min(tile_count, 16), max(0, tile_count - 16)],
                "palette_resource_slot": 9, "palette_source_index": 0,
                "arm_type": arm_type,
                "draw_order_subtables": list(base.PARTS_DRAW_ORDER),
                "normal_clut": "0x7843", "alternate_arm_clut": "0x7844",
                "palette_entry_zero_transparent": True, "pieces": []}
    piece_images = []
    for order, (sub, piece) in enumerate(ordered):
        is_arm = sub == 7
        clut_base = base.ALT_ARM_CLUT if is_arm and arm_type == 2 else base.NORMAL_CLUT
        clut = clut_base + piece["clut_delta"]
        clut_x, clut_y = (clut & 0x3F) * 16, (clut >> 6) & 0x1FF
        if clut_x + 16 > 1024 or clut_y >= 512:
            base.fail(f"frame {frame} CLUT {clut:#06x} is outside VRAM")
        palette_base = 32 if is_arm and arm_type == 2 else 16
        palette_start = palette_base + piece["clut_delta"] * 16
        if palette_start + 16 > len(palette_words):
            base.fail(f"frame {frame} CLUT {clut:#06x} exceeds palette-bank data")
        selected = palette_words[palette_start:palette_start + 16]
        colors = [base.color_from_bgr555(v) for v in selected]
        x = -piece["dx"] - 16 if facing == "right" else piece["dx"]
        y = piece["dy"]
        flip = bool((piece["flags"] & 0x40) ^ (facing == "right"))
        img = Image.new("RGBA", (16, 16))
        tile_stp = Image.new("L", (16, 16), 0)
        tile_stp_pixels = tile_stp.load()
        for py in range(16):
            for px in range(16):
                ci = pixel(words, piece["tile_index"], tile_count, px, py)
                out_x = 15 - px if flip else px
                img.putpixel((out_x, py), (*colors[ci], 0 if ci == 0 else 255))
                if selected[ci] & 0x8000:
                    tile_stp_pixels[out_x, py] = 255
        canvas.alpha_composite(img, (x - left, y - top))
        for py in range(16):
            for px in range(16):
                if img.getpixel((px, py))[3]:
                    stp_pixels[x - left + px, y - top + py] = tile_stp_pixels[px, py]
        piece_images.append(img)
        metadata["pieces"].append({**piece, "subtable": sub, "draw_order": order,
            "screen_relative_x": x, "screen_relative_y": y,
            "texture_horizontal_flip": flip, "texture_vram_rect": tile_rect(piece["tile_index"]),
            "clut": f"0x{clut:04X}", "clut_xy": [clut_x, clut_y],
            "palette_word_offset": palette_start,
            "palette_entries_rgb": [list(c) for c in colors],
            "pixel_word_offset_formula": "strip*1024 + y*(strip_tiles*4) + column*4 + x//4"})

    frame_name = metadata["pose"] or f"frame_{frame}"
    canvas.save(out_dir / f"{frame_name}.png")
    stp_canvas.save(out_dir / f"{frame_name}_stp.png")
    (out_dir / f"{frame_name}.json").write_text(json.dumps(metadata, indent=2) + "\n")
    for i, (entry, img) in enumerate(zip(ordered, piece_images)):
        sub, piece = entry
        img.save(out_dir / f"{frame_name}_piece_{i:02d}_sub{sub}_tile{piece['tile_index']}.png")
    print(f"{frame_name}: frame={frame} tiles={tile_count} pieces={len(ordered)} "
          f"bounds={left},{top}..{right},{bottom}; exported {frame_name}.png/json")
    return canvas, metadata["pieces"]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, default=base.DEFAULT_ARCHIVE)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--facing", choices=("left", "right"), default="left")
    parser.add_argument("--arm-type", choices=(1, 2), type=int, default=2)
    args = parser.parse_args()
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        base.fail(f"refusing to overwrite existing output directory contents: {args.out_dir}")
    sections = base.read_archive(args.archive)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    rendered = []
    for name, frame in POSES:
        image, pieces = render_frame(sections[2], sections[3], sections[9], frame,
                                     args.facing, args.arm_type, args.out_dir)
        rendered.append((name, frame, image, pieces))

    # A compact overview: one assembled preview and up to ten source pieces per row.
    cell = 64
    label_h = 24
    max_pieces = max(len(pieces) for _, _, _, pieces in rendered)
    sheet = Image.new("RGB", (160 + max_pieces * cell, len(rendered) * (cell + label_h)), (38, 40, 48))
    draw = ImageDraw.Draw(sheet)
    for row, (name, frame, image, pieces) in enumerate(rendered):
        y = row * (cell + label_h)
        draw.text((5, y + 2), f"{name} / {frame}", fill="white")
        thumb = image.resize((min(cell - 8, max(1, image.width * 2)),
                              min(cell - 8, max(1, image.height * 2))), Image.Resampling.NEAREST)
        sheet.paste(thumb, (5, y + label_h), thumb)
        for i, piece in enumerate(pieces):
            fname = next(args.out_dir.glob(f"{name}_piece_{i:02d}_*.png"))
            thumb_piece = Image.open(fname).convert("RGBA").resize((32, 32), Image.Resampling.NEAREST)
            sheet.paste(thumb_piece, (160 + i * cell, y + label_h), thumb_piece)
            draw.text((160 + i * cell, y + 2), f"p{i} t{piece['tile_index']}", fill=(235, 235, 240))
    contact_path = args.out_dir / "x_animation_batch_contact.png"
    if contact_path.exists():
        base.fail(f"refusing to overwrite {contact_path}")
    sheet.save(contact_path)
    summary = {"poses": [{"name": n, "frame": f, "piece_count": len(p)} for n, f, _, p in rendered],
               "draw_order_subtables": list(base.PARTS_DRAW_ORDER),
               "contact_sheet": contact_path.name}
    (args.out_dir / "batch_manifest.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(f"Wrote contact sheet {contact_path} and batch_manifest.json")


if __name__ == "__main__":
    main()
