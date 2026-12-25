#!/usr/bin/env python3
"""Assemble byte-accurate PS1 title assets from the existing audit exports.

This is an inspection utility.  It reads the original ARC records and the
already extracted title records, and writes only output/title_screen/assembled.
It deliberately does not touch production code, the ROM filesystem, or ARC
archives.
"""
from __future__ import annotations

import json
import struct
from pathlib import Path

from PIL import Image, ImageDraw

import sys

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
from x4_level_debugger import ps1_bgr555_to_rgb  # noqa: E402

OUT = ROOT / "output" / "title_screen" / "assembled"
RAW = ROOT / "output" / "title_screen" / "raw"

SCREEN_W, SCREEN_H = 320, 240
TITLE_BASE = 0x600

# Final US title object creation order from src/main/game_info.c.  The stable
# frame-0/frame-1 logo is used for the assembled logo; transitional sparkle
# objects are intentionally excluded from that asset.
TITLE_OBJECTS = {
    0: (144, 72, 0, 0, "MEGAMAN logo"),
    1: (160, 72, 1, 4, "X4 logo"),
    2: (160, 128, 2, 7, "GAME START"),
    4: (160, 160, 4, 10, "PRESS START BUTTON variant"),
    5: (152, 184, 5, 10, "PRESS START / controller variant"),
    6: (152, 184, 6, 10, "PRESS START / controller variant"),
    7: (160, 216, 7, 10, "copyright"),
    8: (272, 128, 8, 10, "small title symbol"),
    9: (288, 120, 9, 10, "TM"),
    13: (160, 144, 29, 7, "CONTINUE"),
    14: (160, 160, 30, 7, "OPTION"),
    15: (160, 128, 2, 6, "GAME START selected"),
    16: (278, 72, 31, 4, "small logo effect"),
    17: (176, 216, 31, 10, "small copyright effect"),
    18: (128, 72, 26, 0, "logo transition"),
    19: (176, 72, 32, 0, "logo transition"),
}

# Non-JP final title creation array in src/main/game_info.c.
FINAL_US_OBJECT_IDS = [0x12, 0x13, 0x00, 0x0B, 0x0C, 0x07, 0x11, 0x09,
                       0x02, 0x0D, 0x0E, 0x0F, 0x10, 0x05]

# D_80113D00, stage 0x0e substage 0: 6 blocks wide, one block high, three
# layers.  This is source data, not inferred from the pixels.
TITLE_BLOCK_MAP = [
    [0, 0, 6, 0, 0, 0],
    [0, 0, 0, 0, 1, 2],
    [5, 5, 3, 4, 0, 0],
]


def read_u16_palette(data: bytes) -> list[tuple[int, int, int, int]]:
    colors = []
    for i in range(0, len(data), 2):
        word = struct.unpack_from("<H", data, i)[0]
        rgb = ps1_bgr555_to_rgb(word & 0x7FFF)
        # Index zero is transparent for these sprite/background views.  The
        # original word, including STP, remains preserved in raw exports.
        colors.append((*rgb, 0 if (i // 2) % 16 == 0 else 255))
    return colors


def upload_atlas(data: bytes, columns: int, rows_per_column: int) -> tuple[bytearray, int, int]:
    """Map PS1 LoadImage 0x40-word x 0x10-row sectors to pixel coordinates.

    A sector is 2048 bytes = 256x16 pixels at 4bpp.  The handler advances
    through 16 sectors vertically and then 0x40 VRAM words horizontally,
    which is one 256-pixel 4bpp page.
    """
    sectors = (len(data) + 0x7FF) // 0x800
    width = columns * 256
    height = rows_per_column * 16
    atlas = bytearray(width * height // 2)
    for sector in range(sectors):
        chunk = data[sector * 0x800:(sector + 1) * 0x800]
        col, row = divmod(sector, rows_per_column)
        if col >= columns:
            break
        for line in range(min(16, len(chunk) // 128)):
            source = chunk[line * 128:(line + 1) * 128]
            dst = ((row * 16 + line) * width + col * 256) // 2
            atlas[dst:dst + len(source)] = source
    return atlas, width, height


def atlas_index(atlas: bytearray, width: int, x: int, y: int) -> int:
    value = atlas[(y * width + x) // 2]
    return value & 0x0F if (x & 1) == 0 else value >> 4


def parse_frames(data: bytes) -> dict[int, list[tuple[int, int, int, int]]]:
    frames: dict[int, list[tuple[int, int, int, int]]] = {}
    for frame in range(35):
        pieces, offset_words = struct.unpack_from("<HH", data, frame * 4)
        start = offset_words * 4
        if pieces > 512 or start + pieces * 4 > len(data):
            continue
        frames[frame] = [struct.unpack_from("<BBBB", data, start + i * 4)
                         for i in range(pieces)]
    return frames


def signed(value: int) -> int:
    return value - 256 if value >= 128 else value


def sprite_bounds(pieces: list[tuple[int, int, int, int]]) -> tuple[int, int, int, int]:
    coords = [(signed(dx), signed(dy)) for _flags, _tex, dx, dy in pieces]
    return (min(x for x, _ in coords), min(y for _, y in coords),
            max(x + 16 for x, _ in coords), max(y + 16 for _, y in coords))


def make_sprite(frame: int, palette_base: int, frames: dict[int, list[tuple[int, int, int, int]]],
                atlas: bytearray, atlas_width: int, palette: list[tuple[int, int, int, int]]) -> tuple[Image.Image, tuple[int, int, int, int]]:
    pieces = frames[frame]
    min_x, min_y, max_x, max_y = sprite_bounds(pieces)
    result = Image.new("RGBA", (max_x - min_x, max_y - min_y), (0, 0, 0, 0))
    pixels = result.load()
    for flags, tex, dx_raw, dy_raw in pieces:
        dx, dy = signed(dx_raw), signed(dy_raw)
        texture_index = (tex | ((flags & 3) << 8)) + TITLE_BASE
        page = (texture_index >> 8) - (TITLE_BASE >> 8)
        tx = page * 256 + (texture_index & 0x0F) * 16
        ty = texture_index & 0xF0
        bank = palette_base + ((flags & 0x0C) >> 2)
        flip = bool(flags & 0x40)
        if tx < 0 or ty < 0 or tx + 16 > atlas_width:
            continue
        for py in range(16):
            for px in range(16):
                sx = 15 - px if flip else px
                sy = 15 - py if flip else py
                index = atlas_index(atlas, atlas_width, tx + sx, ty + sy)
                if index == 0:
                    continue
                color_index = bank * 16 + index
                if color_index < len(palette):
                    pixels[dx - min_x + px, dy - min_y + py] = palette[color_index]
    return result, (min_x, min_y, max_x, max_y)


def place_sprite(screen: Image.Image, frame_image: Image.Image, bounds: tuple[int, int, int, int],
                 x: int, y: int) -> None:
    screen.alpha_composite(frame_image, (x + bounds[0], y + bounds[1]))


def crop_transparent(image: Image.Image) -> Image.Image:
    bbox = image.getchannel("A").getbbox()
    return image.crop(bbox) if bbox else image


def palette_bank_from_attr(attr: int) -> int:
    clut = 0x7900 | ((attr & 0xF000) >> 6) | ((attr & 0x0F00) >> 8)
    # D_800F1658 is {0, 480, 256, 8}; COL0E_U0 is its 2048-word payload.
    return ((clut >> 6) - 480) * 16 + (clut & 0x3F)


def render_background_layers(atlas: bytearray, atlas_width: int,
                             palette: list[tuple[int, int, int, int]]) -> list[Image.Image]:
    tile_pixels = [x[0] for x in struct.iter_unpack(
        "<H", (RAW / "ST0E_U0_entry04_background_tile_pixels.bin").read_bytes())]
    attrs = [x[0] for x in struct.iter_unpack(
        "<I", (RAW / "ST0E_U0_entry05_background_tile_attributes.bin").read_bytes())]
    layers = []
    for layer_map in TITLE_BLOCK_MAP:
        layer = Image.new("RGBA", (1536, 256), (0, 0, 0, 0))
        pixels = layer.load()
        for block_x, block in enumerate(layer_map):
            for tile_y in range(16):
                for tile_x in range(16):
                    tile_value = tile_pixels[block * 256 + tile_y * 16 + tile_x]
                    attr = attrs[tile_value & 0x3FFF]
                    page = attr >> 24
                    sx = page * 256 + ((attr >> 12) & 0xF0)
                    sy = (attr >> 16) & 0xF0
                    # Background flips are stored in the tile-map word; the
                    # referenced attribute word supplies page, UV, and CLUT.
                    flip_x = bool(tile_value & 0x4000)
                    flip_y = bool(tile_value & 0x8000)
                    bank = palette_bank_from_attr(attr)
                    for py in range(16):
                        for px in range(16):
                            source_x = sx + (15 - px if flip_x else px)
                            source_y = sy + (15 - py if flip_y else py)
                            index = atlas_index(atlas, atlas_width, source_x, source_y)
                            color_index = bank * 16 + index
                            if color_index < len(palette):
                                pixels[block_x * 256 + tile_x * 16 + px,
                                       tile_y * 16 + py] = palette[color_index]
        layers.append(layer)
    return layers


def composite_background(layers: list[Image.Image]) -> Image.Image:
    result = Image.new("RGBA", (1536, 256), (3, 8, 20, 255))
    # Source ordering uses background object priority pairs (4A/4B) of
    # (6,3), (10,5), (9,4) for stage 0x0e/0.  The panorama layers do not
    # overlap materially, so back-to-front layer order is unambiguous here.
    for layer in (2, 1, 0):
        result.alpha_composite(layers[layer])
    return result


DEV_GLYPHS = {
    "4": ("11110", "10010", "10010", "11111", "00010", "00010", "00010"),
    "6": ("01110", "10000", "10000", "11110", "10001", "10001", "01110"),
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "D": ("11110", "10001", "10001", "10001", "10001", "10001", "11110"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "N": ("10001", "11001", "11001", "10101", "10011", "10011", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "I": ("11111", "00100", "00100", "00100", "00100", "00100", "11111"),
}


def render_font_text(text: str, _raw: bytes, scale: int = 2) -> Image.Image:
    """Render new development wording with a deterministic 5x7 bitmap font.

    FONT8X8 is retained as an original-font research output, but its glyph
    index/code-page mapping is not source-proven.  Using this tiny explicit
    font for newly invented N64 wording avoids implying a false PS1 mapping.
    """
    glyph_w, glyph_h, advance = 5, 7, 7
    image = Image.new("RGBA", (max(1, len(text) * advance), glyph_h), (0, 0, 0, 0))
    pixels = image.load()
    for char_index, char in enumerate(text):
        glyph = DEV_GLYPHS.get(char, ("00000",) * glyph_h)
        for y, row in enumerate(glyph):
            for x, value in enumerate(row):
                if value == "1":
                    pixels[char_index * advance + x, y] = (225, 225, 255, 255)
    return image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)


def labeled_sheet(images: list[tuple[str, Image.Image]], path: Path) -> None:
    cell_w, cell_h = 300, 150
    cols = 3
    rows = (len(images) + cols - 1) // cols
    sheet = Image.new("RGBA", (cols * cell_w, rows * cell_h), (18, 22, 34, 255))
    draw = ImageDraw.Draw(sheet)
    for i, (label, source) in enumerate(images):
        image = source.copy()
        image.thumbnail((cell_w - 20, cell_h - 40), Image.Resampling.NEAREST)
        x, y = (i % cols) * cell_w, (i // cols) * cell_h
        sheet.alpha_composite(image, (x + (cell_w - image.width) // 2,
                                      y + 26 + (cell_h - 26 - image.height) // 2))
        draw.text((x + 8, y + 7), label, fill=(255, 255, 255, 255))
    sheet.save(path)


def build() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    title_upload = (RAW / "title_texture_upload.bin").read_bytes()
    title_frames_data = (RAW / "title_frames.bin").read_bytes()
    stage_palette_data = (RAW / "COL0E_U0_entry00_type00005.bin").read_bytes()
    title_atlas, title_width, _ = upload_atlas(title_upload, 3, 16)
    title_palette = read_u16_palette(stage_palette_data)
    frames = parse_frames(title_frames_data)

    def sprite(frame: int, base: int) -> Image.Image:
        image, _bounds = make_sprite(frame, base, frames, title_atlas, title_width, title_palette)
        return image

    # Stable logo: source object 0 + source object 1, at their exact anchors.
    logo_screen = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    for object_id in (0, 1):
        x, y, frame, flag, _ = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(frame, flag, frames, title_atlas, title_width, title_palette)
        place_sprite(logo_screen, image, bounds, x, y)
    logo_bbox = logo_screen.getchannel("A").getbbox()
    logo = crop_transparent(logo_screen)
    logo.save(OUT / "mega_man_x4_logo.png")

    named = {
        "press_start.png": (5, 10),
        "game_start.png": (2, 7),
        "continue.png": (29, 7),
        "option.png": (30, 7),
        "capcom_copyright.png": (7, 10),
        "trademark.png": (9, 10),
    }
    assembled: dict[str, Image.Image] = {"mega_man_x4_logo.png": logo}
    for filename, (frame, bank) in named.items():
        image = crop_transparent(sprite(frame, bank))
        image.save(OUT / filename)
        assembled[filename] = image

    # Reconstruct the three decoded stage layers and the complete source
    # panorama.  This is the exact title-stage tile/page/CLUT assembly.
    background_upload = (RAW / "ST0E_U0_entry03_background_upload.bin").read_bytes()
    background_atlas, background_width, _ = upload_atlas(background_upload, 2, 16)
    background_layers = render_background_layers(background_atlas, background_width, title_palette)
    for index, layer in enumerate(background_layers):
        layer.save(OUT / f"original_background_layer{index}.png")
    background = composite_background(background_layers)
    background.save(OUT / "original_background.png")

    # Original PS1 stable title composition. The source also creates
    # transitional sparkle objects; those are omitted from this still preview
    # so the preview represents the settled, inspectable title state.
    original = background.crop((512, 0, 832, 240)).convert("RGBA")
    logo_screen = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    logo_screen.alpha_composite(logo, ((SCREEN_W - logo.width) // 2, 0))
    # Preserve the source-space logo origin (the crop is only for the
    # standalone transparent PNG).
    original.alpha_composite(logo, (logo_bbox[0], logo_bbox[1]))
    for object_id in (2, 13, 14, 15, 5, 7, 9):
        x, y, frame, flag, _ = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(frame, flag, frames, title_atlas, title_width, title_palette)
        place_sprite(original, image, bounds, x, y)
    original.convert("RGB").save(OUT / "original_ps1_title_preview.png")

    # Proposed N64 development preview. The logo and background are original;
    # newly invented labels use the explicit deterministic bitmap above, not
    # an AI or system-font rendering. The original FONT8X8 record remains a
    # separate research asset because its code-page mapping is unresolved.
    font_data = (RAW / "FONT8X8_entry00_type00000.bin").read_bytes()
    development = background.crop((512, 0, 832, 240)).convert("RGBA")
    development.alpha_composite(logo, (logo_bbox[0], logo_bbox[1]))
    for text, y in (("NINTENDO 64 PORT", 144), ("PRESS START", 184)):
        rendered = render_font_text(text, font_data, 2)
        development.alpha_composite(rendered, ((SCREEN_W - rendered.width) // 2, y))
    development.convert("RGB").save(OUT / "n64_development_title_preview.png")

    labeled_sheet([
        ("MEGA MAN X4 logo", logo),
        ("PRESS START source frame 05", assembled["press_start.png"]),
        ("GAME START source frame 02", assembled["game_start.png"]),
        ("CONTINUE source frame 29", assembled["continue.png"]),
        ("OPTION source frame 30", assembled["option.png"]),
        ("Capcom copyright frame 07", assembled["capcom_copyright.png"]),
        ("TM source frame 09", assembled["trademark.png"]),
        ("Original background panorama", background),
    ], OUT / "assembled_graphics_contact_sheet.png")

    metadata = {
        "title_texture_upload": {
            "archive": "ARC/ST0E_U0.ARC entry 0",
            "address": "handler 1 op 0 arg 2; texture base 0x600",
            "atlas_dimensions": [title_width, 256],
            "format": "4bpp, low nibble first, three 256x256 page columns",
        },
        "sprite_clut": {
            "archive": "ARC/COL0E_U0.ARC entry 0",
            "upload_rect": "D_800F1658 = (0, 480, 256, 8)",
            "object_clut": "((flags % 16) | (((flags >> 4) + 0x1e0) << 6))",
            "piece_bank_offset": "(frame_piece_flags & 0x0c) >> 2",
        },
        "logo": {
            "components": ["title_object 0 / frame 0 / anchor (144,72)",
                            "title_object 1 / frame 1 / anchor (160,72)"],
            "flip_flags_seen": sorted({bool(flags & 0x40) for pieces in frames.values() for flags, *_ in pieces}),
        },
        "blink": {
            "objects": [4, 5, 6],
            "source_test": "(WEAPON_FRAME_COUNTER & 0x10) != 0",
            "period_frames": 32,
            "phase_frames": {"off": 16, "on": 16},
        },
        "background": {
            "archive_records": ["ST0E_U0 entry 3 upload", "entry 4 tile pixels", "entry 5 tile attributes"],
            "layout": {"stage": 14, "substage": 0, "width_blocks": 6, "height_blocks": 1,
                       "block_map": TITLE_BLOCK_MAP},
            "palette_address": "0x7900 | ((attr & 0xf000)>>6) | ((attr & 0xf00)>>8)",
            "camera_note": "Still previews use a verified 320-pixel inspection crop of the reconstructed panorama; title-stage camera/cache setup remains documented as a discrepancy.",
        },
    }
    (OUT / "assembled_asset_manifest.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")

    report = """# Assembled PS1 title-screen assets

All PNGs in this directory are decoded from original PS1 ARC payloads. No AI-generated bitmap or approximate logo is used.

## Verified assembly

- `mega_man_x4_logo.png` is source object 0/frame 0 (“MEGAMAN”) plus object 1/frame 1 (“X4”), positioned at `(144,72)` and `(160,72)` with the PS1 signed 8-bit piece offsets.
- `press_start.png` is US title object 5/frame 5. It is the original controller-specific `PRESS START ... BUTTON` graphic; frames 4 and 6 are retained as source variants in the prior audit outputs.
- `game_start.png`, `continue.png`, and `option.png` are frames 2, 29, and 30.
- `capcom_copyright.png` is frame 7, containing both copyright lines.
- `trademark.png` is frame 9.
- Title sprite texture addresses use `texture_index = (tex | ((flags & 3) << 8)) + 0x600`, `u = texture_index * 16`, `v = texture_index & 0xf0`, and `tpage = (texture_index >> 8) | 0x20`. No title frame piece has the horizontal-flip flag set; the decoder still implements the source flip path.
- Sprite palette colors come from the `COL0E_U0` palette upload at VRAM y=480. `ST0E_U0` entry 2 (`SP_ARC_30`) is the title-logo fade source and is preserved separately; it is not substituted for the settled sprite CLUT contents.
- Background pages, tile descriptors, CLUTs, and X/Y flips are assembled from `ST0E_U0` entries 3–5. `original_background.png` is the full 6-block-wide source panorama; the three per-layer PNGs expose composition order for inspection.

## Remaining discrepancies

- The title-state source creates transitional logo/sparkle objects (frames 26–34). The still preview uses the stable frame-0/frame-1 logo so it does not freeze a transient sparkle state into the exported logo.
- The PS1 background cache routine `func_800262B8` is available in assembly, but the title sequence changes background object positions and enables layers over time. The previews use the verified panorama and a fixed 320-pixel inspection crop, not a claim that one single camera phase is the only title animation frame.
- PNG transparency treats palette index 0 as transparent. Original BGR555 words and STP bits remain in the raw palette files; these still PNGs do not emulate a semi-transparent draw primitive because the settled title objects have `active & 0x10 == 0`.
- `NINTENDO 64 PORT` and the short `PRESS START` line in the development preview are new wording rendered with a deterministic 5x7 bitmap font. They are not claimed to be original PS1 text; the original `FONT8X8` record remains preserved as a separate unresolved code-page candidate, while the background and logo remain original.
"""
    (OUT / "assembled_title_screen_audit.md").write_text(report, encoding="utf-8")


if __name__ == "__main__":
    build()
    print(f"Wrote assembled title assets to {OUT}")
