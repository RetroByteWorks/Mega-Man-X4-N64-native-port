"""Capture and artifact provenance records shared by development tools."""

from __future__ import annotations

from dataclasses import asdict, dataclass, field
from pathlib import Path
import hashlib
import json


def sha256_file(path: str | Path) -> str:
    digest = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


@dataclass
class CaptureProvenance:
    name: str
    path: str
    sha256: str
    rom_sha256: str | None = None
    emulator: str | None = None
    emulator_version: str | None = None
    capture_settings: dict[str, object] = field(default_factory=dict)
    screenshot: str | None = None
    metadata: dict[str, object] = field(default_factory=dict)

    @classmethod
    def from_path(cls, name: str, path: str | Path, **kwargs: object) -> "CaptureProvenance":
        path = Path(path)
        return cls(name=name, path=str(path), sha256=sha256_file(path), **kwargs)

    def to_dict(self) -> dict[str, object]:
        return asdict(self)


def load_metadata(path: str | Path | None) -> dict[str, object]:
    if path is None:
        return {}
    value = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(value, dict):
        raise ValueError(f"metadata must be a JSON object: {path}")
    return value

