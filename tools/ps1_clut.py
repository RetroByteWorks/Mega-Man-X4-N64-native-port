"""PS1 encoded CLUT address decoding shared by extraction audits.

The low six bits of a PS1 CLUT id are not pixel coordinates.  They are the
horizontal VRAM coordinate in units of sixteen 16-bit words.  The remaining
bits encode the physical VRAM row.
"""

from __future__ import annotations

from dataclasses import dataclass


PS1_VRAM_WIDTH_WORDS = 1024
PS1_PALETTE_ORIGIN_X_WORDS = 0
PS1_PALETTE_ORIGIN_Y = 480
PS1_PALETTE_ARCHIVE_ROW_WORDS = 256


@dataclass(frozen=True)
class Ps1ClutAddress:
    encoded: int
    x_units: int
    x_words: int
    y: int


def decode_clut_address(encoded: int) -> Ps1ClutAddress:
    """Decode an encoded PS1 CLUT id into physical VRAM word coordinates."""
    encoded &= 0xFFFF
    x_units = encoded & 0x3F
    return Ps1ClutAddress(
        encoded=encoded,
        x_units=x_units,
        x_words=x_units * 16,
        y=(encoded >> 6) & 0x1FF,
    )


def archive_palette_word_offset(
    encoded: int,
    *,
    origin_x_words: int = PS1_PALETTE_ORIGIN_X_WORDS,
    origin_y: int = PS1_PALETTE_ORIGIN_Y,
    row_words: int = PS1_PALETTE_ARCHIVE_ROW_WORDS,
) -> int:
    """Return the offset of a CLUT's first word in a linear palette upload."""
    address = decode_clut_address(encoded)
    if address.x_words < origin_x_words or address.y < origin_y:
        raise ValueError(f"CLUT {encoded:#06x} precedes palette upload origin")
    offset = ((address.y - origin_y) * row_words
              + address.x_words - origin_x_words)
    return offset


def descriptor_clut_id(raw_descriptor: int) -> int:
    """Decode the encoded CLUT id from a stage descriptor."""
    return 0x7900 | ((raw_descriptor & 0xF000) >> 6) | ((raw_descriptor & 0x0F00) >> 8)
