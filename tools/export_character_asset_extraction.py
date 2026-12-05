#!/usr/bin/env python3
"""Build a new, profile-driven research extraction for playable characters.

This orchestrator reuses the audited X archive/renderer decoder and records
unsupported renderers or stateful VRAM references as unresolved. It refuses to
write over any non-empty destination.
"""
from __future__ import annotations

import argparse
import ast
import csv
import hashlib
import io
import json
import re
import struct
import subprocess
import sys
from collections import Counter
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
SOURCE = Path.home() / "mmx4-main/mmx4-main/src/main"
DEFAULT_OUT = ROOT / "output/character_asset_extraction"
sys.dont_write_bytecode = True
sys.path.insert(0, str(TOOLS))
import export_x_animation_inventory as x_inventory  # noqa: E402
import export_x_animation_batch as x_batch  # noqa: E402
import export_x_frame as archive  # noqa: E402


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def write_bytes_preserving_existing(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        if path.read_bytes() != data:
            raise SystemExit(f"refusing to overwrite non-identical output: {path}")
        return
    path.write_bytes(data)


def write_json_preserving_existing(path: Path, value: object) -> None:
    data = (json.dumps(value, indent=2) + "\n").encode()
    write_bytes_preserving_existing(path, data)


def save_image_preserving_existing(image: Image.Image, path: Path) -> None:
    buffer = io.BytesIO()
    image.save(buffer, format=path.suffix.lstrip(".").upper())
    write_bytes_preserving_existing(path, buffer.getvalue())


def ensure_empty_destination(path: Path, resume: bool) -> None:
    if path.exists() and any(path.iterdir()) and not resume:
        raise SystemExit(f"refusing to overwrite existing output: {path}")
    path.mkdir(parents=True, exist_ok=True)


def make_layout(root: Path) -> None:
    for relative in (
        "x/normal", "x/fourth_armor", "x/alternate_resources", "x/shared_graphics",
        "x/weapons_effects", "zero/sprites", "zero/animations", "zero/weapons_effects",
        "zero/palettes", "shared/graphics", "shared/palettes", "shared/metadata",
        "inventory", "unresolved/missing_tiles", "unresolved/resident_vram_dependencies",
        "unresolved/unidentified_resources",
    ):
        (root / relative).mkdir(parents=True, exist_ok=True)


def parse_archive_profile(config: dict) -> tuple[dict[int, bytes], dict]:
    path = Path(config["archive"])
    if not path.is_file():
        raise SystemExit(f"required source archive not found: {path}")
    sections = archive.read_archive(path)
    section_meta = {
        str(slot): {"size_bytes": len(data), "sha256": sha256(data)}
        for slot, data in sorted(sections.items())
    }
    transfer_records = []
    archive_bytes = path.read_bytes()
    count = struct.unpack_from("<I", archive_bytes)[0]
    cursor = 0x800
    for index in range(count):
        ident, length = struct.unpack_from("<II", archive_bytes, 8 + index * 8)
        transfer_records.append({"transfer_index": index, "identifier": ident,
                                 "section_slot": ident if ident >> 16 == 0 else None,
                                 "archive_offset": cursor, "length_bytes": length,
                                 "handler": ident >> 16})
        cursor += (length + 0x7FF) & ~0x7FF
    return sections, {"path": str(path), "size_bytes": path.stat().st_size,
                      "sha256": sha256(archive_bytes), "sections": section_meta,
                      "transfer_records": transfer_records}


def write_source_slots(root: Path, prefix: str, sections: dict[int, bytes], slots: tuple[int, ...]) -> list[dict]:
    records = []
    for slot in slots:
        data = sections.get(slot)
        if data is None:
            records.append({"slot": slot, "status": "absent"})
            continue
        path = root / f"{prefix}_slot_{slot:02d}.bin"
        if path.exists():
            existing = path.read_bytes()
            if existing != data:
                raise SystemExit(f"existing file differs from source; refusing overwrite: {path}")
            records.append({"slot": slot, "path": str(path.relative_to(root)),
                            "size_bytes": len(data), "sha256": sha256(data), "reused_identical": True})
        else:
            path.write_bytes(data)
            records.append({"slot": slot, "path": str(path.relative_to(root)),
                            "size_bytes": len(data), "sha256": sha256(data)})
    return records


def run_x_profile(root: Path, profile: dict, destination: Path) -> dict:
    sections, archive_meta = parse_archive_profile(profile)
    report_path = destination / "coverage_report.json"
    if report_path.is_file():
        report = json.loads(report_path.read_text())
        return {"profile_id": profile["id"], "archive": archive_meta,
                "coverage_report": str(report_path.relative_to(root)),
                "animation_count": report["animation_count"],
                "animation_steps": report["total_animation_steps"],
                "unique_referenced_frames": report["unique_referenced_frames"],
                "resolved_frames": report["resolved_frame_count"],
                "unresolved_frames": report["unresolved_frame_count"],
                "distinct_head_graphics": report["distinct_head_graphics"],
                "output_directory": str(destination.relative_to(root)),
                "resumed_existing_output": True}
    if destination.exists() and any(destination.iterdir()):
        raise SystemExit(f"refusing to overwrite incomplete X profile output: {destination}")
    source = SOURCE / "player_animations.c"
    command = [sys.executable, str(TOOLS / "export_x_animation_inventory.py"),
               "--archive", profile["archive"], "--source", str(source),
               "--out-dir", str(destination), "--facing", "left",
               # The existing decoder uses 1 for the base/normal palette branch;
               # this profile's actual PS1 armor value is recorded as 0 below.
               "--arm-type", "2" if profile["arm_type"] == 2 else "1"]
    subprocess.run(command, cwd=ROOT, check=True)
    report = json.loads(report_path.read_text())
    if profile["arm_type"] == 0:
        report["arm_type"] = 0
        report["renderer_arm_type_argument"] = 1
        report["arm_type_note"] = "Existing research decoder's non-Fourth branch selects CLUT 0x7843; PS1 arm_type is 0."
        report_path.write_text(json.dumps(report, indent=2) + "\n")
        for metadata_path in destination.glob("frames/frame_*/frame_*.json"):
            metadata = json.loads(metadata_path.read_text())
            metadata["arm_type"] = 0
            metadata["renderer_arm_type_argument"] = 1
            metadata_path.write_text(json.dumps(metadata, indent=2) + "\n")
    return {"profile_id": profile["id"], "archive": archive_meta,
            "coverage_report": str(report_path.relative_to(root)),
            "animation_count": report["animation_count"],
            "animation_steps": report["total_animation_steps"],
            "unique_referenced_frames": report["unique_referenced_frames"],
            "resolved_frames": report["resolved_frame_count"],
            "unresolved_frames": report["unresolved_frame_count"],
            "distinct_head_graphics": report["distinct_head_graphics"],
            "output_directory": str(destination.relative_to(root))}


def export_decoded_x_graphics(root: Path, archive_path: Path, archive_record: dict,
                              frame_count: int, output_relative: str = "x/shared_graphics/decoded_payloads") -> dict:
    sections = archive.read_archive(archive_path)
    gfx = sections[2]
    out = root / output_relative
    out.mkdir(parents=True, exist_ok=True)
    records, errors = [], []
    table_off = struct.unpack_from("<I", gfx)[0]
    entry_count = frame_count
    for frame in range(entry_count):
        try:
            offset, tiles = archive.frame_entry(gfx, frame)
            words = archive.decompress_gfx(gfx, table_off + offset, tiles * 64)
            raw = struct.pack(f"<{len(words)}H", *words)
            name = f"frame_{frame:03d}.words.bin"
            if (out / name).exists():
                if (out / name).read_bytes() != raw:
                    raise SystemExit(f"existing decoded payload differs; refusing overwrite: {out / name}")
            else:
                (out / name).write_bytes(raw)
            records.append({"frame_id": frame, "tile_count": tiles,
                            "decoded_words": len(words), "decoded_path": str((out / name).relative_to(root)),
                            "decoded_sha256": sha256(raw), "compressed_payload_offset": table_off + offset})
        except (ValueError, struct.error) as exc:
            errors.append({"frame_id": frame, "reason": str(exc)})
    return {"source_archive": str(archive_path), "source_archive_sha256": archive_record["sha256"],
            "source_slot": 2, "entry_table_offset": table_off, "candidate_entry_count": entry_count,
            "decoded_count": len(records), "errors": errors, "frames": records}


def export_unclassified_archive(root: Path, profile: dict) -> dict:
    sections, meta = parse_archive_profile(profile)
    prefix = profile["id"]
    dest = root / "x/alternate_resources/raw_sections"
    dest.mkdir(parents=True, exist_ok=True)
    files = write_source_slots(dest, prefix, sections, (2, 3, 9))
    return {"profile_id": profile["id"], "classification": profile["classification"],
            "archive": meta, "raw_resource_slots": files,
            "limitation": "PL02 is preserved with archive identity; no armor or animation ownership was inferred from matching indices."}


def export_pl02_candidate(root: Path, profile: dict, frame_count: int,
                          animation_frames: list[int]) -> dict:
    sections, meta = parse_archive_profile(profile)
    gfx, frames = sections[2], sections[3]
    decoded = export_decoded_x_graphics(root, Path(profile["archive"]), meta, frame_count,
                                        "x/alternate_resources/decoded_payloads")
    frame_records = []
    for frame in sorted(set(animation_frames)):
        try:
            payload_offset, tile_count = archive.frame_entry(gfx, frame)
            subtables = {}
            for subtable in range(5, 9):
                pieces = archive.decode_frame_table(frames, subtable, frame)
                subtables[str(subtable)] = [{**piece,
                    "in_payload_bounds": piece["tile_index"] < tile_count,
                    "vram_rect": x_batch.tile_rect(piece["tile_index"])} for piece in pieces]
            missing = sorted({piece["tile_index"] for values in subtables.values() for piece in values
                              if not piece["in_payload_bounds"]})
            frame_records.append({"frame_id": frame, "graphics_payload_offset": payload_offset,
                "graphics_tile_count": tile_count, "subtables": subtables,
                "resident_vram_tiles_required": missing,
                "assembly_status": "unclassified_palette_and_resource_mode" if not missing else "resident_vram_dependency_and_unclassified_palette"})
        except (ValueError, struct.error) as exc:
            frame_records.append({"frame_id": frame, "assembly_status": "unresolved",
                                  "reason": str(exc)})
    frame_report = {"archive": meta["path"], "source_slot_graphics": 2,
        "source_slot_sprite_frames": 3,
        "classification": "PL02 alternate X resource; armor or special-mode identity unclassified",
        "renderer_reference": "X subtable order 8,5,7,6; actual CLUT branch depends runtime configuration",
        "frames": frame_records}
    write_json_preserving_existing(root / "x/alternate_resources/frame_piece_inventory.json", frame_report)
    return {"archive": meta, "decoded_payload_count": decoded["decoded_count"],
            "frame_count_in_archive": decoded["candidate_entry_count"],
            "frame_piece_inventory": "x/alternate_resources/frame_piece_inventory.json",
            "frames_audited": len(frame_records),
            "frames_with_resident_vram_dependencies": sum(bool(f.get("resident_vram_tiles_required")) for f in frame_records),
            "limitation": "Decoded pixels and piece records are available; palette/configuration ownership remains unclassified, so no assembled color sprites are asserted."}


def export_all_archive_slots(root: Path, profiles: dict[str, dict]) -> tuple[list[dict], dict]:
    manifests = []
    palette_archives = []
    route = {"x_normal": "shared/graphics/raw_archive_slots/PL00_U",
             "x_fourth_armor": "shared/graphics/raw_archive_slots/PL00_U",
             "x_alternate_resources": "x/alternate_resources/raw_archive_slots/PL02_U",
             "zero": "zero/sprites/raw_archive_slots/PL01_U"}
    emitted: set[tuple[str, int]] = set()
    for profile_id in ("x_normal", "x_alternate_resources", "zero"):
        profile = profiles[profile_id]
        sections, meta = parse_archive_profile(profile)
        prefix_path = root / route[profile_id]
        for slot, data in sorted(sections.items()):
            key = (profile_id, slot)
            if key in emitted:
                continue
            emitted.add(key)
            if slot == 9:
                directory = root / ("shared/palettes/raw_archive_slots/PL00_U" if profile_id == "x_normal"
                                     else "x/alternate_resources/raw_archive_slots/PL02_U" if profile_id == "x_alternate_resources"
                                     else "zero/palettes/raw_archive_slots/PL01_U")
            else:
                directory = prefix_path
            directory.mkdir(parents=True, exist_ok=True)
            file_path = directory / f"slot_{slot:02d}.bin"
            write_bytes_preserving_existing(file_path, data)
            manifests.append({"profile_id": profile_id, "archive": meta["path"], "slot": slot,
                "archive_transfer_records": [record for record in meta["transfer_records"] if record["section_slot"] == slot],
                "size_bytes": len(data), "sha256": sha256(data),
                "raw_path": str(file_path.relative_to(root)),
                "semantic_status": {2: "player_graphics_payloads", 3: "sprite_frame_piece_tables",
                                    9: "palette_bank"}.get(slot, "unclassified_archive_slot")})
        palette_archives.append({"profile_id": profile_id, "archive": meta["path"],
            "slot_9": sections.get(9, b""), "sha256": meta["sections"].get("9", {}).get("sha256")})
    palette_report = {"format": "little-endian PS1 BGR555 words, 16 words per palette",
        "archives": []}
    for item in palette_archives:
        raw = item.pop("slot_9")
        words = list(struct.unpack(f"<{len(raw)//2}H", raw[:len(raw)//2*2]))
        palettes = [{"index": index, "bgr555_words": words[index*16:(index+1)*16],
                     "rgb": [list(archive.color_from_bgr555(value)) for value in words[index*16:(index+1)*16]]}
                    for index in range(len(words)//16)]
        palette_report["archives"].append({**item, "word_count": len(words),
                                           "palette_count": len(palettes), "palettes": palettes})
    write_json_preserving_existing(root / "shared/palettes/palette_bank_inventory.json", palette_report)
    write_json_preserving_existing(root / "shared/metadata/archive_slot_inventory.json", manifests)
    return manifests, palette_report


def export_all_frame_tables(root: Path, profile_id: str, archive_path: Path, output_path: Path) -> dict:
    sections = archive.read_archive(archive_path)
    data = sections[3]
    subtable_count = struct.unpack_from("<I", data)[0] // 4
    tables = []
    for subtable in range(subtable_count):
        table_offset = struct.unpack_from("<I", data, subtable * 4)[0]
        first_piece_count, frame_count = struct.unpack_from("<HH", data, table_offset)
        frames = []
        total_pieces = 0
        tile_ids = set()
        for frame in range(frame_count):
            header_offset = table_offset + frame * 4
            piece_count, data_index = struct.unpack_from("<HH", data, header_offset)
            pieces_offset = table_offset + data_index * 4
            pieces = archive.decode_frame_table(data, subtable, frame)
            total_pieces += len(pieces)
            tile_ids.update(piece["tile_index"] for piece in pieces)
            frames.append({"frame_id": frame, "header_source_offset": header_offset,
                           "piece_data_source_offset": pieces_offset,
                           "piece_count": piece_count, "pieces": pieces})
        tables.append({"subtable": subtable, "source_table_offset": table_offset,
                       "inferred_frame_count_from_frame0_data_index": frame_count,
                       "first_frame_piece_count": first_piece_count,
                       "total_piece_records": total_pieces,
                       "tile_ids": sorted(tile_ids), "frames": frames})
    report = {"profile_id": profile_id, "archive": str(archive_path), "source_archive_slot": 3,
              "subtable_count": subtable_count, "tables": tables,
              "frame_count_method": "frame 0 header data_index; verified against known player animation frame counts for X and Zero"}
    write_json_preserving_existing(output_path, report)
    return {"path": str(output_path.relative_to(root)), "subtable_count": subtable_count,
            "frame_records": sum(len(table["frames"]) for table in tables),
            "piece_records": sum(table["total_piece_records"] for table in tables)}


def export_x_missing_tile_report(root: Path, archive_path: Path, frame_ids: list[int]) -> dict:
    sections = archive.read_archive(archive_path)
    gfx, frames = sections[2], sections[3]
    records = []
    for frame in frame_ids:
        _offset, tile_count = archive.frame_entry(gfx, frame)
        missing = []
        for subtable in range(5, 9):
            for piece in archive.decode_frame_table(frames, subtable, frame):
                if piece["tile_index"] >= tile_count:
                    missing.append({"subtable": subtable, **piece,
                                    "vram_rect": x_batch.tile_rect(piece["tile_index"]),
                                    "reason": "tile index exceeds this frame's decoded graphics upload"})
        records.append({"frame_id": frame, "payload_tile_count": tile_count,
                        "missing_piece_count": len(missing), "missing_pieces": missing,
                        "status": "requires_resident_vram" if missing else "complete_in_payload"})
    report = {"archive": str(archive_path), "graphics_slot": 2, "sprite_frame_slot": 3,
              "frames": records, "pixels_synthesized": False}
    path = root / "unresolved/missing_tiles/x_PL00_resident_tile_dependencies.json"
    write_json_preserving_existing(path, report)
    return {"path": str(path.relative_to(root)),
            "frames_with_missing_tiles": sum(record["missing_piece_count"] > 0 for record in records),
            "missing_piece_count": sum(record["missing_piece_count"] for record in records)}


def export_graphics_resources(root: Path, profile_id: str, archive_path: Path,
                              output_relative: str) -> dict:
    sections = archive.read_archive(archive_path)
    gfx = sections[2]
    table_bytes = struct.unpack_from("<I", gfx)[0]
    resource_count = table_bytes // 4
    resources, aliases, errors = [], [], []
    seen_bases: dict[int, dict] = {}
    base_out = root / output_relative
    for resource in range(resource_count):
        base = struct.unpack_from("<I", gfx, resource * 4)[0]
        if base in seen_bases:
            aliases.append({"resource_index": resource, "aliases_resource_index": seen_bases[base]["resource_index"],
                            "resource_base_offset": base})
            continue
        try:
            first = struct.unpack_from("<I", gfx, base)[0]
            frame_count = (first & 0xFFFFF) // 4
            directory = base_out / f"resource_{resource:02d}"
            decoded_frames = []
            for frame in range(frame_count):
                entry_offset = base + frame * 4
                entry = struct.unpack_from("<I", gfx, entry_offset)[0]
                tile_count, payload_offset = entry >> 20, entry & 0xFFFFF
                words = archive.decompress_gfx(gfx, base + payload_offset, tile_count * 64)
                raw = struct.pack(f"<{len(words)}H", *words)
                name = f"frame_{frame:03d}.words.bin"
                path = directory / name
                write_bytes_preserving_existing(path, raw)
                decoded_frames.append({"frame_id": frame, "entry_source_offset": entry_offset,
                    "compressed_payload_source_offset": base + payload_offset,
                    "tile_count": tile_count, "decoded_words": len(words),
                    "decoded_path": str(path.relative_to(root)), "decoded_sha256": sha256(raw)})
            record = {"resource_index": resource, "resource_base_offset": base,
                      "frame_table_entry_count": frame_count,
                      "resource_byte_span_start": base,
                      "resource_byte_span_end": min([x for x in struct.unpack_from(f"<{resource_count}I", gfx)
                          if x > base] or [len(gfx)]),
                      "decoded_frame_count": len(decoded_frames), "frames": decoded_frames}
            write_json_preserving_existing(directory / "resource_manifest.json", record)
            seen_bases[base] = record
            resources.append(record)
        except (ValueError, struct.error, IndexError) as exc:
            errors.append({"resource_index": resource, "resource_base_offset": base, "reason": str(exc)})
    report = {"profile_id": profile_id, "archive": str(archive_path), "source_slot": 2,
              "resource_pointer_table_offset": 0, "resource_pointer_table_bytes": table_bytes,
              "resource_count": resource_count, "unique_resources": resources,
              "resource_aliases": aliases, "errors": errors}
    write_json_preserving_existing(base_out / "resource_inventory.json", report)
    return {"resource_count": resource_count, "unique_resource_count": len(resources),
            "decoded_frame_count": sum(record["decoded_frame_count"] for record in resources),
            "resource_aliases": aliases, "errors": errors,
            "inventory": str((base_out / "resource_inventory.json").relative_to(root))}


def resolve_int_expression(expression: str) -> int | None:
    try:
        node = ast.parse(expression, mode="eval").body
    except SyntaxError:
        return None
    def visit(item):
        if isinstance(item, ast.Constant) and isinstance(item.value, int):
            return item.value
        if isinstance(item, ast.UnaryOp) and isinstance(item.op, (ast.USub, ast.UAdd)):
            return -visit(item.operand) if isinstance(item.op, ast.USub) else visit(item.operand)
        if isinstance(item, ast.BinOp) and isinstance(item.op, (ast.Add, ast.Sub, ast.Div, ast.FloorDiv)):
            a, b = visit(item.left), visit(item.right)
            if isinstance(item.op, ast.Add): return a + b
            if isinstance(item.op, ast.Sub): return a - b
            if isinstance(item.op, ast.Div): return a // b
            if isinstance(item.op, ast.FloorDiv): return a // b
        raise ValueError
    try:
        return visit(node)
    except (ValueError, TypeError):
        return None


def audit_player_resource_references() -> list[dict]:
    files = []
    for folder in (SOURCE / "weapons", SOURCE / "visuals", SOURCE / "shots"):
        if folder.exists():
            files.extend(folder.glob("*.c"))
    files.extend(path for path in (SOURCE / "player_common.c", SOURCE / "player.c",
                                   SOURCE / "14A60.c", SOURCE / "144A4.c") if path.exists())
    pattern = re.compile(r"SP_(PLAYER_GFX|SPRITE_FRAMES)\s*\[\s*([^\]]+)\s*\]")
    entry_pattern = re.compile(r"SP_ARCHIVE_ENTRY\(\s*SP_(PLAYER_GFX|SPRITE_FRAMES)\s*,\s*([^\)]+)\)")
    result = []
    for path in sorted(set(files)):
        text = re.sub(r"/\*.*?\*/|//[^\n]*", "", path.read_text(), flags=re.S)
        for line_no, line in enumerate(text.splitlines(), 1):
            for regex in (pattern, entry_pattern):
                for match in regex.finditer(line):
                    symbol, expression = match.group(1), match.group(2).strip()
                    result.append({"source_file": str(path), "line": line_no,
                        "archive_resource_array": "player_gfx_slot_2" if symbol == "PLAYER_GFX" else "sprite_frame_slot_3",
                        "expression": expression, "resolved_index": resolve_int_expression(expression),
                        "source_line": line.strip()})
    return result


def parse_zero_selectors(source: Path) -> list[int]:
    text = source.read_text()
    match = re.search(r"u8 D_8011AF60\[0x90\]\s*=\s*\{(.*?)\};", text, re.S)
    if not match:
        raise ValueError(f"could not find D_8011AF60[0x90] in {source}")
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", match.group(1), flags=re.S)
    values = [int(value, 0) for value in re.findall(r"0x[\da-fA-F]+|\d+", body)]
    if len(values) != 144:
        raise ValueError(f"D_8011AF60 has {len(values)} entries, expected 144")
    return values


def zero_resource_entry(gfx: bytes, resource: int, frame: int) -> tuple[int, int, int]:
    base = struct.unpack_from("<I", gfx, resource * 4)[0]
    entry = struct.unpack_from("<I", gfx, base + frame * 4)[0]
    return base, entry & 0xFFFFF, entry >> 20


def render_zero_frame(words: list[int], tile_count: int, pieces: list[dict], palette_words: list[int],
                      facing: int, output_dir: Path, resource: int, frame: int,
                      subtable: int) -> dict:
    unresolved_tiles = sorted({piece["tile_index"] for piece in pieces if piece["tile_index"] >= tile_count})
    metadata = {"character": "Zero", "graphics_resource": resource, "frame_id": frame,
                "frame_subtable": subtable, "renderer_source": "src/pc/placeholder.c:func_80024334",
                "texture_base": "0x0500", "palette_base": "0x7800", "facing_flag_unk15": facing,
                "active_texture_remap_flags": 0, "tile_count_uploaded_by_this_frame": tile_count,
                "piece_count": len(pieces), "pieces": [],
                "status": "unresolved_resident_vram_tiles" if unresolved_tiles else "resolved",
                "missing_tiles": unresolved_tiles}
    for order, piece in enumerate(pieces):
        tile = piece["tile_index"]
        entry = {**piece, "draw_order": order,
                 "screen_relative_x": -piece["dx"] - 16 if facing else piece["dx"],
                 "screen_relative_y": piece["dy"],
                 "texture_index": 0x500 + tile,
                 "texture_vram_rect": x_batch.tile_rect(tile),
                 "texture_horizontal_flip": bool((piece["flags"] & 0x40) ^ facing),
                 "texture_vertical_flip": bool(piece["flags"] & 0x80),
                 "clut": f"0x{0x7800 + piece['clut_delta']:04X}",
                 "palette_word_offset": piece["clut_delta"] * 16}
        metadata["pieces"].append(entry)
    if unresolved_tiles:
        metadata["missing_tile_details"] = [
            {"tile_index": tile, "vram_rect": x_batch.tile_rect(tile),
             "reason": "piece references texture tile outside this frame's decoded upload; resident VRAM state required"}
            for tile in unresolved_tiles]
        output_dir.mkdir(parents=True, exist_ok=True)
        for item, piece in zip(metadata["pieces"], pieces):
            if piece["tile_index"] >= tile_count:
                continue
            palette_start = item["palette_word_offset"]
            if palette_start + 16 > len(palette_words):
                continue
            colors = [archive.color_from_bgr555(v) for v in palette_words[palette_start:palette_start + 16]]
            part = Image.new("RGBA", (16, 16))
            for py in range(16):
                for px in range(16):
                    ci = x_batch.pixel(words, piece["tile_index"], tile_count, px, py)
                    ox = 15 - px if item["texture_horizontal_flip"] else px
                    oy = 15 - py if item["texture_vertical_flip"] else py
                    part.putpixel((ox, oy), (*colors[ci], 0 if ci == 0 else 255))
            piece_name = f"frame_{frame:03d}_piece_{item['draw_order']:02d}_tile{piece['tile_index']}_available.png"
            save_image_preserving_existing(part, output_dir / piece_name)
            item["available_piece_png"] = piece_name
        write_json_preserving_existing(output_dir / f"frame_{frame:03d}.json", metadata)
        return metadata
    if not pieces:
        metadata["status"] = "empty_frame"
        return metadata
    left = min(item["screen_relative_x"] for item in metadata["pieces"])
    right = max(item["screen_relative_x"] + 16 for item in metadata["pieces"])
    top = min(item["screen_relative_y"] for item in metadata["pieces"])
    bottom = max(item["screen_relative_y"] + 16 for item in metadata["pieces"])
    canvas = Image.new("RGBA", (right - left, bottom - top), (0, 0, 0, 0))
    output_dir.mkdir(parents=True, exist_ok=True)
    for item, piece in zip(metadata["pieces"], pieces):
        palette_start = item["palette_word_offset"]
        if palette_start + 16 > len(palette_words):
            metadata["status"] = "unresolved_palette_bounds"
            metadata["palette_error"] = f"CLUT delta {piece['clut_delta']} exceeds {len(palette_words)} palette words"
            write_json_preserving_existing(output_dir / f"frame_{frame:03d}.json", metadata)
            return metadata
        colors = [archive.color_from_bgr555(v) for v in palette_words[palette_start:palette_start + 16]]
        part = Image.new("RGBA", (16, 16))
        for py in range(16):
            for px in range(16):
                ci = x_batch.pixel(words, piece["tile_index"], tile_count, px, py)
                ox = 15 - px if item["texture_horizontal_flip"] else px
                oy = 15 - py if item["texture_vertical_flip"] else py
                part.putpixel((ox, oy), (*colors[ci], 0 if ci == 0 else 255))
        canvas.alpha_composite(part, (item["screen_relative_x"] - left,
                                     item["screen_relative_y"] - top))
        piece_name = f"frame_{frame:03d}_piece_{item['draw_order']:02d}_tile{piece['tile_index']}.png"
        save_image_preserving_existing(part, output_dir / piece_name)
        item["piece_png"] = piece_name
    metadata["canvas_bounds"] = [left, top, right, bottom]
    metadata["dimensions"] = list(canvas.size)
    image_name = f"frame_{frame:03d}.png"
    save_image_preserving_existing(canvas, output_dir / image_name)
    metadata["assembled_png"] = image_name
    write_json_preserving_existing(output_dir / f"frame_{frame:03d}.json", metadata)
    return metadata


def export_zero_frames(root: Path, sections: dict[int, bytes], animations: list[dict],
                       selectors: list[int]) -> dict:
    gfx, frames, palette_bank = sections[2], sections[3], sections[9]
    palette_words = list(struct.unpack(f"<{len(palette_bank)//2}H", palette_bank[:len(palette_bank)//2*2]))
    selected: dict[tuple[int, int], tuple[int, int]] = {}
    for animation in animations:
        animation_id = animation["animation_id"]
        resource = int(bool(selectors[animation_id]))
        subtable = 5 if resource else 0
        for step in animation["steps"]:
            selected[(resource, step["frame_id"])] = (subtable, animation_id)
    resource_counts = {}
    frame_records = {}
    for resource in (0, 1):
        base = struct.unpack_from("<I", gfx, resource * 4)[0]
        first = struct.unpack_from("<I", gfx, base)[0]
        resource_counts[resource] = (first & 0xFFFFF) // 4
    out_root = root / "zero/sprites/assembled_frames"
    for (resource, frame), (subtable, _animation_id) in sorted(selected.items()):
        base, payload_offset, tile_count = zero_resource_entry(gfx, resource, frame)
        words = archive.decompress_gfx(gfx, base + payload_offset, tile_count * 64)
        words_raw = struct.pack(f"<{len(words)}H", *words)
        payload_dir = root / f"zero/sprites/decoded_payloads/resource_{resource}"
        payload_dir.mkdir(parents=True, exist_ok=True)
        payload_path = payload_dir / f"frame_{frame:03d}.words.bin"
        if payload_path.exists() and payload_path.read_bytes() != words_raw:
            raise SystemExit(f"decoded Zero payload changed; refusing overwrite: {payload_path}")
        if not payload_path.exists():
            payload_path.write_bytes(words_raw)
        pieces = archive.decode_frame_table(frames, subtable, frame)
        render_dir = out_root / f"resource_{resource}"
        record = render_zero_frame(words, tile_count, pieces, palette_words, 0,
                                   render_dir, resource, frame, subtable)
        record["graphics_resource_base"] = base
        record["compressed_payload_offset"] = base + payload_offset
        record["decoded_payload_path"] = str(payload_path.relative_to(root))
        record["decoded_payload_sha256"] = sha256(words_raw)
        frame_records[f"{resource}:{frame}"] = record

    anim_dir = root / "zero/animations"
    sequence_dir = anim_dir / "contact_sheets"
    sequence_dir.mkdir(parents=True, exist_ok=True)
    step_manifest = []
    for animation in animations:
        resource = int(bool(selectors[animation["animation_id"]]))
        rows = animation["steps"]
        cols, cell_w, cell_h = 4, 160, 112
        sheet = Image.new("RGB", (cols * cell_w,
                                   ((len(rows) + cols - 1) // cols) * cell_h), (38, 40, 48))
        draw = ImageDraw.Draw(sheet)
        for step in rows:
            frame = step["frame_id"]
            record = frame_records[f"{resource}:{frame}"]
            step.update({"graphics_resource": resource, "frame_subtable": 5 if resource else 0,
                         "render_status": record["status"],
                         "frame_png": record.get("assembled_png")})
            col, row = step["step"] % cols, step["step"] // cols
            x, y = col * cell_w, row * cell_h
            draw.text((x + 4, y + 3), f"anim {animation['animation_id_hex']} step {step['step']:02d} / frame {frame}", fill="white")
            if record["status"] == "resolved":
                path = out_root / f"resource_{resource}" / record["assembled_png"]
                image = Image.open(path).convert("RGBA")
                scale = min(142 / image.width, 76 / image.height)
                thumb = image.resize((max(1, round(image.width * scale)), max(1, round(image.height * scale))), Image.Resampling.NEAREST)
                sheet.paste(thumb, (x + 5, y + 25), thumb)
            else:
                draw.rectangle((x + 5, y + 24, x + 150, y + 106), fill=(82, 34, 40))
                draw.text((x + 9, y + 34), record["status"], fill=(255, 220, 220))
                draw.text((x + 9, y + 52), f"missing tiles {record.get('missing_tiles', [])}", fill=(255, 220, 220))
        filename = f"animation_{animation['animation_id']:02x}.png"
        save_image_preserving_existing(sheet, sequence_dir / filename)
        animation["graphics_resource"] = resource
        animation["frame_subtable"] = 5 if resource else 0
        animation["contact_sheet"] = str((sequence_dir / filename).relative_to(root))
        step_manifest.extend({"animation_id": animation["animation_id"], **step} for step in rows)
    write_json_preserving_existing(anim_dir / "animation_inventory_with_render_mapping.json", animations)
    write_json_preserving_existing(anim_dir / "animation_render_mapping.json", {
        "source_selector": "D_8011AF60[0x90]", "selector_nonzero_selects": {"graphics_resource": 1, "sprite_frame_slot": 5},
        "selector_zero_selects": {"graphics_resource": 0, "sprite_frame_slot": 0},
        "renderer_texture_base": "0x0500", "renderer_clut_base": "0x7800",
        "source_renderer": "src/pc/placeholder.c:func_80024334",
        "frames": list(frame_records.values())})
    missing = [r for r in frame_records.values() if r["status"] != "resolved"]
    write_json_preserving_existing(root / "unresolved/resident_vram_dependencies/zero_saber_frames.json", missing)
    palette_json = {"source_archive_slot": 9, "palette_count_16color": len(palette_words) // 16,
                    "source_sha256": sha256(palette_bank),
                    "palettes": [{"index": i, "bgr555_words": palette_words[i*16:(i+1)*16],
                                  "rgb": [list(archive.color_from_bgr555(v)) for v in palette_words[i*16:(i+1)*16]]}
                                 for i in range(len(palette_words) // 16)]}
    write_json_preserving_existing(root / "zero/palettes/decoded_palette_bank.json", palette_json)
    return {"unique_resource_frame_pairs": len(frame_records),
            "normal_resource_frames": sum(1 for record in frame_records.values() if record["graphics_resource"] == 0),
            "saber_resource_frames": sum(1 for record in frame_records.values() if record["graphics_resource"] == 1),
            "resolved_frame_count": len(frame_records) - len(missing),
            "resident_vram_unresolved_frame_count": len(missing),
            "resident_vram_unresolved_frames": [{"resource": f["graphics_resource"], "frame_id": f["frame_id"],
                                                  "missing_tiles": f["missing_tiles"]} for f in missing],
            "contact_sheet_count": len(animations), "palette_count": len(palette_words) // 16}


def export_zero_raw(root: Path, profile: dict) -> dict:
    sections, meta = parse_archive_profile(profile)
    base = root / "zero"
    gfx_files = write_source_slots(base / "sprites", "PL01_U", sections, (2, 3))
    palette_files = write_source_slots(base / "palettes", "PL01_U", sections, (9,))
    source = SOURCE / "player_animations_2.c"
    animations = parse_animation_tables(source, "D_8011AFF0")
    selector_values = parse_zero_selectors(source)
    selector_text = source.read_text()
    # Keep animation/frame ordering exactly as declared by D_8011AFF0.
    referenced = sorted({step["frame_id"] for anim in animations for step in anim["steps"]})
    # Table 0 is the standard Zero frame table; generic renderer func_80024334
    # is assembly-only, so retain descriptors without claiming a full assembly.
    pieces, unresolved = [], []
    frames = sections[3]
    for frame in referenced:
        try:
            decoded = archive.decode_frame_table(frames, 0, frame)
            pieces.append({"frame_id": frame, "candidate_subtable": 0,
                           "pieces": decoded, "assembly_status": "descriptor_export_only_renderer_mapping_unverified"})
        except ValueError as exc:
            unresolved.append({"frame_id": frame, "reason": str(exc)})
    selector = []
    marker = selector_text.find("D_8011AF60[0x90]")
    if marker >= 0:
        # Store raw source declaration; parsing its C initializer is intentionally avoided here.
        selector = selector_text[marker:selector_text.find("};", marker) + 2]
    anim_dir = base / "animations"
    anim_dir.mkdir(parents=True, exist_ok=True)
    write_json_preserving_existing(anim_dir / "animation_inventory.json", animations)
    # Keep the earlier candidate-named report intact; this one records selected tables.
    write_json_preserving_existing(anim_dir / "animation_frame_pieces_selected.json",
        {"source_archive": meta["path"], "source_slot": 3,
         "mapping_source": "D_8011AF60 selector chooses table 0 or table 5",
         "frames": pieces, "unresolved": unresolved})
    write_bytes_preserving_existing(anim_dir / "saber_animation_selector_source.txt", (selector + "\n").encode())
    rendered = export_zero_frames(root, sections, animations, selector_values)
    return {"profile_id": profile["id"], "archive": meta, "graphics_and_frame_slots": gfx_files,
            "palette_slots": palette_files, "animation_count": len(animations),
            "animation_steps": sum(len(a["steps"]) for a in animations),
            "unique_referenced_frames": len(referenced), "candidate_frame_descriptors": len(pieces),
            "unresolved_frame_descriptors": unresolved, **rendered,
            "inventory": str((anim_dir / "animation_inventory_with_render_mapping.json").relative_to(root)),
            "descriptor_file": str((anim_dir / "animation_frame_pieces_candidate_subtable_0.json").relative_to(root)),
            "renderer_status": "piece renderer recovered from src/pc/placeholder.c; stateful VRAM-dependent saber frames withheld"}


def parse_animation_tables(source: Path, table_symbol: str) -> list[dict]:
    """Parse a 144-entry animation pointer table without assuming X's symbol."""
    text = source.read_text()
    arrays: dict[str, list[tuple[int, int, int, int]]] = {}
    for name, _size, body in re.findall(
            r"union AnimationStep\s+(\w+)\[(\d+)\]\s*=\s*\{(.*?)\};", text, re.S):
        rows = re.findall(r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(0x[\da-fA-F]+|\d+)\s*\}", body)
        arrays[name] = [tuple(int(v, 0) for v in row) for row in rows]
    match = re.search(rf"{re.escape(table_symbol)}\[144\]\s*=\s*\{{(.*?)\}};", text, re.S)
    if not match:
        raise ValueError(f"could not find {table_symbol}[144] in {source}")
    expressions = [part.strip() for part in match.group(1).split(",") if part.strip()]
    if len(expressions) != 144:
        raise ValueError(f"{table_symbol} has {len(expressions)} entries, expected 144")
    result = []
    for animation_id, expression in enumerate(expressions):
        name = expression.lstrip("&").split("[")[0]
        offset = int(re.search(r"\[(\d+)\]", expression).group(1)) if "[" in expression else 0
        if name not in arrays or not arrays[name][offset:]:
            raise ValueError(f"{table_symbol} animation 0x{animation_id:02X} has unresolved table {expression}")
        result.append({"animation_id": animation_id, "animation_id_hex": f"0x{animation_id:02X}",
                       "source_table": expression,
                       "steps": [{"step": i, "duration": d, "event": e,
                                  "relative_step": rel, "frame_id": frame}
                                 for i, (d, e, rel, frame) in enumerate(arrays[name][offset:])]})
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profiles", type=Path, default=TOOLS / "character_extraction_profiles.json")
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--resume", action="store_true",
                        help="continue an interrupted run without overwriting existing profile outputs")
    args = parser.parse_args()
    ensure_empty_destination(args.out_dir, args.resume)
    make_layout(args.out_dir)
    profiles = json.loads(args.profiles.read_text())["profiles"]
    by_id = {item["id"]: item for item in profiles}
    required = {"x_normal", "x_fourth_armor", "x_alternate_resources", "zero"}
    if set(by_id) != required:
        raise SystemExit(f"profile set mismatch; expected {sorted(required)}, got {sorted(by_id)}")

    # Stage A: validate and export the two verified PL00 rendering configurations.
    x_records = []
    for profile_id, folder in (("x_normal", "x/normal"), ("x_fourth_armor", "x/fourth_armor")):
        x_records.append(run_x_profile(args.out_dir, by_id[profile_id], args.out_dir / folder))
    normal, fourth = x_records
    if normal["animation_count"] != fourth["animation_count"] or normal["resolved_frames"] != fourth["resolved_frames"]:
        raise SystemExit("X armor profile validation failed: coverage differs")

    # Keep common indexed graphics, alternate resources and Zero source data distinct.
    pl00_sections, pl00_meta = parse_archive_profile(by_id["x_normal"])
    shared_slot_files = write_source_slots(args.out_dir / "shared/graphics", "PL00_U", pl00_sections, (2, 3))
    palette_files = write_source_slots(args.out_dir / "shared/palettes", "PL00_U", pl00_sections, (9,))
    x_animations = x_inventory.parse_animation_tables(SOURCE / "player_animations.c")
    x_frame_count = max(step["frame_id"] for anim in x_animations for step in anim["steps"]) + 1
    decoded_gfx = export_decoded_x_graphics(args.out_dir, Path(by_id["x_normal"]["archive"]),
                                            pl00_meta, x_frame_count)
    (args.out_dir / "x/shared_graphics/decoded_payload_inventory.json").write_text(json.dumps(decoded_gfx, indent=2) + "\n")
    alternate_record = export_unclassified_archive(args.out_dir, by_id["x_alternate_resources"])
    alternate_record.update(export_pl02_candidate(args.out_dir, by_id["x_alternate_resources"],
        x_frame_count, sorted({step["frame_id"] for animation in x_animations for step in animation["steps"]})))
    zero_record = export_zero_raw(args.out_dir, by_id["zero"])
    archive_slots, palette_inventory = export_all_archive_slots(args.out_dir, by_id)
    table_records = [
        export_all_frame_tables(args.out_dir, "x_normal_PL00", Path(by_id["x_normal"]["archive"]),
            args.out_dir / "shared/metadata/PL00_all_sprite_frame_tables.json"),
        export_all_frame_tables(args.out_dir, "x_alternate_PL02", Path(by_id["x_alternate_resources"]["archive"]),
            args.out_dir / "x/alternate_resources/PL02_all_sprite_frame_tables.json"),
        export_all_frame_tables(args.out_dir, "zero_PL01", Path(by_id["zero"]["archive"]),
            args.out_dir / "zero/animations/PL01_all_sprite_frame_tables.json"),
    ]
    x_missing_tiles = export_x_missing_tile_report(args.out_dir,
        Path(by_id["x_normal"]["archive"]), list(range(175, 183)))
    resource_records = [
        export_graphics_resources(args.out_dir, "PL00 shared X/player resources",
            Path(by_id["x_normal"]["archive"]), "x/shared_graphics/resources"),
        export_graphics_resources(args.out_dir, "PL02 alternate X resources, identity unclassified",
            Path(by_id["x_alternate_resources"]["archive"]), "x/alternate_resources/all_graphics_resources"),
        export_graphics_resources(args.out_dir, "PL01 Zero resources",
            Path(by_id["zero"]["archive"]), "zero/sprites/all_graphics_resources"),
    ]
    source_refs = audit_player_resource_references()
    x_refs = [entry for entry in source_refs if "/weapons/" in entry["source_file"] or "/visuals/" in entry["source_file"]]
    zero_refs = [entry for entry in source_refs if "zero" in Path(entry["source_file"]).name.lower() or "D_8011AF60" in entry["source_line"]]
    write_json_preserving_existing(args.out_dir / "x/weapons_effects/source_resource_references.json",
        {"archive_resource_slots": {"graphics": 2, "sprite_frame_tables": 3, "palettes": 9},
         "reference_semantics": "literal resource/table indices recovered from player weapon and visual source; filenames identify code owners, not guaranteed visual armor/classification",
         "references": x_refs, "graphics_resource_inventory": resource_records[0],
         "sprite_frame_table_inventory": table_records[0]})
    write_json_preserving_existing(args.out_dir / "zero/weapons_effects/source_resource_references.json",
        {"archive_resource_slots": {"graphics": 2, "sprite_frame_tables": 3, "palettes": 9},
         "references": zero_refs, "graphics_resource_inventory": resource_records[2],
         "sprite_frame_table_inventory": table_records[2]})

    # The X animation extractor provides exact step order and duplicates by profile.
    master_rows = []
    for profile_id, folder in (("x_normal", "x/normal"), ("x_fourth_armor", "x/fourth_armor")):
        report = json.loads((args.out_dir / folder / "coverage_report.json").read_text())
        for anim in report["animations"]:
            for step in anim["steps"]:
                master_rows.append({"profile_id": profile_id, "character": "X",
                    "animation_id": anim["animation_id"], "animation_id_hex": anim["animation_id_hex"],
                    "step": step["step"], "frame_id": step["frame_id"],
                    "status": step["status"], "source_archive": pl00_meta["path"],
                    "source_animation_table": "D_80119DF0[144]", "arm_type": report["arm_type"],
                    "arm_clut": "0x7843" if profile_id == "x_normal" else "0x7844"})
    for anim in json.loads((args.out_dir / zero_record["inventory"]).read_text()):
        for step in anim["steps"]:
            master_rows.append({"profile_id": "zero", "character": "Zero",
                "animation_id": anim["animation_id"], "animation_id_hex": anim["animation_id_hex"],
                "step": step["step"], "frame_id": step["frame_id"],
                "status": step.get("render_status", "metadata_only"), "source_archive": zero_record["archive"]["path"],
                "source_animation_table": "D_8011AFF0[144]", "arm_type": "", "arm_clut": ""})
    for anim in x_animations:
        for step in anim["steps"]:
            master_rows.append({"profile_id": "x_alternate_resources", "character": "X",
                "animation_id": anim["animation_id"], "animation_id_hex": anim["animation_id_hex"],
                "step": step["step"], "frame_id": step["frame_id"],
                "status": "metadata_only_configuration_unclassified", "source_archive": alternate_record["archive"]["path"],
                "source_animation_table": "D_80119DF0[144] candidate mapping", "arm_type": "unclassified", "arm_clut": "unclassified"})
    inventory_dir = args.out_dir / "inventory"
    fields = ["profile_id", "character", "animation_id", "animation_id_hex", "step", "frame_id",
              "status", "source_archive", "source_animation_table", "arm_type", "arm_clut"]
    with (inventory_dir / "master_inventory.csv").open("w", newline="") as fp:
        writer = csv.DictWriter(fp, fieldnames=fields)
        writer.writeheader()
        writer.writerows(master_rows)
    master = {"schema_version": 1, "row_semantics": "one row per declared animation step; unresolved and metadata-only rows retained",
              "entries": master_rows, "profiles": [*x_records, alternate_record, zero_record],
              "shared_source_slots": shared_slot_files, "palette_source_slots": palette_files,
              "decoded_shared_graphics": "x/shared_graphics/decoded_payload_inventory.json"}
    (inventory_dir / "master_inventory.json").write_text(json.dumps(master, indent=2) + "\n")

    coverage = {"animation_step_rows": len(master_rows),
        "x_normal": normal, "x_fourth_armor": fourth,
        "x_alternate_resources": alternate_record, "zero": zero_record,
        "shared_graphics_decoded_payloads": decoded_gfx["decoded_count"],
        "shared_graphics_decode_errors": decoded_gfx["errors"],
        "archive_slot_count": len(archive_slots),
        "palette_archives": len(palette_inventory["archives"]),
        "all_frame_table_inventory": table_records,
        "all_graphics_resource_inventory": resource_records,
        "x_missing_tile_report": x_missing_tiles,
        "player_weapon_visual_source_reference_count": len(x_refs),
        "zero_source_reference_count": len(zero_refs),
        "limitations": [
            "X frames 175–182 need prior resident VRAM data; no missing pixels were synthesized.",
            "PL02 resource ownership is left unclassified; all graphics resources and frame tables are decoded without armor inference.",
            "Zero normal frames use the recovered PC-side renderer mapping; saber frames with out-of-payload tiles remain unresolved pending sequence-synchronized resident VRAM state.",
            "Weapon/effect source references, all graphics resources, and all frame-table pieces are inventoried; CLUT-specific assembled renders remain unverified for non-player effects."
        ]}
    (inventory_dir / "extraction_coverage.json").write_text(json.dumps(coverage, indent=2) + "\n")
    metadata = {"profiles": profiles, "archives": {"PL00_U": pl00_meta},
                "tool": str(Path(__file__).relative_to(ROOT)),
                "source_decompilation": str(SOURCE),
                "shared_raw_slot_files": shared_slot_files, "shared_palette_slot_files": palette_files,
                "all_archive_slots": "shared/metadata/archive_slot_inventory.json",
                "palette_bank_inventory": "shared/palettes/palette_bank_inventory.json",
                "frame_table_inventory": table_records,
                "graphics_resource_inventory": resource_records,
                "x_missing_tile_report": x_missing_tiles}
    (args.out_dir / "shared/metadata/source_manifest.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"Extraction complete: {args.out_dir}")
    print(f"X Normal/Fourth: {normal['resolved_frames']} frames resolved, {normal['unresolved_frames']} unresolved each")
    print(f"Zero: {zero_record['animation_count']} animations / {zero_record['animation_steps']} steps; "
          f"{zero_record['resolved_frame_count']} resource-frame pairs assembled, "
          f"{zero_record['resident_vram_unresolved_frame_count']} resident-VRAM dependencies unresolved")
    print(f"Master inventory: {len(master_rows)} animation-step rows")


if __name__ == "__main__":
    main()
