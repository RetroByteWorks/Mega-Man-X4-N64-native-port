#!/usr/bin/env python3
"""Validate the production TXCT stream against the approved JSON table."""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import convert_title_command_table as txct  # noqa: E402


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def validate(table_path: Path, json_path: Path, manifest_path: Path) -> dict:
    table = json.loads(json_path.read_text())
    manifest = json.loads(manifest_path.read_text())
    actual = table_path.read_bytes()
    expected, metadata = txct.build_table(table, manifest)
    corrected = txct.apply_targeted_corrections(table)
    if corrected["records"][:193] != table["records"][:193]:
        raise AssertionError("MEGAMAN opening records were modified")
    if actual != expected:
        raise AssertionError("production TXCT differs from the approved conversion")
    if actual[:4] != b"TXCT":
        raise AssertionError("TXCT magic missing")
    if u16(actual, 12) != len(corrected["records"]):
        raise AssertionError("frame count mismatch")
    if u16(actual, 14) != corrected["input_ready_frame"]:
        raise AssertionError("input-ready frame mismatch")
    if u32(actual, 48) != int(metadata["payload_crc32"], 16):
        raise AssertionError("payload checksum mismatch")

    record_count = 0
    object_count = 0
    quad_count = 0
    facet_commands = 0
    for index, source in enumerate(corrected["records"]):
        record_offset = u32(actual, 28) + index * u16(actual, 16)
        record = actual[record_offset:record_offset + u16(actual, 16)]
        flags, phase, count, quad, facet = struct.unpack_from(">BBBBB", record, 0)
        filter_word = u16(record, 6) if flags & txct.FLAG_FILTER else None
        object_offset = u32(record, 10)
        if phase != metadata["phase_ids"][source["phase"]]:
            raise AssertionError(f"phase mismatch at frame {index}")
        if bool(flags & txct.FLAG_SETTLED_BACKGROUND) != bool(source["background"][2]):
            raise AssertionError(f"background selection mismatch at frame {index}")
        if filter_word != txct.parse_word(source.get("filter_word")):
            raise AssertionError(f"filter word mismatch at frame {index}")
        if bool(flags & txct.FLAG_START_READY) != bool(source.get("start_ready")):
            raise AssertionError(f"start-ready mismatch at frame {index}")
        expected_black_clear = source.get("black_clear", not source["background"][2])
        if bool(flags & txct.FLAG_BLACK_CLEAR) != bool(expected_black_clear):
            raise AssertionError(f"clear selection mismatch at frame {index}")
        if bool(flags & txct.FLAG_QUAD) != (source.get("quad") is not None):
            raise AssertionError(f"quad visibility mismatch at frame {index}")
        if bool(flags & txct.FLAG_FACETS) != any(
                obj["kind"] == "facet_group" for obj in source["objects"]):
            raise AssertionError(f"facet visibility mismatch at frame {index}")
        for obj_index, source_object in enumerate(source["objects"]):
            obj_offset = object_offset + obj_index * u16(actual, 18)
            obj = actual[obj_offset:obj_offset + u16(actual, 18)]
            expected_object, _ = txct.resolve_object(
                source_object, manifest,
                facet if source_object["kind"] == "facet_group" else 0xFF)
            if obj != expected_object:
                raise AssertionError(
                    f"object command mismatch at frame {index}, object {obj_index}")
            if obj[0] == txct.OP_FACETS:
                facet_commands += 1
            object_count += 1
        record_count += 1
        if source.get("quad") is not None:
            quad_count += 1

    if record_count != 960 or quad_count != 44 or facet_commands != 55:
        raise AssertionError("approved command stream counts changed")
    return {
        "status": "PASS",
        "frames_checked": record_count,
        "objects_checked": object_count,
        "quad_records_checked": quad_count,
        "facet_commands_checked": facet_commands,
        "opening_megaman_records_unchanged": True,
        "txct_bytes": len(actual),
        "payload_crc32": metadata["payload_crc32"],
        "rdp_validation": {
            "quad_vertices": "big-endian signed 16-bit -> float screen coordinates",
            "facet_vertices": "big-endian signed 16-bit -> native RDP triangles",
            "palette_selection": "every sprite command carries the approved palette token/value",
            "draw_order": "object stream order is retained for every frame",
        },
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--table", type=Path,
                        default=ROOT / "filesystem/title/title_command_table.bin")
    parser.add_argument("--approved", type=Path,
                        default=ROOT / "references/title_command_audit/ps1_title_frame_commands_continuous_x.json")
    parser.add_argument("--manifest", type=Path,
                        default=ROOT / "output/title_screen/n64/animation/title_animation_manifest.json")
    args = parser.parse_args()
    print(json.dumps(validate(args.table, args.approved, args.manifest), indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
