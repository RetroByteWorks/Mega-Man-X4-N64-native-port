#!/usr/bin/env python3
"""Reusable metadata-driven assembler for extracted PL00 pose components.

This module deliberately contains no character- or pose-specific coordinates.
All canvas bounds, component order, offsets, and flip state come from a pose
JSON file produced by the extraction pipeline.
"""

from __future__ import annotations

from dataclasses import dataclass
import json
from pathlib import Path
from typing import Any, Iterable, Mapping

from PIL import Image


class PoseAssemblyError(ValueError):
    """Raised when pose metadata or a referenced component is invalid."""


@dataclass(frozen=True)
class ResolvedComponent:
    """A draw-ordered component and its source image."""

    ordinal: int
    metadata: Mapping[str, Any]
    path: Path


@dataclass(frozen=True)
class PoseDefinition:
    """Pose metadata plus the location of its associated extraction files."""

    metadata_path: Path
    source_dir: Path
    data: Mapping[str, Any]

    @property
    def canvas_bounds(self) -> tuple[int, int, int, int]:
        try:
            bounds = tuple(int(value) for value in self.data["canvas_bounds"])
        except (KeyError, TypeError, ValueError) as exc:
            raise PoseAssemblyError("pose is missing integer canvas_bounds") from exc
        if len(bounds) != 4:
            raise PoseAssemblyError("canvas_bounds must contain four values")
        left, top, right, bottom = bounds
        if right <= left or bottom <= top:
            raise PoseAssemblyError(f"invalid canvas_bounds: {bounds}")
        return left, top, right, bottom

    @property
    def canvas_size(self) -> tuple[int, int]:
        left, top, right, bottom = self.canvas_bounds
        return right - left, bottom - top

    @property
    def pieces(self) -> list[Mapping[str, Any]]:
        pieces = self.data.get("pieces")
        if not isinstance(pieces, list):
            raise PoseAssemblyError("pose pieces must be a list")
        return sorted(pieces, key=lambda piece: int(piece["draw_order"]))


def load_pose_definition(metadata_path: Path) -> PoseDefinition:
    """Load one extracted pose JSON without changing or normalizing its data."""

    path = Path(metadata_path)
    try:
        data = json.loads(path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        raise PoseAssemblyError(f"cannot read pose metadata {path}") from exc
    if not isinstance(data, dict):
        raise PoseAssemblyError(f"pose metadata is not an object: {path}")
    pose = PoseDefinition(path, path.parent, data)
    # Validate the fields needed by the generic assembler at load time.
    pose.canvas_bounds
    pose.pieces
    return pose


def _component_filename(pose: PoseDefinition, ordinal: int,
                        piece: Mapping[str, Any]) -> str:
    """Return the extraction-pipeline filename for a piece.

    Current extracted JSON records do not carry ``source_png``. Their
    associated files use the JSON stem, draw-order ordinal, subtable, and
    tile index. If a future record supplies ``source_png``, it takes priority.
    """

    explicit = piece.get("source_png")
    if isinstance(explicit, str) and explicit:
        return explicit
    try:
        subtable = int(piece["subtable"])
        tile_index = int(piece["tile_index"])
    except (KeyError, TypeError, ValueError) as exc:
        raise PoseAssemblyError(
            f"piece {ordinal} lacks subtable/tile_index for source resolution"
        ) from exc
    return (f"{pose.metadata_path.stem}_piece_{ordinal:02d}_"
            f"sub{subtable}_tile{tile_index}.png")


def resolve_components(pose: PoseDefinition,
                       component_dir: Path | None = None) -> list[ResolvedComponent]:
    """Resolve every pose piece to an existing source PNG in draw order."""

    directory = Path(component_dir) if component_dir is not None else pose.source_dir
    resolved: list[ResolvedComponent] = []
    for ordinal, piece in enumerate(pose.pieces):
        source = directory / _component_filename(pose, ordinal, piece)
        if not source.is_file():
            raise PoseAssemblyError(
                f"pose {pose.metadata_path}: missing component {ordinal}: {source}"
            )
        resolved.append(ResolvedComponent(ordinal, piece, source))
    return resolved


def _load_component(path: Path) -> Image.Image:
    try:
        image = Image.open(path)
        image.load()
    except OSError as exc:
        raise PoseAssemblyError(f"cannot load component {path}") from exc
    if image.mode != "RGBA":
        raise PoseAssemblyError(f"component is not RGBA: {path} ({image.mode})")
    return image


def _component_destination(pose: PoseDefinition,
                           component: ResolvedComponent,
                           image_size: tuple[int, int]) -> tuple[int, int]:
    try:
        relative_x = int(component.metadata["screen_relative_x"])
        relative_y = int(component.metadata["screen_relative_y"])
    except (KeyError, TypeError, ValueError) as exc:
        raise PoseAssemblyError(
            f"component {component.ordinal} lacks screen-relative coordinates"
        ) from exc
    left, top, right, bottom = pose.canvas_bounds
    x, y = relative_x - left, relative_y - top
    width, height = image_size
    if x < 0 or y < 0 or x + width > right - left or y + height > bottom - top:
        raise PoseAssemblyError(
            f"component {component.ordinal} at ({x},{y}) size {image_size} "
            f"does not fit canvas {pose.canvas_size}"
        )
    return x, y


def assemble_pose(pose: PoseDefinition,
                  components: Iterable[ResolvedComponent] | None = None) -> Image.Image:
    """Assemble one pose using its metadata-defined order and placement.

    Source RGBA pixels are used directly. The only permitted transform is the
    metadata's horizontal flip flag; alpha compositing preserves the source
    colors and alpha values at every owned pixel.
    """

    resolved = list(components) if components is not None else resolve_components(pose)
    expected = pose.pieces
    if len(resolved) != len(expected):
        raise PoseAssemblyError(
            f"resolved component count {len(resolved)} != metadata count {len(expected)}"
        )
    canvas = Image.new("RGBA", pose.canvas_size, (0, 0, 0, 0))
    for component in resolved:
        image = _load_component(component.path)
        destination = _component_destination(pose, component, image.size)
        if bool(component.metadata.get("texture_horizontal_flip", False)):
            image = image.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        canvas.alpha_composite(image, destination)
    return canvas


def compare_rgba(actual: Image.Image, expected: Image.Image) -> list[dict[str, Any]]:
    """Return exact per-pixel RGBA mismatches between two images."""

    actual = actual.convert("RGBA")
    expected = expected.convert("RGBA")
    if actual.size != expected.size:
        raise PoseAssemblyError(
            f"comparison dimensions differ: {actual.size} != {expected.size}"
        )
    actual_pixels = list(actual.getdata())
    expected_pixels = list(expected.getdata())
    width, height = actual.size
    mismatches: list[dict[str, Any]] = []
    for y in range(height):
        for x in range(width):
            got = actual_pixels[y * width + x]
            want = expected_pixels[y * width + x]
            if got != want:
                mismatches.append({
                    "x": x, "y": y,
                    "actual": list(got), "expected": list(want),
                })
    return mismatches


def source_alpha_summary(path: Path) -> dict[str, Any]:
    """Return dimensions, mode, alpha values, and alpha bbox for diagnostics."""

    image = _load_component(path)
    alpha = image.getchannel("A")
    return {
        "size": list(image.size),
        "mode": image.mode,
        "alpha_values": sorted(set(alpha.getdata())),
        "alpha_bbox": list(alpha.getbbox()) if alpha.getbbox() else None,
    }
