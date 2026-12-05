#!/usr/bin/env python3
"""Pack the new Fourth Armor poses into the existing 88-step runtime layout."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
SHEETS = ROOT / "assets/Fourth Armor/libdragon_ready/png"
OUT = ROOT / "output/fourth_armor_new_atlas"
CELL = 72
COLS = 7
ATLAS_W = CELL * COLS

# (left, top, right, bottom) bounds of the connected character pixels in the
# processed source sheets. These are source-pixel crops; the source sheets are
# never modified. Sheet labels, asterisks, and other non-character marks are
# outside these bounds.
POSE_BOUNDS = {
    "idle_standard": [("idle.png", r) for r in [
        (0, 11, 32, 56), (46, 12, 81, 56), (95, 11, 130, 56),
        (144, 10, 179, 56), (195, 11, 230, 56), (244, 12, 279, 56),
        (293, 12, 328, 56), (342, 12, 377, 56), (391, 11, 426, 56),
        (440, 10, 475, 56), (501, 12, 534, 56),
    ]],
    "idle_low_hp": [("idle.png", r) for r in [
        (559, 11, 592, 56), (617, 10, 650, 56), (675, 12, 708, 56),
        (733, 11, 766, 56), (791, 10, 824, 56),
    ]],
    "walking": [("walking.png", r) for r in [
        (3, 6, 36, 51), (53, 5, 84, 51), (87, 4, 119, 50),
        (125, 5, 165, 49), (174, 6, 222, 49), (238, 7, 286, 50),
        (291, 6, 330, 50), (338, 5, 368, 50), (379, 4, 406, 50),
        (410, 4, 445, 49), (449, 5, 489, 50), (496, 6, 538, 50),
        (555, 7, 597, 51), (616, 6, 654, 51),
        (661, 5, 694, 51), (704, 4, 732, 51),
    ]],
    "dash": [("dash.png", r) for r in [
        (0, 7, 33, 49), (41, 12, 88, 50), (94, 19, 147, 50),
        (151, 19, 204, 50), (208, 19, 265, 50), (277, 7, 315, 50),
        (320, 6, 350, 50), (367, 7, 408, 50), (423, 7, 458, 50),
    ]],
    "jump": [("jump.png", r) for r in [
        (4, 34, 31, 82), (50, 27, 74, 78), (93, 27, 119, 80),
        (136, 23, 163, 80), (181, 18, 208, 71), (221, 19, 255, 69),
        (264, 27, 296, 79), (314, 28, 343, 82), (351, 35, 382, 86),
        (394, 35, 424, 82), (435, 37, 468, 80),
    ]],
    "walk_shoot": [("walk shoot.png", r) for r in [
        (0, 5, 44, 50), (56, 4, 102, 50), (105, 3, 152, 49),
        (156, 4, 208, 48), (217, 5, 273, 48),
    ]],
    "shot_59": [("Untitled.png", r) for r in [
        (7, 20, 39, 71), (56, 12, 87, 65), (99, 13, 127, 67),
    ]],
    "shot_5a": [("Untitled 02.png", r) for r in [
        (8, 23, 48, 74), (65, 15, 105, 68), (122, 16, 161, 70),
    ]],
    "shot_5b": [("shooting jump.png", r) for r in [
        (7, 21, 45, 69), (65, 14, 102, 65), (123, 14, 162, 67),
        (171, 10, 211, 67), (224, 5, 263, 58), (280, 6, 322, 56),
        (333, 14, 374, 66),
    ]],
}

# Every existing gameplay step is retained in source order. Multiple steps may
# point to one pose key; that pose is stored once in the atlas and metadata.
STEP_POSES = {
    "idle_standard": [0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 10, 10, 0, 9],
    # Frame 125 is an exact duplicate of frame 124 in the extracted assembly.
    "idle_low_hp": [0, 1, 0, 2, 0, 1, 0, 2, 3, 4, 3, 2, 3, 4, 3, 2],
    # The sheet begins with two near-standing transition poses; the 14-pose
    # gait that matches Normal X starts at supplied pose 2 and ends at pose 15.
    "walking": list(range(2, 16)),
    "jumping": [0, 1, 2, 3],
    "falling": [4, 5, 6, 7],
    # Frames 73 and 71 share extracted graphics; frame 75 uses its own source pose.
    "ground_dash": [0, 1, 2, 3, 3, 4, 9, 4, 4, 9, 4],
    "ground_dash_end": [5, 6, 7, 8, 8],
    "shooting_58": [0, 1, 0, 3, 4],
    "shooting_59": [0, 1, 2],
    "shooting_5a": [0, 1, 0, 1, 2],
    "shooting_5b": [0, 1, 2, 3, 4, 5, 6],
}

# A legacy frame_id identifies one original pose across every sequence. Use
# the first supplied pose associated with each ID unless a specific source
# mapping is required below. Missing IDs deliberately remain transparent.
MISSING_LEGACY_FRAME_IDS: set[int] = set()
MISSING_FRAME_REQUIREMENTS: dict[int, str] = {}
# Reuse one canonical atlas pose wherever extracted legacy frames are identical.
# 0x5A frame 87 is the same as 0x58 frame 87; 0x5B frames 85, 86, and 92 are
# also shared with 0x58. 0x5B frames 88 and 89 have identical RGBA artwork.
SEQUENCE_POSE_OVERRIDES = {
    # Use extracted legacy art for these Buster animation steps. Frame IDs
    # repeat across sequences; mappings are explicit so unrelated sequences
    # such as 0x59 keep their prepared-sheet art.
    ("shooting_58", 0): ("extracted_buster", 85),
    ("shooting_58", 1): ("extracted_buster", 86),
    ("shooting_58", 2): ("extracted_buster", 85),
    ("shooting_58", 3): ("extracted_buster", 87),
    ("shooting_58", 4): ("extracted_buster", 92),
    ("shooting_5a", 0): ("extracted_buster", 85),
    ("shooting_5a", 1): ("extracted_buster", 86),
    ("shooting_5a", 2): ("extracted_buster", 85),
    ("shooting_5a", 3): ("extracted_buster", 87),
    ("shooting_5a", 4): ("extracted_buster", 92),
    ("shooting_5b", 0): ("extracted_buster", 85),
    ("shooting_5b", 1): ("extracted_buster", 86),
    ("shooting_5b", 2): ("extracted_buster", 88),
    ("shooting_5b", 3): ("extracted_buster", 88),
    ("shooting_5b", 4): ("extracted_buster", 90),
    ("shooting_5b", 5): ("extracted_buster", 91),
    ("shooting_5b", 6): ("extracted_buster", 92),
}
EXTRACTED_ART_CANONICAL_FRAME = {89: 88}

SEQUENCES = [
    ("idle_standard", 0, 0x05), ("idle_low_hp", 14, 0x06),
    ("walking", 30, 0x08), ("jumping", 44, 0x0A),
    ("falling", 48, 0x0B), ("ground_dash", 52, 0x10),
    ("ground_dash_end", 63, 0x11), ("shooting_58", 68, 0x58),
    ("shooting_59", 73, 0x59), ("shooting_5a", 76, 0x5A),
    ("shooting_5b", 81, 0x5B),
]


def read_legacy_steps() -> list[dict[str, int]]:
    source_manifest = ROOT / "output/fourth_armor_new_atlas/manifest.json"
    manifest = json.loads(source_manifest.read_text())
    steps = [{
        "duration": step["duration"], "event": step["event"],
        "relative_step": step["relative_step"], "frame_id": step["legacy_frame_id"],
    } for step in manifest["steps"]]
    if len(steps) != 88:
        raise ValueError(f"expected 88 legacy animation steps, found {len(steps)} in {source_manifest}")
    return steps


def legacy_pose_keys(legacy_steps: list[dict[str, int]]) -> dict[int, tuple[str, int]]:
    banks = {"jumping": "jump", "falling": "jump", "ground_dash": "dash",
             "ground_dash_end": "dash", "shooting_58": "walk_shoot",
             "shooting_59": "shot_59", "shooting_5a": "shot_5a",
             "shooting_5b": "shot_5b"}
    result: dict[int, tuple[str, int]] = {}
    for sequence, first, _ in SEQUENCES:
        bank = banks.get(sequence, sequence)
        for offset, pose_index in enumerate(STEP_POSES[sequence]):
            frame_id = legacy_steps[first + offset]["frame_id"]
            result.setdefault(frame_id, (bank, pose_index))

    # These dash poses are present as the first five poses in dash.png.
    result.update({1: ("dash", 0), 3: ("dash", 1), 67: ("dash", 2),
                   69: ("dash", 3), 71: ("dash", 4)})
    # The five available low-HP poses cover every old pose except frame 125.
    result.update({122: ("idle_low_hp", 0), 120: ("idle_low_hp", 1),
                   124: ("idle_low_hp", 2), 123: ("idle_low_hp", 3),
                   121: ("idle_low_hp", 4), 125: ("idle_low_hp", 2)})
    # Standard idle has one supplied blink pose, corresponding to frame 116.
    result.update({0: ("idle_standard", 0), 115: ("idle_standard", 1),
                   119: ("idle_standard", 3), 116: ("idle_standard", 10)})
    # The archive's frame 73 assembly matches frame 71, so reuse its prepared pose.
    result[73] = ("dash", 4)
    result[75] = ("dash", 9)
    # The fourth fall step is the supplied Land pose, matching the original
    # falling sequence's final frame.
    result[47] = ("jump", 7)
    # Shared shooting frame IDs use the first matching source poses from 0x58.
    result.update({85: ("walk_shoot", 0), 86: ("walk_shoot", 1),
                   87: ("walk_shoot", 3), 92: ("walk_shoot", 4)})
    for frame_id in MISSING_LEGACY_FRAME_IDS:
        result.pop(frame_id, None)
    return result


def main() -> None:
    global OUT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", type=Path, default=OUT,
                        help="output directory (must not already contain files)")
    args = parser.parse_args()
    OUT = args.out_dir if args.out_dir.is_absolute() else ROOT / args.out_dir
    OUT = OUT.resolve()
    if not OUT.is_relative_to(ROOT):
        raise SystemExit(f"output directory must be within the project: {OUT}")
    if OUT.exists() and any(OUT.iterdir()):
        raise SystemExit(f"Refusing to overwrite existing output directory: {OUT}")
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "poses").mkdir()

    pose_images: dict[tuple[str, int], Image.Image] = {}
    pose_records: dict[tuple[str, int], dict] = {}
    for key, bounds in POSE_BOUNDS.items():
        for pose_index, (sheet, rect) in enumerate(bounds):
            source = Image.open(SHEETS / sheet).convert("RGBA")
            image = source.crop(rect)
            if image.size[0] > CELL or image.size[1] > CELL:
                raise ValueError(f"{sheet} pose {pose_index} is {image.size}; atlas cell is {CELL}x{CELL}")
            if image.getchannel("A").getbbox() is None:
                raise ValueError(f"{sheet} pose {pose_index} is fully transparent")
            pose_images[(key, pose_index)] = image
            pose_records[(key, pose_index)] = {
                "pose_key": key, "pose_index": pose_index, "source_sheet": sheet,
                "source_rect": list(rect), "dimensions": list(image.size),
            }

    frame75_key = ("dash", 9)
    frame75_png = ROOT / "assets/X/Fourth Armor/ground_dash/dash/step_06/frame_75.png"
    frame75_json = frame75_png.with_suffix(".json")
    frame75_source = json.loads(frame75_json.read_text())
    if frame75_source.get("frame") != 75:
        raise ValueError(f"unexpected extracted frame metadata: {frame75_json}")
    frame75_other = ROOT / "assets/X/Fourth Armor/ground_dash/dash/step_09/frame_75.png"
    if hashlib.sha256(frame75_png.read_bytes()).digest() != hashlib.sha256(frame75_other.read_bytes()).digest():
        raise ValueError("the two extracted frame-75 occurrences are not identical")
    frame75_other_json = json.loads(frame75_other.with_suffix(".json").read_text())
    for field in ("shared_origin", "canvas_bounds", "graphics_words", "tile_count", "pieces"):
        if frame75_source.get(field) != frame75_other_json.get(field):
            raise ValueError(f"the two frame-75 assembly records differ in {field}")
    frame75_canvas = Image.open(frame75_png).convert("RGBA")
    frame75_alpha_bounds = frame75_canvas.getchannel("A").getbbox()
    if frame75_alpha_bounds is None:
        raise ValueError(f"extracted frame 75 is fully transparent: {frame75_png}")
    frame75_image = frame75_canvas.crop(frame75_alpha_bounds)
    if frame75_image.width > CELL or frame75_image.height > CELL:
        raise ValueError(f"extracted frame 75 crop {frame75_image.size} exceeds atlas cell {CELL}x{CELL}")
    pose_images[frame75_key] = frame75_image
    source_origin = frame75_source["shared_origin"]
    source_origin_in_canvas = [-frame75_source["canvas_bounds"][0],
                               -frame75_source["canvas_bounds"][1]]
    pose_records[frame75_key] = {
        "pose_key": "dash", "pose_index": 9,
        "source_sheet": str(frame75_png.relative_to(ROOT)),
        "source_rect": list(frame75_alpha_bounds),
        "dimensions": list(frame75_image.size),
        "source_legacy_frame_id": 75,
        "source_metadata": str(frame75_json.relative_to(ROOT)),
        "source_canvas_size": list(frame75_canvas.size),
        "source_canvas_bounds": frame75_source["canvas_bounds"],
        "source_shared_origin": source_origin,
        "source_alpha_bounds": list(frame75_alpha_bounds),
        "source_origin_in_cropped_image": [
            source_origin_in_canvas[0] - frame75_alpha_bounds[0],
            source_origin_in_canvas[1] - frame75_alpha_bounds[1],
        ],
        "source_png_sha256": hashlib.sha256(frame75_png.read_bytes()).hexdigest(),
    }

    # These legacy frames occur in several animation extractions. Confirm all
    # copies agree, then use one canonical original RGBA canvas per pose.
    extracted_frame_paths = {
        85: ROOT / "assets/X/Fourth Armor/shooting/animation_58/step_00/frame_85.png",
        86: ROOT / "assets/X/Fourth Armor/shooting/animation_58/step_01/frame_86.png",
        87: ROOT / "assets/X/Fourth Armor/shooting/animation_58/step_03/frame_87.png",
        88: ROOT / "assets/X/Fourth Armor/shooting/animation_5b/step_02/frame_88.png",
        89: ROOT / "assets/X/Fourth Armor/shooting/animation_5b/step_03/frame_89.png",
        90: ROOT / "assets/X/Fourth Armor/shooting/animation_5b/step_04/frame_90.png",
        91: ROOT / "assets/X/Fourth Armor/shooting/animation_5b/step_05/frame_91.png",
        92: ROOT / "assets/X/Fourth Armor/shooting/animation_58/step_04/frame_92.png",
    }
    extracted_frame_metadata = {}
    for frame_id, canonical_path in extracted_frame_paths.items():
        canonical_image = Image.open(canonical_path).convert("RGBA")
        canonical_metadata = json.loads(canonical_path.with_suffix(".json").read_text())
        if canonical_image.width > CELL or canonical_image.height > CELL or \
                canonical_metadata.get("frame") != frame_id:
            raise ValueError(f"unexpected extracted frame canvas/metadata: {canonical_path}")
        occurrences = sorted((ROOT / "assets/X/Fourth Armor/shooting").glob(
            f"animation_*/step_*/frame_{frame_id}.png"))
        if not occurrences:
            raise ValueError(f"no extracted occurrences found for frame {frame_id}")
        for occurrence in occurrences:
            occurrence_image = Image.open(occurrence).convert("RGBA")
            occurrence_metadata = json.loads(occurrence.with_suffix(".json").read_text())
            if occurrence_image.tobytes() != canonical_image.tobytes():
                raise ValueError(f"extracted frame {frame_id} copies differ: {occurrence}")
            for field in ("facing", "shared_origin", "canvas_bounds"):
                if occurrence_metadata.get(field) != canonical_metadata.get(field):
                    raise ValueError(f"frame {frame_id} copy differs in {field}: {occurrence}")
        left, top, right, bottom = canonical_metadata["canvas_bounds"]
        alpha_bounds = canonical_image.getchannel("A").getbbox()
        if alpha_bounds is None:
            raise ValueError(f"extracted frame {frame_id} has no visible pixels")
        extracted_frame_metadata[frame_id] = canonical_metadata
        art_frame_id = EXTRACTED_ART_CANONICAL_FRAME.get(frame_id, frame_id)
        if frame_id == art_frame_id:
            key = ("extracted_buster", frame_id)
            pose_images[key] = canonical_image
        else:
            canonical_art = Image.open(extracted_frame_paths[art_frame_id]).convert("RGBA")
            if canonical_image.size != canonical_art.size or \
                    canonical_image.tobytes() != canonical_art.tobytes():
                raise ValueError(f"frame {frame_id} artwork differs from canonical frame {art_frame_id}")
            key = ("extracted_buster", art_frame_id)
        pose_records[key] = {
            "pose_key": key[0], "pose_index": key[1],
            "source_sheet": str(extracted_frame_paths[art_frame_id].relative_to(ROOT)),
            "source_rect": [0, 0, *canonical_image.size],
            "dimensions": list(canonical_image.size),
            "source_legacy_frame_id": art_frame_id,
            "source_metadata": str(extracted_frame_paths[art_frame_id].with_suffix(".json").relative_to(ROOT)),
            "source_canvas_size": list(canonical_image.size),
            "source_canvas_bounds": extracted_frame_metadata[art_frame_id]["canvas_bounds"],
            "source_shared_origin": extracted_frame_metadata[art_frame_id]["shared_origin"],
            "source_alpha_bounds": list(Image.open(extracted_frame_paths[art_frame_id]).convert("RGBA").getchannel("A").getbbox()),
            "source_origin_in_cropped_image": [
                -extracted_frame_metadata[art_frame_id]["canvas_bounds"][0],
                -extracted_frame_metadata[art_frame_id]["canvas_bounds"][1]],
            "source_png_sha256": hashlib.sha256(extracted_frame_paths[art_frame_id].read_bytes()).hexdigest(),
            "preserves_source_canvas": True,
            "mirror_origin_x": (-extracted_frame_metadata[art_frame_id]["canvas_bounds"][0]) * 2 != canonical_image.width,
            "verified_duplicate_count": len(occurrences),
        }

    unique_pose_keys: list[tuple[str, int]] = []
    for sequence, _, _ in SEQUENCES:
        for index, pose_index in enumerate(STEP_POSES[sequence]):
            key = (sequence if sequence in ("idle_standard", "idle_low_hp", "walking", "jumping", "falling", "ground_dash", "ground_dash_end") else sequence, pose_index)
            # Jump/fall and dash/end share their source pose banks.
            bank = {"jumping": "jump", "falling": "jump", "ground_dash": "dash",
                    "ground_dash_end": "dash", "shooting_58": "walk_shoot",
                    "shooting_59": "shot_59", "shooting_5a": "shot_5a",
                    "shooting_5b": "shot_5b"}.get(sequence, sequence)
            key = SEQUENCE_POSE_OVERRIDES.get((sequence, index), (bank, pose_index))
            if key not in pose_images:
                raise ValueError(f"no source pose for {sequence} pose {pose_index}")
            if key not in unique_pose_keys:
                unique_pose_keys.append(key)

    atlas_h = math.ceil(len(unique_pose_keys) / COLS) * CELL
    atlas = Image.new("RGBA", (ATLAS_W, atlas_h), (0, 0, 0, 0))
    atlas_locations = {}
    for i, key in enumerate(unique_pose_keys):
        x, y = (i % COLS) * CELL, (i // COLS) * CELL
        atlas.alpha_composite(pose_images[key], (x, y))
        atlas_locations[key] = (x, y)
        record = pose_records[key]
        pose_origin = record.get("source_origin_in_cropped_image")
        if pose_origin is None:
            pose_origin = [record["dimensions"][0] // 2, record["dimensions"][1]]
        record.update({"atlas_cell": [x, y, CELL, CELL], "atlas_rect": [x, y, *record["dimensions"]],
                       "origin": pose_origin})
        safe = f"{key[0]}_{key[1]:02}.png"
        pose_images[key].save(OUT / "poses" / safe)

    steps = [None] * 88
    legacy_steps = read_legacy_steps()
    frame_pose_keys = legacy_pose_keys(legacy_steps)
    missing_cell = (71, 71)  # transparent padding inside the first atlas cell
    for sequence, first, animation_id in SEQUENCES:
        bank = {"jumping": "jump", "falling": "jump", "ground_dash": "dash",
                "ground_dash_end": "dash", "shooting_58": "walk_shoot",
                "shooting_59": "shot_59", "shooting_5a": "shot_5a",
                "shooting_5b": "shot_5b"}.get(sequence, sequence)
        for index, pose_index in enumerate(STEP_POSES[sequence]):
            legacy = legacy_steps[first + index]
            frame_id = legacy["frame_id"]
            # Shooting IDs are reused by the original game across distinct
            # animation categories. Keep each category on its own supplied
            # Fourth Armor pose sheet instead of aliasing by frame_id.
            if (sequence, index) in SEQUENCE_POSE_OVERRIDES:
                key = SEQUENCE_POSE_OVERRIDES[(sequence, index)]
            elif sequence in ("walking", "shooting_59", "shooting_5a", "shooting_5b"):
                key = (bank, pose_index)
            else:
                key = frame_pose_keys.get(frame_id)
            missing = key is None
            if missing:
                x, y, w, h, ox, oy = *missing_cell, 1, 1, 0, 1
            else:
                x, y = atlas_locations[key]
                w, h = pose_images[key].size
                placement_metadata = extracted_frame_metadata.get(frame_id) \
                    if key[0] == "extracted_buster" else None
                if placement_metadata:
                    source_origin = [-placement_metadata["canvas_bounds"][0],
                                     -placement_metadata["canvas_bounds"][1]]
                else:
                    source_origin = pose_records[key].get("source_origin_in_cropped_image")
                ox, oy = source_origin if source_origin is not None else (w // 2, h)
                if placement_metadata:
                    mirror_origin_x = ox * 2 != w
                else:
                    mirror_origin_x = bool(pose_records[key].get("mirror_origin_x", False))
            steps[first + index] = {
                "global_step": first + index, "sequence": sequence,
                "animation_id": f"0x{animation_id:02X}", "sequence_step": index,
                "legacy_frame_id": frame_id,
                "duration": legacy["duration"],
                "event": legacy["event"],
                "relative_step": legacy["relative_step"],
                "pose_key": None if missing else f"{key[0]}:{key[1]:02}",
                "pose_index": None if missing else key[1],
                "source_sheet": None if missing else pose_records[key]["source_sheet"],
                "source_rect": None if missing else pose_records[key]["source_rect"],
                "atlas_rect": [x, y, w, h], "origin": [ox, oy],
                "mirror_origin_x": bool(mirror_origin_x) if not missing else False,
                "missing_pose": missing,
            }
            if not missing and key[0] == "extracted_buster":
                placement_metadata = extracted_frame_metadata[frame_id]
                placement_path = extracted_frame_paths[frame_id]
                placement_alpha = Image.open(placement_path).convert("RGBA").getchannel("A").getbbox()
                steps[first + index].update({
                    "source_sheet": str(placement_path.relative_to(ROOT)),
                    "source_metadata": str(placement_path.with_suffix(".json").relative_to(ROOT)),
                    "source_canvas_size": list(Image.open(placement_path).size),
                    "source_canvas_bounds": placement_metadata["canvas_bounds"],
                    "source_shared_origin": placement_metadata["shared_origin"],
                    "source_alpha_bounds": list(placement_alpha),
                    "source_origin_in_cropped_image": [-placement_metadata["canvas_bounds"][0],
                                                        -placement_metadata["canvas_bounds"][1]],
                })
            elif not missing and "source_canvas_bounds" in pose_records[key]:
                steps[first + index].update({
                    "source_canvas_size": pose_records[key]["source_canvas_size"],
                    "source_canvas_bounds": pose_records[key]["source_canvas_bounds"],
                    "source_shared_origin": pose_records[key]["source_shared_origin"],
                    "source_alpha_bounds": pose_records[key]["source_alpha_bounds"],
                    "source_origin_in_cropped_image": pose_records[key]["source_origin_in_cropped_image"],
                })
    if any(step is None for step in steps):
        raise ValueError("the new atlas mapping must cover all 88 existing animation steps")
    rectangles_by_sequence_frame: dict[tuple[str, int], set[tuple[int, ...]]] = {}
    for step in steps:
        rectangles_by_sequence_frame.setdefault(
            (step["sequence"], step["legacy_frame_id"]), set()).add(
            tuple(step["atlas_rect"]))
    if any(len(rectangles) != 1 for rectangles in rectangles_by_sequence_frame.values()):
        raise ValueError("repeated frame IDs within an animation must resolve to one pose")

    atlas_path = OUT / "x_sprite_atlas_fourth_armor.png"
    atlas.save(atlas_path)
    contact_dir = OUT / "contact_sheets"
    contact_dir.mkdir()
    for sequence, _, _ in SEQUENCES:
        refs = [s for s in steps if s["sequence"] == sequence]
        cols, cw, ch = 4, 144, 120
        sheet = Image.new("RGB", (cols * cw, math.ceil(len(refs) / cols) * ch), (42, 44, 54))
        draw = ImageDraw.Draw(sheet)
        for i, ref in enumerate(refs):
            x, y = (i % cols) * cw, (i // cols) * ch
            if ref["missing_pose"]:
                label = (f"{ref['sequence_step']:02} MISSING {ref['animation_id']} "
                         f"legacy {ref['legacy_frame_id']}")
                draw.text((x + 4, y + 3), label, fill="#ff7070")
            else:
                key = (ref["pose_key"].split(":")[0], ref["pose_index"])
                image = pose_images[key].copy()
                image.thumbnail((112, 72), Image.Resampling.NEAREST)
                draw.text((x + 4, y + 3), f"{ref['sequence_step']:02} {ref['pose_key']}", fill="white")
                sheet.paste(image, (x + 8, y + 28), image)
        sheet.save(contact_dir / f"{sequence}.png")

    lines = ["/* Generated by tools/build_fourth_armor_new_atlas.py. */",
             "#ifndef FOURTH_ARMOR_ATLAS_FRAMES_H", "#define FOURTH_ARMOR_ATLAS_FRAMES_H",
             "#include <stdint.h>",
             "typedef struct { uint16_t x, y, width, height, origin_x, origin_y; uint8_t mirror_origin_x; } FourthArmorAtlasFrame;",
             "#define FOURTH_ARMOR_UNIQUE_POSE_COUNT %d" % len(unique_pose_keys),
             "static const FourthArmorAtlasFrame fourth_armor_atlas_frames[88] = {"]
    for step in steps:
        x, y, w, h = step["atlas_rect"]
        ox, oy = step["origin"]
        mirror_origin_x = int(step["mirror_origin_x"])
        lines.append(f"    {{ {x}, {y}, {w}, {h}, {ox}, {oy}, {mirror_origin_x} }}, /* {step['global_step']:02}: {step['sequence']} {step['pose_key']} */")
    lines += ["};", "#endif", ""]
    (OUT / "fourth_armor_atlas_frames.h").write_text("\n".join(lines))
    manifest = {
        "source_art": "assets/Fourth Armor/libdragon_ready/png/",
        "atlas": "output/fourth_armor_new_atlas/x_sprite_atlas_fourth_armor.png",
        "dimensions": list(atlas.size), "cell_size": [CELL, CELL],
        "texture_width_limit_respected": atlas.width <= 1024,
        "step_reference_count": len(steps), "unique_pose_count": len(unique_pose_keys),
        "anchor_policy": "prepared poses use horizontal center/bottom edge; extracted Buster poses preserve source 48x48 canvas origin",
        "repeated_steps_share_pose_atlas_cell": True,
        "legacy_frame_id_pose_consistency_within_sequence": all(
            len(rectangles) == 1 for rectangles in rectangles_by_sequence_frame.values()),
        "missing_legacy_frame_ids": sorted(MISSING_LEGACY_FRAME_IDS),
        "missing_sequence_steps": [],
        "missing_frame_requirements": {
            str(frame_id): MISSING_FRAME_REQUIREMENTS[frame_id]
            for frame_id in sorted(MISSING_LEGACY_FRAME_IDS)},
        "steps": steps,
        "unique_poses": [pose_records[key] for key in unique_pose_keys],
        "unmapped_source_categories": ["climb", "exit props/exit sequence", "hover", "intro", "ride chase", "shoot dash", "shooting wall cling", "wall cling"],
    }
    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    meta = ("MMX4_X_ATLAS_VARIANT\nARMOR_ID=2\n"
            f"ATLAS_WIDTH={atlas.width}\nATLAS_HEIGHT={atlas.height}\n"
            "ATLAS_PNG_FORMAT=RGBA32\nATLAS_PNG_PITCH=%d\nFRAME_COUNT=88\n" % (atlas.width * 4))
    (OUT / "x_sprite_atlas_fourth_armor.meta").write_text(meta)
    subprocess.run(["/opt/libdragon/bin/mksprite", "-f", "RGBA32", "-o", str(OUT), str(atlas_path)], check=True)
    print(f"Built {atlas.width}x{atlas.height} atlas with {len(unique_pose_keys)} unique poses and {len(steps)} step references")


if __name__ == "__main__":
    main()
