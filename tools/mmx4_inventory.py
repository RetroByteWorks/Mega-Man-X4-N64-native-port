#!/usr/bin/env python3
"""Inventory development tools, documents, Makefile hooks, and temp audits."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[1]


def category(name: str) -> str:
    stem = name.lower()
    for prefix, value in (
        ("validate", "validation"), ("audit", "validation"), ("check_", "validation"),
        ("test_", "tests"), ("build_", "asset_build"), ("convert_", "conversion"),
        ("extract", "extraction"), ("export_", "extraction"), ("assemble", "composition"),
        ("restore", "composition"), ("package", "packaging"), ("compare", "visual_or_palette"),
        ("investigate", "research"), ("inspect", "research"), ("make_", "visualization"),
        ("vram", "vram"), ("sprite", "sprite"), ("ps1", "ps1_format"),
    ):
        if stem.startswith(prefix):
            return value
    return "other"


def file_record(path: Path, root: Path) -> dict[str, object]:
    data = path.read_bytes()
    return {"path": str(path.relative_to(root)), "category": category(path.name),
            "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Inventory MMX4 development resources")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--temporary-root", action="append", type=Path, default=[])
    args = parser.parse_args(argv)
    roots = [(ROOT, "project")]
    roots.extend((path, "temporary") for path in args.temporary_root)
    records = []
    documents = []
    for root, kind in roots:
        if not root.exists():
            continue
        for path in sorted(root.rglob("*")):
            if not path.is_file() or "__pycache__" in path.parts:
                continue
            if kind == "project" and not (path.parts and
                                           ("tools" in path.parts or "docs" in path.parts or
                                            "references" in path.parts or path.name == "Makefile")):
                continue
            if path.suffix == ".py" or path.name == "Makefile":
                records.append({"kind": kind, **file_record(path, root)})
            elif path.suffix in {".md", ".json"}:
                documents.append({"kind": kind, **file_record(path, root)})
    makefile = ROOT / "Makefile"
    dependencies = []
    if makefile.exists():
        for number, line in enumerate(makefile.read_text(encoding="utf-8").splitlines(), 1):
            if ":" in line and not line.lstrip().startswith("#"):
                target, dependency = line.split(":", 1)
                dependencies.append({"line": number, "target": target.strip(),
                                     "dependencies": dependency.strip()})
    report = {"root": str(ROOT), "tools_and_makefiles": records,
              "documents": documents, "makefile_dependencies": dependencies,
              "temporary_roots": [str(path) for path in args.temporary_root]}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"status": "PASS", "tools": len(records),
                      "documents": len(documents), "dependency_lines": len(dependencies)}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

