#!/usr/bin/env python3
"""Stage the completed Normal X and cleaned Fourth Armor debug assets."""

from __future__ import annotations

import argparse
import json
import shutil
from pathlib import Path

from PIL import Image

from build_normal_x_debug_assets import convert_sprite, load_library, rgba_key


ROOT = Path(__file__).resolve().parents[1]
LIBRARY = ROOT / "output/normal_x_layered_animation_sheets/layered"
FOURTH_ROOT = ROOT / "assets/X/Fourth Armor"
ZERO_ROOT = ROOT / "filesystem/Zero"
DEFAULT_FILESYSTEM = ROOT / "debug_filesystem/completed_animation_debug"
DEFAULT_HEADER = ROOT / "src/completed_animation_debug_assets.h"
ROM_PREFIX = "completed_animation_debug"

FOURTH_SEQUENCES = (
    ("Idle", FOURTH_ROOT / "idle/standard/sequence_manifest.json"),
    ("Walking", FOURTH_ROOT / "walking/sequence_manifest.json"),
    ("Jumping", FOURTH_ROOT / "jumping/sequence_manifest.json"),
    ("Falling", FOURTH_ROOT / "falling/sequence_manifest.json"),
    ("Dashing", FOURTH_ROOT / "ground_dash/dash/sequence_manifest.json"),
    ("Dash End", FOURTH_ROOT / "ground_dash/dash_end/sequence_manifest.json"),
)


def c_string(value: str) -> str:
    return json.dumps(value)


def load_fourth_poses() -> list[dict]:
    poses = []
    for category, sequence_path in FOURTH_SEQUENCES:
        sequence = json.loads(sequence_path.read_text())
        sequence_dir = sequence_path.parent
        for step in sequence["steps"]:
            image_path = sequence_dir / step["assembled_png"]
            if not image_path.is_file():
                raise FileNotFoundError(image_path)
            with Image.open(image_path) as image:
                width, height = image.size
            poses.append({
                "category": category,
                "animation_id": sequence["animation_id"],
                "step": int(step["step"]),
                "frame_id": int(step["frame"]),
                "duration": int(step["duration"]),
                "event": int(step["event"]),
                "width": width,
                "height": height,
                "source": image_path,
            })
    return poses


def write_header(header_path: Path, normal: list[dict], fourth: list[dict],
                 normal_layer_names: dict, fourth_names: list[str]) -> None:
    lines = [
        "#ifndef COMPLETED_ANIMATION_DEBUG_ASSETS_H",
        "#define COMPLETED_ANIMATION_DEBUG_ASSETS_H",
        "",
        "#include <stdint.h>",
        "",
        "#define COMPLETED_NORMAL_CATEGORY_COUNT 5",
        "#define COMPLETED_NORMAL_LAYER_COUNT 4",
        "",
        "typedef struct {",
        "    int animation_id;",
        "    int step;",
        "    int frame_id;",
        "    int duration;",
        "    int event;",
        "    int width;",
        "    int height;",
        "    const char *category;",
        "    const char *base_path;",
        "    const char *layer_paths[COMPLETED_NORMAL_LAYER_COUNT];",
        "} completed_normal_pose_t;",
        "",
        "typedef struct {",
        "    const char *name;",
        "    int first_pose;",
        "    int pose_count;",
        "} completed_normal_category_t;",
        "",
        "typedef struct {",
        "    int animation_id;",
        "    int step;",
        "    int frame_id;",
        "    int duration;",
        "    int event;",
        "    int width;",
        "    int height;",
        "    const char *category;",
        "    const char *path;",
        "} completed_fourth_pose_t;",
        "",
        "static const completed_normal_category_t completed_normal_categories[COMPLETED_NORMAL_CATEGORY_COUNT] = {",
    ]

    category_names = ("idle", "walking", "shooting", "jumping", "dashing")
    for category in category_names:
        selected = [i for i, pose in enumerate(normal) if pose["category"] == category]
        lines.append(
            f"    {{{c_string(category)}, {selected[0]}, {len(selected)}}},"
        )
    lines += [
        "};",
        "",
        f"#define COMPLETED_NORMAL_POSE_COUNT {len(normal)}",
        "",
        "static const completed_normal_pose_t completed_normal_poses[COMPLETED_NORMAL_POSE_COUNT] = {",
    ]
    for pose in normal:
        paths = [
            c_string(f"rom:/{ROM_PREFIX}/normal_x/{normal_layer_names[rgba_key(pose['layer_paths'][layer])]}")
            for layer in ("head", "torso", "hands_arms", "legs")
        ]
        base = c_string(
            f"rom:/{ROM_PREFIX}/normal_x/{normal_layer_names[('base', pose['base_key'])]}"
        )
        lines.append(
            "    {"
            f"{pose['animation_id']}, {pose['step']}, {pose['frame_id']}, "
            f"{pose['duration']}, {pose['event']}, {pose['width']}, {pose['height']}, "
            f"{c_string(pose['category'])}, {base}, "
            "{" + ", ".join(paths) + "}},"
        )
    lines += [
        "};",
        "",
        f"#define COMPLETED_FOURTH_POSE_COUNT {len(fourth)}",
        "",
        "static const completed_fourth_pose_t completed_fourth_poses[COMPLETED_FOURTH_POSE_COUNT] = {",
    ]
    for pose, sprite_name in zip(fourth, fourth_names):
        lines.append(
            "    {"
            f"{int(str(pose['animation_id']), 0)}, {pose['step']}, {pose['frame_id']}, "
            f"{pose['duration']}, {pose['event']}, {pose['width']}, {pose['height']}, "
            f"{c_string(pose['category'])}, "
            f"{c_string(f'rom:/{ROM_PREFIX}/fourth_armor/{sprite_name}')}"
            "},"
        )
    lines += ["};", "", "#endif", ""]
    header_path.parent.mkdir(parents=True, exist_ok=True)
    header_path.write_text("\n".join(lines))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--filesystem", type=Path, default=DEFAULT_FILESYSTEM)
    parser.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    parser.add_argument("--mksprite", type=Path, default=Path("/opt/libdragon/bin/mksprite"))
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()

    filesystem = args.filesystem.resolve()
    header = args.header.resolve()
    mksprite = args.mksprite.resolve()
    if filesystem.exists() and any(filesystem.iterdir()) and not args.force:
        raise SystemExit(f"filesystem is not empty; use --force: {filesystem}")
    if not mksprite.is_file():
        raise SystemExit(f"mksprite is missing: {mksprite}")
    if not ZERO_ROOT.is_dir():
        raise SystemExit(f"existing Zero assets are missing: {ZERO_ROOT}")

    normal = load_library(LIBRARY)
    fourth = load_fourth_poses()
    if args.force and filesystem.exists():
        shutil.rmtree(filesystem)
    filesystem.mkdir(parents=True, exist_ok=True)

    normal_dir = filesystem / "normal_x"
    fourth_dir = filesystem / "fourth_armor"
    normal_dir.mkdir(parents=True, exist_ok=True)
    fourth_dir.mkdir(parents=True, exist_ok=True)

    unique_layers = {}
    unique_bases = {}
    for pose in normal:
        for path in pose["layer_paths"].values():
            unique_layers.setdefault(rgba_key(path), path)
        unique_bases.setdefault(pose["base_key"], pose["base_path"])

    normal_layer_names = {}
    for index, key in enumerate(sorted(unique_layers, key=lambda item: (item[0], item[1]))):
        name = f"layer_{index:03d}.sprite"
        normal_layer_names[key] = name
        convert_sprite(unique_layers[key], normal_dir / name, mksprite)
    # The base is retained in the staging set for inspection, although the viewer
    # renders the four source-canvas layers to avoid double-compositing them.
    base_names = {}
    for index, key in enumerate(sorted(unique_bases, key=lambda item: (item[0], item[1]))):
        name = f"base_{index:03d}.sprite"
        base_names[key] = name
        normal_layer_names[('base', key)] = name
        convert_sprite(unique_bases[key], normal_dir / name, mksprite)

    fourth_names = []
    for index, pose in enumerate(fourth):
        name = f"pose_{index:03d}.sprite"
        fourth_names.append(name)
        convert_sprite(pose["source"], fourth_dir / name, mksprite)

    shutil.copytree(ZERO_ROOT, filesystem / "Zero")
    write_header(header, normal, fourth, normal_layer_names, fourth_names)
    manifest = {
        "format": "RGBA32",
        "normal_x_pose_count": len(normal),
        "normal_x_categories": ["idle", "walking", "shooting", "jumping", "dashing"],
        "fourth_armor_pose_count": len(fourth),
        "zero_assets_source": str(ZERO_ROOT),
        "zero_assets_copied_unchanged": True,
    }
    (filesystem / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Staged {len(normal)} Normal X layered poses and {len(fourth)} Fourth Armor poses")
    print(f"Filesystem: {filesystem}")
    print(f"Header: {header}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
