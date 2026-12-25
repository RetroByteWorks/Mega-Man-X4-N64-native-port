"""Regression checks for the PS1 searchlight OT-lane integration."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MAIN = (ROOT / "src/main.c").read_text()
MAKEFILE = (ROOT / "Makefile").read_text()
RENDERER = (ROOT / "src/stage_renderer.c").read_text()
RENDERER_HEADER = (ROOT / "src/stage_renderer.h").read_text()
SEARCHLIGHT = (ROOT / "src/stage_searchlight.c").read_text()
STAGE = ROOT / "filesystem/stages/ST00_00_X.stg"


def function_body(source: str, name: str) -> str:
    start = source.index(name)
    brace = source.index("{", start)
    depth = 0
    for index in range(brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[brace:index + 1]
    raise AssertionError(f"unterminated function: {name}")


def main() -> None:
    # The old broad post-terrain background submission must not remain on the
    # production path. The pre-player call owns slots 10 and 9; slot 3 is
    # emitted once after the post-player terrain phase.
    assert "stage_searchlight_draw_background(&st00_searchlight)" not in MAIN
    assert "stage_searchlight_draw_foreground(&st00_searchlight)" not in MAIN
    assert MAIN.count("stage_renderer_draw_phase_diagnostic_with_lane_boundaries(") == 1
    assert MAIN.count("stage_renderer_draw_phase_with_lane_boundaries(") == 1
    assert MAIN.count("STAGE_SEARCHLIGHT_ORDERING_SLOT_3") == 1

    pre_call = MAIN.index("stage_renderer_draw_phase_diagnostic_with_lane_boundaries(")
    player = MAIN.index("render_queue_flush(&player_render_queue")
    post_call = MAIN.index("stage_renderer_draw_phase_diagnostic(", pre_call + 1)
    slot3 = MAIN.index("STAGE_SEARCHLIGHT_ORDERING_SLOT_3")
    effects = MAIN.index("draw_stage_combat_effects(&combat_effects")
    assert pre_call < player < post_call < slot3 < effects

    # The mapping is the confirmed PS1 record partition: 0-1 at slot 3,
    # 2-6 at slot 9, and 7-10 at slot 10.
    lane_body = function_body(SEARCHLIGHT, "static stage_searchlight_ordering_lane_t")
    assert "if (index < 2u)" in lane_body
    assert "STAGE_SEARCHLIGHT_ORDERING_SLOT_3" in lane_body
    assert "if (index < 7u)" in lane_body
    assert "STAGE_SEARCHLIGHT_ORDERING_SLOT_9" in lane_body
    assert "STAGE_SEARCHLIGHT_ORDERING_SLOT_10" in lane_body

    draw_lane = function_body(SEARCHLIGHT, "void stage_searchlight_draw_lane")
    assert draw_lane.count("rdpq_mode_push();") == 1
    assert draw_lane.count("rdpq_mode_pop();") == 1
    assert "rdpq_tex_upload" not in draw_lane
    assert "rdpq_texture_rectangle" not in draw_lane

    quad_body = function_body(SEARCHLIGHT, "static void draw_searchlight_quad")
    assert "rdpq_triangle(&TRIFMT_FILL, vertex0, vertex1, vertex2);" in quad_body
    assert "rdpq_triangle(&TRIFMT_FILL, vertex0, vertex2, vertex3);" in quad_body
    assert "vertex0, vertex1, vertex3" not in quad_body
    assert "vertex0, vertex3, vertex2" not in quad_body

    # The renderer requests the descending boundaries once and dispatches
    # trailing boundaries at iteration_end, so an empty/off-screen lane still
    # receives one callback and is never silently dropped with its terrain.
    assert "uint8_t lane_boundary_lanes[2] = { 10u, 9u };" in RENDERER
    assert "lane_boundary_iterations[1]" in RENDERER
    assert "== iteration_end" in RENDERER
    assert "stage_renderer_draw_phase_with_lane_boundaries" in RENDERER_HEADER
    assert "stage_renderer_draw_phase_diagnostic_with_lane_boundaries" in RENDERER_HEADER

    # Preserve the authoritative terrain ordering contract: descending lane,
    # stable source sequence. These bytes are the validated ST00_00 visual
    # ordering records: object groups 6,3,9,10 followed by layer back/front
    # pairs 5,8,4,7,9,10.
    assert STAGE.read_bytes()[0x380:0x38A] == bytes((6, 3, 9, 10, 5, 8, 4, 7, 9, 10))
    precedes = function_body(RENDERER, "static bool op_precedes")
    assert "left->priority > right->priority" in precedes
    assert "left->sequence < right->sequence" in precedes

    # Movement, initialization, and diagnostics remain independently gated.
    assert "STAGE_SEARCHLIGHT_MOVEMENT" in MAKEFILE
    assert "STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC" in MAIN

    print("stage searchlight ordering regression: PASS")


if __name__ == "__main__":
    main()
