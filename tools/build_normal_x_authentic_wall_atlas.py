#!/usr/bin/env python3
"""Build the dedicated Normal X wall atlas from the original raster extraction.

The new extraction contains complete cropped rasters but no origin metadata.
The existing PS1 descriptor assembly contains the authoritative canvas origin.
This tool registers each authentic raster to its descriptor-assembled alpha
silhouette, derives the crop-local anchor, and packs the result without
reconstructing body components.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
SOURCE_ROOT = ROOT / "assets/X/Normal X/normal X ps1 disc"
DESCRIPTOR_ROOT = ROOT / "output/full_game_extraction/character_resources/x/normal/frames"
REFERENCE_MAPPING = ROOT / "assets/X/Normal X/wall/wall_animation_mapping.json"
ASSET_ROOT = ROOT / "assets/X/Normal X/wall/authentic"
FILESYSTEM_ROOT = ROOT / "filesystem/X/Normal X/wall_authentic"
MKSPRITE = Path("/opt/libdragon/bin/mksprite")

ANIMATION_IDS = ("0x0D", "0x0E", "0x0F", "0x7D", "0x7E", "0x7F")
CELL_WIDTH = 80
CELL_HEIGHT = 80
ATLAS_WIDTH = 640
ATLAS_HEIGHT = 160
ORIGIN_IN_CELL = (40, 40)
MIN_ALPHA_IOU = 0.75


def alpha_points(image: Image.Image) -> set[tuple[int, int]]:
    alpha = image.getchannel("A")
    return {
        (x, y)
        for y in range(image.height)
        for x in range(image.width)
        if alpha.getpixel((x, y)) != 0
    }


def alpha_translation(
    source: Image.Image, descriptor: Image.Image
) -> tuple[int, int, float]:
    """Find the integer source->descriptor translation with maximum alpha IoU."""

    source_points = alpha_points(source)
    descriptor_points = alpha_points(descriptor)
    source_bbox = source.getchannel("A").getbbox()
    descriptor_bbox = descriptor.getchannel("A").getbbox()
    if not source_bbox or not descriptor_bbox:
        raise ValueError("wall frame has no visible alpha")

    # The crop convention is expected to differ by a small integer translation.
    # Search around the visible-bound alignment, while retaining a broad enough
    # window to validate every PS1 wall pose rather than assuming one offset.
    center_x = descriptor_bbox[0] - source_bbox[0]
    center_y = descriptor_bbox[1] - source_bbox[1]
    best: tuple[float, int, int, int, int] | None = None
    for dy in range(center_y - 16, center_y + 17):
        for dx in range(center_x - 16, center_x + 17):
            shifted = {
                (x + dx, y + dy)
                for x, y in source_points
                if 0 <= x + dx < descriptor.width and 0 <= y + dy < descriptor.height
            }
            intersection = len(shifted & descriptor_points)
            union = len(shifted | descriptor_points)
            score = intersection / union if union else 0.0
            candidate = (score, intersection, -abs(dx - center_x) - abs(dy - center_y), dx, dy)
            if best is None or candidate > best:
                best = candidate
    assert best is not None
    return best[3], best[4], best[0]


def rgba(path: Path) -> Image.Image:
    image = Image.open(path).convert("RGBA")
    alpha_values = set(image.getchannel("A").getdata())
    if alpha_values != {0, 255}:
        raise ValueError(f"{path}: expected binary transparency, found {sorted(alpha_values)}")
    return image


def make_sprite(png: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="normal-x-authentic-wall-") as temporary:
        subprocess.run([str(MKSPRITE), "-f", "RGBA32", "-o", temporary, str(png)], check=True)
        candidates = sorted(Path(temporary).glob("*.sprite"))
        if len(candidates) != 1:
            raise RuntimeError(f"mksprite did not produce one sprite for {png}: {candidates}")
        shutil.copy2(candidates[0], destination)


def load_reference_entries() -> tuple[dict[str, Any], list[dict[str, Any]]]:
    mapping = json.loads(REFERENCE_MAPPING.read_text())
    entries = [
        {**step, "animation_id": animation_id}
        for animation_id in ANIMATION_IDS
        for step in mapping["animations"][animation_id]
    ]
    return mapping, entries


def frame_records(entries: list[dict[str, Any]]) -> dict[int, dict[str, Any]]:
    records: dict[int, dict[str, Any]] = {}
    for entry in entries:
        frame_id = int(entry["frame_id"])
        if frame_id in records:
            continue
        source_path = SOURCE_ROOT / f"normal_x_frame_{frame_id:03d}.png"
        descriptor_path = DESCRIPTOR_ROOT / f"frame_{frame_id:03d}" / f"frame_{frame_id}.png"
        descriptor_json = DESCRIPTOR_ROOT / f"frame_{frame_id:03d}" / f"frame_{frame_id}.json"
        if not source_path.is_file() or not descriptor_path.is_file() or not descriptor_json.is_file():
            raise FileNotFoundError(f"missing source or descriptor data for frame {frame_id}")

        source = rgba(source_path)
        descriptor = rgba(descriptor_path)
        dx, dy, iou = alpha_translation(source, descriptor)
        if iou < MIN_ALPHA_IOU:
            raise ValueError(f"frame {frame_id}: alpha registration IoU {iou:.3f} < {MIN_ALPHA_IOU}")

        descriptor_meta = json.loads(descriptor_json.read_text())
        descriptor_anchor = tuple(int(value) for value in entry["anchor_offset"])
        anchor = (descriptor_anchor[0] - dx, descriptor_anchor[1] - dy)
        if not (0 <= anchor[0] <= source.width and 0 <= anchor[1] <= source.height):
            raise ValueError(f"frame {frame_id}: derived anchor {anchor} outside {source.size}")
        records[frame_id] = {
            "frame_id": frame_id,
            "source_png": str(source_path.relative_to(ROOT)),
            "descriptor_png": str(descriptor_path.relative_to(ROOT)),
            "descriptor_json": str(descriptor_json.relative_to(ROOT)),
            "source_dimensions": [source.width, source.height],
            "source_alpha_bbox": list(source.getchannel("A").getbbox()),
            "descriptor_dimensions": [descriptor.width, descriptor.height],
            "descriptor_canvas_bounds": entry["canvas_bounds"],
            "descriptor_anchor_offset": list(descriptor_anchor),
            "source_to_descriptor_translation": [dx, dy],
            "alpha_iou": round(iou, 6),
            "anchor_offset": list(anchor),
            "descriptor_metadata_frame": descriptor_meta["frame"],
        }
    return records


def build_contact_sheet(
    atlas: Image.Image, entries: list[dict[str, Any]], records: dict[int, dict[str, Any]]
) -> None:
    cell_w, cell_h = 210, 132
    sheet = Image.new("RGB", (cell_w * 4, cell_h * 4), (28, 31, 40))
    draw = ImageDraw.Draw(sheet)
    for index, entry in enumerate(entries):
        x = (index % 4) * cell_w
        y = (index // 4) * cell_h
        frame_id = int(entry["frame_id"])
        record = records[frame_id]
        cell = entry["cell_rect"]
        rect = entry["atlas_rect"]
        image = atlas.crop((rect["x"], rect["y"], rect["x"] + rect["width"], rect["y"] + rect["height"]))
        draw.text((x + 5, y + 5),
                  f"{entry['animation_id']} s{entry['step']} f{frame_id:03d} dur {entry['duration']}",
                  fill="white")
        draw.text((x + 5, y + 20),
                  f"anchor {tuple(record['anchor_offset'])} IoU {record['alpha_iou']:.3f}",
                  fill=(215, 215, 215))
        scale = min(150 / image.width, 82 / image.height)
        thumb = image.resize((max(1, round(image.width * scale)), max(1, round(image.height * scale))), Image.Resampling.NEAREST)
        marker_x = x + 105
        marker_y = y + 76
        paste_x = marker_x - round(record["anchor_offset"][0] * scale)
        paste_y = marker_y - round(record["anchor_offset"][1] * scale)
        sheet.paste(thumb, (paste_x, paste_y), thumb)
        draw.line((marker_x - 7, marker_y, marker_x + 7, marker_y), fill=(255, 210, 40))
        draw.line((marker_x, marker_y - 7, marker_x, marker_y + 7), fill=(255, 210, 40))
        draw.text((x + 5, y + 112), "yellow cross = shared PS1 origin", fill=(230, 210, 90))

    ASSET_ROOT.mkdir(parents=True, exist_ok=True)
    sheet.save(ASSET_ROOT / "authentic_wall_origin_alignment.png")


def main() -> None:
    if not MKSPRITE.is_file():
        raise SystemExit(f"missing libdragon mksprite: {MKSPRITE}")
    mapping, reference_entries = load_reference_entries()
    records = frame_records(reference_entries)
    atlas = Image.new("RGBA", (ATLAS_WIDTH, ATLAS_HEIGHT), (0, 0, 0, 0))
    output_entries: list[dict[str, Any]] = []

    for atlas_order, entry in enumerate(reference_entries):
        frame_id = int(entry["frame_id"])
        record = records[frame_id]
        source = rgba(SOURCE_ROOT / f"normal_x_frame_{frame_id:03d}.png")
        cell = entry.get("cell_rect") or {
            "x": (atlas_order % 8) * CELL_WIDTH,
            "y": (atlas_order // 8) * CELL_HEIGHT,
            "width": CELL_WIDTH,
            "height": CELL_HEIGHT,
        }
        x = int(cell["x"]) + ORIGIN_IN_CELL[0] - record["anchor_offset"][0]
        y = int(cell["y"]) + ORIGIN_IN_CELL[1] - record["anchor_offset"][1]
        if x < int(cell["x"]) or y < int(cell["y"]):
            raise ValueError(f"frame {frame_id}: raster exceeds cell on the top/left")
        if x + source.width > int(cell["x"]) + CELL_WIDTH or y + source.height > int(cell["y"]) + CELL_HEIGHT:
            raise ValueError(f"frame {frame_id}: raster exceeds 80x80 atlas cell")
        atlas.alpha_composite(source, (x, y))
        output_entries.append({
            "atlas_order": atlas_order,
            "animation_id": entry["animation_id"],
            "step": entry["step"],
            "duration": entry["duration"],
            "event": entry["event"],
            "relative_step": entry["relative_step"],
            "frame_id": frame_id,
            "source_png": record["source_png"],
            "source_canvas_bounds": record["descriptor_canvas_bounds"],
            "origin_offset_in_frame": record["anchor_offset"],
            "atlas_rect": {"x": x, "y": y, "width": source.width, "height": source.height},
            "cell_rect": cell,
        })

    ASSET_ROOT.mkdir(parents=True, exist_ok=True)
    FILESYSTEM_ROOT.mkdir(parents=True, exist_ok=True)
    atlas_path = ASSET_ROOT / "x_wall_atlas.png"
    atlas.save(atlas_path)
    make_sprite(atlas_path, FILESYSTEM_ROOT / "x_wall_atlas.sprite")
    build_contact_sheet(atlas, output_entries, records)

    output_animations: dict[str, list[dict[str, Any]]] = {key: [] for key in ANIMATION_IDS}
    for item in output_entries:
        output_animations[item["animation_id"]].append({
            key: item[key]
            for key in ("step", "duration", "event", "relative_step", "frame_id",
                        "atlas_rect", "source_canvas_bounds", "origin_offset_in_frame")
        })
    manifest = {
        "character": "X",
        "variant": "normal_authentic_raster",
        "asset_format": "libdragon RGBA32 sprite atlas",
        "asset": "rom:/X/Normal X/wall_authentic/x_wall_atlas.sprite",
        "atlas": {"width": ATLAS_WIDTH, "height": ATLAS_HEIGHT,
                  "cell_dimensions": {"width": CELL_WIDTH, "height": CELL_HEIGHT}},
        "source_animation_table": "D_80119DF0[144]",
        "source_extraction": "assets/X/Normal X/normal X ps1 disc",
        "descriptor_assembly": "output/full_game_extraction/character_resources/x/normal",
        "origin_convention": {
            "origin_in_atlas_cell": list(ORIGIN_IN_CELL),
            "anchor_method": "descriptor anchor minus integer alpha-registration translation",
            "minimum_alpha_iou": MIN_ALPHA_IOU,
        },
        "animations": output_animations,
        "frame_records": records,
        "contact_sheet": "assets/X/Normal X/wall/authentic/authentic_wall_origin_alignment.png",
        "legacy_assets_retained": [
            "assets/X/Normal X/wall/x_wall_atlas.png",
            "filesystem/X/wall/x_wall_atlas.sprite",
            "filesystem/X/Normal X/wall_layers",
        ],
    }
    (ASSET_ROOT / "x_wall_atlas.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (ASSET_ROOT / "origin_validation.json").write_text(json.dumps({
        "frame_records": records,
        "validated_entries": len(output_entries),
        "unique_frame_ids": len(records),
        "atlas_dimensions": [ATLAS_WIDTH, ATLAS_HEIGHT],
    }, indent=2) + "\n")
    print(f"built {atlas_path} and {FILESYSTEM_ROOT / 'x_wall_atlas.sprite'}")
    print(f"validated {len(records)} unique frames / {len(output_entries)} animation steps")


if __name__ == "__main__":
    main()
