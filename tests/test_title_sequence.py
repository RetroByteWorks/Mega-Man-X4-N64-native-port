"""Regression checks for the evidence-backed X/sparkle sequencing boundary."""

from __future__ import annotations

import json
import unittest
from pathlib import Path

from tools import convert_title_command_table as txct


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "references/title_command_audit/ps1_title_frame_commands_continuous_x.json"
MANIFEST = ROOT / "output/title_screen/n64/animation/title_animation_manifest.json"


class TitleSequenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        source = json.loads(SOURCE.read_text(encoding="utf-8"))
        cls.source = source
        cls.corrected = txct.apply_targeted_corrections(source)

    def test_megaman_opening_is_unchanged(self) -> None:
        self.assertEqual(self.corrected["records"][:193],
                         self.source["records"][:193])

    def test_facets_end_before_sparkle(self) -> None:
        facet_frames = [
            index for index, row in enumerate(self.corrected["records"])
            if any(obj.get("kind") == "facet_group" for obj in row["objects"])
        ]
        self.assertEqual(facet_frames[0], 193)
        self.assertEqual(facet_frames[-1], 247)
        self.assertFalse(any(index in range(248, 254)
                             for index in facet_frames))

    def test_ps1_flash_face_and_colored_face_boundary(self) -> None:
        for frame in range(0, 248):
            names = {obj.get("name") for obj in self.corrected["records"][frame]["objects"]}
            self.assertNotIn("X_flash_face", names)
            self.assertNotIn("X_face", names)
        self.assertIn("X_flash_face",
                      {obj.get("name") for obj in self.corrected["records"][248]["objects"]})
        self.assertNotIn("X_face",
                         {obj.get("name") for obj in self.corrected["records"][248]["objects"]})
        self.assertIn("X_face",
                      {obj.get("name") for obj in self.corrected["records"][249]["objects"]})

    def test_sparkle_lifetime_and_asset_schedule(self) -> None:
        expected = {247: "0x15", 248: "0x16", 249: "0x17",
                    250: "0x17", 251: "0x18", 252: "0x19"}
        for frame, source_frame in expected.items():
            sparkle = next(obj for obj in self.corrected["records"][frame]["objects"]
                           if obj.get("name") == "sparkle")
            self.assertEqual(sparkle["frame"], source_frame)
        for frame in range(253, 260):
            self.assertFalse(any(obj.get("name") == "sparkle"
                                 for obj in self.corrected["records"][frame]["objects"]))

    def test_packaged_manifest_has_both_face_assets(self) -> None:
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        self.assertEqual(manifest["assets"]["x4_face"], "n64_title_x4_face.sprite")
        self.assertEqual(manifest["assets"]["x4_flash_face"],
                         "n64_title_x4_flash_face.sprite")


if __name__ == "__main__":
    unittest.main()
