#!/usr/bin/env python3
"""The update progress screen uses Tumoflip branding instead of the upstream name."""

import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


class UpdaterBrandingTest(unittest.TestCase):
    def test_updater_progress_screen_is_tumoflip_branded(self) -> None:
        source = (
            REPO_ROOT / "applications/system/updater/views/updater_main.c"
        ).read_text(encoding="utf-8")
        self.assertNotIn("UNLEASHING", source)
        self.assertIn('"TUMOFLIP UPDATE"', source)
        self.assertIn("updater_main_draw_brand_header", source)
        self.assertIn("updater_main_draw_tf_logo", source)


if __name__ == "__main__":
    unittest.main()
