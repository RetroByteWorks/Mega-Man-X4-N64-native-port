#!/usr/bin/env python3
"""Build native libdragon resources for the source-derived title animation.

The inputs are the verified PS1 ARC exports used by assemble_title_screen.py.
This tool writes only the title animation source previews and the separate
runtime title/animation resource directory.
"""

from __future__ import annotations

import argparse
import json
import struct
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
RAW = ROOT / "output/title_screen/raw"
ASSEMBLED = ROOT / "output/title_screen/assembled"
N64_SOURCE = ROOT / "output/title_screen/n64"
RESTORED = ROOT / "output/title_screen/restored"
DEFAULT_SOURCE = N64_SOURCE / "animation"
DEFAULT_RUNTIME = ROOT / "filesystem/title/animation"

SCREEN_W = 320
SCREEN_H = 240

# The source title object anchors and the US title-object table are documented
# in docs/title_screen_animation_audit.md and misc_19_title.c.
LOGO_ANCHOR = (144, 72)
SPARKLE_ANCHOR = (208, 72)
STAR_ANCHOR = (216, 72)
X4_FOUR_ANCHOR = (248, 72)
X4_FACE_ANCHOR = (160, 72)
X4_OUTLINE_LEFT_ANCHOR = (128, 72)
X4_OUTLINE_RIGHT_ANCHOR = (176, 72)
X4_PALETTE_WORD = 0x106 // 2
X4_PALETTE_VALUES = [
    0x8000,
    0x8442, 0x8C84, 0x94C6, 0x9908, 0xA16B, 0xA9AD, 0xADEF,
    0xB631, 0xBE73, 0xC6D6, 0xCB18, 0xD35A, 0xDB9C, 0xE3FF,
]


def load_source_data():
    # Import the verified decoder instead of duplicating ARC frame addressing.
    import sys

    sys.path.insert(0, str(ROOT / "tools"))
    from assemble_title_screen import (  # pylint: disable=import-outside-toplevel
        make_sprite,
        parse_frames,
        place_sprite,
        read_u16_palette,
        upload_atlas,
    )

    atlas, atlas_width, _ = upload_atlas(
        (RAW / "title_texture_upload.bin").read_bytes(), 3, 16
    )
    frames = parse_frames((RAW / "title_frames.bin").read_bytes())
    source_palette = read_u16_palette(
        (RAW / "title_palette_banks_bgr555.bin").read_bytes()
    )
    settled_palette = read_u16_palette(
        (RAW / "COL0E_U0_entry00_type00005.bin").read_bytes()
    )
    return (make_sprite, place_sprite, read_u16_palette, frames, atlas,
            atlas_width, source_palette, settled_palette)


def crop_alpha(image: Image.Image) -> tuple[Image.Image, tuple[int, int]]:
    bbox = image.getchannel("A").getbbox()
    if bbox is None:
        return Image.new("RGBA", (1, 1), (0, 0, 0, 0)), (0, 0)
    return image.crop(bbox), (bbox[0], bbox[1])


def extract_colored_x_face(image: Image.Image) -> Image.Image:
    """Keep the X components from source frame 1 and exclude its number 4.

    The source frame has separate connected components for the two X arms and
    the independently scheduled number 4.  Retaining the leftmost components
    preserves the source pixels and avoids duplicating the number-4 sprite.
    """
    rgba = image.convert("RGBA")
    alpha = rgba.getchannel("A")
    width, height = rgba.size
    pixels = alpha.load()
    visited: set[tuple[int, int]] = set()
    components: list[list[tuple[int, int]]] = []
    for y in range(height):
        for x in range(width):
            if pixels[x, y] == 0 or (x, y) in visited:
                continue
            pending = [(x, y)]
            visited.add((x, y))
            component = []
            while pending:
                cx, cy = pending.pop()
                component.append((cx, cy))
                for nx in range(max(0, cx - 1), min(width, cx + 2)):
                    for ny in range(max(0, cy - 1), min(height, cy + 2)):
                        if ((nx, ny) not in visited and pixels[nx, ny] != 0):
                            visited.add((nx, ny))
                            pending.append((nx, ny))
            components.append(component)
    if len(components) != 3:
        raise ValueError(f"source X4 frame expected 3 components, got {len(components)}")
    number_component = max(components, key=lambda item: min(x for x, _ in item))
    number_pixels = set(number_component)
    face = rgba.copy()
    face_alpha = face.getchannel("A")
    face_alpha_pixels = face_alpha.load()
    for x, y in number_pixels:
        face_alpha_pixels[x, y] = 0
    face.putalpha(face_alpha)
    cropped, _ = crop_alpha(face)
    return cropped


def make_cropped(make_sprite, frame, palette_base, frames, atlas, atlas_width,
                 palette, anchor):
    image, bounds = make_sprite(
        frame, palette_base, frames, atlas, atlas_width, palette
    )
    cropped, crop_offset = crop_alpha(image)
    # The returned position is the top-left screen position for the cropped
    # sprite, retaining the PS1 frame anchor and signed piece bounds.
    position = (
        anchor[0] + bounds[0] + crop_offset[0],
        anchor[1] + bounds[1] + crop_offset[1],
    )
    return cropped, position


def save_png(image: Image.Image, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    image.convert("RGBA").save(path)


def convert_sprite(source: Path, destination: Path, mksprite: Path,
                   fmt: str) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="n64-title-animation-",
                                      dir=str(destination.parent)) as temp:
        subprocess.run([
            str(mksprite), "-f", fmt, "-o", temp, str(source)
        ], check=True)
        generated = Path(temp) / f"{source.stem}.sprite"
        if not generated.is_file():
            raise RuntimeError(f"mksprite did not create {generated}")
        shutil.copy2(generated, destination)


def build(source_dir: Path, runtime_dir: Path, mksprite: Path) -> None:
    (make_sprite, place_sprite, read_u16_palette, frames, atlas, atlas_width,
     source_palette, settled_palette) = load_source_data()
    source_dir.mkdir(parents=True, exist_ok=True)
    runtime_dir.mkdir(parents=True, exist_ok=True)
    generated: list[tuple[Path, Path, str]] = []
    manifest: dict[str, object] = {
        "source": "verified PS1 title ARC exports",
        "screen": [SCREEN_W, SCREEN_H],
        "timing": {
            "white_quad_delay_frames": 20,
            "white_quad_morph_frames": 44,
            "logo_frame_phase_frames": 48,
            "logo_palette_phase_frames": 30,
            "logo_palette_copied_steps": 14,
            "x4_initial_hold_frames": 16,
            "x4_palette_step_frames": 6,
            "x4_palette_values": [f"0x{value:04X}" for value in X4_PALETTE_VALUES],
            "sparkle_durations": [1, 2, 1, 1, 1, 1, 2, 3],
            "prompt_off_frames": 16,
            "prompt_on_frames": 16,
        },
        "assets": {},
        "formats": {},
    }

    def add_image(name: str, image: Image.Image, runtime_name: str) -> None:
        png = source_dir / f"{name}.png"
        sprite = runtime_dir / runtime_name
        save_png(image, png)
        colors = image.convert("RGBA").getcolors(maxcolors=17)
        fmt = "CI4" if colors is not None and len(colors) <= 16 else "RGBA32"
        generated.append((png, sprite, fmt))
        manifest["formats"][runtime_name] = fmt

    # Use the approved layer-2 Earth/space restoration directly.  The older
    # flattened panorama includes the deliberately excluded Mega Man X layer.
    background = Image.open(
        N64_SOURCE / "n64_title_background_clean.png"
    ).convert("RGBA")
    add_image("n64_title_background", background, "n64_title_background.sprite")

    # Stable overlay: original logo/copyright/TM plus the N64-specific subtitle.
    stable = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    logo_screen = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    for object_id, frame, anchor, palette_base in (
        (0, 0, (144, 72), 0),
        (1, 1, (160, 72), 4),
    ):
        image, bounds = make_sprite(
            frame, palette_base, frames, atlas, atlas_width, settled_palette
        )
        place_sprite(logo_screen, image, bounds, anchor[0], anchor[1])
    stable.alpha_composite(logo_screen)

    # Source frame 1 contains the colored X face and the number 4 as separate
    # connected components. Package only the X components so the runtime can
    # keep the number 4 and outline palette animation as independent commands.
    x_face_source, x_face_bounds = make_sprite(
        1, 4, frames, atlas, atlas_width, settled_palette
    )
    x_face = extract_colored_x_face(x_face_source)
    source_bbox = x_face_source.getchannel("A").getbbox()
    if source_bbox is None:
        raise ValueError("source X4 frame has no visible colored face")
    x_face_position = (
        X4_FACE_ANCHOR[0] + x_face_bounds[0] + source_bbox[0],
        X4_FACE_ANCHOR[1] + x_face_bounds[1] + source_bbox[1],
    )
    add_image("n64_title_x4_face", x_face, "n64_title_x4_face.sprite")
    x_flash_source, _ = make_sprite(
        1, 4, frames, atlas, atlas_width, source_palette
    )
    x_flash_face = extract_colored_x_face(x_flash_source)
    add_image("n64_title_x4_flash_face", x_flash_face,
              "n64_title_x4_flash_face.sprite")

    subtitle = Image.open(N64_SOURCE / "nintendo_64_port.png").convert("RGBA")
    stable.alpha_composite(subtitle, ((SCREEN_W - subtitle.width) // 2, 123))
    for frame, anchor, palette_base in (
        (7, (160, 216), 10),
        (9, (288, 120), 10),
    ):
        image, bounds = make_sprite(
            frame, palette_base, frames, atlas, atlas_width, settled_palette
        )
        place_sprite(stable, image, bounds, anchor[0], anchor[1])
    add_image("n64_title_settled_overlay", stable,
              "n64_title_settled_overlay.sprite")

    megaman = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    image, bounds = make_sprite(0, 0, frames, atlas, atlas_width, settled_palette)
    place_sprite(megaman, image, bounds, LOGO_ANCHOR[0], LOGO_ANCHOR[1])
    add_image("n64_title_megaman", megaman, "n64_title_megaman.sprite")

    # The approved settled title uses source object 5/frame 5, cropped before
    # the controller suffix, at the static title position (120,177).
    prompt = Image.open(N64_SOURCE / "press_start.png").convert("RGBA")
    prompt_position = ((SCREEN_W - prompt.width) // 2, 177)
    add_image("n64_title_press_start_us", prompt,
              "n64_title_press_start_us.sprite")

    layout: dict[str, object] = {
        "logo_phase_positions": [],
        "palette_phase_positions": [],
        "sparkle_positions": [],
        "star_position": None,
        "prompt_position": list(prompt_position),
        "x4_four_position": None,
        "x4_face_position": list(x_face_position),
        "x4_flash_face_position": list(x_face_position),
        "x4_outline_left_positions": [],
        "x4_outline_right_positions": [],
    }

    # Frames 0x0A..0x11 are rendered with the initial white source palette.
    for index, frame in enumerate(range(0x0A, 0x12)):
        image, position = make_cropped(
            make_sprite, frame, 0, frames, atlas, atlas_width, source_palette,
            LOGO_ANCHOR
        )
        name = f"n64_title_logo_phase_{index:02d}"
        add_image(name, image, f"{name}.sprite")
        layout["logo_phase_positions"].append(list(position))

    # SP_ARC_30 is copied as 32 16-bit palette words per source step. The
    # source performs 14 copies, each lasting two updates; group*2 selects the
    # corresponding 16-word bank in the decoder's palette list.
    for index in range(14):
        image, position = make_cropped(
            make_sprite, 0x11, index * 2, frames, atlas, atlas_width,
            source_palette, LOGO_ANCHOR
        )
        name = f"n64_title_palette_phase_{index:02d}"
        add_image(name, image, f"{name}.sprite")
        layout["palette_phase_positions"].append(list(position))

    for index, frame in enumerate(range(0x12, 0x1A)):
        image, position = make_cropped(
            make_sprite, frame, 0, frames, atlas, atlas_width, source_palette,
            SPARKLE_ANCHOR
        )
        name = f"n64_title_sparkle_{index:02d}"
        add_image(name, image, f"{name}.sprite")
        layout["sparkle_positions"].append(list(position))

    star, star_position = make_cropped(
        make_sprite, 0x1C, 4, frames, atlas, atlas_width, source_palette,
        STAR_ANCHOR
    )
    add_image("n64_title_star", star, "n64_title_star.sprite")
    layout["star_position"] = list(star_position)

    # The PS1 draws the settled-colour "4" independently during the X4
    # transition.  It is not the same resource as the source-palette star.
    four, four_position = make_cropped(
        make_sprite, 0x1C, 4, frames, atlas, atlas_width, settled_palette,
        X4_FOUR_ANCHOR
    )
    add_image("n64_title_x4_four", four, "n64_title_x4_four.sprite")
    layout["x4_four_position"] = list(four_position)

    # The two X-outline descriptor records share palette bank 8.  The source
    # updates only palette word 0x106/2, so build one pair of native sprites
    # for the initial 0x8000 hold and each of the fourteen exact values.
    for index, palette_word in enumerate(X4_PALETTE_VALUES):
        palette_bytes = bytearray((RAW / "COL0E_U0_entry00_type00005.bin").read_bytes())
        struct.pack_into("<H", palette_bytes, X4_PALETTE_WORD * 2, palette_word)
        x_palette = read_u16_palette(bytes(palette_bytes))
        left, left_position = make_cropped(
            make_sprite, 0x21, 8, frames, atlas, atlas_width, x_palette,
            X4_OUTLINE_LEFT_ANCHOR
        )
        right, right_position = make_cropped(
            make_sprite, 0x22, 8, frames, atlas, atlas_width, x_palette,
            X4_OUTLINE_RIGHT_ANCHOR
        )
        left_name = f"n64_title_x4_outline_left_phase_{index:02d}"
        right_name = f"n64_title_x4_outline_right_phase_{index:02d}"
        add_image(left_name, left, f"{left_name}.sprite")
        add_image(right_name, right, f"{right_name}.sprite")
        layout["x4_outline_left_positions"].append(list(left_position))
        layout["x4_outline_right_positions"].append(list(right_position))

    manifest["layout"] = layout
    manifest["assets"] = {
        "background": "n64_title_background.sprite",
        "settled_overlay": "n64_title_settled_overlay.sprite",
        "megaman_overlay": "n64_title_megaman.sprite",
        "source_us_prompt": "n64_title_press_start_us.sprite",
        "logo_phase": 8,
        "palette_phase": 14,
        "sparkle_phase": 8,
        "star": "n64_title_star.sprite",
        "x4_four": "n64_title_x4_four.sprite",
        "x4_face": "n64_title_x4_face.sprite",
        "x4_flash_face": "n64_title_x4_flash_face.sprite",
        "x4_outline_left": len(X4_PALETTE_VALUES),
        "x4_outline_right": len(X4_PALETTE_VALUES),
    }
    manifest["corrections"] = {
        "background": "n64_title_background_clean.png; transition flare/star pixels removed",
        "prompt": "output/title_screen/n64/press_start.png; frame 5 crop at [120,177]",
        "subtitle": "highlighted source-bank-6 title-text palette",
    }
    (source_dir / "title_animation_manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )

    for png, sprite, fmt in generated:
        convert_sprite(png, sprite, mksprite, fmt)
        print(f"Packaged {png} -> {sprite}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--runtime", type=Path, default=DEFAULT_RUNTIME)
    parser.add_argument("--mksprite", type=Path,
                        default=Path("/opt/libdragon/bin/mksprite"))
    args = parser.parse_args()
    if not args.mksprite.is_file():
        raise FileNotFoundError(args.mksprite)
    build(args.source.resolve(), args.runtime.resolve(), args.mksprite.resolve())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
