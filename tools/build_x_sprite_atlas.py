#!/usr/bin/env python3
"""Pack validated X animation-step PNGs into one libdragon-friendly atlas."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image


PROJECT_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_INPUT = PROJECT_ROOT / "output/x_animation_sequences"
DEFAULT_OUTPUT = PROJECT_ROOT / "output/x_sprite_atlas"
CELL_W = 64
CELL_H = 64
PADDING = 2
COLUMNS = 8


def fail(message: str) -> None:
    raise ValueError(message)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", type=Path, default=DEFAULT_INPUT)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()

    manifest_path = args.input_dir / "manifest.json"
    if not manifest_path.is_file():
        fail(f"animation manifest not found: {manifest_path}")
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        fail(f"refusing to overwrite existing output files: {args.out_dir}")

    manifest = json.loads(manifest_path.read_text())
    items: list[dict] = []
    for sequence in manifest["sequences"]:
        sequence_dir = args.input_dir / sequence["folder"]
        sequence_manifest_path = sequence_dir / "sequence_manifest.json"
        if not sequence_manifest_path.is_file():
            fail(f"missing sequence manifest: {sequence_manifest_path}")
        sequence_manifest = json.loads(sequence_manifest_path.read_text())
        steps = sequence_manifest.get("steps", [])
        if len(steps) != sequence["step_count"]:
            fail(f"{sequence['name']}: manifest declares {sequence['step_count']} steps, found {len(steps)}")
        for step in steps:
            if step.get("step") != len([x for x in items if x["animation_name"] == sequence["name"]]):
                fail(f"{sequence['name']}: steps are missing or out of source order")
            image_path = sequence_dir / step["assembled_png"]
            frame_json_path = sequence_dir / step["frame_json"]
            if not image_path.is_file() or not frame_json_path.is_file():
                fail(f"missing assembled frame or metadata for {sequence['name']} step {step['step']}")
            frame_meta = json.loads(frame_json_path.read_text())
            if frame_meta.get("frame") != step["frame"]:
                fail(f"frame ID mismatch at {sequence['name']} step {step['step']}")
            with Image.open(image_path) as source:
                rgba = source.convert("RGBA")
            bounds = frame_meta.get("canvas_bounds")
            if not bounds or (bounds[2] - bounds[0], bounds[3] - bounds[1]) != rgba.size:
                fail(f"frame {step['frame']} PNG dimensions do not match its recorded canvas bounds")
            if rgba.width + PADDING * 2 > CELL_W or rgba.height + PADDING * 2 > CELL_H:
                fail(f"frame {step['frame']} ({rgba.width}x{rgba.height}) exceeds {CELL_W}x{CELL_H} atlas cell")
            if rgba.getchannel("A").getextrema()[0] != 0:
                fail(f"frame {step['frame']} has no transparent pixels; expected assembled transparent PNG")
            items.append({
                "animation_name": sequence["name"],
                "animation_id": sequence["animation_id"],
                "step": step["step"],
                "duration": step["duration"],
                "event": step["event"],
                "relative_step": step["relative_step"],
                "frame_id": step["frame"],
                "source_png": str(image_path.relative_to(args.input_dir)),
                "source_json": str(frame_json_path.relative_to(args.input_dir)),
                "source_canvas_bounds": bounds,
                "origin_offset_in_frame": [-bounds[0], -bounds[1]],
                "image": rgba,
            })

    if not items:
        fail("manifest contains no animation frames")

    rows = (len(items) + COLUMNS - 1) // COLUMNS
    atlas_w, atlas_h = COLUMNS * CELL_W, rows * CELL_H
    if atlas_w > 1024 or atlas_h > 1024:
        fail(f"atlas dimensions {atlas_w}x{atlas_h} exceed libdragon 1024x1024 limit")
    atlas = Image.new("RGBA", (atlas_w, atlas_h), (0, 0, 0, 0))
    entries = []
    for index, item in enumerate(items):
        row, col = divmod(index, COLUMNS)
        cell_x, cell_y = col * CELL_W, row * CELL_H
        image = item.pop("image")
        x = cell_x + (CELL_W - image.width) // 2
        y = cell_y + (CELL_H - image.height) // 2
        atlas.alpha_composite(image, (x, y))
        entries.append({
            "atlas_order": index,
            **item,
            "atlas_rect": {"x": x, "y": y, "width": image.width, "height": image.height},
            "cell_rect": {"x": cell_x, "y": cell_y, "width": CELL_W, "height": CELL_H},
        })

    args.out_dir.mkdir(parents=True, exist_ok=True)
    atlas_path = args.out_dir / "x_sprite_atlas.png"
    metadata_path = args.out_dir / "x_sprite_atlas.json"
    atlas.save(atlas_path)
    metadata = {
        "atlas": atlas_path.name,
        "atlas_dimensions": {"width": atlas_w, "height": atlas_h},
        "format": "RGBA PNG",
        "cell_dimensions": {"width": CELL_W, "height": CELL_H},
        "padding": PADDING,
        "columns": COLUMNS,
        "rows": rows,
        "frame_occurrences": len(entries),
        "unique_frame_ids": len({entry["frame_id"] for entry in entries}),
        "source_manifest": str(manifest_path.relative_to(args.input_dir)),
        "entries": entries,
    }
    metadata_path.write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"Atlas: {atlas_path} ({atlas_w}x{atlas_h})")
    print(f"Metadata: {metadata_path}")
    print(f"Packed {len(entries)} ordered animation steps, including repeated frame IDs")


if __name__ == "__main__":
    main()
