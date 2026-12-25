"""Explicit PlayStation and Nintendo 64 packed-color conversions."""

from __future__ import annotations

from dataclasses import dataclass


def _expand_5(value: int) -> int:
    """Expand a 5-bit channel using the usual bit replication rule."""
    value &= 0x1F
    return (value << 3) | (value >> 2)


@dataclass(frozen=True)
class Ps1Color:
    """A PS1 BGR555+STP word with both packed and expanded representations."""

    word: int
    red5: int
    green5: int
    blue5: int
    stp: bool

    @property
    def rgb888(self) -> tuple[int, int, int]:
        return (_expand_5(self.red5), _expand_5(self.green5),
                _expand_5(self.blue5))

    @property
    def rgba8888(self) -> tuple[int, int, int, int]:
        return (*self.rgb888, 255 if self.stp else 0)


def decode_ps1_bgr555(word: int) -> Ps1Color:
    """Decode a little-endian PS1 BGR555+STP value without discarding STP."""
    word &= 0xFFFF
    return Ps1Color(
        word=word,
        red5=word & 0x1F,
        green5=(word >> 5) & 0x1F,
        blue5=(word >> 10) & 0x1F,
        stp=bool(word & 0x8000),
    )


def ps1_bgr555_to_rgb(word: int) -> tuple[int, int, int]:
    """Return PS1 BGR555 as RGB888 while deliberately ignoring STP for color."""
    return decode_ps1_bgr555(word).rgb888


def decode_n64_rgba5551(word: int) -> tuple[int, int, int, int]:
    """Decode the N64 RGBA5551 bit layout into RGBA8888."""
    word &= 0xFFFF
    return (
        _expand_5((word >> 11) & 0x1F),
        _expand_5((word >> 6) & 0x1F),
        _expand_5((word >> 1) & 0x1F),
        255 if word & 1 else 0,
    )


def decode_ps1_palette(data: bytes) -> list[Ps1Color]:
    """Decode an even-sized little-endian PS1 palette payload."""
    if len(data) % 2:
        raise ValueError("PS1 palette payload must contain whole 16-bit words")
    return [decode_ps1_bgr555(data[offset] | (data[offset + 1] << 8))
            for offset in range(0, len(data), 2)]

