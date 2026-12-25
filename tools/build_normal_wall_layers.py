#!/usr/bin/env python3
"""Package the audited Normal X wall poses as PS1 component layers.

The PS1 wall descriptors are component descriptors, not character-specific
full-frame bitmaps.  This tool uses the extracted Normal X pieces, preserves
their original canvas/origin and draw order, and emits runtime sprites plus a
three-way visual comparison against the existing Fourth Armor composition.
"""

from __future__ import annotations

import json
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw

from build_wall_animation_assets import (
    EXTRACTION,
    MKSPRITE,
    ROOT,
    X_LAYER_CLUTS,
    X_LAYER_NAMES,
    X_LAYER_ORDER,
    frame_piece_path,
    make_sprite,
    read_x_sequences,
    rgba,
    source_x_frame,
    write_json,
)


WALL_IDS = (0x0D, 0x0E, 0x0F)
LAYER_NAMES = tuple(X_LAYER_NAMES[subtable] for subtable in X_LAYER_ORDER)


def build_frame_layers(frame_id: int, source_png: Path, source_json: Path) -> dict[str, Any]:
    metadata = json.loads(source_json.read_text())
    if metadata.get("draw_order_subtables") != list(X_LAYER_ORDER):
        raise ValueError(f"Normal X frame {frame_id}: draw order changed")
    source_image = rgba(source_png)
    left, top, right, bottom = map(int, metadata["canvas_bounds"])
    expected_size = (right - left, bottom - top)
    if source_image.size != expected_size:
        raise ValueError(f"Normal X frame {frame_id}: source/canvas size mismatch")
    layers = {sub: Image.new("RGBA", source_image.size, (0, 0, 0, 0))
              for sub in X_LAYER_ORDER}
    for piece in sorted(metadata["pieces"], key=lambda row: int(row["draw_order"])):
        subtable = int(piece["subtable"])
        if subtable not in layers:
            raise ValueError(f"Normal X frame {frame_id}: unexpected subtable {subtable}")
        actual_clut = int(piece["clut"], 0)
        if actual_clut != 0x7843:
            raise ValueError(f"Normal X frame {frame_id}: subtable {subtable} uses 0x{actual_clut:04X}")
        piece_image = rgba(frame_piece_path(source_json, frame_id, piece))
        if piece.get("texture_horizontal_flip"):
            piece_image = piece_image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        destination = (int(piece["screen_relative_x"]) - left,
                       int(piece["screen_relative_y"]) - top)
        layers[subtable].alpha_composite(piece_image, destination)

    combined = Image.new("RGBA", source_image.size, (0, 0, 0, 0))
    for subtable in X_LAYER_ORDER:
        combined.alpha_composite(layers[subtable])
    if combined.tobytes() != source_image.tobytes():
        raise ValueError(f"Normal X frame {frame_id}: component reassembly differs from source")

    return {
        "metadata": metadata,
        "source_image": source_image,
        "layers": layers,
        "bounds": [left, top, right, bottom],
        "anchor_offset": [-left, -top],
    }


def write_comparison(rows: list[dict[str, Any]], output: Path) -> None:
    cell_w, cell_h = 250, 132
    columns = ("original PS1 reference", "current Fourth composition", "corrected Normal X")
    sheet = Image.new("RGB", (cell_w * len(columns), cell_h * len(rows)), (36, 38, 46))
    draw = ImageDraw.Draw(sheet)
    for row_index, row in enumerate(rows):
        y = row_index * cell_h
        for column_index, title in enumerate(columns):
            x = column_index * cell_w
            draw.text((x + 6, y + 5), title, fill="white")
            if column_index == 0:
                image = row["original"]
            elif column_index == 1:
                image = row["fourth"]
            else:
                image = row["corrected"]
            scale = min(220 / image.width, 88 / image.height)
            thumb = image.resize((max(1, round(image.width * scale)),
                                  max(1, round(image.height * scale))),
                                 Image.Resampling.NEAREST)
            sheet.paste(thumb.convert("RGB"),
                        (x + (cell_w - thumb.width) // 2, y + 29),
                        thumb.getchannel("A"))
            if column_index == 0:
                draw.text((x + 6, y + 112), row["label"], fill=(220, 220, 220))
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output)


def main() -> None:
    if not MKSPRITE.is_file():
        raise SystemExit(f"missing libdragon mksprite: {MKSPRITE}")

    source_root = EXTRACTION / "x/normal"
    asset_root = ROOT / "assets/X/Normal X/wall"
    layer_asset_root = asset_root / "layers"
    filesystem_root = ROOT / "filesystem/X/Normal X/wall_layers"
    sequences = [sequence for sequence in read_x_sequences("normal")
                 if int(sequence["animation_id"]) in WALL_IDS]

    frame_records: dict[int, dict[str, Any]] = {}
    for sequence in sequences:
        for step in sequence["steps"]:
            frame_id = int(step["frame_id"])
            if frame_id in frame_records:
                continue
            source_png, source_json = source_x_frame(source_root, step)
            record = build_frame_layers(frame_id, source_png, source_json)
            frame_records[frame_id] = record
            frame_asset_root = layer_asset_root / f"frame_{frame_id:03d}"
            frame_runtime_root = filesystem_root / f"frame_{frame_id:03d}"
            layer_rows = {}
            for subtable in X_LAYER_ORDER:
                name = X_LAYER_NAMES[subtable]
                layer_png = frame_asset_root / f"{name}.png"
                layer_png.parent.mkdir(parents=True, exist_ok=True)
                record["layers"][subtable].save(layer_png)
                runtime_sprite = frame_runtime_root / f"{name}.sprite"
                make_sprite(layer_png, runtime_sprite)
                layer_rows[name] = {
                    "subtable": subtable,
                    "png": str(layer_png.relative_to(ROOT)),
                    "sprite": f"rom:/X/Normal X/wall_layers/frame_{frame_id:03d}/{name}.sprite",
                    "clut": X_LAYER_CLUTS["base"],
                }
            record["layer_rows"] = layer_rows

    fourth_mapping = json.loads(
        (ROOT / "assets/X/Fourth Armor/wall/wall_animation_mapping.json").read_text())
    fourth_atlas = rgba(ROOT / "assets/X/Fourth Armor/wall/x_wall_atlas.png")
    mapping_animations = {}
    comparison_rows = []
    for sequence in sequences:
        animation_id = int(sequence["animation_id"])
        rows = []
        fourth_rows = fourth_mapping["animations"][f"0x{animation_id:02X}"]
        for step, fourth_step in zip(sequence["steps"], fourth_rows):
            frame_id = int(step["frame_id"])
            if frame_id != int(fourth_step["frame_id"]):
                raise ValueError(f"Fourth/Normal frame mismatch for animation 0x{animation_id:02X}")
            record = frame_records[frame_id]
            bounds = record["bounds"]
            rows.append({
                "step": int(step["step"]),
                "duration": int(step["duration"]),
                "event": int(step["event"]),
                "relative_step": int(step["relative_step"]),
                "frame_id": frame_id,
                "canvas_bounds": bounds,
                "anchor_offset": record["anchor_offset"],
                "layers": record["layer_rows"],
            })
            rect = fourth_step["atlas_rect"]
            fourth_image = fourth_atlas.crop((rect["x"], rect["y"],
                                               rect["x"] + rect["width"],
                                               rect["y"] + rect["height"]))
            corrected = Image.new("RGBA", record["source_image"].size, (0, 0, 0, 0))
            for subtable in X_LAYER_ORDER:
                corrected.alpha_composite(record["layers"][subtable])
            comparison_rows.append({
                "label": f"0x{animation_id:02X} step {int(step['step']):02d} frame {frame_id}",
                "original": record["source_image"],
                "fourth": fourth_image,
                "corrected": corrected,
            })
        mapping_animations[f"0x{animation_id:02X}"] = rows

    mapping = {
        "character": "X",
        "variant": "normal",
        "asset_format": "libdragon layered sprites",
        "source_animation_table": "D_80119DF0[144]",
        "layer_order": list(X_LAYER_ORDER),
        "component_names": {str(subtable): X_LAYER_NAMES[subtable] for subtable in X_LAYER_ORDER},
        "palette_mapping": {"base": X_LAYER_CLUTS["base"]},
        "animations": mapping_animations,
        "comparison_contact_sheet": "assets/X/Normal X/wall/normal_wall_comparison.png",
        "source": "output/full_game_extraction/character_resources/x/normal",
        "validation": {
            "unique_frames": sorted(frame_records),
            "component_reassembly": "byte-identical to extracted Normal X full frames",
            "all_components_clut": "0x7843",
        },
    }
    write_json(asset_root / "layered_wall_animation_mapping.json", mapping)
    write_comparison(comparison_rows, asset_root / "normal_wall_comparison.png")
    print(f"packaged {len(frame_records)} Normal X wall frames")
    print(f"wrote {asset_root / 'layered_wall_animation_mapping.json'}")
    print(f"wrote {asset_root / 'normal_wall_comparison.png'}")


if __name__ == "__main__":
    main()
