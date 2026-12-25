#!/usr/bin/env python3
"""Compare array-lookahead and streaming CI4 region planning.

The fixture is the actual ST00 RCCH metadata and spatial index.  The old model
collects up to sixteen descriptors before running the compatibility planner;
the new model feeds each descriptor to the authoritative incremental state
machine and stops on the first rejected source.
"""

from __future__ import annotations

import runpy
from pathlib import Path


M = runpy.run_path("tools/test_stage_region_lookahead.py")


def builder_begin(source):
    if not M["source_valid"](source):
        return None
    return {
        "first": source,
        "du": 0,
        "dv": 0,
        "count": 1,
    }


def builder_append(builder, source):
    if builder is None or builder["count"] >= M["REGION_MAX_TILES"]:
        return False
    if not M["source_valid"](source) or source[0] != builder["first"][0]:
        return False
    count = builder["count"]
    delta_u = source[1] - builder["first"][1]
    delta_v = source[2] - builder["first"][2]
    if delta_u == 0 and delta_v == 0:
        return False
    direction_u = builder["du"]
    direction_v = builder["dv"]
    if direction_u == 0 and direction_v == 0:
        if (delta_u, delta_v) not in ((16, 0), (-16, 0),
                                      (0, 16), (0, -16)):
            return False
        direction_u, direction_v = delta_u, delta_v
    if (delta_u != direction_u * count or
            delta_v != direction_v * count):
        return False
    if ((count + 1) * M["REGION_TILE_BYTES"] > M["REGION_TMEM_BYTES"]):
        return False
    next_u = builder["first"][1] + direction_u * count
    next_v = builder["first"][2] + direction_v * count
    if (next_u + 16 > 256 or next_v + 16 > 256):
        return False
    builder["du"], builder["dv"] = direction_u, direction_v
    builder["count"] += 1
    return True


def builder_finish(builder):
    first = builder["first"]
    count = builder["count"]
    if builder["du"] == 0 and builder["dv"] == 0:
        return (first[0], first[1], first[2], 16, 16, 1, True)
    return (
        first[0],
        first[1] - (count - 1) * 16 if builder["du"] < 0 else first[1],
        first[2] - (count - 1) * 16 if builder["dv"] < 0 else first[2],
        count * 16 if builder["du"] else 16,
        count * 16 if builder["dv"] else 16,
        count,
        count == 1,
    )


def planner_checks(sources):
    if not sources or not M["source_valid"](sources[0]):
        return 0
    builder = builder_begin(sources[0])
    checks = 0
    for source in sources[1:]:
        checks += 1
        if not builder_append(builder, source):
            break
    return checks


def simulate(tiles, candidates, camera, phase, overrides, streaming):
    cameras = M["effective_cameras"](*camera)
    resident = None
    regions = []
    submissions = []
    lookahead_entries = 0
    compatibility_evaluations = 0
    rejected_sources = 0

    for iteration, index in enumerate(candidates):
        tile = tiles[index]
        if tile["phase"] != phase:
            continue
        key = (tile["layer"], tile["x"] // 16, tile["y"] // 16)
        if key in overrides or not M["tile_visible"](
                tile, cameras[tile["layer"]]):
            continue
        source = (tile["page"], tile["u"], tile["v"])
        if not M["region_contains"](resident, source):
            sources = [source]
            builder = builder_begin(source) if streaming else None
            lookahead = iteration + 1
            while (lookahead < len(candidates) and
                   len(sources) < M["REGION_MAX_TILES"] and
                   (not streaming or (builder is not None and
                                      builder["count"] <
                                      M["REGION_MAX_TILES"]))):
                lookahead_entries += 1
                next_tile = tiles[candidates[lookahead]]
                if next_tile["phase"] != phase:
                    break
                next_key = (next_tile["layer"], next_tile["x"] // 16,
                            next_tile["y"] // 16)
                if next_key in overrides:
                    lookahead += 1
                    continue
                if not M["tile_visible"](
                        next_tile, cameras[next_tile["layer"]]):
                    lookahead += 1
                    continue
                next_source = (next_tile["page"], next_tile["u"],
                               next_tile["v"])
                if streaming:
                    compatibility_evaluations += 1
                    if not builder_append(builder, next_source):
                        rejected_sources += 1
                        break
                    sources.append(next_source)
                else:
                    sources.append(next_source)
                lookahead += 1
            if streaming:
                resident = builder_finish(builder)
            else:
                compatibility_evaluations += planner_checks(sources)
                resident = M["plan_region"](sources)
            if resident is None:
                resident = (source[0], source[1], source[2], 16, 16, 1, True)
            regions.append(resident)
        screen_camera = cameras[tile["layer"]]
        submissions.append((index, phase, tile["x"] - screen_camera[0],
                            tile["y"] - screen_camera[1], *source))
    return (regions, submissions, lookahead_entries,
            compatibility_evaluations, rejected_sources)


def compare_actual(tiles, offsets, spatial, camera, overrides, indexed):
    candidates = (M["collect_candidates"](tiles, offsets, spatial, *camera)
                  if indexed else list(range(len(tiles))))
    old = [simulate(tiles, candidates, camera, phase, overrides, False)
           for phase in (0, 1)]
    new = [simulate(tiles, candidates, camera, phase, overrides, True)
           for phase in (0, 1)]
    assert [x[0] for x in old] == [x[0] for x in new], (camera, indexed)
    assert [x[1] for x in old] == [x[1] for x in new], (camera, indexed)
    old_look = sum(x[2] for x in old)
    new_look = sum(x[2] for x in new)
    assert new_look <= old_look
    return (old_look, new_look,
            sum(x[3] for x in old), sum(x[3] for x in new),
            sum(x[4] for x in new))


def compare_synthetic():
    cases = [
        [(1, 0, 0), (1, 16, 0), (1, 32, 0), (2, 48, 0)],
        [(2, 0, 0), (2, 0, 16), (2, 0, 32), (2, 0, 48)],
        [(3, 0, 0), (3, 32, 0), (3, 48, 0), (3, 64, 0)],
        [(4, 0, index * 16) for index in range(16)] + [(4, 16, 0)],
    ]
    for sources in cases:
        old = M["plan_region"](sources)
        builder = builder_begin(sources[0])
        accepted = 1
        for source in sources[1:]:
            if not builder_append(builder, source):
                break
            accepted += 1
        assert builder_finish(builder) == old
        assert accepted <= min(len(sources), M["REGION_MAX_TILES"])


def main():
    tiles, offsets, spatial = M["load_stage"](
        Path("filesystem/stages/ST00_00_X.stg"))
    cameras = [(40, 256), (55, 256), (255, 256), (256, 256),
               (128, 384), (3000, 256), (3216, 256)]
    initial = M["collect_candidates"](tiles, offsets, spatial, *cameras[0])
    overrides = {
        (tiles[index]["layer"], tiles[index]["x"] // 16,
         tiles[index]["y"] // 16)
        for index in (initial[0], initial[-1])
    }
    old_total = new_total = 0
    old_compatibility = new_compatibility = rejected = cases = 0
    for camera in cameras:
        for override_set, indexed in ((set(), True), (overrides, True),
                                      (overrides, False)):
            old, new, old_compatibility_count, new_compatibility_count, \
                rejected_count = compare_actual(
                tiles, offsets, spatial, camera, override_set, indexed)
            old_total += old
            new_total += new
            old_compatibility += old_compatibility_count
            new_compatibility += new_compatibility_count
            rejected += rejected_count
            cases += 1
    compare_synthetic()
    reduction = 100.0 * (old_total - new_total) / old_total
    print("stage single-pass region regression: PASS "
          f"cases={cases + 4} old_lookahead={old_total} "
          f"new_lookahead={new_total} reduction={reduction:.1f}% "
          f"old_compatibility={old_compatibility} "
          f"new_compatibility={new_compatibility} "
          f"stream_rejections={rejected}")


if __name__ == "__main__":
    main()
