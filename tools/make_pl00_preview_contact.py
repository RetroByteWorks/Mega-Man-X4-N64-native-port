#!/usr/bin/env python3
from pathlib import Path

from PIL import Image, ImageDraw


ROOT = Path("output/pl00_complete_resource_extraction")
items = [
    ("PL00 record 1: raw VRAM upload, indexed", ROOT / "vram_previews/record_01_indexed.png"),
    ("PL00 record 5: raw VRAM upload, indexed", ROOT / "vram_previews/record_05_indexed.png"),
    ("PL00 slot 9: palette bank", ROOT / "palette/sp_palette_bank_slot9_preview.png"),
]
if (ROOT / "vram_previews/contact_sheet.png").exists():
    raise SystemExit("refusing to overwrite existing contact sheet")

font = None
margin = 16
label_h = 30
loaded = [(label, Image.open(path).convert("RGBA")) for label, path in items]
width = max(image.width for _, image in loaded) + margin * 2
height = sum(image.height + label_h + margin for _, image in loaded) + margin
sheet = Image.new("RGBA", (width, height), (32, 32, 32, 255))
draw = ImageDraw.Draw(sheet)
y = margin
for label, image in loaded:
    draw.text((margin, y), label, fill=(255, 255, 255, 255), font=font)
    y += label_h
    sheet.alpha_composite(image, (margin, y))
    y += image.height + margin
sheet.save(ROOT / "vram_previews/contact_sheet.png")
print(ROOT / "vram_previews/contact_sheet.png")
