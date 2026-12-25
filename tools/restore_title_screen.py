#!/usr/bin/env python3
"""Restore the North American PS1 title-screen reference frames.

This is an inspection/reconstruction utility.  It reads the title assets
already extracted under output/title_screen/raw and writes only
output/title_screen/restored.  It does not touch production code, build a ROM,
or invoke an emulator.

The important distinction from assemble_title_screen.py is that the source
panorama is not used as a flat bitmap.  The PS1 title background is made from
independent background objects.  The static reference frame uses the Earth /
space object (layer 2) at the source-window phase represented by the existing
512-pixel inspection crop; layer 0 (the large X) and layer 1 (the large Zero)
are not composited into this reference frame.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

from PIL import Image

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

from assemble_title_screen import (  # noqa: E402
    RAW,
    SCREEN_H,
    SCREEN_W,
    TITLE_OBJECTS,
    TITLE_BLOCK_MAP,
    crop_transparent,
    make_sprite,
    parse_frames,
    place_sprite,
    read_u16_palette,
    render_background_layers,
    upload_atlas,
)

RESTORED = ROOT / "output" / "title_screen" / "restored"
TITLE_CAMERA_X = 0x200


def build_logo(frames, title_atlas, title_width, title_palette):
    canvas = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    for object_id in (0, 1):
        x, y, frame, bank, _description = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(frame, bank, frames, title_atlas,
                                    title_width, title_palette)
        place_sprite(canvas, image, bounds, x, y)
    bbox = canvas.getchannel("A").getbbox()
    if bbox is None:
        raise RuntimeError("title logo decoded with no opaque pixels")
    return crop_transparent(canvas), bbox


def render_reference(background_layer, logo, logo_bbox, frames, title_atlas,
                     title_width, title_palette, prompt_visible):
    # The source layer is 1536 pixels wide.  This is the same 320-pixel
    # source-window phase used by the existing assembled inspection crop, but
    # now only the title's Earth/space layer is selected.
    screen = background_layer.crop(
        (TITLE_CAMERA_X, 0, TITLE_CAMERA_X + SCREEN_W, SCREEN_H)
    ).convert("RGBA")

    # Restore the source-space logo anchor, not the cropped PNG's local origin.
    screen.alpha_composite(logo, (logo_bbox[0], logo_bbox[1]))

    # Final US object creation order from game_info.c.  Object 2 remains under
    # object 15 as the dim label; object 15 is the selected GAME START state.
    for object_id in (2, 13, 14, 15):
        x, y, frame, bank, _description = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(frame, bank, frames, title_atlas,
                                    title_width, title_palette)
        place_sprite(screen, image, bounds, x, y)

    # Object 5 is one of the three blink-controlled prompt variants.  The
    # source hides all three while (WEAPON_FRAME_COUNTER & 0x10) is clear.
    if prompt_visible:
        x, y, frame, bank, _description = TITLE_OBJECTS[5]
        image, bounds = make_sprite(frame, bank, frames, title_atlas,
                                    title_width, title_palette)
        place_sprite(screen, image, bounds, x, y)

    # Copyright/trademark are stable title objects and are always present.
    for object_id in (7, 9):
        x, y, frame, bank, _description = TITLE_OBJECTS[object_id]
        image, bounds = make_sprite(frame, bank, frames, title_atlas,
                                    title_width, title_palette)
        place_sprite(screen, image, bounds, x, y)
    return screen.convert("RGB")


def build() -> None:
    RESTORED.mkdir(parents=True, exist_ok=True)

    title_upload = (RAW / "title_texture_upload.bin").read_bytes()
    frames = parse_frames((RAW / "title_frames.bin").read_bytes())
    palette = read_u16_palette(
        (RAW / "COL0E_U0_entry00_type00005.bin").read_bytes()
    )
    title_atlas, title_width, _ = upload_atlas(title_upload, 3, 16)
    logo, logo_bbox = build_logo(frames, title_atlas, title_width, palette)

    background_upload = (RAW / "ST0E_U0_entry03_background_upload.bin").read_bytes()
    background_atlas, background_width, _ = upload_atlas(background_upload, 2, 16)
    layers = render_background_layers(background_atlas, background_width, palette)
    layer2 = layers[2]
    layer2_window = layer2.crop(
        (TITLE_CAMERA_X, 0, TITLE_CAMERA_X + SCREEN_W, SCREEN_H)
    )
    layer2_window.save(RESTORED / "restored_background_earth_space.png")

    visible = render_reference(layer2, logo, logo_bbox, frames, title_atlas,
                               title_width, palette, prompt_visible=True)
    hidden = render_reference(layer2, logo, logo_bbox, frames, title_atlas,
                              title_width, palette, prompt_visible=False)
    visible.save(RESTORED / "original_ps1_title_prompt_visible.png")
    hidden.save(RESTORED / "original_ps1_title_prompt_hidden.png")

    manifest = {
        "dimensions": [SCREEN_W, SCREEN_H],
        "source": "Original North American PS1 ARC exports under output/title_screen/raw",
        "background": {
            "archive_records": [
                "ST0E_U0 entry 3 background upload",
                "ST0E_U0 entry 4 background tile pixels",
                "ST0E_U0 entry 5 background tile attributes",
            ],
            "stage_substage": [14, 0],
            "block_map": TITLE_BLOCK_MAP,
            "visible_layer": 2,
            "excluded_layers": {
                "0": "large Mega Man X artwork; title transition layer",
                "1": "large Zero artwork; title transition layer",
            },
            "source_window_x": TITLE_CAMERA_X,
            "source_window_note": "0x200 (512 px) is the established visual reference window; see audit for runtime-state caveat.",
        },
        "objects": {
            "logo": [0, 1],
            "menu": [2, 13, 14, 15],
            "prompt_visible": [5],
            "prompt_hidden": [],
            "copyright_trademark": [7, 9],
        },
        "prompt_blink": {
            "source_test": "(WEAPON_FRAME_COUNTER & 0x10) != 0",
            "period_frames": 32,
            "visible_phase_frames": 16,
            "hidden_phase_frames": 16,
        },
    }
    (RESTORED / "restored_title_screen_manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )

    report = """# Restored North American PS1 title screen

The two PNGs in this directory are full-resolution 320x240 reconstructions
from the extracted PS1 ARC records.  No generic font, invented lettering, or
redesigned artwork is used.

## Restored source elements

- The logo is the original US title object pair 0/1, including its separate
  MEGAMAN and X4 pieces, original palette banks, outlines, and transparency.
- GAME START, CONTINUE, and OPTION use the original title frames.  GAME START
  is selected with the original bright palette bank and remains over its dim
  source label, matching the US object list and `title_draw` behavior.
- PRESS START / X BUTTON is original object 5 and is emitted in both source
  blink phases.  The source condition is
  `(WEAPON_FRAME_COUNTER & 0x10) != 0`, giving a 32-frame cycle with 16
  visible and 16 hidden frames.
- Copyright and trademark are original objects 7 and 9.  Sprite placement,
  texture addressing, palette assignment, and index-0 transparency come from
  the existing title decoder.

## Background investigation

The prior preview cropped the already-composited six-block panorama.  That
made background layer 0's large Mega Man X artwork visible.  The PS1 title
sequence identifies it as a separately enabled background object: the source
starts with layer 1, enables layer 0 during the logo transition, disables
layer 0 when the title settles, and enables layer 2 for the Earth/space title
background.  The restored preview therefore selects layer 2 directly and
does not flatten layers 0 and 1 into the final screen.

The Earth/space preview uses the established 0x200 (512-pixel) source-window
phase of the extracted panorama.  This is the phase that places the decoded
Earth and purple starburst in the intended 320x240 reference composition.

## Remaining discrepancy / assumption

The decompilation's ordinary PS1 checkpoint record for stage 0x0e/substage 0
initializes background object 2's X position to zero, while the source title
reference clearly requires the 0x200 Earth/space window.  The title code also
changes layer enablement and cache contents across its opening animation.
The extracted assets, tile map, and layer identity are verified; the exact
runtime moment or cache-side coordinate transformation that accounts for this
0x200 window is not independently verified here.  The preview records that
assumption explicitly rather than reintroducing the unrelated X/Zero artwork.
"""
    (RESTORED / "restored_title_screen_audit.md").write_text(report, encoding="utf-8")


if __name__ == "__main__":
    build()
    print(f"Wrote restored title previews to {RESTORED}")
