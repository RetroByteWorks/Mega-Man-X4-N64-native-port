#!/usr/bin/env python3
"""Extract a 4bpp texture from a 1024x512 PS1 VRAM dump.

Coordinates X, Y, width, and height are VRAM halfwords/rows. Each VRAM
halfword contains four 4bpp pixels, so the output PNG is width*4 pixels wide.

Example (from WSL):
  python3 vram_texture_viewer.py --x 320 --y 0 --width 64 --height 16 \
      --clut-x 48 --clut-y 481 --output x_texture.png

The output is accompanied by an *_stp.png mask: white pixels use a palette
entry whose PS1 STP bit is set. Palette index zero is transparent in the RGBA
texture image.
"""

from __future__ import annotations

import argparse
import struct
from pathlib import Path

from PIL import Image


VRAM_WIDTH = 1024  # 16-bit words
VRAM_HEIGHT = 512
VRAM_BYTES = VRAM_WIDTH * VRAM_HEIGHT * 2
DEFAULT_INPUT = Path("/mnt/c/Users/Ricardo/Desktop/dump vram.bin")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Extract a 4bpp texture from a 1024x512 PS1 VRAM dump. "
            "Coordinates are VRAM 16-bit-word coordinates."
        ),
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT,
                        help="raw 1024x512 VRAM dump (1,048,576 bytes)")
    parser.add_argument("--x", type=int, required=True,
                        help="texture start X in VRAM words, 0..1023")
    parser.add_argument("--y", type=int, required=True,
                        help="texture start Y in VRAM rows, 0..511")
    parser.add_argument("--width", type=int, required=True,
                        help="texture width in VRAM words; output is four times wider")
    parser.add_argument("--height", type=int, required=True,
                        help="texture height in VRAM rows")
    parser.add_argument("--clut-x", type=int, required=True,
                        help="16-color CLUT start X in VRAM words")
    parser.add_argument("--clut-y", type=int, required=True,
                        help="CLUT Y in VRAM rows")
    parser.add_argument("--output", type=Path,
                        help="RGBA PNG path (default: <input>_texture.png)")
    return parser.parse_args()


def validate_rect(name: str, x: int, y: int, width: int, height: int) -> None:
    if width <= 0 or height <= 0:
        raise ValueError(f"{name} width and height must be positive")
    if x < 0 or y < 0 or x + width > VRAM_WIDTH or y + height > VRAM_HEIGHT:
        raise ValueError(
            f"{name} rectangle ({x}, {y}, {width}, {height}) exceeds "
            f"VRAM bounds 0..{VRAM_WIDTH - 1} by 0..{VRAM_HEIGHT - 1}"
        )


def color_from_bgr555(word: int) -> tuple[int, int, int]:
    # PS1 16-bit color words are laid out as R[4:0], G[9:5], B[14:10], STP[15].
    r = word & 0x1F
    g = (word >> 5) & 0x1F
    b = (word >> 10) & 0x1F
    return tuple((v * 255 + 15) // 31 for v in (r, g, b))


def main() -> int:
    args = parse_args()
    try:
        validate_rect("Texture", args.x, args.y, args.width, args.height)
        validate_rect("CLUT", args.clut_x, args.clut_y, 16, 1)
        raw = args.input.read_bytes()
        if len(raw) != VRAM_BYTES:
            raise ValueError(
                f"VRAM dump must be exactly {VRAM_BYTES:,} bytes; "
                f"got {len(raw):,} bytes: {args.input}"
            )
        words = struct.unpack(f"<{VRAM_WIDTH * VRAM_HEIGHT}H", raw)

        palette_words = [words[args.clut_y * VRAM_WIDTH + args.clut_x + i]
                         for i in range(16)]
        palette = [color_from_bgr555(word) for word in palette_words]
        output = args.output or args.input.with_name(f"{args.input.stem}_texture.png")
        stp_output = output.with_name(f"{output.stem}_stp.png")
        if output.exists() or stp_output.exists():
            existing = [str(p) for p in (output, stp_output) if p.exists()]
            raise ValueError("refusing to overwrite existing output(s): " + ", ".join(existing))

        image = Image.new("RGBA", (args.width * 4, args.height))
        stp_mask = Image.new("L", (args.width * 4, args.height), 0)
        pixels = image.load()
        stp_pixels = stp_mask.load()
        for y in range(args.height):
            row = (args.y + y) * VRAM_WIDTH + args.x
            for word_x in range(args.width):
                value = words[row + word_x]
                for nibble in range(4):
                    index = (value >> (nibble * 4)) & 0xF
                    px = word_x * 4 + nibble
                    pixels[px, y] = (*palette[index], 0 if index == 0 else 255)
                    stp_pixels[px, y] = 255 if palette_words[index] & 0x8000 else 0

        image.save(output, format="PNG")
        stp_mask.save(stp_output, format="PNG")
        print(f"Texture: {output} ({args.width * 4}x{args.height})")
        print(f"STP mask: {stp_output} (white = selected palette color has STP set)")
        print(f"VRAM texture: x={args.x}, y={args.y}, width={args.width} words, height={args.height}")
        print(f"CLUT: x={args.clut_x}, y={args.clut_y}")
        return 0
    except (OSError, ValueError, struct.error) as exc:
        print(f"error: {exc}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
