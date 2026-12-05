#!/usr/bin/env python3
"""Build default-X normal/charge atlas assets from the existing extraction."""

from __future__ import annotations

import argparse
import copy
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

from build_x_charge_atlas_variants import piece_png_path, recolor_piece


ROOT = Path(__file__).resolve().parents[1]
ATLAS_DIR = ROOT / "output/x_sprite_atlas"
SEQUENCES_DIR = ROOT / "output/x_animation_sequences"
PALETTE_JSON = ROOT / "output/x_charge_palettes/x_charge_palettes.json"
OUT_DIR = ROOT / "output/x_sprite_atlas_default_x"
FOURTH_ARMOR_OUT_DIR = ROOT / "output/x_sprite_atlas_fourth_armor"
STATES = ((0x00, "default_x"), (0x26, "partial_charge"), (0x29, "full_charge"))
FOURTH_ARMOR_META = (
    "MMX4_X_ATLAS_VARIANT\n"
    "ARMOR_ID=2\n"
    "ATLAS_WIDTH=512\n"
    "ATLAS_HEIGHT=704\n"
    "ATLAS_PNG_FORMAT=RGBA32\n"
    "ATLAS_PNG_PITCH=2048\n"
    "FRAME_COUNT=88\n"
)


def load_rgba(path: Path) -> Image.Image:
    with Image.open(path) as image:
        return image.convert("RGBA")


def render_frame(frame_meta: dict, frame_dir: Path, palette: dict,
                 palette_id: int, state: str) -> tuple[Image.Image, list[Image.Image], dict]:
    left, top, right, bottom = frame_meta["canvas_bounds"]
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    piece_images: list[Image.Image] = []
    metadata = copy.deepcopy(frame_meta)
    metadata["arm_type"] = 0
    metadata["default_x_clut_base"] = "0x7843"
    metadata["charge_palette_bank_index"] = palette_id
    metadata["charge_palette_state"] = state

    for piece in sorted(metadata["pieces"], key=lambda item: item["draw_order"]):
        if piece["clut_delta"] != 0:
            raise ValueError(f"frame {frame_meta['frame']} has a nonzero CLUT delta; X=48-only mapping needs review")
        source_path = piece_png_path(frame_meta["frame"], piece, frame_dir)
        source_piece = load_rgba(source_path)
        if source_piece.size != (16, 16):
            raise ValueError(f"{source_path}: expected a 16x16 source piece")
        old_palette = piece["palette_entries_rgb"]
        target_clut = palette["cluts"][1]  # X=48 main-X CLUT for every subtable
        output_piece = recolor_piece(
            source_piece, old_palette, target_clut["rgb"],
            f"frame {frame_meta['frame']} subtable {piece['subtable']} piece {piece['piece_index']} {state}",
        )
        x = piece["screen_relative_x"] - left
        y = piece["screen_relative_y"] - top
        if x < 0 or y < 0 or x + 16 > canvas.width or y + 16 > canvas.height:
            raise ValueError(f"frame {frame_meta['frame']} piece is outside its recorded canvas")
        canvas.alpha_composite(output_piece, (x, y))
        piece_images.append(output_piece)

        piece["clut"] = f"0x{0x7843 + piece['clut_delta']:04X}"
        piece["clut_xy"] = [48, 481]
        piece["palette_word_offset"] = palette_id * 16 + 16
        piece["palette_entries_rgb"] = copy.deepcopy(target_clut["rgb"])
        piece["palette_entries_bgr555_stp_words"] = copy.deepcopy(target_clut["raw_bgr555_stp_words"])
        piece["palette_stp"] = copy.deepcopy(target_clut["stp"])

    metadata["normal_clut"] = "0x7843"
    metadata["alternate_arm_clut"] = None
    metadata["default_x_subtable_clut_x"] = {"5": 48, "6": 48, "7": 48, "8": 48}
    return canvas, piece_images, metadata


def make_sprite(png_path: Path, sprite_path: Path, mksprite: str) -> None:
    executable = shutil.which(mksprite) if "/" not in mksprite else mksprite
    if not executable or not Path(executable).is_file():
        raise FileNotFoundError(f"mksprite executable not found: {mksprite}")
    with tempfile.TemporaryDirectory(prefix="x-default-charge-") as temp:
        subprocess.run([executable, "-o", temp, str(png_path)], check=True)
        generated = Path(temp) / f"{png_path.stem}.sprite"
        if not generated.is_file():
            raise RuntimeError(f"mksprite did not create {generated.name}")
        shutil.copyfile(generated, sprite_path)


def build_fourth_armor(args: argparse.Namespace, atlas_meta: dict,
                       sequence_manifest: dict, source_atlas: Image.Image) -> None:
    if sequence_manifest.get("arm_type") != 2:
        raise SystemExit(
            "Fourth Armor build requires extracted sequence manifest arm_type=2; "
            f"found {sequence_manifest.get('arm_type')!r}"
        )
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        raise SystemExit(f"refusing to overwrite existing outputs: {args.out_dir}")
    if len(atlas_meta["entries"]) != 88:
        raise SystemExit(f"expected 88 atlas occurrences, found {len(atlas_meta['entries'])}")

    width = atlas_meta["atlas_dimensions"]["width"]
    height = atlas_meta["atlas_dimensions"]["height"]
    if (width, height) != (512, 704):
        raise SystemExit(f"runtime Fourth Armor metadata expects a 512x704 atlas, found {width}x{height}")
    if source_atlas.size != (width, height):
        raise SystemExit(f"source atlas {source_atlas.size} disagrees with metadata {(width, height)}")
    fourth_atlas = Image.new("RGBA", source_atlas.size, (0, 0, 0, 0))
    piece_counts = {sub: 0 for sub in (5, 6, 7, 8)}
    palettes_by_subtable: dict[str, dict[str, dict]] = {str(sub): {} for sub in piece_counts}

    for entry in atlas_meta["entries"]:
        frame_meta_path = SEQUENCES_DIR / entry["source_json"]
        source_png_path = SEQUENCES_DIR / entry["source_png"]
        if not frame_meta_path.is_file() or not source_png_path.is_file():
            raise FileNotFoundError(f"missing frame source for atlas order {entry['atlas_order']}")
        frame_meta = json.loads(frame_meta_path.read_text())
        if frame_meta.get("arm_type") != 2:
            raise ValueError(f"{frame_meta_path}: expected source arm_type=2")
        left, top, right, bottom = frame_meta["canvas_bounds"]
        assembled = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
        for piece in sorted(frame_meta["pieces"], key=lambda item: item["draw_order"]):
            source_piece = load_rgba(piece_png_path(frame_meta["frame"], piece, frame_meta_path.parent))
            if source_piece.size != (16, 16):
                raise ValueError(f"frame {entry['frame_id']}: expected 16x16 source piece")
            x = piece["screen_relative_x"] - left
            y = piece["screen_relative_y"] - top
            if x < 0 or y < 0 or x + 16 > assembled.width or y + 16 > assembled.height:
                raise ValueError(f"frame {entry['frame_id']}: piece exceeds its recorded canvas")
            assembled.alpha_composite(source_piece, (x, y))
            subtable = str(piece["subtable"])
            piece_counts[int(subtable)] += 1
            palette_key = piece["clut"]
            palettes_by_subtable[subtable].setdefault(palette_key, {
                "clut_xy": piece["clut_xy"],
                "palette_entries_rgb": piece["palette_entries_rgb"],
                "palette_entries_bgr555_stp_words": piece.get("palette_entries_bgr555_stp_words"),
                "palette_stp": piece.get("palette_stp"),
            })

        with Image.open(source_png_path) as source_frame:
            expected_frame = source_frame.convert("RGBA")
        if assembled.size != expected_frame.size or assembled.tobytes() != expected_frame.tobytes():
            raise ValueError(f"source pieces do not exactly reconstruct {source_png_path}")
        rect = entry["atlas_rect"]
        if assembled.size != (rect["width"], rect["height"]):
            raise ValueError(f"frame {entry['frame_id']} dimensions disagree with atlas rect")
        fourth_atlas.alpha_composite(assembled, (rect["x"], rect["y"]))

    if any(count == 0 for count in piece_counts.values()):
        raise ValueError(f"one or more body subtables have no pieces: {piece_counts}")
    if fourth_atlas.tobytes() != source_atlas.tobytes():
        raise ValueError("Fourth Armor atlas pixels differ from source arm_type=2 atlas")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    atlas_png = args.out_dir / "x_sprite_atlas_fourth_armor.png"
    atlas_json = args.out_dir / "x_sprite_atlas_fourth_armor.json"
    atlas_sprite = args.out_dir / "x_sprite_atlas_fourth_armor.sprite"
    palette_json = args.out_dir / "x_sprite_atlas_fourth_armor_palette.json"
    meta_path = args.out_dir / "x_sprite_atlas_fourth_armor.meta"
    fourth_atlas.save(atlas_png)

    metadata = copy.deepcopy(atlas_meta)
    metadata.update({
        "atlas": atlas_png.name,
        "armor_variant": "fourth_armor",
        "armor_id": 2,
        "arm_type": 2,
        "source_arm_type": 2,
        "atlas_format": "RGBA32",
        "atlas_pitch_bytes": width * 4,
        "palette_mapping": "preserved from source piece/subtable CLUT metadata",
        "source_sequence_manifest": str((SEQUENCES_DIR / "manifest.json").relative_to(ROOT)),
    })
    atlas_json.write_text(json.dumps(metadata, indent=2) + "\n")
    palette_json.write_text(json.dumps({
        "armor_variant": "fourth_armor",
        "armor_id": 2,
        "arm_type": 2,
        "palette_mapping": palettes_by_subtable,
    }, indent=2) + "\n")
    meta_path.write_text(FOURTH_ARMOR_META)
    make_sprite(atlas_png, atlas_sprite, args.mksprite)
    print(f"fourth_armor: {atlas_png} {width}x{height}, RGBA32 pitch {width * 4} bytes")
    print(f"sprite: {atlas_sprite} ({atlas_sprite.stat().st_size} bytes)")
    print(f"metadata: arm_type=2, armor_id=2, pieces by subtable={piece_counts}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", choices=("default_x", "fourth_armor"), default="default_x")
    parser.add_argument("--out-dir", type=Path)
    parser.add_argument("--mksprite", default="/opt/libdragon/bin/mksprite")
    args = parser.parse_args()
    if args.out_dir is None:
        args.out_dir = OUT_DIR if args.variant == "default_x" else FOURTH_ARMOR_OUT_DIR
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        raise SystemExit(f"refusing to overwrite existing outputs: {args.out_dir}")

    atlas_meta_path = ATLAS_DIR / "x_sprite_atlas.json"
    sequence_manifest_path = SEQUENCES_DIR / "manifest.json"
    required_files = [ATLAS_DIR / "x_sprite_atlas.png", atlas_meta_path,
                      sequence_manifest_path]
    if args.variant == "default_x":
        required_files.append(PALETTE_JSON)
    for required in required_files:
        if not required.is_file():
            raise SystemExit(f"required existing extraction is missing: {required}")
    atlas_meta = json.loads(atlas_meta_path.read_text())
    sequence_manifest = json.loads(sequence_manifest_path.read_text())
    with Image.open(ATLAS_DIR / "x_sprite_atlas.png") as source:
        old_atlas = source.convert("RGBA")
    expected_dimensions = (atlas_meta["atlas_dimensions"]["width"], atlas_meta["atlas_dimensions"]["height"])
    if old_atlas.size != expected_dimensions:
        raise SystemExit(f"source atlas {old_atlas.size} disagrees with metadata {expected_dimensions}")
    if args.variant == "fourth_armor":
        build_fourth_armor(args, atlas_meta, sequence_manifest, old_atlas)
        return

    palette_data = json.loads(PALETTE_JSON.read_text())
    palette_records = {record["palette_bank_index"]: record for record in palette_data["records"]}
    for palette_id, _ in STATES:
        if palette_id not in palette_records:
            raise SystemExit(f"palette bank entry {palette_id:#04x} missing from extraction JSON")
    if len(atlas_meta["entries"]) != 88:
        raise SystemExit(f"expected 88 atlas occurrences, found {len(atlas_meta['entries'])}")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    atlases = {state: Image.new("RGBA", old_atlas.size, (0, 0, 0, 0)) for _, state in STATES}
    frame67_state: dict[str, Image.Image] = {}
    frame67_pieces: dict[str, list[tuple[dict, Image.Image]]] = {}
    piece_counts = {sub: 0 for sub in (5, 6, 7, 8)}

    for entry in atlas_meta["entries"]:
        frame_meta_path = SEQUENCES_DIR / entry["source_json"]
        source_png_path = SEQUENCES_DIR / entry["source_png"]
        if not frame_meta_path.is_file() or not source_png_path.is_file():
            raise FileNotFoundError(f"missing frame source for atlas order {entry['atlas_order']}")
        frame_meta = json.loads(frame_meta_path.read_text())
        frame_dir = frame_meta_path.parent
        # Confirm the pre-existing extracted piece images reproduce the original frame exactly.
        reconstructed = Image.new("RGBA", (frame_meta["canvas_bounds"][2] - frame_meta["canvas_bounds"][0],
                                             frame_meta["canvas_bounds"][3] - frame_meta["canvas_bounds"][1]),
                                  (0, 0, 0, 0))
        for piece in sorted(frame_meta["pieces"], key=lambda item: item["draw_order"]):
            source_piece = load_rgba(piece_png_path(frame_meta["frame"], piece, frame_dir))
            x = piece["screen_relative_x"] - frame_meta["canvas_bounds"][0]
            y = piece["screen_relative_y"] - frame_meta["canvas_bounds"][1]
            reconstructed.alpha_composite(source_piece, (x, y))
            piece_counts[piece["subtable"]] += 1
        if reconstructed.tobytes() != load_rgba(source_png_path).tobytes():
            raise ValueError(f"existing pieces do not exactly reconstruct {source_png_path}")

        for palette_id, state in STATES:
            rendered, pieces, corrected_meta = render_frame(
                frame_meta, frame_dir, palette_records[palette_id], palette_id, state)
            rect = entry["atlas_rect"]
            if rendered.size != (rect["width"], rect["height"]):
                raise ValueError(f"frame {entry['frame_id']} dimensions changed: {rendered.size}")
            atlases[state].alpha_composite(rendered, (rect["x"], rect["y"]))
            if entry["frame_id"] == 67 and state not in frame67_state:
                frame67_state[state] = rendered.copy()
                frame67_pieces[state] = list(zip(corrected_meta["pieces"], pieces))
                rendered.save(args.out_dir / f"frame_67_{state}.png")
                (args.out_dir / f"frame_67_{state}.json").write_text(json.dumps(corrected_meta, indent=2) + "\n")

    if any(count == 0 for count in piece_counts.values()):
        raise ValueError(f"one or more body subtables have no pieces: {piece_counts}")
    if len(frame67_state) != 3:
        raise ValueError("frame 67 was not encountered in every palette variant")

    sequence_manifest["source_arm_type"] = sequence_manifest.get("arm_type")
    sequence_manifest["arm_type"] = 0
    sequence_manifest["armor_variant"] = "normal_x"
    sequence_manifest["armor_id"] = 0
    sequence_manifest["atlas_dimensions"] = {
        "width": old_atlas.width,
        "height": old_atlas.height,
    }
    sequence_manifest["atlas_format"] = "RGBA32"
    sequence_manifest["atlas_pitch_bytes"] = old_atlas.width * 4
    sequence_manifest["palette_mapping"] = {"subtables": {"5": 48, "6": 48, "7": 48, "8": 48},
                                             "clut_base": "0x7843"}
    (args.out_dir / "manifest.json").write_text(json.dumps(sequence_manifest, indent=2) + "\n")

    # Keep all frame coordinates, ordering, and sequence records identical to the existing atlas.
    for palette_id, state in STATES:
        atlas = atlases[state]
        if atlas.getchannel("A").tobytes() != old_atlas.getchannel("A").tobytes():
            raise ValueError(f"{state}: alpha mask differs from original atlas")
        atlas_png = args.out_dir / f"x_sprite_atlas_{state}.png"
        atlas_json = args.out_dir / f"x_sprite_atlas_{state}.json"
        atlas_sprite = args.out_dir / f"x_sprite_atlas_{state}.sprite"
        atlas.save(atlas_png)
        metadata = copy.deepcopy(atlas_meta)
        metadata["atlas"] = atlas_png.name
        metadata["armor_variant"] = "normal_x"
        metadata["armor_id"] = 0
        metadata["arm_type"] = 0
        metadata["source_extraction_arm_type"] = 2
        metadata["atlas_format"] = "RGBA32"
        metadata["atlas_pitch_bytes"] = atlas.width * 4
        metadata["palette_bank_index"] = palette_id
        metadata["palette_source_json"] = str(PALETTE_JSON.relative_to(ROOT))
        metadata["palette_mapping"] = {"subtables": {"5": 48, "6": 48, "7": 48, "8": 48},
                                       "clut_base": "0x7843", "charge_palette_x": 48}
        metadata["entries"] = copy.deepcopy(atlas_meta["entries"])
        if metadata["entries"] != atlas_meta["entries"]:
            raise ValueError(f"{state}: atlas occurrence metadata changed")
        atlas_json.write_text(json.dumps(metadata, indent=2) + "\n")
        make_sprite(atlas_png, atlas_sprite, args.mksprite)
        print(f"{state}: {atlas_png} {atlas.size[0]}x{atlas.size[1]}, sprite {atlas_sprite.stat().st_size} bytes")

    # Frame 67, same canvas and scale in all three charge states.
    frame_images = [frame67_state[state] for _, state in STATES]
    frame_w, frame_h = frame_images[0].size
    if any(image.size != (frame_w, frame_h) for image in frame_images):
        raise ValueError("frame 67 canvas dimensions differ between palette variants")
    scale = 5
    comparison = Image.new("RGBA", (frame_w * scale * 3, frame_h * scale + 30), (28, 28, 32, 255))
    draw = ImageDraw.Draw(comparison)
    labels = ("Normal X (0x00)", "Partial charge (0x26)", "Full charge (0x29)")
    for column, (image, label) in enumerate(zip(frame_images, labels)):
        x = column * frame_w * scale
        comparison.alpha_composite(image.resize((frame_w * scale, frame_h * scale), Image.Resampling.NEAREST), (x, 0))
        draw.text((x + 3, frame_h * scale + 8), label, fill=(255, 255, 255, 255))
    comparison.save(args.out_dir / "frame_67_palette_comparison.png")

    # Compare all nine frame 67 pieces across normal, partial, and full palettes.
    piece_meta = frame67_pieces["default_x"]
    if len(piece_meta) != 9:
        raise ValueError(f"expected nine frame 67 pieces, found {len(piece_meta)}")
    scale, cell, gap, label_h, left_margin, top_margin = 3, 48, 8, 18, 96, 30
    sheet = Image.new("RGBA", (left_margin + 9 * (cell + gap),
                                top_margin + 3 * (cell + label_h)), (28, 28, 32, 255))
    draw = ImageDraw.Draw(sheet)
    state_order = ("default_x", "partial_charge", "full_charge")
    state_labels = ("Normal X", "Partial 0x26", "Full 0x29")
    first_state_by_order = {meta["draw_order"]: meta for meta, _ in frame67_pieces["default_x"]}
    for column in range(9):
        meta = first_state_by_order[column]
        x = left_margin + column * (cell + gap)
        draw.text((x, 8), f"s{meta['subtable']} p{meta['piece_index']}", fill=(255, 255, 255, 255))
    for row, state in enumerate(state_order):
        by_order = {meta["draw_order"]: (meta, image) for meta, image in frame67_pieces[state]}
        for column in range(9):
            _, image = by_order[column]
            x, y = left_margin + column * (cell + gap), top_margin + row * (cell + label_h)
            thumb = image.resize((cell, cell), Image.Resampling.NEAREST)
            sheet.alpha_composite(thumb, (x, y))
        draw.text((4, top_margin + row * (cell + label_h) + cell // 2),
                  state_labels[row], fill=(255, 255, 255, 255))
    sheet.save(args.out_dir / "frame_67_piece_palette_comparison_readable.png")

    # Same occurrence metadata and atlas rectangles across every output.
    if len(atlas_meta["entries"]) != 88 or any(
        json.loads((args.out_dir / f"x_sprite_atlas_{state}.json").read_text())["entries"] != atlas_meta["entries"]
        for _, state in STATES
    ):
        raise ValueError("atlas occurrence count or rectangles changed")
    print(f"Frame 67 pieces by subtable in 88 occurrences: {piece_counts}")
    print(f"Comparisons: {args.out_dir / 'frame_67_palette_comparison.png'} and {args.out_dir / 'frame_67_piece_palette_comparison_readable.png'}")
    print("Validated all four subtables use the X=48 palette, 88 occurrences, unchanged dimensions/order/alpha.")


if __name__ == "__main__":
    main()
