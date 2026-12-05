#!/usr/bin/env python3
"""Remove large connected green regions from the MMX4 X sprite sheet.

Only components of the configured green-color mask at least as large as the
area threshold are made transparent. Small matching details remain.
"""

from __future__ import annotations

import argparse
from collections import Counter, deque
from pathlib import Path

import numpy as np
from PIL import Image


DEFAULT_INPUT = Path("assets/MMX4 X.png")
KNOWN_GREENS = ((84, 165, 75), (58, 111, 51))


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT)
    parser.add_argument("--output-dir", type=Path, default=Path("output"))
    parser.add_argument(
        "--tolerance", type=int, default=0,
        help="per-channel RGB tolerance (0 means exact matches; default: 0)",
    )
    parser.add_argument(
        "--min-region-area", type=int, default=100,
        help="minimum connected green component area to remove (default: 100)",
    )
    parser.add_argument("--dry-run", action="store_true", help="analyze only; write no images")
    return parser.parse_args()


def components(mask: np.ndarray) -> list[list[tuple[int, int]]]:
    """Return 8-connected components as lists of (y, x) pixels."""
    height, width = mask.shape
    seen = np.zeros(mask.shape, dtype=bool)
    found: list[list[tuple[int, int]]] = []
    for sy, sx in zip(*np.nonzero(mask)):
        if seen[sy, sx]:
            continue
        seen[sy, sx] = True
        queue = deque([(int(sy), int(sx))])
        component: list[tuple[int, int]] = []
        while queue:
            y, x = queue.popleft()
            component.append((y, x))
            for ny in range(max(0, y - 1), min(height, y + 2)):
                for nx in range(max(0, x - 1), min(width, x + 2)):
                    if mask[ny, nx] and not seen[ny, nx]:
                        seen[ny, nx] = True
                        queue.append((ny, nx))
        found.append(component)
    return found


def available_path(directory: Path, stem: str) -> Path:
    candidate = directory / f"{stem}.png"
    suffix = 1
    while candidate.exists():
        candidate = directory / f"{stem}_{suffix}.png"
        suffix += 1
    return candidate


def main() -> int:
    args = parse_args()
    if args.tolerance < 0 or args.tolerance > 255:
        raise SystemExit("--tolerance must be between 0 and 255")
    if args.min_region_area < 1:
        raise SystemExit("--min-region-area must be at least 1")
    source_path = args.input
    with Image.open(source_path) as opened:
        image = opened.convert("RGBA")
    rgba = np.asarray(image, dtype=np.uint8).copy()
    rgb = rgba[:, :, :3]
    height, width = rgb.shape[:2]

    print(f"Source: {source_path} ({width} x {height}, RGBA)")
    print("Most frequent source colors (RGB, count):")
    colors, counts = np.unique(rgb.reshape(-1, 3), axis=0, return_counts=True)
    ranked = sorted(zip(counts.tolist(), colors.tolist()), reverse=True)
    for count, color in ranked[:20]:
        print(f"  #{color[0]:02X}{color[1]:02X}{color[2]:02X} {tuple(color)}: {count}")
    for color in KNOWN_GREENS:
        count = int(np.count_nonzero(np.all(rgb == color, axis=2)))
        print(f"Known color #{color[0]:02X}{color[1]:02X}{color[2]:02X} exact frequency: {count}")

    matches = np.zeros((height, width), dtype=bool)
    for color in KNOWN_GREENS:
        delta = np.abs(rgb.astype(np.int16) - np.asarray(color, dtype=np.int16))
        matches |= np.all(delta <= args.tolerance, axis=2)

    regions = components(matches)
    remove_mask = np.zeros((height, width), dtype=bool)
    removed_components = []
    for region_id, pixels in enumerate(regions, start=1):
        if len(pixels) >= args.min_region_area:
            ys, xs = zip(*pixels)
            remove_mask[ys, xs] = True
            removed_components.append((region_id, len(pixels), min(xs), min(ys), max(xs), max(ys)))

    removed_colors = Counter(tuple(color) for color in rgb[remove_mask].tolist())
    output = rgba.copy()
    output[remove_mask, 3] = 0
    alpha = output[:, :, 3]
    transparent = int(np.count_nonzero(alpha == 0))
    opaque = int(np.count_nonzero(alpha == 255))
    partial = int(np.count_nonzero((alpha > 0) & (alpha < 255)))
    print(f"Tolerance: {args.tolerance} per RGB channel")
    print(f"Minimum region area: {args.min_region_area} pixels")
    print(f"Matching pixels: {int(matches.sum())}; connected regions: {len(regions)}")
    print(f"Removed regions meeting area threshold: {len(removed_components)} ({int(remove_mask.sum())} pixels)")
    print("Largest removed regions (id, pixels, bounds):")
    for region_id, area, left, top, right, bottom in sorted(
        removed_components, key=lambda region: region[1], reverse=True
    )[:10]:
        print(f"  region {region_id}: {area} pixels, bounds=({left},{top})-({right},{bottom})")
    if len(removed_components) > 10:
        print(f"  ... {len(removed_components) - 10} additional removed regions")
    print("Removed pixel colors:")
    for color, count in sorted(removed_colors.items(), key=lambda item: (-item[1], item[0])):
        print(f"  #{color[0]:02X}{color[1]:02X}{color[2]:02X} {color}: {count}")
    preserved = int(matches.sum() - remove_mask.sum())
    print(f"Matching pixels preserved in smaller regions (possible sprite details): {preserved}")
    print(f"Result pixel counts: transparent={transparent}, opaque={opaque}, partially transparent={partial}")

    if args.dry_run:
        print("Dry run: no images written.")
        return 0

    args.output_dir.mkdir(parents=True, exist_ok=True)
    result_path = available_path(args.output_dir, "sprite_background_removed")
    regions_path = available_path(args.output_dir, "sprite_background_regions")
    Image.fromarray(output, mode="RGBA").save(result_path)
    # Diagnostic preview: removed candidates in red, matching green details in yellow.
    diagnostic = np.zeros((height, width, 4), dtype=np.uint8)
    diagnostic[:, :, :3] = rgb
    diagnostic[:, :, 3] = 255
    diagnostic[remove_mask] = (255, 40, 40, 255)
    diagnostic[matches & ~remove_mask] = (255, 220, 0, 255)
    Image.fromarray(diagnostic, mode="RGBA").save(regions_path)
    print(f"Saved transparent preview: {result_path}")
    print(f"Saved region diagnostic: {regions_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
