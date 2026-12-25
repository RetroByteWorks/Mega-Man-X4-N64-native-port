#!/usr/bin/env python3
"""Build the non-production Nintendo 64 development title-screen previews.

This tool reads only the verified title-screen reconstruction and original
title assets. It writes output/title_screen/n64/ and does not touch production
code, the Makefile, ARC files, the ROM filesystem, or ROM images.

The replacement lettering is hand-reconstructed from the original italic
title-menu sprite shapes and palette. FONT8X8 is intentionally not used: its
code-page mapping and relationship to the italic menu font are unresolved.
"""
from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

from PIL import Image, ImageDraw

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

from assemble_title_screen import (  # noqa: E402
    RAW,
    SCREEN_H,
    SCREEN_W,
    TITLE_OBJECTS,
    make_sprite,
    parse_frames,
    place_sprite,
    read_u16_palette,
    upload_atlas,
)

RESTORED = ROOT / "output" / "title_screen" / "restored"
ASSEMBLED = ROOT / "output" / "title_screen" / "assembled"
OUT = ROOT / "output" / "title_screen" / "n64"


def build_original_parts() -> tuple[Image.Image, Image.Image, Image.Image, Image.Image, Image.Image, tuple[int, int]]:
    """Return restored parts, selected menu, and the source logo position."""
    frames = parse_frames((RAW / "title_frames.bin").read_bytes())
    palette = read_u16_palette(
        (RAW / "COL0E_U0_entry00_type00005.bin").read_bytes()
    )
    title_atlas, title_width, _ = upload_atlas(
        (RAW / "title_texture_upload.bin").read_bytes(), 3, 16
    )

    logo_canvas = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    for object_id in (0, 1):
        x, y, frame, bank, _ = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(
            frame, bank, frames, title_atlas, title_width, palette
        )
        place_sprite(logo_canvas, image, bounds, x, y)
    logo_bbox = logo_canvas.getchannel("A").getbbox()
    if logo_bbox is None:
        raise RuntimeError("source logo is empty")
    logo = logo_canvas.crop(logo_bbox)

    selected_menu, _ = make_sprite(
        2, 6, frames, title_atlas, title_width, palette
    )

    def source_object(object_id: int) -> Image.Image:
        x, y, frame, bank, _ = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(
            frame, bank, frames, title_atlas, title_width, palette
        )
        canvas = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
        place_sprite(canvas, image, bounds, x, y)
        return canvas

    background = Image.open(
        RESTORED / "restored_background_earth_space.png"
    ).convert("RGBA")
    return background, logo, source_object(7), source_object(9), selected_menu, logo_bbox[:2]


def crop_source_glyph(filename: str, x0: int, x1: int) -> Image.Image:
    """Crop one common glyph from an original 10-pixel-high menu sprite."""
    image = Image.open(ASSEMBLED / filename).convert("RGBA")
    return image.crop((x0, 0, x1, image.height))


def custom_glyph(mask_rows: tuple[str, ...], palette_source: Image.Image) -> Image.Image:
    """Render an unavailable glyph with the original menu's palette family."""
    width = max(len(row) for row in mask_rows)
    height = len(mask_rows)
    mask = Image.new("L", (width, height), 0)
    pixels = mask.load()
    for y, row in enumerate(mask_rows):
        # A small row-dependent shear keeps the original italic direction.
        shift = max(0, (height - 1 - y) // 4)
        for x, value in enumerate(row):
            if value == "1":
                pixels[min(width - 1, x + shift), y] = 255

    colors = [color for color, count in Counter(palette_source.getdata()).most_common()
              if color[3] != 0]
    # The selected title-text bank is the highlighted bank (source bank 6),
    # not the dim bank used by the old development preview.  These exact
    # colors are the four verified highlight roles in that bank.
    shadow = next((c for c in colors if c[:3] == (16, 32, 49)),
                  (16, 32, 49, 255))
    dark = next((c for c in colors if c[:3] == (65, 65, 90)),
                (65, 65, 90, 255))
    mid = next((c for c in colors if c[:3] == (139, 148, 156)),
               (139, 148, 156, 255))
    face = next((c for c in colors if c[:3] == (255, 246, 255)),
                (255, 246, 255, 255))

    output = Image.new("RGBA", (width + 2, height + 2), (0, 0, 0, 0))
    # Source-like dark outline/shadow, then the shaded face.
    for y in range(height):
        for x in range(width):
            if mask.getpixel((x, y)):
                output.putpixel((x + 1, y + 1), face)
                for ox, oy, color in ((0, 1, mid), (1, 1, dark), (1, 2, shadow)):
                    if 0 <= x + 1 + ox < output.width and 0 <= y + 1 + oy < output.height:
                        if output.getpixel((x + 1 + ox, y + 1 + oy))[3] == 0:
                            output.putpixel((x + 1 + ox, y + 1 + oy), color)
    return output


def recolor_to_selected_menu(glyph: Image.Image, selected_source: Image.Image) -> Image.Image:
    """Map dim source-menu colors onto the verified bright selected bank."""
    source_colors = [color for color, _ in Counter(glyph.getdata()).most_common()
                     if color[3] != 0]
    target_colors = [color for color, _ in Counter(selected_source.getdata()).most_common()
                     if color[3] != 0]
    mapping = dict(zip(source_colors, target_colors))
    output = Image.new("RGBA", glyph.size, (0, 0, 0, 0))
    for y in range(glyph.height):
        for x in range(glyph.width):
            color = glyph.getpixel((x, y))
            if color[3] != 0:
                output.putpixel((x, y), mapping.get(color, target_colors[0]))
    return output


def make_subtitle(selected_source: Image.Image) -> Image.Image:
    # Clean silhouettes are based on the verified 10-pixel-high italic menu
    # shapes. The tightly packed source sprites are used as style references;
    # copying their neighboring edge pixels would make the new wording unreadable.
    rows = {
        "N": ("1100011", "1100011", "1110011", "1110011", "1101011",
              "1101111", "1100111", "1100011", "1100011", "1100011"),
        "I": ("111111", "111111", "001110", "001110", "001110",
              "001110", "001110", "001110", "111111", "111111"),
        "T": ("1111111", "1111111", "001110", "001110", "001110",
              "001110", "001110", "001110", "001110", "001110"),
        "E": ("111111", "111111", "110000", "110000", "111110",
              "111110", "110000", "110000", "111111", "111111"),
        "O": ("011110", "111111", "110011", "110011", "110011",
              "110011", "110011", "110011", "111111", "011110"),
        "P": ("111110", "111111", "110011", "110011", "111110",
              "111100", "110000", "110000", "110000", "110000"),
        "R": ("111110", "111111", "110011", "110011", "111110",
              "111100", "110110", "110011", "110011", "110011"),
        "D": ("111110", "111111", "110011", "110011", "110011",
              "110011", "110011", "110011", "111111", "111110"),
        "6": ("001110", "011100", "110000", "111110", "110011",
              "110011", "110011", "111111", "011110", "001100"),
        "4": ("000110", "001110", "011110", "110110", "110110",
              "111111", "111111", "000110", "000110", "000110"),
    }
    source = {letter: custom_glyph(pattern, selected_source)
              for letter, pattern in rows.items()}

    pieces: list[Image.Image | None] = []
    for char in "NINTENDO 64 PORT":
        pieces.append(None if char == " " else source[char])
    advance_gap = 1
    space_width = 5
    width = sum(
        space_width if piece is None else piece.width + advance_gap
        for piece in pieces
    ) - advance_gap
    result = Image.new("RGBA", (width, 10), (0, 0, 0, 0))
    x = 0
    for piece in pieces:
        if piece is None:
            x += space_width
            continue
        result.alpha_composite(piece, (x, 0))
        x += piece.width + advance_gap
    bbox = result.getchannel("A").getbbox()
    return result.crop(bbox) if bbox else result


def make_press_start() -> Image.Image:
    # The first 80 source pixels are PRESS START; the rest is "or X BUTTON".
    source = Image.open(ASSEMBLED / "press_start.png").convert("RGBA")
    return source.crop((0, 0, 80, source.height))


def make_clean_background(source: Image.Image) -> Image.Image:
    """Remove the separately authored flare/star pixels from layer 2."""
    result = source.convert("RGBA").copy()
    pixels = result.load()
    for y in range(SCREEN_H):
        for x in range(SCREEN_W):
            red, green, blue, alpha = pixels[x, y]
            if not alpha:
                continue
            purple_flare = (
                x < 210 and y < 198 and blue > green + 10 and red >= green
            )
            purple_star = x >= 210 and y < 195
            if purple_flare or purple_star:
                pixels[x, y] = (0, 0, 0, 0)
    return result


def build() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    background, logo, copyright, trademark, selected_menu, logo_position = build_original_parts()
    clean_background = make_clean_background(background)
    subtitle = make_subtitle(selected_menu)
    press_start = make_press_start()
    clean_background.save(OUT / "n64_title_background_clean.png")
    subtitle.save(OUT / "nintendo_64_port.png")
    press_start.save(OUT / "press_start.png")

    def screen(prompt: bool) -> Image.Image:
        result = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 255))
        result.alpha_composite(clean_background)
        result.alpha_composite(logo, logo_position)
        result.alpha_composite(
            subtitle, ((SCREEN_W - subtitle.width) // 2, 123)
        )
        if prompt:
            result.alpha_composite(
                press_start, ((SCREEN_W - press_start.width) // 2, 177)
            )
        result.alpha_composite(copyright)
        result.alpha_composite(trademark)
        return result.convert("RGB")

    visible = screen(True)
    hidden = screen(False)
    visible.save(OUT / "n64_title_screen_prompt_visible.png")
    hidden.save(OUT / "n64_title_screen_prompt_hidden.png")

    manifest = {
        "dimensions": [SCREEN_W, SCREEN_H],
        "preview_mode": "RGB",
        "transparent_assets": {
            "subtitle": "nintendo_64_port.png",
            "prompt": "press_start.png",
        },
        "previews": {
            "visible_prompt": "n64_title_screen_prompt_visible.png",
            "hidden_prompt": "n64_title_screen_prompt_hidden.png",
            "blink_cycle_frames": 32,
            "visible_phase_frames": 16,
            "hidden_phase_frames": 16,
        },
        "baseline": {
            "background": "n64_title_background_clean.png",
            "background_source": "../restored/restored_background_earth_space.png",
            "background_correction": "verified layer-2 Earth/space plate with purple transition flare/star pixels removed",
            "logo": "original PS1 title object pair 0/1; source position preserved",
            "copyright": "original title object 7",
            "trademark": "original title object 9",
            "source_prompt": "../assembled/press_start.png; frame 5 cropped before 'or X BUTTON'",
        },
        "layout": {
            "logo_top_left": [33, 26],
            "logo_dimensions": [231, 87],
            "subtitle_center_y": 123,
            "prompt_center_y": 177,
        },
        "font_investigation": {
            "records": [
                "../raw/FONT8X8_entry00_type00000.bin",
                "../raw/FONT8X8_entry01_type00001.bin",
            ],
            "inspection_views": [
                "../FONT8X8_contact_sheet_entry0_4bpp_candidate.png",
                "../FONT8X8_contact_sheet_entry1_1bpp_candidate.png",
            ],
            "result": "The records contain candidate glyph data, but their code-page mapping and relationship to the italic title-menu lettering are unresolved. They were not used as a generic substitute font.",
            "style_reference_sprites": [
                "../assembled/game_start.png",
                "../assembled/continue.png",
                "../assembled/option.png",
            ],
            "reconstructed_glyphs": ["N", "I", "T", "E", "N", "D", "O", "6", "4", "P", "O", "R", "T"],
        },
        "limitations": [
            "All replacement glyphs are clean hand-reconstructed silhouettes based on verified original italic menu sprites and the selected menu palette.",
            "D, 6, and 4 do not occur in the verified title-menu sprites; their silhouettes are reconstructed with the original menu palette family and italic shear, while the other letters follow the corresponding verified menu shapes.",
            "The original FONT8X8 records were not used because their code-page mapping is unresolved and their candidate glyph views do not establish the title-menu italic style.",
            "The complete previews are native 320x240 RGB previews; the separate subtitle and PRESS START assets preserve RGBA transparency.",
        ],
    }
    (OUT / "n64_title_screen_manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    report = """# Nintendo 64 development title screen

These assets are a non-production 320x240 development title-screen concept
based on the verified restored PS1 title screen. The original restored files
and all existing title assets remain unchanged.

## Preserved source material

- Restored Earth/space background from `../restored/restored_background_earth_space.png`,
  with the separately authored purple transition flare/star pixels removed into
  `n64_title_background_clean.png`.
- Original Mega Man X4 logo, with its original 231x87 dimensions and source
  position.
- Original Capcom copyright and trademark objects.
- Original colors and source-derived transparency for preserved elements.
- Original `PRESS START` pixels, cropped before the `or X BUTTON` suffix.

## New assets

- `nintendo_64_port.png`: transparent replacement subtitle centered below the
  original logo.
- `press_start.png`: transparent original PRESS START lettering only.
- `n64_title_screen_prompt_visible.png` and
  `n64_title_screen_prompt_hidden.png`: complete 320x240 visible/hidden
  prompt phases.

## Font investigation and limitation

Both extracted `FONT8X8` records were inspected in their 4bpp and 1bpp
candidate views. They contain glyph-like data, but the code-page mapping and
the relationship to the title's italic menu font are not source-proven. They
were therefore not used as a generic substitute font.

The replacement glyph silhouettes in `NINTENDO 64 PORT` follow the verified
original italic menu sprites (`CONTINUE`, `OPTION`, and `GAME START`) and use
the highlighted title-text palette from source bank 6. The verified menu sprites do not contain
`D`, `6`, or `4`; those three silhouettes are reconstructed with the same
outline/shading approach and small italic shear. The clean silhouettes avoid
copying neighboring pixels from the tightly packed source sprites. This is the
remaining lettering limitation and should be revisited if a source-proven
title-menu glyph mapping is recovered.

No character artwork, generic system font, extra visual effect, or development
build label was added. Production code, the Makefile, ROM filesystem, ARC
archives, and ROM images were not modified. No ROM was compiled and no
emulator was launched.
"""
    (OUT / "n64_title_screen_audit.md").write_text(report, encoding="utf-8")


if __name__ == "__main__":
    build()
    print(f"Wrote Nintendo 64 title assets to {OUT}")
