#!/usr/bin/env python3
"""Batch convert animation PNGs to libdragon .sprite files with mksprite."""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def natural_key(path: Path) -> list[object]:
    """Sort names numerically (frame 2 before frame 10)."""
    return [int(part) if part.isdigit() else part.casefold()
            for part in re.split(r"(\d+)", path.name)]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Convert PNG animation frames to libdragon .sprite files."
    )
    parser.add_argument(
        "folders", nargs="+",
        help="animation folders relative to --input-root (for example X/idle)",
    )
    parser.add_argument("--input-root", type=Path, default=Path("assets"),
                        help="root containing character folders (default: assets)")
    parser.add_argument("--output-root", type=Path, default=Path("filesystem"),
                        help="destination root (default: filesystem)")
    parser.add_argument("--mksprite", default=os.environ.get("MKSPRITE", "mksprite"),
                        help="mksprite executable (default: mksprite or $MKSPRITE)")
    parser.add_argument("--dry-run", action="store_true",
                        help="list planned conversions without writing files")
    parser.add_argument("--overwrite", action="store_true",
                        help="replace existing .sprite files")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    input_root = args.input_root.resolve()
    output_root = args.output_root.resolve()
    plans: list[tuple[Path, Path]] = []

    for folder_arg in args.folders:
        folder = Path(folder_arg)
        if folder.is_absolute():
            try:
                relative = folder.resolve().relative_to(input_root)
            except ValueError:
                print(f"error: {folder} is outside input root {input_root}", file=sys.stderr)
                return 2
            source_dir = folder.resolve()
        else:
            relative = folder
            source_dir = (input_root / relative).resolve()
            try:
                source_dir.relative_to(input_root)
            except ValueError:
                print(f"error: folder escapes input root: {folder}", file=sys.stderr)
                return 2

        if not source_dir.is_dir():
            print(f"error: input folder does not exist: {source_dir}", file=sys.stderr)
            return 2
        frames = sorted((p for p in source_dir.iterdir()
                         if p.is_file() and p.suffix.casefold() == ".png"), key=natural_key)
        if not frames:
            print(f"error: no PNG frames found in {source_dir}", file=sys.stderr)
            return 2
        destination_dir = output_root / relative
        plans.extend((frame, destination_dir / f"{frame.stem}.sprite") for frame in frames)

    if args.dry_run:
        for source, destination in plans:
            suffix = " (exists; would skip)" if destination.exists() and not args.overwrite else ""
            print(f"{source} -> {destination}{suffix}")
        print(f"Dry run: {len(plans)} frame(s) found.")
        return 0

    try:
        executable = shutil.which(args.mksprite) if os.sep not in args.mksprite else args.mksprite
        if not executable:
            raise FileNotFoundError(f"cannot find mksprite executable: {args.mksprite}")
        converted = skipped = 0
        for source, destination in plans:
            destination.parent.mkdir(parents=True, exist_ok=True)
            if destination.exists() and not args.overwrite:
                print(f"Skip existing: {destination}")
                skipped += 1
                continue

            # Build in a temporary directory, then publish atomically. Without
            # --overwrite, os.link guarantees an existing file is never replaced.
            with tempfile.TemporaryDirectory(prefix=".mksprite-", dir=destination.parent) as temp:
                subprocess.run([executable, "-o", temp, str(source)], check=True)
                generated = Path(temp) / f"{source.stem}.sprite"
                if not generated.is_file():
                    raise RuntimeError(f"mksprite did not create expected output: {generated}")
                if args.overwrite:
                    os.replace(generated, destination)
                else:
                    try:
                        os.link(generated, destination)
                    except FileExistsError:
                        print(f"Skip existing: {destination}")
                        skipped += 1
                        continue
            print(f"Converted: {source} -> {destination}")
            converted += 1
    except (OSError, subprocess.CalledProcessError, RuntimeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    print(f"Done: {converted} converted, {skipped} skipped.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
