#!/usr/bin/env python3
"""Pack verified PL00 pose components and validate atlas-only reconstruction.

The source of truth is the existing per-pose JSON plus its referenced RGBA
component PNGs.  The generated validation reconstruction samples only the
packed atlas; standalone source PNGs are used only for input validation and
exact comparison.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import re
import sys
from typing import Any

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

from pl00_component_assembler import (  # noqa: E402
    PoseAssemblyError,
    load_pose_definition,
    resolve_components,
)

DEFAULT_STANDARD_ROOT = ROOT / "assets/X/Fourth Armor/idle/standard"
DEFAULT_OUTPUT = ROOT / "output/fourth_armor_pl00_component_atlas_20261203"
CELL_SIZE = 16
ATLAS_COLUMNS = 8


@dataclass
class ComponentRecord:
    component_id: int
    rgba: bytes
    rgba_sha256: str
    source_paths: list[str]
    source_file_sha256: list[str]
    atlas_x: int = 0
    atlas_y: int = 0


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    return sha256_bytes(path.read_bytes())


def discover_steps(root: Path) -> list[tuple[int, Path]]:
    result: list[tuple[int, Path]] = []
    for directory in root.iterdir():
        match = re.fullmatch(r"step_(\d+)", directory.name)
        if directory.is_dir() and match:
            result.append((int(match.group(1)), directory))
    return sorted(result)


def load_component(path: Path) -> Image.Image:
    try:
        image = Image.open(path)
        image.load()
    except OSError as exc:
        raise PoseAssemblyError(f"cannot load component {path}") from exc
    if image.mode != "RGBA":
        raise PoseAssemblyError(f"component is not RGBA: {path} ({image.mode})")
    if image.size != (CELL_SIZE, CELL_SIZE):
        raise PoseAssemblyError(f"component is not 16x16: {path} ({image.size})")
    alpha_values = set(image.getchannel("A").getdata())
    if not alpha_values.issubset({0, 255}):
        raise PoseAssemblyError(
            f"component has non-binary alpha: {path} ({sorted(alpha_values)})"
        )
    return image


def c_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=True)


def pose_name(step: int, metadata_path: Path, data: dict[str, Any]) -> str:
    frame = data.get("frame")
    stem = metadata_path.stem
    return f"step_{step:02d}_{stem}_frame_{frame:03d}"


def assemble_from_atlas(
    atlas: Image.Image,
    pose_record: dict[str, Any],
    components: dict[int, ComponentRecord],
) -> Image.Image:
    """Reconstruct a pose exclusively by cropping the packed atlas."""

    left, top, right, bottom = pose_record["canvas_bounds"]
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    for item in sorted(pose_record["components"], key=lambda x: x["draw_order"]):
        component = components[item["component_id"]]
        crop = atlas.crop((
            component.atlas_x,
            component.atlas_y,
            component.atlas_x + CELL_SIZE,
            component.atlas_y + CELL_SIZE,
        ))
        if item["horizontal_flip"]:
            crop = crop.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        destination = (
            item["screen_relative_x"] - left,
            item["screen_relative_y"] - top,
        )
        if destination[0] < 0 or destination[1] < 0:
            raise PoseAssemblyError(
                f"component {item['draw_order']} has negative canvas destination"
            )
        if (destination[0] + CELL_SIZE > right - left or
                destination[1] + CELL_SIZE > bottom - top):
            raise PoseAssemblyError(
                f"component {item['draw_order']} exceeds pose canvas"
            )
        canvas.alpha_composite(crop, destination)
    return canvas


def compare_rgba(actual: Image.Image, expected: Image.Image) -> list[dict[str, Any]]:
    if actual.size != expected.size:
        raise PoseAssemblyError(f"dimensions differ: {actual.size} != {expected.size}")
    actual = actual.convert("RGBA")
    expected = expected.convert("RGBA")
    result: list[dict[str, Any]] = []
    for y in range(actual.height):
        for x in range(actual.width):
            got = actual.getpixel((x, y))
            want = expected.getpixel((x, y))
            if got != want:
                result.append({"x": x, "y": y, "actual": list(got), "expected": list(want)})
    return result


def write_contact_sheet(output: Path, pose_results: list[dict[str, Any]]) -> None:
    scale = 6
    columns = 4
    padding = 12
    label_height = 26
    cell_width = max(item["canvas_size"][0] for item in pose_results) * scale + padding * 2
    cell_height = max(item["canvas_size"][1] for item in pose_results) * scale + label_height + padding * 2
    rows = math.ceil(len(pose_results) / columns)
    sheet = Image.new("RGBA", (columns * cell_width, rows * cell_height), (28, 28, 32, 255))
    draw = ImageDraw.Draw(sheet)
    for index, result in enumerate(pose_results):
        x = (index % columns) * cell_width
        y = (index // columns) * cell_height
        image = Image.open(output / result["output"] / "reconstructed.png").convert("RGBA")
        enlarged = image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)
        sheet.alpha_composite(enlarged, (x + padding, y + label_height + padding))
        draw.text((x + padding, y + padding),
                  f"step {result['step']:02d} frame {result['frame']} "
                  f"{result['canvas_size'][0]}x{result['canvas_size'][1]}",
                  fill=(255, 255, 255, 255))
    sheet.save(output / "atlas_reconstruction_contact_sheet.png")


def emit_header(
    path: Path,
    components: list[ComponentRecord],
    pose_records: list[dict[str, Any]],
    atlas_size: tuple[int, int],
) -> None:
    lines = [
        "/* Generated by tools/pl00_component_atlas_generator.py. */",
        "/* Source metadata and artwork are preserved; this header is data only. */",
        "#ifndef FOURTH_ARMOR_PL00_COMPONENT_ATLAS_H",
        "#define FOURTH_ARMOR_PL00_COMPONENT_ATLAS_H",
        "#include <stdint.h>",
        "",
        "#define FOURTH_ARMOR_PL00_ATLAS_FORMAT_RGBA32 3",
        f"#define FOURTH_ARMOR_PL00_ATLAS_WIDTH {atlas_size[0]}",
        f"#define FOURTH_ARMOR_PL00_ATLAS_HEIGHT {atlas_size[1]}",
        f"#define FOURTH_ARMOR_PL00_COMPONENT_COUNT {len(components)}",
        f"#define FOURTH_ARMOR_PL00_POSE_COUNT {len(pose_records)}",
        "",
        "typedef struct {",
        "    uint16_t atlas_x, atlas_y, width, height;",
        "    uint16_t provenance_start, provenance_count;",
        "} SpriteComponentDef;",
        "",
        "typedef struct {",
        "    uint16_t component_id;",
        "    int16_t screen_relative_x, screen_relative_y;",
        "    int16_t source_dx, source_dy;",
        "    uint16_t draw_order;",
        "    uint8_t subtable, tile_index, horizontal_flip;",
        "} SpritePoseComponentDef;",
        "",
        "typedef struct {",
        "    const char *pose_id;",
        "    uint16_t canvas_width, canvas_height;",
        "    int16_t shared_origin_x, shared_origin_y;",
        "    int16_t bounds_left, bounds_top, bounds_right, bounds_bottom;",
        "    const SpritePoseComponentDef *components;",
        "    uint16_t component_count;",
        "} SpritePoseDef;",
        "",
        "typedef struct {",
        "    const char *character_id;",
        "    const char *atlas_asset_path;",
        "    uint16_t atlas_width, atlas_height;",
        "    uint8_t atlas_format;",
        "    int16_t ground_pivot_offset_x, ground_pivot_offset_y;",
        "    const SpriteComponentDef *components;",
        "    uint16_t component_count;",
        "    const SpritePoseDef *poses;",
        "    uint16_t pose_count;",
        "} CharacterSpriteSet;",
        "",
        "static const char *const fourth_armor_pl00_component_provenance[] = {",
    ]
    for component in components:
        for source in component.source_paths:
            lines.append(f"    {c_string(source)},")
    lines += ["};", ""]

    provenance_cursor = 0
    lines.append("static const SpriteComponentDef fourth_armor_pl00_components[] = {")
    for component in components:
        lines.append(
            f"    {{ {component.atlas_x}, {component.atlas_y}, {CELL_SIZE}, {CELL_SIZE}, "
            f"{provenance_cursor}, {len(component.source_paths)} }}, "
            f"/* component {component.component_id}: {component.rgba_sha256[:12]} */"
        )
        provenance_cursor += len(component.source_paths)
    lines += ["};", ""]

    pose_component_names: list[str] = []
    for pose_index, pose in enumerate(pose_records):
        name = f"fourth_armor_pl00_pose_{pose_index:02d}_components"
        pose_component_names.append(name)
        lines.append(f"static const SpritePoseComponentDef {name}[] = {{")
        for item in pose["components"]:
            lines.append(
                f"    {{ {item['component_id']}, {item['screen_relative_x']}, "
                f"{item['screen_relative_y']}, {item['source_dx']}, {item['source_dy']}, "
                f"{item['draw_order']}, {item['subtable']}, {item['tile_index']}, "
                f"{1 if item['horizontal_flip'] else 0} }},"
            )
        lines += ["};", ""]

    lines.append("static const SpritePoseDef fourth_armor_pl00_poses[] = {")
    for pose, name in zip(pose_records, pose_component_names):
        left, top, right, bottom = pose["canvas_bounds"]
        lines.append(
            f"    {{ {c_string(pose['pose_id'])}, {pose['canvas_size'][0]}, "
            f"{pose['canvas_size'][1]}, {pose['shared_origin'][0]}, "
            f"{pose['shared_origin'][1]}, {left}, {top}, {right}, {bottom}, "
            f"{name}, {len(pose['components'])} }},"
        )
    lines += [
        "};",
        "",
        "static const CharacterSpriteSet fourth_armor_pl00_sprite_set = {",
        '    "fourth_armor_pl00",',
        '    "rom:/X/Fourth Armor/pl00_component_atlas.sprite",',
        f"    {atlas_size[0]}, {atlas_size[1]}, FOURTH_ARMOR_PL00_ATLAS_FORMAT_RGBA32,",
        "    -1, -23, /* native ground-pivot conversion from the coordinate audit */",
        "    fourth_armor_pl00_components, FOURTH_ARMOR_PL00_COMPONENT_COUNT,",
        "    fourth_armor_pl00_poses, FOURTH_ARMOR_PL00_POSE_COUNT",
        "};",
        "",
        "#endif",
        "",
    ]
    path.write_text("\n".join(lines))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--standard-root", type=Path, default=DEFAULT_STANDARD_ROOT)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    standard_root = args.standard_root.resolve()
    output = args.out_dir.resolve()
    if output.exists() and any(output.iterdir()):
        raise PoseAssemblyError(f"refusing to overwrite non-empty output: {output}")
    steps = discover_steps(standard_root)
    if len(steps) != 14:
        raise PoseAssemblyError(f"expected 14 standard idle steps, found {len(steps)}")
    output.mkdir(parents=True, exist_ok=True)
    validation_dir = output / "validation"
    extracted_dir = validation_dir / "extracted_components"
    poses_dir = validation_dir / "poses"
    extracted_dir.mkdir(parents=True)
    poses_dir.mkdir(parents=True)

    # Resolve all metadata first and deduplicate exact decoded RGBA pixels.
    pose_records: list[dict[str, Any]] = []
    unique_by_digest: dict[str, list[ComponentRecord]] = {}
    source_component_count = 0
    for step, step_dir in steps:
        metadata_files = sorted(step_dir.glob("*.json"))
        if len(metadata_files) != 1:
            raise PoseAssemblyError(f"{step_dir}: expected one JSON, found {metadata_files}")
        metadata_path = metadata_files[0]
        pose = load_pose_definition(metadata_path)
        resolved = resolve_components(pose)
        stem = metadata_path.stem
        reference_path = step_dir / f"{stem}.png"
        if not reference_path.is_file():
            raise PoseAssemblyError(f"missing reference image: {reference_path}")
        reference = Image.open(reference_path).convert("RGBA")
        if reference.size != pose.canvas_size:
            raise PoseAssemblyError(f"reference dimensions differ: {reference_path}")
        pose_items: list[dict[str, Any]] = []
        for component in resolved:
            source_component_count += 1
            image = load_component(component.path)
            rgba = image.tobytes()
            digest = sha256_bytes(rgba)
            source_ref = str(component.path.relative_to(ROOT))
            candidates = unique_by_digest.setdefault(digest, [])
            record = next((item for item in candidates if item.rgba == rgba), None)
            if record is None:
                record = ComponentRecord(
                    component_id=-1,
                    rgba=rgba,
                    rgba_sha256=digest,
                    source_paths=[],
                    source_file_sha256=[],
                )
                candidates.append(record)
            record.source_paths.append(source_ref)
            record.source_file_sha256.append(sha256_file(component.path))
            pose_items.append({
                "component_id_pending": record,
                "draw_order": int(component.metadata["draw_order"]),
                "subtable": int(component.metadata["subtable"]),
                "tile_index": int(component.metadata["tile_index"]),
                "source_dx": int(component.metadata["dx"]),
                "source_dy": int(component.metadata["dy"]),
                "screen_relative_x": int(component.metadata["screen_relative_x"]),
                "screen_relative_y": int(component.metadata["screen_relative_y"]),
                "horizontal_flip": bool(component.metadata.get("texture_horizontal_flip", False)),
            })
        pose_records.append({
            "step": step,
            "pose_id": pose_name(step, metadata_path, pose.data),
            "metadata": str(metadata_path.relative_to(ROOT)),
            "reference": str(reference_path.relative_to(ROOT)),
            "frame": pose.data.get("frame"),
            "facing": pose.data.get("facing"),
            "shared_origin": list(pose.data.get("shared_origin", [0, 0])),
            "canvas_bounds": list(pose.canvas_bounds),
            "canvas_size": list(pose.canvas_size),
            "draw_order_subtables": pose.data.get("draw_order_subtables"),
            "components": pose_items,
        })

    # Stable IDs independent of discovery order.
    unique_components = [record for records in unique_by_digest.values() for record in records]
    unique_components.sort(key=lambda item: (item.rgba_sha256, item.source_paths[0]))
    for component_id, component in enumerate(unique_components):
        component.component_id = component_id
    record_to_id = {id(component): component.component_id for component in unique_components}
    for pose in pose_records:
        for item in pose["components"]:
            record = item.pop("component_id_pending")
            item["component_id"] = record_to_id[id(record)]
        pose["components"].sort(key=lambda item: item["draw_order"])

    if len(unique_components) != 27:
        raise PoseAssemblyError(f"expected 27 unique components, found {len(unique_components)}")

    rows = math.ceil(len(unique_components) / ATLAS_COLUMNS)
    atlas_size = (ATLAS_COLUMNS * CELL_SIZE, rows * CELL_SIZE)
    atlas = Image.new("RGBA", atlas_size, (0, 0, 0, 0))
    for index, component in enumerate(unique_components):
        component.atlas_x = (index % ATLAS_COLUMNS) * CELL_SIZE
        component.atlas_y = (index // ATLAS_COLUMNS) * CELL_SIZE
        image = Image.frombytes("RGBA", (CELL_SIZE, CELL_SIZE), component.rgba)
        atlas.alpha_composite(image, (component.atlas_x, component.atlas_y))
    atlas_path = output / "fourth_armor_pl00_component_atlas.png"
    atlas.save(atlas_path)

    # Exact extraction validation from the packed atlas.
    extraction_results: list[dict[str, Any]] = []
    components_by_id = {component.component_id: component for component in unique_components}
    for component in unique_components:
        extracted = atlas.crop((component.atlas_x, component.atlas_y,
                                component.atlas_x + CELL_SIZE, component.atlas_y + CELL_SIZE))
        extracted_path = extracted_dir / f"component_{component.component_id:03d}.png"
        extracted.save(extracted_path)
        mismatch = extracted.tobytes() != component.rgba
        extraction_results.append({
            "component_id": component.component_id,
            "atlas_rect": [component.atlas_x, component.atlas_y, CELL_SIZE, CELL_SIZE],
            "source_rgba_sha256": component.rgba_sha256,
            "extracted_rgba_sha256": sha256_bytes(extracted.tobytes()),
            "exact_mismatch": mismatch,
        })
        if mismatch:
            raise PoseAssemblyError(f"atlas extraction mismatch for component {component.component_id}")

    # Final pose validation uses only atlas crops, never original standalone components.
    pose_results: list[dict[str, Any]] = []
    for pose in pose_records:
        reconstructed = assemble_from_atlas(atlas, pose, components_by_id)
        reference = Image.open(ROOT / pose["reference"]).convert("RGBA")
        mismatches = compare_rgba(reconstructed, reference)
        pose_dir = poses_dir / f"step_{pose['step']:02d}"
        pose_dir.mkdir()
        reconstructed.save(pose_dir / "reconstructed.png")
        reconstructed.resize((reconstructed.width * 6, reconstructed.height * 6), Image.Resampling.NEAREST).save(pose_dir / "reconstructed_enlarged.png")
        reference.save(pose_dir / "reference.png")
        diff = Image.new("RGBA", reconstructed.size, (0, 0, 0, 0))
        dp = diff.load()
        for mismatch in mismatches:
            dp[mismatch["x"], mismatch["y"]] = (255, 0, 0, 255)
        diff.save(pose_dir / "pixel_diff.png")
        pose_results.append({
            "step": pose["step"],
            "pose_id": pose["pose_id"],
            "frame": pose["frame"],
            "metadata": pose["metadata"],
            "reference": pose["reference"],
            "output": str(pose_dir.relative_to(output)),
            "canvas_bounds": pose["canvas_bounds"],
            "canvas_size": pose["canvas_size"],
            "component_count": len(pose["components"]),
            "validation": {
                "exact_pixel_mismatch_count": len(mismatches),
                "mismatch_coordinates": mismatches,
            },
        })
        if mismatches:
            raise PoseAssemblyError(f"pose {pose['pose_id']} has {len(mismatches)} mismatches")

    emit_header(output / "fourth_armor_pl00_component_atlas.h", unique_components, pose_records, atlas_size)
    write_contact_sheet(output, pose_results)

    manifest = {
        "task": "Fourth Armor PL00 modular component atlas generation",
        "standard_root": str(standard_root.relative_to(ROOT)),
        "atlas_png": str(atlas_path.relative_to(ROOT)),
        "native_header": str((output / "fourth_armor_pl00_component_atlas.h").relative_to(ROOT)),
        "atlas_format": "RGBA32",
        "atlas_dimensions": list(atlas_size),
        "cell_dimensions": [CELL_SIZE, CELL_SIZE],
        "atlas_columns": ATLAS_COLUMNS,
        "atlas_rows": rows,
        "padding_pixels": 0,
        "native_ground_pivot_offset": [-1, -23],
        "native_ground_pivot_convention": (
            "draw_x = ground_x + ground_pivot_offset_x + screen_relative_x "
            "for left-facing; mirror component extent about the same pivot for right-facing; "
            "draw_y = ground_y + ground_pivot_offset_y + screen_relative_y"
        ),
        "source_component_occurrence_count": source_component_count,
        "unique_component_count": len(unique_components),
        "deduplication_key": "decoded RGBA pixel bytes, verified against SHA256 and exact bytes",
        "components": [
            {
                "component_id": component.component_id,
                "atlas_rect": [component.atlas_x, component.atlas_y, CELL_SIZE, CELL_SIZE],
                "rgba_sha256": component.rgba_sha256,
                "source_paths": component.source_paths,
                "source_file_sha256": component.source_file_sha256,
            }
            for component in unique_components
        ],
        "extraction_validation": extraction_results,
        "pose_count": len(pose_results),
        "poses": [
            {**pose, "components": [
                {**item, "component_id": item["component_id"]}
                for item in pose["components"]
            ]}
            for pose in pose_records
        ],
        "pose_validation": pose_results,
        "validation_summary": {
            "all_component_extractions_exact": True,
            "all_pose_reconstructions_exact": True,
            "missing_component_references": 0,
            "invalid_atlas_coordinates": 0,
        },
        "final_reconstruction_source": "packed atlas crops only; standalone component PNGs were not used",
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    lines = [
        "# Fourth Armor PL00 component atlas generation", "",
        f"- Source poses: `{standard_root.relative_to(ROOT)}`.",
        f"- Atlas: `{atlas_path.relative_to(ROOT)}` ({atlas_size[0]}x{atlas_size[1]} RGBA32).",
        f"- Native metadata: `{(output / 'fourth_armor_pl00_component_atlas.h').relative_to(ROOT)}`.",
        f"- 14 poses, {source_component_count} component occurrences, {len(unique_components)} unique decoded RGBA components.",
        "- Packing: deterministic 8-column row-major 16x16 cells; no resizing, filtering, rotation, or overlap.",
        "",
        "## Validation", "",
        "| Check | Result |", "|---|---:|",
        f"| Component extraction mismatches | {sum(item['exact_mismatch'] for item in extraction_results)} |",
        f"| Pose reconstruction mismatches | {sum(item['validation']['exact_pixel_mismatch_count'] for item in pose_results)} |",
        "| Missing component references | 0 |",
        "| Invalid atlas coordinates | 0 |", "",
        "Final pose reconstruction sampled only the packed atlas and used generated pose metadata.",
        "The original PNGs and production filesystem were not modified.",
        "",
        "| Step | Frame | Canvas | Components | Mismatches |",
        "|---:|---:|:---:|---:|---:|",
    ]
    for pose in pose_results:
        lines.append(f"| {pose['step']:02d} | {pose['frame']} | {pose['canvas_size'][0]}x{pose['canvas_size'][1]} | {pose['component_count']} | {pose['validation']['exact_pixel_mismatch_count']} |")
    (output / "validation_report.md").write_text("\n".join(lines) + "\n")
    print(json.dumps({
        "output": str(output),
        "atlas": list(atlas_size),
        "poses": len(pose_results),
        "source_component_occurrences": source_component_count,
        "unique_components": len(unique_components),
        "component_extraction_mismatches": 0,
        "pose_reconstruction_mismatches": 0,
    }, indent=2))


if __name__ == "__main__":
    try:
        main()
    except PoseAssemblyError as exc:
        raise SystemExit(str(exc))
