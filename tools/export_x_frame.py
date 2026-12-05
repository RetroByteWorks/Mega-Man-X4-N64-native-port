#!/usr/bin/env python3
"""Export one assembled X frame from the PS1 PL00_U.ARC player archive."""

from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path

from PIL import Image, ImageDraw

from vram_texture_viewer import color_from_bgr555


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_ARCHIVE = Path.home() / "mmx4-disc-research/archives/PL00_U.ARC"
DEFAULT_OUT = ROOT / "output/x_frame_67_reconstruction"
SECTOR = 0x800
PARTS_DRAW_ORDER = (8, 5, 7, 6)
PLAYER_TEXTURE_BASE = 0x500
NORMAL_CLUT = 0x7843
ALT_ARM_CLUT = 0x7844
EXPECTED_WORDS = 1216


def fail(message: str) -> None:
    raise ValueError(message)


def read_archive(path: Path) -> dict[int, bytes]:
    data = path.read_bytes()
    if len(data) < SECTOR:
        fail("archive is shorter than its transfer header sector")
    count, declared_size = struct.unpack_from("<II", data)
    if declared_size != len(data):
        fail(f"archive declares {declared_size:#x} bytes, actual size is {len(data):#x}")
    table_end = 8 + count * 8
    if count != 16 or table_end > SECTOR:
        fail(f"unexpected transfer table: count={count}, end={table_end:#x}")
    sections: dict[int, bytes] = {}
    cursor = SECTOR
    for i in range(count):
        ident, length = struct.unpack_from("<II", data, 8 + i * 8)
        padded = (length + SECTOR - 1) & ~(SECTOR - 1)
        if cursor + padded > len(data):
            fail(f"transfer {i} payload exceeds archive bounds")
        # Handler 0 entries are archive slots. Handler 1/2 are VRAM/audio
        # transfers and are intentionally consumed only as aligned records.
        if ident >> 16 == 0:
            if ident in sections:
                sections[ident] += data[cursor:cursor + length]
            else:
                sections[ident] = data[cursor:cursor + length]
        cursor += padded
    if cursor != len(data):
        fail(f"transfer payloads end at {cursor:#x}, archive ends at {len(data):#x}")
    if 2 not in sections or 3 not in sections or 9 not in sections:
        fail("archive is missing player graphics slot 2, frames slot 3, or palette slot 9")
    return sections


def decompress_gfx(src: bytes, offset: int, expected_words: int) -> list[int]:
    if offset < 0 or offset + 2 > len(src):
        fail("graphics compressed-data offset is out of bounds")
    words = list(struct.unpack_from(f"<{len(src) // 2}H", src[:len(src) & ~1]))
    pos = offset // 2
    out: list[int] = []
    while pos < len(words):
        control = words[pos]
        pos += 1
        for bit in range(15, -1, -1):
            if pos >= len(words):
                fail("truncated graphics stream")
            if control & (1 << bit):
                token = words[pos]
                pos += 1
                count = token >> 11
                distance = token & 0x7FF
                if count == 0:
                    if pos >= len(words):
                        fail("truncated extended graphics token")
                    count = words[pos]
                    pos += 1
                if count == 0 and distance == 0:
                    if len(out) != expected_words:
                        fail(f"graphics stream ended at {len(out)} words; expected {expected_words}")
                    return out
                if distance == 0:
                    out.extend([0] * count)
                else:
                    for _ in range(count):
                        if distance > len(out):
                            fail("graphics back-reference precedes decoded data")
                        out.append(out[-distance])
            else:
                out.append(words[pos])
                pos += 1
            if len(out) > expected_words:
                fail(f"graphics stream exceeds expected {expected_words} words")
    fail("graphics stream has no end marker")


def frame_entry(gfx: bytes, index: int) -> tuple[int, int]:
    table_off = struct.unpack_from("<I", gfx)[0]
    off = table_off + index * 4
    if off + 4 > len(gfx):
        fail(f"graphics frame index {index} is out of bounds")
    entry = struct.unpack_from("<I", gfx, off)[0]
    size = entry >> 20
    offset = entry & 0xFFFFF
    if size == 0:
        fail(f"graphics frame {index} has zero decoded size")
    return offset, size


def decode_frame_table(frames: bytes, subtable: int, frame_index: int) -> list[dict[str, int]]:
    base_off = subtable * 4
    if base_off + 4 > len(frames):
        fail(f"subtable {subtable} offset entry is out of bounds")
    table_off = struct.unpack_from("<I", frames, base_off)[0]
    if table_off + (frame_index + 1) * 4 > len(frames):
        fail(f"subtable {subtable}, frame {frame_index} header is out of bounds")
    count, data_index = struct.unpack_from("<HH", frames, table_off + frame_index * 4)
    data_off = table_off + data_index * 4
    if data_off + count * 4 > len(frames):
        fail(f"subtable {subtable}, frame {frame_index} pieces exceed frame-table bounds")
    pieces = []
    for i in range(count):
        flags, tile_low, dx, dy = struct.unpack_from("<BBBB", frames, data_off + i * 4)
        tile = tile_low | ((flags & 3) << 8)
        pieces.append({"piece_index": i, "tile_index": tile,
                       "dx": struct.unpack("b", bytes([dx]))[0],
                       "dy": struct.unpack("b", bytes([dy]))[0],
                       "flags": flags, "clut_delta": (flags & 0xC) >> 2})
    return pieces


def word_pixel(words: list[int], tile: int, x: int, y: int) -> int:
    if tile < 16:
        word_off = y * 64 + tile * 4 + x // 4
    else:
        col = tile - 16
        word_off = 1024 + y * 12 + col * 4 + x // 4
    if word_off >= len(words):
        fail(f"tile {tile} pixel ({x},{y}) maps outside {len(words)} graphics words")
    return (words[word_off] >> ((x & 3) * 4)) & 0xF


def texture_vram_rect(tile: int) -> dict[str, int]:
    """Map a sprite tile index to the player's decoded VRAM upload strips."""
    if not 0 <= tile < 19:
        fail(f"tile {tile} is outside the 19-tile player texture")
    if tile < 16:
        return {"x_word": 0x140 + tile * 4, "y": 0, "width_words": 4, "height_rows": 16}
    return {"x_word": 0x140 + (tile - 16) * 4, "y": 16, "width_words": 4, "height_rows": 16}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, default=DEFAULT_ARCHIVE)
    parser.add_argument("--frame", type=int, default=67)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--facing", choices=("left", "right"), default="left")
    parser.add_argument("--arm-type", choices=("1", "2"), default="2",
                        help="renderer arm type; type 2 selects CLUT 0x7844 for subtable 7")
    args = parser.parse_args()

    sections = read_archive(args.archive)
    gfx, frames, palette_bank = sections[2], sections[3], sections[9]
    gfx_off, size = frame_entry(gfx, args.frame)
    word_count = size * 64
    if args.frame == 67 and word_count != EXPECTED_WORDS:
        fail(f"frame 67 graphics size is {word_count} words, expected {EXPECTED_WORDS}")
    gfx_table_base = struct.unpack_from("<I", gfx)[0]
    decoded = decompress_gfx(gfx, gfx_table_base + gfx_off, word_count)
    if len(decoded) != EXPECTED_WORDS:
        fail(f"decoded frame has {len(decoded)} words, expected {EXPECTED_WORDS}")
    for tile in range(19):
        for py in range(16):
            for px in range(16):
                word_pixel(decoded, tile, px, py)

    # Palette upload copies 16 words to x=0 and 32 words to staging offset
    # 0x130, which is x=48,y=481 relative to rectangle (0,480,256,8).
    if 48 > len(palette_bank) // 2:
        fail("palette-bank data does not contain the selected X palettes")
    palette_words = list(struct.unpack_from(f"<{len(palette_bank)//2}H", palette_bank))

    by_subtable = {n: decode_frame_table(frames, n, args.frame) for n in range(5, 9)}
    indexed = [(sub, piece) for sub in PARTS_DRAW_ORDER for piece in by_subtable[sub]]
    if args.frame == 67 and len(indexed) != 9:
        fail(f"frame 67 has {len(indexed)} pieces across subtables 5–8; expected nine")
    for sub, piece in indexed:
        if not 0 <= piece["tile_index"] < 19:
            fail(f"subtable {sub} piece {piece['piece_index']} references tile {piece['tile_index']}, outside 0–18")
        if piece["clut_delta"] > 1:
            fail(f"subtable {sub} piece has unsupported CLUT delta {piece['clut_delta']}")

    output = args.out_dir
    expected_outputs = [output / f"x_frame_{args.frame}.png",
                        output / f"x_frame_{args.frame}.json",
                        output / f"x_frame_{args.frame}_stp.png",
                        output / f"x_frame_{args.frame}_contact.png"]
    collisions = [p for p in expected_outputs if p.exists()]
    if collisions:
        fail("refusing to overwrite existing output(s): " + ", ".join(map(str, collisions)))
    output.mkdir(parents=True, exist_ok=True)
    ys = [p["dy"] for _, p in indexed]
    if args.facing == "right":
        left = -max(p["dx"] for _, p in indexed) - 16
        right = -min(p["dx"] for _, p in indexed)
    else:
        left = min(p["dx"] for _, p in indexed)
        right = max(p["dx"] + 16 for _, p in indexed)
    top = min(ys)
    bottom = max(p["dy"] + 16 for _, p in indexed)
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    arm_type = int(args.arm_type)
    metadata = {
        "frame": args.frame, "facing": args.facing,
        "shared_origin": [0, 0], "canvas_bounds": [left, top, right, bottom],
        "graphics_words": len(decoded), "tiles": 19,
        "strip_layout_words": [1024, 192],
        "palette_resource_slot": 9, "palette_source_index": 0,
        "arm_type": arm_type,
        "draw_order_subtables": list(PARTS_DRAW_ORDER),
        "normal_clut": "0x7843", "alternate_arm_clut": "0x7844",
        "palette_entry_zero_transparent": True, "pieces": []
    }
    piece_images = []
    stp_mask = Image.new("L", canvas.size, 0)
    stp_pixels = stp_mask.load()
    for order, (sub, piece) in enumerate(indexed):
        tile = piece["tile_index"]
        is_arm = sub == 7
        clut_base = ALT_ARM_CLUT if is_arm and arm_type == 2 else NORMAL_CLUT
        clut = clut_base + piece["clut_delta"]
        clut_x = (clut & 0x3F) * 16
        clut_y = (clut >> 6) & 0x1FF
        if clut_x < 0 or clut_y < 0 or clut_x + 16 > 1024 or clut_y >= 512:
            fail(f"CLUT {clut:#06x} maps outside PS1 VRAM")
        # In the staged palette bank, x=48,y=481 begins 16 words into
        # a 48-word X palette; adjacent CLUT x=64 uses the following 16.
        palette_base = 32 if is_arm and arm_type == 2 else 16
        source_start = palette_base + piece["clut_delta"] * 16
        if source_start + 16 > len(palette_words):
            fail(f"CLUT {clut:#06x} palette entries exceed palette-bank bounds")
        selected_palette_words = palette_words[source_start:source_start + 16]
        colors = [color_from_bgr555(v) for v in selected_palette_words]
        if args.facing == "right":
            # Renderer mirrors the 16-pixel piece extent about the common
            # origin: x0=-dx-16; flip the piece image as well.
            sx = -piece["dx"] - 16
        else:
            sx = piece["dx"]
        sy = piece["dy"]
        texture_flip = bool((piece["flags"] & 0x40) ^ (args.facing == "right"))
        tile_img = Image.new("RGBA", (16, 16))
        tile_stp = Image.new("L", (16, 16), 0)
        tile_stp_pixels = tile_stp.load()
        for py in range(16):
            for px in range(16):
                ci = word_pixel(decoded, tile, px, py)
                tile_img.putpixel((15 - px if texture_flip else px, py),
                                  (*colors[ci], 0 if ci == 0 else 255))
                if selected_palette_words[ci] & 0x8000:
                    tile_stp_pixels[15 - px if texture_flip else px, py] = 255
        canvas.alpha_composite(tile_img, (sx - left, sy - top))
        # Keep STP mask composition in the same painter order. Transparent
        # index-zero texels leave any lower piece's mask value intact.
        for py in range(16):
            for px in range(16):
                if tile_img.getpixel((px, py))[3] != 0:
                    stp_pixels[sx - left + px, sy - top + py] = tile_stp_pixels[px, py]
        piece_images.append(tile_img)
        tex_rect = texture_vram_rect(tile)
        metadata["pieces"].append({
            **piece, "subtable": sub, "draw_order": order,
            "screen_relative_x": sx, "screen_relative_y": sy,
            "texture_horizontal_flip": texture_flip,
            "texture_vram_rect": tex_rect,
            "clut": f"0x{clut:04X}", "clut_xy": [clut_x, clut_y],
            "palette_word_offset": source_start,
            "palette_entries_rgb": [list(c) for c in colors],
            "pixel_word_offset_formula": "y*64 + tile*4 + x//4" if tile < 16 else
                "1024 + y*12 + (tile-16)*4 + x//4"
        })
        print(f"subtable={sub} piece={piece['piece_index']} tile={tile} "
              f"dx/dy=({piece['dx']:+d},{piece['dy']:+d}) "
              f"xy=({sx:+d},{sy:+d}) order={order} CLUT=0x{clut:04X}")

    # One diagnostic sheet: all nine decoded piece images, then the assembled
    # result and its STP mask. Enlarged with nearest-neighbor sampling.
    cell_w, cell_h, scale = 216, 92, 3
    sheet_h = 18 + 3 * cell_h + 198
    contact = Image.new("RGB", (cell_w * 3, sheet_h), (38, 40, 48))
    draw = ImageDraw.Draw(contact)
    draw.text((8, 4), f"Frame {args.frame} pieces in renderer order: 8, 5, 7, 6", fill=(255, 255, 255))
    for i, ((sub, piece), tile_img) in enumerate(zip(indexed, piece_images)):
        row, col = divmod(i, 3)
        cell_x, cell_y = col * cell_w, 18 + row * cell_h
        enlarged = tile_img.resize((16 * scale, 16 * scale), Image.Resampling.NEAREST)
        contact.paste(enlarged, (cell_x + 5, cell_y + 8), enlarged)
        draw.text((cell_x + 58, cell_y + 6),
                  f"Order {i}: subtable {sub}, piece {piece['piece_index']}\n"
                  f"Tile {piece['tile_index']}  dx/dy=({piece['dx']:+d},{piece['dy']:+d})\n"
                  f"CLUT 0x{metadata['pieces'][i]['clut'][2:]}",
                  fill=(235, 235, 240), spacing=3)
    bottom_y = 18 + 3 * cell_h
    draw.text((8, bottom_y + 4), "Assembled frame (draw order applied)", fill=(255, 255, 255))
    preview_scale = min(4, 180 // max(canvas.width, canvas.height))
    assembled_preview = canvas.resize((canvas.width * preview_scale, canvas.height * preview_scale),
                                      Image.Resampling.NEAREST)
    contact.paste(assembled_preview, (8, bottom_y + 22), assembled_preview)
    draw.text((220, bottom_y + 4), "STP mask (white = palette STP bit)", fill=(255, 255, 255))
    mask_preview = stp_mask.resize((stp_mask.width * preview_scale, stp_mask.height * preview_scale),
                                   Image.Resampling.NEAREST)
    contact.paste(mask_preview.convert("RGB"), (220, bottom_y + 22))

    canvas.save(output / f"x_frame_{args.frame}.png")
    stp_mask.save(output / f"x_frame_{args.frame}_stp.png")
    contact.save(output / f"x_frame_{args.frame}_contact.png")
    (output / f"x_frame_{args.frame}.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"Validated {len(decoded)} graphics words and {len(indexed)} pieces; "
          f"wrote {output / f'x_frame_{args.frame}.png'} and JSON metadata")


if __name__ == "__main__":
    main()
