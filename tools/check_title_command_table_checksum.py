#!/usr/bin/env python3
"""Check TXCT payload CRC against the runtime source and build metadata."""

from __future__ import annotations

import argparse
import json
import re
import struct
import zlib
from pathlib import Path


CRC_DEFINE = re.compile(
    r"^#define\s+TITLE_APPROVED_PAYLOAD_CRC32\s+0x([0-9A-Fa-f]+)u\s*$",
    re.MULTILINE,
)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--table", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    args = parser.parse_args()

    table = args.table.read_bytes()
    if len(table) < 52 or table[:4] != b"TXCT":
        raise SystemExit(f"TXCT checksum check failed: invalid table {args.table}")

    expected_match = CRC_DEFINE.search(args.source.read_text(encoding="utf-8"))
    if not expected_match:
        raise SystemExit("TXCT checksum check failed: runtime CRC define missing")
    runtime_crc = int(expected_match.group(1), 16)
    payload_crc = zlib.crc32(table[52:]) & 0xFFFFFFFF
    header_crc = struct.unpack_from(">I", table, 48)[0]
    manifest_crc = int(json.loads(args.manifest.read_text())["payload_crc32"], 16)
    frame_count, input_ready = struct.unpack_from(">HH", table, 12)

    if payload_crc != header_crc or payload_crc != manifest_crc or payload_crc != runtime_crc:
        raise SystemExit(
            "TXCT checksum check failed: "
            f"payload=0x{payload_crc:08X} header=0x{header_crc:08X} "
            f"manifest=0x{manifest_crc:08X} runtime=0x{runtime_crc:08X}"
        )
    if (frame_count, input_ready) != (960, 959):
        raise SystemExit(
            "TXCT checksum check failed: "
            f"expected frame_count/input_ready=960/959, got {frame_count}/{input_ready}"
        )

    print(
        "TXCT checksum check: PASS "
        f"frames={frame_count} input_ready={input_ready} "
        f"payload_crc32=0x{payload_crc:08X}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
