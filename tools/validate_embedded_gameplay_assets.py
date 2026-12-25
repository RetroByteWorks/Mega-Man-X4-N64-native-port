#!/usr/bin/env python3
"""Validate the Zero saber assets embedded in a DFS or N64 ROM."""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path


GROUP_COUNTS = {
    "animation_58": 18,
    "animation_59": 17,
    "animation_5a": 19,
    "animation_5b": 10,
    "animation_5c": 10,
    "weapon_70": 10,
    "weapon_71": 12,
    "weapon_72": 13,
    "weapon_73": 9,
    "weapon_74": 9,
}

def expected_paths() -> set[str]:
    return {
        f"Zero/saber/{group}/step_{step:02d}.sprite"
        for group, count in GROUP_COUNTS.items()
        for step in range(count)
    }


def parse_dumpdfs(output: str) -> set[str]:
    """Parse dumpdfs' two-space-indented directory listing."""

    paths: set[str] = set()
    stack: list[str] = []
    for line in output.splitlines():
        if not line.strip():
            continue
        indent = len(line) - len(line.lstrip(" "))
        level = indent // 2
        stack = stack[:level]
        entry = line.strip()
        if entry.endswith("/"):
            stack.append(entry[:-1])
            continue
        # dumpdfs separates the file name and size with whitespace.  Filenames
        # in the required runtime paths contain no spaces, but split only on a
        # run of whitespace to avoid depending on a fixed size-column width.
        name = re.split(r"\s{2,}", entry, maxsplit=1)[0]
        paths.add("/".join(stack + [name]))
    return paths


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--dumpdfs", type=Path, default=Path("/opt/libdragon/bin/dumpdfs"))
    args = parser.parse_args()

    result = subprocess.run(
        [str(args.dumpdfs), "-l", str(args.rom)],
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        print(result.stderr.strip() or "dumpdfs failed", file=sys.stderr)
        return result.returncode or 1

    expected = expected_paths()
    actual = parse_dumpdfs(result.stdout)
    embedded_zero_saber = {path for path in actual if path.startswith("Zero/saber/")}
    embedded_enemy_runtime = {path for path in actual if path.startswith("enemies/")}
    missing = sorted(expected - actual)
    unexpected = sorted(embedded_zero_saber - expected)
    if missing or unexpected or embedded_enemy_runtime:
        if missing:
            print("Missing required embedded paths:")
            print("\n".join(f"  {path}" for path in missing))
        if unexpected:
            print("Unexpected Zero saber paths:")
            print("\n".join(f"  {path}" for path in unexpected))
        if embedded_enemy_runtime:
            print("Unexpected enemy runtime paths in pre-enemy baseline:")
            print("\n".join(f"  {path}" for path in sorted(embedded_enemy_runtime)))
        return 1

    print(
        "Embedded Zero saber assets: "
        f"{len(embedded_zero_saber)}/127 exact paths; "
        "0x5B=10, 0x5C=10, 0x73=9, 0x74=9, previous=89"
    )
    print("Embedded enemy runtime assets: 0 (pre-enemy baseline)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
