#!/usr/bin/env python3
"""Build arm-free Fourth Armor Buster base poses from extracted PL00 pieces."""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE_ROOT = ROOT / "assets/X/Fourth Armor/shooting"
PNG_OUT = ROOT / "assets/X/Fourth Armor/buster_base"
RUNTIME_OUT = ROOT / "filesystem/X/Fourth Armor/Buster base"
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


def main() -> None:
    for target in (PNG_OUT, RUNTIME_OUT):
        if target.exists() and any(target.iterdir()):
            raise SystemExit(f"refusing to overwrite existing output: {target}")
        target.mkdir(parents=True, exist_ok=True)

    records = []
    for frame_id, (animation, step) in SOURCE_STEPS.items():
        source_dir = SOURCE_ROOT / animation / f"step_{step:02d}"
        source_json = source_dir / f"frame_{frame_id}.json"
        metadata = json.loads(source_json.read_text())
        left, top, right, bottom = metadata["canvas_bounds"]
        width, height = right - left, bottom - top
        canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        components = []

        # Keep original piece order while omitting only the Buster subtable.
        for piece in sorted(metadata["pieces"], key=lambda item: item["draw_order"]):
            if piece["subtable"] == 7:
                continue
            filename = (f"frame_{frame_id}_piece_{piece['draw_order']:02d}_"
                        f"sub{piece['subtable']}_tile{piece['tile_index']}.png")
            source_png = source_dir / filename
            tile = Image.open(source_png).convert("RGBA")
            if tile.size != (16, 16):
                raise ValueError(f"expected 16x16 PL00 piece: {source_png}")
            x = piece["screen_relative_x"] - left
            y = piece["screen_relative_y"] - top
            canvas.alpha_composite(tile, (x, y))
            components.append({
                "subtable": piece["subtable"],
                "piece_index": piece["piece_index"],
                "draw_order": piece["draw_order"],
                "tile_index": piece["tile_index"],
                "flags": piece["flags"],
                "dx": piece["dx"],
                "dy": piece["dy"],
                "clut": piece["clut"],
                "source_png": str(source_png.relative_to(ROOT)),
                "canvas_xy": [x, y],
            })

        png_path = PNG_OUT / f"frame_{frame_id}.png"
        canvas.save(png_path)
        sprite_dir = RUNTIME_OUT
        with tempfile.TemporaryDirectory(prefix="fourth-buster-base-") as tmp:
            subprocess.run([
                "/opt/libdragon/bin/mksprite", "-f", "RGBA32", "-o", tmp,
                str(png_path),
            ], check=True, stdout=subprocess.DEVNULL)
            generated = Path(tmp) / f"{png_path.stem}.sprite"
            shutil.copyfile(generated, sprite_dir / generated.name)

        records.append({
            "frame_id": frame_id,
            "source_animation": animation,
            "source_step": step,
            "source_metadata": str(source_json.relative_to(ROOT)),
            "dimensions": [width, height],
            "source_canvas_bounds": [left, top, right, bottom],
            "source_origin": [-left, -top],
            "mirror_origin_x": (-left) * 2 != width,
            "base_composition_subtables": [8, 5, 6],
            "omitted_subtable": 7,
            "runtime_sprite": f"filesystem/X/Fourth Armor/Buster base/frame_{frame_id}.sprite",
            "png": str(png_path.relative_to(ROOT)),
            "components_in_original_draw_order": components,
        })

    manifest = {
        "source_archive": "/home/ricardo/mmx4-disc-research/archives/PL00_U.ARC",
        "method": "reassembled original extracted 16x16 components; omitted only subtable 7",
        "source_facing": "left",
        "palette_policy": "component colors remain baked from their source CLUTs",
        "frames": records,
    }
    (RUNTIME_OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (PNG_OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Built {len(records)} arm-free PL00 base poses")


if __name__ == "__main__":
    main()
