#!/usr/bin/env python3
"""Compare multiple physical PS1 VRAM captures and archived palettes.

This is intentionally format-focused. It does not infer which game system
wrote a changed word; it reports coordinates, packed words, RGB555 channels,
and STP changes so a later research tool can attach source-specific meaning.

Example:
  python3 tools/mmx4_vram_compare.py \
    --capture baseline=references/duckstation_dumps/vram/baseline_vram.bin \
    --capture walking=references/duckstation_dumps/vram/walking_vram.bin \
    --region 384,0,64,16 \
    --clut 0,480,256,8 \
    --archive-palette output/title_screen/raw/COL0E_U0_entry00_type00005.bin \
    --output-dir /tmp/mmx4-vram-report
"""

from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path
import sys

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from mmx4dev.color import decode_ps1_palette  # noqa: E402
from mmx4dev.provenance import CaptureProvenance, load_metadata  # noqa: E402
from mmx4dev.vram import VramDump, VramRect, compare_palette_words  # noqa: E402


def pair(value: str) -> tuple[str, Path]:
    name, separator, path = value.partition("=")
    if not separator or not name or not path:
        raise argparse.ArgumentTypeError("expected NAME=PATH")
    return name, Path(path)


def rect(value: str) -> VramRect:
    try:
        x, y, width, height = (int(item, 0) for item in value.split(","))
        result = VramRect(x, y, width, height)
        result.validate()
        return result
    except (TypeError, ValueError) as exc:
        raise argparse.ArgumentTypeError("expected X,Y,WIDTH,HEIGHT") from exc


def palette_strip(palettes: list[tuple[str, list]], output: Path) -> None:
    """Write a labeled palette contact sheet when Pillow is available."""
    row_height = 34
    label_width = 180
    width = label_width + 16 * 24
    image = Image.new("RGB", (width, max(1, len(palettes)) * row_height), "#202020")
    draw = ImageDraw.Draw(image)
    for row, (label, colors) in enumerate(palettes):
        y = row * row_height
        draw.text((4, y + 10), label, fill="white")
        for index, color in enumerate(colors[:16]):
            x = label_width + index * 24
            draw.rectangle((x, y + 7, x + 22, y + 29), fill=color.rgb888)
            draw.text((x + 7, y + 12), f"{index:X}",
                      fill="black" if sum(color.rgb888) > 360 else "white")
    image.save(output)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Compare one or more 1 MiB PS1 VRAM dumps and CLUTs.",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    parser.add_argument("--capture", action="append", type=pair, required=True,
                        help="named VRAM capture as NAME=PATH; repeatable")
    parser.add_argument("--region", action="append", type=rect,
                        help="physical word rectangle to compare; repeatable")
    parser.add_argument("--clut", action="append", type=rect,
                        help="CLUT rectangle; height is normally one row")
    parser.add_argument("--archive-palette", type=Path,
                        help="archived little-endian PS1 palette payload")
    parser.add_argument("--screenshot", action="append", type=pair,
                        help="capture-associated screenshot as NAME=PATH")
    parser.add_argument("--metadata", action="append", type=pair,
                        help="capture metadata JSON as NAME=PATH")
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--max-changes", type=int, default=10000)
    args = parser.parse_args(argv)

    if not args.region and not args.clut:
        parser.error("at least one --region or --clut is required")
    if args.max_changes < 0:
        parser.error("--max-changes cannot be negative")
    try:
        args.output_dir.mkdir(parents=True, exist_ok=True)
        screenshots = dict(args.screenshot or [])
        metadata_paths = dict(args.metadata or [])
        dumps = [(name, VramDump.load(path)) for name, path in args.capture]
        if len({name for name, _ in dumps}) != len(dumps):
            raise ValueError("capture names must be unique")
        provenance = []
        for name, path in args.capture:
            meta = load_metadata(metadata_paths.get(name))
            provenance.append(CaptureProvenance.from_path(
                name, path, screenshot=screenshots.get(name), metadata=meta).to_dict())

        regions = []
        for region in args.region or []:
            base_name, base = dumps[0]
            entry = {"rect": region.__dict__, "base": base_name, "captures": []}
            for name, dump in dumps[1:]:
                changes = base.compare(dump, region, max_changes=args.max_changes)
                entry["captures"].append({
                    "name": name,
                    "changed_words": len(changes),
                    "changes_truncated": len(changes) == args.max_changes,
                    "changes": [{
                        "x": change.x, "y": change.y,
                        "before": f"0x{change.before:04X}",
                        "after": f"0x{change.after:04X}",
                        "before_rgb": change.before_color.rgb888,
                        "after_rgb": change.after_color.rgb888,
                        "before_stp": change.before_color.stp,
                        "after_stp": change.after_color.stp,
                    } for change in changes],
                })
            regions.append(entry)

        palette_rows = []
        palette_sheet = []
        archive_colors = None
        if args.archive_palette:
            archive_colors = decode_ps1_palette(args.archive_palette.read_bytes())
        for clut in args.clut or []:
            for name, dump in dumps:
                colors = dump.clut(clut.x, clut.y, clut.width)
                row = {"capture": name, "rect": clut.__dict__,
                       "words": [f"0x{color.word:04X}" for color in colors],
                       "stp_set": sum(color.stp for color in colors)}
                if archive_colors is not None:
                    expected = archive_colors[:len(colors)]
                    row["archive_comparison"] = compare_palette_words(colors, expected)
                palette_rows.append(row)
                palette_sheet.append((f"{name} ({clut.x},{clut.y})", colors))

        if palette_sheet:
            palette_strip(palette_sheet, args.output_dir / "palette_contact_sheet.png")
        report = {
            "tool": "mmx4_vram_compare",
            "capture_count": len(dumps),
            "provenance": provenance,
            "regions": regions,
            "palettes": palette_rows,
            "archive_palette": str(args.archive_palette) if args.archive_palette else None,
        }
        (args.output_dir / "vram_comparison.json").write_text(
            json.dumps(report, indent=2) + "\n", encoding="utf-8")
        with (args.output_dir / "palette_progression.csv").open("w", newline="") as stream:
            writer = csv.writer(stream)
            writer.writerow(["capture", "x", "y", "index", "word", "stp", "red5", "green5", "blue5"])
            for row in palette_rows:
                colors = next(dump.clut(row["rect"]["x"], row["rect"]["y"], row["rect"]["width"])
                              for name, dump in dumps if name == row["capture"])
                for index, color in enumerate(colors):
                    writer.writerow([row["capture"], row["rect"]["x"], row["rect"]["y"],
                                     index, f"0x{color.word:04X}", int(color.stp),
                                     color.red5, color.green5, color.blue5])
        print(json.dumps({"status": "PASS", "captures": len(dumps),
                          "regions": len(regions), "palette_rows": len(palette_rows)}, indent=2))
        return 0
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

