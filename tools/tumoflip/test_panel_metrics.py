"""Five-page navigation and native-font journeys for cached Energy/SD panels."""
from pathlib import Path
import csv
import tempfile
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.render_desktop_panel_native import render

ROOT = Path(__file__).resolve().parents[2]


class PanelMetricsTests(unittest.TestCase):
    def test_space_snapshot_has_no_implicit_padding_in_its_compared_bytes(self):
        native('#include <assert.h>\n#include "' + str(ROOT / 'applications/services/desktop/desktop_panel_i.h') + '"\n' + r'''
int main(void) {
    StoragePanelSpace space={0};
    assert(sizeof(space)==sizeof(space.total_mib)+sizeof(space.free_mib)+sizeof(space.valid));
    return 0;
}
''')

    def test_panel_snapshot_accounts_for_every_compared_byte(self):
        native('#include <assert.h>\n#include "' + str(ROOT / 'applications/services/desktop/desktop_panel_i.h') + '"\n' + r'''
int main(void) {
    DesktopPanelSnapshot s={0};
    assert(sizeof(s)==sizeof(s.heap_kb)+sizeof(s.sleep_holds)+sizeof(s.auto_lock_s)+
           sizeof(s.sd_state)+sizeof(s.bt_on)+sizeof(s.fault_valid)+sizeof(s.reserved)+
           sizeof(s.fault_commit)+sizeof(s.fault_name)+sizeof(s.energy)+sizeof(s.space));
    return 0;
}
''')

    def test_all_five_pages_are_reachable_without_changing_held_shortcuts(self):
        native('#include <assert.h>\n#include "' + str(ROOT / 'applications/services/desktop/desktop_panel_i.h') + '"\n' + r'''
int main(void) {
    uint8_t page=0;
    for(unsigned n=0;n<100;n++) {
        assert(page==n%5);page=desktop_panel_page(page,1);
    }
    page=desktop_panel_page(0,-1);assert(page==4);
    assert(desktop_panel_page(255,1)==0 && desktop_panel_page(4,0)==4);
    DesktopPanelSettings settings={0};
    assert(desktop_panel_held(&settings,FavoriteAppLeftLong)==&settings.held[0]);
    assert(desktop_panel_held(&settings,FavoriteAppRightLong)==&settings.held[1]);
    assert(!desktop_panel_held(&settings,FavoriteAppLeftShort));return 0;
}
''')

    def test_unavailable_energy_and_capacity_are_unknown_not_zero(self):
        with tempfile.TemporaryDirectory(prefix='panel-metrics-ui-') as directory:
            root = Path(directory)
            render(root)
            with (root / 'layout.tsv').open() as stream:
                rows = [row for row in csv.reader(stream, delimiter='\t') if row[0] == 'T']
            for frame, heading, counter in (
                ('22-energy-unknown', 'Energy', '4/5'),
                ('23-storage-unknown', 'SD card', '5/5'),
            ):
                text = [bytes.fromhex(row[6]).decode() for row in rows if row[1] == frame]
                with self.subTest(frame=frame):
                    self.assertEqual(text[:2], [heading, counter])
                    self.assertGreaterEqual(text.count('?'), 2)
                    self.assertFalse(any(value in text for value in ('0%', '0M', '0G', '0')))


if __name__ == '__main__':
    unittest.main()
