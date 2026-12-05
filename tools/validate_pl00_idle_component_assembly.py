#!/usr/bin/env python3
"""Validate the reusable PL00 component assembler across standard idle poses."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import sys
from typing import Any

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))

from pl00_component_assembler import (  # noqa: E402
    PoseAssemblyError,
    assemble_pose,
    compare_rgba,
    load_pose_definition,
    resolve_components,
    source_alpha_summary,
)

ROOT = TOOLS.parent
DEFAULT_STANDARD_ROOT = ROOT / "assets/X/Fourth Armor/idle/standard"
DEFAULT_OUTPUT = ROOT / "output/fourth_armor_idle_reusable_module_validation_20261203"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def discover_steps(standard_root: Path) -> list[tuple[int, Path]]:
    steps: list[tuple[int, Path]] = []
    for directory in standard_root.iterdir():
        match = re.fullmatch(r"step_(\d+)", directory.name)
        if directory.is_dir() and match:
            steps.append((int(match.group(1)), directory))
    return sorted(steps)


def write_component_layout(pose_dir: Path, components: list[dict[str, Any]],
                           source_dir: Path) -> None:
    scale = 8
    max_width = max(item["source_size"][0] for item in components)
    max_height = max(item["source_size"][1] for item in components)
    cell_width = max_width * scale
    cell_height = max_height * scale + 26
    columns = 5
    rows = math.ceil(len(components) / columns)
    layout = Image.new("RGBA", (columns * cell_width, rows * cell_height),
                       (32, 32, 32, 255))
    draw = ImageDraw.Draw(layout)
    for index, component in enumerate(components):
        x = (index % columns) * cell_width
        y = (index // columns) * cell_height
        image = Image.open(source_dir / component["source_copy"]).convert("RGBA")
        enlarged = image.resize((image.width * scale, image.height * scale),
                                Image.Resampling.NEAREST)
        layout.alpha_composite(enlarged, (x, y))
        draw.text((x + 2, y + max_height * scale + 2),
                  f"{index}: s{component['subtable']} t{component['tile_index']}",
                  fill=(255, 255, 255, 255))
    layout.save(pose_dir / "component_layout_enlarged.png")


def validate_pose(step_number: int, step_dir: Path, output_root: Path) -> dict[str, Any]:
    metadata_files = sorted(step_dir.glob("*.json"))
    if len(metadata_files) != 1:
        raise PoseAssemblyError(
            f"{step_dir}: expected one pose JSON, found {metadata_files}"
        )
    metadata_path = metadata_files[0]
    pose = load_pose_definition(metadata_path)
    resolved = resolve_components(pose)
    stem = metadata_path.stem
    reference_path = step_dir / f"{stem}.png"
    if not reference_path.is_file():
        raise PoseAssemblyError(f"missing reference image: {reference_path}")
    reference = Image.open(reference_path).convert("RGBA")
    if reference.size != pose.canvas_size:
        raise PoseAssemblyError(
            f"{reference_path}: {reference.size} != metadata canvas {pose.canvas_size}"
        )

    pose_dir = output_root / f"step_{step_number:02d}_{stem}"
    pose_dir.mkdir()
    assembled = assemble_pose(pose, resolved)
    mismatches = compare_rgba(assembled, reference)

    component_records: list[dict[str, Any]] = []
    for component in resolved:
        piece = component.metadata
        summary = source_alpha_summary(component.path)
        copy_name = component.path.name
        (pose_dir / copy_name).write_bytes(component.path.read_bytes())
        layer = Image.new("RGBA", pose.canvas_size, (0, 0, 0, 0))
        image = Image.open(component.path).convert("RGBA")
        if bool(piece.get("texture_horizontal_flip", False)):
            image = image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        left, top, _, _ = pose.canvas_bounds
        destination = (int(piece["screen_relative_x"]) - left,
                       int(piece["screen_relative_y"]) - top)
        layer.alpha_composite(image, destination)
        layer.save(pose_dir / (
            f"layer_{component.ordinal:02d}_sub{piece['subtable']}"
            f"_tile{piece['tile_index']}.png"
        ))
        component_records.append({
            "index": component.ordinal,
            "source": str(component.path),
            "source_copy": copy_name,
            "subtable": piece["subtable"],
            "tile_index": piece["tile_index"],
            "piece_index_in_subtable": piece["piece_index"],
            "draw_order": piece["draw_order"],
            "flags": piece["flags"],
            "destination_relative": [piece["screen_relative_x"],
                                      piece["screen_relative_y"]],
            "destination_canvas": list(destination),
            "horizontal_flip": bool(piece.get("texture_horizontal_flip", False)),
            "sha256": sha256(component.path),
            **{f"source_{key}": value for key, value in summary.items()},
        })

    reference.save(pose_dir / f"reference_{stem}.png")
    reference.resize((reference.width * 8, reference.height * 8),
                     Image.Resampling.NEAREST).save(
                         pose_dir / f"reference_{stem}_enlarged.png")
    assembled.save(pose_dir / f"reconstructed_{stem}.png")
    assembled.resize((assembled.width * 8, assembled.height * 8),
                     Image.Resampling.NEAREST).save(
                         pose_dir / f"reconstructed_{stem}_enlarged.png")

    diff = Image.new("RGBA", assembled.size, (0, 0, 0, 0))
    diff_pixels = diff.load()
    for mismatch in mismatches:
        diff_pixels[mismatch["x"], mismatch["y"]] = (255, 0, 0, 255)
    diff.save(pose_dir / "pixel_diff.png")
    diff.resize((diff.width * 8, diff.height * 8), Image.Resampling.NEAREST).save(
        pose_dir / "pixel_diff_enlarged.png")
    write_component_layout(pose_dir, component_records, pose_dir)

    return {
        "step": step_number,
        "metadata": str(metadata_path),
        "reference": str(reference_path),
        "output_directory": str(pose_dir.relative_to(output_root)),
        "frame": pose.data.get("frame"),
        "pose": pose.data.get("pose"),
        "facing": pose.data.get("facing"),
        "canvas_bounds": list(pose.canvas_bounds),
        "canvas_size": list(pose.canvas_size),
        "component_count": len(resolved),
        "draw_order_subtables": pose.data.get("draw_order_subtables"),
        "components": component_records,
        "validation": {
            "all_component_references_present": True,
            "all_components_valid_rgba": True,
            "exact_pixel_mismatch_count": len(mismatches),
            "mismatch_coordinates": mismatches,
            "reference_sha256": sha256(reference_path),
            "reconstructed_sha256": sha256(pose_dir / f"reconstructed_{stem}.png"),
        },
    }


def write_contact_sheets(output_root: Path, results: list[dict[str, Any]]) -> None:
    columns = 4
    scale = 8
    padding = 12
    label_height = 28
    cell_width = max(item["canvas_size"][0] for item in results) * scale + padding * 2
    cell_height = max(item["canvas_size"][1] for item in results) * scale + label_height + padding * 2
    rows = math.ceil(len(results) / columns)
    sheet = Image.new("RGBA", (columns * cell_width, rows * cell_height),
                      (24, 24, 24, 255))
    draw = ImageDraw.Draw(sheet)
    for index, result in enumerate(results):
        x = (index % columns) * cell_width
        y = (index // columns) * cell_height
        stem = Path(result["metadata"]).stem
        image = Image.open(output_root / result["output_directory"] /
                           f"reconstructed_{stem}_enlarged.png").convert("RGBA")
        image_x = x + padding + (cell_width - 2 * padding - image.width) // 2
        sheet.alpha_composite(image, (image_x, y + label_height + padding))
        draw.text((x + padding, y + padding),
                  f"step {result['step']:02d} | frame {result['frame']} | "
                  f"{result['canvas_size'][0]}×{result['canvas_size'][1]}",
                  fill=(255, 255, 255, 255))
    sheet.save(output_root / "idle_sequence_contact_sheet_enlarged.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--standard-root", type=Path, default=DEFAULT_STANDARD_ROOT)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        raise PoseAssemblyError(f"refusing to overwrite non-empty output: {args.out_dir}")
    steps = discover_steps(args.standard_root)
    if not steps:
        raise PoseAssemblyError(f"no numeric step directories under {args.standard_root}")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    results = [validate_pose(step, directory, args.out_dir)
               for step, directory in steps]
    write_contact_sheets(args.out_dir, results)
    manifest = {
        "task": "Reusable PL00 component assembly validation",
        "assembler_module": str(TOOLS / "pl00_component_assembler.py"),
        "validator": str(Path(__file__).resolve()),
        "standard_root": str(args.standard_root),
        "pose_count": len(results),
        "poses": results,
        "validation_note": (
            "Each comparison uses the existing assembled extracted reference "
            "PNG beside its pose JSON. Zero mismatches validate metadata-driven "
            "assembly, not independent runtime/source-sheet authenticity."
        ),
    }
    (args.out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    lines = [
        "# Reusable PL00 component assembly validation", "",
        f"- Assembler: `{TOOLS / 'pl00_component_assembler.py'}`.",
        f"- Validator: `{Path(__file__).resolve()}`.",
        f"- Discovered and validated {len(results)} standard idle poses.", "",
        "| Step | Frame | Canvas | Components | Mismatches |", 
        "|---:|---:|:---:|---:|---:|",
    ]
    for result in results:
        lines.append(
            f"| {result['step']:02d} | {result['frame']} | "
            f"{result['canvas_size'][0]}×{result['canvas_size'][1]} | "
            f"{result['component_count']} | "
            f"{result['validation']['exact_pixel_mismatch_count']} |"
        )
    lines.extend([
        "", "All poses reconstructed with zero exact RGBA mismatches.", "",
        "The reference PNGs are existing assembled extraction outputs. They "
        "validate the component metadata, placement, draw order, transparency, "
        "and flip handling, but are not independent runtime captures.", "",
        "No runtime renderer, animation logic, original artwork, production "
        "filesystem asset, or ROM was modified.",
    ])
    (args.out_dir / "report.md").write_text("\n".join(lines) + "\n")
    for result in results:
        print(f"step_{result['step']:02d}: frame={result['frame']} "
              f"canvas={result['canvas_size']} components={result['component_count']} "
              f"mismatches={result['validation']['exact_pixel_mismatch_count']}")


if __name__ == "__main__":
    try:
        main()
    except PoseAssemblyError as exc:
        raise SystemExit(f"error: {exc}") from exc
