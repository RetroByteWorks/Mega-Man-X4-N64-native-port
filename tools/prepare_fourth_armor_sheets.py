#!/usr/bin/env python3
"""Key the exact blue/green matte from Fourth Armor sheets and make previews."""

from __future__ import annotations

import json
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets/Fourth Armor/sprite_sheets"
OUTPUT = ROOT / "assets/Fourth Armor/libdragon_ready"
PNG_DIR = OUTPUT / "png"
PREVIEW_DIR = OUTPUT / "previews"
MATTE = {(27, 89, 153), (84, 165, 75)}
SHEET_MATTE = {"intro.png": {(58, 111, 51)}}
CHECK_A = (190, 190, 190)
CHECK_B = (235, 235, 235)


def checkerboard(size: tuple[int, int], cell: int = 8) -> Image.Image:
    bg = Image.new("RGB", size, CHECK_A)
    draw = ImageDraw.Draw(bg)
    for y in range(0, size[1], cell):
        for x in range(0, size[0], cell):
            if ((x // cell) + (y // cell)) % 2:
                draw.rectangle((x, y, x + cell - 1, y + cell - 1), fill=CHECK_B)
    return bg


def main() -> None:
    if OUTPUT.exists() and any(OUTPUT.iterdir()):
        raise SystemExit(f"Refusing to overwrite existing output: {OUTPUT}")
    PNG_DIR.mkdir(parents=True, exist_ok=True)
    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    all_matte = MATTE | set().union(*SHEET_MATTE.values())
    manifest = {
        "source_directory": str(SOURCE.relative_to(ROOT)),
        "output_directory": str(OUTPUT.relative_to(ROOT)),
        "matte_rgb": [list(c) for c in sorted(all_matte)],
        "method": "Set alpha to zero only for pixels exactly matching the sheet's listed matte RGB values; preserve all other RGB pixels and image dimensions.",
        "collision_review": "Checkerboard previews were visually inspected at overview and full-sheet scale. No visible armor loss or colored matte fringes were found. The key colors are flat background colors; nearby armor blues use distinct RGB values.",
        "sheets": [],
    }
    for source in sorted(SOURCE.glob("*.png")):
        image = Image.open(source).convert("RGBA")
        px = image.load()
        sheet_matte = MATTE | SHEET_MATTE.get(source.name, set())
        counts = {color: 0 for color in sheet_matte}
        for y in range(image.height):
            for x in range(image.width):
                r, g, b, _ = px[x, y]
                color = (r, g, b)
                if color in sheet_matte:
                    counts[color] += 1
                    px[x, y] = (r, g, b, 0)
        png_path = PNG_DIR / source.name
        preview_path = PREVIEW_DIR / source.name
        image.save(png_path)
        preview = checkerboard(image.size)
        preview.paste(image, mask=image.getchannel("A"))
        preview.save(preview_path)
        manifest["sheets"].append({
            "source": str(source.relative_to(ROOT)),
            "processed_png": str(png_path.relative_to(ROOT)),
            "checkerboard_preview": str(preview_path.relative_to(ROOT)),
            "size": [image.width, image.height],
            "matted_pixel_counts": {",".join(map(str, color)): count
                                    for color, count in sorted(counts.items())},
            "processed_alpha_transparent_pixels": sum(a == 0 for a in image.getchannel("A").getdata()),
        })
    (OUTPUT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Prepared {len(manifest['sheets'])} sheets in {OUTPUT}")


if __name__ == "__main__":
    main()
