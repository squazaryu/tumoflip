import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class Upstream013009Tests(unittest.TestCase):
    def test_release_99_desktop_animations_and_tv_fallback(self):
        manifest = (ROOT / "assets/dolphin/external/manifest.txt").read_text()
        for name in ("L2_Door_reader_128x64", "L2_Miata_gate_128x64", "L3_Zone_bolt_128x64"):
            self.assertIn(f"Name: {name}\n", manifest)
            meta = (ROOT / "assets/dolphin/external" / name / "meta.txt").read_text()
            self.assertIn("Filetype: Flipper Animation", meta)
            frames = sorted((ROOT / "assets/dolphin/external" / name).glob("frame_*.png"))
            self.assertGreater(len(frames), 0, name)
        manager = (
            ROOT / "applications/services/desktop/animations/animation_manager.c"
        ).read_text()
        self.assertIn("animation_manager_prune_builtin_tv", manager)
        self.assertIn("HARDCODED_ANIMATION_NAME", manager)
        self.assertIn("has_external", manager)

    def test_release_99_remote_analyzer_and_get_type_api(self):
        fam = (ROOT / "applications/system/remote_analyzer/application.fam").read_text()
        self.assertIn('appid="remote_analyzer"', fam)
        self.assertIn("apptype=FlipperAppType.EXTERNAL", fam)
        self.assertTrue(
            (ROOT / "applications/system/remote_analyzer/scenes/ra_scene_save_name.c").exists()
        )
        save = (
            ROOT / "applications/system/remote_analyzer/scenes/ra_scene_save_name.c"
        ).read_text()
        self.assertIn("RA_SAVE_EXT", save)
        self.assertIn('RA_SAVE_EXT     ".sub"', (
            ROOT / "applications/system/remote_analyzer/remote_analyzer_i.h"
        ).read_text())
        symbols = (ROOT / "targets/f7/api_symbols.csv").read_text()
        self.assertIn("Version,+,88.31,,", symbols)
        self.assertIn("Function,+,subghz_protocol_decoder_base_get_type,", symbols)
        self.assertIn("SubGhzGetType get_type", (ROOT / "lib/subghz/types.h").read_text())
        self.assertIn(
            "subghz_protocol_decoder_base_get_type",
            (ROOT / "lib/subghz/protocols/base.c").read_text(),
        )


if __name__ == "__main__":
    unittest.main()
