"""Guard the shared title-to-gameplay debug-font ownership contract."""

from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class GlassDiagnosticFontLifetimeTests(unittest.TestCase):
    def test_title_transfers_font_registration_to_glass_diagnostic(self) -> None:
        title = (ROOT / "src/title_screen.c").read_text()
        self.assertIn(
            "#if STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC || STAGE_GLASS_BLEND_DIAGNOSTIC",
            title,
        )
        self.assertIn("title_screen_debug_font_registered = true;", title)
        self.assertIn("title_screen_debug_font_registered = false;", title)
        self.assertIn("bool title_screen_debug_font_available(void)", title)
        self.assertLess(
            title.index("rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_MONO)"),
            title.index("#if STAGE_SEARCHLIGHT_RECORD_ID_DIAGNOSTIC || STAGE_GLASS_BLEND_DIAGNOSTIC"),
        )

    def test_glass_overlay_never_loads_or_registers_a_builtin_font(self) -> None:
        glass = (ROOT / "src/stage_glass_diagnostic.c").read_text()
        self.assertNotIn("rdpq_font_load_builtin", glass)
        self.assertNotIn("rdpq_text_register_font", glass)
        self.assertNotIn("static bool font_registered", glass)
        self.assertIn("static bool setup_logged", glass)
        self.assertIn("title_screen_debug_font_available()", glass)
        self.assertIn("const bool font_available", glass)

    def test_repeated_overlay_calls_use_the_same_availability_query(self) -> None:
        glass = (ROOT / "src/stage_glass_diagnostic.c").read_text()
        overlay = glass[glass.index("void stage_glass_blend_diagnostic_draw_overlay") :]
        self.assertEqual(overlay.count("title_screen_debug_font_available()"), 1)
        self.assertEqual(overlay.count("rdpq_font_load_builtin"), 0)


if __name__ == "__main__":
    unittest.main()
