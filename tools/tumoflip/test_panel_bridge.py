"""Actual panel editor command processor; fake settings IO, no BLE/device."""
import unittest
from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.render_weather_native import function
from tools.tumoflip.test_panel_wire import ROOT, wire

SOURCE = ROOT / 'applications/settings/desktop_settings/desktop_settings_panel_bridge.c'


def fixture():
    text = SOURCE.read_text() if SOURCE.exists() else ''
    body = wire() + r'''
typedef struct {
 DesktopPanelLayoutRecord layout;bool supports_layout,remote_mode,layout_dirty,cycle_dirty,remote_applied;
 uint32_t remote_session;uint8_t cycle_seconds;
} DesktopSettingsApp;
static unsigned layout_writes,cycle_writes;static bool write_ok=true;
static uint8_t saved_cycle;
enum {FuriHalRtcFlagLock=1};
static bool locked;
static bool furi_hal_rtc_is_flag_set(unsigned flag){assert(flag==FuriHalRtcFlagLock);return locked;}
static bool desktop_panel_layout_load(DesktopPanelLayoutRecord*r){(void)r;return false;}
static uint8_t desktop_panel_cycle_load(void){return saved_cycle;}
static bool desktop_panel_layout_store(DesktopPanelLayoutRecord*r){layout_writes++;if(!write_ok)return false;r->generation++;return true;}
static bool desktop_panel_cycle_store(uint8_t s){cycle_writes++;if(!write_ok)return false;saved_cycle=s;return true;}
'''
    signature = 'static const char* desktop_settings_panel_process('
    return body + (function(text, signature) if signature in text else
                   'extern const char* desktop_settings_panel_process(DesktopSettingsApp*,const char*,const uint8_t*,size_t,bool*);')


class PanelBridgeTests(unittest.TestCase):
    def test_only_owned_remote_session_can_save_and_close(self):
        native(fixture() + r'''
int main(void){
 DesktopSettingsApp app={.layout={.layout=desktop_panel_layout_default()},.supports_layout=true,.remote_mode=true,.remote_session=0x1234ABCD};bool close=false;
 const uint8_t*get=(const uint8_t*)"1234ABCD";
 assert(!desktop_settings_panel_process(&app,"get",get,8,&close)&&!close&&!layout_writes&&!cycle_writes);
 assert(desktop_settings_panel_process(&app,"close",(const uint8_t*)"1234ABCE",8,&close)&&!close);
 const char*layout="1234ABCD:0:203x:0";
 assert(!desktop_settings_panel_process(&app,"layout",(const uint8_t*)layout,strlen(layout),&close));
 assert(layout_writes==1&&app.layout.generation==1&&app.layout.layout.pages[0]==2&&app.remote_applied);
 const char*cycle="1234ABCD:0:15";
 assert(!desktop_settings_panel_process(&app,"cycle",(const uint8_t*)cycle,strlen(cycle),&close));
 assert(cycle_writes==1&&app.cycle_seconds==15);
 assert(desktop_settings_panel_process(&app,"cycle",(const uint8_t*)cycle,strlen(cycle),&close));
 assert(cycle_writes==1);
 assert(!desktop_settings_panel_process(&app,"close",get,8,&close)&&close);
 return 0;
}
''')

    def test_failed_save_and_native_dirty_state_never_claim_success(self):
        native(fixture() + r'''
int main(void){
 DesktopSettingsApp app={.layout={.layout=desktop_panel_layout_default()},.supports_layout=true,.remote_mode=true,.remote_session=0x1234ABCD};bool close;
 const char*layout="1234ABCD:0:203x:0";
 DesktopPanelLayoutRecord prior=app.layout;
 app.layout_dirty=true;
 assert(desktop_settings_panel_process(&app,"layout",(const uint8_t*)layout,strlen(layout),&close));
 assert(!layout_writes&&!memcmp(&prior,&app.layout,sizeof(prior)));
 app.layout_dirty=false;write_ok=false;
 locked=true;assert(desktop_settings_panel_process(&app,"layout",(const uint8_t*)layout,strlen(layout),&close)&&!layout_writes);locked=false;
 assert(desktop_settings_panel_process(&app,"layout",(const uint8_t*)layout,strlen(layout),&close));
 assert(layout_writes==1&&!app.remote_applied&&!memcmp(&prior,&app.layout,sizeof(prior)));
 app.remote_mode=false;assert(desktop_settings_panel_process(&app,"close",(const uint8_t*)"1234ABCD",8,&close)&&!close);
 return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
