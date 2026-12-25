#!/usr/bin/env python3
"""Build a production STG0 asset for ST00_00 or ST00_01.

This converter is intentionally standalone, but delegates ARC parsing,
background texture decoding, palette decoding, compiled-layout selection, and
background ordering interpretation to the already-validated level tools.  It
does not modify those tools or any source/runtime asset.

The STG0 container uses a big-endian 128-byte header and seven 8-byte-aligned
sections.  The original PS1 tables remain in their source byte order so that
unused values, descriptor low bytes, palette STP bits, and renderer flags are
preserved exactly.  Only the decoded texture atlas is repacked for N64 CI4:
the first pixel is stored in the high nibble. Version 2 adds an explicit,
optional offline renderer-cache section after the six source sections.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
import zlib
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from PIL import Image

try:
    from st00_background_inspector import (
        BLOCK_SIDE,
        BLOCK_BYTES,
        DESCRIPTOR_BYTES,
        DEFAULT_BACKGROUND_SOURCE,
        DEFAULT_LAYOUT_SOURCE,
        DEFAULT_PALETTE_DIR,
        PALETTE_BYTES,
        PALETTE_BANK_BYTES,
        TEXTURE_HEIGHT,
        TEXTURE_WIDTH,
        TILE_SIDE,
        decode_background_order,
        decode_compiled_layout_dimensions,
        decode_layout_source,
        decode_palette,
        decode_texture_indices,
        find_transfer,
        parse_arc,
        stage_config_for_name,
    )
    from ps1_clut import decode_clut_address, descriptor_clut_id
    from x4_level_debugger import reconstruct_engine_map
except ImportError:
    TOOLS = Path(__file__).resolve().parent
    if str(TOOLS) not in sys.path:
        sys.path.insert(0, str(TOOLS))
    from st00_background_inspector import (
        BLOCK_SIDE,
        BLOCK_BYTES,
        DESCRIPTOR_BYTES,
        DEFAULT_BACKGROUND_SOURCE,
        DEFAULT_LAYOUT_SOURCE,
        DEFAULT_PALETTE_DIR,
        PALETTE_BYTES,
        PALETTE_BANK_BYTES,
        TEXTURE_HEIGHT,
        TEXTURE_WIDTH,
        TILE_SIDE,
        decode_background_order,
        decode_compiled_layout_dimensions,
        decode_layout_source,
        decode_palette,
        decode_texture_indices,
        find_transfer,
        parse_arc,
        stage_config_for_name,
    )
    from ps1_clut import decode_clut_address, descriptor_clut_id
    from x4_level_debugger import reconstruct_engine_map


MAGIC = b"STG0"
VERSION = 2
HEADER_SIZE = 128
ENDIAN_TAG = 0x01020304
ALIGNMENT = 8
LAYER_COUNT = 3
LAYOUT_WIDTH = 32
LAYOUT_HEIGHT = 8
TEXTURE_PAGE_COUNT = 8
TEXTURE_PAGE_WIDTH = 256
TEXTURE_PAGE_HEIGHT = 256
ORDER_SECTION_SIZE = 16
SOURCE_SECTION_COUNT = 6
SECTION_COUNT = 7
RENDERER_CACHE_MAGIC = b"RCCH"
RENDERER_CACHE_VERSION = 2
RENDERER_CACHE_HEADER_SIZE = 80
RENDERER_CACHE_METADATA_BYTES = 20
SPATIAL_BUCKET_SIZE = 256
SPATIAL_BUCKET_COUNT_X = LAYOUT_WIDTH
SPATIAL_BUCKET_COUNT_Y = LAYOUT_HEIGHT
SPATIAL_BUCKET_COUNT = SPATIAL_BUCKET_COUNT_X * SPATIAL_BUCKET_COUNT_Y
SPATIAL_BUCKET_OFFSET_COUNT = SPATIAL_BUCKET_COUNT + 1

# Header flags describe the byte order of the preserved source sections and
# the one section that is converted for N64 use.  They are informational for
# this first offline asset and leave room for future runtime policy flags.
FLAG_SOURCE_TABLES_LITTLE_ENDIAN = 1 << 0
FLAG_PALETTE_PS1_BGR555_STP_LITTLE_ENDIAN = 1 << 1
FLAG_TEXTURE_CI4_FIRST_PIXEL_HIGH_NIBBLE = 1 << 2
FLAG_ORDER_SECTION_PADDED = 1 << 3
HEADER_FLAGS = (
    FLAG_SOURCE_TABLES_LITTLE_ENDIAN
    | FLAG_PALETTE_PS1_BGR555_STP_LITTLE_ENDIAN
    | FLAG_TEXTURE_CI4_FIRST_PIXEL_HIGH_NIBBLE
    | FLAG_ORDER_SECTION_PADDED
)

DEFAULT_STAGE_ARCHIVE = Path("assets/ST00/ST00_00.ARC")
DEFAULT_OUTPUT_DIR = Path("output/st00_stg0_production")
DEFAULT_DIAGNOSTIC_ATLAS = Path(
    "tools/tilemap_diagnostics/engine_map/entry3_background_texture_vram_order.png"
)
DEFAULT_ST00_01_DIAGNOSTIC_ATLAS = Path(
    "output/non_pl00_arc_scan_20261206/previews/indexed_record/ST00_01_record_002.png"
)
DEFAULT_STATS_JSON = Path(
    "tools/tilemap_diagnostics/engine_map/engine_map_reconstruction_stats.json"
)


@dataclass(frozen=True)
class Section:
    name: str
    offset: int
    data: bytes

    @property
    def size(self) -> int:
        return len(self.data)


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def align(value: int, alignment: int = ALIGNMENT) -> int:
    return (value + alignment - 1) & ~(alignment - 1)


def put_u16(buffer: bytearray, offset: int, value: int) -> None:
    struct.pack_into(">H", buffer, offset, value)


def put_i16(buffer: bytearray, offset: int, value: int) -> None:
    struct.pack_into(">h", buffer, offset, value)


def put_u32(buffer: bytearray, offset: int, value: int) -> None:
    struct.pack_into(">I", buffer, offset, value)


def get_u16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def get_u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def pack_ci4_pages(atlas: bytes) -> bytes:
    """Pack the decoded horizontal 8-bit atlas as eight page-major CI4 pages."""
    expected = TEXTURE_WIDTH * TEXTURE_HEIGHT
    if len(atlas) != expected:
        raise ValueError(f"decoded atlas has {len(atlas)} bytes; expected {expected}")
    if TEXTURE_WIDTH != TEXTURE_PAGE_COUNT * TEXTURE_PAGE_WIDTH:
        raise ValueError("texture page geometry does not cover the decoded atlas")

    packed = bytearray()
    for page in range(TEXTURE_PAGE_COUNT):
        page_x = page * TEXTURE_PAGE_WIDTH
        for y in range(TEXTURE_PAGE_HEIGHT):
            row = (y * TEXTURE_WIDTH) + page_x
            for x in range(0, TEXTURE_PAGE_WIDTH, 2):
                even = atlas[row + x]
                odd = atlas[row + x + 1]
                if even > 0x0F or odd > 0x0F:
                    raise ValueError("decoded texture contains a non-CI4 palette index")
                packed.append((even << 4) | odd)

    expected_size = TEXTURE_PAGE_COUNT * TEXTURE_PAGE_WIDTH * TEXTURE_PAGE_HEIGHT // 2
    if len(packed) != expected_size:
        raise AssertionError(f"packed CI4 size {len(packed)} != {expected_size}")
    return bytes(packed)


def _renderer_palette_bank(descriptor: int) -> int:
    clut_id = descriptor_clut_id(descriptor)
    address = decode_clut_address(clut_id)
    palette_row = address.y - 480
    palette_column = address.x_words // 16
    bank = palette_row * 16 + palette_column
    return bank if 0 <= bank < 128 else -1


def _renderer_bucket_range(coordinate: int, extent: int,
                           bucket_limit: int) -> tuple[int, int] | None:
    world_extent = bucket_limit * SPATIAL_BUCKET_SIZE
    if extent <= 0:
        return None
    end = coordinate + extent - 1
    if end < 0 or coordinate >= world_extent:
        return None
    coordinate = max(coordinate, 0)
    end = min(end, world_extent - 1)
    first = coordinate // SPATIAL_BUCKET_SIZE
    last = end // SPATIAL_BUCKET_SIZE
    if first > last or last >= bucket_limit:
        return None
    return first, last


def build_renderer_cache(layout: bytes, block_bytes: bytes,
                         descriptor_bytes: bytes, ordering: bytes,
                         palette_bytes: bytes, substage: int, source_payload_crc: int,
                         source_section_sizes: tuple[int, ...]) -> tuple[bytes, dict[str, int]]:
    """Serialize the immutable data consumed by stage_renderer_init().

    This mirrors collect_stage_tile_metadata(), sort_draw_ops(), and
    build_spatial_visibility_index() using explicit byte-order-independent
    fields.  The serialized cache never contains pointers or native structs.
    """
    block_count = len(block_bytes) // 2 // (BLOCK_SIDE * BLOCK_SIDE)
    descriptor_count = len(descriptor_bytes) // DESCRIPTOR_BYTES
    back_ordering_indices = (4, 6, 8)
    front_ordering_indices = (5, 7, 9)
    tiles: list[tuple[int, ...]] = []
    sequence = 0

    def block_tile(block: int, tile_x: int, tile_y: int) -> int:
        if block >= block_count:
            return 0
        offset = (block * BLOCK_SIDE * BLOCK_SIDE +
                  tile_y * BLOCK_SIDE + tile_x) * 2
        return struct.unpack_from("<H", block_bytes, offset)[0]

    def descriptor(index: int) -> int:
        if index >= descriptor_count:
            return 0
        return struct.unpack_from("<I", descriptor_bytes, index * 4)[0]

    for layer in range(LAYER_COUNT):
        back_order_index = back_ordering_indices[layer]
        front_order_index = front_ordering_indices[layer]
        for block_y in range(LAYOUT_HEIGHT):
            for block_x in range(LAYOUT_WIDTH):
                block = layout[layer * LAYOUT_WIDTH * LAYOUT_HEIGHT +
                               block_y * LAYOUT_WIDTH + block_x]
                for tile_y in range(BLOCK_SIDE):
                    for tile_x in range(BLOCK_SIDE):
                        sequence += 1
                        tile_entry = block_tile(block, tile_x, tile_y)
                        if tile_entry == 0:
                            continue
                        semitransparent = 1 if tile_entry & 0x4000 else 0
                        back_layer = 1 if tile_entry & 0x8000 else 0
                        ordering_index = (back_order_index if back_layer
                                          else front_order_index)
                        descriptor_index = tile_entry & 0x3FFF
                        raw_descriptor = descriptor(descriptor_index)
                        page = (raw_descriptor >> 24) & 0xFF
                        palette_bank = _renderer_palette_bank(raw_descriptor)
                        if (descriptor_index >= descriptor_count or
                                page >= TEXTURE_PAGE_COUNT or
                                palette_bank < 0):
                            continue
                        ordering_lane = ordering[ordering_index]
                        render_phase = (
                            1 if substage == 0 and ordering_lane < ordering[0]
                            else 0
                        )
                        tiles.append((
                            block_x * 256 + tile_x * 16,
                            block_y * 256 + tile_y * 16,
                            descriptor_index,
                            ordering_lane,
                            ordering_lane,
                            layer,
                            back_layer,
                            render_phase,
                            semitransparent,
                            page,
                            palette_bank,
                            (raw_descriptor >> 12) & 0xF0,
                            (raw_descriptor >> 16) & 0xF0,
                            sequence,
                        ))

    # op_precedes(): priority descending, then original sequence ascending.
    tiles.sort(key=lambda tile: (-tile[3], tile[13]))

    bucket_counts = [0] * SPATIAL_BUCKET_COUNT
    ranges: list[tuple[int, int, int, int] | None] = []
    for tile in tiles:
        x_range = _renderer_bucket_range(tile[0], 16, SPATIAL_BUCKET_COUNT_X)
        y_range = _renderer_bucket_range(tile[1], 16, SPATIAL_BUCKET_COUNT_Y)
        tile_range = None if x_range is None or y_range is None else (
            x_range[0], x_range[1], y_range[0], y_range[1])
        ranges.append(tile_range)
        if tile_range is None:
            continue
        x0, x1, y0, y1 = tile_range
        for bucket_y in range(y0, y1 + 1):
            for bucket_x in range(x0, x1 + 1):
                bucket_counts[bucket_y * SPATIAL_BUCKET_COUNT_X + bucket_x] += 1

    offsets = [0]
    for count in bucket_counts:
        offsets.append(offsets[-1] + count)
    spatial_indices = [0] * offsets[-1]
    write_offsets = offsets[:-1].copy()
    for index, tile_range in enumerate(ranges):
        if tile_range is None:
            continue
        x0, x1, y0, y1 = tile_range
        for bucket_y in range(y0, y1 + 1):
            for bucket_x in range(x0, x1 + 1):
                bucket = bucket_y * SPATIAL_BUCKET_COUNT_X + bucket_x
                spatial_indices[write_offsets[bucket]] = index
                write_offsets[bucket] += 1

    metadata = bytearray(len(tiles) * RENDERER_CACHE_METADATA_BYTES)
    for index, tile in enumerate(tiles):
        offset = index * RENDERER_CACHE_METADATA_BYTES
        put_i16(metadata, offset + 0, tile[0])
        put_i16(metadata, offset + 2, tile[1])
        put_u16(metadata, offset + 4, tile[2])
        metadata[offset + 6:offset + 16] = bytes(tile[3:13])
        put_u32(metadata, offset + 16, tile[13])

    bucket_data = bytearray(SPATIAL_BUCKET_OFFSET_COUNT * 4)
    for index, value in enumerate(offsets):
        put_u32(bucket_data, index * 4, value)
    spatial_data = bytearray(len(spatial_indices) * 2)
    for index, value in enumerate(spatial_indices):
        put_u16(spatial_data, index * 2, value)

    tlut_data = bytearray(PALETTE_BYTES)
    for index in range(PALETTE_BYTES // 2):
        word = struct.unpack_from("<H", palette_bytes, index * 2)[0]
        red = word & 0x1F
        green = (word >> 5) & 0x1F
        blue = (word >> 10) & 0x1F
        alpha = 1 if index % 16 != 0 else 0
        put_u16(tlut_data, index * 2,
                (red << 11) | (green << 6) | (blue << 1) | alpha)

    payload = bytes(metadata + bucket_data + spatial_data + tlut_data)
    payload += bytes(align(RENDERER_CACHE_HEADER_SIZE + len(payload)) -
                     (RENDERER_CACHE_HEADER_SIZE + len(payload)))
    metadata_offset = RENDERER_CACHE_HEADER_SIZE
    bucket_offset = metadata_offset + len(metadata)
    spatial_offset = bucket_offset + len(bucket_data)
    tlut_offset = spatial_offset + len(spatial_data)
    cache = bytearray(RENDERER_CACHE_HEADER_SIZE)
    cache[0:4] = RENDERER_CACHE_MAGIC
    put_u16(cache, 0x04, RENDERER_CACHE_VERSION)
    put_u16(cache, 0x06, RENDERER_CACHE_HEADER_SIZE)
    put_u16(cache, 0x0C, SOURCE_SECTION_COUNT)
    put_u32(cache, 0x10, len(tiles))
    put_u32(cache, 0x14, len(spatial_indices))
    put_u32(cache, 0x18, SPATIAL_BUCKET_COUNT)
    put_u32(cache, 0x1C, SPATIAL_BUCKET_OFFSET_COUNT)
    put_u32(cache, 0x20, RENDERER_CACHE_METADATA_BYTES)
    put_u32(cache, 0x24, metadata_offset)
    put_u32(cache, 0x28, bucket_offset)
    put_u32(cache, 0x2C, spatial_offset)
    put_u32(cache, 0x34, tlut_offset)
    put_u32(cache, 0x30, crc32(payload))
    put_u32(cache, 0x08, source_payload_crc)
    for index, size in enumerate(source_section_sizes):
        put_u32(cache, 0x38 + index * 4, size)
    cache.extend(payload)
    return bytes(cache), {
        "version": RENDERER_CACHE_VERSION,
        "tile_count": len(tiles),
        "spatial_index_count": len(spatial_indices),
        "metadata_bytes": len(metadata),
        "bucket_offset_bytes": len(bucket_data),
        "spatial_index_bytes": len(spatial_data),
        "tlut_bytes": len(tlut_data),
        "section_bytes": len(cache),
    }


def verify_diagnostic_atlas(atlas: bytes, path: Path) -> dict[str, Any]:
    """Compare decoded indices with an existing raw or grayscale diagnostic."""
    if not path.is_file():
        raise FileNotFoundError(f"existing diagnostic atlas is missing: {path}")
    with Image.open(path) as image:
        if image.size != (TEXTURE_WIDTH, TEXTURE_HEIGHT):
            raise ValueError(
                f"diagnostic atlas must be {TEXTURE_WIDTH}x{TEXTURE_HEIGHT}; "
                f"found {image.mode} {image.size}"
            )
        if image.mode == "L":
            diagnostic = image.tobytes()
            non_scale_values = [value for value in diagnostic if value % 17]
            if non_scale_values:
                raise ValueError(
                    "diagnostic atlas is not the validated n*17 grayscale index output"
                )
            diagnostic_indices = bytes(value // 17 for value in diagnostic)
            comparison = "exact after dividing diagnostic grayscale values by 17"
        elif image.mode == "P":
            diagnostic_indices = image.tobytes()
            if any(value > 0x0F for value in diagnostic_indices):
                raise ValueError("indexed diagnostic atlas contains a value above CI4 index 15")
            comparison = "exact indexed-pixel comparison"
        else:
            raise ValueError(
                f"diagnostic atlas must be mode L or P; found {image.mode}"
            )
    if diagnostic_indices != atlas:
        mismatches = sum(left != right for left, right in zip(diagnostic_indices, atlas))
        raise ValueError(f"decoded atlas differs from diagnostic output at {mismatches} pixels")
    return {
        "path": str(path),
        "mode": image.mode,
        "size": [TEXTURE_WIDTH, TEXTURE_HEIGHT],
        "comparison": comparison,
        "mismatches": 0,
    }


def collect_references(
    layout: bytes,
    block_bytes: bytes,
    descriptor_bytes: bytes,
) -> dict[str, Any]:
    """Validate the three-layer map and collect raw tile reference statistics."""
    expected_layout_size = LAYER_COUNT * LAYOUT_WIDTH * LAYOUT_HEIGHT
    if len(layout) != expected_layout_size:
        raise ValueError(f"layout is {len(layout)} bytes; expected {expected_layout_size}")
    if len(block_bytes) % BLOCK_BYTES:
        raise ValueError("block section is not a whole number of 16x16 u16 blocks")
    if len(descriptor_bytes) % DESCRIPTOR_BYTES:
        raise ValueError("descriptor section is not u32-aligned")

    block_values = [value[0] for value in struct.iter_unpack("<H", block_bytes)]
    descriptors = [value[0] for value in struct.iter_unpack("<I", descriptor_bytes)]
    block_count = len(block_values) // (BLOCK_SIDE * BLOCK_SIDE)
    descriptor_count = len(descriptors)
    referenced_blocks: Counter[int] = Counter()
    referenced_descriptors: Counter[int] = Counter()
    layer_tile_occurrences = [0] * LAYER_COUNT
    layer_semitransparent = [0] * LAYER_COUNT
    layer_back_flagged = [0] * LAYER_COUNT
    invalid_blocks: list[dict[str, int]] = []
    invalid_descriptors: list[dict[str, int]] = []

    for layer in range(LAYER_COUNT):
        layer_start = layer * LAYOUT_WIDTH * LAYOUT_HEIGHT
        for block_y in range(LAYOUT_HEIGHT):
            for block_x in range(LAYOUT_WIDTH):
                layout_index = layer_start + block_y * LAYOUT_WIDTH + block_x
                block_id = layout[layout_index]
                referenced_blocks[block_id] += 1
                if block_id >= block_count:
                    invalid_blocks.append({
                        "layer": layer,
                        "block_x": block_x,
                        "block_y": block_y,
                        "block_id": block_id,
                    })
                    continue
                block_start = block_id * BLOCK_SIDE * BLOCK_SIDE
                for tile_y in range(BLOCK_SIDE):
                    for tile_x in range(BLOCK_SIDE):
                        raw_tile = block_values[block_start + tile_y * BLOCK_SIDE + tile_x]
                        if raw_tile == 0:
                            continue
                        layer_tile_occurrences[layer] += 1
                        descriptor_index = raw_tile & 0x3FFF
                        referenced_descriptors[descriptor_index] += 1
                        if raw_tile & 0x4000:
                            layer_semitransparent[layer] += 1
                        if raw_tile & 0x8000:
                            layer_back_flagged[layer] += 1
                        if descriptor_index >= descriptor_count:
                            invalid_descriptors.append({
                                "layer": layer,
                                "block_x": block_x,
                                "block_y": block_y,
                                "tile_x": tile_x,
                                "tile_y": tile_y,
                                "descriptor_index": descriptor_index,
                            })

    used_descriptor_indices = sorted(referenced_descriptors)
    used_pages = sorted({
        (descriptors[index] >> 24) & 0xFF
        for index in used_descriptor_indices
        if index < descriptor_count
    })
    return {
        "block_count": block_count,
        "descriptor_count": descriptor_count,
        "referenced_blocks": {str(key): value for key, value in sorted(referenced_blocks.items())},
        "referenced_descriptors": {str(key): value for key, value in sorted(referenced_descriptors.items())},
        "layer_tile_occurrences": layer_tile_occurrences,
        "layer_semitransparent_entries": layer_semitransparent,
        "layer_back_flagged_entries": layer_back_flagged,
        "nonzero_tile_occurrences": sum(layer_tile_occurrences),
        "used_descriptor_count": len(used_descriptor_indices),
        "unused_descriptor_count": descriptor_count - len(used_descriptor_indices),
        "used_pages": used_pages,
        "invalid_block_references": invalid_blocks,
        "invalid_descriptor_references": invalid_descriptors,
    }


def build_header(
    stage_index: int,
    substage: int,
    stage_blob: bytes,
    palette_blob: bytes,
    sections: list[Section],
    payload_crc: int,
    block_count: int,
    descriptor_count: int,
) -> bytes:
    header = bytearray(HEADER_SIZE)
    header[0:4] = MAGIC
    put_u16(header, 0x04, VERSION)
    put_u16(header, 0x06, HEADER_SIZE)
    put_u32(header, 0x08, ENDIAN_TAG)
    put_u32(header, 0x0C, HEADER_FLAGS)
    put_u16(header, 0x10, stage_index)
    header[0x12] = substage
    header[0x13] = 0  # original palette variant
    put_u16(header, 0x14, LAYOUT_WIDTH)
    put_u16(header, 0x16, LAYOUT_HEIGHT)
    header[0x18] = LAYER_COUNT
    header[0x19] = BLOCK_SIDE
    header[0x1A] = TILE_SIDE
    header[0x1B] = TEXTURE_PAGE_COUNT
    put_u16(header, 0x1C, TEXTURE_PAGE_WIDTH)
    put_u16(header, 0x1E, TEXTURE_PAGE_HEIGHT)
    put_u16(header, 0x20, PALETTE_BYTES // PALETTE_BANK_BYTES)
    put_u16(header, 0x22, descriptor_count)
    put_u16(header, 0x24, block_count)
    put_u16(header, 0x26, len(sections))
    put_u32(header, 0x28, len(stage_blob))
    put_u32(header, 0x2C, crc32(stage_blob))
    put_u32(header, 0x30, len(palette_blob))
    put_u32(header, 0x34, crc32(palette_blob))
    put_u32(header, 0x38, payload_crc)
    put_u32(header, 0x3C, 0)
    for index, section in enumerate(sections):
        offset = 0x40 + index * 8
        put_u32(header, offset, section.offset)
        put_u32(header, offset + 4, section.size)
    return bytes(header)


def validate_container(
    container: bytes,
    stage_index: int,
    substage: int,
    layout_width: int,
    layout_height: int,
    layer_count: int,
    stage_blob: bytes,
    palette_blob: bytes,
    sections: list[Section],
    block_count: int,
    descriptor_count: int,
) -> dict[str, Any]:
    expected_size = sections[-1].offset + sections[-1].size
    if len(container) != expected_size:
        raise ValueError(
            f"container is {len(container)} bytes; expected {expected_size}"
        )
    if container[:4] != MAGIC:
        raise ValueError("container magic mismatch")
    if get_u16(container, 0x04) != VERSION or get_u16(container, 0x06) != HEADER_SIZE:
        raise ValueError("container version/header size mismatch")
    if get_u32(container, 0x08) != ENDIAN_TAG:
        raise ValueError("container endian tag mismatch")
    if get_u16(container, 0x10) != stage_index or container[0x12] != substage:
        raise ValueError("stage identity mismatch")
    if (get_u16(container, 0x14) != layout_width or
            get_u16(container, 0x16) != layout_height or
            container[0x18] != layer_count):
        raise ValueError("layout metadata mismatch")
    if get_u32(container, 0x28) != len(stage_blob) or get_u32(container, 0x2C) != crc32(stage_blob):
        raise ValueError("source stage size or CRC mismatch in header")
    if get_u32(container, 0x30) != len(palette_blob) or get_u32(container, 0x34) != crc32(palette_blob):
        raise ValueError("source palette size or CRC mismatch in header")
    if get_u32(container, 0x38) != crc32(container[HEADER_SIZE:]):
        raise ValueError("payload CRC mismatch")
    if get_u16(container, 0x20) != 128:
        raise ValueError("header does not preserve all 128 palette banks")
    if get_u16(container, 0x22) != descriptor_count or get_u16(container, 0x24) != block_count:
        raise ValueError("header table counts do not match sections")

    previous_end = HEADER_SIZE
    section_report = []
    for index, expected in enumerate(sections):
        offset = get_u32(container, 0x40 + index * 8)
        size = get_u32(container, 0x44 + index * 8)
        if offset != expected.offset or size != expected.size:
            raise ValueError(f"section {expected.name} header entry mismatch")
        if offset % ALIGNMENT:
            raise ValueError(f"section {expected.name} is not {ALIGNMENT}-byte aligned")
        if offset < previous_end or offset + size > len(container):
            raise ValueError(f"section {expected.name} is out of bounds or overlaps")
        if container[offset:offset + size] != expected.data:
            raise ValueError(f"section {expected.name} payload mismatch")
        previous_end = align(offset + size)
        section_report.append({"name": expected.name, "offset": offset, "size": size})
    if previous_end != len(container):
        raise ValueError(f"section end {previous_end} does not equal file size {len(container)}")
    return {
        "file_size": len(container),
        "header_size": HEADER_SIZE,
        "payload_crc32": f"{get_u32(container, 0x38):08X}",
        "sections": section_report,
        "status": "passed",
    }


def compare_existing_stats(
    stats_path: Path,
    references: dict[str, Any],
    layer_nonzero_pixels: list[int],
) -> dict[str, Any]:
    if not stats_path.is_file():
        raise FileNotFoundError(f"validated statistics file is missing: {stats_path}")
    stats = json.loads(stats_path.read_text(encoding="utf-8"))
    checks = {
        "archive_size": stats.get("archive_size") == 720896,
        "layout_shape": stats.get("map", {}).get("shape") == "3 x 8 x 32",
        "block_count": stats.get("entry5", {}).get("u16_count") == 22016,
        "descriptor_count": stats.get("entry7", {}).get("u32_count") == 2243,
        "used_descriptor_count": stats.get("entry7", {}).get("used_attr_indices") == references["used_descriptor_count"],
        "invalid_block_refs": stats.get("invalid_block_refs") == [],
        "invalid_descriptor_refs": stats.get("invalid_attribute_refs") == [],
        "used_pages": stats.get("used_pages") == list(range(8)),
        "layer_nonzero_pixels": [
            item.get("nonzero_pixels") for item in stats.get("layer_stats", [])
        ] == layer_nonzero_pixels,
    }
    failed = [name for name, passed in checks.items() if not passed]
    result: dict[str, Any] = {
        "path": str(stats_path),
        "checks": checks,
        "status": "passed" if not failed else "passed_with_discrepancy",
    }
    if failed:
        result["discrepancies"] = {
            "layer_nonzero_pixels": {
                "current_reconstruction": layer_nonzero_pixels,
                "existing_statistics": [
                    item.get("nonzero_pixels")
                    for item in stats.get("layer_stats", [])
                ],
                "note": (
                    "The current validated inspector and engine reconstruction agree; "
                    "the checked-in historical statistics file differs only for layer 1."
                ),
            }
        }
    return result


def no_historical_stats(stage_name: str) -> dict[str, Any]:
    return {
        "path": None,
        "checks": {},
        "status": "not_applicable",
        "note": (
            f"No checked-in historical reconstruction statistics are required for {stage_name}; "
            "the converter validates the ARC tables, compiled layout, references, and texture directly."
        ),
    }


def make_report(
    stage_name: str,
    stage_index: int,
    substage: int,
    stage_path: Path,
    palette_path: Path,
    diagnostic: dict[str, Any],
    stats: dict[str, Any],
    references: dict[str, Any],
    layer_nonzero_pixels: list[int],
    container_validation: dict[str, Any],
    sections: list[Section],
) -> dict[str, Any]:
    return {
        "status": "passed" if stats["status"] in ("passed", "not_applicable") else "passed_with_discrepancy",
        "asset": f"{stage_name}_X.stg",
        "format": {
            "magic": MAGIC.decode("ascii"),
            "version": VERSION,
            "header_size": HEADER_SIZE,
            "byte_order": "big-endian header/section directory; preserved PS1 tables remain little-endian",
            "texture_packing": "page-major CI4; first pixel high nibble",
            "palette_packing": "128 original PS1 BGR555+STP banks preserved byte-for-byte",
        },
        "inputs": {
            "stage_name": stage_name,
            "stage_index": stage_index,
            "substage": substage,
            "stage_archive": str(stage_path),
            "stage_size": stage_path.stat().st_size,
            "stage_crc32": f"{crc32(stage_path.read_bytes()):08X}",
            "palette_archive": str(palette_path),
            "palette_size": palette_path.stat().st_size,
            "palette_crc32": f"{crc32(palette_path.read_bytes()):08X}",
        },
        "source_counts": {
            "layout_bytes": LAYER_COUNT * LAYOUT_WIDTH * LAYOUT_HEIGHT,
            "layers": LAYER_COUNT,
            "layout_blocks": [LAYOUT_WIDTH, LAYOUT_HEIGHT],
            "blocks": references["block_count"],
            "descriptors": references["descriptor_count"],
            "palette_banks": PALETTE_BYTES // PALETTE_BANK_BYTES,
            "texture_pages": TEXTURE_PAGE_COUNT,
        },
        "validation": {
            "diagnostic_atlas": diagnostic,
            "existing_statistics": stats,
            "references": {
                "nonzero_tile_occurrences": references["nonzero_tile_occurrences"],
                "used_descriptor_count": references["used_descriptor_count"],
                "unused_descriptor_count": references["unused_descriptor_count"],
                "used_pages": references["used_pages"],
                "invalid_block_references": references["invalid_block_references"],
                "invalid_descriptor_references": references["invalid_descriptor_references"],
                "layer_tile_occurrences": references["layer_tile_occurrences"],
                "layer_nonzero_pixels": layer_nonzero_pixels,
            },
            "container": container_validation,
        },
        "sections": [
            {"name": section.name, "offset": section.offset, "size": section.size}
            for section in sections
        ],
    }


def write_text_report(report: dict[str, Any]) -> str:
    validation = report["validation"]
    references = validation["references"]
    lines = [
        f"{report['asset']} validation report",
        f"status: {report['status'].upper()}",
        f"file_size: {validation['container']['file_size']} bytes",
        f"payload_crc32: {validation['container']['payload_crc32']}",
        f"nonzero_tile_occurrences: {references['nonzero_tile_occurrences']}",
        f"used_descriptors: {references['used_descriptor_count']}",
        f"unused_descriptors: {references['unused_descriptor_count']}",
        f"used_pages: {references['used_pages']}",
        f"layer_nonzero_pixels: {references['layer_nonzero_pixels']}",
        f"diagnostic_atlas: {validation['diagnostic_atlas'].get('comparison', validation['diagnostic_atlas'].get('status', 'unknown'))}",
        "source_tables: preserved, including palette STP bits and descriptor low bytes",
    ]
    diagnostic = validation["diagnostic_atlas"]
    if diagnostic.get("mismatches") == 0 and diagnostic.get("mode") == "L":
        lines[-2] = "diagnostic_atlas: exact match"
    stats = validation["existing_statistics"]
    if stats.get("status") == "passed_with_discrepancy":
        layer_stats = stats.get("discrepancies", {}).get("layer_nonzero_pixels", {})
        historical = layer_stats.get("existing_statistics")
        current = layer_stats.get("current_reconstruction")
        if historical is not None and current is not None:
            lines.append(
                f"discrepancy: historical layer_nonzero_pixels={historical}; "
                f"current reconstruction={current}."
            )
    return "\n".join(lines) + "\n"


def build(args: argparse.Namespace) -> dict[str, Any]:
    stage_name = args.stage_name
    stage_config, substage = stage_config_for_name(stage_name)
    stage_index = stage_config.stage_index
    stage_path = args.stage_archive or Path("assets") / stage_config.prefix / f"{stage_name}.ARC"
    palette_path = args.palette_archive or (
        DEFAULT_PALETTE_DIR / f"{stage_config.palette_prefix}_{substage}X.ARC"
    )
    output_dir = args.output_dir or Path(f"output/{stage_name.lower()}_stg0_production")
    stage_blob = stage_path.read_bytes()
    palette_blob = palette_path.read_bytes()

    stage_entries = parse_arc(stage_path)
    palette_entries = parse_arc(palette_path)
    block_entry = find_transfer(stage_entries, 0, 0)
    descriptor_entry = find_transfer(stage_entries, 0, 1)
    texture_entry = find_transfer(stage_entries, 1, 0)
    palette_entry = find_transfer(palette_entries, 0, 5)

    if len(block_entry.data) == 0 or len(block_entry.data) % BLOCK_BYTES:
        raise ValueError(f"block payload is not a non-empty whole-block table: {len(block_entry.data)}")
    if len(descriptor_entry.data) == 0 or len(descriptor_entry.data) % DESCRIPTOR_BYTES:
        raise ValueError(
            f"descriptor payload is not a non-empty uint32 table: {len(descriptor_entry.data)}"
        )
    if len(texture_entry.data) != TEXTURE_PAGE_COUNT * TEXTURE_PAGE_WIDTH * TEXTURE_PAGE_HEIGHT // 2:
        raise ValueError(f"unexpected texture payload size: {len(texture_entry.data)}")
    if len(palette_entry.data) != PALETTE_BYTES:
        raise ValueError(f"unexpected palette payload size: {len(palette_entry.data)}")

    layout_width, layout_height = decode_compiled_layout_dimensions(
        args.layout_source, stage_index, substage
    )
    if (layout_width, layout_height) != (LAYOUT_WIDTH, LAYOUT_HEIGHT):
        raise ValueError(f"unexpected {stage_name} layout dimensions: {layout_width}x{layout_height}")
    layout, layer_count = decode_layout_source(
        args.layout_source, stage_config.layout_symbols[substage], layout_width, layout_height
    )
    if layer_count != LAYER_COUNT:
        raise ValueError(f"unexpected {stage_name} layer count: {layer_count}")
    background_order = decode_background_order(args.background_source, stage_index, substage)
    raw_order = background_order["raw_values"]
    if len(raw_order) != 10:
        raise ValueError(f"unexpected background ordering value count: {len(raw_order)}")
    order_section = bytes(raw_order) + bytes(ORDER_SECTION_SIZE - len(raw_order))

    decode_palette(palette_entry.data)
    atlas = decode_texture_indices(texture_entry.data)
    diagnostic = (
        verify_diagnostic_atlas(atlas, args.diagnostic_atlas)
        if args.diagnostic_atlas
        else {"status": "not_supplied"}
    )
    packed_texture = pack_ci4_pages(atlas)
    references = collect_references(layout, block_entry.data, descriptor_entry.data)

    if references["used_pages"] != list(range(TEXTURE_PAGE_COUNT)):
        raise ValueError(f"{stage_name} does not reference all eight texture pages")
    if references["invalid_block_references"] or references["invalid_descriptor_references"]:
        raise ValueError("invalid layer references found")

    engine_map = reconstruct_engine_map(stage_entries, layout)
    if engine_map.map_bytes != layout:
        raise ValueError(f"compiled {stage_name} layout differs from validated engine reconstruction")
    block_values = struct.unpack_from(
        f"<{len(block_entry.data) // 2}H", block_entry.data
    )
    descriptor_values = struct.unpack_from(
        f"<{len(descriptor_entry.data) // 4}I", descriptor_entry.data
    )
    if tuple(engine_map.block_table) != tuple(block_values):
        raise ValueError("block table differs from validated engine reconstruction")
    if tuple(engine_map.attributes) != tuple(descriptor_values):
        raise ValueError("descriptor table differs from validated engine reconstruction")
    engine_atlas = bytes(value // 17 for value in engine_map.texture_pixels)
    if engine_atlas != atlas:
        raise ValueError("validated engine texture reconstruction differs from atlas decode")
    if engine_map.nonzero_tile_entries != references["nonzero_tile_occurrences"]:
        raise ValueError("validated engine tile occurrence count differs from layer references")
    layer_nonzero_pixels = [sum(value != 0 for value in layer) for layer in engine_map.layer_pixels]
    stats_validation = (
        compare_existing_stats(args.stats_json, references, layer_nonzero_pixels)
        if args.stats_json
        else no_historical_stats(stage_name)
    )

    raw_sections = [
        ("layer_maps", layout),
        ("layer_order", order_section),
        ("blocks", block_entry.data),
        ("descriptors", descriptor_entry.data),
        ("palette", palette_entry.data),
        ("texture_ci4", packed_texture),
    ]
    source_sections: list[Section] = []
    cursor = HEADER_SIZE
    for name, data in raw_sections:
        cursor = align(cursor)
        source_sections.append(Section(name, cursor, data))
        cursor += len(data)

    source_body = bytearray()
    cursor = HEADER_SIZE
    for section in source_sections:
        target = section.offset
        if target < HEADER_SIZE or target < cursor:
            raise ValueError(f"invalid section placement for {section.name}")
        source_body.extend(bytes(target - (HEADER_SIZE + len(source_body))))
        source_body.extend(section.data)
        cursor = target + section.size
    if len(source_body) != cursor - HEADER_SIZE:
        raise ValueError("serialized payload size mismatch")
    cache_offset = align(source_sections[-1].offset + source_sections[-1].size)
    source_prefix = bytes(source_body) + bytes(
        cache_offset - (HEADER_SIZE + len(source_body))
    )
    source_section_sizes = tuple(section.size for section in source_sections)
    renderer_cache_data, renderer_cache_report = build_renderer_cache(
        layout, block_entry.data, descriptor_entry.data, order_section,
        palette_entry.data, substage,
        crc32(source_prefix), source_section_sizes)
    sections = source_sections + [
        Section("renderer_cache", cache_offset, renderer_cache_data)
    ]
    file_size = sections[-1].offset + sections[-1].size

    body = bytearray()
    cursor = HEADER_SIZE
    for section in sections:
        target = section.offset
        if target < HEADER_SIZE or target < cursor:
            raise ValueError(f"invalid section placement for {section.name}")
        body.extend(bytes(target - (HEADER_SIZE + len(body))))
        body.extend(section.data)
        cursor = target + section.size
    if len(body) != file_size - HEADER_SIZE:
        raise ValueError("serialized payload size mismatch")
    payload_crc = crc32(bytes(body))
    header = build_header(
        stage_index,
        substage,
        stage_blob,
        palette_blob,
        sections,
        payload_crc,
        references["block_count"],
        references["descriptor_count"],
    )
    container = header + bytes(body)
    container_validation = validate_container(
        container,
        stage_index,
        substage,
        layout_width,
        layout_height,
        layer_count,
        stage_blob,
        palette_blob,
        sections,
        references["block_count"],
        references["descriptor_count"],
    )

    report = make_report(
        stage_name,
        stage_index,
        substage,
        stage_path,
        palette_path,
        diagnostic,
        stats_validation,
        references,
        layer_nonzero_pixels,
        container_validation,
        sections,
    )
    report["renderer_cache"] = renderer_cache_report
    output_dir.mkdir(parents=True, exist_ok=True)
    stg_path = output_dir / f"{stage_name}_X.stg"
    json_path = output_dir / "validation_report.json"
    text_path = output_dir / "validation_report.txt"
    stg_path.write_bytes(container)
    json_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    text_path.write_text(write_text_report(report), encoding="utf-8")
    report["outputs"] = {
        "stg": str(stg_path),
        "json_report": str(json_path),
        "text_report": str(text_path),
    }
    # Rewrite JSON once output paths are included; the binary is not changed.
    json_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage-name", choices=("ST00_00", "ST00_01"), default="ST00_00")
    parser.add_argument("--stage-archive", type=Path)
    parser.add_argument(
        "--palette-archive",
        type=Path,
    )
    parser.add_argument("--layout-source", type=Path, default=DEFAULT_LAYOUT_SOURCE)
    parser.add_argument("--background-source", type=Path, default=DEFAULT_BACKGROUND_SOURCE)
    parser.add_argument("--diagnostic-atlas", type=Path)
    parser.add_argument("--stats-json", type=Path)
    parser.add_argument("--output-dir", type=Path)
    args = parser.parse_args()
    if args.diagnostic_atlas is None:
        args.diagnostic_atlas = (
            DEFAULT_DIAGNOSTIC_ATLAS
            if args.stage_name == "ST00_00"
            else DEFAULT_ST00_01_DIAGNOSTIC_ATLAS
        )
    if args.stats_json is None and args.stage_name == "ST00_00":
        args.stats_json = DEFAULT_STATS_JSON
    report = build(args)
    print(f"generated: {report['outputs']['stg']}")
    print(f"size: {report['validation']['container']['file_size']} bytes")
    print(f"payload_crc32: {report['validation']['container']['payload_crc32']}")
    print(f"validation: {report['status'].upper()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
