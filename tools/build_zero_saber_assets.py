#!/usr/bin/env python3
"""Reconstruct Zero's default ground saber combo from extracted PL01 resource 1."""
from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "output/character_asset_extraction/zero/sprites/assembled_frames/resource_0"
INDEXED_SOURCE = ROOT / "output/character_asset_extraction/zero/sprites/all_graphics_resources/resource_00"
PALETTE_SOURCE = ROOT / "output/character_asset_extraction/zero/palettes/raw_archive_slots/PL01_U/slot_09.bin"
ASSET_OUT = ROOT / "assets/zero/animations/saber"
SPRITE_OUT = ROOT / "filesystem/Zero/saber"
MKSPRITE = "/opt/libdragon/bin/mksprite"

# Reuse the extraction pipeline's exact PS1 4bpp tile decoding and BGR555 conversion.
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools"))
import export_x_animation_batch as x_batch  # noqa: E402

# Each tuple is (duration, animation event, frame id), copied from PL01's
# D_8011A898, D_8011A8E0, and D_8011A924.
PLAYER_ANIMATIONS = {
    0x58: [
        (1, 0, 61), (1, 0, 62), (1, -128, 63), (1, 0, 65),
        (1, 0, 67), (1, 0, 69), (2, 0, 71), (2, 32, 73),
        (2, 32, 75), (3, 32, 77), (4, 32, 79), (2, 0, 81),
        (2, 64, 82), (2, 64, 131), (4, 64, 132), (6, 64, 133),
        (4, 64, 134), (96, 64, 134),
    ],
    0x59: [
        (2, 0, 83), (1, 0, 85), (2, 0, 87), (2, 0, 89),
        (1, 0, 91), (2, 32, 93), (2, 32, 95), (2, 32, 97),
        (2, 32, 99), (3, 32, 101), (4, 32, 101), (2, 0, 101),
        (2, 64, 131), (4, 64, 132), (6, 64, 133), (4, 64, 134),
        (96, 64, 134),
    ],
    0x5A: [
        (1, 0, 105), (1, 0, 107), (1, 0, 109), (1, 0, 111),
        (2, 0, 113), (1, 0, 115), (1, 0, 117), (1, 0, 119),
        (2, 0, 121), (2, 0, 123), (3, 0, 125), (4, 0, 127),
        (6, 0, 127), (4, 64, 130), (2, 64, 131), (4, 64, 132),
        (6, 64, 133), (4, 64, 134), (96, 64, 134),
    ],
}

# Weapon animation tables 0x70, 0x71, and 0x72 from PL01. These are spawned
# by 0x58's 0x80 event and the two accepted combo presses, respectively.
WEAPON_ANIMATIONS = {
    0x70: [
        (1, 64), (1, 66), (1, 68), (1, 70), (2, 72),
        (2, 74), (2, 76), (3, 78), (4, 80), (96, 80),
    ],
    0x71: [
        (2, 84), (1, 86), (2, 88), (2, 90), (1, 92), (2, 94),
        (2, 96), (2, 98), (2, 100), (3, 102), (4, 103), (96, 103),
    ],
    0x72: [
        (1, 106), (1, 108), (1, 110), (1, 112), (2, 114), (1, 116),
        (1, 118), (1, 120), (2, 122), (2, 124), (3, 126), (4, 128),
        (96, 128),
    ],
}

# PL01's origin (24,40) maps the existing 64x64 movement frame 3 to the
# current runtime canvas exactly. Centering that same origin in a wide canvas
# preserves the 64x64 player's anchor and leaves room for the complete saber arc.
CANVAS_SIZE = (256, 96)
ORIGIN = (128, 40)


def frame_canvas(frame_id: int, palette_group: int = 0) -> Image.Image:
    image_path = SOURCE / f"frame_{frame_id:03d}.png"
    metadata_path = SOURCE / f"frame_{frame_id:03d}.json"
    meta = json.loads(metadata_path.read_text())
    if meta.get("status") != "resolved" or meta.get("missing_tiles"):
        raise RuntimeError(f"PL01 frame {frame_id} has unresolved texture tiles")
    left, top, right, bottom = meta["canvas_bounds"]
    dimensions = (right - left, bottom - top)
    if meta.get("dimensions") != list(dimensions):
        raise RuntimeError(f"PL01 frame {frame_id} dimensions disagree with its bounds")

    if palette_group == 0:
        image = Image.open(image_path).convert("RGBA")
        if image.size != dimensions:
            raise RuntimeError(f"PL01 frame {frame_id} image dimensions disagree with its bounds")
    else:
        if palette_group != 3:
            raise ValueError(f"unsupported Zero palette group {palette_group}")
        words_path = INDEXED_SOURCE / f"frame_{frame_id:03d}.words.bin"
        words_raw = words_path.read_bytes()
        words = list(struct.unpack(f"<{len(words_raw) // 2}H", words_raw))
        tile_count = meta["tile_count_uploaded_by_this_frame"]
        if len(words) != tile_count * 64:
            raise RuntimeError(f"PL01 frame {frame_id} has an unexpected indexed payload size")

        palette_raw = PALETTE_SOURCE.read_bytes()
        palette_words = struct.unpack(f"<{len(palette_raw) // 2}H", palette_raw)
        palette_start = palette_group * 16
        if palette_start + 16 > len(palette_words):
            raise RuntimeError(f"PL01 palette group {palette_group} is unavailable")
        colors = [x_batch.base.color_from_bgr555(word)
                  for word in palette_words[palette_start:palette_start + 16]]

        image = Image.new("RGBA", dimensions, (0, 0, 0, 0))
        for piece in meta["pieces"]:
            tile = piece["tile_index"]
            if not 0 <= tile < tile_count:
                raise RuntimeError(f"PL01 frame {frame_id} references unavailable tile {tile}")
            part = Image.new("RGBA", (16, 16))
            for py in range(16):
                for px in range(16):
                    index = x_batch.pixel(words, tile, tile_count, px, py)
                    ox = 15 - px if piece["texture_horizontal_flip"] else px
                    oy = 15 - py if piece["texture_vertical_flip"] else py
                    color = colors[index]
                    part.putpixel((ox, oy), (*color, 0 if index == 0 else 255))
            image.alpha_composite(part, (piece["screen_relative_x"] - left,
                                         piece["screen_relative_y"] - top))

    x, y = ORIGIN[0] + left, ORIGIN[1] + top
    if x < 0 or y < 0 or x + image.width > CANVAS_SIZE[0] or y + image.height > CANVAS_SIZE[1]:
        raise RuntimeError(f"PL01 frame {frame_id} exceeds the aligned canvas")
    canvas = Image.new("RGBA", CANVAS_SIZE, (0, 0, 0, 0))
    canvas.alpha_composite(image, (x, y))
    return canvas


def save_png(image: Image.Image, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path)


def make_sprite(png: Path, target: Path) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="mksprite-", dir=target.parent) as temp:
        subprocess.run([MKSPRITE, "-o", temp, str(png)], check=True)
        built = Path(temp) / f"{png.stem}.sprite"
        if not built.is_file():
            raise RuntimeError(f"mksprite did not create {built.name}")
        target.write_bytes(built.read_bytes())


def build_player_animations() -> int:
    count = 0
    for animation_id, steps in PLAYER_ANIMATIONS.items():
        for step_index, (_, _, frame_id) in enumerate(steps):
            result = frame_canvas(frame_id)
            png = ASSET_OUT / f"animation_{animation_id:02x}" / f"step_{step_index:02d}.png"
            sprite = SPRITE_OUT / f"animation_{animation_id:02x}" / f"step_{step_index:02d}.sprite"
            save_png(result, png)
            make_sprite(png, sprite)
            count += 1
    return count


def build_weapon_animations() -> int:
    count = 0
    for animation_id, steps in WEAPON_ANIMATIONS.items():
        for step_index, (_, frame_id) in enumerate(steps):
            png = ASSET_OUT / f"weapon_{animation_id:02x}" / f"step_{step_index:02d}.png"
            sprite = SPRITE_OUT / f"weapon_{animation_id:02x}" / f"step_{step_index:02d}.sprite"
            save_png(frame_canvas(frame_id, palette_group=3), png)
            make_sprite(png, sprite)
            count += 1
    return count


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--weapon-only", action="store_true",
                        help="build only the weapon-effect sprites, leaving player-body sprites untouched")
    args = parser.parse_args()
    player_count = 0 if args.weapon_only else build_player_animations()
    weapon_count = build_weapon_animations()
    print(f"Built {player_count} player-combo and {weapon_count} saber-effect sprites ({CANVAS_SIZE[0]}x{CANVAS_SIZE[1]}).")
