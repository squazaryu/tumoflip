#!/usr/bin/env python3
"""Contracts for Dev 013-006: Unleashed 1326-1377 port, API 88.31."""

import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


class Upstream013001Tests(unittest.TestCase):
    def test_dev_identity_and_api(self) -> None:
        options = (REPO_ROOT / "fbt_options.py").read_text(encoding="utf-8")
        symbols = (REPO_ROOT / "targets/f7/api_symbols.csv").read_text(encoding="utf-8")
        readme = (REPO_ROOT / "ReadMe.md").read_text(encoding="utf-8")
        self.assertIn('DIST_SUFFIX = "t-flppr-fw-014"', options)
        self.assertIn("Version,+,88.31,,", symbols)
        self.assertIn("Firmware%20API-88.31", readme)
        self.assertIn("t-flppr-fw-014", readme)
        self.assertIn("t-dev-013-009", readme)
        self.assertTrue((REPO_ROOT / "docs/releases/t-flppr-fw-014.md").is_file())
        self.assertTrue((REPO_ROOT / "docs/releases/t-dev-013-009.md").is_file())

    def test_ibutton_upstream_1316_1333_ported(self) -> None:
        for path in (
            "lib/ibutton/protocols/blanks/arctic_bear.c",
            "lib/ibutton/protocols/blanks/rw057cm.c",
            "lib/ibutton/protocols/blanks/blank.c",
            "lib/ibutton/ibutton_write_targets_i.h",
            "applications/main/ibutton/plugins/extra/ibutton_extra_plugin.c",
            "applications/main/ibutton/scenes/ibutton_scene_tm01x_erase.c",
        ):
            self.assertTrue((REPO_ROOT / path).is_file(), path)
        dallas = (REPO_ROOT / "lib/ibutton/protocols/dallas/protocol_group_dallas.c").read_text(encoding="utf-8")
        self.assertIn("dallas_common_reset_and_read_rom", dallas)
        self.assertIn("iButtonWriteTargetArcticBear", (REPO_ROOT / "lib/ibutton/ibutton_write_targets.h").read_text(encoding="utf-8"))
        self.assertIn("iButtonWriteTargetRW057CM", (REPO_ROOT / "lib/ibutton/ibutton_write_targets.h").read_text(encoding="utf-8"))

    def test_filter_scout_1_10_ported_from_source(self) -> None:
        base = REPO_ROOT / "applications_user/filter_scout"
        manifest = (base / "application.fam").read_text(encoding="utf-8")
        changelog = (base / "CHANGELOG.md").read_text(encoding="utf-8")
        rules = (base / "scout_rules.c").read_text(encoding="utf-8")
        kb = (base / "scout_kb.c").read_text(encoding="utf-8")
        self.assertIn('fap_version="1.10"', manifest)
        for version in ("## 1.10", "## 1.9", "## 1.8"):
            self.assertIn(version, changelog)
        self.assertIn("ScoutVerdictStoppedAtUid", rules)
        self.assertIn("SCOUT_IL_TP_SECTOR", rules)
        self.assertIn("Vizit", kb)


if __name__ == "__main__":
    unittest.main()
