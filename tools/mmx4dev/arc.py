"""Generic, evidence-preserving parser for Mega Man X4 PS1 ARC files."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import struct


ARC_SECTOR = 0x800


class ArcFormatError(ValueError):
    """Raised when an ARC cannot be safely parsed."""


@dataclass(frozen=True)
class ArcEntry:
    index: int
    type_id: int
    size: int
    offset: int
    padded_end: int
    data: bytes

    @property
    def handler(self) -> int:
        return self.type_id >> 16

    @property
    def operation(self) -> int:
        return (self.type_id >> 8) & 0xFF

    @property
    def argument(self) -> int:
        return self.type_id & 0xFF


def parse_arc_bytes(blob: bytes, *, sector_size: int = ARC_SECTOR) -> list[ArcEntry]:
    """Parse a standard ARC byte string without modifying or guessing records."""
    if sector_size <= 0 or sector_size & (sector_size - 1):
        raise ValueError("sector_size must be a positive power of two")
    if len(blob) < sector_size:
        raise ArcFormatError("ARC is smaller than its header sector")
    count, declared_size = struct.unpack_from("<II", blob, 0)
    if declared_size != len(blob):
        raise ArcFormatError(
            f"header size {declared_size} does not match file size {len(blob)}")
    if not 1 <= count <= 4096 or 8 + count * 8 > sector_size:
        raise ArcFormatError(f"invalid ARC entry count: {count}")
    entries: list[ArcEntry] = []
    offset = sector_size
    for index in range(count):
        type_id, size = struct.unpack_from("<II", blob, 8 + index * 8)
        end = offset + size
        if end > len(blob):
            raise ArcFormatError(
                f"entry {index} exceeds file: offset=0x{offset:X} size={size}")
        padded_end = (end + sector_size - 1) // sector_size * sector_size
        if padded_end > len(blob):
            raise ArcFormatError(f"entry {index} padding exceeds file")
        entries.append(ArcEntry(index, type_id, size, offset, padded_end,
                                blob[offset:end]))
        offset = padded_end
    if offset != len(blob):
        raise ArcFormatError(
            f"ARC has trailing bytes after entry table: 0x{offset:X}..0x{len(blob):X}")
    return entries


def parse_arc(path: str | Path, *, sector_size: int = ARC_SECTOR) -> list[ArcEntry]:
    """Read and parse one ARC file."""
    return parse_arc_bytes(Path(path).read_bytes(), sector_size=sector_size)


def find_entries(entries: list[ArcEntry], *, type_id: int | None = None,
                 handler: int | None = None, operation: int | None = None,
                 argument: int | None = None) -> list[ArcEntry]:
    """Select records by raw type or decoded handler/operation/argument."""
    result = []
    for entry in entries:
        if type_id is not None and entry.type_id != type_id:
            continue
        if handler is not None and entry.handler != handler:
            continue
        if operation is not None and entry.operation != operation:
            continue
        if argument is not None and entry.argument != argument:
            continue
        result.append(entry)
    return result

