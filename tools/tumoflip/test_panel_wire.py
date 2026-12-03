"""Bounded cosmetic-settings messages; no BLE, device, file or radio access."""
import unittest
from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_panel_layout import ROOT, model

HEADER = ROOT / 'applications/settings/desktop_settings/desktop_settings_panel_wire.h'


def wire():
    return model() + ('\n#include "' + str(HEADER) + '"\n' if HEADER.exists() else '')


class PanelWireTests(unittest.TestCase):
    def test_session_ranges_layouts_and_cycles_are_checked_before_mutating_output(self):
        native(wire() + r'''
int main(void){
 uint32_t session=0;assert(desktop_settings_panel_session("panel_remote:1234ABCD",&session));
 assert(session==0x1234ABCD&&!desktop_settings_panel_session("panel_remote:00000000",&session));
 DesktopPanelLayoutRecord record={.layout=desktop_panel_layout_default()};
 const char*good="1234ABCD:4294967295:203x:0";
 assert(desktop_settings_panel_parse_layout((const uint8_t*)good,strlen(good),session,&record));
 assert(record.generation==UINT32_MAX&&record.layout.count==3&&record.layout.pages[0]==2);
 const char*bad[]={"1234ABCD:4294967296:012x:0","1234ABCD:-1:012x:0","1234ABCD:0:001x:0","1234ABCD:0:0x2x:0","1234ABCD:0:xxxx:0","1234ABCD:0:012x:3","1234ABCE:0:012x:0","1234ABCD:0:012x:0suffix"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++){
  DesktopPanelLayoutRecord before=record;
  assert(!desktop_settings_panel_parse_layout((const uint8_t*)bad[i],strlen(bad[i]),session,&record));
  assert(!memcmp(&before,&record,sizeof(record)));
 }
 uint8_t old=99,next=99;const char*cycle="1234ABCD:0:15";
 assert(desktop_settings_panel_parse_cycle((const uint8_t*)cycle,strlen(cycle),session,&old,&next)&&old==0&&next==15);
 cycle="1234ABCD:256:60";assert(!desktop_settings_panel_parse_cycle((const uint8_t*)cycle,strlen(cycle),session,&old,&next));
 cycle="1234ABCD:0:61";assert(!desktop_settings_panel_parse_cycle((const uint8_t*)cycle,strlen(cycle),session,&old,&next));
 char output[96];assert(desktop_settings_panel_format(output,sizeof(output),&record,15,true,false));
 assert(!strcmp(output,"schema=1;gen=4294967295;pages=203x;start=0;cycle=15;mode=1;dirty=0"));
 assert(!desktop_settings_panel_format(output,8,&record,15,true,false)&&!output[0]);
 return 0;
}
''')

    def test_all_payload_bytes_lengths_and_binary_inputs_are_bounded(self):
        native(wire() + r'''
int main(void){
 uint8_t data[64];DesktopPanelLayoutRecord record={.layout=desktop_panel_layout_default()};
 for(unsigned length=0;length<=sizeof(data);length++)for(unsigned value=0;value<256;value++){
  memset(data,value,sizeof(data));DesktopPanelLayoutRecord before=record;
  bool ok=desktop_settings_panel_parse_layout(data,length,0x1234ABCD,&record);
  if(ok)assert(desktop_panel_layout_valid(&record.layout));else assert(!memcmp(&before,&record,sizeof(record)));
  uint8_t old=0,next=0;desktop_settings_panel_parse_cycle(data,length,0x1234ABCD,&old,&next);
 }
 return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
