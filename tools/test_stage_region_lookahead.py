#!/usr/bin/env python3
"""Regression model for indexed-visible CI4 region lookahead.

The production renderer's lookahead clipping is a predicate only.  This test
replays the exact ST00 candidate order and region planner inputs with that
predicate enabled (pre-correction) and with it skipped only for indexed
visibility (post-correction).  It compares both planned upload regions and
the ordered tile submissions, including a full-scan fallback and overrides.
"""

from __future__ import annotations

import struct
from pathlib import Path


BUCKET_SIZE = 256
BUCKET_COUNT_X = 32
BUCKET_COUNT_Y = 8
VIEWPORT_WIDTH = 320
VIEWPORT_HEIGHT = 240
REGION_TILE_SIZE = 16
REGION_TILE_BYTES = 128
REGION_MAX_TILES = 16
REGION_TMEM_BYTES = 2048


def be16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">H", data, offset)[0]


def be_i16(data: bytes, offset: int) -> int:
    return struct.unpack_from(">h", data, offset)[0]


def be32(data: bytes, offset: int) -> int:
    return struct.unpack_from(">I", data, offset)[0]


def trunc_div(value: int, divisor: int) -> int:
    return value // divisor if value >= 0 else -((-value) // divisor)


def fixed_half(value: int) -> int:
    product = value * 128
    product += 128 if product >= 0 else -128
    return trunc_div(product, 256)


def bucket_range(coordinate: int, extent: int, limit: int):
    end = coordinate + extent - 1
    if extent <= 0 or end < 0 or coordinate >= limit * BUCKET_SIZE:
        return None
    coordinate = max(coordinate, 0)
    end = min(end, limit * BUCKET_SIZE - 1)
    first = coordinate // BUCKET_SIZE
    last = end // BUCKET_SIZE
    return (first, last) if first <= last < limit else None


def load_stage(path: Path):
    data = path.read_bytes()
    if data[:4] != b"STG0":
        raise AssertionError("STG0 asset missing")
    cache_offset = be32(data, 0x40 + 6 * 8)
    cache = data[cache_offset:]
    metadata_offset = be32(cache, 0x24)
    bucket_offset = be32(cache, 0x28)
    spatial_offset = be32(cache, 0x2C)
    tile_count = be32(cache, 0x10)
    spatial_count = be32(cache, 0x14)
    tiles = []
    for index in range(tile_count):
        offset = metadata_offset + index * 20
        tiles.append({
            "x": be_i16(cache, offset),
            "y": be_i16(cache, offset + 2),
            "layer": cache[offset + 8],
            "phase": cache[offset + 10],
            "page": cache[offset + 12],
            "bank": cache[offset + 13],
            "u": cache[offset + 14],
            "v": cache[offset + 15],
        })
    offsets = [be32(cache, bucket_offset + index * 4)
               for index in range(BUCKET_COUNT_X * BUCKET_COUNT_Y + 1)]
    spatial = [be16(cache, spatial_offset + index * 2)
               for index in range(spatial_count)]
    return tiles, offsets, spatial


def effective_cameras(camera_x: int, camera_y: int):
    return ((camera_x, camera_y), (camera_x, camera_y),
            (fixed_half(camera_x), camera_y))


def tile_visible(tile, camera, width=VIEWPORT_WIDTH, height=VIEWPORT_HEIGHT):
    camera_x, camera_y = camera
    return (tile["x"] + 16 > camera_x and tile["x"] < camera_x + width and
            tile["y"] + 16 > camera_y and tile["y"] < camera_y + height)


def collect_candidates(tiles, offsets, spatial, camera_x, camera_y):
    cameras = effective_cameras(camera_x, camera_y)
    indices = set()
    for layer, (layer_camera_x, layer_camera_y) in enumerate(cameras):
        x_range = bucket_range(layer_camera_x, VIEWPORT_WIDTH,
                               BUCKET_COUNT_X)
        y_range = bucket_range(layer_camera_y, VIEWPORT_HEIGHT,
                               BUCKET_COUNT_Y)
        if not x_range or not y_range:
            continue
        for bucket_y in range(y_range[0], y_range[1] + 1):
            for bucket_x in range(x_range[0], x_range[1] + 1):
                bucket = bucket_y * BUCKET_COUNT_X + bucket_x
                for index in spatial[offsets[bucket]:offsets[bucket + 1]]:
                    if tiles[index]["layer"] == layer:
                        indices.add(index)
    return [index for index in sorted(indices)
            if tile_visible(tiles[index], cameras[tiles[index]["layer"]])]


def source_valid(source):
    page, u, v = source
    return (u % 16 == 0 and v % 16 == 0 and
            u + REGION_TILE_SIZE <= 256 and
            v + REGION_TILE_SIZE <= 256 and page >= 0)


def plan_region(sources, start=0):
    if start >= len(sources) or not source_valid(sources[start]):
        return None
    first = sources[start]
    direction_u = 0
    direction_v = 0
    count = 1
    while start + count < len(sources) and count < REGION_MAX_TILES:
        next_source = sources[start + count]
        if not source_valid(next_source) or next_source[0] != first[0]:
            break
        delta_u = next_source[1] - first[1]
        delta_v = next_source[2] - first[2]
        if delta_u == 0 and delta_v == 0:
            break
        if direction_u == 0 and direction_v == 0:
            if (delta_u, delta_v) not in ((16, 0), (-16, 0),
                                          (0, 16), (0, -16)):
                break
            direction_u = delta_u
            direction_v = delta_v
        if (delta_u != direction_u * count or
                delta_v != direction_v * count):
            break
        if (count + 1) * REGION_TILE_BYTES > REGION_TMEM_BYTES:
            break
        next_u = first[1] + direction_u * count
        next_v = first[2] + direction_v * count
        if next_u + 16 > 256 or next_v + 16 > 256:
            break
        count += 1
    if direction_u == 0 and direction_v == 0:
        return (first[0], first[1], first[2], 16, 16, 1, True)
    return (
        first[0],
        first[1] - (count - 1) * 16 if direction_u < 0 else first[1],
        first[2] - (count - 1) * 16 if direction_v < 0 else first[2],
        count * 16 if direction_u else 16,
        count * 16 if direction_v else 16,
        count,
        count == 1,
    )


def region_contains(region, source):
    return (region and source[0] == region[0] and
            source[1] >= region[1] and source[1] + 16 <= region[1] + region[3] and
            source[2] >= region[2] and source[2] + 16 <= region[2] + region[4])


def simulate(tiles, candidate_indices, camera_x, camera_y, phase,
             indexed_visibility, overrides, pre_correction):
    cameras = effective_cameras(camera_x, camera_y)
    iteration_count = (len(candidate_indices) if indexed_visibility
                       else len(tiles))
    regions = []
    submissions = []
    planner_invocations = 0
    lookahead_entries = 0
    lookahead_clipping_calls = 0
    resident = None

    for iteration in range(iteration_count):
        index = candidate_indices[iteration] if indexed_visibility else iteration
        tile = tiles[index]
        if tile["phase"] != phase:
            continue
        key = (tile["layer"], tile["x"] // 16, tile["y"] // 16)
        if key in overrides:
            continue
        camera = cameras[tile["layer"]]
        if not tile_visible(tile, camera):
            continue

        source = (tile["page"], tile["u"], tile["v"])
        if not region_contains(resident, source):
            planner_invocations += 1
            sources = [source]
            lookahead = iteration + 1
            while (lookahead < iteration_count and
                   len(sources) < REGION_MAX_TILES):
                lookahead_entries += 1
                next_index = (candidate_indices[lookahead]
                              if indexed_visibility else lookahead)
                next_tile = tiles[next_index]
                if next_tile["phase"] != phase:
                    break
                next_key = (next_tile["layer"], next_tile["x"] // 16,
                            next_tile["y"] // 16)
                if next_key in overrides:
                    lookahead += 1
                    continue
                if pre_correction or not indexed_visibility:
                    lookahead_clipping_calls += 1
                    if not tile_visible(next_tile,
                                        cameras[next_tile["layer"]]):
                        lookahead += 1
                        continue
                sources.append((next_tile["page"], next_tile["u"],
                                next_tile["v"]))
                lookahead += 1
            resident = plan_region(sources)
            if resident is None:
                resident = (source[0], source[1], source[2], 16, 16, 1, True)
            regions.append(resident)
        screen_camera = cameras[tile["layer"]]
        submissions.append((index, phase, tile["x"] - screen_camera[0],
                            tile["y"] - screen_camera[1], *source))
    return (regions, submissions, planner_invocations, lookahead_entries,
            lookahead_clipping_calls)


def compare_case(tiles, offsets, spatial, camera, overrides, indexed):
    candidates = collect_candidates(tiles, offsets, spatial, *camera)
    before = []
    after = []
    for phase in (0, 1):
        before.append(simulate(tiles, candidates, *camera, phase, indexed,
                               overrides, True))
        after.append(simulate(tiles, candidates, *camera, phase, indexed,
                              overrides, False))
    before_regions = [region for result in before for region in result[0]]
    after_regions = [region for result in after for region in result[0]]
    before_submissions = [item for result in before for item in result[1]]
    after_submissions = [item for result in after for item in result[1]]
    assert before_regions == after_regions, (camera, indexed, "regions")
    assert before_submissions == after_submissions, (camera, indexed,
                                                      "submissions")
    before_clips = sum(result[4] for result in before)
    after_clips = sum(result[4] for result in after)
    if indexed:
        assert before_clips > 0 and after_clips == 0
    else:
        assert before_clips == after_clips and before_clips > 0
    return len(candidates), len(before_regions), before_clips, after_clips


def main() -> None:
    tiles, offsets, spatial = load_stage(
        Path("filesystem/stages/ST00_00_X.stg"))
    cameras = [(40, 256), (255, 256), (3000, 256), (3216, 256)]
    initial_candidates = collect_candidates(tiles, offsets, spatial, *cameras[0])
    overrides = {
        (tiles[index]["layer"], tiles[index]["x"] // 16,
         tiles[index]["y"] // 16)
        for index in (initial_candidates[0], initial_candidates[-1])
    }
    assert any(tiles[index]["layer"] == 2 for index in initial_candidates)
    assert effective_cameras(255, 256)[2][0] != 255

    cases = 0
    indexed_clips = 0
    fallback_clips = 0
    for camera in cameras:
        result = compare_case(tiles, offsets, spatial, camera, set(), True)
        indexed_clips += result[2]
        cases += 1
        result = compare_case(tiles, offsets, spatial, camera, overrides, True)
        indexed_clips += result[2]
        cases += 1
        result = compare_case(tiles, offsets, spatial, camera, overrides, False)
        fallback_clips += result[2]
        cases += 1
    assert indexed_clips > 0
    assert fallback_clips > 0
    print("stage region lookahead regression: PASS "
          f"cases={cases} indexed_clips_removed={indexed_clips} "
          f"fallback_clips_retained={fallback_clips}")


if __name__ == "__main__":
    main()
