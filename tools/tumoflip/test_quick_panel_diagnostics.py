"""Quick menu navigation to read-only diagnostics, using actual input C."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "applications/services/desktop/views/desktop_view_quick_settings.c"


def fixture():
    source = SOURCE.read_text()
    enum = re.search(r"typedef enum \{.*?\} DesktopQuickSettingsIndex;", source, re.S)[0]
    return r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
''' + '#include "' + str(ROOT / 'applications/services/desktop/views/desktop_events.h') + '"\n' + r'''
enum{InputTypeShort,InputTypeRepeat,InputTypeLong,InputKeyBack,InputKeyOk,InputKeyUp,InputKeyDown,InputKeyLeft,InputKeyRight};
enum{DESKTOP_QUICK_SETTINGS_LEVELS=21};
typedef struct{unsigned key,type;}InputEvent;
typedef struct{uint8_t idx;bool editing;uint8_t brightness,volume;bool vibro;}DesktopQuickSettingsViewModel;
typedef struct{DesktopQuickSettingsViewModel model;}View;
typedef struct{View*view;void(*callback)(DesktopEvent,void*);void*context;}DesktopQuickSettingsView;
static unsigned depth,events;static DesktopEvent last;
#define furi_assert assert
#define CLAMP(v,hi,lo) ((v)>(hi)?(hi):((v)<(lo)?(lo):(v)))
#define with_view_model(view,decl,body,update) do{decl=&(view)->model;depth++;body;depth--;(void)(update);}while(0)
static void record(DesktopEvent e,void*ctx){(void)ctx;assert(!depth);events++;last=e;}
''' + enum + "\n" + function(source, "static bool desktop_quick_settings_input_callback(") + r'''
static void press(DesktopQuickSettingsView*q,unsigned key){InputEvent e={.key=key,.type=InputTypeShort};assert(desktop_quick_settings_input_callback(&e,q));}
'''


class QuickPanelDiagnosticsTests(unittest.TestCase):
    def test_diagnostic_rows_are_reachable_and_open_without_editing_controls(self):
        native(fixture() + r'''
int main(void){
 View v={.model={.idx=2,.brightness=12,.volume=7,.vibro=true}};
 DesktopQuickSettingsView q={.view=&v,.callback=record};
 press(&q,InputKeyDown);assert(v.model.idx==3&&!events);
 press(&q,InputKeyOk);assert(!v.model.editing&&events==1);
 assert(last==DesktopQuickSettingsEventSleepInfo);
 press(&q,InputKeyDown);assert(v.model.idx==4);
 press(&q,InputKeyOk);assert(!v.model.editing&&events==2);
 assert(last==DesktopQuickSettingsEventFaultInfo);
 assert(v.model.brightness==12&&v.model.volume==7&&v.model.vibro);
 press(&q,InputKeyDown);assert(v.model.idx==0);
 press(&q,InputKeyUp);assert(v.model.idx==4&&!depth);return 0;
}
''')

    def test_original_controls_still_require_edit_and_notify_outside_the_lock(self):
        native(fixture() + r'''
int main(void){
 View v={.model={.brightness=12,.volume=7,.vibro=true}};
 DesktopQuickSettingsView q={.view=&v,.callback=record};
 press(&q,InputKeyOk);assert(v.model.editing);
 press(&q,InputKeyRight);assert(v.model.brightness==13&&last==DesktopQuickSettingsEventBrightnessChanged);
 press(&q,InputKeyBack);assert(!v.model.editing&&last==DesktopQuickSettingsEventSave);
 v.model.idx=2;press(&q,InputKeyOk);
 assert(!v.model.vibro&&!v.model.editing&&last==DesktopQuickSettingsEventVibroChanged);
 assert(!depth);return 0;
}
''')


if __name__ == "__main__":
    unittest.main()
