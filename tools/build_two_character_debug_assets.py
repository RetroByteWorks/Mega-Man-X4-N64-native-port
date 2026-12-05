#!/usr/bin/env python3
"""Build the Normal X/Fourth Armor pose-cycling debug assets."""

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
NORMAL_SHEET = ROOT / "assets/X/Normal X/idle/normal_x_dash_aligned_crisp.png"
NORMAL_FRAME = ROOT / "assets/X/Normal X/idle/sprite_001.png"
NORMAL_CROP = (12, 12, 51, 61)
SHOOT_SHEET = ROOT / "filesystem/X/Normal X/idle shoot/idle_shoot_crisp.sprite"
JUMP_SHEET = ROOT / "filesystem/X/jump-fall-sheet.sprite"
NORMAL_IDLE_HANDS = ROOT / "output/normal_x_layered_animation_sheets/layered/idle/animation_05/poses/step_00_frame_000/layers/hands_arms.png"
FOURTH_VALIDATION = ROOT / "output/fourth_armor_idle_reusable_module_validation_20261203"
DEFAULT_FILESYSTEM = ROOT / "debug_filesystem/normal_x_debug"
DEFAULT_OUTPUT = ROOT / "output/normal_x_debug_overlay"
DEFAULT_HEADER = ROOT / "src/normal_x_debug_assets.h"
MKS_PRITE_DEFAULT = Path("/opt/libdragon/bin/mksprite")

ANATOMICAL_LAYERS = ("head", "torso", "hands_arms", "legs")
LAYER_DRAW_ORDER = (3, 0, 2, 1)  # legs, head, hands/arms, torso

NORMAL_TEST_POSES = (
    {
        "key": "shooting_58_step_00",
        "name": "Normal X SHOOTING 0x58 step 0 frame 085",
        "manifest": ROOT / "output/normal_x_layered_animation_sheets/layered/shooting/animation_58/poses/step_00_frame_085/manifest.json",
        "base_sheet": SHOOT_SHEET,
        "base_rect": (204, 16, 40, 44),
        "base_src_y_offset": 0,
        # Gameplay centers the 40px atlas crop in the original 48px pose
        # canvas: (48 - 40) / 2 = 4.  The reconstructed component canvas has
        # an alpha trim of 6, but that is not the atlas crop origin.
        "base_canvas_offset": (4, 4),
        # Source-canvas correction for the legs only; head, torso, and arms
        # remain at the shared overlay origin.
        "layer_offsets": ((0, 0), (0, 0), (0, 0), (-4, 0)),
    },
    {
        "key": "jumping_0a_step_00",
        "name": "Normal X JUMPING 0x0A step 0 frame 033",
        "manifest": ROOT / "output/normal_x_layered_animation_sheets/layered/jumping/animation_0a/poses/step_00_frame_033/manifest.json",
        "base_sheet": JUMP_SHEET,
        "base_rect": (4, 572, 25, 48),
        "base_src_y_offset": 548,
        "base_canvas_offset": (3, 1),
    },
)


def rgba_info(path: Path) -> tuple[tuple[int, int], str]:
    with Image.open(path) as image:
        if image.mode != "RGBA":
            raise ValueError(f"{path}: expected RGBA, got {image.mode}")
        rgba = image.convert("RGBA")
        return rgba.size, hashlib.sha256(rgba.tobytes()).hexdigest()


def alpha_trim(path: Path) -> tuple[int, int]:
    with Image.open(path) as image:
        bbox = image.convert("RGBA").getchannel("A").getbbox()
    if bbox is None:
        raise ValueError(f"{path}: image has no visible pixels")
    return bbox[0], bbox[1]


def alpha_union_trim(paths: list[Path]) -> tuple[int, int]:
    boxes = []
    for path in paths:
        with Image.open(path) as image:
            bbox = image.convert("RGBA").getchannel("A").getbbox()
        if bbox is not None:
            boxes.append(bbox)
    if not boxes:
        raise ValueError("layer set has no visible pixels")
    return min(box[0] for box in boxes), min(box[1] for box in boxes)


def c_string(value: str) -> str:
    return json.dumps(value)


def convert_sprite(source: Path, destination: Path, mksprite: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="normal-x-debug-sprite-") as temp:
        subprocess.run(
            [str(mksprite), "-f", "RGBA32", "-o", temp, str(source)],
            check=True,
        )
        generated = Path(temp) / f"{source.stem}.sprite"
        if not generated.is_file():
            raise FileNotFoundError(generated)
        shutil.copyfile(generated, destination)


def write_header(header: Path, poses: list[dict]) -> None:
    lines = [
        "#ifndef NORMAL_X_DEBUG_ASSETS_H",
        "#define NORMAL_X_DEBUG_ASSETS_H",
        "",
        "#define NORMAL_X_DEBUG_LAYER_COUNT 4",
        f"#define NORMAL_X_DEBUG_POSE_COUNT {len(poses)}",
        "",
        "typedef struct {",
        "    const char *name;",
        "    const char *category;",
        "    const char *animation_id_hex;",
        "    int animation_id;",
        "    int step;",
        "    int frame_id;",
        "    int duration;",
        "    int event;",
        "    int width;",
        "    int height;",
        "    int facing_left;",
        "    int base_trim_x;",
        "    int base_trim_y;",
        "    int overlay_trim_x;",
        "    int overlay_trim_y;",
        "    int base_is_sheet;",
        "    int base_src_x;",
        "    int base_src_y;",
        "    int base_src_width;",
        "    int base_src_height;",
        "    int base_src_y_offset;",
        "    int base_canvas_offset_x;",
        "    int base_canvas_offset_y;",
        "    int layer_offset_x[NORMAL_X_DEBUG_LAYER_COUNT];",
        "    int layer_offset_y[NORMAL_X_DEBUG_LAYER_COUNT];",
        "    const char *source_frame;",
        "    const char *base_path;",
        "    int draw_order[NORMAL_X_DEBUG_LAYER_COUNT];",
        "    const char *layer_names[NORMAL_X_DEBUG_LAYER_COUNT];",
        "    const char *layer_paths[NORMAL_X_DEBUG_LAYER_COUNT];",
        "} normal_x_debug_pose_t;",
        "",
        "static const normal_x_debug_pose_t normal_x_debug_poses[NORMAL_X_DEBUG_POSE_COUNT] = {",
    ]
    for pose in poses:
        lines.append(
            "    {"
            f"{c_string(pose['name'])}, {c_string(pose['category'])}, "
            f"{c_string(pose['animation_id_hex'])}, {pose['animation_id']}, "
            f"{pose['step']}, {pose['frame_id']}, {pose['duration']}, {pose['event']}, "
            f"{pose['width']}, {pose['height']}, {1 if pose['facing'] == 'left' else 0}, "
            f"{pose['base_trim'][0]}, {pose['base_trim'][1]}, "
            f"{pose['overlay_trim'][0]}, {pose['overlay_trim'][1]}, "
            f"{1 if pose.get('base_sheet') else 0}, "
            f"{pose.get('base_rect', (0, 0, 0, 0))[0]}, "
            f"{pose.get('base_rect', (0, 0, 0, 0))[1]}, "
            f"{pose.get('base_rect', (0, 0, 0, 0))[2]}, "
            f"{pose.get('base_rect', (0, 0, 0, 0))[3]}, "
            f"{pose.get('base_src_y_offset', 0)}, "
            f"{pose.get('base_canvas_offset', (0, 0))[0]}, "
            f"{pose.get('base_canvas_offset', (0, 0))[1]}, "
            "{" + ", ".join(str(offset[0]) for offset in pose.get(
                "layer_offsets", ((0, 0),) * 4)) + "}, "
            "{" + ", ".join(str(offset[1]) for offset in pose.get(
                "layer_offsets", ((0, 0),) * 4)) + "}, "
            f"{c_string(pose['source_frame'])}, {c_string(pose['runtime_base'])}, "
            "{" + ", ".join(str(value) for value in pose["draw_order"]) + "}, "
            "{" + ", ".join(c_string(value) for value in pose["layer_names"]) + "}, "
            "{" + ", ".join(c_string(value) for value in pose["runtime_layers"]) + "}"
            "},"
        )
    lines += ["};", "", "#endif", ""]
    header.parent.mkdir(parents=True, exist_ok=True)
    header.write_text("\n".join(lines))


def build_fourth_layer_images(manifest: dict, output_dir: Path) -> tuple[Path, list[dict]]:
    pose = manifest["poses"][0]
    width, height = pose["canvas_size"]
    output_dir.mkdir(parents=True, exist_ok=True)
    layers = []
    subtables = {"head": 5, "torso": 6, "hands_arms": 7, "legs": 8}
    for layer_name in ANATOMICAL_LAYERS:
        canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
        components = sorted(
            (component for component in pose["components"]
             if component["subtable"] == subtables[layer_name]),
            key=lambda item: item["draw_order"],
        )
        component_records = []
        for component in components:
            source = Path(component["source"])
            if not source.is_file():
                raise FileNotFoundError(source)
            with Image.open(source) as image:
                canvas.alpha_composite(
                    image.convert("RGBA"), tuple(component["destination_canvas"])
                )
            component_records.append({
                "source": str(source),
                "piece_index": component["index"],
                "subtable": component["subtable"],
                "tile_index": component["tile_index"],
                "draw_order": component["draw_order"],
                "destination_relative": component["destination_relative"],
                "destination_canvas": component["destination_canvas"],
                "horizontal_flip": component["horizontal_flip"],
            })
        path = output_dir / f"{layer_name}.png"
        canvas.save(path)
        rgba_info(path)
        layers.append({
            "path": path,
            "name": layer_name,
            "subtable": subtables[layer_name],
            "components": component_records,
        })

    reconstructed = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    for layer_index in LAYER_DRAW_ORDER:
        with Image.open(layers[layer_index]["path"]) as image:
            reconstructed.alpha_composite(image.convert("RGBA"))
    with Image.open(Path(pose["reference"])) as reference:
        if reconstructed.tobytes() != reference.convert("RGBA").tobytes():
            raise ValueError("Fourth Armor pieces do not reproduce the validated reference")
    return Path(pose["reference"]), layers


def build_normal_test_pose(spec: dict) -> dict:
    manifest_path = spec["manifest"]
    manifest = json.loads(manifest_path.read_text())
    pose_dir = manifest_path.parent
    base_source = pose_dir / "assembled.png"
    layer_sources = [pose_dir / "layers" / f"{name}.png" for name in ANATOMICAL_LAYERS]
    for path in [base_source, *layer_sources]:
        if not path.is_file():
            raise FileNotFoundError(path)
        rgba_info(path)
    width, height = rgba_info(base_source)[0]
    return {
        "key": spec["key"],
        "name": spec["name"],
        "category": manifest["animation_category"],
        "animation_id_hex": manifest["animation_id_hex"],
        "animation_id": int(manifest["animation_id"]),
        "step": int(manifest["step"]),
        "frame_id": int(manifest["frame_id"]),
        "duration": int(manifest["duration"]),
        "event": int(manifest["event"]),
        "width": width,
        "height": height,
        "facing": manifest["facing"],
        "base_trim": alpha_trim(base_source),
        "overlay_trim": alpha_union_trim(layer_sources),
        "source_frame": str(manifest.get("frame_json", manifest_path)),
        "base_source": base_source,
        "layer_sources": layer_sources,
        "draw_order": list(LAYER_DRAW_ORDER),
        "layer_names": ["HEAD", "TORSO", "HANDS/ARMS", "LEGS"],
        "base_sheet": spec["base_sheet"],
        "base_rect": spec["base_rect"],
        "base_src_y_offset": spec["base_src_y_offset"],
        "base_canvas_offset": spec["base_canvas_offset"],
        "layer_offsets": spec.get("layer_offsets", ((0, 0),) * 4),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--filesystem", type=Path, default=DEFAULT_FILESYSTEM)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--header", type=Path, default=DEFAULT_HEADER)
    parser.add_argument("--rom-prefix", default="normal_x_debug")
    parser.add_argument("--mksprite", type=Path, default=MKS_PRITE_DEFAULT)
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()

    filesystem = args.filesystem.resolve()
    output = args.output.resolve()
    header = args.header.resolve()
    mksprite = args.mksprite.resolve()
    required = [
        NORMAL_SHEET,
        NORMAL_FRAME,
        SHOOT_SHEET,
        JUMP_SHEET,
        NORMAL_IDLE_HANDS,
        ROOT / "assets/X/Fourth Armor/idle/standard/step_00/idle.png",
        ROOT / "output/normal_x_layered_animation_sheets/layered/shooting/animation_58/poses/step_00_frame_085/manifest.json",
        ROOT / "output/normal_x_layered_animation_sheets/layered/jumping/animation_0a/poses/step_00_frame_033/manifest.json",
        mksprite,
    ]
    for path in required:
        if not path.is_file():
            raise SystemExit(f"required asset is missing: {path}")
    if filesystem.exists() and any(filesystem.iterdir()) and not args.force:
        raise SystemExit(f"filesystem is not empty; use --force: {filesystem}")
    if args.force:
        if filesystem.exists():
            shutil.rmtree(filesystem)
        if output.exists():
            shutil.rmtree(output)

    with Image.open(NORMAL_SHEET) as sheet:
        normal_crop = sheet.convert("RGBA").crop(NORMAL_CROP)
    with Image.open(NORMAL_FRAME) as individual:
        if normal_crop.tobytes() != individual.convert("RGBA").tobytes():
            raise ValueError("normal_x_dash_aligned_crisp first frame does not match sprite_001.png")
    normal_dir = output / "normal_x"
    normal_dir.mkdir(parents=True, exist_ok=True)
    normal_base = normal_dir / "sprite_001.png"
    shutil.copyfile(NORMAL_FRAME, normal_base)
    rgba_info(normal_base)

    fourth_manifest_path = FOURTH_VALIDATION / "manifest.json"
    fourth_manifest = json.loads(fourth_manifest_path.read_text())
    fourth_base, fourth_layers = build_fourth_layer_images(
        fourth_manifest, output / "fourth_armor/layers"
    )
    fourth_pose = fourth_manifest["poses"][0]
    fourth_overlay_trim = alpha_union_trim([layer["path"] for layer in fourth_layers])

    poses = [{
        "key": "fourth_armor_idle",
        "name": "Fourth Armor idle frame 000",
        "category": "Fourth Armor idle",
        "animation_id_hex": "idle",
        "animation_id": 0,
        "step": 0,
        "frame_id": int(fourth_pose["frame"]),
        "duration": 0,
        "event": 0,
        "width": int(normal_crop.width),
        "height": int(normal_crop.height),
        "facing": "left",
        "base_trim": alpha_trim(normal_base),
        "overlay_trim": fourth_overlay_trim,
        "source_frame": str(NORMAL_FRAME),
        "base_source": normal_base,
        "layer_sources": [
            fourth_layers[0]["path"],
            fourth_layers[1]["path"],
            NORMAL_IDLE_HANDS,
            fourth_layers[3]["path"],
        ],
        # Permanent idle-frame helmet correction. The subtable-5 source is
        # the helmet overlay; the face remains in the Normal X base sprite.
        "layer_offsets": ((-1, 0), (0, 0), (0, 0), (0, 0)),
        "draw_order": list(LAYER_DRAW_ORDER),
        "layer_names": ["HEAD", "TORSO", "HANDS/ARMS", "LEGS"],
    }]
    poses.extend(build_normal_test_pose(spec) for spec in NORMAL_TEST_POSES)

    filesystem.mkdir(parents=True, exist_ok=True)
    runtime_manifest = {
        "format": "RGBA32",
        "purpose": "Normal X pose cycling with independently selectable anatomical overlays",
        "poses": [],
    }
    for index, pose in enumerate(poses):
        pose_dir = filesystem / f"pose_{index:02d}"
        if pose.get("base_sheet"):
            sheet_dir = filesystem / "sheets"
            sheet_dir.mkdir(parents=True, exist_ok=True)
            sheet_name = pose["base_sheet"].name
            sheet_destination = sheet_dir / sheet_name
            if not sheet_destination.exists():
                shutil.copyfile(pose["base_sheet"], sheet_destination)
            pose["runtime_base"] = f"rom:/{args.rom_prefix}/sheets/{sheet_name}"
        else:
            convert_sprite(pose["base_source"], pose_dir / "base.sprite", mksprite)
            pose["runtime_base"] = f"rom:/{args.rom_prefix}/pose_{index:02d}/base.sprite"
        runtime_layers = []
        for layer_index, source in enumerate(pose["layer_sources"]):
            destination = pose_dir / f"layer_{layer_index:02d}.sprite"
            convert_sprite(source, destination, mksprite)
            runtime_layers.append(
                f"rom:/{args.rom_prefix}/pose_{index:02d}/layer_{layer_index:02d}.sprite"
            )
        pose["runtime_layers"] = runtime_layers
        runtime_manifest["poses"].append({
            "index": index,
            "name": pose["name"],
            "category": pose["category"],
            "animation_id_hex": pose["animation_id_hex"],
            "step": pose["step"],
            "frame_id": pose["frame_id"],
            "duration": pose["duration"],
            "event": pose["event"],
            "source_frame": pose["source_frame"],
            "base_sprite": "base.sprite",
            "layer_sprites": [f"layer_{i:02d}.sprite" for i in range(4)],
            "base_trim": list(pose["base_trim"]),
            "overlay_trim": list(pose["overlay_trim"]),
            "base_is_sheet": bool(pose.get("base_sheet")),
            "base_rect": list(pose.get("base_rect", (0, 0, 0, 0))),
            "base_src_y_offset": pose.get("base_src_y_offset", 0),
            "base_canvas_offset": list(pose.get("base_canvas_offset", (0, 0))),
            "layer_offsets": [list(offset) for offset in pose.get(
                "layer_offsets", ((0, 0),) * 4)],
        })

    write_header(header, poses)
    output.mkdir(parents=True, exist_ok=True)
    metadata = {"runtime": runtime_manifest, "poses": []}
    for index, pose in enumerate(poses):
        base_anchor = pose.get("base_canvas_offset", pose["base_trim"])
        if not pose.get("base_sheet"):
            base_anchor = pose["base_trim"]
        metadata["poses"].append({
            "index": index,
            "name": pose["name"],
            "category": pose["category"],
            "animation_id_hex": pose["animation_id_hex"],
            "animation_id": pose["animation_id"],
            "step": pose["step"],
            "frame_id": pose["frame_id"],
            "duration": pose["duration"],
            "event": pose["event"],
            "facing": pose["facing"],
            "source_frame": pose["source_frame"],
            "base_source": str(pose["base_source"]),
            "layer_sources": [str(path) for path in pose["layer_sources"]],
            "draw_order": pose["draw_order"],
            "base_trim": list(pose["base_trim"]),
            "overlay_trim": list(pose["overlay_trim"]),
            "base_canvas_offset": list(pose.get("base_canvas_offset", (0, 0))),
            "layer_offsets": [list(offset) for offset in pose.get(
                "layer_offsets", ((0, 0),) * 4)],
            "computed_overlay_offset_screen": [
                (base_anchor[0] - pose["overlay_trim"][0]) * 2,
                (base_anchor[1] - pose["overlay_trim"][1]) * 2,
            ],
            "runtime_base": pose["runtime_base"],
            "runtime_layers": pose["runtime_layers"],
        })
    (output / "manifest.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"Built {len(poses)} Normal X debug poses")
    for index, pose in enumerate(poses):
        print(f"  {index}: {pose['name']} -> {pose['source_frame']}")
    print(f"  Filesystem: {filesystem}")
    print(f"  Header: {header}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
