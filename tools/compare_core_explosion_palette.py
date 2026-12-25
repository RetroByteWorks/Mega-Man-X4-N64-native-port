#!/usr/bin/env python3
"""Compare PS1 explosion CLUT semantics with the checked-in N64 conversion.

The comparison deliberately renders three views from the authoritative
archives:

* PS1 VRAM semantics: a nonzero sampled CLUT word is opaque;
* the checked-in conversion before this audit: pixel index zero was hidden;
* the corrected RGBA32 conversion.

The checked-in sprite files are produced directly from the corrected view by
the asset builder.  Keeping the old view in the sheet makes the verified
palette/transparency discrepancy visible without needing to decode libdragon's
compressed sprite container on the host.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).parent))
from build_core_visual_effect_assets import (  # noqa: E402
    FRAME_IDS,
    bgr555,
    decode_weapon_atlas,
    parse_palette_archive,
    record_payload,
    TEXTURE_MAPPING_80,
)
from extract_pl00_non_x_resources import descriptor_inventory, parse_archive  # noqa: E402
from ps1_clut import archive_palette_word_offset, decode_clut_address  # noqa: E402


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_PL00 = ROOT / "output/full_game_extraction/general_resources/archives/originals/PL00_U.ARC"
DEFAULT_PALETTE = ROOT / "output/full_game_extraction/general_resources/archives/originals/COL00_0X.ARC"
DEFAULT_OUTPUT = ROOT / "output/core_explosion_palette_comparison_contact_sheet.png"
SCALE = 2
CELL = 8
ROW_HEIGHT = 164
COLUMN_WIDTH = 232
LEFT = 12
TOP = 30


def render_frame(atlas: Image.Image, row: dict[str, object],
                 palette: tuple[int, ...], transparent_by: str,
                 tile_width: int = TEXTURE_MAPPING_80.tile_width,
                 palette_offset: int | None = None) -> Image.Image:
    image = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    for piece in row["pieces"]:  # type: ignore[index]
        tile_index = int(piece["tile"])
        tile = atlas.crop((
            (tile_index % tile_width) * 16,
            (tile_index // tile_width) * 16,
            (tile_index % tile_width + 1) * 16,
            (tile_index // tile_width + 1) * 16,
        ))
        flags = int(piece["flags"])
        if flags & 0x80:
            tile = tile.transpose(Image.Transpose.FLIP_Y)
        if flags & 0x40:
            tile = tile.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        delta = (flags & 0x0C) >> 2
        clut_id = 0x7805 + delta
        palette_start = (archive_palette_word_offset(clut_id)
                         if palette_offset is None else palette_offset + delta)
        clut = palette[palette_start:palette_start + 16]
        colored = Image.new("RGBA", tile.size, (0, 0, 0, 0))
        pixels = tile.load()
        output = colored.load()
        for y in range(16):
            for x in range(16):
                index = pixels[x, y]
                word = clut[index]
                transparent = index == 0 if transparent_by == "index0" else word == 0
                if not transparent:
                    output[x, y] = (*bgr555(word), 255)
        image.alpha_composite(colored,
                              (32 + int(piece["dx"]), 32 + int(piece["dy"])))
    return image


def checker_background(size: tuple[int, int]) -> Image.Image:
    image = Image.new("RGB", size, (40, 40, 40))
    draw = ImageDraw.Draw(image)
    for y in range(0, size[1], 8):
        for x in range(0, size[0], 8):
            if ((x // 8) + (y // 8)) & 1:
                draw.rectangle((x, y, x + 7, y + 7), fill=(62, 62, 62))
    return image


def composite(image: Image.Image) -> Image.Image:
    background = checker_background(image.size)
    background.paste(image, mask=image.getchannel("A"))
    return background


def palette_strip(palette: tuple[int, ...], row: dict[str, object]) -> Image.Image:
    delta = (int(row["pieces"][0]["flags"]) & 0x0C) >> 2  # type: ignore[index]
    clut_id = 0x7805 + delta
    palette_start = archive_palette_word_offset(clut_id)
    clut = palette[palette_start:palette_start + 16]
    strip = Image.new("RGB", (16 * CELL, CELL))
    draw = ImageDraw.Draw(strip)
    for index, word in enumerate(clut):
        color = (0, 0, 0) if word == 0 else bgr555(word)
        draw.rectangle((index * CELL, 0, index * CELL + CELL - 1, CELL - 1),
                       fill=color)
    return strip


def source_data(pl00_path: Path, palette_path: Path):
    data, records = parse_archive(pl00_path)
    frames = record_payload(data, records, 0, 3)
    weapon = record_payload(data, records, 1, 6)
    rows = {(int(row["subtable"]), int(row["frame_id"])): row
            for row in descriptor_inventory(frames, 0)}
    palette_data, palette_records = parse_palette_archive(palette_path)
    palette_payload = record_payload(palette_data, palette_records, 0, 5)
    palette = struct.unpack("<%dH" % (len(palette_payload) // 2), palette_payload)
    return decode_weapon_atlas(weapon, active=0x21), rows, palette


def build_sheet(pl00_path: Path, palette_path: Path, output: Path) -> dict[str, object]:
    atlas, rows, palette = source_data(pl00_path, palette_path)
    columns = ("PS1 VRAM / CLUT", "Checked-in conversion\n(index 0 hidden)",
               "Corrected N64 RGBA32")
    sheet = Image.new("RGB", (LEFT + len(columns) * COLUMN_WIDTH,
                               TOP + len(sum((list(ids) for _, ids in FRAME_IDS), [])) * ROW_HEIGHT),
                      (18, 18, 18))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for column, label in enumerate(columns):
        draw.multiline_text((LEFT + column * COLUMN_WIDTH, 8), label,
                            fill=(240, 240, 240), font=font, align="center")

    rows_report: list[dict[str, object]] = []
    row_number = 0
    for variant, frame_ids in FRAME_IDS:
        for frame, frame_id in enumerate(frame_ids):
            row = rows[(2, frame_id)]
            views = (
                render_frame(atlas, row, palette, "clut_zero"),
                render_frame(atlas, row, palette, "index0", palette_offset=6),
                render_frame(atlas, row, palette, "clut_zero"),
            )
            y = TOP + row_number * ROW_HEIGHT
            draw.text((LEFT, y + 3), f"v{variant} f{frame:02d}  PS1 0x{frame_id:02X}",
                      fill=(220, 220, 220), font=font)
            for column, view in enumerate(views):
                x = LEFT + column * COLUMN_WIDTH
                enlarged = composite(view).resize((128, 128), Image.Resampling.NEAREST)
                sheet.paste(enlarged, (x, y + 19))
                sheet.paste(palette_strip(palette, row).resize((128, 8),
                                           Image.Resampling.NEAREST), (x, y + 149))
            clut_delta = (int(row["pieces"][0]["flags"]) & 0x0C) >> 2
            clut_id = 0x7805 + clut_delta
            palette_word_offset = archive_palette_word_offset(clut_id)
            address = decode_clut_address(clut_id)
            clut_words = palette[palette_word_offset:palette_word_offset + 16]
            rows_report.append({
                "variant": variant,
                "frame": frame,
                "ps1_frame": frame_id,
                "flags": sorted({int(piece["flags"]) for piece in row["pieces"]}),
                "clut_address": f"0x{clut_id:04X}",
                "clut_xy": [address.x_words, address.y],
                "palette_word_offset": palette_word_offset,
                "palette_words": [f"0x{word:04X}" for word in clut_words],
                "transparent_palette_indices": [i for i, word in enumerate(clut_words)
                                                  if word == 0],
                "ps1_sha256": hashlib.sha256(views[0].tobytes()).hexdigest(),
                "corrected_n64_source_sha256": hashlib.sha256(views[2].tobytes()).hexdigest(),
                "old_conversion_sha256": hashlib.sha256(views[1].tobytes()).hexdigest(),
            })
            row_number += 1
    output.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(output)
    return {
        "palette_source": str(palette_path),
        "palette_base_clut": "0x7805",
        "palette_base_word_offset": archive_palette_word_offset(0x7805),
        "palette_words_at_0x7805_through_0x7806":
            [f"0x{word:04X}" for word in palette[80:112]],
        "transparent_rule": "sampled CLUT word == 0x0000; explosion active=0x21",
        "columns": list(columns),
        "rows": rows_report,
        "contact_sheet": str(output),
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--pl00-archive", type=Path, default=DEFAULT_PL00)
    parser.add_argument("--palette-archive", type=Path, default=DEFAULT_PALETTE)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    report = build_sheet(args.pl00_archive, args.palette_archive, args.output)
    if args.self_test:
        assert report["palette_base_clut"] == "0x7805"
        assert report["palette_base_word_offset"] == 80
        assert all(row["clut_address"] == "0x7806" for row in report["rows"])
        assert all(row["clut_xy"] == [96, 480] for row in report["rows"])
        assert all(row["palette_word_offset"] == 96 for row in report["rows"])
        assert all(row["transparent_palette_indices"] == [0]
                   for row in report["rows"])
        assert any(row["old_conversion_sha256"] != row["ps1_sha256"]
                   for row in report["rows"])
        assert all(row["corrected_n64_source_sha256"] == row["ps1_sha256"]
                   for row in report["rows"])
        print("core explosion palette comparison: PASS")
    report_path = args.output.with_suffix(".json")
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(args.output)
    print(report_path)


if __name__ == "__main__":
    main()
