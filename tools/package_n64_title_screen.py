#!/usr/bin/env python3
"""Package the approved title-screen PNGs as native libdragon sprites."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_SOURCE = ROOT / "output/title_screen/n64"
DEFAULT_RUNTIME = ROOT / "filesystem/title"


def convert(source: Path, destination: Path, mksprite: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="n64-title-mksprite-",
                                      dir=str(destination.parent)) as temp:
        subprocess.run([
            str(mksprite), "-f", "RGBA32", "-o", temp, str(source)
        ], check=True)
        generated = Path(temp) / f"{source.stem}.sprite"
        if not generated.is_file():
            raise RuntimeError(f"mksprite did not create {generated}")
        shutil.copy2(generated, destination)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--runtime", type=Path, default=DEFAULT_RUNTIME)
    parser.add_argument("--mksprite", type=Path,
                        default=Path("/opt/libdragon/bin/mksprite"))
    args = parser.parse_args()

    source = args.source.resolve()
    runtime = args.runtime.resolve()
    if not args.mksprite.is_file():
        raise FileNotFoundError(args.mksprite)

    files = {
        "n64_title_screen_prompt_hidden.png": runtime / "n64_title_base.sprite",
        "press_start.png": runtime / "n64_press_start.sprite",
    }
    for input_name, output_path in files.items():
        input_path = source / input_name
        if not input_path.is_file():
            raise FileNotFoundError(input_path)
        convert(input_path, output_path, args.mksprite)
        print(f"Packaged {input_path} -> {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
