#!/usr/bin/env python3
"""Synchronize two recordings using explicit visual-event anchors.

The tool never assumes equal recording start times.  Anchors are supplied as
JSON objects with independent reference/candidate frame numbers.  This keeps
timing hypotheses visible in the report and makes the same workflow usable for
title, character, stage, and effect captures.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import tempfile
import sys

from PIL import Image, ImageChops, ImageDraw, ImageEnhance

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mmx4dev.provenance import CaptureProvenance, load_metadata  # noqa: E402


def crop_arg(value: str) -> tuple[int, int, int, int]:
    try:
        parts = tuple(int(item, 0) for item in value.split(","))
        if len(parts) != 4:
            raise ValueError
        return parts  # type: ignore[return-value]
    except ValueError as exc:
        raise argparse.ArgumentTypeError("expected X,Y,WIDTH,HEIGHT") from exc


def extract_frame(video: Path, frame: int, fps: float, destination: Path) -> None:
    if frame < 0 or fps <= 0:
        raise ValueError("frame must be nonnegative and fps positive")
    timestamp = frame / fps
    command = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-ss", str(timestamp),
               "-i", str(video), "-frames:v", "1", "-y", str(destination)]
    subprocess.run(command, check=True)


def normalized(path: Path, crop: tuple[int, int, int, int] | None,
               size: tuple[int, int]) -> Image.Image:
    image = Image.open(path).convert("RGB")
    if crop is not None:
        x, y, width, height = crop
        image = image.crop((x, y, x + width, y + height))
    return image.resize(size, Image.Resampling.LANCZOS)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Compare two videos by visual-event anchors")
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument("--anchors", type=Path, required=True,
                        help="JSON list of {label,reference_frame,candidate_frame}")
    parser.add_argument("--reference-crop", type=crop_arg)
    parser.add_argument("--candidate-crop", type=crop_arg)
    parser.add_argument("--fps", type=float, default=60.0)
    parser.add_argument("--rom-sha256", help="candidate ROM hash, if independently known")
    parser.add_argument("--emulator")
    parser.add_argument("--capture-settings", type=Path)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--make-video", action="store_true",
                        help="encode synchronized contact frames with ffmpeg")
    args = parser.parse_args(argv)
    try:
        anchors = json.loads(args.anchors.read_text(encoding="utf-8"))
        if not isinstance(anchors, list) or not anchors:
            raise ValueError("anchors must be a non-empty JSON list")
        args.output_dir.mkdir(parents=True, exist_ok=True)
        frame_dir = args.output_dir / "frames"
        frame_dir.mkdir(exist_ok=True)
        size = (320, 240)
        results = []
        with tempfile.TemporaryDirectory(prefix="mmx4-video-compare-") as temporary:
            temp = Path(temporary)
            for index, anchor in enumerate(anchors):
                label = str(anchor.get("label", f"anchor_{index:04d}"))
                reference_frame = int(anchor["reference_frame"])
                candidate_frame = int(anchor["candidate_frame"])
                reference_raw = temp / f"reference_{index:04d}.png"
                candidate_raw = temp / f"candidate_{index:04d}.png"
                extract_frame(args.reference, reference_frame, args.fps, reference_raw)
                extract_frame(args.candidate, candidate_frame, args.fps, candidate_raw)
                reference = normalized(reference_raw, args.reference_crop, size)
                candidate = normalized(candidate_raw, args.candidate_crop, size)
                difference = ImageEnhance.Contrast(
                    ImageChops.difference(reference, candidate)).enhance(3.0)
                tile = Image.new("RGB", (640, 260), "#202020")
                tile.paste(reference, (0, 20)); tile.paste(candidate, (320, 20))
                draw = ImageDraw.Draw(tile)
                draw.text((4, 3), f"{label} ref={reference_frame}", fill="white")
                draw.text((324, 3), f"candidate={candidate_frame}", fill="white")
                tile.save(frame_dir / f"frame_{index:04d}.png")
                difference.save(args.output_dir / f"diff_{index:04d}.png")
                results.append({"label": label, "reference_frame": reference_frame,
                                "candidate_frame": candidate_frame,
                                "difference_file": f"diff_{index:04d}.png"})
        if args.make_video:
            subprocess.run([
                "ffmpeg", "-hide_banner", "-loglevel", "error", "-framerate", "1",
                "-i", str(frame_dir / "frame_%04d.png"), "-c:v", "libx264",
                "-pix_fmt", "yuv420p", "-y", str(args.output_dir / "side_by_side.mp4")
            ], check=True)
        provenance = {
            "reference": CaptureProvenance.from_path("reference", args.reference).to_dict(),
            "candidate": CaptureProvenance.from_path(
                "candidate", args.candidate, rom_sha256=args.rom_sha256,
                emulator=args.emulator,
                capture_settings=load_metadata(args.capture_settings)).to_dict(),
        }
        report = {"status": "PASS", "fps": args.fps,
                  "crops": {"reference": args.reference_crop,
                            "candidate": args.candidate_crop},
                  "provenance": provenance, "anchors": results}
        (args.output_dir / "video_comparison.json").write_text(
            json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({"status": "PASS", "anchors": len(results),
                          "output": str(args.output_dir)}, indent=2))
        return 0
    except (OSError, ValueError, json.JSONDecodeError, subprocess.CalledProcessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

