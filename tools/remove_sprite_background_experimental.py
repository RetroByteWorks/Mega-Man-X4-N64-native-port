#!/usr/bin/env python3
"""Conservative, seed-guided background removal for a small sprite-sheet crop.

Coordinates and seeds are source-image pixel coordinates. The default action
writes an overlay preview and a binary removal mask only. Add --apply after
reviewing that preview to write a separate transparent crop.
"""
from __future__ import annotations

import argparse
from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image

DEFAULT_INPUT = Path("assets/MMX4 X.png")
KNOWN_GREENS = ((84, 165, 75), (58, 111, 51))


def parse_seed(value: str) -> tuple[int, int]:
    try:
        x, y = (int(part) for part in value.split(",", 1))
    except (ValueError, TypeError):
        raise argparse.ArgumentTypeError("seed must be X,Y")
    return x, y


def args_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--input", type=Path, default=DEFAULT_INPUT)
    p.add_argument("--crop", nargs=4, type=int, required=True, metavar=("X", "Y", "W", "H"), help="small crop in source coordinates; maximum 512x512")
    p.add_argument("--seed", type=parse_seed, action="append", required=True, metavar="X,Y", help="background pixel seed in source coordinates; repeat for separate areas")
    p.add_argument("--tolerance", type=int, default=0, help="per-channel RGB tolerance from known green colors (default: exact only)")
    p.add_argument("--preview", type=Path, default=Path("output/experimental_removal_preview.png"))
    p.add_argument("--mask", type=Path, default=Path("output/experimental_removal_mask.png"))
    p.add_argument("--apply", action="store_true", help="after previewing, also save transparent crop to a new file")
    p.add_argument("--result", type=Path, default=Path("output/experimental_removed_crop.png"))
    return p


def main() -> int:
    args = args_parser().parse_args()
    x, y, w, h = args.crop
    if x < 0 or y < 0 or w < 1 or h < 1 or w > 512 or h > 512:
        raise SystemExit("crop must be within the image and no larger than 512x512")
    if not 0 <= args.tolerance <= 255:
        raise SystemExit("--tolerance must be between 0 and 255")
    with Image.open(args.input) as source:
        image = source.convert("RGBA")
    if x + w > image.width or y + h > image.height:
        raise SystemExit("crop extends beyond source image")
    rgba = np.asarray(image, dtype=np.uint8)[y:y+h, x:x+w].copy()
    rgb = rgba[:, :, :3]
    candidates = np.zeros((h, w), dtype=bool)
    for color in KNOWN_GREENS:
        delta = np.abs(rgb.astype(np.int16) - np.asarray(color, dtype=np.int16))
        candidates |= np.all(delta <= args.tolerance, axis=2)

    remove = np.zeros((h, w), dtype=bool)
    for sx, sy in args.seed:
        if not (x <= sx < x+w and y <= sy < y+h):
            raise SystemExit(f"seed ({sx},{sy}) must be inside the selected crop")
        ly, lx = sy-y, sx-x
        if not candidates[ly, lx]:
            raise SystemExit(f"seed ({sx},{sy}) is not a matching known green pixel; nothing removed")
        # Explicit 4-way flood fill from each user seed. No area/size threshold
        # is used. Every selected pixel is visible in the preview before apply.
        queue = deque([(ly, lx)])
        while queue:
            cy, cx = queue.popleft()
            if remove[cy, cx] or not candidates[cy, cx]:
                continue
            remove[cy, cx] = True
            for ny, nx in ((cy-1,cx),(cy+1,cx),(cy,cx-1),(cy,cx+1)):
                if 0 <= ny < h and 0 <= nx < w and candidates[ny,nx] and not remove[ny,nx]:
                    queue.append((ny,nx))

    # Magenta pixels mark the exact proposed removals. The black/white mask
    # uses white for remove and black for preserve.
    preview = np.empty((h, w, 4), dtype=np.uint8)
    preview[:, :, :3] = rgb
    preview[:, :, 3] = 255
    preview[remove] = (255, 0, 255, 255)
    args.preview.parent.mkdir(parents=True, exist_ok=True)
    args.mask.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(preview, "RGBA").save(args.preview)
    mask_image = np.where(remove, 255, 0).astype(np.uint8)
    Image.fromarray(mask_image, "L").save(args.mask)
    print(f"Crop: ({x},{y}) {w}x{h}; seed points: {args.seed}")
    print(f"Matching crop pixels: {int(candidates.sum())}; proposed removals: {int(remove.sum())}")
    print(f"Preview (magenta = remove): {args.preview}")
    print(f"Binary mask (white = remove): {args.mask}")
    if args.apply:
        result = rgba.copy()
        result[remove, 3] = 0
        args.result.parent.mkdir(parents=True, exist_ok=True)
        Image.fromarray(result, "RGBA").save(args.result)
        print(f"Saved transparent crop: {args.result}")
    else:
        print("Preview-only: no transparent result written; review it, then rerun with --apply if correct.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
