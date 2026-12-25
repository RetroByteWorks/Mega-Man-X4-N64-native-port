from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

from tools.build_normal_x_attack_variants import resolve_project_asset_path


class NormalXAttackPathResolutionTests(unittest.TestCase):
    def test_existing_historical_path_maps_to_existing_project_asset(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            project = root / "reconstruction"
            historical = root / "production"
            relative = Path("assets/X/Normal X/attack variants/frame.png")
            project_asset = project / relative
            historical_asset = historical / relative
            project_asset.parent.mkdir(parents=True)
            historical_asset.parent.mkdir(parents=True)
            project_asset.write_bytes(b"reconstruction")
            historical_asset.write_bytes(b"production")

            resolved = resolve_project_asset_path(
                historical_asset,
                project_root=project,
                historical_root=historical,
            )

            self.assertEqual(resolved, project_asset.resolve())
            self.assertEqual(resolved.read_bytes(), b"reconstruction")

    def test_missing_remapped_asset_does_not_fall_back_to_historical_file(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            project = root / "reconstruction"
            historical = root / "production"
            relative = Path("assets/X/Normal X/attack variants/frame.png")
            historical_asset = historical / relative
            historical_asset.parent.mkdir(parents=True)
            historical_asset.write_bytes(b"production")

            with self.assertRaisesRegex(
                FileNotFoundError, "required local project asset is missing"
            ):
                resolve_project_asset_path(
                    historical_asset,
                    project_root=project,
                    historical_root=historical,
                )

    def test_external_absolute_path_is_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            project = root / "reconstruction"
            historical = root / "production"
            external = root / "unrelated" / "frame.png"
            external.parent.mkdir(parents=True)
            external.write_bytes(b"external")

            with self.assertRaisesRegex(
                ValueError, "outside reconstruction workspace"
            ):
                resolve_project_asset_path(
                    external,
                    project_root=project,
                    historical_root=historical,
                )


if __name__ == "__main__":
    unittest.main()
