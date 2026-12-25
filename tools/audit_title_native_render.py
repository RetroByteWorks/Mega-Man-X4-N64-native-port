#!/usr/bin/env python3
"""Audit native TXCT geometry/state assumptions against the packaged assets.

This deliberately reads the production TXCT binary rather than rebuilding it.
It models the production decoder's screen-space triangle split and asset lookup,
then checks the conditions that affect visible output on the RDP.
"""

from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "filesystem/title/title_command_table.bin"
MANIFEST = ROOT / "output/title_screen/n64/animation/title_animation_manifest.json"
DECODER = ROOT / "src/title_screen.c"
WIDTH, HEIGHT = 320, 240


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def i16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">h", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def area2(vertices: list[tuple[int, int]]) -> int:
    return sum(
        vertices[i][0] * vertices[(i + 1) % len(vertices)][1]
        - vertices[(i + 1) % len(vertices)][0] * vertices[i][1]
        for i in range(len(vertices))
    )


def triangle_area2(vertices: list[tuple[int, int]], indices: tuple[int, int, int]) -> int:
    return area2([vertices[index] for index in indices])


def asset_name(asset: int, manifest: dict) -> str | None:
    assets = manifest["assets"]
    if asset == 0:
        return assets["settled_overlay"]
    if asset == 1:
        return assets["megaman_overlay"]
    if 2 <= asset < 10:
        return f"n64_title_logo_phase_{asset - 2:02d}.sprite"
    if 10 <= asset < 24:
        return f"n64_title_palette_phase_{asset - 10:02d}.sprite"
    if asset == 24:
        return assets["x4_four"]
    if asset == 65:
        return assets["x4_face"]
    if asset == 66:
        return assets["x4_flash_face"]
    if 25 <= asset < 40:
        return f"n64_title_x4_outline_left_phase_{asset - 25:02d}.sprite"
    if 40 <= asset < 55:
        return f"n64_title_x4_outline_right_phase_{asset - 40:02d}.sprite"
    if 55 <= asset < 63:
        return f"n64_title_sparkle_{asset - 55:02d}.sprite"
    if asset == 63:
        return assets["source_us_prompt"]
    return None


def expected_position(asset: int, manifest: dict) -> list[int] | None:
    layout = manifest["layout"]
    if asset == 0 or asset == 1:
        return [0, 0]
    if 2 <= asset < 10:
        return layout["logo_phase_positions"][asset - 2]
    if 10 <= asset < 24:
        return layout["palette_phase_positions"][asset - 10]
    if asset == 24:
        return layout["x4_four_position"]
    if asset == 65:
        return layout["x4_face_position"]
    if asset == 66:
        return layout["x4_flash_face_position"]
    if 25 <= asset < 40:
        return layout["x4_outline_left_positions"][asset - 25]
    if 40 <= asset < 55:
        return layout["x4_outline_right_positions"][asset - 40]
    if 55 <= asset < 63:
        return layout["sparkle_positions"][asset - 55]
    if asset == 63:
        return layout["prompt_position"]
    return None


def check_decoder_source() -> None:
    source = DECODER.read_text()
    required = {
        "vblank gate": "title_wait_next_vblank",
        "perimeter quad split": "points[0], points[1], points[2]",
        "perimeter facet split": "vertex[0], vertex[1], vertex[2]",
        "sprite alpha compare": "rdpq_mode_alphacompare(1)",
        "polygon alpha compare": "rdpq_mode_alphacompare(0)",
        "disable stale TLUT": "rdpq_mode_tlut(TLUT_NONE)",
        "native sprite blit": "rdpq_sprite_blit(sprite",
        "native triangle emission": "rdpq_triangle(&TRIFMT_FILL",
    }
    for label, needle in required.items():
        if needle not in source:
            raise AssertionError(f"production decoder missing {label}: {needle}")


def audit() -> dict:
    check_decoder_source()
    data = TABLE.read_bytes()
    manifest = json.loads(MANIFEST.read_text())
    if data[:4] != b"TXCT":
        raise AssertionError("production table is not TXCT")

    record_size = u16(data, 16)
    object_size = u16(data, 18)
    frame_count = u16(data, 12)
    quad_count = u16(data, 20)
    facet_frame_count = u16(data, 22)
    facet_count = u16(data, 26)
    records_offset = u32(data, 28)
    objects_offset = u32(data, 32)
    quads_offset = u32(data, 36)
    topology_offset = u32(data, 40)
    points_offset = u32(data, 44)

    if (record_size, object_size, frame_count) != (24, 16, 960):
        raise AssertionError("unexpected TXCT decoder dimensions")

    # The production decoder reads native signed screen coordinates and emits
    # the perimeter-order split (0,1,2) + (0,2,3).
    quad_checks = 0
    for index in range(quad_count):
        offset = quads_offset + index * 20
        vertices = [
            (i16(data, offset + 4 + 4 * vertex),
             i16(data, offset + 6 + 4 * vertex))
            for vertex in range(4)
        ]
        polygon = area2(vertices)
        first = triangle_area2(vertices, (0, 1, 2))
        second = triangle_area2(vertices, (0, 2, 3))
        if not polygon or first * second <= 0 or first + second != polygon:
            raise AssertionError(f"quad {index} has invalid native coverage split")
        if any(x < -4096 or x > 4095 or y < -4096 or y > 4095
               for x, y in vertices):
            raise AssertionError(f"quad {index} exceeds RDP coordinate range")
        quad_checks += 1

    facet_checks = 0
    for frame in range(facet_frame_count):
        points = [
            (i16(data, points_offset + frame * 18 * 4 + point * 4),
             i16(data, points_offset + frame * 18 * 4 + point * 4 + 2))
            for point in range(18)
        ]
        for facet in range(facet_count):
            offset = topology_offset + facet * 6
            indices = tuple(data[offset + vertex] for vertex in range(4))
            vertices = [points[point] for point in indices]
            polygon = area2(vertices)
            first = triangle_area2(vertices, (0, 1, 2))
            second = triangle_area2(vertices, (0, 2, 3))
            if first + second != polygon:
                raise AssertionError(
                    f"facet frame={frame} facet={facet} coverage mismatch")
            if any(x < -4096 or x > 4095 or y < -4096 or y > 4095
                   for x, y in vertices):
                raise AssertionError(
                    f"facet frame={frame} facet={facet} exceeds RDP range")
            facet_checks += 1

    format_checks = 0
    alpha_checks = 0
    for runtime_name, fmt in manifest["formats"].items():
        png = ROOT / "output/title_screen/n64/animation" / runtime_name.replace(
            ".sprite", ".png")
        if not png.is_file():
            raise AssertionError(f"missing packaged source for {runtime_name}")
        image = Image.open(png).convert("RGBA")
        alpha_values = set(image.getchannel("A").getdata())
        if not alpha_values.issubset({0, 255}):
            raise AssertionError(f"non-binary transparency in {runtime_name}")
        colors = image.getcolors(maxcolors=17)
        if fmt == "CI4" and colors is None:
            raise AssertionError(f"CI4 asset exceeds 16 colors: {runtime_name}")
        format_checks += 1
        alpha_checks += 1

    object_checks = 0
    background_checks = 0
    for frame in range(frame_count):
        record = records_offset + frame * record_size
        object_count = data[record + 2]
        object_offset = u32(data, record + 10)
        if data[record] & (1 << 3):
            background_checks += 1
        for object_index in range(object_count):
            offset = object_offset + object_index * object_size
            opcode, asset = data[offset], data[offset + 1]
            draw_x, draw_y = i16(data, offset + 8), i16(data, offset + 10)
            name = asset_name(asset, manifest)
            position = expected_position(asset, manifest)
            if opcode not in (1, 3) or name is None or position is None:
                # Facet commands have no sprite placement and are audited above.
                if opcode == 2:
                    continue
                raise AssertionError(f"invalid sprite asset {asset} at frame {frame}")
            if [draw_x, draw_y] != position:
                raise AssertionError(
                    f"sprite placement mismatch frame={frame} asset={asset}")
            image = Image.open(
                ROOT / "output/title_screen/n64/animation" /
                name.replace(".sprite", ".png")
            )
            if draw_x >= WIDTH or draw_y >= HEIGHT or \
                    draw_x + image.width <= 0 or draw_y + image.height <= 0:
                raise AssertionError(
                    f"sprite is fully clipped frame={frame} asset={asset}")
            object_checks += 1

    return {
        "status": "PASS",
        "txct_bytes": len(data),
        "frames_decoded": frame_count,
        "native_quad_coverage_checks": quad_checks,
        "native_facet_coverage_checks": facet_checks,
        "sprite_placement_checks": object_checks,
        "sprite_format_checks": format_checks,
        "binary_alpha_checks": alpha_checks,
        "settled_background_frames": background_checks,
        "scissor": [0, 0, WIDTH, HEIGHT],
        "render_state": {
            "sprites": "alpha_compare=1; TLUT=CI4/CI8 or NONE; texture combiner",
            "polygons": "alpha_compare=0; TLUT=NONE; flat combiner",
            "ordering": "background/clear, quad, then TXCT object stream",
        },
    }


if __name__ == "__main__":
    try:
        print(json.dumps(audit(), indent=2))
    except (AssertionError, OSError, ValueError) as error:
        print(f"status FAIL: {error}", file=sys.stderr)
        raise SystemExit(1)
