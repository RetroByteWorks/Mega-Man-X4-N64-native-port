#!/usr/bin/env python3
"""Convert the completed Normal X layered pose library for the debug ROM."""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_LIBRARY = ROOT / "output/normal_x_layered_animation_sheets/layered"
DEFAULT_FILESYSTEM = ROOT / "debug_filesystem"
DEFAULT_HEADER = ROOT / "src/normal_x_debug_assets.h"
CATEGORIES = ("idle", "walking", "shooting", "jumping", "dashing")
LAYERS = ("head", "torso", "hands_arms", "legs")


def rgba_key(path: Path) -> tuple[tuple[int, int], str]:
    with Image.open(path) as image:
        rgba = image.convert("RGBA")
        if image.mode != "RGBA":
            raise ValueError(f"{path}: expected RGBA, got {image.mode}")
        return rgba.size, hashlib.sha256(rgba.tobytes()).hexdigest()


def c_string(value: str) -> str:
    return json.dumps(value)


def load_library(library_root: Path) -> list[dict]:
    poses = []
    for category in CATEGORIES:
        for sequence_path in sorted((library_root / category).glob("animation_*/sequence.json")):
            sequence = json.loads(sequence_path.read_text())
            for step in sequence["steps"]:
                frame_id = int(step["frame_id"])
                pose_dir = sequence_path.parent / "poses" / (
                    f"step_{int(step['step']):02d}_frame_{frame_id:03d}"
                )
                manifest_path = pose_dir / "manifest.json"
                manifest = json.loads(manifest_path.read_text())
                with Image.open(pose_dir / "assembled.png") as assembled:
                    width, height = assembled.size
                base_path = pose_dir / "assembled.png"
                base_key = rgba_key(base_path)
                layer_paths = {}
                for layer in LAYERS:
                    path = pose_dir / "layers" / f"{layer}.png"
                    if not path.is_file():
                        raise FileNotFoundError(path)
                    rgba_key(path)
                    layer_paths[layer] = path
                poses.append({
                    "category": category,
                    "animation_id": int(manifest["animation_id"]),
                    "animation_id_hex": manifest["animation_id_hex"],
                    "step": int(manifest["step"]),
                    "frame_id": frame_id,
                    "duration": int(manifest["duration"]),
                    "event": int(manifest["event"]),
                    "facing": manifest.get("facing", "left"),
                    "palette": manifest.get("palette", {}),
                    "arm_type": int((manifest.get("palette") or {}).get("arm_type", 0)),
                    "normal_clut": int(str((manifest.get("palette") or {}).get("normal_clut", "0x7843")), 0),
                    "width": width,
                    "height": height,
                    "base_path": base_path,
                    "base_key": base_key,
                    "layer_paths": layer_paths,
                    "manifest": str(manifest_path.relative_to(library_root.parent.parent)),
                })
    if len(poses) != 99:
        raise ValueError(f"expected 99 layered poses, found {len(poses)}")
    return poses


def convert_sprite(source: Path, destination: Path, mksprite: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="normal-x-debug-sprite-") as temp:
        subprocess.run([
            str(mksprite), "-f", "RGBA32", "-o", temp, str(source)
        ], check=True)
        generated = Path(temp) / f"{source.stem}.sprite"
        if not generated.is_file():
            raise FileNotFoundError(f"mksprite did not create {generated}")
        shutil.copyfile(generated, destination)


def write_header(
    header_path: Path,
    poses: list[dict],
    layer_sprite_names: dict[tuple[tuple[int, int], str], str],
    base_sprite_names: dict[tuple[tuple[int, int], str], str],
) -> None:
    lines = [
        "#ifndef NORMAL_X_DEBUG_ASSETS_H",
        "#define NORMAL_X_DEBUG_ASSETS_H",
        "",
        "#include <stdint.h>",
        "",
        "#define NX_DEBUG_CATEGORY_COUNT 5",
        "#define NX_DEBUG_LAYER_COUNT 4",
        "",
        "typedef struct {",
        "    int animation_id;",
        "    int step;",
        "    int frame_id;",
        "    int duration;",
        "    int event;",
        "    int arm_type;",
        "    uint16_t normal_clut;",
        "    int width;",
        "    int height;",
        "    int facing_left;",
        "    const char *category;",
        "    const char *base_path;",
        "    const char *layer_paths[NX_DEBUG_LAYER_COUNT];",
        "} nx_debug_pose_t;",
        "",
        "typedef struct {",
        "    const char *name;",
        "    int first_pose;",
        "    int pose_count;",
        "} nx_debug_category_t;",
        "",
        "static const nx_debug_category_t nx_debug_categories[NX_DEBUG_CATEGORY_COUNT] = {",
    ]
    category_ranges = {}
    for category in CATEGORIES:
        selected = [index for index, pose in enumerate(poses) if pose["category"] == category]
        category_ranges[category] = (selected[0], len(selected))
        lines.append(
            f"    {{{c_string(category)}, {selected[0]}, {len(selected)}}},"
        )
    lines += ["};", "", f"#define NX_DEBUG_POSE_COUNT {len(poses)}", "", "static const nx_debug_pose_t nx_debug_poses[NX_DEBUG_POSE_COUNT] = {"]
    for pose in poses:
        paths = []
        for layer in LAYERS:
            key = rgba_key(pose["layer_paths"][layer])
            paths.append(c_string("rom:/normal_x_debug/" + layer_sprite_names[key]))
        base_path = c_string("rom:/normal_x_debug/" + base_sprite_names[pose["base_key"]])
        lines.append(
            "    {"
            f"{pose['animation_id']}, {pose['step']}, {pose['frame_id']}, "
            f"{pose['duration']}, {pose['event']}, {pose['arm_type']}, 0x{pose['normal_clut']:04X}, "
            f"{pose['width']}, {pose['height']}, "
            f"{1 if pose['facing'] == 'left' else 0}, {c_string(pose['category'])}, "
            f"{base_path}, "
            "{" + ", ".join(paths) + "}},"
        )
    lines += ["};", "", "#endif", ""]
    header_path.parent.mkdir(parents=True, exist_ok=True)
    header_path.write_text("\n".join(lines))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library", type=Path, default=DEFAULT_LIBRARY)
    parser.add_argument("--filesystem", type=Path, default=DEFAULT_FILESYSTEM)
    parser.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    parser.add_argument("--mksprite", type=Path, default=Path("/opt/libdragon/bin/mksprite"))
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()

    library = args.library.resolve()
    filesystem = args.filesystem.resolve()
    header = args.header.resolve()
    mksprite = args.mksprite.resolve()
    if not library.is_dir():
        raise SystemExit(f"layered library is missing: {library}")
    if not mksprite.is_file():
        raise SystemExit(f"mksprite is missing: {mksprite}")
    if filesystem.exists() and any(filesystem.iterdir()) and not args.force:
        raise SystemExit(f"debug filesystem is not empty; use --force: {filesystem}")

    poses = load_library(library)
    unique_layers: dict[tuple[tuple[int, int], str], Path] = {}
    unique_bases: dict[tuple[tuple[int, int], str], Path] = {}
    for pose in poses:
        for path in pose["layer_paths"].values():
            unique_layers.setdefault(rgba_key(path), path)
        unique_bases.setdefault(pose["base_key"], pose["base_path"])

    layer_sprite_names = {}
    for index, key in enumerate(sorted(unique_layers, key=lambda item: (item[0], item[1]))):
        sprite_name = f"layer_{index:03d}.sprite"
        layer_sprite_names[key] = sprite_name
        destination = filesystem / "normal_x_debug" / sprite_name
        if not destination.is_file() or args.force:
            convert_sprite(unique_layers[key], destination, mksprite)

    base_sprite_names = {}
    for index, key in enumerate(sorted(unique_bases, key=lambda item: (item[0], item[1]))):
        sprite_name = f"base_{index:03d}.sprite"
        base_sprite_names[key] = sprite_name
        destination = filesystem / "normal_x_debug" / sprite_name
        if not destination.is_file() or args.force:
            convert_sprite(unique_bases[key], destination, mksprite)

    write_header(header, poses, layer_sprite_names, base_sprite_names)
    manifest = {
        "library": str(library),
        "pose_count": len(poses),
        "unique_layer_sprite_count": len(unique_layers),
        "unique_base_sprite_count": len(unique_bases),
        "format": "RGBA32",
        "categories": list(CATEGORIES),
        "layers": list(LAYERS),
        "poses": [
            {
                "category": pose["category"],
                "animation_id": pose["animation_id"],
                "step": pose["step"],
                "frame_id": pose["frame_id"],
                "duration": pose["duration"],
                "event": pose["event"],
                "arm_type": pose["arm_type"],
                "normal_clut": f"0x{pose['normal_clut']:04X}",
                "facing": pose["facing"],
                "width": pose["width"],
                "height": pose["height"],
                "base_sprite": base_sprite_names[pose["base_key"]],
                "layer_sprites": {
                    layer: layer_sprite_names[rgba_key(path)]
                    for layer, path in pose["layer_paths"].items()
                },
            }
            for pose in poses
        ],
    }
    filesystem.mkdir(parents=True, exist_ok=True)
    (filesystem / "normal_x_debug_assets.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Converted {len(unique_bases)} unique base sprites and {len(unique_layers)} unique RGBA32 layer sprites for {len(poses)} poses")
    print(f"Filesystem: {filesystem}")
    print(f"Header: {header}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
