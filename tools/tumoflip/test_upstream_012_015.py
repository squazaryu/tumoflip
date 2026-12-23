#!/usr/bin/env python3
"""Contracts for the Dev 012-015 integration: iButton RW1990, Filter Scout 1.7,
Read preset restore and Main Menu settings."""

import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


class Upstream012015Tests(unittest.TestCase):
    def test_ibutton_rw1990_low_power_write_is_integrated(self) -> None:
        rw1990 = (REPO_ROOT / "lib/ibutton/protocols/blanks/rw1990.c").read_text(encoding="utf-8")
        onewire = (REPO_ROOT / "lib/one_wire/one_wire_host.c").read_text(encoding="utf-8")
        worker = (REPO_ROOT / "lib/ibutton/ibutton_worker_modes.c").read_text(encoding="utf-8")
        symbols = (REPO_ROOT / "targets/f7/api_symbols.csv").read_text(encoding="utf-8")
        self.assertIn("rw1990_write_v1(", rw1990)
        self.assertIn("onewire_host_wait_for_low(", onewire)
        self.assertIn("ibutton_worker_write_aborted", worker)
        self.assertIn("Function,-,onewire_host_wait_for_low,_Bool,", symbols)
        self.assertIn("Function,-,onewire_host_set_timings_short_write_0,void,OneWireHost*", symbols)
        self.assertNotIn("Function,+,onewire_host_wait_for_low", symbols)

    def test_filter_scout_is_current_with_bound_tp_timing(self) -> None:
        manifest = (REPO_ROOT / "applications_user/filter_scout/application.fam").read_text(
            encoding="utf-8"
        )
        rules = (REPO_ROOT / "applications_user/filter_scout/scout_rules.c").read_text(
            encoding="utf-8"
        )
        self.assertIn('fap_version="1.10"', manifest)
        self.assertIn("SCOUT_IL_TP_SECTOR", rules)
        self.assertIn("SCOUT_IL_TP_AUTH_MIN_US", rules)
        self.assertIn("SCOUT_IL_TP_AUTH_MAX_US", rules)
        self.assertIn("ScoutVerdictStoppedAtUid", rules)

    def test_read_preset_is_restored_after_receiver_info(self) -> None:
        for relative in (
            "applications/main/subghz/scenes/subghz_scene_receiver.c",
            "applications_user/arf_subghz_full/scenes/subghz_scene_receiver.c",
        ):
            with self.subTest(path=relative):
                text = (REPO_ROOT / relative).read_text(encoding="utf-8")
                on_enter = text[text.index("void subghz_scene_receiver_on_enter(") :]
                self.assertIn("restore the configured Read frequency and modulation", on_enter)
                restore = on_enter.index("restore the configured Read frequency and modulation")
                preset = on_enter.index("subghz_txrx_set_preset_internal(", restore)
                self.assertIn("subghz->last_settings->frequency", on_enter[preset : preset + 220])
                self.assertIn("subghz->last_settings->preset_index", on_enter[preset : preset + 220])
                self.assertIn("subghz->last_settings->tx_power", on_enter[preset : preset + 220])

    def test_main_menu_settings_app_and_layout_loader_are_wired(self) -> None:
        fam = (REPO_ROOT / "applications/settings/application.fam").read_text(encoding="utf-8")
        app_fam = (
            REPO_ROOT / "applications/settings/main_menu_settings/application.fam"
        ).read_text(encoding="utf-8")
        app = (
            REPO_ROOT / "applications/settings/main_menu_settings/main_menu_settings_app.c"
        ).read_text(encoding="utf-8")
        loader = (REPO_ROOT / "applications/services/loader/loader_menu.c").read_text(
            encoding="utf-8"
        )
        config = (REPO_ROOT / "applications/services/loader/loader_menu_config.h").read_text(
            encoding="utf-8"
        )
        self.assertIn('"main_menu_settings"', fam)
        self.assertIn('appid="main_menu_settings"', app_fam)
        self.assertIn('apptype=FlipperAppType.EXTSETTINGS', app_fam)
        self.assertIn("loader_menu_config_load", loader)
        self.assertIn("LoaderMenuPinnedApp", loader)
        self.assertIn("loader_menu_rebuild_menu", loader)
        self.assertIn('strcmp(name, "Sub-GHz") == 0', loader)
        self.assertIn('strcmp(path, "Sub-GHz Remote") == 0', loader)
        self.assertIn("loader_asset_pack_get_icon", loader)
        self.assertIn('EXT_PATH("apps/Module One/Diagnostics/cockpit.fap")', loader)
        self.assertIn("menu_style_load", app)
        self.assertIn("menu_style_save", app)
        self.assertIn("menu_style_get_name", app)
        self.assertNotIn("DesktopSettings", app)
        self.assertNotIn("desktop_api_get_settings", app)
        self.assertIn("LOADER_MENU_CONFIG_PATH", config)
        self.assertIn("LOADER_MENU_CONFIG_MAX_PINNED", config)
        self.assertIn("LOADER_MENU_CONFIG_MODULE_ONE_NAME", config)
        self.assertIn("LOADER_MENU_CONFIG_COCKPIT_NAME", config)
        self.assertIn("loader_menu_config_external_hidden", config)
        self.assertIn('strcmp(name, "Clock") == 0', config)
        self.assertIn('strcmp(name, "JS Runner") == 0', config)
        self.assertIn("strcmp(item->name, MODULE_ONE_MENU_NAME) == 0", loader)
        self.assertIn("strcmp(path, ARF_TOOLS_MENU_NAME) == 0", loader)
        self.assertIn("LOADER_MENU_CONFIG_COCKPIT_NAME", app)
        self.assertIn("LOADER_MENU_CONFIG_MODULE_ONE_NAME", app)
        for icon in ("clock_10px.png", "gpio_10px.png"):
            self.assertTrue(
                (REPO_ROOT / "applications/settings/main_menu_settings/icons" / icon).is_file()
            )

    def test_local_quick_settings_still_keeps_custom_desktop_features(self) -> None:
        # The upstream one-page Quick Settings replaces the lock menu; Tumoflip keeps its
        # custom Sleep & lock / Last fault quick panel and lock menu instead.
        view = (
            REPO_ROOT / "applications/services/desktop/views/desktop_view_quick_settings.c"
        ).read_text(encoding="utf-8")
        self.assertIn("DesktopQuickSettingsIndexSleep", view)
        self.assertIn("DesktopQuickSettingsIndexFault", view)
        self.assertTrue(
            (REPO_ROOT / "applications/services/desktop/scenes/desktop_scene_lock_menu.c").is_file()
        )


if __name__ == "__main__":
    unittest.main()
