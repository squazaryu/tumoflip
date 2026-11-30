"""Autonomous typography/fit tests. No firmware/services/hardware imports."""
from pathlib import Path
import hashlib
import io
import tempfile
from types import SimpleNamespace
import unittest

from tools.tumoflip.panel_ui_fixtures import Case, Graphics, render_case, violations, visual_text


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

    def test_ru_heading_letters_keep_a_visible_pixel_gap(self):
        for char in "ЭнергияSDкартаЁ":
            with self.subTest(char=char):
                one = self.graphics.measure(5, char)["width"]
                pair = self.graphics.measure(5, char * 2)["width"]
                ink = self.graphics.command("T", 5, 32, 24, char)["ink"]
                self.assertIsNotNone(ink)
                self.assertGreaterEqual(pair - one - (ink[2] - ink[0]), 1)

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

    def test_yo_and_canonical_unicode_are_not_lost(self):
        case = Case("yo", "sd", ("24.0G", "32.0G", "Всё"), locale="ru",
                    title="Ёмкость SD", labels=("Своб.", "Всего", "Статус"))
        trace, _ = self.render(case)
        self.assertEqual(violations(trace), [])
        expected = visual_text(self.graphics, "Всё", 5, 36, value=True, after=True)
        combined = visual_text(self.graphics, "Все\u0308", 5, 36, value=True, after=True)
        self.assertEqual(combined, expected)
        self.assertEqual(expected[0], "Всё")

    def test_missing_and_nonprinting_display_text_stays_visible(self):
        case = Case("empty", "energy", ("", "12\n34", "?"), labels=("", "\0", "Health"))
        trace, _ = self.render(case)
        text = {r["role"]: r["text"] for r in trace}
        self.assertEqual(text["value0"], "?")
        self.assertEqual(text["value1"], "?")
        self.assertEqual(text["label0"], "?")
        self.assertEqual(text["label1"], "?")
        self.assertEqual(violations(trace), [])

    def test_unsupported_symbols_are_marked_instead_of_disappearing(self):
        trace, _ = self.render(Case("unsupported", "energy", ("12😀", "?", "93%"),
                                    locale="ru", title="Энергия 😀"))
        text = {r["role"]: r["text"] for r in trace}
        self.assertEqual(text["value0"], "?")
        self.assertIn("?", text["title"])
        self.assertEqual(violations(trace), [])

    def test_large_page_counter_does_not_displace_the_heading(self):
        trace, _ = self.render(Case("counter", "sd", ("?", "?", "?"),
                                    counter="1234567890123/9876543210987"))
        self.assertEqual(next(r["text"] for r in trace if r["role"] == "counter"), "?/?")
        self.assertEqual(violations(trace), [])

    def test_protocol_rejects_control_separators_before_writing(self):
        for text in ("bad\ttext", "bad\ntext", "bad\rtext", "bad\0text"):
            with self.subTest(text=repr(text)):
                graphics = Graphics()
                stream = io.StringIO()
                graphics.process = SimpleNamespace(
                    stdin=stream, stdout=io.StringIO('{"ok":true}\n'), stderr=io.StringIO())
                with self.assertRaises(ValueError):
                    graphics.command("M", 0, text)
                self.assertEqual(stream.getvalue(), "")

    def test_card_gaps_and_status_bar_stay_clear_in_both_locales(self):
        for locale in ("en", "ru"):
            for page, values in (("energy", ("100%", "-32767", "100%")),
                                 ("sd", ("4095.9T", "4095.9T", "OK")),
                                 ("energy", ("?", "?", "?")), ("sd", ("?", "?", "?"))):
                with self.subTest(locale=locale, page=page, values=values):
                    trace, pgm = self.render(Case("pixels", page, values, locale=locale))
                    self.assertEqual(violations(trace), [])
                    pixels = pgm.split(b"\n", 3)[3]
                    self.assertEqual(len(pixels), 128 * 64)
                    self.assertEqual(set(pixels), {0, 255})
                    self.assertEqual(set(pixels[:13 * 128]), {255})
                    self.assertEqual(set(pixels[63 * 128:]), {255})
                    self.assertTrue(all(pixels[y * 128 + x] == 255
                                        for y in range(29, 64) for x in (42, 85)))

    def test_invalid_fixture_shapes_are_rejected(self):
        for args in (("bad", "other", ("?", "?", "?")),
                     ("bad", "energy", ("?",)), ("bad", "energy", ("?", "?", "?"), "xx")):
            with self.subTest(args=args), self.assertRaises(ValueError):
                Case(*args)


if __name__ == "__main__":
    unittest.main()
