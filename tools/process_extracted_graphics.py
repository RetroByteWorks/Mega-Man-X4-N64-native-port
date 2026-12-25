#!/usr/bin/env python3
"""Inventory existing full-game extraction outputs and make review sheets.

This consumes only output/full_game_extraction. It never reads the disc or
rewrites the existing extraction. Existing source-colored PNGs are catalogued
as such; generic indexed VRAM previews are kept indexed unless a recorded
palette/CLUT relationship exists.
"""

from __future__ import annotations

import csv
import json
import re
from collections import Counter, defaultdict
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


SOURCE = Path("output/full_game_extraction")
PROJECT = Path(".")
DATE_TAG = "20261206"


def unique_output() -> Path:
    base = SOURCE / f"color_conversion_contact_sheets_{DATE_TAG}"
    candidate = base
    index = 2
    while candidate.exists():
        candidate = SOURCE / f"color_conversion_contact_sheets_{DATE_TAG}_v{index}"
        index += 1
    return candidate


def classify(path: Path, mode: str) -> tuple[str, str]:
    text = path.as_posix()
    if path.stem.endswith("_stp"):
        return "transparency_mask", "grayscale transparency/occupancy mask; not a color image"
    if "/general_resources/palettes/" in text:
        return "exact_bgr555_palette_preview", "source BGR555 palette; RGBA preview"
    if "/general_resources/png/handler1_indexed/" in text:
        return "generic_vram_indexed_preview", "indexed only; no verified CLUT binding"
    if "/general_resources/contact_sheets/" in text or "/character_resources/" in text and any(x in text for x in ("contact_sheet", "animation_sheets", "distinct_head")):
        return "contact_sheet_or_sheet", "derived review sheet"
    if "/character_resources/" in text and mode == "RGBA":
        return "source_colored_character_art", "existing source-colored RGBA output"
    if "/character_resources/" in text and mode == "RGB":
        return "character_review_sheet", "derived review sheet"
    return "other_existing_png", "existing PNG; provenance requires review"


def exact_frame(path: Path) -> bool:
    return re.search(r"/frame_\d+\.png$", path.as_posix()) is not None


def label_for(path: Path) -> str:
    name = path.stem
    if len(name) > 24:
        name = name[-24:]
    return name


def sheet(images: list[Path], dst: Path, title: str, thumb=(192, 128), cols=8) -> None:
    if not images:
        return
    label_h = 22
    cell_w, cell_h = thumb[0], thumb[1] + label_h
    rows = (len(images) + cols - 1) // cols
    out = Image.new("RGB", (cols * cell_w, rows * cell_h + 30), (28, 28, 32))
    draw = ImageDraw.Draw(out)
    draw.text((6, 6), f"{title} ({len(images)})", fill=(255, 255, 255))
    for i, path in enumerate(images):
        x = (i % cols) * cell_w
        y = 30 + (i // cols) * cell_h
        try:
            with Image.open(path) as source:
                im = source.convert("RGBA")
                im.thumbnail((thumb[0] - 8, thumb[1] - 8), Image.Resampling.NEAREST)
                px = x + (thumb[0] - im.width) // 2
                py = y + (thumb[1] - im.height) // 2
                out.paste(im, (px, py), im)
        except Exception:
            draw.rectangle((x + 4, y + 4, x + thumb[0] - 4, y + thumb[1] - 4), outline=(255, 80, 80), width=2)
        draw.text((x + 4, y + thumb[1] + 2), label_for(path), fill=(230, 230, 230))
    dst.parent.mkdir(parents=True, exist_ok=True)
    out.save(dst)


def load_json(path: Path, fallback):
    try:
        return json.loads(path.read_text())
    except Exception:
        return fallback


def main() -> None:
    if not SOURCE.is_dir():
        raise SystemExit(f"missing extraction directory: {SOURCE}")
    out = unique_output()
    (out / "contact_sheets").mkdir(parents=True)
    (out / "reports").mkdir(parents=True)
    (out / "converted_color_references").mkdir(parents=True)
    (out / "indexed_unresolved_references").mkdir(parents=True)

    png_rows = []
    counts = Counter()
    mode_counts = Counter()
    category_paths: defaultdict[str, list[Path]] = defaultdict(list)
    for path in sorted(SOURCE.rglob("*.png")):
        # Keep prior conversion snapshots out of the source inventory so each
        # run describes the original full-game extraction exactly once.
        if any(part.startswith("color_conversion_contact_sheets_") for part in path.parts):
            continue
        try:
            with Image.open(path) as im:
                mode = im.mode
                width, height = im.size
        except Exception as exc:
            png_rows.append({"path": str(path), "status": f"unreadable: {exc}"})
            counts["unreadable"] += 1
            continue
        category, status = classify(path, mode)
        row = {
            "path": str(path),
            "mode": mode,
            "width": width,
            "height": height,
            "category": category,
            "conversion_status": status,
        }
        png_rows.append(row)
        counts[category] += 1
        mode_counts[mode] += 1
        if category == "source_colored_character_art":
            category_paths["character_colored_art"].append(path)
        elif category == "generic_vram_indexed_preview":
            category_paths["generic_indexed_sector_previews"].append(path)
        elif category == "exact_bgr555_palette_preview":
            category_paths["bgr555_palettes"].append(path)

    fields = ["path", "mode", "width", "height", "category", "conversion_status", "status"]
    with (out / "reports/png_inventory.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(png_rows)

    # Full-frame assemblies are better for visual review than thousands of
    # individual 16x16 component images.
    full_frames = {
        "normal_x_full_frames": sorted((SOURCE / "character_resources/x/normal").rglob("frame_*.png")),
        "fourth_armor_full_frames": sorted((SOURCE / "character_resources/x/fourth_armor").rglob("frame_*.png")),
        "zero_full_frames": sorted((SOURCE / "character_resources/zero/sprites/assembled_frames").rglob("frame_*.png")),
    }
    # Exclude component files whose basename has a suffix after the numeric id.
    for key, paths in list(full_frames.items()):
        full_frames[key] = [p for p in paths if exact_frame(p)]
        sheet(full_frames[key], out / "contact_sheets" / f"{key}.png", key.replace("_", " ").title(), thumb=(192, 128), cols=8)

    sheet(category_paths["bgr555_palettes"], out / "contact_sheets/bgr555_palette_previews.png", "Exact BGR555 palette previews", thumb=(192, 128), cols=8)
    # The generic archive extractor already made one labeled sheet per archive;
    # this index provides a single entry point for reviewing those sheets.
    existing_generic_sheets = sorted((SOURCE / "general_resources/contact_sheets").glob("*.png"))
    sheet(existing_generic_sheets, out / "contact_sheets/generic_archive_contact_sheet_index.png", "Generic archive indexed contact sheets", thumb=(192, 128), cols=6)

    raw_inventory = load_json(SOURCE / "general_resources/reports/resource_inventory.json", [])
    raw_counts = Counter()
    if isinstance(raw_inventory, list):
        for item in raw_inventory:
            raw_counts[f"handler_{item.get('handler')}"] += 1

    master = load_json(SOURCE / "character_resources/inventory/master_inventory.json", {})
    cluts = sorted({entry.get("arm_clut") for entry in master.get("entries", []) if entry.get("arm_clut") and entry.get("arm_clut") != "unclassified"})
    palette_bank = load_json(SOURCE / "character_resources/shared/palettes/palette_bank_inventory.json", {})
    palette_banks = []
    for item in palette_bank.get("archives", []):
        palette_banks.append({
            "profile_id": item.get("profile_id"),
            "archive": item.get("archive"),
            "palette_count_16color": item.get("palette_count"),
            "word_count": item.get("word_count"),
        })

    report = {
        "source_directory": str(SOURCE),
        "output_directory": str(out),
        "png_count": len(png_rows),
        "png_mode_counts": dict(mode_counts),
        "png_category_counts": dict(counts),
        "raw_resource_handler_counts": dict(raw_counts),
        "known_character_cluts": cluts,
        "verified_palette_banks": palette_banks,
        "format_findings": {
            "4bpp": "Generic handler-1 sector previews are indexed 4bpp, 256x16 pixels per 0x800-byte sector; no source CLUT is bound to those generic previews.",
            "8bpp": "No existing extraction metadata established an 8bpp payload-to-palette mapping; no guessed conversion was performed.",
            "15bit_direct_color": "No existing extraction metadata established a 15-bit direct-color graphics payload; no guessed conversion was performed.",
        },
        "color_conversion_policy": "Existing RGBA character outputs and BGR555 palette previews are treated as correctly colorized. Generic indexed VRAM previews remain indexed because the extraction does not establish their original CLUT association.",
        "unresolved": [
            "Generic handler-1 stage/common uploads lack a verified palette/CLUT association in the existing extraction.",
            "The exact Normal X charged-projectile pixel payload remains unresolved in the existing archive research.",
        ],
        "contact_sheets": [str(p) for p in sorted((out / "contact_sheets").glob("*.png"))],
    }
    (out / "reports/conversion_summary.json").write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")

    lines = [
        "# Existing Extraction Color Conversion and Contact Sheets",
        "",
        "This report processes only the existing `output/full_game_extraction/` tree. It does not read the disc and does not modify the prior extraction.",
        "",
        "## Inventory",
        "",
        f"- Existing PNGs inventoried: **{len(png_rows)}**.",
        f"- PNG modes: `{dict(mode_counts)}`.",
        f"- Existing raw-resource handler records represented by the inventory: `{dict(raw_counts)}`.",
        "- Every PNG is listed in `reports/png_inventory.csv` with its mode, dimensions, provenance category, and conversion status.",
        "",
        "## Color conversion decisions",
        "",
        f"- Existing source-colored character artwork: **{counts['source_colored_character_art']} RGBA PNGs**; retained as verified color output from the existing extraction.",
        f"- Exact BGR555 palette previews: **{counts['exact_bgr555_palette_preview']} RGBA PNGs**; these use the recovered palette words, with palette index 0 transparent in the preview.",
        f"- Generic indexed VRAM previews: **{counts['generic_vram_indexed_preview']} PNGs**; retained as indexed 4bpp because no verified per-upload CLUT mapping exists.",
        "- No 8bpp or 15-bit direct-color conversion was asserted because the existing metadata does not establish a trustworthy payload format and palette mapping for those records.",
        "",
        "Known verified character CLUT selections in the existing metadata are: " + ", ".join(cluts) + ".",
        "",
        "## Contact sheets",
        "",
        "The new contact sheets are under `contact_sheets/`. They cover Normal X full-frame assemblies, Fourth Armor full-frame assemblies, Zero full-frame assemblies, exact BGR555 palettes, and an index of the generic archive contact sheets.",
        "",
        "## Remaining limits",
        "",
        "Applying a palette to a generic VRAM upload without knowing its runtime CLUT would produce a visually plausible but unverified result, so those previews remain indexed. The unresolved Normal X charged-projectile payload is unchanged; no ordinary Buster artwork was substituted.",
    ]
    (out / "reports/color_conversion_report.md").write_text("\n".join(lines) + "\n")
    print(json.dumps({"output": str(out), "png_count": len(png_rows), "modes": dict(mode_counts), "categories": dict(counts)}, indent=2))


if __name__ == "__main__":
    main()
