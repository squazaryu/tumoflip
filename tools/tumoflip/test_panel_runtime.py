"""Run actual Panel controller bodies with cached services and deterministic time."""
from pathlib import Path
import unittest
from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.render_weather_native import function
from tools.tumoflip.test_panel_metric_sources import power_info

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "applications/services/desktop/desktop_panel.c"

HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "PANEL_HEADER"
POWER_INFO
#define RECORD_POWER "power"
typedef struct Power {unsigned unused;} Power;
typedef struct Storage {unsigned unused;} Storage;
typedef struct {unsigned key,type;} InputEvent;
enum {InputKeyLeft,InputKeyRight,InputKeyOk,InputTypeShort=3,InputTypeLong,
 DesktopPanelEventPrevious=100,DesktopPanelEventNext,ViewModelTypeLockFree=1,
 FuriTimerTypePeriodic=2,LayerMAX=2,InputTypePress=0,InputTypeRelease=1};
static const unsigned gpio_button_back=0;
typedef struct {unsigned model_type;void*model;void*context;void*draw;void*input;} View;
typedef struct {bool armed;uint32_t period;void(*callback)(void*);void*context;} FuriTimer;
typedef struct {struct {unsigned index;uint8_t value[2];} display;} Notification;
typedef struct {unsigned kind;uint32_t commit;} TumoflipCrashReport;
typedef struct {
 DesktopSettings settings;DesktopPanelSettings panel_settings;DesktopPanelModel panel_model;
 View panel_view;FuriTimer*panel_motion_timer;Notification*notification;
 bool panel_attached,panel_stalled,panel_timer_armed,panel_ready,panel_safe_boot,locked;
 uint8_t panel_sd_state;void*view_dispatcher;
 Storage*storage;Power*panel_power;uint32_t panel_space_at;bool panel_space_queried;
 DesktopPanelCycle panel_cycle;uint8_t panel_cycle_seconds;
} Desktop;
static unsigned depth,updates,events,last_event,starts,stops,loads;
static uint32_t tick,heap=131071;static uint16_t holds;
static bool clock_must_be_atomic;
static bool radio,back_high=true,have_fault,have_profile;
static unsigned diagnostic_reads;
static DesktopPanelSettings stored;static FuriTimer timer;static const void*capability;
static const void*cycle_capability;static uint8_t cycle_stored;static unsigned cycle_reads,auto_lock_starts;
static Power power_service;static bool power_present;
static PowerInfo power_cache;static StoragePanelSpace space_cache;
static unsigned power_reads,power_opens,space_reads,space_requests;
#ifdef DESKTOP_PANEL_LAYOUT_CAPABILITY
#include "DATETIME_HEADER"
enum {LocaleTimeFormat12h=1,LocaleDateFormatYMD=2};
static bool have_layout;
static DesktopPanelLayoutRecord stored_layout;
static unsigned layout_reads,clock_reads;
static DateTime clock_sample;
static bool clock_valid=true;
bool desktop_panel_layout_load(DesktopPanelLayoutRecord*r){layout_reads++;if(have_layout)*r=stored_layout;return have_layout;}
void furi_hal_rtc_get_datetime(DateTime*d){assert(!depth);clock_reads++;*d=clock_sample;}
bool datetime_validate_datetime(DateTime*d){(void)d;return clock_valid;}
unsigned locale_get_time_format(void){return 1;}
unsigned locale_get_date_format(void){return 2;}
#endif
#define FURI_CRITICAL_ENTER() ++depth
#define FURI_CRITICAL_EXIT() do{assert(depth);--depth;}while(0)
#define furi_assert assert
size_t strlcpy(char*d,const char*s,size_t n){size_t l=strlen(s);if(n){size_t c=l<n?l:n-1;memcpy(d,s,c);d[c]=0;}return l;}
size_t memmgr_get_free_heap(void){assert(!depth);return heap;}
uint16_t furi_hal_power_insomnia_level(void){assert(!depth);return holds;}
bool furi_hal_bt_is_active(void){assert(!depth);return radio;}
bool tumoflip_crash_journal_read(TumoflipCrashReport*r){assert(!depth);diagnostic_reads++;r->kind=1;r->commit=0x12345678;return have_fault;}
const char* tumoflip_crash_journal_kind_name(unsigned k){assert(k==1);return "Extremely long synthetic fault name";}
void view_request_update(View*v){assert(!depth&&v);updates++;}
void desktop_panel_stop_motion(Desktop*d){assert(!depth);if(d->panel_timer_armed){stops++;d->panel_timer_armed=false;timer.armed=false;}}
uint32_t furi_get_tick(void){if(clock_must_be_atomic)assert(depth);return tick;}
uint32_t furi_ms_to_ticks(uint32_t ms){return ms;}
void furi_timer_start(FuriTimer*t,uint32_t period){assert(!depth&&t==&timer);starts++;t->armed=true;t->period=period;}
void view_dispatcher_send_custom_event(void*d,unsigned event){(void)d;assert(!depth);events++;last_event=event;}
bool desktop_panel_load(DesktopPanelSettings*p){assert(!depth);loads++;if(have_profile)*p=stored;return have_profile;}
bool furi_hal_gpio_read(const void*p){(void)p;assert(!depth);return back_high;}
void view_init(View*v){memset(v,0,sizeof(*v));}
void view_set_context(View*v,void*c){v->context=c;}
void view_set_draw_callback(View*v,void(*c)(void*,void*)){v->draw=(void*)c;}
void view_set_input_callback(View*v,bool(*c)(InputEvent*,void*)){v->input=(void*)c;}
void desktop_panel_draw(void*c,void*m){(void)c;(void)m;}
FuriTimer* furi_timer_alloc(void(*c)(void*),unsigned type,void*d){assert(type==FuriTimerTypePeriodic&&!depth);timer.callback=c;timer.context=d;return &timer;}
void furi_record_create(const char*name,void*p){assert(!depth);if(!strcmp(name,RECORD_DESKTOP_PANEL))capability=p;else{assert(!strcmp(name,RECORD_DESKTOP_PANEL_CYCLE));cycle_capability=p;}}
bool furi_record_exists(const char*name){assert(!depth&&!strcmp(name,RECORD_POWER));return power_present;}
void*furi_record_open(const char*name){assert(!depth&&power_present&&!strcmp(name,RECORD_POWER));power_opens++;return &power_service;}
void power_get_info_cached(Power*p,PowerInfo*info){assert(!depth&&p==&power_service);power_reads++;*info=power_cache;}
void storage_panel_read(Storage*s,StoragePanelSpace*out,bool request){(void)s;assert(!depth);space_reads++;*out=space_cache;if(request)space_requests++;}
uint8_t desktop_panel_cycle_load(void){assert(!depth);cycle_reads++;return cycle_stored;}
void desktop_start_auto_lock_timer(Desktop*d){assert(!depth&&d);auto_lock_starts++;}
'''


def production():
    source = SOURCE.read_text()
    result = HARNESS.replace("PANEL_HEADER", str(ROOT / "applications/services/desktop/desktop_panel_i.h")).replace("POWER_INFO", power_info()).replace("DATETIME_HEADER", str(ROOT / "lib/datetime/datetime.h"))
    metrics = ROOT / 'applications/services/desktop/desktop_panel_metrics_i.h'
    for signature in ('static inline int16_t desktop_panel_current_ma(',
                      'static inline DesktopPanelEnergy desktop_panel_energy('):
        result += '\n' + function(metrics.read_text(), signature)
    for signature in ("static bool desktop_panel_display_on(", "static void desktop_panel_refresh(",
                      "static void desktop_panel_motion_tick(", "static void desktop_panel_move_impl(",
                      "void desktop_panel_move(", "static void desktop_panel_cycle_tick(", "void desktop_panel_pause(",
                      "static bool desktop_panel_input(", "void desktop_panel_reload(", "void desktop_panel_init("):
        if signature in source:
            result += "\n" + function(source, signature).replace("static bool", "bool", 1).replace("static void", "void", 1)
    result += "\n" + function((ROOT / "applications/services/desktop/desktop.c").read_text(),
                              "static void desktop_input_event_callback(").replace("static void", "void", 1)
    return result


class PanelRuntimeTests(unittest.TestCase):
    def test_layout_startup_reload_and_manual_auto_navigation_use_the_visible_order(self):
        native(production() + r'''
int main(void){
 Desktop d={0};desktop_panel_init(&d);
 assert(d.panel_model.layout.count==3);
 stored_layout=(DesktopPanelLayoutRecord){.generation=1,.layout=desktop_panel_layout_default()};
 assert(desktop_panel_layout_set(&stored_layout.layout,DesktopPanelPageTime,1));
 assert(desktop_panel_layout_set(&stored_layout.layout,DesktopPanelPageEnergy,0));
 assert(desktop_panel_layout_start(&stored_layout.layout,DesktopPanelPageStorage));
 have_layout=true;desktop_panel_reload(&d);
 assert(d.panel_model.page==DesktopPanelPageStorage&&d.panel_model.layout.count==3);
 d.panel_ready=true;d.panel_model.active=true;
 desktop_panel_move(&d,1);assert(desktop_panel_layout_page(&d.panel_model.layout,d.panel_model.page)==DesktopPanelPageTime);
 desktop_panel_reload(&d);assert(desktop_panel_layout_page(&d.panel_model.layout,d.panel_model.page)==DesktopPanelPageTime);
 assert(desktop_panel_layout_set(&stored_layout.layout,DesktopPanelPageTime,0));
 desktop_panel_reload(&d);assert(desktop_panel_layout_page(&d.panel_model.layout,d.panel_model.page)==DesktopPanelPageStorage);
 d.panel_cycle_seconds=5;tick=100;desktop_panel_cycle_tick(&d);tick=5100;
 desktop_panel_cycle_tick(&d);assert(d.panel_model.page==DesktopPanelPageStatus);
 assert(!events&&!auto_lock_starts&&!depth);return 0;
}
''')

    def test_clock_samples_only_its_visible_page_and_keeps_invalid_values_unknown(self):
        native(production() + r'''
int main(void){
 Desktop d={0};desktop_panel_init(&d);
 clock_sample=(DateTime){.year=2026,.month=12,.day=1,.hour=23,.minute=59,.weekday=2};
 desktop_panel_refresh(&d);assert(!clock_reads);
 assert(desktop_panel_layout_set(&d.panel_model.layout,DesktopPanelPageTime,4));
 d.panel_model.page=3;desktop_panel_refresh(&d);
 assert(clock_reads==1&&d.panel_model.snapshot.clock.year==2026);
 assert(d.panel_model.snapshot.clock.hour==23&&d.panel_model.snapshot.clock.format==5);
 clock_valid=false;desktop_panel_refresh(&d);
 assert(!d.panel_model.snapshot.clock.year&&!power_reads&&!space_reads&&!diagnostic_reads);
 return 0;
}
''')

    def test_actual_cycle_never_synthesizes_input_or_wakes_and_pauses_on_lock(self):
        native(production() + r'''
int main(void){
 Desktop d={0};desktop_panel_init(&d);d.panel_model.active=true;d.panel_cycle_seconds=5;
 clock_must_be_atomic=true;
 desktop_panel_cycle_tick(&d);assert(!updates&&!events&&!starts&&!auto_lock_starts);
 tick=4999;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==0);
 tick=5000;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==1&&updates==1);
 assert(!events&&!starts&&!auto_lock_starts);
 tick=6000;desktop_panel_move(&d,-1);assert(d.panel_model.page==0);
 tick=10999;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==0);
 tick=11000;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==1);
 InputEvent press={.key=InputKeyOk,.type=InputTypePress};tick=12000;
 desktop_input_event_callback(&press,&d);assert(auto_lock_starts==1);
 tick=16999;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==1);
 d.locked=true;tick=50000;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==1&&!d.panel_cycle.armed);
 d.locked=false;tick=50001;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==1);
 tick=55001;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==2);
 desktop_panel_pause(&d);assert(!d.panel_cycle.armed&&!d.panel_model.active);
 d.panel_model.active=true;tick=100000;desktop_panel_cycle_tick(&d);assert(d.panel_model.page==2);
 assert(!events&&!starts&&auto_lock_starts==1&&!depth);return 0;
}
''')

    def test_metrics_sample_only_their_page_and_throttle_sd_across_tick_wrap(self):
        native(production() + r'''
int main(void){
 (void)desktop_panel_energy;
 Desktop d={0};desktop_panel_init(&d);d.panel_sd_state=2;
 desktop_panel_refresh(&d);assert(!power_reads&&!space_reads&&!space_requests);
 d.panel_model.page=DesktopPanelPageEnergy;desktop_panel_refresh(&d);
 assert(d.panel_model.snapshot.energy.charge==255&&!power_reads&&!power_opens);
 power_present=true;power_cache=(PowerInfo){.gauge_is_ok=true,.charge=72,.health=93,.current_gauge=-0.034f};
 desktop_panel_refresh(&d);assert(power_reads==1&&power_opens==1);
 assert(d.panel_model.snapshot.energy.charge==72&&d.panel_model.snapshot.energy.current_ma==-34);
 desktop_panel_refresh(&d);assert(power_reads==2&&power_opens==1);
 d.panel_model.page=DesktopPanelPageStorage;tick=UINT32_MAX-999;
 desktop_panel_refresh(&d);assert(space_reads==1&&space_requests==1&&!d.panel_model.snapshot.space.valid);
 space_cache=(StoragePanelSpace){.valid=true,.total_mib=32768,.free_mib=24576};
 tick+=14999;desktop_panel_refresh(&d);assert(space_requests==1&&d.panel_model.snapshot.space.valid);
 tick++;desktop_panel_refresh(&d);assert(space_requests==2);
 d.panel_sd_state=1;desktop_panel_refresh(&d);assert(!d.panel_model.snapshot.space.valid&&space_requests==2);
 d.panel_sd_state=2;d.panel_space_queried=false;desktop_panel_refresh(&d);assert(space_requests==3);
 d.panel_model.page=DesktopPanelPageStatus;unsigned before=space_reads;
 desktop_panel_refresh(&d);assert(space_reads==before&&power_reads==2);return 0;
}
''')

    def test_init_is_inert_and_profile_reload_has_no_write_path(self):
        native(production() + r'''
int main(void){
 Desktop d={0};memset(&d.settings,0x7f,sizeof(d.settings));back_high=false;
 desktop_panel_init(&d);
 assert(!d.panel_ready&&!d.panel_model.active&&!timer.armed&&!starts&&!loads&&!events);
 assert(d.panel_safe_boot&&d.panel_settings.mode==DesktopModeWallpaper);
 assert(d.panel_motion_timer==&timer&&timer.context==&d&&timer.callback);
 assert(capability&&*(const uint32_t*)capability==DESKTOP_PANEL_LAYOUT_CAPABILITY);
 assert(cycle_capability&&*(const uint32_t*)cycle_capability==1&&!d.panel_cycle_seconds);
 assert(d.panel_view.model==&d.panel_model&&d.panel_view.context==&d);
 memset(&d.settings,0,sizeof(d.settings));strcpy(d.settings.favorite_apps[FavoriteAppLeftLong].name_or_path,"Classic");
 desktop_panel_reload(&d);assert(loads==1&&!strcmp(d.panel_settings.held[0].name_or_path,"Classic"));
 stored=d.panel_settings;stored.mode=DesktopModeDashboard;strcpy(stored.held[0].name_or_path,"Panel");have_profile=true;
 desktop_panel_reload(&d);assert(loads==2&&d.panel_settings.mode==DesktopModeDashboard);
 assert(!strcmp(d.panel_settings.held[0].name_or_path,"Panel"));
 assert(!strcmp(d.settings.favorite_apps[FavoriteAppLeftLong].name_or_path,"Classic"));
 return 0;
}
''')

    def test_motion_tick_never_posts_events_or_starts_a_timer(self):
        native(production() + r'''
int main(void){
 Desktop d={0};desktop_panel_init(&d);d.panel_model.active=true;d.panel_model.motion=true;
 tick=UINT32_MAX-79;desktop_panel_move(&d,1);
 assert(d.panel_model.page==1&&d.panel_model.offset==112&&timer.armed&&timer.period==40);
 for(unsigned i=0;i<4;i++){tick+=40;timer.callback(timer.context);}
 assert(!d.panel_model.offset&&!d.panel_model.direction&&starts==1&&!events);
 unsigned before=updates;timer.callback(timer.context);assert(updates==before);
 d.panel_model.motion=false;desktop_panel_move(&d,-1);
 assert(d.panel_model.page==0&&!d.panel_model.offset&&!timer.armed&&stops==1);
 d.panel_model.active=false;before=updates;desktop_panel_move(&d,1);assert(updates==before&&starts==1);
 InputEvent key={.key=InputKeyLeft,.type=InputTypeShort};
 d.locked=true;assert(!desktop_panel_input(&key,&d)&&!events);
 d.locked=false;d.panel_model.active=true;
 assert(desktop_panel_input(&key,&d)&&events==1&&last_event==DesktopPanelEventPrevious);
 key.key=InputKeyRight;assert(desktop_panel_input(&key,&d)&&last_event==DesktopPanelEventNext);
 key.type=InputTypeLong;assert(!desktop_panel_input(&key,&d));
 key.type=InputTypeShort;key.key=InputKeyOk;assert(!desktop_panel_input(&key,&d)&&events==2);
 return 0;
}
''')

    def test_first_page_key_after_backlight_sleep_is_not_a_classic_shortcut(self):
        native(production() + r'''
int main(void){
 Desktop d={0};desktop_panel_init(&d);d.panel_ready=true;
 d.panel_model.active=false; /* Backlight sleep pauses drawing, but does not lock. */
 InputEvent key={.key=InputKeyLeft,.type=InputTypeShort};
 assert(desktop_panel_input(&key,&d)&&events==1&&last_event==DesktopPanelEventPrevious);
 assert(!d.panel_model.active&&!timer.armed); /* Desktop thread decides when to resume. */
 d.locked=true;key.key=InputKeyRight;
 assert(!desktop_panel_input(&key,&d)&&events==1);
 return 0;
}
''')

    def test_cached_status_unknown_fields_and_redraw_loop_prevention(self):
        native(production() + r'''
int main(void){
 Notification notification={.display={.index=0,.value={0,1}}};Desktop d={.notification=&notification};
 assert(!desktop_panel_display_on(&d));notification.display.index=1;assert(desktop_panel_display_on(&d));
 notification.display.index=LayerMAX;assert(!desktop_panel_display_on(&d));
 d.panel_sd_state=0;desktop_panel_refresh(&d);
 assert(d.panel_model.snapshot.sd_state==0&&d.panel_model.snapshot.heap_kb==127&&!diagnostic_reads);
 unsigned before=updates;holds=2;desktop_panel_refresh(&d);assert(updates==before&&!diagnostic_reads);
 radio=true;d.panel_sd_state=2;have_fault=true;d.settings.auto_lock_delay_ms=60000;
 desktop_panel_refresh(&d);assert(updates==before+1);
 DesktopPanelSnapshot*s=&d.panel_model.snapshot;
 assert(s->bt_on&&s->sd_state==2&&!diagnostic_reads);
 before=updates;desktop_panel_refresh(&d);assert(updates==before);
 d.panel_sd_state=1;desktop_panel_refresh(&d);assert(updates==before+1&&!depth);
 return 0;
}
''')


if __name__ == "__main__":
    unittest.main()
