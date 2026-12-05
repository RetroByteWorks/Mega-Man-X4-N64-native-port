#!/usr/bin/env python3
"""Rebuild Fourth Armor shooting poses from the verified split components.

This uses only component PNGs already present in the project outputs. It does
not read or extract PL00_U.ARC. The body comes from the existing before/after
layers and subtable 7 comes from the already-decoded CLUT 0x7844 components.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_LAYER_ROOT = ROOT / "assets/X/Fourth Armor/buster_layers"
DEFAULT_COMPONENT_ROOT = ROOT / "output/pl00_fourth_armor_buster_inspection"
DEFAULT_OUTPUT_ROOT = ROOT / "assets/X/Fourth Armor/shooting_corrected"

SEQUENCES = {
    "animation_58": [85, 86, 85, 87, 92],
    "animation_59": [85, 87, 92],
    "animation_5a": [85, 86, 85, 87, 92],
    "animation_5b": [85, 86, 88, 89, 90, 91, 92],
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--layer-root", type=Path, default=DEFAULT_LAYER_ROOT)
    parser.add_argument("--component-root", type=Path, default=DEFAULT_COMPONENT_ROOT)
    parser.add_argument("--output-root", type=Path, default=DEFAULT_OUTPUT_ROOT)
    return parser.parse_args()


def load_component(root: Path, frame_id: int, piece: dict) -> Image.Image:
    if piece["subtable"] != 7:
        raise ValueError("load_component is only for subtable 7")
    if piece["clut"] != "0x7844":
        raise ValueError(
            f"frame {frame_id} draw order {piece['draw_order']} uses "
            f"{piece['clut']}, expected CLUT 0x7844"
        )
    if piece.get("texture_horizontal_flip"):
        raise ValueError(
            f"frame {frame_id} Buster component unexpectedly requires a flip; "
            "the verified decoded component PNG is already oriented"
        )
    path = root / (
        f"frame_{frame_id}_piece_{piece['draw_order']:02d}_"
        f"sub7_tile{piece['tile_index']}.png"
    )
    if not path.is_file():
        raise FileNotFoundError(path)
    return Image.open(path).convert("RGBA")


def rebuild_frame(layer_root: Path, component_root: Path, frame_id: int) -> Image.Image:
    metadata_path = component_root / f"frame_{frame_id}.json"
    metadata = json.loads(metadata_path.read_text())
    left, top, right, bottom = metadata["canvas_bounds"]
    expected_size = (right - left, bottom - top)

    before_path = layer_root / f"frame_{frame_id}_before.png"
    after_path = layer_root / f"frame_{frame_id}_after.png"
    before = Image.open(before_path).convert("RGBA")
    after = Image.open(after_path).convert("RGBA")
    if before.size != expected_size or after.size != expected_size:
        raise ValueError(
            f"frame {frame_id}: layer size mismatch; expected {expected_size}, "
            f"got before={before.size}, after={after.size}"
        )

    canvas = Image.new("RGBA", expected_size, (0, 0, 0, 0))
    canvas.alpha_composite(before, (0, 0))
    for piece in sorted(metadata["pieces"], key=lambda item: item["draw_order"]):
        if piece["subtable"] != 7:
            continue
        component = load_component(component_root, frame_id, piece)
        canvas.alpha_composite(component, (piece["dx"] - left, piece["dy"] - top))
    canvas.alpha_composite(after, (0, 0))
    return canvas


def main() -> int:
    args = parse_args()
    for path in (args.layer_root, args.component_root):
        if not path.is_dir():
            raise SystemExit(f"missing source directory: {path}")
    if args.output_root.exists() and any(args.output_root.iterdir()):
        raise SystemExit(f"refusing to overwrite output directory: {args.output_root}")
    args.output_root.mkdir(parents=True, exist_ok=True)

    unique_frames = sorted({frame for sequence in SEQUENCES.values() for frame in sequence})
    rebuilt = {}
    for frame_id in unique_frames:
        rebuilt[frame_id] = rebuild_frame(args.layer_root, args.component_root, frame_id)

    records = []
    for animation, frame_ids in SEQUENCES.items():
        sequence_dir = args.output_root / animation
        sequence_dir.mkdir()
        for step, frame_id in enumerate(frame_ids):
            output = sequence_dir / f"step_{step:02d}_frame_{frame_id:03d}.png"
            rebuilt[frame_id].save(output)
            records.append({
                "animation": animation,
                "step": step,
                "frame_id": frame_id,
                "png": str(output.relative_to(ROOT)),
                "dimensions": list(rebuilt[frame_id].size),
                "alpha_values": [0, 255],
                "buster_clut": "0x7844",
            })

    manifest = {
        "method": "existing before/after layers plus decoded subtable 7 components",
        "source_layer_root": str(args.layer_root.relative_to(ROOT)),
        "source_component_root": str(args.component_root.relative_to(ROOT)),
        "draw_order": [8, 5, 7, 6],
        "buster_clut": "0x7844",
        "sequences": SEQUENCES,
        "frames": records,
    }
    (args.output_root / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Rebuilt {len(records)} shooting steps from {len(unique_frames)} unique frames")
    print(f"Output: {args.output_root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
