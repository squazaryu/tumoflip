"""Native draw callbacks, real font bounds, unknown/max fields and page motion."""
import hashlib
import csv
import json
import subprocess
import tempfile
import unittest
from pathlib import Path
from PIL import Image

from tools.tumoflip.render_desktop_panel_native import render


class PanelRenderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="panel-ui-test-")
        cls.addClassCleanup(cls.temp.cleanup)
        cls.directory = Path(cls.temp.name)
        try:
            cls.paths = render(cls.directory)
        except subprocess.CalledProcessError as error:
            raise AssertionError((error.stdout or "") + (error.stderr or "")) from error
        cls.trace = []
        with (cls.directory / "layout.tsv").open() as stream:
            for kind, frame, x, y, width, extra, detail in csv.reader(stream, delimiter="\t"):
                cls.trace.append(dict(kind=kind, frame=frame, x=int(x), y=int(y), width=int(width),
                                      extra=int(extra), detail=bytes.fromhex(detail).decode() if kind == "T" else int(detail)))

    def test_restructuring_does_not_change_any_of_the_71_native_frames(self):
        golden = Path(__file__).parent / 'fixtures/panel_dashboard_golden.json'
        expected = json.loads(golden.read_text())
        actual = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in self.paths}
        self.assertTrue(expected.keys() <= actual.keys())
        self.assertEqual({name: actual[name] for name in expected}, expected)

    def test_all_pages_and_transition_edges(self):
        self.assertEqual(len(self.paths), 122)
        hashes = {p.stem: hashlib.sha256(p.read_bytes()).digest() for p in self.paths}
        original = [value for name, value in hashes.items() if int(name[:2]) <= 21]
        self.assertEqual(len(original), 29)
        self.assertGreaterEqual(len(set(original)), 23)
        self.assertNotEqual(hashes["01-status"], hashes["03-status-unknown"])
        self.assertNotEqual(hashes["06-fault-unavailable"], hashes["07-last-fault"])

    def test_clock_layout_date_formats_and_visible_page_counters(self):
        def text(frame):
            return [r['detail'] for r in self.trace if r['kind'] == 'T' and r['frame'] == frame]
        self.assertIn('23:09', text('80-clock-24'))
        self.assertIn('01.12.2026', text('80-clock-24'))
        self.assertIn('12:09', text('81-clock-am'))
        self.assertIn('AM', text('81-clock-am'))
        self.assertIn('PM', text('82-clock-noon'))
        self.assertIn('2026-12-01', text('83-clock-ymd'))
        for frame in ('84-clock-invalid', '85-clock-unknown'):
            self.assertIn('--:--', text(frame))
            self.assertIn('?', text(frame))
        self.assertEqual(text('87-clock-reordered')[:2], ['Time', '1/2'])
        self.assertEqual(text('88-clock-only')[:2], ['Time', '1/1'])

    def test_phone_preview_matrix_has_the_exact_native_position_counter(self):
        for page, title in enumerate(('Status', 'Energy', 'SD card', 'Time')):
            for count in range(1, 5):
                for position in range(1, count + 1):
                    frame = f'91-asset-{page}-{position}-{count}'
                    texts = [r['detail'] for r in self.trace if r['kind'] == 'T' and r['frame'] == frame]
                    self.assertEqual(texts[:2], [title, f'{position}/{count}'])

    def test_panel_footer_hints_are_removed_on_every_page(self):
        for path in self.paths:
            if path.stem.startswith(("12-", "13-", "14-", "15-", "16-", "50-", "51-", "52-", "53-", "54-", "55-", "60-")):
                continue
            with self.subTest(frame=path.stem):
                rows = [r for r in self.trace if r["frame"] == path.stem]
                self.assertFalse(any(r["kind"] == "T" and r["detail"] == "Apps" for r in rows))
                self.assertFalse(any(r["kind"] == "I" and (r["width"], r["extra"]) == (3, 5) for r in rows))
                # The unchanged modal unlock hint has its own bottom border.
                if path.stem not in ("21-locked-hint", "40-locked-energy-hint"):
                    with Image.open(path) as pixels:
                        self.assertEqual(set(pixels.crop((0, 63, 128, 64)).getdata()), {255})

    def test_panel_headings_are_lower_without_covering_the_status_bar(self):
        for path in (p for p in self.paths if p.stem in (
            "01-status", "02-status-no-card", "03-status-unknown", "09-invalid-page",
            "22-energy-unknown", "23-storage-unknown")):
            with self.subTest(frame=path.stem):
                text = [r for r in self.trace if r["frame"] == path.stem and r["kind"] == "T"]
                self.assertEqual([r["y"] for r in text[:2]], [24, 24])
                with Image.open(path) as pixels:
                    self.assertEqual(set(pixels.crop((0, 0, 128, 13)).getdata()), {255})

    def test_status_tiles_use_the_previous_footer_space(self):
        for frame in ("01-status", "02-status-no-card", "03-status-unknown", "09-invalid-page"):
            with self.subTest(frame=frame):
                boxes = [r for r in self.trace if r["frame"] == frame and r["kind"] == "R"]
                self.assertEqual([(r["x"], r["y"], r["width"], r["extra"]) for r in boxes],
                                 [(0, 29, 42, 34), (43, 29, 42, 34), (86, 29, 42, 34)])

    def test_diagnostics_are_readable_popups_not_main_pages(self):
        for frame in ("04-idle-off", "05-idle-max", "06-fault-unavailable", "07-last-fault", "08-fault-long"):
            with self.subTest(frame=frame):
                text = [r for r in self.trace if r["frame"] == frame and r["kind"] == "T"]
                self.assertEqual(len(text), 3)
                self.assertTrue(all(13 <= r["y"] <= 61 for r in text))
                self.assertFalse(any(r['detail'].endswith('/3') for r in text))

    def test_auto_panel_setting_and_quick_diagnostic_rows_have_native_labels(self):
        def texts(frame):
            return [r['detail'] for r in self.trace if r['frame'] == frame and r['kind'] == 'T']
        for index, value in enumerate(('Off', '5s', '10s', '15s', '30s', '60s')):
            self.assertIn('Auto panels', texts(f'60-settings-cycle-{index}'))
            self.assertIn(value, texts(f'60-settings-cycle-{index}'))
        self.assertEqual(texts('53-quick-sleep'), ['Sleep & lock', 'Last fault'])
        self.assertEqual(texts('54-quick-fault'), ['Sleep & lock', 'Last fault'])
        self.assertNotIn('Auto-lock', ' '.join(texts('01-status')))
        self.assertNotIn('Last fault', texts('23-storage-unknown'))

    def test_every_known_fault_kind_fits_with_its_commit(self):
        for index, kind in enumerate(('hardfault', 'null_pointer', 'memory_fault', 'bus_fault',
                                      'usage_fault', 'watchdog', 'other', 'oom'), 1):
            rows = [r for r in self.trace if r['frame'] == f'70-fault-kind-{index}' and r['kind'] == 'T']
            self.assertEqual([r['detail'] for r in rows], ['Last fault', kind, 'Commit: FFFFFFFF'])
            self.assertTrue(all(0 <= r['x'] and r['x'] + r['width'] <= 128 for r in rows))

    def test_default_tile_values_share_the_primary_font_and_baseline(self):
        values = [r for r in self.trace if r["frame"] == "01-status" and r["kind"] == "T"
                  and r["detail"] in ("Ready", "On", "135K")]
        self.assertEqual(len(values), 3)
        self.assertEqual([(r["y"], r["extra"]) for r in values], [(42, 0)] * 3)
        self.assertTrue(all(r["width"] <= 36 for r in values))

    def test_settled_stock_lock_overlay_preserves_panels_with_and_without_pin(self):
        hashes = {p.stem: hashlib.sha256(p.read_bytes()).digest() for p in self.paths}
        self.assertEqual(hashes["17-locked-status"], hashes["01-status"])
        self.assertEqual(hashes["18-locked-energy"], hashes["10-slide-4"])
        self.assertEqual(hashes["19-locked-storage"], hashes["31-storage-ready"])
        self.assertEqual(hashes["20-locked-status-pin"], hashes["17-locked-status"])
        self.assertNotEqual(hashes["21-locked-hint"], hashes["17-locked-status"])

    def test_energy_values_distinguish_real_zero_from_unavailable_measurements(self):
        def text(frame):
            return [r['detail'] for r in self.trace if r['kind'] == 'T' and r['frame'] == frame]
        self.assertEqual(text('24-energy-discharging')[2:], ['72%', 'Charge', '-34', 'mA', '93%', 'Health'])
        self.assertEqual(text('25-energy-charging')[2:], ['72%', 'Chrg', '+150', 'mA', '93%', 'Health'])
        self.assertEqual(text('27-energy-zero-valid')[2:], ['0%', 'Charge', '+0', 'mA', '0%', 'Health'])
        self.assertEqual(text('28-energy-gauge-error').count('?'), 3)
        for frame in ('29-energy-min-current', '30-energy-max-current'):
            values = [r for r in self.trace if r['frame'] == frame and r['kind'] == 'T' and r['y'] == 42]
            self.assertTrue(all(r['width'] <= 36 for r in values))

    def test_storage_capacity_units_low_space_and_missing_card(self):
        def values(frame):
            return [r['detail'] for r in self.trace if r['kind'] == 'T' and r['frame'] == frame and r['y'] == 42]
        self.assertEqual(values('31-storage-ready'), ['24.0G', '32.0G', 'OK'])
        self.assertEqual(values('32-storage-low'), ['320M', '32.0G', 'Low'])
        self.assertEqual(values('33-storage-full'), ['0M', '32.0G', 'Low'])
        self.assertEqual(values('34-storage-mib'), ['500M', '1000M', 'OK'])
        self.assertEqual(values('35-storage-max'), ['4095.9T', '4095.9T', 'OK'])
        self.assertEqual(values('36-storage-off'), ['?', '?', 'Off'])
        self.assertEqual(values('37-storage-error'), ['?', '?', '?'])
        self.assertEqual(values('38-storage-pending'), ['?', '?', '?'])

    def test_new_pages_preserve_the_settled_lock_overlay(self):
        hashes = {p.stem: hashlib.sha256(p.read_bytes()).digest() for p in self.paths}
        self.assertEqual(hashes['39-locked-energy'], hashes['24-energy-discharging'])
        self.assertEqual(hashes['41-locked-storage'], hashes['32-storage-low'])
        self.assertNotEqual(hashes['40-locked-energy-hint'], hashes['39-locked-energy'])


if __name__ == "__main__":
    unittest.main()
