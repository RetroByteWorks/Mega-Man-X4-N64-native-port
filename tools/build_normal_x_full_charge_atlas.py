#!/usr/bin/env python3
"""Build the full-charge atlas from the prepared Normal X shooting sheet."""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE_PNG = ROOT / "assets/X/Normal X/idle shoot/idle_shoot_crisp.png"
PALETTE_JSON = ROOT / "output/x_charge_palettes/x_charge_palettes.json"
ASSET_DIR = ROOT / "assets/X/Normal X/full charge shooting"
RUNTIME_DIR = ROOT / "filesystem/X/Normal X/full charge shooting"
OUTPUT_PNG = ASSET_DIR / "normal_x_full_charge_atlas.png"
OUTPUT_JSON = ASSET_DIR / "normal_x_full_charge_atlas.json"
OUTPUT_SPRITE = RUNTIME_DIR / "normal_x_full_charge_atlas.sprite"

# Order follows Normal X PS1 animation 0x5B, not the sheet's spatial order.
FRAMES = (
    (85, 3, "idle_04"),
    (86, 2, "idle_03"),
    (88, 4, "idle_07"),
    (89, 5, "idle_06"),
    (90, 6, "idle_05"),
    (91, 1, "idle_02"),
    (92, 0, "idle_01"),
)
RECTS = (
    (15, 15, 34, 45),  # idle_01
    (77, 16, 38, 44),  # idle_02
    (139, 16, 41, 44),  # idle_03
    (204, 16, 40, 44),  # idle_04
    (143, 79, 34, 45),  # idle_07
    (77, 80, 38, 44),  # idle_06
    (11, 80, 41, 44),  # idle_05
)


def palette_variant(source: Image.Image, source_palette: list[list[int]],
                    target_palette: list[list[int]], label: str) -> Image.Image:
    old = [tuple(color) for color in source_palette]
    if len(old) != 16 or len(set(old)) != 16 or len(target_palette) != 16:
        raise ValueError(f"{label}: expected distinct 16-color source and target palettes")
    pixels = source.convert("RGBA")
    output = []
    raw_pixels = pixels.tobytes()
    for offset in range(0, len(raw_pixels), 4):
        r, g, b, alpha = raw_pixels[offset:offset + 4]
        if alpha == 0:
            output.append((r, g, b, 0))
            continue
        ranked = sorted(
            (sum((channel - old_color[channel_index]) ** 2
                 for channel_index, channel in enumerate((r, g, b))), index)
            for index, old_color in enumerate(old)
        )
        if ranked[0][0] > 250 or ranked[1][0] - ranked[0][0] < 100:
            raise ValueError(f"{label}: ambiguous palette match for {(r, g, b)}")
        output.append((*target_palette[ranked[0][1]], alpha))
    result = Image.new("RGBA", pixels.size)
    result.putdata(output)
    return result


def main() -> None:
    sheet = Image.open(SOURCE_PNG).convert("RGBA")
    if sheet.size != (256, 128):
        raise ValueError(f"expected 256x128 prepared sheet, got {sheet.size}")

    palettes = json.loads(PALETTE_JSON.read_text())
    records = {entry["palette_bank_index"]: entry for entry in palettes["records"]}
    normal_clut = records[0]["cluts"][0]["rgb"]
    full_clut = records[0x29]["cluts"][0]["rgb"]

    poses = []
    atlas_y = 0
    for ps1_frame, crop_index, pose_name in FRAMES:
        x, y, width, height = RECTS[crop_index]
        normal_crop = sheet.crop((x, y, x + width, y + height))
        charged_crop = palette_variant(
            normal_crop, normal_clut, full_clut,
            f"PS1 frame {ps1_frame} ({pose_name})",
        )
        pose = {
            "ps1_frame": ps1_frame,
            "pose": pose_name,
            "crop_index": crop_index,
            "source_rect": {"x": x, "y": y, "width": width, "height": height},
            "atlas_rect": {"x": 0, "y": atlas_y, "width": width, "height": height},
            # Crops are visible bounds from centered 64x64 source cells.
            "origin_x": (width + 1) // 2,
            "origin_y": height,
        }
        poses.append((pose, charged_crop))
        atlas_y += height

    atlas = Image.new("RGBA", (max(crop.width for _, crop in poses), atlas_y), (0, 0, 0, 0))
    for pose, crop in poses:
        atlas.paste(crop, (pose["atlas_rect"]["x"], pose["atlas_rect"]["y"]))
        source = sheet.crop((pose["source_rect"]["x"], pose["source_rect"]["y"],
                             pose["source_rect"]["x"] + pose["source_rect"]["width"],
                             pose["source_rect"]["y"] + pose["source_rect"]["height"]))
        target = atlas.crop((pose["atlas_rect"]["x"], pose["atlas_rect"]["y"],
                             pose["atlas_rect"]["x"] + pose["atlas_rect"]["width"],
                             pose["atlas_rect"]["y"] + pose["atlas_rect"]["height"]))
        if source.size != target.size or source.getchannel("A").tobytes() != target.getchannel("A").tobytes():
            raise ValueError(f"PS1 frame {pose['ps1_frame']}: crop geometry/transparency changed")

    ASSET_DIR.mkdir(parents=True, exist_ok=True)
    RUNTIME_DIR.mkdir(parents=True, exist_ok=True)
    atlas.save(OUTPUT_PNG)
    OUTPUT_JSON.write_text(json.dumps({
        "source_sheet": str(SOURCE_PNG.relative_to(ROOT)),
        "palette_bank_index": "0x29",
        "source_palette_clut": "player_base_clut",
        "atlas_dimensions": list(atlas.size),
        "frame_order": [frame for frame, _, _ in FRAMES],
        "frames": [pose for pose, _ in poses],
    }, indent=2) + "\n")

    mksprite = Path("/opt/libdragon/bin/mksprite")
    if not mksprite.is_file():
        raise FileNotFoundError(f"mksprite not found: {mksprite}")
    with tempfile.TemporaryDirectory(prefix="normal-x-full-charge-") as temp:
        subprocess.run([str(mksprite), "-f", "RGBA32", "-o", temp, str(OUTPUT_PNG)], check=True)
        generated = Path(temp) / f"{OUTPUT_PNG.stem}.sprite"
        if not generated.is_file():
            raise RuntimeError(f"mksprite did not create {generated.name}")
        shutil.copyfile(generated, OUTPUT_SPRITE)

    print(f"Generated {OUTPUT_PNG} ({atlas.width}x{atlas.height})")
    print(f"Generated {OUTPUT_SPRITE}")


if __name__ == "__main__":
    main()
