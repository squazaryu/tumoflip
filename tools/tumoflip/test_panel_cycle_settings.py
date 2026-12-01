"""Separate, fail-closed cosmetic setting; fake SavedStruct, no device I/O."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_panel_navigation_cycle import PANEL, cycle_source


def fixture():
    io = PANEL / "desktop_panel_cycle_io_i.h"
    definitions = re.sub(r"^#(?:include|pragma)[^\n]*\n", "", io.read_text(), flags=re.M) if io.exists() else r'''
extern uint8_t desktop_panel_cycle_load(void);
extern bool desktop_panel_cycle_store(uint8_t);
'''
    shared = re.sub(r"^#(?:include|pragma)[^\n]*\n", "", (PANEL / 'desktop_panel_saved_i.h').read_text(), flags=re.M)
    return r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
static bool exists,read_ok=true,write_ok=true;
static uint8_t stored,magic=0xDA,version=1;
static size_t bytes=1;static unsigned writes;
bool saved_struct_get_metadata(const char*p,uint8_t*m,uint8_t*v,size_t*n){
 assert(!strcmp(p,"/int/.desktop_cycle"));*m=magic;*v=version;*n=bytes;return exists;
}
bool saved_struct_load(const char*p,void*out,size_t n,uint8_t m,uint8_t v){
 assert(!strcmp(p,"/int/.desktop_cycle")&&n==1&&m==0xDA&&v==1);
 if(!read_ok){return false;}
 *(uint8_t*)out=stored;return true;
}
bool saved_struct_save(const char*p,const void*in,size_t n,uint8_t m,uint8_t v){
 assert(!strcmp(p,"/int/.desktop_cycle")&&n==1&&m==0xDA&&v==1);writes++;
 if(!write_ok){return false;}
 stored=*(const uint8_t*)in;exists=true;magic=m;version=v;bytes=n;return true;
}
''' + cycle_source() + "\n" + shared + "\n" + definitions


class PanelCycleSettingsTests(unittest.TestCase):
    def test_missing_corrupt_and_invalid_settings_default_to_disabled(self):
        native(fixture() + r'''
int main(void){
 (void)desktop_panel_cycle_store;
 assert(!desktop_panel_cycle_load()&&!writes);exists=true;
 for(unsigned value=0;value<256;value++){
  stored=value;unsigned expected=(value==5||value==10||value==15||value==30||value==60)?value:0;
  assert(desktop_panel_cycle_load()==expected);
 }
 stored=10;magic=0;assert(!desktop_panel_cycle_load());magic=0xDA;
 version=2;assert(!desktop_panel_cycle_load());version=1;
 bytes=2;assert(!desktop_panel_cycle_load());bytes=1;
 read_ok=false;assert(!desktop_panel_cycle_load());assert(!writes);return 0;
}
''')

    def test_only_valid_values_are_written_and_readback_must_confirm(self):
        native(fixture() + r'''
int main(void){
 for(unsigned value=0;value<256;value++){
  bool valid=value==0||value==5||value==10||value==15||value==30||value==60;
  unsigned before=writes;assert(desktop_panel_cycle_store(value)==valid);
  assert(writes==before+(unsigned)valid);
  if(valid)assert(desktop_panel_cycle_load()==value);
 }
 write_ok=false;assert(!desktop_panel_cycle_store(30));write_ok=true;
 read_ok=false;assert(!desktop_panel_cycle_store(10));return 0;
}
''')


if __name__ == "__main__":
    unittest.main()
