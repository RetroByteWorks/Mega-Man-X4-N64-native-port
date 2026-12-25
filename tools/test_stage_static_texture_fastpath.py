#!/usr/bin/env python3
"""Regression checks for the validated static CI4 texture fast path."""

from __future__ import annotations

import runpy
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
STAGE = ROOT / "filesystem/stages/ST00_00_X.stg"
M = runpy.run_path(str(ROOT / "tools/test_stg0_renderer_cache.py"))

PAGE_COUNT = 8
PALETTE_BANK_COUNT = 128
METADATA_BYTES = 20


def cache_metadata(stage: bytes) -> list[tuple[int, int]]:
    sections = [
        (M["be32"](stage, 0x40 + index * 8),
         M["be32"](stage, 0x44 + index * 8))
        for index in range(7)
    ]
    cache_offset, _ = sections[6]
    cache = stage[cache_offset:]
    metadata_offset = M["be32"](cache, 0x24)
    tile_count = M["be32"](cache, 0x10)
    return [
        (cache[metadata_offset + index * METADATA_BYTES + 12],
         cache[metadata_offset + index * METADATA_BYTES + 13])
        for index in range(tile_count)
    ]


def valid_static_metadata(record: tuple[int, int]) -> bool:
    page, palette_bank = record
    return page < PAGE_COUNT and palette_bank < PALETTE_BANK_COUNT


def main() -> int:
    stage = STAGE.read_bytes()
    records = cache_metadata(stage)
    assert records, "expected non-empty renderer metadata"
    assert all(valid_static_metadata(record) for record in records)

    malformed_page = list(records)
    malformed_page[0] = (PAGE_COUNT, malformed_page[0][1])
    assert not valid_static_metadata(malformed_page[0])

    malformed_palette = list(records)
    malformed_palette[0] = (malformed_palette[0][0], PALETTE_BANK_COUNT)
    assert not valid_static_metadata(malformed_palette[0])

    # Model a runtime refresh/rebuild: the independently reconstructed cache
    # must preserve the same validated page and palette fields each time.
    sections = [
        (M["be32"](stage, 0x40 + index * 8),
         M["be32"](stage, 0x44 + index * 8))
        for index in range(7)
    ]
    layout = stage[sections[0][0]:sections[0][0] + sections[0][1]]
    ordering = stage[sections[1][0]:sections[1][0] + sections[1][1]]
    blocks = stage[sections[2][0]:sections[2][0] + sections[2][1]]
    descriptors = stage[sections[3][0]:sections[3][0] + sections[3][1]]
    rebuilt_a = M["reconstruct"](layout, blocks, descriptors, ordering, stage[0x12])[0]
    rebuilt_b = M["reconstruct"](layout, blocks, descriptors, ordering, stage[0x12])[0]
    assert rebuilt_a == rebuilt_b
    assert all(valid_static_metadata((tile[9], tile[10])) for tile in rebuilt_a)

    source = (ROOT / "src/stage_renderer.c").read_text()
    static_start = source.index("static void stage_renderer_draw_internal")
    static_end = source.index(
        "static void stage_renderer_draw_phase_span_cpu_diagnostic",
        static_start,
    )
    static_path = source[static_start:static_end]
    dynamic_start = source.index("static uint32_t draw_stage_tiles")
    dynamic_path = source[dynamic_start:static_start]
    assert "stage_asset_texture_page(asset, page)" not in static_path
    assert "stage_asset_texture_page(asset, page)" in dynamic_path
    assert "texture_ci4 +" in static_path
    assert "palette_bank >= (int)asset->palette_bank_count" not in static_path
    assert "palette_bank >= (int)asset->palette_bank_count" in dynamic_path
    assert "tile->page >= renderer->asset->texture_page_count" in source
    assert "tile->palette_bank >= renderer->asset->palette_bank_count" in source
    assert "collect_stage_tile_metadata(renderer, tiles" in source
    assert "if (!build_tile_cache(renderer) || !build_spatial_visibility_index(renderer))" in source

    print("static texture fast-path regression: PASS "
          f"validated_records={len(records)} rebuilds=2 malformed_cases=2")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
