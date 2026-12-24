"""Source contracts for the upstream iButton 1316-1333 port on Dev013-001."""

import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


class IButtonWriteTargetsNativeTests(unittest.TestCase):
    def test_write_targets_and_blank_drivers_are_present(self) -> None:
        header = (REPO_ROOT / "lib/ibutton/ibutton_write_targets.h").read_text(encoding="utf-8")
        for name in (
            "iButtonWriteTargetRW1990_1",
            "iButtonWriteTargetRW1990_2",
            "iButtonWriteTargetTM2004",
            "iButtonWriteTargetTM01x",
            "iButtonWriteTargetArcticBear",
            "iButtonWriteTargetRW057CM",
            "iButtonWriteTargetMax",
        ):
            self.assertIn(name, header)
        self.assertIn("iButtonWriteTargetContext", header)
        for driver in ("arctic_bear.c", "rw057cm.c", "blank.c", "blank.h", "rw1990.c", "tm01x.c", "tm2004.c"):
            self.assertTrue((REPO_ROOT / "lib/ibutton/protocols/blanks" / driver).is_file(), driver)
        self.assertIn("ibutton_protocols_get_write_targets", (REPO_ROOT / "lib/ibutton/ibutton_protocols.h").read_text(encoding="utf-8"))

    def test_settings_and_write_plugins_are_registered(self) -> None:
        fam = (REPO_ROOT / "applications/main/ibutton/application.fam").read_text(encoding="utf-8")
        self.assertIn('appid="ibutton_settings"', fam)
        self.assertIn('appid="ibutton_extra"', fam)
        self.assertEqual(fam.count("fal_embedded=True"), 2)
        settings = (REPO_ROOT / "applications/main/ibutton/plugins/settings/ibutton_settings_write_targets.c").read_text(encoding="utf-8")
        self.assertIn("iButtonWriteTargetArcticBear", settings)
        self.assertIn("iButtonWriteTargetRW057CM", settings)
        self.assertIn("iButtonWriteTargetTM01x", settings)
        self.assertIn("saved_struct_get_metadata", (REPO_ROOT / "lib/ibutton/ibutton_settings.c").read_text(encoding="utf-8"))

    def test_tm01x_erase_extra_scene_and_plugins_exist(self) -> None:
        extra = (REPO_ROOT / "applications/main/ibutton/plugins/extra/ibutton_extra_plugin.c").read_text(encoding="utf-8")
        scene = (REPO_ROOT / "applications/main/ibutton/scenes/ibutton_scene_tm01x_erase.c").read_text(encoding="utf-8")
        self.assertIn("tm01x_erase", extra)
        self.assertIn("ibutton_extra.fal", scene)
        config = (REPO_ROOT / "applications/main/ibutton/scenes/ibutton_scene_config.h").read_text(encoding="utf-8")
        self.assertIn("tm01x_erase, Tm01xErase", config)

    def test_new_i_buttons_export_symbols_are_listed(self) -> None:
        symbols = (REPO_ROOT / "targets/f7/api_symbols.csv").read_text(encoding="utf-8")
        self.assertIn("Version,+,88.27,,", symbols)
        self.assertIn("Function,+,bit_lib_reverse_32_fast,uint32_t,uint32_t", symbols)
        self.assertIn("Function,+,ibutton_protocols_is_writable,_Bool", symbols)
        self.assertIn("Function,+,ibutton_protocols_get_write_targets,iButtonWriteTargetMask", symbols)


if __name__ == "__main__":
    unittest.main()
