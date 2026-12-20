"""Source-level guard for debugger state ownership in the title renderer."""

from pathlib import Path
import unittest


class TitleDebuggerLifetimeTests(unittest.TestCase):
    def test_debugger_enabled_settled_draws_do_not_pass_null_state(self) -> None:
        source = (Path(__file__).resolve().parents[1] / "src/title_screen.c").read_text()
        self.assertNotIn("TITLE_OP_SPRITE, 0, 0x0100u, NULL", source)
        self.assertNotIn("TITLE_OP_SPRITE, 0, 0x0101u, NULL", source)
        self.assertIn("title_animation_debugger_t *render_debugger = &debugger;", source)
        self.assertIn("title_animation_debugger_t *render_debugger = NULL;", source)
        self.assertIn("title_debug_normalize_buttons(pressed)", source)
        self.assertIn("title_debug_normalize_buttons(held)", source)
        self.assertIn("buttons.l", source)
        self.assertIn("buttons.r", source)
        self.assertIn("buttons.z", source)

    def test_debugger_is_initialized_before_the_loop(self) -> None:
        source = (Path(__file__).resolve().parents[1] / "src/title_screen.c").read_text()
        self.assertLess(source.index("title_debugger_init(&debugger"),
                        source.index("while (!start_pressed)"))


if __name__ == "__main__":
    unittest.main()
