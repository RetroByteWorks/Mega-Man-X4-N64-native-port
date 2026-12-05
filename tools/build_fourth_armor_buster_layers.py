#!/usr/bin/env python3
"""Build ordered, arm-independent Fourth Armor shooting layers from PL00."""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE_ROOT = ROOT / "assets/X/Fourth Armor/shooting"
PNG_OUT = ROOT / "assets/X/Fourth Armor/buster_layers"
RUNTIME_OUT = ROOT / "filesystem/X/Fourth Armor/Buster layers"
SOURCE_STEPS = {
    85: ("animation_58", 0),
    86: ("animation_58", 1),
    87: ("animation_58", 3),
    88: ("animation_5b", 2),
    89: ("animation_5b", 3),
    90: ("animation_5b", 4),
    91: ("animation_5b", 5),
    92: ("animation_5b", 6),
}


def build_layer(metadata: dict, source_dir: Path, subtables: set[int]) -> Image.Image:
    left, top, right, bottom = metadata["canvas_bounds"]
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    for piece in sorted(metadata["pieces"], key=lambda item: item["draw_order"]):
        if piece["subtable"] not in subtables:
            continue
        filename = (
            f"frame_{metadata['frame_id']}_piece_{piece['draw_order']:02d}_"
            f"sub{piece['subtable']}_tile{piece['tile_index']}.png"
        )
        tile = Image.open(source_dir / filename).convert("RGBA")
        if tile.size != (16, 16):
            raise ValueError(f"expected 16x16 PL00 piece: {source_dir / filename}")
        canvas.alpha_composite(
            tile,
            (piece["screen_relative_x"] - left,
             piece["screen_relative_y"] - top),
        )
    return canvas


def write_sprite(image: Image.Image, output: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="fourth-buster-layer-") as tmp:
        png_path = Path(tmp) / "layer.png"
        sprite_path = Path(tmp) / "layer.sprite"
        image.save(png_path)
        subprocess.run([
            "/opt/libdragon/bin/mksprite", "-f", "RGBA32", "-o", tmp,
            str(png_path),
        ], check=True, stdout=subprocess.DEVNULL)
        shutil.copyfile(sprite_path, output)


def main() -> None:
    if PNG_OUT.exists() and any(PNG_OUT.iterdir()):
        raise SystemExit(f"refusing to overwrite existing output: {PNG_OUT}")
    if RUNTIME_OUT.exists() and any(RUNTIME_OUT.iterdir()):
        raise SystemExit(f"refusing to overwrite existing output: {RUNTIME_OUT}")
    PNG_OUT.mkdir(parents=True, exist_ok=True)
    RUNTIME_OUT.mkdir(parents=True, exist_ok=True)

    records = []
    for frame_id, (animation, step) in SOURCE_STEPS.items():
        source_dir = SOURCE_ROOT / animation / f"step_{step:02d}"
        source_json = source_dir / f"frame_{frame_id}.json"
        metadata = json.loads(source_json.read_text())
        metadata["frame_id"] = frame_id
        left, top, right, bottom = metadata["canvas_bounds"]

        before = build_layer(metadata, source_dir, {8, 5})
        after = build_layer(metadata, source_dir, {6})
        before_png = PNG_OUT / f"frame_{frame_id}_before.png"
        after_png = PNG_OUT / f"frame_{frame_id}_after.png"
        before.save(before_png)
        after.save(after_png)
        write_sprite(before, RUNTIME_OUT / f"frame_{frame_id}_before.sprite")
        write_sprite(after, RUNTIME_OUT / f"frame_{frame_id}_after.sprite")

        records.append({
            "frame_id": frame_id,
            "source_animation": animation,
            "source_step": step,
            "source_metadata": str(source_json.relative_to(ROOT)),
            "dimensions": [right - left, bottom - top],
            "source_canvas_bounds": [left, top, right, bottom],
            "source_origin": [-left, -top],
            "base_before_subtables": [8, 5],
            "buster_subtable": 7,
            "base_after_subtables": [6],
            "palette_policy": {
                "base": "source PL00 CLUT 0x7843",
                "buster": "source PL00 CLUT 0x7844",
            },
            "runtime_sprites": {
                "before": f"filesystem/X/Fourth Armor/Buster layers/frame_{frame_id}_before.sprite",
                "after": f"filesystem/X/Fourth Armor/Buster layers/frame_{frame_id}_after.sprite",
            },
        })

    manifest = {
        "source_archive": "/home/ricardo/mmx4-disc-research/archives/PL00_U.ARC",
        "method": "reassembled original extracted 16x16 components into source-order layers",
        "source_draw_order": [8, 5, 7, 6],
        "frames": records,
    }
    (PNG_OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (RUNTIME_OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Built {len(records)} ordered Fourth Armor shooting layer pairs")


if __name__ == "__main__":
    main()
