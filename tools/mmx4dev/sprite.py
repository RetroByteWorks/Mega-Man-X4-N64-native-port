"""Format-neutral sprite placement and origin helpers."""

from __future__ import annotations

from dataclasses import dataclass


def signed8(value: int) -> int:
    value &= 0xFF
    return value - 256 if value >= 128 else value


@dataclass(frozen=True)
class SpritePiece:
    texture: int
    dx: int
    dy: int
    flags: int = 0

    @property
    def signed_dx(self) -> int:
        return signed8(self.dx)

    @property
    def signed_dy(self) -> int:
        return signed8(self.dy)


@dataclass(frozen=True)
class SpriteOrigin:
    x: int
    y: int


@dataclass(frozen=True)
class SpriteBitmap:
    width: int
    height: int
    pixels: tuple[int, ...]

    def __post_init__(self) -> None:
        if self.width <= 0 or self.height <= 0:
            raise ValueError("sprite dimensions must be positive")
        if len(self.pixels) != self.width * self.height:
            raise ValueError("sprite pixel count does not match dimensions")


@dataclass(frozen=True)
class SpriteLayer:
    bitmap: SpriteBitmap
    dx: int
    dy: int


def compose_indexed(layers: list[SpriteLayer], origin: SpriteOrigin,
                    width: int, height: int, *, transparent: int = 0) -> list[int]:
    """Compose indexed sprite layers in draw order, clipping to the canvas."""
    if width <= 0 or height <= 0:
        raise ValueError("canvas dimensions must be positive")
    canvas = [transparent] * (width * height)
    for layer in layers:
        bitmap = layer.bitmap
        left = origin.x + layer.dx
        top = origin.y + layer.dy
        for sy in range(bitmap.height):
            cy = top + sy
            if not 0 <= cy < height:
                continue
            for sx in range(bitmap.width):
                cx = left + sx
                if not 0 <= cx < width:
                    continue
                value = bitmap.pixels[sy * bitmap.width + sx]
                if value != transparent:
                    canvas[cy * width + cx] = value
    return canvas


def sprite_bounds(pieces: list[SpritePiece], tile_width: int = 16,
                  tile_height: int = 16) -> tuple[int, int, int, int]:
    if not pieces:
        raise ValueError("sprite must contain at least one piece")
    xs = [piece.signed_dx for piece in pieces]
    ys = [piece.signed_dy for piece in pieces]
    return (min(xs), min(ys), max(xs) + tile_width, max(ys) + tile_height)


def place_origin(bounds: tuple[int, int, int, int], origin: SpriteOrigin) -> tuple[int, int, int, int]:
    """Translate local sprite bounds to screen coordinates without clipping."""
    left, top, right, bottom = bounds
    return origin.x + left, origin.y + top, origin.x + right, origin.y + bottom

