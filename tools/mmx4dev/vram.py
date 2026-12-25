"""Physical PS1 VRAM addressing and multi-capture comparison."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import hashlib
import struct

from .color import Ps1Color, decode_ps1_bgr555


VRAM_WIDTH_WORDS = 1024
VRAM_HEIGHT_ROWS = 512
VRAM_BYTES = VRAM_WIDTH_WORDS * VRAM_HEIGHT_ROWS * 2


@dataclass(frozen=True)
class VramRect:
    x: int
    y: int
    width: int
    height: int

    def validate(self) -> None:
        if self.width <= 0 or self.height <= 0:
            raise ValueError("VRAM rectangle dimensions must be positive")
        if (self.x < 0 or self.y < 0 or
                self.x + self.width > VRAM_WIDTH_WORDS or
                self.y + self.height > VRAM_HEIGHT_ROWS):
            raise ValueError(f"VRAM rectangle exceeds {VRAM_WIDTH_WORDS}x{VRAM_HEIGHT_ROWS}: {self}")


@dataclass(frozen=True)
class VramWordChange:
    x: int
    y: int
    before: int
    after: int

    @property
    def before_color(self) -> Ps1Color:
        return decode_ps1_bgr555(self.before)

    @property
    def after_color(self) -> Ps1Color:
        return decode_ps1_bgr555(self.after)


class VramDump:
    """Immutable view of a raw 1 MiB PS1 VRAM dump."""

    def __init__(self, data: bytes, *, source: str = "") -> None:
        if len(data) != VRAM_BYTES:
            raise ValueError(f"PS1 VRAM dump must be {VRAM_BYTES} bytes, got {len(data)}")
        self._data = bytes(data)
        self.source = source

    @classmethod
    def load(cls, path: str | Path) -> "VramDump":
        path = Path(path)
        return cls(path.read_bytes(), source=str(path))

    @property
    def sha256(self) -> str:
        return hashlib.sha256(self._data).hexdigest()

    def word(self, x: int, y: int) -> int:
        VramRect(x, y, 1, 1).validate()
        return struct.unpack_from("<H", self._data,
                                  2 * (y * VRAM_WIDTH_WORDS + x))[0]

    def words(self, rect: VramRect) -> list[int]:
        rect.validate()
        return [self.word(rect.x + x, rect.y + y)
                for y in range(rect.height) for x in range(rect.width)]

    def rect_bytes(self, rect: VramRect) -> bytes:
        rect.validate()
        result = bytearray()
        for y in range(rect.y, rect.y + rect.height):
            start = 2 * (y * VRAM_WIDTH_WORDS + rect.x)
            result.extend(self._data[start:start + rect.width * 2])
        return bytes(result)

    def clut(self, x: int, y: int, colors: int = 16) -> list[Ps1Color]:
        return [decode_ps1_bgr555(self.word(x + i, y)) for i in range(colors)]

    def indexed_4bpp(self, rect: VramRect) -> list[int]:
        """Decode a physical VRAM word rectangle into low-nibble-first pixels."""
        rect.validate()
        pixels: list[int] = []
        for word in self.words(rect):
            pixels.extend((word >> shift) & 0xF for shift in (0, 4, 8, 12))
        return pixels

    def compare(self, other: "VramDump", rect: VramRect,
                *, max_changes: int | None = None) -> list[VramWordChange]:
        rect.validate()
        changes: list[VramWordChange] = []
        for y in range(rect.y, rect.y + rect.height):
            for x in range(rect.x, rect.x + rect.width):
                before, after = self.word(x, y), other.word(x, y)
                if before != after:
                    changes.append(VramWordChange(x, y, before, after))
                    if max_changes is not None and len(changes) >= max_changes:
                        return changes
        return changes


def compare_palette_words(actual: list[Ps1Color], expected: list[Ps1Color]) -> dict:
    """Return a lossless summary of palette word/STP differences."""
    count = min(len(actual), len(expected))
    changes = []
    for index in range(count):
        if actual[index].word != expected[index].word:
            changes.append({
                "index": index,
                "actual_word": f"0x{actual[index].word:04X}",
                "expected_word": f"0x{expected[index].word:04X}",
                "actual_stp": actual[index].stp,
                "expected_stp": expected[index].stp,
            })
    return {"actual_count": len(actual), "expected_count": len(expected),
            "changed_count": len(changes), "changes": changes}

