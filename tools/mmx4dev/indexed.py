"""Format-neutral packed indexed texture decoding."""

from __future__ import annotations


def decode_4bpp(data: bytes, width: int, height: int, *, row_stride: int | None = None,
                low_nibble_first: bool = True) -> list[int]:
    """Decode a packed 4bpp rectangle into row-major palette indices."""
    if width <= 0 or height <= 0:
        raise ValueError("texture dimensions must be positive")
    stride = row_stride if row_stride is not None else (width + 1) // 2
    if stride < (width + 1) // 2 or len(data) < stride * height:
        raise ValueError("4bpp data is shorter than the requested texture")
    pixels: list[int] = []
    for y in range(height):
        row = data[y * stride:(y + 1) * stride]
        for x in range(width):
            value = row[x // 2]
            shift = 0 if (x % 2 == 0) == low_nibble_first else 4
            pixels.append((value >> shift) & 0xF)
    return pixels


def decode_8bpp(data: bytes, width: int, height: int, *, row_stride: int | None = None) -> list[int]:
    """Decode a packed 8bpp rectangle into row-major palette indices."""
    if width <= 0 or height <= 0:
        raise ValueError("texture dimensions must be positive")
    stride = row_stride if row_stride is not None else width
    if stride < width or len(data) < stride * height:
        raise ValueError("8bpp data is shorter than the requested texture")
    return [data[y * stride + x] for y in range(height) for x in range(width)]
