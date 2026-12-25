#!/usr/bin/env python3
"""Pack the audited PS1 wall animations into runtime-ready assets.

This is a packaging/validation frontend only.  It consumes the completed
profile-driven extraction under output/full_game_extraction and delegates X
atlas packing to build_x_sprite_atlas.py.  It does not decode archives or
alter gameplay/runtime source.
"""

from __future__ import annotations

import argparse
import json
import math
import shutil
import subprocess
import sys
import tempfile
from collections import OrderedDict
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
EXTRACTION = ROOT / "output/full_game_extraction/character_resources"
MKSPRITE = Path("/opt/libdragon/bin/mksprite")
X_IDS = (0x0D, 0x0E, 0x0F, 0x7D, 0x7E, 0x7F)
ZERO_IDS = (0x0D, 0x0E, 0x0F, 0x5E)
ZERO_EFFECT_ID = 0x76
X_LAYER_ORDER = (8, 5, 7, 6)
X_LAYER_NAMES = {8: "legs", 5: "head", 7: "hands_arms", 6: "torso"}
X_LAYER_CLUTS = {"base": "0x7843", "alternate_arm_weapon": "0x7844"}


def write_json(path: Path, value: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + "\n")


def copy_image(source: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


def make_sprite(png: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="wall-mksprite-") as temporary:
        subprocess.run([str(MKSPRITE), "-o", temporary, str(png)], check=True)
        candidates = sorted(Path(temporary).glob("*.sprite"))
        if len(candidates) != 1:
            raise RuntimeError(f"mksprite did not produce one sprite for {png}: {candidates}")
        shutil.copy2(candidates[0], destination)


def rgba(path: Path) -> Image.Image:
    image = Image.open(path).convert("RGBA")
    alpha = set(image.getchannel("A").getdata())
    if not alpha.issubset({0, 255}):
        raise ValueError(f"{path}: alpha is not binary: {sorted(alpha)}")
    if 0 not in alpha:
        raise ValueError(f"{path}: assembled sprite has no transparent pixels")
    return image


def source_x_frame(profile_root: Path, step: dict[str, Any]) -> tuple[Path, Path]:
    frame_id = int(step["frame_id"])
    frame_dir = profile_root / "frames" / f"frame_{frame_id:03d}"
    frame_png = profile_root / step["frame_png"]
    frame_json = frame_dir / f"frame_{frame_id}.json"
    if not frame_png.is_file() or not frame_json.is_file():
        raise FileNotFoundError(f"missing X audited frame {frame_id}: {frame_png} / {frame_json}")
    return frame_png, frame_json


def source_zero_frame(resource: int, frame_id: int) -> tuple[Path, Path]:
    frame_root = EXTRACTION / "zero/sprites/assembled_frames" / f"resource_{resource}"
    png = frame_root / f"frame_{frame_id:03d}.png"
    metadata = frame_root / f"frame_{frame_id:03d}.json"
    if not png.is_file() or not metadata.is_file():
        raise FileNotFoundError(f"missing Zero audited frame {resource}:{frame_id}: {png}")
    return png, metadata


def read_x_sequences(profile: str) -> list[dict[str, Any]]:
    report_path = EXTRACTION / f"x/{profile}/coverage_report.json"
    report = json.loads(report_path.read_text())
    return [item for item in report["animations"] if int(item["animation_id"]) in X_IDS]


def read_zero_sequences() -> tuple[list[dict[str, Any]], dict[str, Any]]:
    inventory_path = EXTRACTION / "zero/animations/animation_inventory_with_render_mapping.json"
    inventory = json.loads(inventory_path.read_text())
    selected = [item for item in inventory if int(item["animation_id"]) in ZERO_IDS]
    effect = next(item for item in inventory if int(item["animation_id"]) == ZERO_EFFECT_ID)
    return selected, effect


def create_x_source_sequences(profile: str, sequences_root: Path) -> list[dict[str, Any]]:
    profile_root = EXTRACTION / f"x/{profile}"
    sequences = read_x_sequences(profile)
    for sequence in sequences:
        sequence_dir = sequences_root / f"animation_{int(sequence['animation_id']):02x}"
        steps = []
        for source_step in sequence["steps"]:
            step = int(source_step["step"])
            frame_png, frame_json = source_x_frame(profile_root, source_step)
            step_dir = sequence_dir / f"step_{step:02d}"
            copy_image(frame_png, step_dir / "frame.png")
            shutil.copy2(frame_json, step_dir / "frame.json")
            steps.append({
                "step": step,
                "duration": int(source_step["duration"]),
                "event": int(source_step["event"]),
                "relative_step": int(source_step["relative_step"]),
                "frame": int(source_step["frame_id"]),
                "assembled_png": f"step_{step:02d}/frame.png",
                "frame_json": f"step_{step:02d}/frame.json",
            })
        write_json(sequence_dir / "sequence_manifest.json", {
            "animation_id": f"0x{int(sequence['animation_id']):02X}",
            "step_count": len(steps),
            "source_profile": profile,
            "steps": steps,
        })

    manifest = {
        "source": f"output/full_game_extraction/character_resources/x/{profile}",
        "source_animation_table": "D_80119DF0[144]",
        "profile": profile,
        "sequences": [
            {
                "name": f"animation_{int(sequence['animation_id']):02x}",
                "animation_id": f"0x{int(sequence['animation_id']):02X}",
                "folder": f"animation_{int(sequence['animation_id']):02x}",
                "step_count": len(sequence["steps"]),
            }
            for sequence in sequences
        ],
    }
    write_json(sequences_root / "manifest.json", manifest)
    return sequences


def run_x_atlas(sequences_root: Path, atlas_root: Path) -> dict[str, Any]:
    atlas_root.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([
        sys.executable,
        str(TOOLS / "build_x_sprite_atlas.py"),
        "--input-dir", str(sequences_root),
        "--out-dir", str(atlas_root),
        "--cell-width", "80",
        "--cell-height", "80",
    ], check=True, cwd=ROOT)
    atlas_json = json.loads((atlas_root / "x_sprite_atlas.json").read_text())
    atlas_image = rgba(atlas_root / "x_sprite_atlas.png")
    return {"metadata": atlas_json, "image": atlas_image}


def make_atlas_contact_sheets(
    atlas_root: Path,
    asset_root: Path,
    atlas_data: dict[str, Any],
    title_prefix: str,
) -> dict[str, str]:
    atlas = atlas_data["image"]
    entries = atlas_data["metadata"]["entries"]
    by_animation: OrderedDict[str, list[dict[str, Any]]] = OrderedDict()
    for entry in entries:
        by_animation.setdefault(entry["animation_id"], []).append(entry)
    contact_paths = {}
    for animation_id, rows in by_animation.items():
        cols, cell_w, cell_h = 4, 156, 118
        sheet = Image.new("RGBA", (cols * cell_w, math.ceil(len(rows) / cols) * cell_h), (38, 40, 48, 255))
        draw = ImageDraw.Draw(sheet)
        for index, entry in enumerate(rows):
            x, y = (index % cols) * cell_w, (index // cols) * cell_h
            rect = entry["atlas_rect"]
            pose = atlas.crop((rect["x"], rect["y"], rect["x"] + rect["width"], rect["y"] + rect["height"]))
            scale = min(136 / pose.width, 78 / pose.height)
            thumb = pose.resize((max(1, round(pose.width * scale)), max(1, round(pose.height * scale))), Image.Resampling.NEAREST)
            draw.text((x + 5, y + 4), f"{animation_id} s{entry['step']:02d} f{entry['frame_id']}", fill="white")
            draw.text((x + 5, y + 20), f"dur {entry['duration']} evt {entry['event']}", fill=(220, 220, 220))
            sheet.alpha_composite(thumb, (x + (cell_w - thumb.width) // 2, y + 34))
        path = asset_root / "contact_sheets" / f"{title_prefix}_{animation_id[2:].lower()}.png"
        path.parent.mkdir(parents=True, exist_ok=True)
        sheet.convert("RGB").save(path)
        contact_paths[animation_id] = str(path)
    return contact_paths


def validate_x_atlas(atlas_data: dict[str, Any], expected: list[dict[str, Any]], profile: str,
                     sequences_root: Path) -> dict[str, Any]:
    metadata = atlas_data["metadata"]
    entries = metadata["entries"]
    expected_steps = [step for sequence in expected for step in sequence["steps"]]
    if len(entries) != len(expected_steps):
        raise ValueError(f"{profile}: atlas has {len(entries)} entries, expected {len(expected_steps)}")
    checked = 0
    for entry, source_step in zip(entries, expected_steps):
        if entry["frame_id"] != int(source_step["frame_id"]):
            raise ValueError(f"{profile}: frame order mismatch at step {entry['step']}")
        bounds = entry["source_canvas_bounds"]
        image = atlas_data["image"].crop((entry["atlas_rect"]["x"], entry["atlas_rect"]["y"],
                                           entry["atlas_rect"]["x"] + entry["atlas_rect"]["width"],
                                           entry["atlas_rect"]["y"] + entry["atlas_rect"]["height"]))
        if image.size != (bounds[2] - bounds[0], bounds[3] - bounds[1]):
            raise ValueError(f"{profile}: atlas dimensions disagree for frame {entry['frame_id']}")
        if entry["origin_offset_in_frame"] != [-bounds[0], -bounds[1]]:
            raise ValueError(f"{profile}: anchor mismatch for frame {entry['frame_id']}")
        frame_json = sequences_root / entry["source_json"]
        if not frame_json.is_file():
            raise ValueError(f"{profile}: missing copied frame metadata {frame_json}")
        frame_meta = json.loads(frame_json.read_text())
        expected_clut = "0x7843"
        for piece in frame_meta["pieces"]:
            actual = int(piece["clut"], 0)
            if profile == "fourth_armor" and int(piece["subtable"]) == 7:
                expected_clut = 0x7844
            else:
                expected_clut = 0x7843
            if actual != expected_clut:
                raise ValueError(f"{profile}: frame {entry['frame_id']} subtable {piece['subtable']} uses 0x{actual:04X}, expected 0x{expected_clut:04X}")
        checked += 1
    return {"entries": checked, "unique_frame_ids": len({item["frame_id"] for item in entries}),
            "atlas_dimensions": metadata["atlas_dimensions"]}


def build_x_runtime(profile: str, asset_dir: Path, filesystem_dir: Path, work_root: Path) -> dict[str, Any]:
    sequences_root = work_root / f"{profile}_sequences"
    atlas_root = work_root / f"{profile}_atlas"
    sequences = create_x_source_sequences(profile, sequences_root)
    atlas_data = run_x_atlas(sequences_root, atlas_root)
    validation = validate_x_atlas(atlas_data, sequences, profile, sequences_root)

    asset_dir.mkdir(parents=True, exist_ok=True)
    copy_image(atlas_root / "x_sprite_atlas.png", asset_dir / "x_wall_atlas.png")
    shutil.copy2(atlas_root / "x_sprite_atlas.json", asset_dir / "x_wall_atlas.json")
    filesystem_dir.mkdir(parents=True, exist_ok=True)
    runtime_sprite = filesystem_dir / "x_wall_atlas.sprite"
    make_sprite(atlas_root / "x_sprite_atlas.png", runtime_sprite)

    entries = atlas_data["metadata"]["entries"]
    animations: OrderedDict[str, list[dict[str, Any]]] = OrderedDict()
    for entry in entries:
        animations.setdefault(entry["animation_id"], []).append({
            "step": entry["step"],
            "duration": entry["duration"],
            "event": entry["event"],
            "relative_step": entry["relative_step"],
            "frame_id": entry["frame_id"],
            "atlas_rect": entry["atlas_rect"],
            "canvas_bounds": entry["source_canvas_bounds"],
            "anchor_offset": entry["origin_offset_in_frame"],
            "clut": "0x7843",
        })
    contact = make_atlas_contact_sheets(atlas_root, asset_dir, atlas_data, profile)
    mapping = {
        "character": "X",
        "variant": profile,
        "asset_format": "libdragon sprite atlas",
        "asset": f"rom:/X/{'Fourth Armor/' if profile == 'fourth_armor' else ''}wall/x_wall_atlas.sprite",
        "atlas": {"width": atlas_data["image"].width, "height": atlas_data["image"].height,
                  "cell_dimensions": atlas_data["metadata"]["cell_dimensions"]},
        "source_animation_table": "D_80119DF0[144]",
        "arm_type": 2 if profile == "fourth_armor" else 0,
        "palette_mapping": X_LAYER_CLUTS if profile == "fourth_armor" else {"base": "0x7843"},
        "draw_order_subtables": list(X_LAYER_ORDER),
        "animations": animations,
        "contact_sheets": {key: str(Path(value).relative_to(asset_dir.parent)) for key, value in contact.items()},
        "validation": validation,
    }
    write_json(asset_dir / "wall_animation_mapping.json", mapping)
    return {"profile": profile, "asset_dir": asset_dir, "filesystem_dir": filesystem_dir,
            "mapping": mapping, "atlas_data": atlas_data, "validation": validation,
            "runtime_sprite": runtime_sprite, "contact": contact}


def frame_piece_path(frame_json: Path, frame_id: int, piece: dict[str, Any]) -> Path:
    return frame_json.parent / (
        f"frame_{frame_id}_piece_{int(piece['draw_order']):02d}_"
        f"sub{int(piece['subtable'])}_tile{int(piece['tile_index'])}.png"
    )


def build_fourth_layers(sequences: list[dict[str, Any]], asset_layer_root: Path,
                        filesystem_layer_root: Path) -> tuple[dict[str, Any], dict[str, str]]:
    source_root = EXTRACTION / "x/fourth_armor"
    animation_records: OrderedDict[str, list[dict[str, Any]]] = OrderedDict()
    contact_paths: dict[str, str] = {}
    contact_root = asset_layer_root.parent.parent / "animation_sheets" / "wall"
    for sequence in sequences:
        animation_id = int(sequence["animation_id"])
        sequence_root = asset_layer_root / f"animation_{animation_id:02x}"
        sequence_rows = []
        assembled_contact: list[tuple[str, Image.Image, int, int]] = []
        for source_step in sequence["steps"]:
            step_number = int(source_step["step"])
            frame_id = int(source_step["frame_id"])
            frame_png, frame_json = source_x_frame(source_root, source_step)
            frame_meta = json.loads(frame_json.read_text())
            if frame_meta.get("draw_order_subtables") != list(X_LAYER_ORDER):
                raise ValueError(f"Fourth Armor frame {frame_id}: draw order changed")
            source_image = rgba(frame_png)
            left, top, right, bottom = map(int, frame_meta["canvas_bounds"])
            layers = {sub: Image.new("RGBA", source_image.size, (0, 0, 0, 0)) for sub in X_LAYER_ORDER}
            for piece in sorted(frame_meta["pieces"], key=lambda row: int(row["draw_order"])):
                subtable = int(piece["subtable"])
                if subtable not in layers:
                    raise ValueError(f"Fourth Armor frame {frame_id}: unexpected subtable {subtable}")
                expected_clut = 0x7844 if subtable == 7 else 0x7843
                if int(piece["clut"], 0) != expected_clut:
                    raise ValueError(f"Fourth Armor frame {frame_id}: subtable {subtable} CLUT {piece['clut']} != 0x{expected_clut:04X}")
                piece_path = frame_piece_path(frame_json, frame_id, piece)
                piece_image = rgba(piece_path)
                if piece.get("texture_horizontal_flip"):
                    piece_image = piece_image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                destination = (int(piece["screen_relative_x"]) - left, int(piece["screen_relative_y"]) - top)
                layers[subtable].alpha_composite(piece_image, destination)
            combined = Image.new("RGBA", source_image.size, (0, 0, 0, 0))
            for subtable in X_LAYER_ORDER:
                combined.alpha_composite(layers[subtable])
            if combined.tobytes() != source_image.tobytes():
                raise ValueError(f"Fourth Armor frame {frame_id}: layer reassembly differs from source")

            pose_root = sequence_root / "poses" / f"step_{step_number:02d}_frame_{frame_id:03d}"
            (pose_root / "layers").mkdir(parents=True, exist_ok=True)
            (pose_root / "components").mkdir(parents=True, exist_ok=True)
            combined.save(pose_root / "assembled.png")
            layer_records = {}
            runtime_frame_root = filesystem_layer_root / f"frame_{frame_id:03d}"
            for subtable in X_LAYER_ORDER:
                name = X_LAYER_NAMES[subtable]
                layer_png = pose_root / "layers" / f"{name}.png"
                layers[subtable].save(layer_png)
                runtime_sprite = runtime_frame_root / f"{name}.sprite"
                if not runtime_sprite.is_file():
                    temp_png = pose_root / f"{name}_runtime.png"
                    layers[subtable].save(temp_png)
                    make_sprite(temp_png, runtime_sprite)
                layer_records[name] = {
                    "subtable": subtable,
                    "png": str(layer_png.relative_to(asset_layer_root.parent.parent)),
                    "sprite": f"rom:/X/Fourth Armor/wall_layers/frame_{frame_id:03d}/{name}.sprite",
                    "clut": X_LAYER_CLUTS["alternate_arm_weapon"] if subtable == 7 else X_LAYER_CLUTS["base"],
                    "canvas_bounds": [left, top, right, bottom],
                }
            pose_manifest = {
                "animation_id": animation_id,
                "animation_id_hex": f"0x{animation_id:02X}",
                "step": step_number,
                "frame_id": frame_id,
                "duration": int(source_step["duration"]),
                "event": int(source_step["event"]),
                "relative_step": int(source_step["relative_step"]),
                "facing": frame_meta.get("facing", "left"),
                "shared_origin": frame_meta.get("shared_origin", [0, 0]),
                "canvas_bounds": [left, top, right, bottom],
                "anchor_offset": [-left, -top],
                "layer_order": list(X_LAYER_ORDER),
                "palette": {"base_clut": "0x7843", "alternate_arm_weapon_clut": "0x7844", "arm_palette_mode": frame_meta.get("arm_palette_mode")},
                "source_frame_json": str(frame_json.relative_to(ROOT)),
                "layers": layer_records,
            }
            write_json(pose_root / "manifest.json", pose_manifest)
            sequence_rows.append(pose_manifest)
            assembled_contact.append((f"0x{animation_id:02X} s{step_number:02d} f{frame_id}", combined, int(source_step["duration"]), int(source_step["event"])))
        sequence_manifest = {
            "animation_id": animation_id,
            "animation_id_hex": f"0x{animation_id:02X}",
            "category": "Wall",
            "source_table": sequence.get("source_table"),
            "layer_order": list(X_LAYER_ORDER),
            "palette": {"base_clut": "0x7843", "alternate_arm_weapon_clut": "0x7844"},
            "steps": sequence_rows,
        }
        write_json(sequence_root / "sequence.json", sequence_manifest)
        contact_path = contact_root / f"animation_{animation_id:02x}.png"
        write_contact_sheet(assembled_contact, contact_path)
        contact_paths[f"0x{animation_id:02X}"] = str(contact_path)
        animation_records[f"0x{animation_id:02X}"] = sequence_rows
    return {"layer_order": list(X_LAYER_ORDER), "palette": X_LAYER_CLUTS, "animations": animation_records}, contact_paths


def write_contact_sheet(entries: list[tuple[str, Image.Image, int, int]], path: Path) -> None:
    cols, cell_w, cell_h = 4, 160, 126
    sheet = Image.new("RGBA", (cols * cell_w, max(1, math.ceil(len(entries) / cols)) * cell_h), (38, 40, 48, 255))
    draw = ImageDraw.Draw(sheet)
    for index, (label, image, duration, event) in enumerate(entries):
        x, y = (index % cols) * cell_w, (index // cols) * cell_h
        scale = min(142 / image.width, 80 / image.height)
        thumb = image.resize((max(1, round(image.width * scale)), max(1, round(image.height * scale))), Image.Resampling.NEAREST)
        draw.text((x + 5, y + 4), label, fill="white")
        draw.text((x + 5, y + 20), f"dur {duration} evt {event}", fill=(220, 220, 220))
        sheet.alpha_composite(thumb, (x + (cell_w - thumb.width) // 2, y + 36))
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet.convert("RGB").save(path)


def update_fourth_manifest(layer_manifest: dict[str, Any], contact_paths: dict[str, str], sequences: list[dict[str, Any]]) -> None:
    manifest_path = ROOT / "assets/Fourth Armor/normal_x_layered_animation_sheets/manifests/manifest.json"
    existing = json.loads(manifest_path.read_text())
    selected = existing.setdefault("selection", {})
    selected["animation_ids"] = sorted(set(selected.get("animation_ids", [])) | {int(s["animation_id"]) for s in sequences})
    selected["frame_ids"] = sorted(set(selected.get("frame_ids", [])) | {int(step["frame_id"]) for s in sequences for step in s["steps"]})
    selected.setdefault("wall_animation_ids", [int(s["animation_id"]) for s in sequences])
    existing_animation_ids = {int(item["animation_id"]) for item in existing.get("animations", [])}
    for sequence in sequences:
        animation_id = int(sequence["animation_id"])
        if animation_id in existing_animation_ids:
            continue
        existing.setdefault("animations", []).append({
            "animation_id": animation_id,
            "animation_id_hex": f"0x{animation_id:02X}",
            "source_table": sequence.get("source_table"),
            "classification": {"category": "Wall", "evidence_status": "source-audited"},
            "steps": [
                {"step": int(step["step"]), "duration": int(step["duration"]),
                 "event": int(step["event"]), "relative_step": int(step["relative_step"]),
                 "frame_id": int(step["frame_id"]),
                 "manifest": f"layered/wall/animation_{animation_id:02x}/poses/step_{int(step['step']):02d}_frame_{int(step['frame_id']):03d}/manifest.json"}
                for step in sequence["steps"]
            ],
        })
    existing.setdefault("wall_sequences", {
        "source": "output/full_game_extraction/character_resources/x/fourth_armor",
        "layer_order": list(X_LAYER_ORDER),
        "palette": X_LAYER_CLUTS,
        "animations": [
            {"animation_id": int(sequence["animation_id"]), "animation_id_hex": f"0x{int(sequence['animation_id']):02X}",
             "sequence": f"layered/wall/animation_{int(sequence['animation_id']):02x}/sequence.json",
             "contact_sheet": str(Path(contact_paths[f"0x{int(sequence['animation_id']):02X}"]).relative_to(manifest_path.parent.parent))}
            for sequence in sequences
        ],
    })
    existing["wall_sequences"]["animations"] = [
        {"animation_id": int(sequence["animation_id"]), "animation_id_hex": f"0x{int(sequence['animation_id']):02X}",
         "sequence": f"layered/wall/animation_{int(sequence['animation_id']):02x}/sequence.json",
         "contact_sheet": str(Path(contact_paths[f"0x{int(sequence['animation_id']):02X}"]).relative_to(manifest_path.parent.parent))}
        for sequence in sequences
    ]
    write_json(manifest_path, existing)


def build_zero_runtime(asset_root: Path, filesystem_root: Path) -> dict[str, Any]:
    sequences, effect = read_zero_sequences()
    selected_sequences = sequences + [effect]
    asset_root.mkdir(parents=True, exist_ok=True)
    filesystem_root.mkdir(parents=True, exist_ok=True)
    frame_records: dict[tuple[int, int], dict[str, Any]] = {}
    contact_paths: dict[str, str] = {}

    def package_frame(resource: int, frame_id: int, effect_frame: bool = False) -> dict[str, Any]:
        key = (resource, frame_id)
        if key in frame_records:
            return frame_records[key]
        source_png, source_json = source_zero_frame(resource, frame_id)
        metadata = json.loads(source_json.read_text())
        if metadata.get("status") != "resolved":
            raise ValueError(f"Zero frame {resource}:{frame_id} is not resolved")
        cluts = {piece.get("clut", "").upper() for piece in metadata.get("pieces", [])}
        if cluts != {"0X7800"}:
            raise ValueError(f"Zero frame {resource}:{frame_id} CLUTs are {cluts}, expected 0x7800")
        image = rgba(source_png)
        bounds = list(metadata["canvas_bounds"])
        if image.size != (bounds[2] - bounds[0], bounds[3] - bounds[1]):
            raise ValueError(f"Zero frame {resource}:{frame_id}: dimensions disagree with anchor bounds")
        area = "wall_effects" if effect_frame else "wall"
        asset_png = asset_root.parent / area / "frames" / f"resource_{resource}" / f"frame_{frame_id:03d}.png"
        copy_image(source_png, asset_png)
        runtime_sprite = filesystem_root / ("wall_effects" if effect_frame else "wall") / f"resource_{resource}" / f"frame_{frame_id:03d}.sprite"
        make_sprite(asset_png, runtime_sprite)
        record = {
            "resource": resource,
            "frame_subtable": int(metadata.get("frame_subtable", 0)),
            "frame_id": frame_id,
            "png": str(asset_png.relative_to(ROOT)),
            "sprite": f"rom:/Zero/{'wall_effects' if effect_frame else 'wall'}/resource_{resource}/frame_{frame_id:03d}.sprite",
            "dimensions": list(image.size),
            "canvas_bounds": bounds,
            "anchor_offset": [-bounds[0], -bounds[1]],
            "clut": "0x7800",
            "piece_count": len(metadata.get("pieces", [])),
        }
        frame_records[key] = record
        return record

    mapping_animations = OrderedDict()
    for sequence in sequences:
        animation_id = int(sequence["animation_id"])
        rows = []
        for step in sequence["steps"]:
            resource = int(step["graphics_resource"])
            # 0x5E is the wall-slash player body. Its separate saber object
            # is packaged below from weapon animation 0x76.
            record = package_frame(resource, int(step["frame_id"]), effect_frame=False)
            rows.append({**{key: int(step[key]) for key in ("step", "duration", "event", "relative_step", "frame_id")}, "asset": record})
        mapping_animations[f"0x{animation_id:02X}"] = rows
        entries = [(f"0x{animation_id:02X} s{int(s['step']):02d} f{int(s['frame_id'])}", rgba(Path(s["asset"]["png"])), int(s["duration"]), int(s["event"])) for s in rows]
        contact_path = asset_root / "contact_sheets" / f"animation_{animation_id:02x}.png"
        write_contact_sheet(entries, contact_path)
        contact_paths[f"0x{animation_id:02X}"] = str(contact_path)

    effect_rows = []
    for step in effect["steps"]:
        record = package_frame(int(step["graphics_resource"]), int(step["frame_id"]), effect_frame=True)
        effect_rows.append({**{key: int(step[key]) for key in ("step", "duration", "event", "relative_step", "frame_id")}, "asset": record})
    effect_contact = asset_root / "contact_sheets" / "saber_effect_animation_76.png"
    write_contact_sheet([(f"0x76 s{int(s['step']):02d} f{int(s['frame_id'])}", rgba(Path(s["asset"]["png"])), int(s["duration"]), int(s["event"])) for s in effect_rows], effect_contact)
    contact_paths["0x76"] = str(effect_contact)

    mapping = {
        "character": "Zero",
        "source_animation_table": "D_8011AFF0[144]",
        "clut": "0x7800",
        "selector_source": "D_8011AF60[0x90]",
        "animations": mapping_animations,
        "saber_effect": {
            "required_by": {"animation": "0x5E", "trigger_step": 1, "trigger_event": -128, "saber_object_id": "0x1F"},
            "weapon_animation_id": "0x76",
            "source_graphics_resource": 1,
            "source_frame_subtable": 5,
            "clut": "0x7800",
            "steps": effect_rows,
        },
        "contact_sheets": {key: str(Path(value).relative_to(asset_root.parent)) for key, value in contact_paths.items()},
    }
    write_json(asset_root / "wall_animation_mapping.json", mapping)
    return {"mapping": mapping, "frame_records": frame_records, "contact": contact_paths}


def calculate_storage(results: dict[str, Any]) -> dict[str, Any]:
    runtime_files: list[Path] = []
    for root in (ROOT / "filesystem/X/wall", ROOT / "filesystem/X/Fourth Armor/wall", ROOT / "filesystem/X/Fourth Armor/wall_layers", ROOT / "filesystem/Zero/wall", ROOT / "filesystem/Zero/wall_effects"):
        if root.is_dir():
            runtime_files.extend(path for path in root.rglob("*.sprite") if path.is_file())
    rom_bytes = sum(path.stat().st_size for path in runtime_files)
    raw: dict[str, int] = {}
    for key, item in results["x"].items():
        raw[key] = int(item["atlas_data"]["image"].width * item["atlas_data"]["image"].height * 4)
    fourth_layers = 0
    for path in (ROOT / "assets/Fourth Armor/normal_x_layered_animation_sheets/layered/wall").rglob("layers/*.png"):
        with Image.open(path) as image:
            fourth_layers += image.width * image.height * 4
    raw["fourth_armor_unique_layer_textures"] = fourth_layers
    zero_raw = 0
    for record in [*results["zero"]["frame_records"].values()]:
        zero_raw += record["dimensions"][0] * record["dimensions"][1] * 4
    raw["zero_unique_wall_body_and_effect_textures"] = zero_raw
    return {"runtime_sprite_file_count": len(runtime_files), "runtime_sprite_storage_bytes": rom_bytes,
            "runtime_sprite_storage_kib": round(rom_bytes / 1024, 2),
            "estimated_decoded_texture_memory_bytes": raw,
            "estimated_decoded_texture_memory_kib": {key: round(value / 1024, 2) for key, value in raw.items()},
            "memory_note": "Decoded RGBA32 upper-bound estimate; libdragon texture format/compression and allocator overhead are not included."}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--force", action="store_true", help="replace only the generated wall-asset directories")
    args = parser.parse_args()
    if not MKSPRITE.is_file():
        raise SystemExit(f"missing libdragon mksprite: {MKSPRITE}")
    generated_roots = [
        ROOT / "output/wall_animation_runtime",
        ROOT / "assets/X/Normal X/wall",
        ROOT / "assets/X/Fourth Armor/wall",
        ROOT / "assets/zero/wall",
        ROOT / "assets/zero/wall_effects",
        ROOT / "filesystem/X/wall",
        ROOT / "filesystem/X/Fourth Armor/wall",
        ROOT / "filesystem/X/Fourth Armor/wall_layers",
        ROOT / "filesystem/Zero/wall",
        ROOT / "filesystem/Zero/wall_effects",
    ]
    if not args.force and any(path.exists() for path in generated_roots):
        raise SystemExit("generated wall-asset output exists; use --force to replace only those explicit directories")
    if args.force:
        for path in generated_roots:
            if path.exists():
                shutil.rmtree(path)
    work_root = ROOT / "output/wall_animation_runtime"
    work_root.mkdir(parents=True, exist_ok=True)

    normal = build_x_runtime("normal", ROOT / "assets/X/Normal X/wall", ROOT / "filesystem/X/wall", work_root)
    fourth = build_x_runtime("fourth_armor", ROOT / "assets/X/Fourth Armor/wall", ROOT / "filesystem/X/Fourth Armor/wall", work_root)
    fourth_sequences = read_x_sequences("fourth_armor")
    layer_data, layer_contacts = build_fourth_layers(
        fourth_sequences,
        ROOT / "assets/Fourth Armor/normal_x_layered_animation_sheets/layered/wall",
        ROOT / "filesystem/X/Fourth Armor/wall_layers",
    )
    update_fourth_manifest(layer_data, layer_contacts, fourth_sequences)
    layered_mapping = {
        "character": "X",
        "variant": "fourth_armor",
        "asset_format": "libdragon layered sprites",
        "source_animation_table": "D_80119DF0[144]",
        "layer_order": list(X_LAYER_ORDER),
        "palette_mapping": X_LAYER_CLUTS,
        "animations": {
            animation_id: [
                {
                    "step": pose["step"],
                    "duration": pose["duration"],
                    "event": pose["event"],
                    "relative_step": pose["relative_step"],
                    "frame_id": pose["frame_id"],
                    "canvas_bounds": pose["canvas_bounds"],
                    "anchor_offset": pose["anchor_offset"],
                    "layers": {name: item["sprite"] for name, item in pose["layers"].items()},
                }
                for pose in poses
            ]
            for animation_id, poses in layer_data["animations"].items()
        },
        "manifest": "assets/Fourth Armor/normal_x_layered_animation_sheets/manifests/manifest.json",
    }
    write_json(ROOT / "assets/X/Fourth Armor/wall/layered_wall_animation_mapping.json", layered_mapping)
    fourth["mapping"]["layered_mapping"] = "assets/X/Fourth Armor/wall/layered_wall_animation_mapping.json"
    write_json(ROOT / "assets/X/Fourth Armor/wall/wall_animation_mapping.json", fourth["mapping"])
    zero = build_zero_runtime(ROOT / "assets/zero/wall", ROOT / "filesystem/Zero")

    results = {"x": {"normal": normal, "fourth_armor": fourth}, "zero": zero}
    storage = calculate_storage(results)
    report = {
        "generator": "tools/build_wall_animation_assets.py",
        "source": "completed output/full_game_extraction character profiles",
        "gameplay_code_modified": False,
        "rom_built": False,
        "emulator_launched": False,
        "normal_x": normal["validation"],
        "fourth_armor_x": {**fourth["validation"], "layer_order": list(X_LAYER_ORDER), "layer_palette": X_LAYER_CLUTS,
                           "layer_reassembly": "validated per pose", "layer_contact_sheets": layer_contacts},
        "zero": {"wall_animation_ids": [f"0x{x:02X}" for x in ZERO_IDS], "saber_effect_animation": "0x76",
                 "unique_frame_records": len(zero["frame_records"]), "separate_effect_required": True},
        "storage": storage,
    }
    write_json(work_root / "wall_animation_build_report.json", report)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
