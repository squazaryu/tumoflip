#!/usr/bin/env python3
"""Contracts for Dev 013-010: upstream T5577 library/API port, API 88.32."""

import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


class Upstream013010Tests(unittest.TestCase):
    def test_dev_identity_and_api(self) -> None:
        options = (REPO_ROOT / "fbt_options.py").read_text(encoding="utf-8")
        symbols = (REPO_ROOT / "targets/f7/api_symbols.csv").read_text(encoding="utf-8")
        readme = (REPO_ROOT / "ReadMe.md").read_text(encoding="utf-8")
        self.assertIn('DIST_SUFFIX = "t-dev-013-010"', options)
        self.assertIn("Version,+,88.32,,", symbols)
        self.assertIn("Firmware%20API-88.32", readme)
        self.assertIn("t-dev-013-010", readme)
        self.assertTrue((REPO_ROOT / "docs/releases/t-dev-013-010.md").is_file())

    def test_t5577_library_and_file_format(self) -> None:
        for path in (
            "lib/lfrfid/tools/t5577.c",
            "lib/lfrfid/tools/t5577.h",
            "lib/lfrfid/tools/t5577_file.c",
            "lib/lfrfid/tools/t5577_file.h",
            "applications/main/lfrfid/resources/lfrfid/assets/t5577_dict.lfrfid",
        ):
            self.assertTrue((REPO_ROOT / path).is_file(), path)
        header = (REPO_ROOT / "lib/lfrfid/tools/t5577.h").read_text(encoding="utf-8")
        for symbol in (
            "t5577_field_start",
            "t5577_detect_with_pass",
            "t5577_block_read_bits",
            "t5577_read_clock_from_config",
        ):
            self.assertIn(symbol, header)
        file_header = (REPO_ROOT / "lib/lfrfid/tools/t5577_file.h").read_text(
            encoding="utf-8"
        )
        self.assertIn("T5577_FILE_EXTENSION", file_header)
        self.assertIn("t5577_file_load", file_header)
        self.assertIn("t5577_file_save", file_header)

    def test_t5577_api_and_tests(self) -> None:
        symbols = (REPO_ROOT / "targets/f7/api_symbols.csv").read_text(encoding="utf-8")
        for name in (
            "t5577_block_holds",
            "t5577_block_read_bits",
            "t5577_block_value",
            "t5577_detect",
            "t5577_detect_with_pass",
            "t5577_field_reset",
            "t5577_field_start",
            "t5577_field_stop",
            "t5577_file_load",
            "t5577_file_save",
            "t5577_read_clock_from_config",
            "t5577_send",
            "t5577_timing_default",
        ):
            self.assertIn(f"Function,+,{name},", symbols)
        tests = (REPO_ROOT / "applications/debug/unit_tests/tests/lfrfid/lfrfid_protocols.c").read_text(
            encoding="utf-8"
        )
        for name in (
            "test_lfrfid_t5577_read_clock_from_config",
            "test_lfrfid_t5577_config_rate",
            "test_lfrfid_t5577_file_roundtrip",
            "test_lfrfid_t5577_file_read_list",
            "test_lfrfid_t5577_file_rejected",
            "test_lfrfid_t5577_restore_order",
            "test_lfrfid_t5577_restore_wanted",
            "test_lfrfid_t5577_restore_password",
        ):
            self.assertIn(f"MU_RUN_TEST({name})", tests)


if __name__ == "__main__":
    unittest.main()
