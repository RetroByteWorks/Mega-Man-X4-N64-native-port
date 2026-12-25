#!/usr/bin/env python3
"""Parse key=value ISViewer/debug lines into a machine-readable report."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys


KEY_VALUE = re.compile(r"(?P<key>[A-Za-z_][A-Za-z0-9_]*)=(?P<value>[^\s]+)")
FRAME = re.compile(r"(?:command_frame|frame)=(?P<frame>\d+)")


def parse_value(value: str) -> object:
    if value.startswith("(") and value.endswith(")"):
        return value
    try:
        return int(value, 0)
    except ValueError:
        return value


def parse_line(line: str, number: int) -> dict[str, object] | None:
    if not any(tag in line for tag in ("title:", "titledbg:", "stage:",
                                       "startup:", "diagnostic")):
        return None
    fields = {match.group("key"): parse_value(match.group("value"))
              for match in KEY_VALUE.finditer(line)}
    if not fields and "ERROR" not in line and "failed" not in line.lower():
        return None
    frame = FRAME.search(line)
    return {"line": number, "text": line.rstrip("\n"),
            "command_frame": int(frame.group("frame")) if frame else None,
            "fields": fields}


def report(lines: list[str]) -> dict[str, object]:
    events = [event for number, line in enumerate(lines, 1)
              if (event := parse_line(line, number)) is not None]
    frames = sorted({event["command_frame"] for event in events
                     if event["command_frame"] is not None})
    errors = [event for event in events
              if "ERROR" in str(event["text"]) or "failed" in str(event["text"]).lower()]
    checksums = [event for event in events if "crc32" in str(event["text"]).lower()]
    return {"status": "PASS", "line_count": len(lines), "event_count": len(events),
            "command_frames": frames, "errors": errors, "checksum_events": checksums,
            "events": events}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Parse an ISViewer/debug capture")
    parser.add_argument("input", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        result = report(args.input.read_text(encoding="utf-8", errors="replace").splitlines(True))
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({"status": "PASS", "events": result["event_count"],
                          "frames": len(result["command_frames"]),
                          "errors": len(result["errors"])}, indent=2))
        return 0
    except OSError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

