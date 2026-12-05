#!/usr/bin/env python3
"""Repack legacy DCA3 assets as DCA5 assets without changing their payloads."""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path


def decode_lz4_block(block: bytes, expected_size: int) -> bytes:
    src = 0
    out = bytearray()
    while src < len(block):
        token = block[src]
        src += 1
        literal_count = token >> 4
        if literal_count == 15:
            while True:
                extra = block[src]
                src += 1
                literal_count += extra
                if extra != 255:
                    break
        end = src + literal_count
        if end > len(block):
            raise ValueError("truncated LZ4 literal sequence")
        out.extend(block[src:end])
        src = end
        if src == len(block):
            break
        if src + 2 > len(block):
            raise ValueError("truncated LZ4 match offset")
        offset = block[src] | (block[src + 1] << 8)
        src += 2
        if offset == 0 or offset > len(out):
            raise ValueError(f"invalid LZ4 match offset: {offset}")
        match_count = (token & 0x0F) + 4
        if (token & 0x0F) == 15:
            while True:
                extra = block[src]
                src += 1
                match_count += extra
                if extra != 255:
                    break
        for _ in range(match_count):
            out.append(out[-offset])
    if len(out) != expected_size:
        raise ValueError(f"decoded {len(out)} bytes, expected {expected_size}")
    return bytes(out)


def read_varint(data: bytes, offset: int) -> tuple[int, int]:
    value = 0
    shift = 0
    while True:
        byte = data[offset]
        offset += 1
        value |= (byte & 0x7F) << shift
        if not byte & 0x80:
            return value, offset
        shift += 7
        if shift >= 64:
            raise ValueError("DCA5 varint overflow")


def decode_v3(data: bytes) -> bytes:
    if len(data) < 20 or data[:4] != b"DCA3":
        raise ValueError("expected a DCA3 asset")
    algorithm = int.from_bytes(data[4:6], "big")
    compressed_size = int.from_bytes(data[8:12], "big")
    original_size = int.from_bytes(data[12:16], "big")
    if algorithm != 1:
        raise ValueError(f"unsupported DCA3 compression algorithm {algorithm}")
    if len(data) != 20 + compressed_size:
        raise ValueError("DCA3 compressed-size field disagrees with file size")
    return decode_lz4_block(data[20:], original_size)


def validate_v5(data: bytes, expected_payload: bytes) -> None:
    if len(data) < 8 or data[:4] != b"DCA5":
        raise ValueError("mkasset did not produce a DCA5 file")
    if ((data[4] >> 4) & 0x03) != 1:
        raise ValueError("mkasset did not use the expected LZ4 compression")
    compressed_size, offset = read_varint(data, 5)
    original_size, offset = read_varint(data, offset)
    _, offset = read_varint(data, offset)
    if offset & 1:
        offset += 1
    if original_size != len(expected_payload):
        raise ValueError("DCA5 original-size field disagrees with sprite payload")
    compressed = data[offset:]
    if len(compressed) != compressed_size:
        raise ValueError("DCA5 compressed-size field disagrees with file size")
    if decode_lz4_block(compressed, original_size) != expected_payload:
        raise ValueError("DCA5 round-trip changed the sprite payload")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("filesystem"))
    parser.add_argument("--mkasset", type=Path, default=Path("/opt/libdragon/bin/mkasset"))
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    root = args.root.resolve()
    mkasset = args.mkasset.resolve()
    if not mkasset.is_file():
        parser.error(f"mkasset not found: {mkasset}")
    files = sorted(root.rglob("*.sprite"))
    prepared: list[tuple[Path, Path]] = []

    with tempfile.TemporaryDirectory(prefix="libdragon-dca5-") as temp_name:
        temp_root = Path(temp_name)
        for index, target in enumerate(files):
            source = target.read_bytes()
            if source[:4] == b"DCA5":
                continue
            payload = decode_v3(source)
            if args.dry_run:
                print(f"DCA3 -> DCA5: {target.relative_to(root)}")
                continue

            item_dir = temp_root / str(index)
            item_dir.mkdir()
            staged = item_dir / target.name
            staged.write_bytes(payload)
            subprocess.run([str(mkasset), "-o", str(item_dir), str(staged)], check=True)
            encoded = staged.read_bytes()
            validate_v5(encoded, payload)
            final = item_dir / "converted.sprite"
            final.write_bytes(encoded)
            prepared.append((target, final))

        if args.dry_run:
            print(f"Dry run: {sum(1 for p in files if p.read_bytes()[:4] == b'DCA3')} asset(s) would be repacked.")
            return 0

        local_staging: list[tuple[Path, Path]] = []
        try:
            for target, staged in prepared:
                same_fs_staging = target.with_name(f".{target.name}.dca5tmp")
                shutil.copyfile(staged, same_fs_staging)
                local_staging.append((target, same_fs_staging))
            for target, same_fs_staging in local_staging:
                os.replace(same_fs_staging, target)
        except Exception:
            for _, same_fs_staging in local_staging:
                same_fs_staging.unlink(missing_ok=True)
            raise

    print(f"Repacked {len(prepared)} sprite asset(s) as DCA5; decompressed payloads verified unchanged.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
