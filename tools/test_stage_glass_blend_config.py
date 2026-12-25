"""Verify glass source selection is independent of visual diagnostics."""

from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
MAKEFILE = (ROOT / "Makefile").read_text()
HEADER = (ROOT / "src/stage_renderer.h").read_text()
RENDERER = (ROOT / "src/stage_renderer.c").read_text()
MAIN = (ROOT / "src/main.c").read_text()


def main() -> None:
    assert "STAGE_GLASS_BLEND_HALF_STRENGTH ?= 1" in MAKEFILE
    assert "-DSTAGE_GLASS_BLEND_HALF_STRENGTH=$(STAGE_GLASS_BLEND_HALF_STRENGTH)" in MAKEFILE
    assert "_hs$(STAGE_GLASS_BLEND_HALF_STRENGTH)_" in MAKEFILE
    assert "#define STAGE_GLASS_BLEND_HALF_STRENGTH 0" in HEADER

    init = RENDERER.index("renderer->glass_blend_half_strength =")
    assert "STAGE_GLASS_BLEND_HALF_STRENGTH != 0" in RENDERER[init:init + 180]
    assert "stage_renderer_set_glass_blend_half_strength" in RENDERER

    # C-Up and the swatch overlay remain diagnostic-only. The baseline
    # selection no longer depends on this preprocessor guard.
    poll_guard = MAIN.index("#if STAGE_GLASS_BLEND_DIAGNOSTIC && STAGE_LOADING_ENABLED")
    poll_call = MAIN.index("stage_glass_blend_diagnostic_poll", poll_guard)
    assert poll_guard < poll_call
    overlay_guard = MAIN.index("#if STAGE_GLASS_BLEND_DIAGNOSTIC && STAGE_SUBSTAGE == 0")
    overlay_call = MAIN.index("stage_glass_blend_diagnostic_draw_overlay", overlay_guard)
    assert overlay_guard < overlay_call

    print("stage glass blend configuration regression: PASS")


if __name__ == "__main__":
    main()
