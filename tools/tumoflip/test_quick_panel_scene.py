"""Actual quick-settings scene: read-only popups and correct save/back routing."""
from pathlib import Path
import re
import unittest
from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "applications/services/desktop/scenes/desktop_scene_quick_settings.c"


def fixture():
    source = SOURCE.read_text()
    defines = "\n".join(re.findall(r"^#define [^\n]+", source, re.M))
    body = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static size_t fixture_strlcpy(char*d,const char*s,size_t n){size_t size=strlen(s);if(n){size_t copy=size<n?size:n-1;memcpy(d,s,copy);d[copy]=0;}return size;}
#define strlcpy fixture_strlcpy
''' + '#include "' + str(ROOT / "applications/services/desktop/views/desktop_events.h") + '"\n' + r'''
#define furi_assert assert
enum{DesktopSceneQuickSettings,DesktopSceneMain,DesktopViewIdQuickSettings,DesktopViewIdPopup,
     SceneManagerEventTypeCustom,SceneManagerEventTypeBack,AlignCenter,AlignBottom,AlignLeft,AlignTop};
typedef struct{unsigned type,event;}SceneManagerEvent;
typedef struct{uint32_t state;}SceneManager;
typedef struct{float display_brightness,speaker_volume;bool vibro_on;}Settings;
typedef struct{Settings settings;}Notification;
typedef struct{unsigned idx,resets;float brightness,volume;bool vibro;}Quick;
typedef int Icon;
typedef struct{const char*header,*text;const Icon*icon;bool timeout;unsigned resets;}Popup;
typedef struct{uint32_t auto_lock_delay_ms;}DesktopSettings;
typedef struct{SceneManager*scene_manager;void*view_dispatcher;Notification*notification;Quick*quick_settings;
               Popup*popup;DesktopSettings settings;char panel_info_text[64];}Desktop;
typedef struct{unsigned kind;uint32_t commit;}TumoflipCrashReport;
const Icon A_Clock_14=1,I_Warning_30x23=2,I_FaceNormal_29x14=3;
static const int sequence_volume_probe=1,sequence_display_backlight_force_on=2,sequence_single_vibro=3;
static unsigned saved,notifications,current_view,previous,back_main,holds=3;
static bool have_fault;
static uint32_t scene_manager_get_scene_state(SceneManager*s,unsigned scene){assert(scene==DesktopSceneQuickSettings);return s->state;}
static void scene_manager_set_scene_state(SceneManager*s,unsigned scene,uint32_t state){assert(scene==DesktopSceneQuickSettings);s->state=state;}
static void notification_message_save_settings(Notification*n){assert(n);saved++;}
static void notification_message(Notification*n,const void*sequence){assert(n&&sequence);notifications++;}
static void view_dispatcher_send_custom_event(void*d,DesktopEvent e){(void)d;(void)e;}
static void view_dispatcher_switch_to_view(void*d,unsigned view){(void)d;current_view=view;}
static void scene_manager_previous_scene(SceneManager*s){assert(s);previous++;}
static void scene_manager_search_and_switch_to_previous_scene(SceneManager*s,unsigned scene){assert(s&&scene==DesktopSceneMain);back_main++;}
static void desktop_quick_settings_set_callback(Quick*q,void(*cb)(DesktopEvent,void*),void*c){assert(q&&cb&&c);}
static void desktop_quick_settings_reset(Quick*q,float b,float v,bool vib){q->idx=0;q->brightness=b;q->volume=v;q->vibro=vib;q->resets++;}
static float desktop_quick_settings_get_brightness(Quick*q){return q->brightness;}
static float desktop_quick_settings_get_volume(Quick*q){return q->volume;}
static bool desktop_quick_settings_get_vibro(Quick*q){return q->vibro;}
void popup_reset(Popup*p){p->header=p->text=NULL;p->icon=NULL;p->timeout=false;p->resets++;}
void popup_disable_timeout(Popup*p){p->timeout=false;}
void popup_set_header(Popup*p,const char*t,unsigned x,unsigned y,int h,int v){(void)x;(void)y;(void)h;(void)v;p->header=t;}
void popup_set_text(Popup*p,const char*t,unsigned x,unsigned y,int h,int v){(void)x;(void)y;(void)h;(void)v;p->text=t;}
void popup_set_icon(Popup*p,unsigned x,unsigned y,const Icon*i){(void)x;(void)y;p->icon=i;}
unsigned furi_hal_power_insomnia_level(void){return holds;}
bool tumoflip_crash_journal_read(TumoflipCrashReport*r){r->kind=8;r->commit=0x12345678;return have_fault;}
const char*tumoflip_crash_journal_kind_name(unsigned k){assert(k==8);return "oom";}
''' + defines + "\n"
    for signature in (
        "static void desktop_scene_quick_settings_callback(",
        "static void desktop_scene_quick_settings_save(",
        "static void desktop_scene_quick_settings_info(",
        "void desktop_scene_quick_settings_on_enter(",
        "bool desktop_scene_quick_settings_on_event(",
        "void desktop_scene_quick_settings_on_exit(",
    ):
        if signature in source:
            body += "\n" + function(source, signature)
    body += r'''
static bool send(Desktop*d,unsigned type,unsigned event){return desktop_scene_quick_settings_on_event(d,(SceneManagerEvent){.type=type,.event=event});}
'''
    return body


class QuickPanelSceneTests(unittest.TestCase):
    def test_diagnostics_do_not_save_controls_or_reset_the_selected_row(self):
        native(fixture() + r'''
int main(void){
 SceneManager scene={0};Notification n={.settings={.display_brightness=.5f,.speaker_volume=.25f,.vibro_on=true}};
 Quick q={0};Popup p={0};Desktop d={.scene_manager=&scene,.notification=&n,.quick_settings=&q,.popup=&p,
                                  .settings.auto_lock_delay_ms=60000};
 desktop_scene_quick_settings_on_enter(&d);q.idx=3;
 assert(send(&d,SceneManagerEventTypeCustom,DesktopQuickSettingsEventSleepInfo));
 assert(current_view==DesktopViewIdPopup&&!p.timeout&&p.text==d.panel_info_text);
 assert(strstr(p.header,"Sleep")&&strstr(p.text,"60s")&&strstr(p.text,"3"));
 assert(!saved&&!notifications);
 assert(send(&d,SceneManagerEventTypeBack,0));
 assert(current_view==DesktopViewIdQuickSettings&&q.idx==3&&q.resets==1&&!back_main);
 q.idx=4;have_fault=true;
 assert(send(&d,SceneManagerEventTypeCustom,DesktopQuickSettingsEventFaultInfo));
 assert(strstr(p.text,"oom")&&strstr(p.text,"12345678"));
 assert(!saved&&!notifications&&q.idx==4);
 assert(send(&d,SceneManagerEventTypeBack,0));
 assert(current_view==DesktopViewIdQuickSettings&&q.idx==4&&!back_main);
 assert(send(&d,SceneManagerEventTypeBack,0)&&back_main==1);
 desktop_scene_quick_settings_on_exit(&d);assert(!saved);return 0;
}
''')

    def test_pending_controls_save_once_and_absent_record_is_not_a_new_fault(self):
        native(fixture() + r'''
int main(void){
 SceneManager scene={0};Notification n={0};Quick q={0};Popup p={0};
 Desktop d={.scene_manager=&scene,.notification=&n,.quick_settings=&q,.popup=&p};
 desktop_scene_quick_settings_on_enter(&d);q.volume=.75f;
 assert(send(&d,SceneManagerEventTypeCustom,DesktopQuickSettingsEventVolumeChanged));
 assert(!saved&&notifications==1&&n.settings.speaker_volume==.75f);
 assert(send(&d,SceneManagerEventTypeCustom,DesktopQuickSettingsEventFaultInfo));
 assert(saved==1&&strstr(p.text,"No saved record"));
 assert(send(&d,SceneManagerEventTypeBack,0));
 desktop_scene_quick_settings_on_exit(&d);assert(saved==1);return 0;
}
''')


if __name__ == "__main__":
    unittest.main()
