"""Compare the native adapter conformance vector with the Phase 2 model."""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.mmx4dev.animation_debug import AnimationDebugState, DebugCommand

NATIVE_EXECUTABLE = (
    sys.argv[1] if len(sys.argv) >= 2 and Path(sys.argv[1]).is_file() else ""
)


class AnimationDebuggerReferenceTests(unittest.TestCase):
    def test_native_conformance_vector_matches_python_model(self) -> None:
        if not NATIVE_EXECUTABLE:
            self.skipTest("native debugger test executable was not supplied")
        native = subprocess.check_output([NATIVE_EXECUTABLE], text=True).strip()
        values = dict(re.findall(r"(frame|visible|x|paused)=(-?\d+)", native))

        state = AnimationDebugState(960, current_frame=12, paused=True)
        state.apply(DebugCommand("frame_step", value=1))
        state.apply(DebugCommand("frame_step", value=-10))
        state.apply(DebugCommand("visibility_toggle", target="sprite:4097"))
        state.apply(DebugCommand("override_set", target="sprite:4097.x", value=121,
                                 ))
        state.apply(DebugCommand("reset_all"))
        state.paused = False

        self.assertEqual(int(values["frame"]), 4)
        self.assertEqual(int(values["visible"]),
                         int(state.is_visible("sprite:4097")))
        self.assertEqual(int(values["x"]), 120)
        self.assertEqual(int(values["paused"]), int(state.paused))


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
