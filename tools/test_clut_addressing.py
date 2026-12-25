#!/usr/bin/env python3
"""Regression tests for encoded PS1 CLUT and archive addressing."""

from ps1_clut import archive_palette_word_offset, decode_clut_address


def main() -> None:
    address = decode_clut_address(0x7806)
    assert address.x_units == 6
    assert (address.x_words, address.y) == (96, 480)
    assert archive_palette_word_offset(0x7806) == 96
    assert archive_palette_word_offset(0x7805) == 80
    assert archive_palette_word_offset(0x7907) == 1136
    print("PS1 CLUT addressing regression: PASS (0x7806 -> (96,480), word 96)")


if __name__ == "__main__":
    main()
