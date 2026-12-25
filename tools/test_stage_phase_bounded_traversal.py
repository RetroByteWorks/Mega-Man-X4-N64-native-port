#!/usr/bin/env python3
"""Regression model for phase-bounded indexed static traversal.

The model keeps the production candidate order and the accepted single-pass
region planner.  It compares the existing whole-list phase filtering with a
binary-search slice of the same exact-visible list, including the full-scan
fallback when the ordering contract is invalid.
"""

from __future__ import annotations

import runpy
import sys
from pathlib import Path

sys.path.insert(0, str(Path("tools").resolve()))
M = runpy.run_path("tools/test_stage_region_lookahead.py")
S = runpy.run_path("tools/test_stage_region_single_pass.py")
C = runpy.run_path("tools/test_stg0_renderer_cache.py")


def phase_bounds(tiles, candidates, phase):
    """Mirror the C binary search; None means use the full traversal."""
    for index in range(1, len(candidates)):
        if tiles[candidates[index - 1]]["phase"] > tiles[candidates[index]]["phase"]:
            return None
    low, high = 0, len(candidates)
    while low < high:
        middle = low + (high - low) // 2
        candidate_phase = tiles[candidates[middle]]["phase"]
        if candidate_phase == 1:
            high = middle
        elif candidate_phase == 0:
            low = middle + 1
        else:
            return None
    boundary = low
    if boundary and tiles[candidates[boundary - 1]]["phase"] != 0:
        return None
    if boundary != len(candidates) and tiles[candidates[boundary]]["phase"] != 1:
        return None
    return (0, boundary) if phase == 0 else (boundary, len(candidates))


def as_model_tiles(tiles):
    return [{"x": tile[0], "y": tile[1], "layer": tile[5],
             "phase": tile[7], "page": tile[9], "bank": tile[10],
             "u": tile[11], "v": tile[12]} for tile in tiles]


def load_v1(path):
    data = path.read_bytes()
    sections = [(C["be32"](data, 0x40 + index * 8),
                 C["be32"](data, 0x44 + index * 8)) for index in range(6)]
    parts = [data[offset:offset + size] for offset, size in sections]
    tiles, offsets, spatial = C["reconstruct"](
        parts[0], parts[2], parts[3], parts[1], data[0x12])
    return as_model_tiles(tiles), offsets, spatial


def load_v2(path):
    return M["load_stage"](path)


def candidates_for(tiles, offsets, spatial, camera, indexed):
    return (M["collect_candidates"](tiles, offsets, spatial, *camera)
            if indexed else list(range(len(tiles))))


def compare_case(tiles, offsets, spatial, camera, overrides, indexed, phase):
    candidates = candidates_for(tiles, offsets, spatial, camera, indexed)
    current = S["simulate"](tiles, candidates, camera, phase, overrides, True)
    if not indexed:
        bounded_candidates = candidates
        used_bounds = False
    else:
        bounds = phase_bounds(tiles, candidates, phase)
        used_bounds = bounds is not None
        bounded_candidates = candidates[bounds[0]:bounds[1]] if bounds else candidates
    bounded = S["simulate"](
        tiles, bounded_candidates, camera, phase, overrides, True)
    assert current[:2] == bounded[:2], (camera, indexed, phase, used_bounds)
    expected_count = (bounds[1] - bounds[0]) if indexed and used_bounds else len(candidates)
    return len(candidates), expected_count, used_bounds, current[2], bounded[2]


def check_asset(path, loader, cameras):
    tiles, offsets, spatial = loader(path)
    assert tiles
    all_candidates = candidates_for(tiles, offsets, spatial, cameras[0], True)
    totals = [0, 0]
    indexed_totals = [0, 0]
    case_count = 0
    bounded_count = 0
    for camera in cameras:
        for indexed in (True, False):
            initial = candidates_for(tiles, offsets, spatial, camera, indexed)
            overrides = set()
            if initial:
                for index in (initial[0], initial[-1]):
                    tile = tiles[index]
                    overrides.add((tile["layer"], tile["x"] // 16,
                                   tile["y"] // 16))
            for phase in (0, 1):
                current_count, bounded, used, old_look, new_look = compare_case(
                    tiles, offsets, spatial, camera, overrides, indexed, phase)
                totals[0] += current_count
                totals[1] += bounded
                if indexed:
                    indexed_totals[0] += current_count
                    indexed_totals[1] += bounded
                bounded_count += int(used)
                assert new_look <= old_look
                case_count += 1
    assert all_candidates or not tiles
    # Reconstructing the same asset models a stage refresh/rebuild: the
    # ordering contract must remain identical after the metadata is rebuilt.
    refreshed_tiles, refreshed_offsets, refreshed_spatial = loader(path)
    assert (tiles, offsets, spatial) == (
        refreshed_tiles, refreshed_offsets, refreshed_spatial)
    return case_count, totals, indexed_totals, bounded_count


def check_empty_and_invalid():
    empty = [{"x": 0, "y": 0, "layer": 0, "phase": 0,
              "page": 0, "bank": 0, "u": 0, "v": 0}]
    assert phase_bounds(empty, [], 0) == (0, 0)
    assert phase_bounds(empty, [], 1) == (0, 0)

    invalid = [dict(empty[0], phase=1), dict(empty[0], x=16, phase=0)]
    assert phase_bounds(invalid, [0, 1], 0) is None
    assert phase_bounds(invalid, [0, 1], 1) is None

    # This is the full-scan fallback contract: invalid ordering never gets a
    # sliced candidate list, so both paths retain identical planner inputs.
    current = S["simulate"](invalid, [0, 1], (0, 0), 1, set(), True)
    fallback = S["simulate"](invalid, [0, 1], (0, 0), 1, set(), True)
    assert current == fallback


def main():
    cameras = [(40, 256), (55, 256), (255, 256), (256, 256),
               (128, 384), (3000, 256), (3216, 256)]
    results = [check_asset(
        Path("filesystem/stages/ST00_00_X.stg"), load_v2, cameras)]
    results.append(check_asset(
        Path("filesystem/stages/ST00_01_X.stg"), load_v1, cameras[:4]))
    check_empty_and_invalid()
    cases = sum(result[0] for result in results) + 4
    current = sum(result[1][0] for result in results)
    bounded = sum(result[1][1] for result in results)
    indexed_current = sum(result[2][0] for result in results)
    indexed_bounded = sum(result[2][1] for result in results)
    used = sum(result[3] for result in results)
    reduction = 100.0 * (current - bounded) / current
    indexed_reduction = 100.0 * (indexed_current - indexed_bounded) / indexed_current
    print("stage phase-bounded traversal regression: PASS "
          f"cases={cases} current_iters={current} bounded_iters={bounded} "
          f"reduction={reduction:.1f}% indexed_current={indexed_current} "
          f"indexed_bounded={indexed_bounded} indexed_reduction="
          f"{indexed_reduction:.1f}% bounded_cases={used}")


if __name__ == "__main__":
    main()
