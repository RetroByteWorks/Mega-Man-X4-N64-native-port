#!/usr/bin/env python3
"""Unified non-ROM validation workflow for the MMX4 N64 development tree.

Structural checks are deliberately reported separately from visual checks.
This command never compiles a ROM unless the caller explicitly requests the
existing host-test target with ``--host-tests``.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from typing import Any


ROOT = Path(__file__).resolve().parents[1]


PROFILES: dict[str, list[list[str]]] = {
    "title": [
        ["python3", "-B", "tools/check_title_command_table_checksum.py",
         "--table", "filesystem/title/title_command_table.bin",
         "--manifest", "output/title_screen/n64/animation/title_command_table_manifest.json",
         "--source", "src/title_screen.c"],
        ["python3", "-B", "tools/validate_title_command_table.py"],
        ["python3", "-B", "tools/audit_title_native_render.py"],
    ],
    "explosion": [
        ["python3", "-B", "tools/compare_core_explosion_palette.py", "--self-test"],
        ["python3", "-B", "tools/validate_core_explosion_assets.py"],
    ],
    "shared": [
        ["python3", "-B", "tools/test_clut_addressing.py"],
        ["python3", "-B", "tools/test_texture_mapping.py"],
    ],
    "packaged": [],
}


def packaged_resources() -> dict[str, Any]:
    """Report packaged-resource presence without rebuilding or decoding DFS."""
    required = [
        ROOT / "filesystem/title/title_command_table.bin",
        ROOT / "filesystem/title/n64_title_base.sprite",
        ROOT / "filesystem/title/n64_press_start.sprite",
        ROOT / "filesystem/stages/ST00_00_X.stg",
    ]
    files = []
    for path in required:
        entry = {"path": str(path.relative_to(ROOT)), "exists": path.is_file()}
        if path.is_file():
            data = path.read_bytes()
            entry.update({"bytes": len(data),
                          "sha256": hashlib.sha256(data).hexdigest()})
        files.append(entry)
    dfs_candidates = sorted((ROOT / "build").glob("*.dfs"))
    archives = []
    for path in dfs_candidates:
        data = path.read_bytes()
        archives.append({"path": str(path.relative_to(ROOT)), "bytes": len(data),
                         "sha256": hashlib.sha256(data).hexdigest()})
    return {"required_files": files, "dfs_archives": archives,
            "status": "PASS" if all(item["exists"] for item in files) else "FAIL",
            "note": "Presence and provenance only; DFS internals are not parsed here."}


def run(command: list[str]) -> dict[str, Any]:
    completed = subprocess.run(command, cwd=ROOT, text=True,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return {"command": command, "returncode": completed.returncode,
            "output": completed.stdout}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Run unified structural validation without building a ROM")
    parser.add_argument("--profile", choices=["title", "explosion", "shared", "packaged", "all"],
                        default="all")
    parser.add_argument("--report", type=Path,
                        help="write a machine-readable validation report")
    parser.add_argument("--host-tests", action="store_true",
                        help="also run the existing Makefile host-tests target")
    args = parser.parse_args(argv)

    profiles = list(PROFILES) if args.profile == "all" else [args.profile]
    packaged_report = packaged_resources() if "packaged" in profiles else None
    commands = [command for profile in profiles for command in PROFILES[profile]]
    if args.host_tests:
        commands.append(["make", "host-tests"])
    results = []
    for command in commands:
        result = run(command)
        results.append(result)
        if result["returncode"]:
            break
    status = "PASS" if (all(result["returncode"] == 0 for result in results)
                        and (packaged_report is None or packaged_report["status"] == "PASS")) else "FAIL"
    report = {"status": status, "classification": "structural",
              "profiles": profiles, "host_tests_requested": args.host_tests,
              "checks": results,
              "packaged_resources": packaged_report,
              "visual_validation": {
                  "status": "NOT_RUN",
                  "reason": "visual approval requires supplied captures and explicit event anchors",
              }}
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": status, "classification": "structural",
                      "checks_run": len(results), "profiles": profiles}, indent=2))
    return 0 if status == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())

