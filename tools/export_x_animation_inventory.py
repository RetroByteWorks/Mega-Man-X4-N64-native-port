#!/usr/bin/env python3
"""Export all X animation-table entries for research without replacing old assets.

Reads D_80119DF0 from the PS1 decompilation, renders each independently
reconstructable frame once through export_x_animation_batch, and emits
per-animation contactsheets plus a distinct-head contact sheet. Frames whose
piece UVs refer outside their current graphics upload are recorded unresolved;
the script deliberately does not invent persistent VRAM contents.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(TOOLS))
import export_x_animation_batch as batch  # noqa: E402

DEFAULT_SOURCE = Path.home() / "mmx4-main/mmx4-main/src/main/player_animations.c"
DEFAULT_OUT = batch.base.ROOT / "output/x_animation_sequences_complete"


def parse_animation_tables(source: Path) -> list[dict]:
    text = source.read_text()
    arrays: dict[str, list[tuple[int, int, int, int]]] = {}
    array_pattern = re.compile(
        r"union AnimationStep\s+(\w+)\[(\d+)\]\s*=\s*\{(.*?)\};", re.S
    )
    step_pattern = re.compile(
        r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,"
        r"\s*(0x[\da-fA-F]+|\d+)\s*\}"
    )
    for name, _size, body in array_pattern.findall(text):
        arrays[name] = [tuple(int(v, 0) for v in row) for row in step_pattern.findall(body)]

    table_match = re.search(r"D_80119DF0\[144\]\s*=\s*\{(.*?)\};", text, re.S)
    if not table_match:
        raise ValueError(f"could not find authoritative D_80119DF0[144] in {source}")

    expressions = [part.strip() for part in table_match.group(1).split(",") if part.strip()]
    if len(expressions) != 144:
        raise ValueError(f"D_80119DF0 has {len(expressions)} entries, expected 144")

    result = []
    for animation_id, expression in enumerate(expressions):
        name = expression.lstrip("&").split("[")[0]
        offset_match = re.search(r"\[(\d+)\]", expression)
        offset = int(offset_match.group(1)) if offset_match else 0
        if name not in arrays:
            raise ValueError(f"animation 0x{animation_id:02X} references unknown table {expression}")
        steps = arrays[name][offset:]
        if not steps:
            raise ValueError(f"animation 0x{animation_id:02X} has no steps at {expression}")
        result.append({
            "animation_id": animation_id,
            "animation_id_hex": f"0x{animation_id:02X}",
            "source_table": expression,
            "steps": [
                {"step": i, "duration": duration, "event": event,
                 "relative_step": relative, "frame_id": frame}
                for i, (duration, event, relative, frame) in enumerate(steps)
            ],
        })
    return result


def frame_head_tiles(frame_json: bytes, frame: int) -> list[int]:
    pieces = batch.base.decode_frame_table(frame_json, 5, frame)
    return [piece["tile_index"] for piece in pieces]


def draw_animation_sheet(out_dir: Path, animation: dict, frame_records: dict[int, dict]) -> str:
    steps = animation["steps"]
    cols, cell_w, cell_h, label_h = 4, 160, 116, 22
    rows = (len(steps) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (38, 40, 48))
    draw = ImageDraw.Draw(sheet)
    for i, step in enumerate(steps):
        x, y = (i % cols) * cell_w, (i // cols) * cell_h
        record = frame_records[step["frame_id"]]
        title = f"{animation['animation_id_hex']} step {i:02d}  frame {step['frame_id']}"
        draw.text((x + 4, y + 3), title, fill=(245, 245, 248))
        if record["status"] == "resolved":
            image = Image.open(out_dir / record["png"]).convert("RGBA")
            scale = min(148 / image.width, 86 / image.height)
            thumb = image.resize((max(1, round(image.width * scale)),
                                  max(1, round(image.height * scale))), Image.Resampling.NEAREST)
            sheet.paste(thumb, (x + 5, y + label_h), thumb)
        else:
            draw.rectangle((x + 5, y + label_h, x + cell_w - 5, y + cell_h - 5),
                           fill=(82, 34, 40))
            draw.text((x + 10, y + label_h + 8), "UNRESOLVED", fill=(255, 205, 205))
            draw.text((x + 10, y + label_h + 28), "partial VRAM upload", fill=(255, 225, 225))
    filename = f"animation_{animation['animation_id']:02x}.png"
    sheet.save(out_dir / "animation_sheets" / filename)
    return str(Path("animation_sheets") / filename)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, default=batch.base.DEFAULT_ARCHIVE)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE,
                        help="PS1 decompilation file defining D_80119DF0")
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--facing", choices=("left", "right"), default="left")
    parser.add_argument("--arm-type", choices=(1, 2), type=int, default=2)
    args = parser.parse_args()
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        batch.base.fail(f"refusing to overwrite existing output directory contents: {args.out_dir}")

    animations = parse_animation_tables(args.source)
    resources = batch.base.read_archive(args.archive)
    gfx, frames, palette = resources[2], resources[3], resources[9]
    frame_ids = sorted({step["frame_id"] for animation in animations for step in animation["steps"]})

    args.out_dir.mkdir(parents=True, exist_ok=True)
    frame_root = args.out_dir / "frames"
    frame_root.mkdir()
    (args.out_dir / "animation_sheets").mkdir()
    frame_records: dict[int, dict] = {}
    unresolved = []

    for frame in frame_ids:
        frame_dir = frame_root / f"frame_{frame:03d}"
        frame_dir.mkdir()
        try:
            _image, pieces = batch.render_frame(gfx, frames, palette, frame,
                                                args.facing, args.arm_type, frame_dir)
            metadata_path = next(frame_dir.glob("*.json"))
            metadata = json.loads(metadata_path.read_text())
            png_path = next(p for p in frame_dir.glob("*.png")
                            if "_piece_" not in p.name and not p.name.endswith("_stp.png"))
            head_tiles = frame_head_tiles(frames, frame)
            frame_records[frame] = {
                "frame_id": frame, "status": "resolved",
                "png": str(png_path.relative_to(args.out_dir)),
                "metadata": str(metadata_path.relative_to(args.out_dir)),
                "head_tiles": head_tiles, "piece_count": len(pieces),
            }
        except (ValueError, IndexError) as exc:
            head_tiles = frame_head_tiles(frames, frame)
            try:
                _off, payload_tiles = batch.base.frame_entry(gfx, frame)
            except ValueError:
                payload_tiles = None
            reason = str(exc)
            entry = {"frame_id": frame, "head_tiles": head_tiles,
                     "graphics_payload_tiles": payload_tiles,
                     "reason": reason,
                     "technical_status": "unresolved: referenced texture pixels are outside this frame's payload; prior VRAM contents required"}
            unresolved.append(entry)
            frame_records[frame] = {"frame_id": frame, "status": "unresolved", **entry}
            # An empty folder is not a useful artifact and contains no source data.
            frame_dir.rmdir()
            print(f"frame {frame}: unresolved, payload={payload_tiles} tiles, head={head_tiles}: {reason}")

    # Preserve every animation step and its source metadata, including duplicates.
    for animation in animations:
        for step in animation["steps"]:
            record = frame_records[step["frame_id"]]
            step["status"] = record["status"]
            step["head_tiles"] = record["head_tiles"]
            if record["status"] == "resolved":
                step["frame_png"] = record["png"]
            else:
                step["unresolved_reason"] = record["technical_status"]
        animation["contact_sheet"] = draw_animation_sheet(args.out_dir, animation, frame_records)

    # Composite only subtable-5 pieces, retaining the source draw order within that subtable.
    head_variants: dict[str, dict] = {}
    frame_to_animations: dict[int, set[int]] = defaultdict(set)
    for animation in animations:
        for step in animation["steps"]:
            frame_to_animations[step["frame_id"]].add(animation["animation_id"])
    for frame, record in frame_records.items():
        if record["status"] != "resolved":
            continue
        metadata_path = args.out_dir / record["metadata"]
        metadata = json.loads(metadata_path.read_text())
        head_pieces = [piece for piece in metadata["pieces"] if piece["subtable"] == 5]
        if not head_pieces:
            continue
        left = min(piece["screen_relative_x"] for piece in head_pieces)
        top = min(piece["screen_relative_y"] for piece in head_pieces)
        right = max(piece["screen_relative_x"] + 16 for piece in head_pieces)
        bottom = max(piece["screen_relative_y"] + 16 for piece in head_pieces)
        head = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
        for piece in head_pieces:
            piece_path = metadata_path.parent / (
                f"{metadata_path.stem}_piece_{piece['draw_order']:02d}_sub5_tile{piece['tile_index']}.png")
            part = Image.open(piece_path).convert("RGBA")
            head.alpha_composite(part, (piece["screen_relative_x"] - left,
                                        piece["screen_relative_y"] - top))
        digest = hashlib.sha1(repr(head.size).encode() + head.tobytes()).hexdigest()
        entry = head_variants.setdefault(digest, {
            "image": head, "frame_ids": [], "head_tiles": record["head_tiles"],
            "animation_ids": set(),
        })
        entry["frame_ids"].append(frame)
        entry["animation_ids"].update(frame_to_animations[frame])

    cols, cell_w, cell_h = 5, 132, 118
    variants = list(head_variants.items())
    sheet = Image.new("RGB", (cols * cell_w,
                               ((len(variants) + cols - 1) // cols) * cell_h),
                      (38, 40, 48))
    draw = ImageDraw.Draw(sheet)
    for i, (_digest, entry) in enumerate(variants):
        x, y = (i % cols) * cell_w, (i // cols) * cell_h
        first_frame = min(entry["frame_ids"])
        anims = ",".join(f"{n:02X}" for n in sorted(entry["animation_ids"])[:5])
        draw.text((x + 3, y + 2), f"frame {first_frame} anim {anims}", fill="white")
        thumb = entry["image"].resize((entry["image"].width * 4,
                                       entry["image"].height * 4), Image.Resampling.NEAREST)
        sheet.paste(thumb, (x + 3, y + 21), thumb)
        draw.text((x + 3, y + 96), f"head tile {entry['head_tiles']}", fill="white")
    head_sheet = args.out_dir / "distinct_head_contact_sheet.png"
    sheet.save(head_sheet)

    # Compare independently rendered frames to the existing sequence PNGs (same arm type).
    existing_by_frame: dict[int, list[tuple[Path, Path]]] = defaultdict(list)
    existing_root = batch.base.ROOT / "output/x_animation_sequences"
    for manifest_path in existing_root.rglob("sequence_manifest.json"):
        manifest = json.loads(manifest_path.read_text())
        for step in manifest.get("steps", []):
            if "assembled_png" in step:
                existing_by_frame[step["frame"]].append((
                    manifest_path.parent / step["assembled_png"],
                    manifest_path.parent / step["frame_json"],
                ))
    comparisons = []
    for frame, record in frame_records.items():
        if record["status"] != "resolved" or frame not in existing_by_frame:
            continue
        new_image = Image.open(args.out_dir / record["png"]).convert("RGBA")
        for old_png, old_json in existing_by_frame[frame]:
            old_image = Image.open(old_png).convert("RGBA")
            same = old_image.size == new_image.size and old_image.tobytes() == new_image.tobytes()
            comparisons.append({"frame_id": frame, "existing_png": str(old_png.relative_to(batch.base.ROOT)),
                                "dimensions_match": old_image.size == new_image.size,
                                "pixels_match": same})

    comparison_report = {
        "comparison_scope": "same source archive, same renderer, same arm_type; bytewise RGBA comparison against existing assembled PNGs",
        "comparisons": comparisons,
        "match_count": sum(1 for item in comparisons if item["pixels_match"]),
        "mismatch_count": sum(1 for item in comparisons if not item["pixels_match"]),
    }
    (args.out_dir / "existing_asset_pixel_comparisons.json").write_text(
        json.dumps(comparison_report, indent=2) + "\n")

    report = {
        "source_animation_table": "D_80119DF0[144]",
        "source_file": str(args.source), "source_archive": str(args.archive),
        "facing": args.facing, "arm_type": args.arm_type,
        "animation_count": len(animations),
        "total_animation_steps": sum(len(animation["steps"]) for animation in animations),
        "unique_referenced_frames": len(frame_ids),
        "resolved_frame_count": sum(record["status"] == "resolved" for record in frame_records.values()),
        "unresolved_frame_count": len(unresolved),
        "distinct_head_graphics": len(head_variants),
        "distinct_head_contact_sheet": head_sheet.name,
        "unresolved_frames": unresolved,
        "pixel_comparison_report": "existing_asset_pixel_comparisons.json",
        "animations": animations,
        "frames": [frame_records[frame] for frame in frame_ids],
        "stateful_vram_note": (
            "No prior texture pixels were fabricated. Frames whose piece UVs are outside their current "
            "upload are unresolved pending the actual resident VRAM contents at animation entry."
        ),
    }
    (args.out_dir / "coverage_report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Wrote {len(animations)} animation entries / {sum(len(a['steps']) for a in animations)} steps")
    print(f"Frames: {report['resolved_frame_count']} resolved, {len(unresolved)} unresolved")
    print(f"Distinct head images: {len(head_variants)}; output: {args.out_dir}")
    print(f"Existing PNG comparisons: {comparison_report['match_count']} exact, "
          f"{comparison_report['mismatch_count']} different")


if __name__ == "__main__":
    main()
