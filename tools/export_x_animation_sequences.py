#!/usr/bin/env python3
"""Export complete selected X animation sequences from PL00_U.ARC.

Animation-step lists were transcribed from D_80119DF0 in player_animations.c.
Frame decoding and rendering are delegated to export_x_animation_batch.py.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(TOOLS))
import export_x_animation_batch as batch  # noqa: E402


# Tuples are (duration, event, relative_step, frame_index), matching
# union AnimationStep.fields in the PS1 decompilation.
SEQUENCES = {
    "idle/standard": (5, [
        (11, 0, 1, 0), (13, 0, 1, 115), (11, 0, 1, 0), (13, 0, 1, 119),
        (11, 0, 1, 0), (13, 0, 1, 115), (11, 0, 1, 0), (13, 0, 1, 119),
        (11, 0, 1, 0), (4, 0, 1, 116), (5, 0, 1, 117), (4, 0, 1, 118),
        (11, 0, 1, 0), (13, 0, -13, 119),
    ]),
    "idle/low_hp": (6, [
        (12, 0, 1, 122), (14, 0, 1, 120), (12, 0, 1, 122), (14, 0, 1, 124),
        (12, 0, 1, 122), (14, 0, 1, 120), (12, 0, 1, 122), (14, 0, 1, 124),
        (12, 0, 1, 123), (14, 0, 1, 121), (12, 0, 1, 123), (14, 0, 1, 125),
        (12, 0, 1, 123), (14, 0, 1, 121), (12, 0, 1, 123), (14, 0, -15, 125),
    ]),
    "walking": (8, [
        (2, 0, 1, 29), (2, 1, 1, 31), (2, 2, 1, 5), (3, 3, 1, 7),
        (2, 4, 1, 9), (2, 5, 1, 11), (3, 6, 1, 13), (2, 7, 1, 15),
        (2, 8, 1, 17), (2, 9, 1, 19), (3, 10, 1, 21), (2, 11, 1, 23),
        (2, 12, 1, 25), (3, 13, -13, 27),
    ]),
    "jumping": (0xA, [
        (2, 0, 1, 33), (4, -127, 1, 35), (6, 2, 1, 37), (96, 3, 0, 39),
    ]),
    "falling": (0xB, [
        (4, 0, 1, 41), (4, 1, 1, 43), (4, 2, 1, 45), (96, 3, 0, 47),
    ]),
    "ground_dash/dash": (0x10, [
        (1, 0, 1, 1), (1, 1, 1, 3), (2, 34, 1, 67), (1, 3, 1, 69),
        (1, -124, 1, 69), (1, 69, 1, 71), (1, 6, 1, 75), (1, 7, 1, 73),
        (1, 8, 1, 71), (1, 9, 1, 75), (1, 10, -2, 73),
    ]),
    "ground_dash/dash_end": (0x11, [
        (3, 64, 1, 77), (2, 65, 1, 79), (7, -62, 1, 81),
        (5, 3, 1, 83), (96, 4, -1, 83),
    ]),
    "shooting/animation_58": (0x58, [
        (2, 0, 1, 85), (4, 0, 1, 86), (6, 0, 1, 85),
        (4, 0, 1, 87), (96, 0, 0, 92),
    ]),
    "shooting/animation_59": (0x59, [
        (96, 0, 1, 85), (4, 0, 1, 87), (96, 0, 0, 92),
    ]),
    "shooting/animation_5a": (0x5A, [
        (2, 0, 1, 85), (3, 0, 1, 86), (12, 0, 1, 85),
        (4, 0, 1, 87), (96, 0, 0, 92),
    ]),
    "shooting/animation_5b": (0x5B, [
        (2, 0, 1, 85), (5, 0, 1, 86), (3, 0, 1, 88), (8, 0, 1, 89),
        (7, 0, 1, 90), (5, 0, 1, 91), (96, 0, 0, 92),
    ]),
}


def contact_sheet(out_dir: Path, entries: list[dict], name: str) -> str:
    cols, cell_w, cell_h = 4, 160, 128
    rows = math.ceil(len(entries) / cols)
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (38, 40, 48))
    draw = ImageDraw.Draw(sheet)
    for i, entry in enumerate(entries):
        image = Image.open(out_dir / entry["assembled_png"]).convert("RGBA")
        scale = min(132 / image.width, 88 / image.height)
        thumb = image.resize((max(1, round(image.width * scale)),
                              max(1, round(image.height * scale))), Image.Resampling.NEAREST)
        x, y = (i % cols) * cell_w, (i // cols) * cell_h
        draw.text((x + 5, y + 3), f"step {entry['step']:02d}  frame {entry['frame']}", fill="white")
        sheet.paste(thumb, (x + 5, y + 27), thumb)
    filename = "contact_sheet.png"
    sheet.save(out_dir / filename)
    return filename


def export_sequence(gfx: bytes, frames: bytes, palette: bytes, out_root: Path,
                    key: str, animation: int, steps: list[tuple[int, int, int, int]],
                    facing: str, arm_type: int) -> dict:
    folder = out_root / key
    folder.mkdir(parents=True, exist_ok=True)
    metadata_steps = []
    for order, (duration, event, relative_step, frame) in enumerate(steps):
        step_dir = folder / f"step_{order:02d}"
        step_dir.mkdir()
        image, pieces = batch.render_frame(gfx, frames, palette, frame, facing, arm_type, step_dir)
        generated_png = next(step_dir.glob("*.png"))
        # render_frame writes assembled PNG, STP mask, and piece PNGs. Identify
        # the assembled image by its exact frame stem, including named samples.
        candidates = [p for p in step_dir.glob("*.png") if "_piece_" not in p.name and not p.name.endswith("_stp.png")]
        assembled = candidates[0]
        json_path = next(step_dir.glob("*.json"))
        metadata_steps.append({
            "step": order, "duration": duration, "event": event,
            "relative_step": relative_step, "frame": frame,
            "assembled_png": str(assembled.relative_to(folder)),
            "frame_json": str(json_path.relative_to(folder)),
            "piece_count": len(pieces),
        })
    sheet = contact_sheet(folder, metadata_steps, key)
    manifest = {"animation_id": f"0x{animation:02X}", "step_count": len(steps),
                "step_order": "source AnimationStep order; duplicate frame IDs retained",
                "steps": metadata_steps, "contact_sheet": sheet}
    (folder / "sequence_manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return {"name": key, "animation_id": f"0x{animation:02X}",
            "step_count": len(steps), "folder": str(folder.relative_to(out_root)),
            "contact_sheet": str((folder / sheet).relative_to(out_root))}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, default=batch.base.DEFAULT_ARCHIVE)
    parser.add_argument("--out-dir", type=Path,
                        default=batch.base.ROOT / "output/x_animation_sequences")
    parser.add_argument("--facing", choices=("left", "right"), default="left")
    parser.add_argument("--arm-type", choices=(1, 2), type=int, default=2)
    args = parser.parse_args()
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        batch.base.fail(f"refusing to overwrite existing output directory contents: {args.out_dir}")
    resources = batch.base.read_archive(args.archive)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    summary = []
    for key, (animation, steps) in SEQUENCES.items():
        summary.append(export_sequence(resources[2], resources[3], resources[9], args.out_dir,
                                       key, animation, steps, args.facing, args.arm_type))
    manifest = {"source_animation_table": "D_80119DF0",
                "source_step_fields": ["duration", "event", "relative_step", "frame_index"],
                "facing": args.facing, "arm_type": args.arm_type,
                "sequences": summary,
                "unresolved_animation_frames": [175, 176, 177, 178, 179, 180, 181, 182]}
    (args.out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Exported {len(summary)} animation sequences to {args.out_dir}")


if __name__ == "__main__":
    main()
