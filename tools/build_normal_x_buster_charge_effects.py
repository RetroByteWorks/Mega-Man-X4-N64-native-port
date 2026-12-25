#!/usr/bin/env python3
"""Build the non-destructive Normal X Buster charge-effect asset package.

The source artwork is already isolated in the existing investigation sample
folders.  This script only crops those transparent sample strips into named
runtime frames, writes production sheets/manifest data, and converts the new
frames to libdragon RGBA32 sprites in a new filesystem directory.
"""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OUTPUT = ROOT / "output/normal_x_buster_charge_effects_production"
DEFAULT_RUNTIME = ROOT / "filesystem/X/Normal X/buster_charge_effects"
MISSING = (0, 0, 0, 0)


def crop_frames(sheet: Image.Image, width: int, height: int, count: int) -> list[Image.Image]:
    return [sheet.crop((i * width, 0, (i + 1) * width, height))
            for i in range(count)]


def save_frame(frame: Image.Image, path: Path) -> None:
    frame.convert("RGBA").save(path, "PNG", optimize=False)


def make_sheet(frames: list[Image.Image]) -> Image.Image:
    width = sum(frame.width for frame in frames)
    height = max(frame.height for frame in frames)
    sheet = Image.new("RGBA", (width, height), MISSING)
    x = 0
    for frame in frames:
        sheet.alpha_composite(frame.convert("RGBA"), (x, 0))
        x += frame.width
    return sheet


def make_contact_sheet(groups: list[tuple[str, list[Image.Image]]], path: Path) -> tuple[int, int]:
    scale = 3
    label_height = 18
    gap = 12
    row_heights = [max(frame.height for frame in frames) * scale + label_height
                   for _, frames in groups]
    width = max(sum(frame.width for frame in frames) * scale + gap * (len(frames) - 1)
                for _, frames in groups)
    height = sum(row_heights) + gap * (len(groups) - 1)
    output = Image.new("RGBA", (width, height), (24, 24, 32, 255))
    draw = ImageDraw.Draw(output)
    y = 0
    for group_index, (group_name, frames) in enumerate(groups):
        draw.text((0, y), group_name, fill=(255, 255, 255, 255), font=ImageFont.load_default())
        frame_y = y + label_height
        x = 0
        for index, frame in enumerate(frames, 1):
            enlarged = frame.resize((frame.width * scale, frame.height * scale), Image.Resampling.NEAREST)
            output.alpha_composite(enlarged, (x, frame_y))
            draw.text((x, frame_y + enlarged.height + 1), f"{index}",
                      fill=(255, 255, 255, 255), font=ImageFont.load_default())
            x += enlarged.width + gap
        y += row_heights[group_index] + (gap if group_index + 1 < len(groups) else 0)
    output.save(path, "PNG", optimize=False)
    return output.size


def convert_sprite(png: Path, destination: Path, mksprite: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="normal-x-buster-mksprite-", dir=str(destination.parent)) as temp:
        subprocess.run([str(mksprite), "-f", "RGBA32", "-o", temp, str(png)], check=True)
        generated = Path(temp) / f"{png.stem}.sprite"
        if not generated.is_file():
            raise RuntimeError(f"mksprite did not create {generated}")
        shutil.copy2(generated, destination)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--runtime", type=Path, default=DEFAULT_RUNTIME)
    parser.add_argument("--mksprite", type=Path, default=Path("/opt/libdragon/bin/mksprite"))
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    output = args.output.resolve()
    runtime = args.runtime.resolve()
    output.mkdir(parents=True, exist_ok=True)
    runtime.mkdir(parents=True, exist_ok=True)

    source_dir = ROOT / "output/normal_x_buster_charge_effects_sample"
    sources = {
        "mid_projectile": source_dir / "mid_charge_projectile_candidates.png",
        "mid_muzzle": source_dir / "mid_charge_muzzle_expansion_candidates.png",
        "full_projectile": source_dir / "full_charge_projectile_ABC.png",
        "full_ring": source_dir / "full_charge_energy_ring_01_06.png",
    }
    for path in sources.values():
        if not path.is_file():
            raise FileNotFoundError(path)
    if not args.mksprite.is_file():
        raise FileNotFoundError(args.mksprite)

    mid_projectile = crop_frames(Image.open(sources["mid_projectile"]).convert("RGBA"), 32, 32, 4)
    mid_muzzle = crop_frames(Image.open(sources["mid_muzzle"]).convert("RGBA"), 32, 32, 4)
    full_projectile = crop_frames(Image.open(sources["full_projectile"]).convert("RGBA"), 64, 32, 3)
    full_ring = crop_frames(Image.open(sources["full_ring"]).convert("RGBA"), 64, 80, 6)

    groups = {
        "mid_projectile": ("mid_charge_projectile_sheet.png", mid_projectile, 32, 32),
        "mid_muzzle": ("mid_charge_muzzle_expansion_sheet.png", mid_muzzle, 32, 32),
        "full_projectile": ("full_charge_projectile_sheet.png", full_projectile, 64, 32),
        "full_ring": ("full_charge_energy_ring_sheet.png", full_ring, 64, 80),
    }
    for name, (sheet_name, frames, _, _) in groups.items():
        make_sheet(frames).save(output / sheet_name, "PNG", optimize=False)

    frame_names = {
        "mid_projectile": [f"P{i}" for i in range(1, 5)],
        "mid_muzzle": [f"M{i}" for i in range(1, 5)],
        "full_projectile": ["A", "B", "C"],
        "full_ring": [f"R{i}" for i in range(1, 7)],
    }
    runtime_paths: dict[str, list[str]] = {}
    frame_dimensions: dict[str, list[list[int]]] = {}
    for name, (_, frames, width, height) in groups.items():
        frame_dir = output / "frames" / name
        frame_dir.mkdir(parents=True, exist_ok=True)
        runtime_dir = runtime / name
        paths: list[str] = []
        dimensions: list[list[int]] = []
        for frame_name, frame in zip(frame_names[name], frames):
            png_path = frame_dir / f"{frame_name}.png"
            save_frame(frame, png_path)
            sprite_path = runtime_dir / f"{frame_name}.sprite"
            convert_sprite(png_path, sprite_path, args.mksprite)
            paths.append(str(sprite_path.relative_to(ROOT)))
            dimensions.append([width, height])
        runtime_paths[name] = paths
        frame_dimensions[name] = dimensions

    contact_size = make_contact_sheet([
        ("MID PROJECTILE (P1-P4, provisional source order)", mid_projectile),
        ("MID MUZZLE (M1-M4, provisional source order)", mid_muzzle),
        ("FULL PROJECTILE (A-B-C)", full_projectile),
        ("FULL RING (R1-R6)", full_ring),
    ], output / "normal_x_buster_charge_effects_contact_preview.png")

    manifest = {
        "description": "Production Normal X Buster charge-effect sheets and runtime frames.",
        "source_artwork_unchanged": True,
        "source_sample": "output/normal_x_buster_charge_effects_sample",
        "sheets": {
            "mid_projectile": {
                "path": "mid_charge_projectile_sheet.png",
                "dimensions": [128, 32],
                "frame_dimensions": [32, 32],
                "frames": [
                    {"label": "P1", "source_coordinate": [305, 310]},
                    {"label": "P2", "source_coordinate": [342, 310]},
                    {"label": "P3", "source_coordinate": [377, 311]},
                    {"label": "P4", "source_coordinate": [412, 310]},
                ],
                "order_status": "provisional source-coordinate order; visual animation order remains unconfirmed",
            },
            "mid_muzzle": {
                "path": "mid_charge_muzzle_expansion_sheet.png",
                "dimensions": [128, 32],
                "frame_dimensions": [32, 32],
                "frames": [
                    {"label": "M1", "source_coordinate": [208, 310]},
                    {"label": "M2", "source_coordinate": [231, 307]},
                    {"label": "M3", "source_coordinate": [255, 308]},
                    {"label": "M4", "source_coordinate": [288, 307]},
                ],
                "order_status": "provisional source-coordinate order; visual animation order remains unconfirmed",
            },
            "full_projectile": {
                "path": "full_charge_projectile_sheet.png",
                "dimensions": [192, 32],
                "frame_dimensions": [64, 32],
                "frames": [{"label": label} for label in ["A", "B", "C"]],
                "order_status": "existing A/B/C sample order; original PS1 tile-to-frame mapping remains unresolved",
            },
            "full_ring": {
                "path": "full_charge_energy_ring_sheet.png",
                "dimensions": [384, 80],
                "frame_dimensions": [64, 80],
                "frames": [{"label": f"R{i}"} for i in range(1, 7)],
                "order_status": "existing extracted ring-frame order",
            },
        },
        "runtime_frames": runtime_paths,
        "runtime_frame_dimensions": frame_dimensions,
        "timing": {
            "charge_thresholds_ticks": {"low": "0-24", "mid": "25-98", "full": "99"},
            "mid_projectile": "P1-P4 over launch and then P4 in flight; provisional order",
            "mid_muzzle": "M1-M4, one frame per launch tick, hidden after release",
            "full_projectile": "A/B/C, one frame every 3 ticks while active",
            "full_ring": "R1-R6, one frame every 2 ticks for 12 ticks at the launch muzzle",
        },
        "contact_preview": {
            "path": "normal_x_buster_charge_effects_contact_preview.png",
            "dimensions": list(contact_size),
            "scale": 3,
            "resampling": "nearest-neighbor",
        },
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote production assets to {output}")
    print(f"Wrote runtime sprites to {runtime}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
