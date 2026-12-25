#!/usr/bin/env python3
"""Build Fourth Armor dash full-frame runtime sprites from source assemblies."""

from __future__ import annotations

import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "filesystem/X/Fourth Armor/full frames"
MKSPRITE = Path("/opt/libdragon/bin/mksprite")

SEQUENCES = [
    (ROOT / "assets/X/Fourth Armor/ground_dash/dash/sequence_manifest.json", 28),
    (ROOT / "assets/X/Fourth Armor/ground_dash/dash_end/sequence_manifest.json", 39),
]


def main() -> int:
    if not MKSPRITE.is_file():
        raise SystemExit(f"missing mksprite: {MKSPRITE}")
    OUTPUT.mkdir(parents=True, exist_ok=True)

    records = []
    for manifest_path, pose_offset in SEQUENCES:
        manifest = json.loads(manifest_path.read_text())
        for step in manifest["steps"]:
            pose = pose_offset + step["step"]
            target = OUTPUT / f"pose_{pose:03d}.sprite"
            if target.exists():
                raise SystemExit(f"refusing to overwrite existing asset: {target}")

            source_png = manifest_path.parent / step["assembled_png"]
            source_json = manifest_path.parent / step["frame_json"]
            metadata = json.loads(source_json.read_text())
            left, top, right, bottom = metadata["canvas_bounds"]
            expected_size = (right - left, bottom - top)
            with Image.open(source_png) as image:
                if image.size != expected_size:
                    raise ValueError(
                        f"{source_png}: size {image.size} != canvas {expected_size}"
                    )
                if image.getchannel("A").getbbox() is None:
                    raise ValueError(f"{source_png}: fully transparent")

            with tempfile.TemporaryDirectory(prefix="fourth-dash-mksprite-") as temp:
                temp_dir = Path(temp)
                staged_png = temp_dir / f"pose_{pose:03d}.png"
                shutil.copyfile(source_png, staged_png)
                subprocess.run(
                    [str(MKSPRITE), "-f", "RGBA32", "-o", str(temp_dir), str(staged_png)],
                    check=True,
                )
                generated = temp_dir / f"pose_{pose:03d}.sprite"
                if not generated.is_file():
                    raise RuntimeError(f"mksprite did not create {generated}")
                shutil.copyfile(generated, target)

            records.append((pose, manifest["animation_id"], step["step"], step["frame"], expected_size, step["duration"]))

    for record in records:
        print(record)
    print(f"Built {len(records)} Fourth Armor dash full-frame sprites")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
