#!/usr/bin/env python3
"""Extract transparent animation frames from sprite sheets.

Examples:
  python3 tools/sprite_extractor.py sheet.png --mode auto --padding 2
  python3 tools/sprite_extractor.py sheet.png --mode grid --frame-width 35 --frame-height 46 --spacing-x 14
  python3 tools/sprite_extractor.py sheet.png --mode manual --boxes '[{"x":0,"y":0,"width":35,"height":46}]'

Coordinates and sizes are in pixels; coordinates use the top-left origin.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from collections import Counter, deque
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("input", type=Path, help="source sprite sheet (PNG or any Pillow-readable image)")
    p.add_argument("--mode", choices=("auto", "grid", "manual"), default="auto")
    p.add_argument("--output-dir", type=Path, help="destination directory (default: <source stem>_frames)")
    p.add_argument("--padding", type=int, default=0, help="extra transparent pixels around auto bounds or inset crop on grid/manual (default: 0)")
    p.add_argument("--min-area", type=int, default=400, help="ignore auto regions smaller than this many visible pixels after merging (default: 400)")
    p.add_argument("--merge-distance", type=int, default=12, help="maximum pixel gap for joining nearby auto components (default: 12; 0 disables merging)")
    p.add_argument("--alpha-threshold", type=int, default=0, help="pixels with alpha greater than this are foreground")
    p.add_argument("--background", help="solid background color as #RRGGBB or R,G,B (auto mode; default: most common edge color)")
    p.add_argument("--tolerance", type=int, default=0, help="RGB Euclidean distance allowed when matching the background (0-441)")
    p.add_argument("--preview", type=Path, help="bounds preview image path (default: <output-dir>/bounds_preview.png)")
    p.add_argument("--region", nargs=4, type=int, action="append", metavar=("X", "Y", "WIDTH", "HEIGHT"),
                   help="process only this source rectangle; repeat to process regions independently")
    p.add_argument("--frame-width", type=int, help="grid cell width")
    p.add_argument("--frame-height", type=int, help="grid cell height")
    p.add_argument("--spacing-x", type=int, default=0, help="horizontal gap between grid cells")
    p.add_argument("--spacing-y", type=int, default=0, help="vertical gap between grid cells")
    p.add_argument("--margin-left", type=int, default=0)
    p.add_argument("--margin-top", type=int, default=0)
    p.add_argument("--margin-right", type=int, default=0)
    p.add_argument("--margin-bottom", type=int, default=0)
    p.add_argument("--columns", type=int, help="optional grid column count")
    p.add_argument("--rows", type=int, help="optional grid row count")
    p.add_argument("--boxes", help="manual bounds as JSON array or path to JSON; each has x,y,width,height")
    p.add_argument("--dry-run", action="store_true", help="report bounds without writing files")
    return p.parse_args()


def connected_bounds(mask: np.ndarray, min_area: int, merge_distance: int = 0) -> list[tuple[int, int, int, int]]:
    """Group nearby 8-connected components into sprite bounds.

    Small components are retained until after grouping so detached highlights,
    fingers, and other details remain inside their parent sprite's crop. A
    vertical-overlap requirement and a conservative joined-box limit prevent
    the common case of adjacent horizontal animation poses being joined.
    """
    h, w = mask.shape
    seen = np.zeros((h, w), dtype=np.bool_)
    bounds: list[tuple[int, int, int, int, int]] = []
    # Scan in reading order. Stack traversal avoids requiring OpenCV/SciPy.
    for sy, sx in zip(*np.nonzero(mask)):
        if seen[sy, sx]:
            continue
        seen[sy, sx] = True
        stack = [(int(sy), int(sx))]
        area = 0
        minx = maxx = int(sx)
        miny = maxy = int(sy)
        while stack:
            y, x = stack.pop()
            area += 1
            minx, maxx = min(minx, x), max(maxx, x)
            miny, maxy = min(miny, y), max(maxy, y)
            for ny in range(max(0, y - 1), min(h, y + 2)):
                for nx in range(max(0, x - 1), min(w, x + 2)):
                    if mask[ny, nx] and not seen[ny, nx]:
                        seen[ny, nx] = True
                        stack.append((ny, nx))
        bounds.append((minx, miny, maxx - minx + 1, maxy - miny + 1, area))
    # Agglomerate only boxes with overlapping vertical extents. That is a
    # useful frame boundary cue on horizontal sprite strips: neighboring
    # poses may be close in X, but their complete bounds should stay separate.
    parent = list(range(len(bounds)))
    def root(i: int) -> int:
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    if merge_distance:
        ordered = sorted(range(len(bounds)), key=lambda i: bounds[i][0])
        active: list[int] = []
        for idx in ordered:
            x, y, bw, bh, area = bounds[idx]
            active = [j for j in active if bounds[j][0] + bounds[j][2] + merge_distance >= x]
            for j in active:
                bx, by, bw2, bh2, area2 = bounds[j]
                overlap_y = min(y + bh, by + bh2) - max(y, by)
                gap_x = max(0, x - (bx + bw2), bx - (x + bw))
                overlap_x = min(x + bw, bx + bw2) - max(x, bx)
                aligned_x = overlap_x > 0 and overlap_x >= 0.5 * min(bw, bw2)
                fragment_pair = min(area, area2) <= 0.25 * max(area, area2)
                union_width = max(x + bw, bx + bw2) - min(x, bx)
                cap = max(32, max(bw, bw2) + 2 * merge_distance)
                if overlap_y > 0 and gap_x <= merge_distance and (aligned_x or fragment_pair) and union_width <= cap:
                    r1, r2 = root(idx), root(j)
                    if r1 != r2:
                        parent[r2] = r1
            active.append(idx)
    grouped: dict[int, list[int]] = {}
    for idx, (x, y, bw, bh, area) in enumerate(bounds):
        grouped.setdefault(root(idx), []).append(idx)
    groups = []
    for members in grouped.values():
        xs = [bounds[i][0] for i in members]; ys = [bounds[i][1] for i in members]
        rights = [bounds[i][0] + bounds[i][2] for i in members]
        bottoms = [bounds[i][1] + bounds[i][3] for i in members]
        area = sum(bounds[i][4] for i in members)
        groups.append((min(xs), min(ys), max(rights) - min(xs), max(bottoms) - min(ys), area))
    bounds = [(x, y, bw, bh) for x, y, bw, bh, area in groups if area >= min_area]
    # Group vertically overlapping components into reading-order rows. Their
    # top edges often differ by a few pixels, so strict y sorting can scramble
    # the sequence of a horizontal animation strip.
    rows: list[dict[str, object]] = []
    for box in sorted(bounds, key=lambda b: (b[1], b[0])):
        x, y, bw, bh = box
        candidates = [row for row in rows if y < row["bottom"] and y + bh > row["top"]]
        if candidates:
            row = max(candidates, key=lambda r: min(y + bh, r["bottom"]) - max(y, r["top"]))
            row["boxes"].append(box)
            row["top"] = min(row["top"], y)
            row["bottom"] = max(row["bottom"], y + bh)
        else:
            rows.append({"top": y, "bottom": y + bh, "boxes": [box]})
    rows.sort(key=lambda row: row["top"])
    return [box for row in rows for box in sorted(row["boxes"], key=lambda b: b[0])]


def parse_color(value: str) -> tuple[int, int, int]:
    value = value.strip()
    if value.startswith("#"):
        value = value[1:]
        if len(value) != 6:
            raise ValueError("background hex color must be #RRGGBB")
        try:
            return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))
        except ValueError as exc:
            raise ValueError("background hex color must be #RRGGBB") from exc
    try:
        parts = tuple(int(part.strip()) for part in value.split(","))
    except ValueError as exc:
        raise ValueError("background color must be #RRGGBB or R,G,B") from exc
    if len(parts) != 3 or any(v < 0 or v > 255 for v in parts):
        raise ValueError("background color must be #RRGGBB or R,G,B in [0,255]")
    return parts


def edge_colors(rgb: np.ndarray) -> list[tuple[tuple[int, int, int], int]]:
    edge = np.concatenate((rgb[0], rgb[-1], rgb[1:-1, 0], rgb[1:-1, -1]), axis=0)
    return Counter(map(tuple, edge.tolist())).most_common(5)


def background_mask(rgba: np.ndarray, colors: tuple[tuple[int, int, int], ...], tolerance: int,
                    alpha_threshold: int) -> np.ndarray:
    """Return foreground, removing only matching pixels connected to an edge."""
    h, w = rgba.shape[:2]
    pixels = rgba[:, :, :3].astype(np.int16)
    matches = np.zeros((h, w), dtype=np.bool_)
    for color in colors:
        delta = pixels - np.asarray(color, dtype=np.int16)
        matches |= np.sum(delta * delta, axis=2) <= tolerance * tolerance
    matches &= rgba[:, :, 3] > alpha_threshold
    seen = np.zeros((h, w), dtype=np.bool_)
    queue = deque()
    for x in range(w):
        if matches[0, x]: queue.append((0, x)); seen[0, x] = True
        if h > 1 and matches[h - 1, x]: queue.append((h - 1, x)); seen[h - 1, x] = True
    for y in range(1, h - 1):
        if matches[y, 0]: queue.append((y, 0)); seen[y, 0] = True
        if w > 1 and matches[y, w - 1]: queue.append((y, w - 1)); seen[y, w - 1] = True
    while queue:
        y, x = queue.popleft()
        for ny in range(max(0, y - 1), min(h, y + 2)):
            for nx in range(max(0, x - 1), min(w, x + 2)):
                if matches[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    queue.append((ny, nx))
    return (rgba[:, :, 3] > alpha_threshold) & ~seen


def parse_boxes(value: str) -> list[tuple[int, int, int, int]]:
    path = Path(value)
    raw = json.loads(path.read_text(encoding="utf-8") if path.is_file() else value)
    if not isinstance(raw, list) or not raw:
        raise ValueError("manual --boxes must be a non-empty JSON array")
    result = []
    for i, box in enumerate(raw):
        if isinstance(box, dict):
            values = (box.get("x"), box.get("y"), box.get("width", box.get("w")), box.get("height", box.get("h")))
        elif isinstance(box, (list, tuple)) and len(box) == 4:
            values = box
        else:
            raise ValueError(f"box {i + 1} must be [x,y,width,height] or an object")
        if any(not isinstance(v, int) for v in values) or values[2] <= 0 or values[3] <= 0:
            raise ValueError(f"box {i + 1} has invalid coordinates or dimensions")
        result.append(tuple(values))
    return result


def grid_bounds(args: argparse.Namespace, size: tuple[int, int]) -> list[tuple[int, int, int, int]]:
    if not args.frame_width or not args.frame_height:
        raise ValueError("grid mode requires --frame-width and --frame-height")
    if min(args.frame_width, args.frame_height) <= 0:
        raise ValueError("frame dimensions must be positive")
    if min(args.spacing_x, args.spacing_y, args.margin_left, args.margin_top,
           args.margin_right, args.margin_bottom) < 0:
        raise ValueError("spacing and margins cannot be negative")
    width, height = size
    avail_w = width - args.margin_left - args.margin_right
    avail_h = height - args.margin_top - args.margin_bottom
    cols = args.columns or ((avail_w + args.spacing_x) // (args.frame_width + args.spacing_x))
    rows = args.rows or ((avail_h + args.spacing_y) // (args.frame_height + args.spacing_y))
    if cols < 1 or rows < 1:
        raise ValueError("grid does not fit inside the image")
    boxes = []
    for row in range(rows):
        for col in range(cols):
            x = args.margin_left + col * (args.frame_width + args.spacing_x)
            y = args.margin_top + row * (args.frame_height + args.spacing_y)
            if x + args.frame_width > width - args.margin_right or y + args.frame_height > height - args.margin_bottom:
                if args.columns or args.rows:
                    raise ValueError("configured grid cells exceed the image bounds")
                continue
            boxes.append((x, y, args.frame_width, args.frame_height))
    return boxes


def main() -> int:
    args = parse_args()
    try:
        if args.padding < 0 or args.min_area < 1 or args.merge_distance < 0 or not 0 <= args.alpha_threshold < 255 or not 0 <= args.tolerance <= 441:
            raise ValueError("padding/min-area/alpha-threshold/tolerance is outside its allowed range")
        source = args.input.resolve()
        with Image.open(source) as opened:
            image = opened.convert("RGBA")
        rgba = np.asarray(image)
        foreground = rgba[:, :, 3] > args.alpha_threshold
        regions = args.region or [(0, 0, image.width, image.height)]
        for i, (x, y, rw, rh) in enumerate(regions, 1):
            if x < 0 or y < 0 or rw <= 0 or rh <= 0 or x + rw > image.width or y + rh > image.height:
                raise ValueError(f"region {i} {(x, y, rw, rh)} exceeds image dimensions {image.width}x{image.height}")
        if args.region and args.mode != "auto":
            raise ValueError("--region is currently supported with --mode auto")
        if args.mode == "auto":
            samples = edge_colors(rgba[:, :, :3])
            print("Edge color samples (RGB, count): " + ", ".join(f"{c} x{n}" for c, n in samples))
            if args.background:
                bg_colors = (parse_color(args.background),)
            elif np.any(rgba[:, :, 3] <= args.alpha_threshold):
                bg_colors = None
            else:
                edge_count = 2 * image.width + 2 * image.height - 4
                bg_colors = tuple(color for color, count in samples if count >= max(8, edge_count * 0.02)) or (samples[0][0],)
            if bg_colors is not None:
                print(f"Background candidate(s): {bg_colors}; tolerance={args.tolerance}; edge-connected matching pixels only")
            boxes = []
            foreground = np.zeros((image.height, image.width), dtype=np.bool_)
            for rx, ry, rw, rh in regions:
                region_rgba = rgba[ry:ry + rh, rx:rx + rw]
                region_foreground = (region_rgba[:, :, 3] > args.alpha_threshold)
                if bg_colors is not None:
                    region_foreground = background_mask(region_rgba, bg_colors, args.tolerance, args.alpha_threshold)
                foreground[ry:ry + rh, rx:rx + rw] = region_foreground
                boxes.extend((rx + x, ry + y, bw, bh) for x, y, bw, bh in
                             connected_bounds(region_foreground, args.min_area, args.merge_distance))
        elif args.mode == "grid":
            boxes = grid_bounds(args, image.size)
        else:
            if not args.boxes:
                raise ValueError("manual mode requires --boxes")
            boxes = parse_boxes(args.boxes)
        if not boxes:
            raise ValueError("no frames detected")
        w, h = image.size
        for i, (x, y, bw, bh) in enumerate(boxes, 1):
            if x < 0 or y < 0 or x + bw > w or y + bh > h:
                raise ValueError(f"frame {i} bounds {(x, y, bw, bh)} exceed image dimensions {w}x{h}")
        print(f"Source: {source} ({w}x{h}); mode={args.mode}; frames={len(boxes)}; min-area={args.min_area}; merge-distance={args.merge_distance}")
        if args.region:
            print("Regions: " + ", ".join(f"({x},{y},{rw},{rh})" for x, y, rw, rh in regions))
        for i, (x, y, bw, bh) in enumerate(boxes, 1):
            print(f"{i:03d}: x={x}, y={y}, width={bw}, height={bh}")
        outdir = (args.output_dir or source.parent / f"{source.stem}_frames").resolve()
        preview = (args.preview or outdir / "bounds_preview.png").resolve()
        if args.dry_run:
            # A dry run writes only the requested/default bounds visualization,
            # never frame exports or a contact sheet.
            preview.parent.mkdir(parents=True, exist_ok=True)
            preview_image = image.copy()
            preview_draw = ImageDraw.Draw(preview_image)
            if args.region:
                for x, y, rw, rh in regions:
                    preview_draw.rectangle((x, y, x + rw - 1, y + rh - 1), outline=(255, 192, 0, 255), width=2)
            for i, (x, y, bw, bh) in enumerate(boxes, 1):
                preview_draw.rectangle((x, y, x + bw - 1, y + bh - 1), outline=(255, 32, 32, 255), width=1)
                preview_draw.text((x, max(0, y - 10)), str(i), fill=(255, 32, 32, 255), stroke_width=1, stroke_fill=(255, 255, 255, 255))
            preview_image.save(preview, format="PNG")
            print(f"Dry run: wrote bounds preview only: {preview}; destination would be {outdir}")
            return 0
        outdir.mkdir(parents=True, exist_ok=True)
        output_files = [outdir / f"frame_{i:03d}.png" for i in range(1, len(boxes) + 1)]
        contact = outdir / "contact_sheet.png"
        collisions = [p for p in (*output_files, contact, preview) if p.exists()]
        if collisions:
            raise FileExistsError("refusing to overwrite existing output(s): " + ", ".join(map(str, collisions)))
        preview_image = image.copy()
        preview_draw = ImageDraw.Draw(preview_image)
        if args.region:
            for x, y, rw, rh in regions:
                preview_draw.rectangle((x, y, x + rw - 1, y + rh - 1), outline=(255, 192, 0, 255), width=2)
        for i, (x, y, bw, bh) in enumerate(boxes, 1):
            preview_draw.rectangle((x, y, x + bw - 1, y + bh - 1), outline=(255, 32, 32, 255), width=1)
            preview_draw.text((x, max(0, y - 10)), str(i), fill=(255, 32, 32, 255), stroke_width=1, stroke_fill=(255, 255, 255, 255))
        preview.parent.mkdir(parents=True, exist_ok=True)
        preview_image.save(preview, format="PNG")
        print(f"Wrote bounds preview before frames: {preview}")
        frames = []
        for x, y, bw, bh in boxes:
            if args.mode == "auto":
                left, top = max(0, x - args.padding), max(0, y - args.padding)
                right, bottom = min(w, x + bw + args.padding), min(h, y + bh + args.padding)
            else:
                left, top = x + args.padding, y + args.padding
                right, bottom = x + bw - args.padding, y + bh - args.padding
                if right <= left or bottom <= top:
                    raise ValueError("padding removes the entire frame")
            frame = image.crop((left, top, right, bottom))
            if args.mode == "auto":
                frame_alpha_array = rgba[top:bottom, left:right, 3].copy()
                frame_alpha_array[~foreground[top:bottom, left:right]] = 0
                frame_alpha = Image.fromarray(frame_alpha_array, mode="L")
                frame.putalpha(frame_alpha)
            frames.append(frame)
        for path, frame in zip(output_files, frames):
            frame.save(path, format="PNG")
        cols = min(5, len(frames))
        cell_w = max(f.width for f in frames) + 12
        cell_h = max(f.height for f in frames) + 28
        rows = math.ceil(len(frames) / cols)
        sheet = Image.new("RGBA", (cols * cell_w, rows * cell_h), (48, 48, 48, 255))
        draw = ImageDraw.Draw(sheet)
        for i, frame in enumerate(frames):
            x, y = (i % cols) * cell_w + 6, (i // cols) * cell_h + 20
            sheet.alpha_composite(frame, (x, y))
            draw.text((x, y - 15), f"{i + 1:03d}", fill=(255, 255, 255, 255))
        sheet.save(contact, format="PNG")
        print(f"Wrote {len(frames)} frames and numbered contact sheet to {outdir}")
        return 0
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
