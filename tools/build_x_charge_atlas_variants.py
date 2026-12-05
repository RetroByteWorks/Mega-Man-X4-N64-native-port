#!/usr/bin/env python3
"""Build palette-swapped variants of the validated X sprite atlas.

The script reuses the already-exported indexed piece PNGs and their frame JSON
palette mappings. It does not read the PS1 archive or change source assets.
"""

from __future__ import annotations

import argparse
import copy
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parents[1]
ATLAS_DIR = ROOT / "output/x_sprite_atlas"
SEQUENCES_DIR = ROOT / "output/x_animation_sequences"
PALETTE_JSON = ROOT / "output/x_charge_palettes/x_charge_palettes.json"
OUT_DIR = ROOT / "output/x_charge_atlas_variants"


def piece_png_path(frame: int, piece: dict, frame_dir: Path) -> Path:
    pattern = (f"*_piece_{piece['draw_order']:02d}_"
               f"sub{piece['subtable']}_tile{piece['tile_index']}.png")
    matches = list(frame_dir.glob(pattern))
    if len(matches) != 1:
        raise FileNotFoundError(
            f"frame {frame}: expected one piece image matching {pattern}, found {len(matches)}"
        )
    return matches[0]


def recolor_piece(image: Image.Image, old_palette: list[list[int]],
                  new_palette: list[list[int]], label: str) -> Image.Image:
    if len(old_palette) != 16 or len(new_palette) != 16:
        raise ValueError(f"{label}: expected 16-color source and target palettes")
    old_colors = [tuple(rgb) for rgb in old_palette]
    if len(set(old_colors)) != 16:
        raise ValueError(f"{label}: source palette has duplicate RGB values; index recovery is ambiguous")
    color_to_index = {rgb: index for index, rgb in enumerate(old_colors)}
    target = [tuple(rgb) for rgb in new_palette]
    image = image.convert("RGBA")
    output_pixels = []
    missing: set[tuple[int, int, int]] = set()
    pixels = image.tobytes()
    for offset in range(0, len(pixels), 4):
        r, g, b, a = pixels[offset:offset + 4]
        if a == 0:
            output_pixels.append((r, g, b, a))
            continue
        index = color_to_index.get((r, g, b))
        if index is None:
            missing.add((r, g, b))
            output_pixels.append((r, g, b, a))
        else:
            output_pixels.append((*target[index], a))
    if missing:
        raise ValueError(f"{label}: opaque source pixels not found in source CLUT: {sorted(missing)}")
    result = Image.new("RGBA", image.size)
    result.putdata(output_pixels)
    return result


def compose_frame(frame_meta: dict, frame_dir: Path, palette_record: dict | None,
                  label: str) -> Image.Image:
    left, top, right, bottom = frame_meta["canvas_bounds"]
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    pieces = sorted(frame_meta["pieces"], key=lambda piece: piece["draw_order"])
    for piece in pieces:
        path = piece_png_path(frame_meta["frame"], piece, frame_dir)
        if not path.is_file():
            raise FileNotFoundError(f"missing extracted piece image: {path}")
        with Image.open(path) as source:
            image = source.convert("RGBA")
        if image.size != (16, 16):
            raise ValueError(f"{path}: expected 16x16 piece, got {image.size}")
        if palette_record is not None:
            clut_x = piece["clut_xy"][0]
            clut_slot = {48: 1, 64: 2}.get(clut_x)
            if clut_slot is None:
                raise ValueError(f"unsupported source CLUT X={clut_x} in {path}")
            image = recolor_piece(
                image, piece["palette_entries_rgb"],
                palette_record["cluts"][clut_slot]["rgb"],
                f"frame {frame_meta['frame']} piece {piece['piece_index']} {label}",
            )
        x = piece["screen_relative_x"] - left
        y = piece["screen_relative_y"] - top
        if x < 0 or y < 0 or x + 16 > canvas.width or y + 16 > canvas.height:
            raise ValueError(f"frame {frame_meta['frame']} piece {piece['piece_index']} exceeds its canvas")
        canvas.alpha_composite(image, (x, y))
    return canvas


def create_sprite(png: Path, sprite_path: Path, mksprite: str) -> None:
    executable = shutil.which(mksprite) if "/" not in mksprite else mksprite
    if not executable or not Path(executable).is_file():
        raise FileNotFoundError(f"cannot find mksprite executable: {mksprite}")
    with tempfile.TemporaryDirectory(prefix="x-charge-mksprite-") as temp:
        subprocess.run([executable, "-o", temp, str(png)], check=True)
        generated = Path(temp) / f"{png.stem}.sprite"
        if not generated.is_file():
            raise RuntimeError(f"mksprite did not create {generated.name}")
        shutil.copyfile(generated, sprite_path)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-dir", type=Path, default=OUT_DIR)
    parser.add_argument("--mksprite", default="/opt/libdragon/bin/mksprite")
    args = parser.parse_args()
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        raise SystemExit(f"refusing to overwrite existing output files: {args.out_dir}")

    atlas_path = ATLAS_DIR / "x_sprite_atlas.png"
    atlas_meta_path = ATLAS_DIR / "x_sprite_atlas.json"
    if not atlas_path.is_file() or not atlas_meta_path.is_file():
        raise SystemExit("validated source atlas PNG/JSON is missing")
    atlas_meta = json.loads(atlas_meta_path.read_text())
    palette_data = json.loads(PALETTE_JSON.read_text())
    records = {entry["palette_bank_index"]: entry for entry in palette_data["records"]}
    variants = [(0x26, "partial_charge"), (0x29, "full_charge")]
    for palette_id, _ in variants:
        if palette_id not in records:
            raise SystemExit(f"palette entry {palette_id:#04x} missing from {PALETTE_JSON}")

    with Image.open(atlas_path) as source:
        original_atlas = source.convert("RGBA")
    expected_size = (atlas_meta["atlas_dimensions"]["width"], atlas_meta["atlas_dimensions"]["height"])
    if original_atlas.size != expected_size:
        raise SystemExit(f"source atlas dimensions {original_atlas.size} disagree with metadata {expected_size}")
    if len(atlas_meta["entries"]) != 88:
        raise SystemExit(f"expected 88 ordered atlas entries, found {len(atlas_meta['entries'])}")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    variant_atlases: dict[str, Image.Image] = {}
    comparison_frame_id = 67
    comparison_entry = next((entry for entry in atlas_meta["entries"]
                             if entry["frame_id"] == comparison_frame_id), None)
    if comparison_entry is None:
        raise SystemExit("frame 67 is absent from the atlas metadata")
    comparison_index = comparison_entry["atlas_order"]

    for palette_id, suffix in variants:
        palette_record = records[palette_id]
        atlas = Image.new("RGBA", original_atlas.size, (0, 0, 0, 0))
        for entry in atlas_meta["entries"]:
            frame_meta_path = SEQUENCES_DIR / entry["source_json"]
            frame_dir = frame_meta_path.parent
            if not frame_meta_path.is_file():
                raise FileNotFoundError(f"missing frame metadata: {frame_meta_path}")
            frame_meta = json.loads(frame_meta_path.read_text())
            normal_frame = compose_frame(frame_meta, frame_dir, None, "normal")
            source_frame_path = SEQUENCES_DIR / entry["source_png"]
            with Image.open(source_frame_path) as source_frame:
                if normal_frame.tobytes() != source_frame.convert("RGBA").tobytes():
                    raise ValueError(f"normal piece reconstruction differs from {source_frame_path}")
            rendered = compose_frame(frame_meta, frame_dir, palette_record, suffix)
            rect = entry["atlas_rect"]
            if rendered.size != (rect["width"], rect["height"]):
                raise ValueError(f"frame {entry['frame_id']} rebuilt as {rendered.size}, atlas rect is {(rect['width'], rect['height'])}")
            # Verify palette-index reconstruction against the exact original frame before changing colors.
            if entry["atlas_order"] == comparison_index:
                variant_frame_path = args.out_dir / f"frame_67_{suffix}.png"
                rendered.save(variant_frame_path)
            atlas.alpha_composite(rendered, (rect["x"], rect["y"]))

        png_path = args.out_dir / f"x_sprite_atlas_{suffix}.png"
        json_path = args.out_dir / f"x_sprite_atlas_{suffix}.json"
        sprite_path = args.out_dir / f"x_sprite_atlas_{suffix}.sprite"
        atlas.save(png_path)
        metadata = copy.deepcopy(atlas_meta)
        metadata["atlas"] = png_path.name
        metadata["palette_variant"] = {"bank_index": palette_id, "charge": suffix,
                                       "palette_source_json": str(PALETTE_JSON.relative_to(ROOT)),
                                       "source_atlas": str(atlas_path.relative_to(ROOT))}
        json_path.write_text(json.dumps(metadata, indent=2) + "\n")
        create_sprite(png_path, sprite_path, args.mksprite)
        variant_atlases[suffix] = atlas

        # Geometry, entry ordering, frame rectangles, and alpha must match the original atlas.
        if metadata["entries"] != atlas_meta["entries"]:
            raise ValueError(f"{suffix}: atlas frame metadata changed")
        if atlas.size != original_atlas.size:
            raise ValueError(f"{suffix}: atlas dimensions changed")
        if atlas.getchannel("A").tobytes() != original_atlas.getchannel("A").tobytes():
            raise ValueError(f"{suffix}: alpha mask differs from the original atlas")
        print(f"{suffix}: {png_path} {atlas.width}x{atlas.height}; .sprite {sprite_path.stat().st_size} bytes")

    normal_rect = comparison_entry["atlas_rect"]
    normal_crop = original_atlas.crop((normal_rect["x"], normal_rect["y"],
                                       normal_rect["x"] + normal_rect["width"],
                                       normal_rect["y"] + normal_rect["height"]))
    scale = 5
    comparison = Image.new("RGBA", (normal_crop.width * scale * 3,
                                    normal_crop.height * scale + 30), (28, 28, 32, 255))
    draw = ImageDraw.Draw(comparison)
    panels = [("Normal", normal_crop),
              ("Partial (0x26)", Image.open(args.out_dir / "frame_67_partial_charge.png").convert("RGBA")),
              ("Full (0x29)", Image.open(args.out_dir / "frame_67_full_charge.png").convert("RGBA"))]
    for col, (label, image) in enumerate(panels):
        if image.size != normal_crop.size:
            raise ValueError(f"frame 67 comparison size mismatch for {label}: {image.size}")
        x = col * normal_crop.width * scale
        enlarged = image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)
        comparison.alpha_composite(enlarged, (x, 0))
        draw.text((x + 3, normal_crop.height * scale + 8), label, fill=(255, 255, 255, 255))
    comparison.save(args.out_dir / "frame_67_charge_comparison_large.png")
    print(f"Comparison: {args.out_dir / 'frame_67_charge_comparison_large.png'} (source frame 67)")
    print("Validated 88 atlas occurrences per variant, unchanged rectangles/order, and identical alpha masks.")


if __name__ == "__main__":
    main()
