#!/usr/bin/env python3
"""Convert the approved title command table to the native runtime format.

The JSON is the source of truth.  This tool does not create a new runtime
schedule: it serializes each approved record and resolves its source-anchor
coordinates to the cropped sprite positions recorded by the title asset
manifest.  Facet vertex updates are materialized once in the binary so the
N64 display loop only reads commands and emits RDP primitives.
"""

from __future__ import annotations

import argparse
import copy
import json
import struct
import zlib
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_JSON = ROOT / "references/title_command_audit/ps1_title_frame_commands_continuous_x.json"
DEFAULT_MANIFEST = ROOT / "output/title_screen/n64/animation/title_animation_manifest.json"
DEFAULT_OUTPUT = ROOT / "filesystem/title/title_command_table.bin"

HEADER_SIZE = 52
RECORD_SIZE = 24
OBJECT_SIZE = 16
QUAD_SIZE = 20
FACET_POINT_COUNT = 18
FACET_COUNT = 9

FLAG_QUAD = 1 << 0
FLAG_FILTER = 1 << 1
FLAG_PALETTE_SHADOW = 1 << 2
FLAG_SETTLED_BACKGROUND = 1 << 3
FLAG_FACETS = 1 << 4
FLAG_BLACK_CLEAR = 1 << 5
FLAG_START_READY = 1 << 6

OP_SPRITE = 1
OP_FACETS = 2
OP_PROMPT = 3

ASSET_SETTLED = 0
ASSET_MEGAMAN = 1
ASSET_LOGO_BASE = 2
ASSET_PALETTE_BASE = 10
ASSET_FOUR = 24
ASSET_X_LEFT_BASE = 25
ASSET_X_RIGHT_BASE = 40
ASSET_SPARKLE_BASE = 55
ASSET_PROMPT = 63
ASSET_X_FACE = 65
ASSET_X_FLASH_FACE = 66

PALETTE_NONE = 0
PALETTE_SETTLED = 1
PALETTE_WHITE_SOURCE = 2
PALETTE_SP_ARC_30 = 3
PALETTE_WORD = 4

FACET_INITIAL = [
    [-154, -297], [319, -297], [429, -297], [869, -297],
    [-77, -187], [176, -220], [473, -242], [-605, 649],
    [-220, 605], [-154, 649], [132, 572], [396, 572],
    [-11, 649], [473, 649], [11, 154], [231, -33],
    [275, 154], [77, 308],
]
FACET_TARGET = [
    [169, 26], [212, 26], [222, 26], [262, 26],
    [176, 36], [199, 33], [229, 31], [128, 112],
    [163, 108], [169, 112], [195, 105], [219, 105],
    [182, 112], [226, 112], [184, 67], [204, 50],
    [208, 67], [190, 81],
]
FACET_TOPOLOGY = [
    [0, 1, 5, 4], [2, 3, 6, 6], [4, 5, 15, 14],
    [6, 3, 16, 15], [7, 8, 9, 9], [10, 11, 13, 12],
    [17, 16, 11, 10], [14, 15, 16, 17], [14, 17, 8, 7],
]
X_PALETTE = [
    0x8000, 0x8442, 0x8C84, 0x94C6, 0x9908, 0xA16B, 0xA9AD,
    0xADEF, 0xB631, 0xBE73, 0xC6D6, 0xCB18, 0xD35A, 0xDB9C,
    0xE3FF,
]

# The approved source ends the facet stream before sparkle_transition.  The
# point table retains all 61 materialized states for deterministic inspection,
# but no extra facet records are synthesized here.  The verified outline ramp
# still has one final six-update E3FF phase after DB9C.
FINAL_OUTLINE_EXTENSION_FRAMES = 6


def parse_word(value: object) -> int | None:
    if value is None:
        return None
    if isinstance(value, dict):
        return None
    if isinstance(value, int):
        return value
    return int(str(value), 16)


def cdiv(value: int, divisor: int) -> int:
    """C99 integer division (Python's // rounds negative values down)."""
    return value // divisor if value >= 0 else -((-value) // divisor)


ANGLE_RATIO_TABLE = [0x00000, 0x01936, 0x04DA8, 0x088D5, 0x0D218,
                     0x137EF, 0x1DEF1, 0x34BEB, 0xA2736, 0xFFFFFFFF]


def angle_from_delta(dx: int, dy: int) -> int:
    x_sign = 1 if dx < 0 else -1
    if dx < 0:
        dx = -dx
    y_sign = -1 if dy < 0 else 1
    if dy < 0:
        dy = -dy
    if (dy >> 16) != 0:
        ratio = cdiv(dx, dy >> 16)
        if ratio < 0x10000:
            angle_index = 4
            while angle_index > 0 and ANGLE_RATIO_TABLE[angle_index] > ratio:
                angle_index -= 1
        else:
            angle_index = 5
            while angle_index < 9 and ANGLE_RATIO_TABLE[angle_index] < ratio:
                angle_index += 1
            angle_index -= 1
    else:
        angle_index = 8
    if y_sign < 0:
        if x_sign > 0:
            return 0 if angle_index == 8 else 0x18 + angle_index
        return 0x18 - angle_index
    return angle_index + 8 if x_sign <= 0 else 8 - angle_index


def build_facet_points(update_count: int = 60) -> list[list[list[int]]]:
    points = [[x << 16, y << 16] for x, y in FACET_INITIAL]
    previous_angle = [0] * FACET_POINT_COUNT
    snapped = [0] * FACET_POINT_COUNT
    settled = 1
    result = [[[x, y] for x, y in FACET_INITIAL]]
    for update in range(1, update_count + 1):
        timer = update_count - update + 1
        for point in range(FACET_POINT_COUNT):
            dx = points[point][0] - (FACET_TARGET[point][0] << 16)
            dy = points[point][1] - (FACET_TARGET[point][1] << 16)
            angle = angle_from_delta(dx, dy)
            if (((previous_angle[point] ^ angle) & 0x10) or snapped[point]) and not settled:
                points[point] = [FACET_TARGET[point][0] << 16,
                                 FACET_TARGET[point][1] << 16]
                snapped[point] = 1
            else:
                points[point][0] -= cdiv(dx, timer)
                points[point][1] -= cdiv(dy, timer)
                snapped[point] = 0
                if point == FACET_POINT_COUNT - 1:
                    settled = 0
            previous_angle[point] = angle
        result.append([[value[0] >> 16, value[1] >> 16] for value in points])
    return result


def sparkle_asset_index(frame_value: int) -> int:
    # The packaged sparkle images are the source frames 0x12..0x19 directly.
    # Durations belong to the command schedule, not to a second asset remap.
    return max(0, min(frame_value - 0x12, 7))


def source_frame(value: object) -> int:
    return parse_word(value) if isinstance(value, str) and value.startswith("0x") else int(value or 0)


def palette_descriptor(value: object) -> tuple[int, int]:
    if value is None:
        return PALETTE_NONE, 0
    text = str(value)
    if text == "settled":
        return PALETTE_SETTLED, 0
    if text == "white_source":
        return PALETTE_WHITE_SOURCE, 0
    if text.startswith("SP_ARC_30["):
        return PALETTE_SP_ARC_30, int(text.split("[")[1].split("]")[0])
    return PALETTE_WORD, int(text, 16)


def resolve_object(obj: dict, manifest: dict, facet_index: int) -> tuple[bytes, dict]:
    kind = obj["kind"]
    frame = source_frame(obj.get("frame"))
    name = obj.get("name")
    palette_kind, palette_value = palette_descriptor(obj.get("palette"))
    source_x = int(obj.get("x", 0) or 0)
    source_y = int(obj.get("y", 0) or 0)
    order = int(obj.get("order", 0xFF))
    layout = manifest["layout"]

    if kind == "facet_group":
        return (struct.pack(">BBBBhhhhHH", OP_FACETS, 0, PALETTE_WORD, order,
                            0, 0, 0, 0, 0x7FFF, facet_index),
                {"op": OP_FACETS, "source_x": 0, "source_y": 0,
                 "draw_x": 0, "draw_y": 0, "palette_kind": PALETTE_WORD,
                 "palette_value": 0x7FFF, "order": order,
                 "source_frame": 0, "facet_index": facet_index})

    if kind == "prompt":
        asset = ASSET_PROMPT
        draw_x, draw_y = layout["prompt_position"]
        opcode = OP_PROMPT
    elif name == "MEGAMAN":
        asset = ASSET_MEGAMAN
        draw_x, draw_y = 0, 0
        opcode = OP_SPRITE
    elif name == "number_4":
        asset = ASSET_FOUR
        draw_x, draw_y = layout["x4_four_position"]
        opcode = OP_SPRITE
    elif name == "X_face":
        asset = ASSET_X_FACE
        draw_x, draw_y = layout["x4_face_position"]
        opcode = OP_SPRITE
    elif name == "X_flash_face":
        asset = ASSET_X_FLASH_FACE
        draw_x, draw_y = layout["x4_flash_face_position"]
        opcode = OP_SPRITE
    elif name == "X_left_source_half":
        asset = ASSET_X_LEFT_BASE + (X_PALETTE.index(palette_value)
                                     if palette_kind == PALETTE_WORD else 0)
        draw_x, draw_y = layout["x4_outline_left_positions"][0]
        opcode = OP_SPRITE
    elif name == "X_right_source_half":
        asset = ASSET_X_RIGHT_BASE + (X_PALETTE.index(palette_value)
                                      if palette_kind == PALETTE_WORD else 0)
        draw_x, draw_y = layout["x4_outline_right_positions"][0]
        opcode = OP_SPRITE
    elif name == "sparkle":
        index = sparkle_asset_index(frame)
        asset = ASSET_SPARKLE_BASE + index
        draw_x, draw_y = layout["sparkle_positions"][index]
        opcode = OP_SPRITE
    elif frame == 0 and palette_kind == PALETTE_SETTLED:
        asset = ASSET_SETTLED
        draw_x, draw_y = 0, 0
        opcode = OP_SPRITE
    elif frame == 17 and palette_kind == PALETTE_SP_ARC_30:
        asset = ASSET_PALETTE_BASE + min(palette_value // 2, 13)
        draw_x, draw_y = layout["palette_phase_positions"][min(palette_value // 2, 13)]
        opcode = OP_SPRITE
    elif 10 <= frame <= 17:
        asset = ASSET_LOGO_BASE + frame - 10
        index = frame - 10
        draw_x, draw_y = layout["logo_phase_positions"][index]
        opcode = OP_SPRITE
    else:
        raise ValueError(f"unsupported approved title object: {obj}")

    data = struct.pack(">BBBBhhhhHH", opcode, asset, palette_kind, order,
                       source_x, source_y, draw_x, draw_y,
                       palette_value, frame)
    return data, {"op": opcode, "asset": asset, "source_x": source_x,
                  "source_y": source_y, "draw_x": draw_x, "draw_y": draw_y,
                  "palette_kind": palette_kind, "palette_value": palette_value,
                  "order": order, "source_frame": frame}


def apply_targeted_corrections(table: dict) -> dict:
    """Return the approved table with only the audited omissions repaired."""
    if "targeted_corrections" in table:
        return table
    corrected = copy.deepcopy(table)
    source_records = corrected["records"]

    # Keep the MEGAMAN opening sequence and the archived sparkle_transition
    # composition sourced from the reference.  Apply only the measured object
    # lifetime boundary: do not extend the facet opcode into frames 248..253.

    # The source-derived frame-1 X4 artwork is packaged as separate colored
    # X-face sprite.  Insert it below number 4 and the animated outline halves
    # during the black-X hold and outline palette ramp.  This restores the
    # colored face without duplicating the independently drawn number 4.
    for frame, row in enumerate(source_records):
        if frame < 249 or row.get("phase") not in (
                "final_x_emblem_flash", "sparkle_transition",
                "x4_initial_hold", "x4_palette_ramp"):
            continue
        if any(obj.get("name") == "X_face" for obj in row["objects"]):
            continue
        for obj in row["objects"][1:]:
            if obj.get("kind") == "sprite" and obj.get("order", 0) > 0:
                obj["order"] += 1
        row["objects"] = [row["objects"][0], {
            "kind": "sprite",
            "name": "X_face",
            "frame": 1,
            "order": 1,
        }] + row["objects"][1:]

    # The white flash survives for one ring update.  The source's colored X
    # face begins on the next update (PS1 n606 / command 249).
    row = source_records[248]
    if not any(obj.get("name") == "X_flash_face" for obj in row["objects"]):
        for obj in row["objects"][2:]:
            if obj.get("kind") == "sprite" and obj.get("order", 0) > 1:
                obj["order"] += 1
        row["objects"].insert(2, {
            "kind": "sprite",
            "name": "X_flash_face",
            "frame": 1,
            "order": 2,
        })

    # Match the observed PS1 flash/ring lifetime using the extracted sprite
    # phases.  No sparkle command remains once the settled logo appears.
    for frame, row in enumerate(source_records):
        sparkle = next((obj for obj in row["objects"]
                        if obj.get("name") == "sparkle"), None)
        if frame == 247:
            row["objects"].append({
                "kind": "sprite", "name": "sparkle", "frame": "0x15",
                "order": 7,
            })
        elif 248 <= frame <= 252 and sparkle is not None:
            sparkle["frame"] = {
                248: "0x16", 249: "0x17", 250: "0x17",
                251: "0x18", 252: "0x19",
            }[frame]
        elif frame >= 253 and sparkle is not None:
            row["objects"].remove(sparkle)

    # Keep the approved six-update cadence and append the missing final
    # outline phase before the settled-menu records.  The prior ramp already
    # ends with DB9C, so this adds E3FF without replacing a valid phase.
    last_ramp = copy.deepcopy(source_records[353])
    for obj in last_ramp["objects"]:
        if obj.get("name") in ("X_left_source_half", "X_right_source_half"):
            obj["palette"] = "0xE3FF"
    last_ramp["phase"] = "x4_palette_final_endpoint"
    last_ramp["palette_shadow"] = "0xE3FF"
    last_ramp["state_transition"] = "X_palette_final_E3FF_6_updates"
    last_ramp["recording_reference_frame"] = 710
    extension = []
    for offset in range(FINAL_OUTLINE_EXTENSION_FRAMES):
        row = copy.deepcopy(last_ramp)
        row["frame"] = 354 + offset
        row["recording_reference_frame"] = 711 + offset
        extension.append(row)
    corrected["records"] = source_records[:354] + extension + source_records[354:]
    for frame, row in enumerate(corrected["records"]):
        row["frame"] = frame
    corrected["frame_count"] = len(corrected["records"])
    corrected["input_ready_frame"] = len(corrected["records"]) - 1
    corrected["targeted_corrections"] = {
        "opening_megaman_records_unchanged": [0, 192],
        "facet_convergence_command_frames": [193, 247],
        "sparkle_transition_command_frames": [247, 252],
        "facet_extension_removed": [248, 253],
        "colored_x_face_command_frames": [249, 359],
        "white_x_flash_face_command_frames": [248, 248],
        "sparkle_command_frames": [247, 252],
        "sparkle_asset_schedule": {
            "247": "0x15", "248": "0x16", "249": "0x17",
            "250": "0x17", "251": "0x18", "252": "0x19",
        },
        "outline_final_endpoint_command_frames": [354, 359],
        "outline_final_endpoint": "0xE3FF",
        "outline_final_endpoint_updates": 6,
    }
    return corrected


def build_table(table: dict, manifest: dict) -> tuple[bytes, dict]:
    table = apply_targeted_corrections(table)
    records = table["records"]
    phases = {value: index for index, value in enumerate(sorted({r["phase"] for r in records}))}
    state_names = sorted({r.get("state_transition") or "" for r in records})
    states = {value: index for index, value in enumerate(state_names)}
    facet_points = build_facet_points()
    objects = bytearray()
    record_bytes = bytearray()
    quads = bytearray()
    quad_indices: dict[tuple, int] = {}
    facet_cursor = 0
    object_rows = []

    for row in records:
        flags = 0
        if row["background"][2]:
            flags |= FLAG_SETTLED_BACKGROUND
        if row.get("start_ready"):
            flags |= FLAG_START_READY
        if row.get("black_clear", not row["background"][2]):
            flags |= FLAG_BLACK_CLEAR
        filter_word = parse_word(row.get("filter_word"))
        palette_shadow = parse_word(row.get("palette_shadow"))
        if filter_word is not None:
            flags |= FLAG_FILTER
        if palette_shadow is not None:
            flags |= FLAG_PALETTE_SHADOW

        quad_index = 0xFF
        if row.get("quad") is not None:
            quad = row["quad"]
            key = (parse_word(quad["color"]), tuple(tuple(p) for p in quad["vertices"]))
            if key not in quad_indices:
                quad_indices[key] = len(quad_indices)
                color, vertices = key
                quads.extend(struct.pack(">HHhhhhhhhh", color, 0,
                                         *(coord for point in vertices for coord in point)))
            quad_index = quad_indices[key]
            flags |= FLAG_QUAD

        record_objects = bytearray()
        facet_index_for_row = 0xFF
        for obj in row["objects"]:
            if obj["kind"] == "facet_group":
                facet_index_for_row = facet_cursor
                flags |= FLAG_FACETS
                facet_cursor += 1
            encoded, decoded = resolve_object(obj, manifest, facet_index_for_row)
            record_objects.extend(encoded)
            object_rows.append(decoded)
        object_offset = HEADER_SIZE + RECORD_SIZE * len(records) + len(objects)
        objects.extend(record_objects)
        record_bytes.extend(struct.pack(">BBBBBBHHIHHBBBBBB",
                                        flags, phases[row["phase"]], len(row["objects"]),
                                        quad_index, facet_index_for_row, 0,
                                        filter_word if filter_word is not None else 0xFFFF,
                                        palette_shadow if palette_shadow is not None else 0xFFFF,
                                        object_offset, row.get("recording_reference_frame", 0xFFFF),
                                        states[row.get("state_transition") or ""], 0,
                                        1 if row.get("start_ready") else 0,
                                        1 if row.get("black_clear", not row["background"][2]) else 0,
                                        row["background"][0], row["background"][1], row["background"][2]))

    topology = bytearray()
    for facet in FACET_TOPOLOGY:
        topology.extend(struct.pack(">BBBBH", *facet, 0x7FFF))
    points = bytearray()
    for frame in facet_points:
        for x, y in frame:
            points.extend(struct.pack(">hh", x, y))

    records_offset = HEADER_SIZE
    objects_offset = records_offset + len(record_bytes)
    quads_offset = objects_offset + len(objects)
    topology_offset = quads_offset + len(quads)
    points_offset = topology_offset + len(topology)
    payload = bytes(record_bytes + objects + quads + topology + points)
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    header = struct.pack(">4sHHHHHHHHHHHHIIIIII",
                         b"TXCT", 1, HEADER_SIZE, table["fps"], 0,
                         len(records), table["input_ready_frame"], RECORD_SIZE,
                         OBJECT_SIZE, len(quads) // QUAD_SIZE, len(facet_points),
                         FACET_POINT_COUNT, FACET_COUNT,
                         records_offset, objects_offset, quads_offset,
                         topology_offset, points_offset, crc)
    assert len(header) == HEADER_SIZE
    metadata = {
        "format": "TXCT v1",
        "frame_count": len(records),
        "input_ready_frame": table["input_ready_frame"],
        "fps": table["fps"],
        "bytes": len(header) + len(payload),
        "payload_crc32": f"0x{crc:08X}",
        "record_size": RECORD_SIZE,
        "object_size": OBJECT_SIZE,
        "quad_count": len(quads) // QUAD_SIZE,
        "facet_frame_count": len(facet_points),
        "facet_records": facet_cursor,
        "phase_ids": phases,
        "state_ids": states,
        "provenance": "references/title_command_audit/ps1_title_frame_commands_continuous_x.json",
        "native_coordinate_conversion": "output/title_screen/n64/animation/title_animation_manifest.json",
        "targeted_corrections": table["targeted_corrections"],
    }
    return header + payload, metadata


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--table", type=Path, default=DEFAULT_JSON)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--metadata", type=Path)
    args = parser.parse_args()
    table = json.loads(args.table.read_text())
    manifest = json.loads(args.manifest.read_text())
    blob, metadata = build_table(table, manifest)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(blob)
    if args.metadata:
        args.metadata.parent.mkdir(parents=True, exist_ok=True)
        args.metadata.write_text(json.dumps(metadata, indent=2) + "\n")
    print(json.dumps(metadata, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
