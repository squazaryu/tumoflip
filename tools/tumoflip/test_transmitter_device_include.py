"""Keep the transmitter bound to the device API, not a copied implementation.

Adaptation boundary: Unleashed 030df611e157 / PR1228. Full firmware/FAL builds
separately verify the actual compiler/linker contract; this test performs no RF IO.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


class TransmitterDeviceIncludeTests(unittest.TestCase):
    def test_transmitter_includes_the_public_device_declarations(self):
        source = (ROOT / "applications/main/subghz/scenes/subghz_scene_transmitter.c").read_text()
        self.assertTrue("#include <lib/subghz/devices/devices.h>" in source,
                        "Transmitter must include devices.h, not the device implementation")
        self.assertNotRegex(source, r'#include\s*[<\"]lib/subghz/devices/[^>\"]+\.c[>\"]')

    def test_device_api_retains_required_declarations(self):
        header = (ROOT / "lib/subghz/devices/devices.h").read_text()
        for name in ("subghz_devices_begin", "subghz_devices_end", "subghz_devices_set_frequency"):
            self.assertRegex(header, rf"\b{re.escape(name)}\s*\(")


if __name__ == "__main__":
    unittest.main()
