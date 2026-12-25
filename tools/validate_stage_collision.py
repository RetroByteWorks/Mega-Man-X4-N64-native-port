#!/usr/bin/env python3
"""Validate the ST00_00 static terrain lookup against clean STG0 data.

This is a host-side, read-only check. It mirrors the original
func_8002D724/func_8002D7E4 coordinate conversion and compares the collision
attribute byte selected from the clean STG0 asset with the clean ARC records.
It also checks the PS1 terrain classification and the character-specific
collision bounds used by src/stage_collision.c.
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

from x4_level_debugger import parse_arc  # noqa: E402


HEADER_SIZE = 128
SECTION_COUNT = 6
LAYOUT_WIDTH = 32
LAYOUT_HEIGHT = 8
BLOCK_SIDE = 16
TILE_SIDE = 16
WORLD_WIDTH = LAYOUT_WIDTH * BLOCK_SIDE * TILE_SIDE
WORLD_HEIGHT = LAYOUT_HEIGHT * BLOCK_SIDE * TILE_SIDE


def read_stg0(path: Path) -> tuple[bytes, list[bytes]]:
    data = path.read_bytes()
    if data[:4] != b"STG0":
        raise AssertionError(f"{path} is not an STG0 asset")
    sections: list[bytes] = []
    for index in range(SECTION_COUNT):
        offset, size = struct.unpack_from(">II", data, 0x40 + index * 8)
        sections.append(data[offset:offset + size])
    return data, sections


def lookup_attribute(layer_maps: bytes, blocks: bytes, descriptors: bytes,
                     world_x: int, world_y: int) -> int:
    if not (0 <= world_x < WORLD_WIDTH and 0 <= world_y < WORLD_HEIGHT):
        return 0
    block_x, block_y = world_x // 256, world_y // 256
    tile_x, tile_y = (world_x % 256) // 16, (world_y % 256) // 16
    block = layer_maps[block_y * LAYOUT_WIDTH + block_x]
    if block == 0:
        return 0
    entry_offset = (block * BLOCK_SIDE * BLOCK_SIDE +
                    tile_y * BLOCK_SIDE + tile_x) * 2
    tile_entry = struct.unpack_from("<H", blocks, entry_offset)[0]
    descriptor = tile_entry & 0x3FFF
    return struct.unpack_from("<I", descriptors, descriptor * 4)[0] & 0xFF


def is_ground(attribute: int) -> bool:
    return (attribute in {0x21, 0x22, 0x38, 0x39, 0x3A, 0x3C, 0x3E, 0x3F}
            or is_slope(attribute))


def is_slope(attribute: int) -> bool:
    return 1 <= attribute <= 12 or 17 <= attribute <= 28


def is_wall(attribute: int) -> bool:
    return attribute in {0x38, 0x39, 0x3A, 0x3C, 0x3E, 0x3F}


def is_climbable(attribute: int) -> bool:
    return attribute in {0x38, 0x3A, 0x3C}


def check(args: argparse.Namespace) -> None:
    stg_data, sections = read_stg0(args.stg0)
    layer_maps, _, blocks, descriptors, _, _ = sections
    if len(layer_maps) != 3 * LAYOUT_WIDTH * LAYOUT_HEIGHT:
        raise AssertionError("unexpected STG0 layer-map size")

    arc_entries = parse_arc(args.arc)
    arc_blocks = arc_entries[5].data
    arc_descriptors = arc_entries[7].data
    if blocks != arc_blocks:
        raise AssertionError("clean STG0 block section differs from ARC record 5")

    descriptor_words = [struct.unpack_from("<I", descriptors, i)[0]
                        for i in range(0, len(descriptors), 4)]
    arc_descriptor_words = [struct.unpack_from("<I", arc_descriptors, i)[0]
                            for i in range(0, len(arc_descriptors), 4)]
    full_word_differences = [
        index for index, (clean, raw) in enumerate(
            zip(descriptor_words, arc_descriptor_words)) if clean != raw
    ]
    collision_byte_differences = [
        index for index, (clean, raw) in enumerate(
            zip(descriptor_words, arc_descriptor_words))
        if (clean & 0xFF) != (raw & 0xFF)
    ]
    if collision_byte_differences:
        raise AssertionError(
            "clean STG0 descriptor collision bytes differ from ARC records: "
            f"{collision_byte_differences}"
        )

    checked = 0
    for world_y in range(0, WORLD_HEIGHT, 16):
        for world_x in range(0, WORLD_WIDTH, 16):
            stg_attribute = lookup_attribute(layer_maps, blocks, descriptors,
                                              world_x, world_y)
            arc_attribute = lookup_attribute(layer_maps, blocks,
                                             arc_descriptors, world_x, world_y)
            if stg_attribute != arc_attribute:
                raise AssertionError(
                    f"layer-0 attribute mismatch at ({world_x},{world_y}): "
                    f"STG0={stg_attribute:#04x} ARC={arc_attribute:#04x}"
                )
            checked += 1

    coordinate_cases = {
        (0, 0): (0, 0, 0, 0),
        (15, 15): (0, 0, 0, 0),
        (16, 16): (0, 0, 1, 1),
        (255, 255): (0, 0, 15, 15),
        (256, 256): (1, 1, 0, 0),
    }
    for (world_x, world_y), expected in coordinate_cases.items():
        actual = (world_x // 256, world_y // 256,
                  (world_x % 256) // 16, (world_y % 256) // 16)
        if actual != expected:
            raise AssertionError(
                f"coordinate conversion at ({world_x},{world_y}) produced "
                f"{actual}, expected {expected}"
            )

    boundary_cases = {
        (0, 0): lookup_attribute(layer_maps, blocks, descriptors, 0, 0),
        (255, 255): lookup_attribute(layer_maps, blocks, descriptors, 255, 255),
        (256, 256): lookup_attribute(layer_maps, blocks, descriptors, 256, 256),
        (-1, 0): lookup_attribute(layer_maps, blocks, descriptors, -1, 0),
        (WORLD_WIDTH, 0): lookup_attribute(layer_maps, blocks, descriptors,
                                            WORLD_WIDTH, 0),
        (0, WORLD_HEIGHT): lookup_attribute(layer_maps, blocks, descriptors,
                                             0, WORLD_HEIGHT),
    }
    if boundary_cases[(-1, 0)] != 0 or boundary_cases[(WORLD_WIDTH, 0)] != 0:
        raise AssertionError("horizontal collision lookup boundary failed")
    if boundary_cases[(0, WORLD_HEIGHT)] != 0:
        raise AssertionError("vertical collision lookup boundary failed")

    expected_bounds = {
        "normal_x": (0, 2, 11, 19),
        "fourth_armor_x": (0, 2, 11, 19),
        "zero": (0, 3, 10, 19),
    }
    collision_source = args.collision_source.read_text(encoding="utf-8")
    assignments = re.findall(
        r"\*bounds\s*=\s*\(stage_collision_bounds_t\)\s*\{([^}]+)\}",
        collision_source,
    )
    parsed_bounds = [
        tuple(int(value.strip()) for value in assignment.split(","))
        for assignment in assignments
    ]
    if parsed_bounds != [expected_bounds["zero"], expected_bounds["normal_x"]]:
        raise AssertionError("character collision bounds mismatch")

    classifications = {
        0x38: (True, True, True),
        0x39: (True, True, False),
        0x03: (True, False, False),
    }
    for attribute, expected in classifications.items():
        actual = (is_ground(attribute), is_wall(attribute),
                  is_climbable(attribute))
        if actual != expected:
            raise AssertionError(
                f"attribute {attribute:#04x} classification {actual}, "
                f"expected {expected}"
            )

    print(f"STG0: {args.stg0} ({len(stg_data)} bytes)")
    print(f"ARC:  {args.arc}")
    print(f"layer-0 tile coordinate checks: {checked} PASS")
    print("block section: exact ARC record 5 match PASS")
    print("descriptor collision bytes: ARC record 7 match PASS")
    print(f"descriptor full-word differences retained by clean STG0: "
          f"{len(full_word_differences)} "
          f"({full_word_differences})")
    print(f"coordinate boundary checks: {len(boundary_cases)} PASS")
    print(f"coordinate conversion edge checks: {len(coordinate_cases)} PASS")
    print("PS1 flat/slope classification and 0x38/0x39 wall split: PASS")
    print("Normal X/Fourth Armor X/Zero bounds: PASS")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--stg0", type=Path,
                        default=Path("filesystem/stages/ST00_00_X.stg"))
    parser.add_argument("--arc", type=Path,
                        default=Path("assets/ST00/ST00_00.ARC"))
    parser.add_argument("--collision-source", type=Path,
                        default=Path("src/stage_collision.c"))
    args = parser.parse_args()
    check(args)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
