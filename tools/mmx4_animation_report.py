#!/usr/bin/env python3
"""Extract frame/object lifetimes from TXCT or a simple frame JSON file."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mmx4dev.timing import object_lifetimes  # noqa: E402


def txct_objects(path: Path) -> tuple[list[set[str]], dict[str, object]]:
    data = path.read_bytes()
    if data[:4] != b"TXCT":
        raise ValueError(f"not a TXCT file: {path}")
    u16 = lambda offset: struct.unpack_from(">H", data, offset)[0]
    u32 = lambda offset: struct.unpack_from(">I", data, offset)[0]
    frame_count, record_size = u16(12), u16(16)
    object_size = u16(18)
    records_offset, objects_offset = u32(28), u32(32)
    frames: list[set[str]] = []
    command_counts: list[int] = []
    for frame in range(frame_count):
        record = records_offset + frame * record_size
        count, object_offset = data[record + 2], u32(record + 10)
        command_counts.append(count)
        identifiers = set()
        for index in range(count):
            offset = object_offset + index * object_size
            opcode, asset = data[offset], data[offset + 1]
            identifiers.add(f"opcode{opcode}:asset{asset}")
        frames.append(identifiers)
    return frames, {"format": "TXCT", "frames": frame_count,
                    "records_offset": records_offset, "objects_offset": objects_offset,
                    "command_counts": command_counts}


def json_objects(path: Path) -> tuple[list[set[str]], dict[str, object]]:
    value = json.loads(path.read_text(encoding="utf-8"))
    if isinstance(value, dict):
        value = value.get("frames")
    if not isinstance(value, list):
        raise ValueError("frame JSON must be a list or an object with a frames list")
    frames = []
    for frame in value:
        if isinstance(frame, dict):
            objects = frame.get("objects", [])
        else:
            objects = frame
        frames.append({str(item) for item in objects})
    return frames, {"format": "frame-json", "frames": len(frames)}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Report reusable animation object lifetimes")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--txct", type=Path)
    group.add_argument("--frames-json", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        frames, metadata = (txct_objects(args.txct) if args.txct else
                            json_objects(args.frames_json))
        lifetimes = object_lifetimes(frames)
        report = {"status": "PASS", "source": str(args.txct or args.frames_json),
                  "metadata": metadata,
                  "lifetimes": [lifetime.__dict__ | {"frame_count": lifetime.frame_count}
                                for lifetime in lifetimes]}
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({"status": "PASS", "frames": len(frames),
                          "lifetimes": len(lifetimes)}, indent=2))
        return 0
    except (OSError, ValueError, struct.error, json.JSONDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

