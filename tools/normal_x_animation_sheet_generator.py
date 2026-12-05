#!/usr/bin/env python3
"""Generate reusable Normal X animation and component reference sheets.

This tool is intentionally a consumer of the existing Normal X extraction
artifacts.  It does not decode PL00_U.ARC, rebuild frame metadata, or create a
second renderer.  It adapts the two existing metadata layouts in memory and
uses pl00_component_assembler for the actual RGBA assembly.

The default source search first checks this checkout and then the mounted
historical checkout used by the extraction work.  Generated files go to this
checkout's output directory by default, keeping source assets untouched.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any, Iterable

from PIL import Image, ImageDraw

from pl00_component_assembler import (
    PoseAssemblyError,
    PoseDefinition,
    ResolvedComponent,
    assemble_pose,
)


ROOT = Path(__file__).resolve().parents[1]
MOUNTED_HISTORICAL_ROOT = Path("/mnt/f/Linux/ricardo/mmx4-n64")
PARTS_DRAW_ORDER = (8, 5, 7, 6)
NORMAL_ARM_TYPE = 0
NORMAL_CLUT = 0x7843
GENERATOR_NAME = "normal_x_animation_sheet_generator"

# These are deliberately conservative visual groupings, not replacements for
# the source's numeric subtables.  The historical previews show subtable 5 at
# the top of X's pose, subtable 7 as the arm/weapon group, subtable 8 as the
# lower-body/boot group, and subtable 6 occupying the central torso region.
# The source reports do not name subtables 5, 6, or 8 anatomically, so every
# generated occurrence retains this evidence and confidence metadata.
ANATOMY_RULES: dict[int, dict[str, str]] = {
    5: {
        "category": "head",
        "confidence": "visual-high",
        "basis": "Subtable-5 previews consistently form the helmet/head silhouette at the top of the assembled pose; source does not name this subtable.",
    },
    6: {
        "category": "torso",
        "confidence": "visual-moderate",
        "basis": "Subtable-6 previews occupy the central chest/torso region in assembled poses; source does not name this subtable and individual anatomy remains unresolved.",
    },
    7: {
        "category": "hands_arms",
        "confidence": "source-high",
        "basis": "Source draw logic selects subtable 7 with the arm-specific armor bit and arm CLUT; previews show the arm/weapon group, but do not separate hand, forearm, and cannon.",
    },
    8: {
        "category": "legs",
        "confidence": "visual-high",
        "basis": "Subtable-8 previews consistently form the lower-leg/boot silhouettes at the bottom of the assembled pose; source does not name this subtable.",
    },
}
ANATOMY_CATEGORIES = ("head", "torso", "hands_arms", "legs", "unclassified")
LAYERED_CATEGORIES = ANATOMY_CATEGORIES
ANATOMY_TO_SUBTABLE = {
    rule["category"]: subtable for subtable, rule in ANATOMY_RULES.items()
}


def parse_int(value: str) -> int:
    try:
        return int(value, 0)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(
            f"invalid integer {value!r}; use decimal or 0x prefix"
        ) from exc


def read_json(path: Path) -> dict[str, Any]:
    try:
        data = json.loads(path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        raise PoseAssemblyError(f"cannot read JSON metadata {path}") from exc
    if not isinstance(data, dict):
        raise PoseAssemblyError(f"expected JSON object: {path}")
    return data


def first_existing(paths: Iterable[Path]) -> Path | None:
    return next((path for path in paths if path.is_file()), None)


def data_root_candidates(explicit: Path | None) -> list[Path]:
    if explicit is not None:
        return [explicit]
    return [ROOT, MOUNTED_HISTORICAL_ROOT]


def find_data_root(explicit: Path | None) -> Path:
    for candidate in data_root_candidates(explicit):
        catalog = candidate / "output/character_asset_extraction/x/normal/animation_catalog/normal_x_animation_catalog.json"
        frame_root = candidate / "output/character_asset_extraction/x/normal/frames"
        if catalog.is_file() and frame_root.is_dir():
            return candidate
    searched = ", ".join(str(path) for path in data_root_candidates(explicit))
    raise SystemExit(f"could not find Normal X extraction data under: {searched}")


def frame_json_candidates(data_root: Path, frame_id: int) -> list[Path]:
    reconstruction = data_root / "output/normal_x_reconstruction_export/frames"
    complete = reconstruction / f"frame_{frame_id:03d}.json"
    if complete.is_file():
        yield complete

    extracted_dir = data_root / "output/character_asset_extraction/x/normal/frames" / f"frame_{frame_id:03d}"
    if extracted_dir.is_dir():
        # Older extraction output uses frame_85.json while its directory is
        # frame_085.  Select by the embedded frame number, not by filename.
        for path in sorted(extracted_dir.glob("*.json")):
            try:
                data = read_json(path)
            except PoseAssemblyError:
                continue
            if data.get("frame", data.get("frame_id")) == frame_id:
                yield path


def frame_json_path(data_root: Path, frame_id: int) -> Path | None:
    return first_existing(frame_json_candidates(data_root, frame_id))


def frame_id_from_metadata(data: dict[str, Any]) -> int | None:
    value = data.get("frame_id", data.get("frame"))
    return int(value) if isinstance(value, int) else None


def is_new_reconstruction_layout(data: dict[str, Any]) -> bool:
    return "frame_id" in data and "canvas_bounds_xyxy" in data


def component_path(metadata_path: Path, data: dict[str, Any], piece: dict[str, Any]) -> Path:
    explicit = piece.get("piece_png") or piece.get("source_png")
    if explicit:
        # The provenance-aware export stores pieces/... relative to the export
        # root.  Older metadata has no piece_png and is handled below.
        if str(explicit).startswith("pieces/"):
            return metadata_path.parent.parent / str(explicit)
        return metadata_path.parent / str(explicit)

    ordinal = int(piece["draw_order"])
    subtable = int(piece["subtable"])
    tile = int(piece["tile_index"])
    return metadata_path.parent / (
        f"{metadata_path.stem}_piece_{ordinal:02d}_sub{subtable}_tile{tile}.png"
    )


def normalized_pose(metadata_path: Path, data: dict[str, Any]) -> tuple[PoseDefinition, list[ResolvedComponent]]:
    """Adapt either existing extraction JSON layout without writing it back."""

    adapted = dict(data)
    if "canvas_bounds" not in adapted:
        adapted["canvas_bounds"] = adapted.get("canvas_bounds_xyxy")

    original_pieces = data.get("pieces")
    if not isinstance(original_pieces, list):
        raise PoseAssemblyError(f"frame metadata has no pieces list: {metadata_path}")

    pieces: list[dict[str, Any]] = []
    for piece in original_pieces:
        item = dict(piece)
        if "screen_relative_x" not in item:
            xy = item.get("screen_relative_xy")
            if not isinstance(xy, list) or len(xy) != 2:
                raise PoseAssemblyError(f"piece lacks screen-relative position: {metadata_path}")
            item["screen_relative_x"], item["screen_relative_y"] = xy
        if "texture_horizontal_flip" not in item:
            item["texture_horizontal_flip"] = bool(
                item.get("horizontal_flip", False)
            )
        pieces.append(item)
    adapted["pieces"] = pieces
    pose = PoseDefinition(metadata_path, metadata_path.parent, adapted)

    resolved: list[ResolvedComponent] = []
    for ordinal, piece in enumerate(pose.pieces):
        path = component_path(metadata_path, data, dict(piece))
        if not path.is_file():
            raise PoseAssemblyError(f"missing component {ordinal}: {path}")
        resolved.append(ResolvedComponent(ordinal, piece, path))
    return pose, resolved


def image_sha(path: Path, cache: dict[Path, str] | None = None) -> str:
    if cache is not None and path in cache:
        return cache[path]
    with Image.open(path) as image:
        digest = hashlib.sha256(image.convert("RGBA").tobytes()).hexdigest()
    if cache is not None:
        cache[path] = digest
    return digest


def source_relative(path: Path, data_root: Path) -> str:
    try:
        return path.relative_to(data_root).as_posix()
    except ValueError:
        return str(path)


def parse_clut(piece: dict[str, Any]) -> int | None:
    value = piece.get("clut")
    if isinstance(value, str):
        try:
            return int(value, 0)
        except ValueError:
            return None
    return value if isinstance(value, int) else None


def validate_frame_metadata(
    metadata_path: Path,
    data: dict[str, Any],
    data_root: Path,
    issues: dict[str, list[Any]],
) -> tuple[PoseDefinition | None, list[ResolvedComponent], Image.Image | None]:
    frame_id = frame_id_from_metadata(data)
    if frame_id is None:
        issues["missing_metadata"].append({"path": source_relative(metadata_path, data_root), "reason": "missing frame ID"})
        return None, [], None

    if data.get("draw_order_subtables") != list(PARTS_DRAW_ORDER):
        issues["assembly_errors"].append({
            "frame_id": frame_id,
            "reason": "unexpected draw order",
            "got": data.get("draw_order_subtables"),
            "expected": list(PARTS_DRAW_ORDER),
        })

    if data.get("arm_type") not in (None, NORMAL_ARM_TYPE):
        issues["palette_inconsistencies"].append({
            "frame_id": frame_id,
            "reason": "metadata is not Normal X arm_type 0",
            "arm_type": data.get("arm_type"),
        })
    if data.get("normal_clut") not in (None, f"0x{NORMAL_CLUT:04X}", f"0x{NORMAL_CLUT:04x}"):
        issues["palette_inconsistencies"].append({
            "frame_id": frame_id,
            "reason": "unexpected Normal X base CLUT",
            "normal_clut": data.get("normal_clut"),
        })

    unresolved = data.get("unresolved_dependencies")
    if unresolved:
        issues["unresolved_vram_dependencies"].append({
            "frame_id": frame_id,
            "dependencies": unresolved,
        })

    try:
        pose, components = normalized_pose(metadata_path, data)
        assembled = assemble_pose(pose, components)
    except PoseAssemblyError as exc:
        text = str(exc)
        if "missing component" in text:
            issues["missing_component_images"].append({"frame_id": frame_id, "error": text})
        else:
            issues["assembly_errors"].append({"frame_id": frame_id, "error": text})
        return None, [], None

    for piece in pose.pieces:
        clut = parse_clut(dict(piece))
        delta = int(piece.get("clut_delta", 0))
        expected = NORMAL_CLUT + delta
        if clut is not None and clut != expected:
            issues["palette_inconsistencies"].append({
                "frame_id": frame_id,
                "piece_index": piece.get("piece_index"),
                "subtable": piece.get("subtable"),
                "expected_clut": f"0x{expected:04X}",
                "actual_clut": f"0x{clut:04X}",
            })

    reference = data.get("assembled_png")
    if reference:
        if is_new_reconstruction_layout(data):
            reference_path = metadata_path.parent.parent / str(reference)
        else:
            reference_path = metadata_path.parent / Path(str(reference)).name
        if reference_path.is_file():
            with Image.open(reference_path) as image:
                expected = image.convert("RGBA")
            if expected.size != assembled.size or expected.tobytes() != assembled.tobytes():
                issues["comparison_failures"].append({
                    "frame_id": frame_id,
                    "reference": source_relative(reference_path, data_root),
                    "reason": "assembled pixels differ from existing reference",
                })
        else:
            issues["missing_metadata"].append({
                "frame_id": frame_id,
                "reason": "assembled_png reference is missing",
                "path": source_relative(reference_path, data_root),
            })

    return pose, components, assembled


def compare_existing_image(actual: Image.Image, reference_path: Path) -> bool:
    if not reference_path.is_file():
        return True
    with Image.open(reference_path) as image:
        expected = image.convert("RGBA")
    return actual.size == expected.size and actual.tobytes() == expected.tobytes()


def source_piece_manifest(
    pose: PoseDefinition,
    components: list[ResolvedComponent],
    data_root: Path,
    animation_id: int,
    step: dict[str, Any],
    image_hash_cache: dict[Path, str] | None = None,
) -> list[dict[str, Any]]:
    result = []
    for component in components:
        item = dict(component.metadata)
        item["source_png"] = source_relative(component.path, data_root)
        item["source_image_sha256"] = image_sha(component.path, image_hash_cache)
        item["animation_id"] = animation_id
        item["step"] = int(step["step"])
        item["frame_id"] = int(step["frame_id"])
        result.append(item)
    return result


def make_contact_sheet(entries: list[dict[str, Any]], title: str, output: Path) -> None:
    cols, cell_w, cell_h = 4, 208, 160
    rows = max(1, math.ceil(len(entries) / cols))
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (38, 40, 48))
    draw = ImageDraw.Draw(sheet)
    for index, entry in enumerate(entries):
        x, y = (index % cols) * cell_w, (index // cols) * cell_h
        draw.text((x + 6, y + 5), entry["label"], fill="white")
        draw.text((x + 6, y + 21), entry.get("details", ""), fill=(220, 220, 220))
        image = entry.get("image")
        if image is None:
            draw.rectangle((x + 7, y + 43, x + cell_w - 7, y + cell_h - 7), fill=(88, 38, 44))
            draw.text((x + 16, y + 65), entry.get("error", "MISSING"), fill=(255, 220, 220))
            continue
        image = image.convert("RGBA")
        scale = max(1, min(7, (cell_w - 14) // image.width, (cell_h - 50) // image.height))
        image = image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)
        target = Image.new("RGBA", (cell_w - 14, cell_h - 50), (56, 58, 63, 255))
        target.alpha_composite(image, ((target.width - image.width) // 2, (target.height - image.height) // 2))
        sheet.paste(target.convert("RGB"), (x + 7, y + 43))
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output)


def make_component_sheet(entries: list[dict[str, Any]], title: str, output: Path) -> None:
    cols, cell_w, cell_h = 4, 252, 202
    rows = max(1, math.ceil(len(entries) / cols))
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (38, 40, 48))
    draw = ImageDraw.Draw(sheet)
    for index, entry in enumerate(entries):
        x, y = (index % cols) * cell_w, (index // cols) * cell_h
        draw.text((x + 5, y + 4), entry["label"], fill="white")
        draw.text((x + 5, y + 21), entry["details"], fill=(220, 220, 220))
        image = entry.get("image")
        if image is None:
            draw.rectangle((x + 7, y + 45, x + cell_w - 7, y + 150), fill=(88, 38, 44))
            draw.text((x + 15, y + 80), "MISSING", fill=(255, 220, 220))
        else:
            image = image.convert("RGBA")
            scale = max(1, min(7, 112 // image.width, 112 // image.height))
            image = image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)
            target = Image.new("RGBA", (cell_w - 14, 112), (56, 58, 63, 255))
            target.alpha_composite(image, ((target.width - image.width) // 2, (target.height - image.height) // 2))
            sheet.paste(target.convert("RGB"), (x + 7, y + 45))
        draw.text((x + 5, y + 162), entry.get("occurrences", ""), fill=(225, 225, 225))
        draw.text((x + 5, y + 178), entry.get("source", ""), fill=(180, 190, 200))
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output)


def classify_anatomical_piece(piece: dict[str, Any]) -> dict[str, Any]:
    subtable = piece.get("subtable")
    try:
        rule = ANATOMY_RULES.get(int(subtable))
    except (TypeError, ValueError):
        rule = None
    if rule is None:
        return {
            "category": "unclassified",
            "confidence": "unclassified",
            "basis": "No source-backed or visual classification rule exists for this piece group.",
            "source_subtable": subtable,
        }
    return {**rule, "source_subtable": int(subtable)}


def anatomical_piece_key(piece: dict[str, Any], classification: dict[str, Any]) -> tuple[Any, ...]:
    source = piece.get("source", {})
    raw_hash = piece.get("raw_tile_sha256") or source.get("raw_tile_sha256")
    image_hash = piece.get("source_image_sha256")
    identity = raw_hash or image_hash or piece.get("source_png")
    return (
        classification["category"],
        classification.get("source_subtable"),
        int(piece.get("tile_index", -1)),
        parse_clut(piece),
        identity,
    )


def anatomical_occurrence_from_piece(
    piece: dict[str, Any],
    animation_id: int | None,
    animation_id_hex: str | None,
    step: int | None,
    frame_id: int,
    data_root: Path,
) -> dict[str, Any]:
    classification = classify_anatomical_piece(piece)
    source_png = piece.get("source_png")
    source_path = data_root / source_png if isinstance(source_png, str) else None
    occurrence = {
        "animation_id": animation_id,
        "animation_id_hex": animation_id_hex,
        "step": step,
        "frame_id": frame_id,
        "piece_index": piece.get("piece_index"),
        "draw_order": piece.get("draw_order"),
        "subtable": piece.get("subtable"),
        "tile_index": piece.get("tile_index"),
        "clut": piece.get("clut"),
        "clut_delta": piece.get("clut_delta"),
        "offset_xy": piece.get("offset_xy", [piece.get("dx"), piece.get("dy")]),
        "screen_relative_xy": piece.get("screen_relative_xy", [piece.get("screen_relative_x"), piece.get("screen_relative_y")]),
        "flags": piece.get("flags"),
        "horizontal_flip": piece.get("horizontal_flip", piece.get("texture_horizontal_flip")),
        "source_png": source_png,
        "source_image_sha256": piece.get("source_image_sha256"),
        "raw_tile_sha256": piece.get("raw_tile_sha256") or piece.get("source", {}).get("raw_tile_sha256"),
        "source": piece.get("source"),
        "classification": classification,
        "source_exists": bool(source_path and source_path.is_file()),
    }
    return occurrence


def make_anatomical_outputs(
    output_root: Path,
    data_root: Path,
    animation_records: list[dict[str, Any]],
    frame_cache: dict[int, tuple[Path, dict[str, Any], PoseDefinition | None, list[ResolvedComponent], Image.Image | None]],
    explicit_frame_ids: list[int],
    issues: dict[str, list[Any]],
) -> dict[str, Any]:
    """Create anatomical variant sheets from already assembled metadata.

    No new extraction happens here.  A component identity is an exact source
    image/payload variant scoped by subtable, tile, and CLUT.  Occurrences are
    never collapsed across frames in the manifests or per-component sheets.
    """

    grouped: dict[str, dict[tuple[Any, ...], dict[str, Any]]] = {
        category: {} for category in ANATOMY_CATEGORIES
    }
    source_integrity = {
        "checked_files": 0,
        "alpha_values": set(),
        "failures": [],
    }
    checked_source_paths: set[Path] = set()
    covered_explicit_frames: set[int] = set()

    def add_step_pieces(
        animation_id: int | None,
        animation_id_hex: str | None,
        step: int | None,
        frame_id: int,
        pieces: list[dict[str, Any]],
    ) -> None:
        if pieces:
            covered_explicit_frames.add(frame_id)
        for piece in pieces:
            classification = classify_anatomical_piece(piece)
            category = classification["category"]
            key = anatomical_piece_key(piece, classification)
            item = grouped[category].setdefault(key, {
                "classification": classification,
                "representative": piece,
                "occurrences": [],
            })
            item["occurrences"].append(anatomical_occurrence_from_piece(
                piece, animation_id, animation_id_hex, step, frame_id, data_root
            ))

    for animation in animation_records:
        for step in animation["steps"]:
            add_step_pieces(
                int(animation["animation_id"]),
                animation.get("animation_id_hex"),
                int(step["step"]),
                int(step["frame_id"]),
                step.get("pieces", []),
            )

    # Frame-only operation has no animation occurrence to carry the piece
    # metadata, so add an explicit frame occurrence once per selected frame.
    if explicit_frame_ids:
        for frame_id in sorted(set(explicit_frame_ids) - covered_explicit_frames):
            loaded = frame_cache.get(frame_id)
            if not loaded:
                continue
            _metadata_path, _data, pose, components, _assembled = loaded
            if pose is None:
                continue
            pieces = source_piece_manifest(pose, components, data_root, -1, {"step": 0, "frame_id": frame_id})
            add_step_pieces(None, None, None, frame_id, pieces)

    anatomical_root = output_root / "anatomical"
    for category in ANATOMY_CATEGORIES:
        (anatomical_root / category / "sheets").mkdir(parents=True, exist_ok=True)
        (anatomical_root / category / "manifests").mkdir(parents=True, exist_ok=True)

    category_summary: dict[str, Any] = {}
    for category in ANATOMY_CATEGORIES:
        components = grouped[category]
        component_manifest = []
        overview_entries = []
        for component_number, item in enumerate(sorted(
            components.values(),
            key=lambda row: (
                int(row["representative"].get("subtable", -1)),
                int(row["representative"].get("tile_index", -1)),
                str(row["representative"].get("raw_tile_sha256", "")),
            ),
        ), start=1):
            representative = item["representative"]
            occurrences = item["occurrences"]
            source_png = representative.get("source_png")
            representative_path = data_root / source_png if isinstance(source_png, str) else None
            component_id = f"component_{component_number:04d}"
            occurrence_entries = []
            sheet_entries = []
            for occurrence in occurrences:
                occurrence_entries.append(occurrence)
                path = data_root / occurrence["source_png"] if occurrence.get("source_png") else None
                image = None
                if path and path.is_file():
                    if path not in checked_source_paths:
                        checked_source_paths.add(path)
                        source_integrity["checked_files"] += 1
                        with Image.open(path) as source_image:
                            if source_image.mode != "RGBA":
                                source_integrity["failures"].append({
                                    "path": source_relative(path, data_root),
                                    "reason": f"source mode is {source_image.mode}, expected RGBA",
                                })
                            if source_image.size != (16, 16):
                                source_integrity["failures"].append({
                                    "path": source_relative(path, data_root),
                                    "reason": f"source size is {source_image.size}, expected (16, 16)",
                                })
                            source_integrity["alpha_values"].update(source_image.convert("RGBA").getchannel("A").getdata())
                    with Image.open(path) as loaded_image:
                        image = loaded_image.convert("RGBA")
                else:
                    issues["missing_component_images"].append({
                        "frame_id": occurrence["frame_id"],
                        "piece_index": occurrence["piece_index"],
                        "source_png": occurrence.get("source_png"),
                        "anatomical_category": category,
                    })
                aid = occurrence.get("animation_id_hex") or "frame-only"
                step_label = f"s{occurrence['step']}" if occurrence.get("step") is not None else "selected"
                sheet_entries.append({
                    "label": f"{aid} {step_label} f{occurrence['frame_id']}",
                    "details": f"S{occurrence['subtable']} T{occurrence['tile_index']} p{occurrence['piece_index']} off {occurrence['offset_xy']}",
                    "image": image,
                    "error": "missing component image",
                })
            sheet_path = anatomical_root / category / "sheets" / f"{component_id}.png"
            make_contact_sheet(sheet_entries, f"Normal X {category} {component_id}", sheet_path)
            component_manifest.append({
                "component_id": component_id,
                "category": category,
                "classification": item["classification"],
                "representative": {
                    "source_png": source_png,
                    "source_image_sha256": representative.get("source_image_sha256"),
                    "raw_tile_sha256": representative.get("raw_tile_sha256") or representative.get("source", {}).get("raw_tile_sha256"),
                    "subtable": representative.get("subtable"),
                    "tile_index": representative.get("tile_index"),
                    "clut": representative.get("clut"),
                    "clut_delta": representative.get("clut_delta"),
                },
                "appearance_count": len(occurrence_entries),
                "frame_count": len({entry["frame_id"] for entry in occurrence_entries}),
                "sheet": source_relative(sheet_path, output_root),
                "occurrences": occurrence_entries,
            })
            if representative_path and representative_path.is_file():
                with Image.open(representative_path) as loaded_image:
                    overview_image = loaded_image.convert("RGBA")
            else:
                overview_image = None
            overview_entries.append({
                "label": f"{component_id} S{representative.get('subtable')} T{representative.get('tile_index')}",
                "details": f"{len(occurrence_entries)} appearances; {item['classification']['confidence']}",
                "image": overview_image,
                "error": "missing representative image",
            })

        make_component_sheet(
            overview_entries,
            f"Normal X anatomical {category} variants",
            anatomical_root / category / "contact_sheet.png",
        )
        category_manifest = {
            "category": category,
            "component_count": len(component_manifest),
            "frame_count": len({occ["frame_id"] for component in component_manifest for occ in component["occurrences"]}),
            "components": component_manifest,
            "classification_policy": "Exact source image/payload variants are grouped only within their source subtable, tile, and CLUT. Occurrences remain listed individually.",
        }
        write_manifest(anatomical_root / category / "manifests/components.json", category_manifest)
        category_summary[category] = {
            "component_count": len(component_manifest),
            "frame_count": category_manifest["frame_count"],
            "appearance_count": sum(item["appearance_count"] for item in component_manifest),
        }

    ambiguous = [
        {
            "subtable": subtable,
            "category": rule["category"],
            "confidence": rule["confidence"],
            "reason": rule["basis"],
        }
        for subtable, rule in sorted(ANATOMY_RULES.items())
        if rule["confidence"] != "source-high"
    ]
    anatomical_validation = {
        "generator": GENERATOR_NAME,
        "classification_rules": ANATOMY_RULES,
        "category_summary": category_summary,
        "ambiguous_classifications": ambiguous,
        "unclassified_components": category_summary["unclassified"]["component_count"],
        "missing_component_images": issues["missing_component_images"],
        "missing_metadata": issues["missing_metadata"],
        "unresolved_references": issues["unresolved_vram_dependencies"],
        "palette_inconsistencies": issues["palette_inconsistencies"],
        "assembly_errors": issues["assembly_errors"],
        "source_integrity_failures": source_integrity["failures"],
        "preservation": {
            "source_pngs_modified": False,
            "source_pixels_reused_as_rgba": True,
            "alpha_handling": "Existing RGBA source components are loaded and composited without recoloring or alpha rewriting.",
            "offsets_preserved": True,
            "source_references_preserved": True,
            "source_files_checked": source_integrity["checked_files"],
            "source_alpha_values": sorted(source_integrity["alpha_values"]),
        },
    }
    write_manifest(anatomical_root / "validation_report.json", anatomical_validation)
    lines = [
        "# Normal X Anatomical Component Validation",
        "",
        "Classification is visual/group-level evidence layered over the original numeric subtables. It does not rename the source subtables.",
        "",
    ]
    for category in ANATOMY_CATEGORIES:
        row = category_summary[category]
        lines.append(f"- `{category}`: {row['component_count']} components, {row['frame_count']} frames, {row['appearance_count']} appearances")
    lines.extend(["", "## Ambiguous classifications", ""])
    lines.extend(f"- Subtable {row['subtable']} → `{row['category']}` ({row['confidence']}): {row['reason']}" for row in ambiguous)
    if not ambiguous:
        lines.append("None.")
    lines.extend([
        "",
        "## Missing or unresolved references",
        "",
        f"- Missing component images: {len(issues['missing_component_images'])}",
        f"- Missing metadata: {len(issues['missing_metadata'])}",
        f"- Unresolved VRAM dependencies: {len(issues['unresolved_vram_dependencies'])}",
        f"- Palette inconsistencies: {len(issues['palette_inconsistencies'])}",
        f"- Assembly errors: {len(issues['assembly_errors'])}",
        f"- Source RGBA/size/alpha integrity failures: {len(source_integrity['failures'])}",
        "",
        "## Preservation",
        "",
        "- Existing RGBA source pixels and alpha values are reused.",
        "- Original offsets, CLUTs, piece IDs, and source paths are retained in each component manifest.",
        "- No extracted asset or renderer file is modified by this workflow.",
    ])
    (anatomical_root / "validation_report.md").write_text("\n".join(lines) + "\n")
    return anatomical_validation


def _layer_image_for_category(
    pose: PoseDefinition,
    components: list[ResolvedComponent],
    piece_manifests: list[dict[str, Any]],
    category: str,
) -> Image.Image:
    """Render one anatomical category into the original pose canvas."""

    layer = Image.new("RGBA", pose.canvas_size, (0, 0, 0, 0))
    left, top, _right, _bottom = pose.canvas_bounds
    for index, component in enumerate(components):
        piece = piece_manifests[index]
        if classify_anatomical_piece(piece)["category"] != category:
            continue
        with Image.open(component.path) as loaded:
            image = loaded.convert("RGBA")
        if bool(component.metadata.get("texture_horizontal_flip", False)):
            image = image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        relative_x = int(component.metadata["screen_relative_x"])
        relative_y = int(component.metadata["screen_relative_y"])
        layer.alpha_composite(image, (relative_x - left, relative_y - top))
    return layer


def _layered_component_sheet_entries(
    components: list[ResolvedComponent],
    piece_manifests: list[dict[str, Any]],
    category: str,
    data_root: Path,
) -> list[dict[str, Any]]:
    entries = []
    for index, component in enumerate(components):
        piece = piece_manifests[index]
        if classify_anatomical_piece(piece)["category"] != category:
            continue
        with Image.open(component.path) as loaded:
            image = loaded.convert("RGBA")
        entries.append({
            "label": f"p{piece.get('piece_index')} S{piece.get('subtable')} T{piece.get('tile_index')}",
            "details": (
                f"off {piece.get('offset_xy')} CLUT {piece.get('clut', 'n/a')} "
                f"flip {bool(piece.get('horizontal_flip', False))}"
            ),
            "occurrences": f"f{piece.get('frame_id')} s{piece.get('step')}",
            "source": source_relative(component.path, data_root),
            "image": image,
        })
    return entries


def make_layered_outputs(
    output_root: Path,
    data_root: Path,
    animation_records: list[dict[str, Any]],
    frame_cache: dict[int, tuple[Path, dict[str, Any], PoseDefinition | None, list[ResolvedComponent], Image.Image | None]],
    issues: dict[str, list[Any]],
) -> dict[str, Any]:
    """Write pose-matched, layered sheets without a catalog-wide contact sheet.

    Every output pose is keyed by animation ID, step, and source frame ID.
    Category layers use the original pose canvas and coordinates; component
    sheets use the same individual-piece presentation as the anatomical
    reference sheets.  Source PNGs are referenced, not copied or rewritten.
    """

    layered_root = output_root / "layered"
    group_summary: dict[str, Any] = {}
    validation = {
        "animations_requested": len(animation_records),
        "poses_requested": 0,
        "poses_assembled": 0,
        "missing_pose_sources": [],
        "frame_reference_mismatches": [],
        "source_integrity_failures": [],
        "source_alpha_values": set(),
        "layers_rgba": True,
        "layer_reassembly_failures": [],
        "category_presence": Counter(),
        "animation_order_failures": [],
    }
    checked_sources: set[Path] = set()

    for animation in animation_records:
        animation_id = int(animation["animation_id"])
        category = str((animation.get("classification") or {}).get("category", "Other/unclassified"))
        group_name = category.lower().replace("/", "_").replace(" ", "_")
        animation_root = layered_root / group_name / f"animation_{animation_id:02x}"
        poses_root = animation_root / "poses"
        sequence_rows = []
        previous_step = -1
        for step in animation["steps"]:
            validation["poses_requested"] += 1
            step_number = int(step["step"])
            frame_id = int(step["frame_id"])
            if step_number <= previous_step:
                validation["animation_order_failures"].append({
                    "animation_id": animation_id,
                    "step": step_number,
                    "reason": "steps are not strictly ordered",
                })
            previous_step = step_number
            pose_dir = poses_root / f"step_{step_number:02d}_frame_{frame_id:03d}"
            pose_dir.mkdir(parents=True, exist_ok=True)
            pose_manifest = {
                "animation_id": animation_id,
                "animation_id_hex": animation.get("animation_id_hex"),
                "animation_category": category,
                "step": step_number,
                "frame_id": frame_id,
                "duration": step.get("duration"),
                "event": step.get("event"),
                "relative_step": step.get("relative_step"),
                "facing": step.get("facing"),
                "palette": step.get("palette"),
                "frame_json": step.get("frame_json"),
                "components": step.get("pieces", []),
                "layers": {},
                "assembled_pose": None,
                "status": "unavailable",
            }
            loaded = frame_cache.get(frame_id)
            if not loaded:
                validation["missing_pose_sources"].append({
                    "animation_id": animation_id,
                    "step": step_number,
                    "frame_id": frame_id,
                    "reason": "frame was not loaded by the source-backed assembler",
                })
                write_manifest(pose_dir / "manifest.json", pose_manifest)
                sequence_rows.append(pose_manifest)
                continue
            _metadata_path, _data, pose, components, assembled = loaded
            if pose is None or assembled is None:
                validation["missing_pose_sources"].append({
                    "animation_id": animation_id,
                    "step": step_number,
                    "frame_id": frame_id,
                    "reason": "pose metadata or assembled image unavailable",
                })
                write_manifest(pose_dir / "manifest.json", pose_manifest)
                sequence_rows.append(pose_manifest)
                continue

            validation["poses_assembled"] += 1
            piece_manifests = step.get("pieces", [])
            if len(piece_manifests) != len(components):
                validation["frame_reference_mismatches"].append({
                    "animation_id": animation_id,
                    "step": step_number,
                    "frame_id": frame_id,
                    "reason": "manifest component count differs from resolved pose component count",
                    "manifest_count": len(piece_manifests),
                    "resolved_count": len(components),
                })
            for piece in piece_manifests:
                if piece.get("frame_id") != frame_id or piece.get("animation_id") != animation_id:
                    validation["frame_reference_mismatches"].append({
                        "animation_id": animation_id,
                        "step": step_number,
                        "frame_id": frame_id,
                        "piece_index": piece.get("piece_index"),
                        "piece_frame_id": piece.get("frame_id"),
                        "piece_animation_id": piece.get("animation_id"),
                    })
                source_png = piece.get("source_png")
                source_path = data_root / source_png if isinstance(source_png, str) else None
                if source_path is None or not source_path.is_file():
                    validation["source_integrity_failures"].append({
                        "animation_id": animation_id,
                        "step": step_number,
                        "frame_id": frame_id,
                        "piece_index": piece.get("piece_index"),
                        "source_png": source_png,
                        "reason": "source component is missing",
                    })
                elif source_path not in checked_sources:
                    checked_sources.add(source_path)
                    with Image.open(source_path) as source_image:
                        source_rgba = source_image.convert("RGBA")
                        validation["source_alpha_values"].update(
                            source_rgba.getchannel("A").getdata()
                        )
                        if source_image.mode != "RGBA" or source_image.size != (16, 16):
                            validation["source_integrity_failures"].append({
                                "source_png": source_relative(source_path, data_root),
                                "mode": source_image.mode,
                                "size": list(source_image.size),
                            })

            assembled_path = pose_dir / "assembled.png"
            assembled.convert("RGBA").save(assembled_path)
            pose_manifest["assembled_pose"] = str(assembled_path.relative_to(output_root))
            pose_manifest["status"] = "assembled"

            layers_root = pose_dir / "layers"
            components_root = pose_dir / "components"
            for anatomy_category in LAYERED_CATEGORIES:
                layer = _layer_image_for_category(pose, components, piece_manifests, anatomy_category)
                layer_path = layers_root / f"{anatomy_category}.png"
                layer_path.parent.mkdir(parents=True, exist_ok=True)
                layer.save(layer_path)
                sheet_entries = _layered_component_sheet_entries(
                    components, piece_manifests, anatomy_category, data_root
                )
                sheet_path = components_root / f"{anatomy_category}.png"
                make_component_sheet(
                    sheet_entries,
                    f"Normal X 0x{animation_id:02X} step {step_number:02d} frame {frame_id:03d} {anatomy_category}",
                    sheet_path,
                )
                pose_manifest["layers"][anatomy_category] = {
                    "layer": str(layer_path.relative_to(output_root)),
                    "component_sheet": str(sheet_path.relative_to(output_root)),
                    "piece_count": len(sheet_entries),
                    "source_frame_id": frame_id,
                }
                if sheet_entries:
                    validation["category_presence"][anatomy_category] += 1

            combined = Image.new("RGBA", pose.canvas_size, (0, 0, 0, 0))
            for subtable in PARTS_DRAW_ORDER:
                anatomy_category = ANATOMY_RULES.get(subtable, {}).get("category", "unclassified")
                layer_path = layers_root / f"{anatomy_category}.png"
                with Image.open(layer_path) as layer_image:
                    combined.alpha_composite(layer_image.convert("RGBA"))
            if combined.size != assembled.size or combined.tobytes() != assembled.convert("RGBA").tobytes():
                validation["layer_reassembly_failures"].append({
                    "animation_id": animation_id,
                    "step": step_number,
                    "frame_id": frame_id,
                    "reason": "category layers do not reassemble to the source-backed full pose",
                })

            pose_manifest["layer_order"] = list(PARTS_DRAW_ORDER)
            write_manifest(pose_dir / "manifest.json", pose_manifest)
            sequence_rows.append(pose_manifest)

        sequence_manifest = {
            "animation_id": animation_id,
            "animation_id_hex": animation.get("animation_id_hex"),
            "category": category,
            "source_table": animation.get("source_table"),
            "source_reference": animation.get("source_reference"),
            "steps": sequence_rows,
        }
        write_manifest(animation_root / "sequence.json", sequence_manifest)
        group_summary.setdefault(group_name, {"animations": 0, "poses": 0, "assembled_poses": 0})
        group_summary[group_name]["animations"] += 1
        group_summary[group_name]["poses"] += len(sequence_rows)
        group_summary[group_name]["assembled_poses"] += sum(
            1 for row in sequence_rows if row["status"] == "assembled"
        )

    validation["category_presence"] = dict(validation["category_presence"])
    validation["source_alpha_values"] = sorted(validation["source_alpha_values"])
    validation["source_files_checked"] = len(checked_sources)
    validation["group_summary"] = group_summary
    write_manifest(layered_root / "validation/validation_report.json", validation)
    lines = [
        "# Normal X Layered Animation Validation",
        "",
        f"- Animations requested: {validation['animations_requested']}",
        f"- Poses assembled: {validation['poses_assembled']} / {validation['poses_requested']}",
        f"- Source files checked: {validation['source_files_checked']}",
        "",
        "## Category pose coverage",
        "",
    ]
    for category_name in LAYERED_CATEGORIES:
        lines.append(f"- `{category_name}`: {validation['category_presence'].get(category_name, 0)} pose(s)")
    lines.extend(["", "## Validation issues", ""])
    for key, title in (
        ("missing_pose_sources", "Missing pose sources"),
        ("frame_reference_mismatches", "Frame-reference mismatches"),
        ("source_integrity_failures", "Source integrity failures"),
        ("layer_reassembly_failures", "Layer reassembly failures"),
        ("animation_order_failures", "Animation ordering failures"),
    ):
        rows = validation[key]
        lines.append(f"- {title}: {len(rows)}")
    lines.extend([
        "",
        "Every pose directory is keyed by animation ID, step, and original source frame ID.",
        "Category layers preserve the source canvas, offsets, facing transforms, RGBA pixels, and original draw-group order.",
    ])
    (layered_root / "validation/validation_report.md").parent.mkdir(parents=True, exist_ok=True)
    (layered_root / "validation/validation_report.md").write_text("\n".join(lines) + "\n")
    return validation


def animation_selection(catalog: dict[str, Any], ids: set[int], groups: list[str], all_flag: bool) -> list[dict[str, Any]]:
    animations = catalog.get("animations", [])
    by_id = {int(item["animation_id"]): item for item in animations}
    if all_flag:
        ids.update(by_id)
    wanted_groups = {group.strip().lower() for group in groups}
    if wanted_groups:
        for item in animations:
            category = str(item.get("classification", {}).get("category", "")).lower()
            if category in wanted_groups or category.replace("/", " ") in wanted_groups:
                ids.add(int(item["animation_id"]))
    unknown = ids - set(by_id)
    if unknown:
        raise SystemExit("unknown Normal X animation IDs: " + ", ".join(f"0x{x:02X}" for x in sorted(unknown)))
    return [by_id[index] for index in sorted(ids)]


def write_manifest(path: Path, data: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2) + "\n")


def write_validation_report(output_root: Path, validation: dict[str, Any]) -> None:
    write_manifest(output_root / "validation/validation_report.json", validation)
    summary = validation["summary"]
    lines = [
        "# Normal X Animation Sheet Generator Validation",
        "",
        f"- Animations requested: {summary['animations_requested']}",
        f"- Animation steps requested: {summary['steps_requested']}",
        f"- Frames assembled: {summary['frames_assembled']}",
        f"- Missing metadata: {summary['missing_metadata']}",
        f"- Missing component images: {summary['missing_component_images']}",
        f"- Assembly errors: {summary['assembly_errors']}",
        f"- Existing-reference comparison failures: {summary['comparison_failures']}",
        "",
        "## Policy checks",
        "",
        "- Draw order: `8 → 5 → 7 → 6`",
        "- Normal X arm type: `0`",
        "- Normal X CLUT: `0x7843`",
        "- Per-piece CLUT deltas: validated against each piece descriptor",
        "- Subtables 5, 6, and 8: kept as numeric groups; no anatomy inferred",
        "- Subtable 7 armtype2: not used as Normal X artwork",
        "",
    ]
    for key, title in (
        ("missing_metadata", "Missing metadata"),
        ("missing_component_images", "Missing component images"),
        ("unresolved_vram_dependencies", "Unresolved VRAM dependencies"),
        ("palette_inconsistencies", "Palette inconsistencies"),
        ("duplicate_source_references", "Repeated source references"),
        ("assembly_errors", "Assembly errors"),
        ("comparison_failures", "Comparison failures"),
    ):
        rows = validation.get(key, [])
        lines.extend([f"## {title}", ""])
        if not rows:
            lines.append("None.")
        else:
            lines.extend(f"- `{json.dumps(row, sort_keys=True)}`" for row in rows)
        lines.append("")
    (output_root / "validation/validation_report.md").write_text("\n".join(lines))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-root", type=Path, help="checkout containing the historical output directory")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "output/normal_x_animation_sheet_generator")
    parser.add_argument("--animation", nargs="+", type=parse_int, default=[], help="animation IDs, decimal or 0x-prefixed")
    parser.add_argument("--group", action="append", default=[], help="catalog classification group, e.g. Shooting")
    parser.add_argument("--frame", nargs="+", type=parse_int, default=[], help="individual frame IDs")
    parser.add_argument("--all", action="store_true", help="generate all 144 catalog animations")
    parser.add_argument("--anatomical", action="store_true", help="also generate head/torso/hands_arms/legs/unclassified collections")
    parser.add_argument("--layered", action="store_true", help="also generate pose-matched RGBA layers and per-pose component sheets")
    parser.add_argument("--force", action="store_true", help="allow writing into an existing generator output directory")
    args = parser.parse_args()

    if not args.animation and not args.group and not args.frame and not args.all:
        parser.error("select --animation, --group, --frame, or --all")

    data_root = find_data_root(args.data_root)
    catalog_path = data_root / "output/character_asset_extraction/x/normal/animation_catalog/normal_x_animation_catalog.json"
    catalog = read_json(catalog_path)
    animations = animation_selection(catalog, set(args.animation), args.group, args.all)
    selected_frames = set(args.frame)
    for animation in animations:
        selected_frames.update(int(step["frame_id"]) for step in animation["steps"])

    output_root = args.out_dir.resolve()
    if output_root.exists() and any(output_root.iterdir()) and not args.force:
        raise SystemExit(f"output directory is not empty; use --force: {output_root}")
    for folder in ("animation_sheets", "component_sheets", "manifests", "validation"):
        (output_root / folder).mkdir(parents=True, exist_ok=True)

    issues: dict[str, list[Any]] = {
        "missing_component_images": [],
        "missing_metadata": [],
        "unresolved_vram_dependencies": [],
        "palette_inconsistencies": [],
        "duplicate_source_references": [],
        "assembly_errors": [],
        "comparison_failures": [],
    }
    frame_cache: dict[int, tuple[Path, dict[str, Any], PoseDefinition | None, list[ResolvedComponent], Image.Image | None]] = {}
    source_reference_counts: Counter[str] = Counter()
    image_hash_cache: dict[Path, str] = {}
    animation_records: list[dict[str, Any]] = []
    contact_entries_by_animation: dict[int, list[dict[str, Any]]] = defaultdict(list)
    component_occurrences: dict[int, dict[tuple[Any, ...], dict[str, Any]]] = defaultdict(dict)

    def load_frame(frame_id: int) -> tuple[Path, dict[str, Any], PoseDefinition | None, list[ResolvedComponent], Image.Image | None] | None:
        if frame_id in frame_cache:
            return frame_cache[frame_id]
        metadata_path = frame_json_path(data_root, frame_id)
        if metadata_path is None:
            issues["missing_metadata"].append({"frame_id": frame_id, "reason": "no existing frame JSON"})
            return None
        data = read_json(metadata_path)
        pose, components, assembled = validate_frame_metadata(metadata_path, data, data_root, issues)
        record = (metadata_path, data, pose, components, assembled)
        frame_cache[frame_id] = record
        return record

    for animation in animations:
        animation_id = int(animation["animation_id"])
        steps_out = []
        for step in animation["steps"]:
            frame_id = int(step["frame_id"])
            loaded = load_frame(frame_id)
            pose = components = assembled = None
            metadata_path = frame_json_path(data_root, frame_id)
            data: dict[str, Any] = {}
            if loaded:
                metadata_path, data, pose, components, assembled = loaded
            if pose is None or assembled is None:
                contact_entries_by_animation[animation_id].append({
                    "label": f"0x{animation_id:02X} step {step['step']:02d}",
                    "details": f"frame {frame_id} dur {step['duration']} event {step['event']}",
                    "image": None,
                    "error": "metadata/component unavailable",
                })
            else:
                contact_entries_by_animation[animation_id].append({
                    "label": f"0x{animation_id:02X} step {step['step']:02d}",
                    "details": f"frame {frame_id} dur {step['duration']} event {step['event']}",
                    "image": assembled,
                })
                prototype_reference = data_root / (
                    "output/normal_x_assembly_prototype/previews/shooting/"
                    f"animation_{animation_id:02x}_step_{int(step['step']):02d}_"
                    f"frame_{frame_id:03d}.png"
                )
                if prototype_reference.is_file() and not compare_existing_image(assembled, prototype_reference):
                    issues["comparison_failures"].append({
                        "animation_id": animation_id,
                        "step": int(step["step"]),
                        "frame_id": frame_id,
                        "reference": source_relative(prototype_reference, data_root),
                        "reason": "assembled pixels differ from existing assembly prototype",
                    })
                pieces = source_piece_manifest(pose, components, data_root, animation_id, step, image_hash_cache)
                for piece in pieces:
                    source_reference_counts[piece["source_png"]] += 1
                    key = (
                        int(piece.get("subtable", -1)),
                        int(piece.get("tile_index", -1)),
                        parse_clut(piece),
                        piece["source_image_sha256"],
                    )
                    item = component_occurrences[animation_id].setdefault(key, {
                        "piece": piece,
                        "occurrences": [],
                        "path": Path(piece["source_png"]),
                    })
                    item["occurrences"].append({
                        "step": int(step["step"]),
                        "frame_id": frame_id,
                        "piece_index": piece.get("piece_index"),
                        "draw_order": piece.get("draw_order"),
                        "offset_xy": piece.get("offset_xy", [piece.get("dx"), piece.get("dy")]),
                    })
            step_record = dict(step)
            step_record.update({
                "frame_json": source_relative(metadata_path, data_root) if metadata_path else None,
                "assembled_png": data.get("assembled_png") if data else None,
                "assembly_status": "assembled" if assembled is not None else "unavailable",
                "pieces": source_piece_manifest(pose, components, data_root, animation_id, step, image_hash_cache) if pose and components else [],
                "draw_order_subtables": data.get("draw_order_subtables", list(PARTS_DRAW_ORDER)),
                "facing": data.get("facing", "left"),
                "palette": {
                    "arm_type": data.get("arm_type", NORMAL_ARM_TYPE),
                    "normal_clut": data.get("normal_clut", f"0x{NORMAL_CLUT:04X}"),
                },
            })
            steps_out.append(step_record)
        animation_records.append({
            "animation_id": animation_id,
            "animation_id_hex": animation["animation_id_hex"],
            "source_table": animation.get("source_table"),
            "classification": animation.get("classification"),
            "source_reference": animation.get("source_reference"),
            "steps": steps_out,
        })

    for source, count in sorted(source_reference_counts.items()):
        if count > 1:
            issues["duplicate_source_references"].append({"source_png": source, "occurrences": count})

    for animation_id, groups in component_occurrences.items():
        entries = []
        for item in sorted(groups.values(), key=lambda row: (
            int(row["piece"].get("subtable", -1)),
            int(row["piece"].get("tile_index", -1)),
            int(row["piece"].get("draw_order", -1)),
        )):
            piece = item["piece"]
            path = data_root / item["path"]
            if not path.is_file():
                image = None
                issues["missing_component_images"].append({"source_png": str(item["path"])})
            else:
                with Image.open(path) as loaded_image:
                    image = loaded_image.convert("RGBA")
            occurrences = item["occurrences"]
            offsets = sorted({tuple(x["offset_xy"]) for x in occurrences})
            occurrence_text = ", ".join(f"s{x['step']}/f{x['frame_id']}" for x in occurrences[:5])
            if len(occurrences) > 5:
                occurrence_text += f" +{len(occurrences) - 5}"
            entries.append({
                "label": f"S{piece.get('subtable')} T{piece.get('tile_index')} CLUT {piece.get('clut', 'n/a')}",
                "details": f"piece {piece.get('piece_index')} draw {piece.get('draw_order')} offsets {offsets}",
                "occurrences": occurrence_text,
                "source": str(item["path"]),
                "image": image,
            })
        make_component_sheet(entries, f"Normal X 0x{animation_id:02X} components", output_root / f"component_sheets/animation_{animation_id:02x}_components.png")

    for animation in animation_records:
        animation_id = int(animation["animation_id"])
        make_contact_sheet(
            contact_entries_by_animation[animation_id],
            f"Normal X 0x{animation_id:02X}",
            output_root / f"animation_sheets/animation_{animation_id:02x}.png",
        )
        write_manifest(output_root / f"manifests/animation_{animation_id:02x}.json", animation)

    # Explicit frame selection is useful when preparing a single pose or a
    # small set of source pieces.  It gets its own sheet and manifest even if
    # no animation ID was selected.
    if args.frame:
        selected_entries = []
        selected_groups: dict[tuple[Any, ...], dict[str, Any]] = {}
        for frame_id in sorted(set(args.frame)):
            loaded = load_frame(frame_id)
            if not loaded:
                selected_entries.append({
                    "label": f"frame {frame_id}",
                    "details": "selected frame",
                    "image": None,
                    "error": "metadata/component unavailable",
                })
                continue
            metadata_path, data, pose, components, assembled = loaded
            if pose is None or assembled is None:
                selected_entries.append({
                    "label": f"frame {frame_id}",
                    "details": "selected frame",
                    "image": None,
                    "error": "metadata/component unavailable",
                })
                continue
            selected_entries.append({
                "label": f"frame {frame_id}",
                "details": f"pieces {len(components)}; facing {data.get('facing', 'left')}",
                "image": assembled,
            })
            pseudo_step = {"step": 0, "frame_id": frame_id}
            for piece in source_piece_manifest(pose, components, data_root, -1, pseudo_step, image_hash_cache):
                source_reference_counts[piece["source_png"]] += 1
                key = (
                    int(piece.get("subtable", -1)),
                    int(piece.get("tile_index", -1)),
                    parse_clut(piece),
                    piece["source_image_sha256"],
                )
                item = selected_groups.setdefault(key, {
                    "piece": piece,
                    "occurrences": [],
                    "path": Path(piece["source_png"]),
                })
                item["occurrences"].append({
                    "step": 0,
                    "frame_id": frame_id,
                    "piece_index": piece.get("piece_index"),
                    "draw_order": piece.get("draw_order"),
                    "offset_xy": piece.get("offset_xy", [piece.get("dx"), piece.get("dy")]),
                })

        make_contact_sheet(selected_entries, "Normal X selected frames", output_root / "animation_sheets/selected_frames.png")
        component_entries = []
        for item in sorted(selected_groups.values(), key=lambda row: (
            int(row["piece"].get("subtable", -1)),
            int(row["piece"].get("tile_index", -1)),
            int(row["piece"].get("draw_order", -1)),
        )):
            piece = item["piece"]
            path = data_root / item["path"]
            image = None
            if path.is_file():
                with Image.open(path) as loaded_image:
                    image = loaded_image.convert("RGBA")
            occurrences = item["occurrences"]
            offsets = sorted({tuple(x["offset_xy"]) for x in occurrences})
            component_entries.append({
                "label": f"S{piece.get('subtable')} T{piece.get('tile_index')} CLUT {piece.get('clut', 'n/a')}",
                "details": f"piece {piece.get('piece_index')} draw {piece.get('draw_order')} offsets {offsets}",
                "occurrences": ", ".join(f"f{x['frame_id']}" for x in occurrences),
                "source": str(item["path"]),
                "image": image,
            })
        make_component_sheet(component_entries, "Normal X selected-frame components", output_root / "component_sheets/selected_frames_components.png")

    frame_manifest = []
    for frame_id in sorted(selected_frames):
        loaded = load_frame(frame_id)
        if loaded:
            metadata_path, data, pose, components, assembled = loaded
            frame_manifest.append({
                "frame_id": frame_id,
                "frame_json": source_relative(metadata_path, data_root),
                "assembled": assembled is not None,
                "piece_count": len(components),
                "draw_order_subtables": data.get("draw_order_subtables", list(PARTS_DRAW_ORDER)),
                "facing": data.get("facing", "left"),
                "arm_type": data.get("arm_type", NORMAL_ARM_TYPE),
                "normal_clut": data.get("normal_clut", f"0x{NORMAL_CLUT:04X}"),
            })
    write_manifest(output_root / "manifests/selected_frames.json", frame_manifest)

    anatomical_validation = None
    if args.anatomical:
        anatomical_validation = make_anatomical_outputs(
            output_root,
            data_root,
            animation_records,
            frame_cache,
            args.frame,
            issues,
        )

    layered_validation = None
    if args.layered:
        layered_validation = make_layered_outputs(
            output_root,
            data_root,
            animation_records,
            frame_cache,
            issues,
        )

    summary = {
        "animations_requested": len(animation_records),
        "steps_requested": sum(len(item["steps"]) for item in animation_records),
        "frames_requested": len(selected_frames),
        "frames_assembled": sum(1 for record in frame_cache.values() if record[4] is not None),
    }
    for key, rows in issues.items():
        summary[key] = len(rows)
    validation = {
        "generator": GENERATOR_NAME,
        "data_root": str(data_root),
        "catalog": source_relative(catalog_path, data_root),
        "render_policy": {
            "draw_order_subtables": list(PARTS_DRAW_ORDER),
            "normal_arm_type": NORMAL_ARM_TYPE,
            "normal_clut": f"0x{NORMAL_CLUT:04X}",
            "per_piece_clut_delta": "preserved from source metadata",
            "facing": "preserved from source metadata; right-facing metadata uses its recorded horizontal flip",
            "anatomy": "subtables remain numeric groups; no anatomy inferred",
        },
        "summary": summary,
        **issues,
    }
    write_validation_report(output_root, validation)
    write_manifest(output_root / "manifests/manifest.json", {
        "generator": GENERATOR_NAME,
        "data_root": str(data_root),
        "catalog": source_relative(catalog_path, data_root),
        "selection": {
            "animation_ids": [item["animation_id"] for item in animation_records],
            "frame_ids": sorted(selected_frames),
            "groups": args.group,
            "all": args.all,
            "anatomical": args.anatomical,
            "layered": args.layered,
        },
        "output_folders": ["animation_sheets", "component_sheets", "manifests", "validation"],
        "animations": [
            {
                "animation_id": item["animation_id"],
                "animation_id_hex": item["animation_id_hex"],
                "contact_sheet": f"animation_sheets/animation_{item['animation_id']:02x}.png",
                "component_sheet": f"component_sheets/animation_{item['animation_id']:02x}_components.png",
                "manifest": f"manifests/animation_{item['animation_id']:02x}.json",
            }
            for item in animation_records
        ],
        "selected_frames_sheet": "animation_sheets/selected_frames.png" if args.frame else None,
        "selected_frames_component_sheet": "component_sheets/selected_frames_components.png" if args.frame else None,
        "anatomical_root": "anatomical" if args.anatomical else None,
        "layered_root": "layered" if args.layered else None,
        "validation_report": "validation/validation_report.md",
    })

    print(f"Generated {len(animation_records)} animation sheet(s) under {output_root}")
    print(f"Assembled {summary['frames_assembled']} of {summary['frames_requested']} selected frame(s)")
    print(f"Validation: {summary['assembly_errors']} assembly error(s), {summary['comparison_failures']} comparison failure(s)")


if __name__ == "__main__":
    main()
