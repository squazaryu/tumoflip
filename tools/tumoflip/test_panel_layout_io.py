"""Dual-bank cosmetic settings: actual CRC32, failed readback and stale writers."""
from pathlib import Path
import re
import unittest
from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.render_weather_native import function
from tools.tumoflip.test_panel_layout import ROOT, model


def fixture():
    header = ROOT / 'applications/services/desktop/desktop_panel_layout_io_i.h'
    definitions = re.sub(r'^#(?:include|pragma)[^\n]*\n', '', header.read_text(), flags=re.M) if header.exists() else ''
    crc = function((ROOT / 'lib/toolbox/crc32_calc.c').read_text(), 'uint32_t crc32_calc_buffer(')
    shared = re.sub(r'^#(?:include|pragma)[^\n]*\n', '', (ROOT / 'applications/services/desktop/desktop_panel_saved_i.h').read_text(), flags=re.M)
    return model() + r'''
#include <stddef.h>
typedef struct {bool exists,read_ok;uint8_t magic,version;size_t size;uint8_t bytes[64];} Bank;
static Bank banks[2];static bool write_ok=true;static unsigned writes;
static unsigned index_for(const char*p){
 if(!strcmp(p,"/int/.desktop_pages.0"))return 0;
 assert(!strcmp(p,"/int/.desktop_pages.1"));return 1;
}
static bool saved_struct_get_metadata(const char*p,uint8_t*m,uint8_t*v,size_t*n){
 Bank*b=&banks[index_for(p)];*m=b->magic;*v=b->version;*n=b->size;return b->exists;
}
static bool saved_struct_load(const char*p,void*out,size_t n,uint8_t m,uint8_t v){
 Bank*b=&banks[index_for(p)];if(!b->read_ok||b->magic!=m||b->version!=v||b->size!=n)return false;
 memcpy(out,b->bytes,n);return true;
}
static bool saved_struct_save(const char*p,const void*in,size_t n,uint8_t m,uint8_t v){
 Bank*b=&banks[index_for(p)];writes++;if(!write_ok)return false;
 assert(n<=sizeof(b->bytes));memcpy(b->bytes,in,n);b->exists=true;b->magic=m;b->version=v;b->size=n;return true;
}
static void reset(void){memset(banks,0,sizeof(banks));banks[0].read_ok=banks[1].read_ok=true;writes=0;write_ok=true;}
''' + crc + '\n' + shared + '\n' + definitions


class PanelLayoutIOTests(unittest.TestCase):
    def test_complete_record_crc_and_generation_conflicts(self):
        native(fixture() + r'''
int main(void){
 reset();DesktopPanelLayoutRecord record={.layout=desktop_panel_layout_default()};
 assert(sizeof(record)==16);assert(crc32_calc_buffer(0,"123456789",9)==0xCBF43926);
 assert(!desktop_panel_layout_load(&record));
 assert(desktop_panel_layout_store(&record)&&record.generation==1&&writes==1);
 DesktopPanelLayoutRecord stale=record;
 assert(desktop_panel_layout_set(&record.layout,DesktopPanelPageTime,1));
 assert(desktop_panel_layout_store(&record)&&record.generation==2&&writes==2);
 assert(banks[0].exists&&banks[1].exists);
 assert(desktop_panel_layout_set(&stale.layout,DesktopPanelPageEnergy,0));
 assert(!desktop_panel_layout_store(&stale)&&writes==2);
 DesktopPanelLayoutRecord loaded={0};assert(desktop_panel_layout_load(&loaded));
 assert(!memcmp(&record,&loaded,sizeof(record)));
 for(unsigned i=0;i<16;i++){
  uint8_t old=banks[1].bytes[i];banks[1].bytes[i]^=1;
  loaded=(DesktopPanelLayoutRecord){0};assert(desktop_panel_layout_load(&loaded));
  assert(loaded.generation==1);banks[1].bytes[i]=old;
 }
 return 0;
}
''')

    def test_missing_unknown_short_read_and_unconfirmed_save_keep_old_bank(self):
        native(fixture() + r'''
int main(void){
 reset();DesktopPanelLayoutRecord r={.layout=desktop_panel_layout_default()};
 assert(desktop_panel_layout_store(&r));DesktopPanelLayoutRecord prior=r;
 assert(desktop_panel_layout_set(&r.layout,DesktopPanelPageTime,4));
 write_ok=false;assert(!desktop_panel_layout_store(&r)&&r.generation==1);write_ok=true;
 banks[1].read_ok=false;assert(!desktop_panel_layout_store(&r)&&r.generation==1);
 banks[1].read_ok=true;assert(desktop_panel_layout_store(&r)&&r.generation==2);
 assert(writes==3); // Read-back retry adopts the complete identical second bank.
 for(unsigned bad=0;bad<3;bad++){
  uint8_t m=banks[1].magic,v=banks[1].version;size_t size=banks[1].size;
  if(bad==0)banks[1].magic=0;else if(bad==1)banks[1].version=2;else banks[1].size=15;
  DesktopPanelLayoutRecord found={0};assert(desktop_panel_layout_load(&found));
  assert(!memcmp(&found,&prior,sizeof(found)));
  banks[1].magic=m;banks[1].version=v;banks[1].size=size;
 }
 return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
