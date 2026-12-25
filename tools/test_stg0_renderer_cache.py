#!/usr/bin/env python3
"""Validate an STG0 v2 renderer cache against an independent reconstruction."""

from __future__ import annotations

import argparse
import struct
import zlib
from pathlib import Path

from ps1_clut import decode_clut_address, descriptor_clut_id


HEADER_SIZE = 128
SOURCE_SECTION_COUNT = 6
CACHE_MAGIC = b"RCCH"
CACHE_VERSION = 2
CACHE_HEADER_SIZE = 80
CACHE_METADATA_BYTES = 20
LAYERS = 3
WIDTH = 32
HEIGHT = 8
BLOCK_SIDE = 16
PAGE_COUNT = 8
BUCKET_SIZE = 256
BUCKET_COUNT = WIDTH * HEIGHT


def be16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def be32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def le16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def le32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def palette_bank(descriptor: int) -> int:
    address = decode_clut_address(descriptor_clut_id(descriptor))
    bank = (address.y - 480) * 16 + address.x_words // 16
    return bank


def bucket_range(coordinate: int, extent: int, limit: int) -> tuple[int, int] | None:
    world_extent = limit * BUCKET_SIZE
    end = coordinate + extent - 1
    if extent <= 0 or end < 0 or coordinate >= world_extent:
        return None
    coordinate = max(coordinate, 0)
    end = min(end, world_extent - 1)
    first = coordinate // BUCKET_SIZE
    last = end // BUCKET_SIZE
    return (first, last) if first <= last < limit else None


def reconstruct(layout: bytes, blocks: bytes, descriptors: bytes,
                ordering: bytes, substage: int):
    tiles = []
    sequence = 0
    block_count = len(blocks) // (BLOCK_SIDE * BLOCK_SIDE * 2)
    descriptor_count = len(descriptors) // 4
    back_order = (4, 6, 8)
    front_order = (5, 7, 9)
    for layer in range(LAYERS):
        for block_y in range(HEIGHT):
            for block_x in range(WIDTH):
                block = layout[layer * WIDTH * HEIGHT + block_y * WIDTH + block_x]
                for tile_y in range(BLOCK_SIDE):
                    for tile_x in range(BLOCK_SIDE):
                        sequence += 1
                        if block >= block_count:
                            tile_entry = 0
                        else:
                            tile_entry = le16(
                                blocks,
                                (block * BLOCK_SIDE * BLOCK_SIDE +
                                 tile_y * BLOCK_SIDE + tile_x) * 2,
                            )
                        if tile_entry == 0:
                            continue
                        back_layer = 1 if tile_entry & 0x8000 else 0
                        descriptor_index = tile_entry & 0x3FFF
                        if descriptor_index >= descriptor_count:
                            continue
                        descriptor = le32(descriptors, descriptor_index * 4)
                        page = (descriptor >> 24) & 0xFF
                        bank = palette_bank(descriptor)
                        if page >= PAGE_COUNT or not 0 <= bank < 128:
                            continue
                        lane = ordering[(back_order if back_layer else front_order)[layer]]
                        phase = 1 if substage == 0 and lane < ordering[0] else 0
                        tiles.append((
                            block_x * 256 + tile_x * 16,
                            block_y * 256 + tile_y * 16,
                            descriptor_index,
                            lane,
                            lane,
                            layer,
                            back_layer,
                            phase,
                            1 if tile_entry & 0x4000 else 0,
                            page,
                            bank,
                            (descriptor >> 12) & 0xF0,
                            (descriptor >> 16) & 0xF0,
                            sequence,
                        ))
    tiles.sort(key=lambda tile: (-tile[3], tile[13]))

    counts = [0] * BUCKET_COUNT
    ranges = []
    for tile in tiles:
        xr = bucket_range(tile[0], 16, WIDTH)
        yr = bucket_range(tile[1], 16, HEIGHT)
        current = None if xr is None or yr is None else (xr[0], xr[1], yr[0], yr[1])
        ranges.append(current)
        if current is not None:
            x0, x1, y0, y1 = current
            for by in range(y0, y1 + 1):
                for bx in range(x0, x1 + 1):
                    counts[by * WIDTH + bx] += 1
    offsets = [0]
    for count in counts:
        offsets.append(offsets[-1] + count)
    indices = [0] * offsets[-1]
    cursors = offsets[:-1].copy()
    for index, current in enumerate(ranges):
        if current is None:
            continue
        x0, x1, y0, y1 = current
        for by in range(y0, y1 + 1):
            for bx in range(x0, x1 + 1):
                bucket = by * WIDTH + bx
                indices[cursors[bucket]] = index
                cursors[bucket] += 1
    return tiles, offsets, indices


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    data = args.path.read_bytes()
    if data[:4] != b"STG0" or be16(data, 4) != 2:
        raise SystemExit("expected STG0 version 2")
    if be16(data, 6) != HEADER_SIZE or be16(data, 0x26) != 7:
        raise SystemExit("invalid STG0 header")
    sections = [(be32(data, 0x40 + i * 8), be32(data, 0x44 + i * 8))
                for i in range(7)]
    if be32(data, 0x38) != crc32(data[HEADER_SIZE:]):
        raise SystemExit("STG0 payload CRC mismatch")
    cache_offset, cache_size = sections[6]
    cache = data[cache_offset:cache_offset + cache_size]
    if (cache[:4] != CACHE_MAGIC or be16(cache, 4) != CACHE_VERSION or
            be16(cache, 6) != CACHE_HEADER_SIZE):
        raise SystemExit("invalid renderer cache header")
    if be32(cache, 0x30) != crc32(cache[CACHE_HEADER_SIZE:]):
        raise SystemExit("renderer cache payload CRC mismatch")
    source_sizes = [size for _, size in sections[:SOURCE_SECTION_COUNT]]
    if [be32(cache, 0x38 + i * 4) for i in range(SOURCE_SECTION_COUNT)] != source_sizes:
        raise SystemExit("renderer cache source section sizes mismatch")
    source_prefix = data[HEADER_SIZE:cache_offset]
    if be32(cache, 8) != crc32(source_prefix):
        raise SystemExit("renderer cache source checksum mismatch")

    layout = data[sections[0][0]:sections[0][0] + sections[0][1]]
    ordering = data[sections[1][0]:sections[1][0] + sections[1][1]]
    blocks = data[sections[2][0]:sections[2][0] + sections[2][1]]
    descriptors = data[sections[3][0]:sections[3][0] + sections[3][1]]
    palette = data[sections[4][0]:sections[4][0] + sections[4][1]]
    tiles, offsets, indices = reconstruct(layout, blocks, descriptors, ordering,
                                           data[0x12])
    tile_count = be32(cache, 0x10)
    spatial_count = be32(cache, 0x14)
    if tile_count != len(tiles) or spatial_count != len(indices):
        raise SystemExit("renderer cache counts mismatch")

    metadata_offset = be32(cache, 0x24)
    bucket_offset = be32(cache, 0x28)
    spatial_offset = be32(cache, 0x2C)
    decoded_tiles = []
    for index in range(tile_count):
        p = metadata_offset + index * CACHE_METADATA_BYTES
        decoded_tiles.append((
            struct.unpack_from(">h", cache, p + 0)[0],
            struct.unpack_from(">h", cache, p + 2)[0],
            be16(cache, p + 4),
            *cache[p + 6:p + 16],
            be32(cache, p + 16),
        ))
    decoded_offsets = [be32(cache, bucket_offset + index * 4)
                       for index in range(BUCKET_COUNT + 1)]
    decoded_indices = [be16(cache, spatial_offset + index * 2)
                       for index in range(spatial_count)]
    if decoded_tiles != tiles:
        raise SystemExit("renderer cache metadata/order mismatch")
    if decoded_offsets != offsets:
        raise SystemExit("renderer cache bucket offsets mismatch")
    if decoded_indices != indices:
        raise SystemExit("renderer cache spatial references mismatch")
    tlut_offset = be32(cache, 0x34)
    if tlut_offset != spatial_offset + spatial_count * 2:
        raise SystemExit("renderer cache TLUT offset mismatch")
    for index in range(len(palette) // 2):
        word = le16(palette, index * 2)
        red = word & 0x1F
        green = (word >> 5) & 0x1F
        blue = (word >> 10) & 0x1F
        expected = (red << 11) | (green << 6) | (blue << 1) | (1 if index % 16 else 0)
        if be16(cache, tlut_offset + index * 2) != expected:
            raise SystemExit(f"renderer cache TLUT mismatch at {index}")
    print(f"renderer cache validation passed: tiles={tile_count} "
          f"spatial_refs={spatial_count} section_bytes={cache_size}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
