"""Local clock formatting, invalid RTC samples and exact fixed-buffer bounds."""
from pathlib import Path
import unittest
from tools.tumoflip.native_optional_memory import native

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / 'applications/services/desktop/desktop_panel_clock_i.h'


def clock_source():
    return '#include <assert.h>\n#include <string.h>\n' + (
        '#include "' + str(HEADER) + '"\n' if HEADER.exists() else ''
    )


class PanelClockTests(unittest.TestCase):
    def test_midnight_noon_and_three_device_date_orders(self):
        native(clock_source() + r'''
int main(void){
 DesktopPanelClock c={.year=2026,.month=12,.day=1,.hour=0,.minute=9};
 char time[6],date[11];const char*period;
 desktop_panel_clock_text(&c,time,date,&period);
 assert(!strcmp(time,"00:09")&&!strcmp(date,"01.12.2026")&&!strcmp(period,""));
 c.format=1;desktop_panel_clock_text(&c,time,date,&period);
 assert(!strcmp(time,"12:09")&&!strcmp(period,"AM"));
 c.hour=12;desktop_panel_clock_text(&c,time,date,&period);assert(!strcmp(time,"12:09")&&!strcmp(period,"PM"));
 c.hour=23;c.format=3;desktop_panel_clock_text(&c,time,date,&period);
 assert(!strcmp(time,"11:09")&&!strcmp(date,"12/01/2026")&&!strcmp(period,"PM"));
 c.format=4;desktop_panel_clock_text(&c,time,date,&period);
 assert(!strcmp(time,"23:09")&&!strcmp(date,"2026-12-01"));return 0;
}
''')

    def test_invalid_dates_and_unknowns_never_overflow_or_look_like_real_zero(self):
        native(clock_source() + r'''
int main(void){
 DesktopPanelClock c={.year=2024,.month=2,.day=29,.hour=23,.minute=59};
 assert(desktop_panel_clock_valid(&c));c.year=2025;assert(!desktop_panel_clock_valid(&c));
 c.year=2000;assert(desktop_panel_clock_valid(&c));c.year=2100;assert(!desktop_panel_clock_valid(&c));
 c.year=2024;c.month=4;c.day=31;assert(!desktop_panel_clock_valid(&c));
 for(unsigned field=0;field<sizeof(c);field++)for(unsigned value=0;value<256;value++){
  DesktopPanelClock sample={.year=2024,.month=2,.day=29,.hour=23,.minute=59};
  ((unsigned char*)&sample)[field]=value;
  struct{char a;char time[6];char date[11];char b;}out={.a='A',.b='B'};
  const char*period="stale";desktop_panel_clock_text(&sample,out.time,out.date,&period);
  assert(out.a=='A'&&out.b=='B'&&strlen(out.time)==5&&strlen(out.date)<=10);
  if(!desktop_panel_clock_valid(&sample))assert(!strcmp(out.time,"--:--")&&!strcmp(out.date,"?")&&!strcmp(period,""));
 }
 return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
