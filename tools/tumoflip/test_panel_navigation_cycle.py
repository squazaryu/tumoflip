"""Three desktop pages and opt-in autorotation; synthetic ticks, no device."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

ROOT = Path(__file__).resolve().parents[2]
PANEL = ROOT / "applications/services/desktop"


def cycle_source():
    header = PANEL / "desktop_panel_cycle_i.h"
    if header.exists():
        return '#include "' + str(header) + '"\n'
    return r'''
typedef struct{uint32_t last;bool armed;}DesktopPanelCycle;
extern bool desktop_panel_cycle_due(DesktopPanelCycle*,uint32_t,uint32_t,bool);
extern void desktop_panel_cycle_touch(DesktopPanelCycle*,uint32_t);
'''


class PanelNavigationCycleTests(unittest.TestCase):
    def test_default_three_pages_are_preserved_and_time_is_optional(self):
        native('#include <assert.h>\n#include "' + str(PANEL / "desktop_panel_i.h") + '"\n' + r'''
int main(void){
 assert(DesktopPanelPageCount==4&&DesktopPanelPageTime==3);
 DesktopPanelLayout layout=desktop_panel_layout_default();
 assert(layout.count==3&&desktop_panel_layout_position(&layout,DesktopPanelPageTime)==UINT8_MAX);
 assert(DesktopPanelPageStatus==0&&DesktopPanelPageEnergy==1&&DesktopPanelPageStorage==2);
 uint8_t page=0;for(unsigned i=0;i<30;i++){assert(page==i%3);page=desktop_panel_page(page,1);}
 assert(desktop_panel_page(0,-1)==2&&desktop_panel_page(2,1)==0);
 assert(desktop_panel_page(255,1)==0);return 0;
}
''')

    def test_rotation_is_opt_in_and_resets_after_input_pause_or_return(self):
        native("#include <assert.h>\n#include <stdint.h>\n#include <stdbool.h>\n" + cycle_source() + r'''
int main(void){
 DesktopPanelCycle c={0};
 assert(!desktop_panel_cycle_due(&c,0,0,true)&&!c.armed);
 assert(!desktop_panel_cycle_due(&c,100,5000,true)&&c.armed);
 assert(!desktop_panel_cycle_due(&c,5099,5000,true));
 assert(desktop_panel_cycle_due(&c,5100,5000,true));
 assert(!desktop_panel_cycle_due(&c,5100,5000,true)); /* No catch-up burst. */
 desktop_panel_cycle_touch(&c,6000);
 assert(!desktop_panel_cycle_due(&c,10999,5000,true));
 assert(desktop_panel_cycle_due(&c,11000,5000,true));
 assert(!desktop_panel_cycle_due(&c,12000,5000,false)&&!c.armed);
 assert(!desktop_panel_cycle_due(&c,1000000,5000,true));
 assert(!desktop_panel_cycle_due(&c,1004999,5000,true));
 assert(desktop_panel_cycle_due(&c,1005000,5000,true));
 assert(!desktop_panel_cycle_due(&c,1006000,0,true)&&!c.armed);
 assert(!desktop_panel_cycle_due(&c,1007000,10000,true));
 assert(!desktop_panel_cycle_due(&c,1016999,10000,true));
 assert(desktop_panel_cycle_due(&c,1017000,10000,true));return 0;
}
''')

    def test_rotation_wraps_ticks_and_does_not_schedule_many_overdue_pages(self):
        native("#include <assert.h>\n#include <stdint.h>\n#include <stdbool.h>\n" + cycle_source() + r'''
int main(void){
 DesktopPanelCycle c={.last=UINT32_MAX-2499,.armed=true};
 assert(!desktop_panel_cycle_due(&c,2499,5000,true));
 assert(desktop_panel_cycle_due(&c,2500,5000,true));
 assert(!desktop_panel_cycle_due(&c,2500,5000,true));
 assert(desktop_panel_cycle_due(&c,900000,5000,true));
 for(unsigned i=0;i<10;i++)assert(!desktop_panel_cycle_due(&c,900000+i,5000,true));
 return 0;
}
''')


if __name__ == "__main__":
    unittest.main()
