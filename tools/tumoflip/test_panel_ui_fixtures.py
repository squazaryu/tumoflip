"""Autonomous typography/fit tests. No firmware/services/hardware imports."""
from pathlib import Path
import hashlib
import tempfile
import unittest

from tools.tumoflip.panel_ui_fixtures import Case, Graphics, render_case, violations


class IsolatedPanelUiTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory(prefix="panel-ui-check-")
        cls.addClassCleanup(cls.directory.cleanup)
        cls.graphics = Graphics().__enter__()
        cls.addClassCleanup(cls.graphics.__exit__, None, None, None)
        cls.count = 0

    def render(self, case, *, after=True):
        type(self).count += 1
        path = Path(self.directory.name) / f"{self.count}.pgm"
        trace = render_case(self.graphics, case, path, after=after)
        return trace, path.read_bytes()

    def test_existing_english_cases_keep_their_exact_pixels(self):
        goldens = {
            "discharge": "4c849e99bbee22fe5dd2303d09f0bb249efe5fe0276c9d876a884e432f54fcda",
            "charge": "de54f24ef154194ab6a0ada81845db709b6e6a301d4a4fa2c7b02f941120d8b1",
            "sd": "7c2f5223b5b5814c105a5df375849b3c52fef3cb84806bda0dedf5b972957788",
            "sd-max": "0ccad460650dfa170575a7d40f846dbda5a74b7d6f3f5f6f5e9a0fc37a93cb0d",
            "low": "3df1dd9fd64240729f1001bf6561bea3750c71e1a3f9c62079efd9f3d26e199e",
        }
        for case in (
            Case("discharge", "energy", ("72%", "-34", "93%")),
            Case("charge", "energy", ("72%", "+150", "93%"), charging=True),
            Case("maximum", "energy", ("100%", "-32767", "100%")),
            Case("sd", "sd", ("24.0G", "32.0G", "OK")),
            Case("sd-max", "sd", ("4095.9T", "4095.9T", "OK")),
            Case("low", "sd", ("0M", "32.0G", "Low"), low=True),
        ):
            with self.subTest(case=case.name):
                before, old = self.render(case, after=False)
                after, new = self.render(case)
                self.assertEqual(old, new)
                if case.name in goldens:
                    self.assertEqual(hashlib.sha256(old).hexdigest(), goldens[case.name])
                self.assertEqual(violations(before), [])
                self.assertEqual(violations(after), [])

    def test_fixture_fonts_cover_the_entire_russian_alphabet_including_yo(self):
        alphabet = "".join(chr(c) for c in range(0x410, 0x450)) + "Ёё?"
        self.assertTrue(self.graphics.measure(0, alphabet)["missing"])
        self.assertTrue(self.graphics.measure(1, alphabet)["missing"])
        self.assertIn(ord("Ё"), self.graphics.measure(3, alphabet)["missing"])
        self.assertEqual(self.graphics.measure(4, alphabet)["missing"], [])
        self.assertEqual(self.graphics.measure(5, alphabet)["missing"], [])

    def test_cyrillic_proposal_uses_real_supported_glyphs(self):
        for page, values in (("energy", ("72%", "-32767", "93%")), ("sd", ("320M", "32.0G", "Мало"))):
            case = Case("ru", page, values, locale="ru")
            before, _ = self.render(case, after=False)
            self.assertTrue(any(reason == "missing-glyph" for _, reason in violations(before)))
            after, _ = self.render(case)
            self.assertEqual(violations(after), [])
            self.assertTrue(any(any(ord(c) > 127 for c in r["text"]) for r in after))

    def test_long_labels_and_heading_stay_within_their_own_regions(self):
        case = Case("long", "sd", ("24.0G", "32.0G", "OK"),
                    labels=("Available storage capacity", "Total available capacity", "Filesystem state"),
                    title="Extremely long storage information", counter="100/100")
        before, _ = self.render(case, after=False)
        self.assertTrue(violations(before))
        after, _ = self.render(case)
        self.assertEqual(violations(after), [])

    def test_unrepresentable_values_become_unknown_not_partial_numbers(self):
        trace, _ = self.render(Case("wide", "energy", ("12345678901234567890", "?", "0%")))
        self.assertEqual(next(r["text"] for r in trace if r["role"] == "value0"), "?")
        self.assertEqual(violations(trace), [])

    def test_real_zero_and_unknown_have_different_pixels(self):
        zero, zero_image = self.render(Case("zero", "energy", ("0%", "+0", "0%")))
        unknown, unknown_image = self.render(Case("unknown", "energy", ("?", "?", "?")))
        self.assertNotEqual(zero_image, unknown_image)
        self.assertEqual(violations(zero), [])
        self.assertEqual(violations(unknown), [])


if __name__ == "__main__":
    unittest.main()
