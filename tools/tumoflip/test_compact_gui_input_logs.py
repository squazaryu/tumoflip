"""Keep compact diagnostic messages and all input-event format fields."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class CompactGuiInputLogs(unittest.TestCase):
    def test_unmatched_input_has_shared_compact_format(self):
        for file in ['gui.c', 'view_dispatcher.c']:
            text = (ROOT / 'applications/services/gui' / file).read_text()
            self.assertIn('"Drop unmatched input: key %s type %s seq %p"', text)

    def test_view_handoff_keeps_both_views_and_event_fields(self):
        text = (ROOT / 'applications/services/gui/view_dispatcher.c').read_text()
        formats = re.findall(r'"([^"\n]*%p[^"\n]*)"', text)
        compact = [s for s in formats if s.startswith('Input to old view')]
        self.assertEqual(len(compact), 1)
        self.assertEqual(re.findall(r'%[ps]', compact[0]), ['%p', '%p', '%s', '%s', '%p'])
        self.assertLessEqual(len(compact[0]), 60)


if __name__ == '__main__':
    unittest.main()
