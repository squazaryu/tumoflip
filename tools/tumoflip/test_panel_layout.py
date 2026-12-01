"""Page ordering/hiding/start selection using actual pure C; no device IO."""
from pathlib import Path
import unittest
from tools.tumoflip.native_optional_memory import native

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / 'applications/services/desktop/desktop_panel_layout_i.h'


def model():
    return '#include <assert.h>\n#include <stdint.h>\n#include <stdbool.h>\n#include <string.h>\n' + (
        '#include "' + str(HEADER) + '"\n' if HEADER.exists() else ''
    )


class PanelLayoutTests(unittest.TestCase):
    def test_defaults_preserve_the_three_main_pages_and_clock_is_optional(self):
        native(model() + r'''
int main(void) {
 DesktopPanelLayout layout = desktop_panel_layout_default();
 assert(desktop_panel_layout_valid(&layout));
 assert(sizeof(layout) == 8 && layout.count == 3 && layout.start == DesktopPanelPageStatus);
 assert(layout.pages[0] == DesktopPanelPageStatus && layout.pages[1] == DesktopPanelPageEnergy);
 assert(layout.pages[2] == DesktopPanelPageStorage && layout.pages[3] == UINT8_MAX);
 assert(desktop_panel_layout_position(&layout, DesktopPanelPageTime) == UINT8_MAX);
 assert(desktop_panel_layout_move(&layout, DesktopPanelPageStatus, -1) == DesktopPanelPageStorage);
 assert(desktop_panel_layout_move(&layout, DesktopPanelPageStorage, 1) == DesktopPanelPageStatus);
 return 0;
}
''')

    def test_order_hiding_and_start_are_validated_without_empty_carousel(self):
        native(model() + r'''
int main(void) {
 DesktopPanelLayout layout = desktop_panel_layout_default();
 assert(desktop_panel_layout_set(&layout, DesktopPanelPageTime, 1));
 assert(layout.count == 4 && layout.pages[0] == DesktopPanelPageTime);
 assert(desktop_panel_layout_start(&layout, DesktopPanelPageTime));
 assert(layout.start == DesktopPanelPageTime);
 assert(desktop_panel_layout_set(&layout, DesktopPanelPageEnergy, 4));
 assert(layout.pages[3] == DesktopPanelPageEnergy);
 assert(desktop_panel_layout_move(&layout, DesktopPanelPageEnergy, 1) == DesktopPanelPageTime);
 assert(desktop_panel_layout_set(&layout, DesktopPanelPageTime, 0));
 assert(layout.start == layout.pages[0] && layout.count == 3);
 assert(!desktop_panel_layout_start(&layout, DesktopPanelPageTime));
 while(layout.count > 1) assert(desktop_panel_layout_set(&layout, layout.pages[0], 0));
 DesktopPanelLayout copy = layout;
 assert(!desktop_panel_layout_set(&layout, layout.pages[0], 0));
 assert(!memcmp(&layout, &copy, sizeof(layout)));
 assert(desktop_panel_layout_move(&layout, 255, 1) == layout.start);
 return 0;
}
''')

    def test_every_edit_and_all_byte_values_preserve_or_reject_the_invariants(self):
        native(model() + r'''
int main(void) {
 DesktopPanelLayout layout = desktop_panel_layout_default();
 for(unsigned round=0;round<100;round++) for(unsigned page=0;page<256;page++) {
  for(unsigned position=0;position<6;position++) {
   DesktopPanelLayout before = layout;
   bool result = desktop_panel_layout_set(&layout, page, position);
   assert(desktop_panel_layout_valid(&layout));
   if(!result) assert(!memcmp(&layout,&before,sizeof(layout)));
   else {
    for(unsigned i=0;i<layout.count;i++) {
     unsigned current=layout.pages[i];
     assert(desktop_panel_layout_position(&layout,current)==i);
     assert(desktop_panel_layout_move(&layout,current,1)==layout.pages[(i+1)%layout.count]);
     assert(desktop_panel_layout_move(&layout,current,-1)==layout.pages[(i+layout.count-1)%layout.count]);
    }
   }
  }
 }
 for(unsigned field=0;field<sizeof(layout);field++) for(unsigned value=0;value<256;value++) {
  DesktopPanelLayout altered=layout;((uint8_t*)&altered)[field]=value;
  if(desktop_panel_layout_valid(&altered)) {
   assert(altered.count>=1 && altered.count<=4);
   assert(desktop_panel_layout_position(&altered,altered.start)!=UINT8_MAX);
   for(unsigned i=altered.count;i<4;i++) assert(altered.pages[i]==UINT8_MAX);
  }
 }
 return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
