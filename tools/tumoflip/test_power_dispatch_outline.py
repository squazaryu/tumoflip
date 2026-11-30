"""Power request/response semantics, including deferred value-owned messages."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function
from tools.tumoflip.test_panel_metric_sources import power_info

ROOT = Path(__file__).resolve().parents[2] / 'applications/services/power/power_service'


def fixture():
    api = (ROOT / 'power_api.c').read_text()
    service = (ROOT / 'power.c').read_text()
    header = (ROOT / 'power_i.h').read_text()
    types = header[header.index('typedef enum {\n    PowerMessageTypeShutdown'):header.index('} PowerMessage;')+len('} PowerMessage;')]
    low_battery = re.search(r'case PowerMessageTypeShowBatteryLowWarning:(.*?)break;', service, re.S)[1]
    helper = function(api, 'void power_api_request(') if 'void power_api_request(' in api else ''
    return r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
enum {FuriStatusOk,FuriWaitForever=0xffffffffu};
typedef unsigned PowerBootMode;
typedef struct{unsigned value;}PowerSettings;
typedef struct{bool freed;}Lock;
typedef Lock*FuriApiLock;
''' + power_info() + '\n' + types + r'''
typedef struct{void*message_queue;PowerInfo info;bool show_battery_low_warning;}Power;
static Lock locks[8];static unsigned allocated,queued,waited;
static bool queue_fails;static PowerMessage last;static jmp_buf crash;
static PowerSettings settings={.value=19};
#define furi_assert assert
#define furi_check(c) do{if(!(c))longjmp(crash,1);}while(0)
static FuriApiLock api_lock_alloc_locked(void){assert(allocated<8);return &locks[allocated++];}
static int furi_message_queue_put(void*q,const PowerMessage*m,unsigned timeout){
    assert(q==locks&&timeout==FuriWaitForever);queued++;last=*m;return queue_fails?-1:FuriStatusOk;
}
static void api_lock_wait_unlock_and_free(FuriApiLock l){
    assert(l&&l==last.lock&&!l->freed);waited++;l->freed=true;
    switch(last.type){
    case PowerMessageTypeGetInfo:last.power_info->charge=72;break;
    case PowerMessageTypeIsBatteryHealthy:*last.bool_param=true;break;
    case PowerMessageTypeSwitchOTG:assert(*last.bool_param);break;
    case PowerMessageTypeGetSettings:*last.settings=settings;break;
    case PowerMessageTypeSetSettings:settings=*last.csettings;break;
    default:assert(false);
    }
}
''' + '\nvoid consume_low_battery(Power*power,PowerMessage msg){' + low_battery + '}\n' + helper + '\n' + '\n'.join(function(api, signature) for signature in (
        'void power_off(', 'void power_reboot(', 'void power_get_info(',
        'bool power_is_battery_healthy(', 'void power_enable_low_battery_level_notification(',
        'void power_enable_otg(',
    )) + '\n' + '\n'.join(function(service, signature) for signature in (
        'void power_api_get_settings(', 'void power_api_set_settings(',
    ))


class PowerDispatchOutlineTests(unittest.TestCase):
    def test_sync_replies_and_async_values_keep_their_lifetime(self):
        native(fixture() + r'''
int main(void){
    Power p={.message_queue=locks};PowerInfo info={0};PowerSettings out={0},in={.value=23};
    power_off(&p);assert(last.type==PowerMessageTypeShutdown&&!last.lock&&!allocated);
    power_reboot(&p,3);assert(last.type==PowerMessageTypeReboot&&last.boot_mode==3&&!last.lock);
    power_enable_low_battery_level_notification(&p,true);
    assert(last.type==PowerMessageTypeShowBatteryLowWarning&&last.bool_value&&!last.lock);
    consume_low_battery(&p,last);assert(p.show_battery_low_warning);
    power_enable_low_battery_level_notification(&p,false);assert(!last.bool_value&&!last.lock);
    consume_low_battery(&p,last);assert(!p.show_battery_low_warning);
    power_get_info(&p,&info);assert(info.charge==72);
    assert(power_is_battery_healthy(&p));power_enable_otg(&p,true);
    power_api_get_settings(&p,&out);assert(out.value==19);
    power_api_set_settings(&p,&in);assert(settings.value==23);
    assert(queued==9&&allocated==5&&waited==5);return 0;
}
''')

    def test_queue_failure_is_not_reported_as_a_completed_reply(self):
        native(fixture() + r'''
int main(void){
    (void)power_off;(void)power_reboot;(void)power_is_battery_healthy;
    (void)power_enable_low_battery_level_notification;(void)power_enable_otg;
    (void)power_api_get_settings;(void)power_api_set_settings;
    Power p={.message_queue=locks};PowerInfo info={0};queue_fails=true;
    if(!setjmp(crash)){power_get_info(&p,&info);assert(!"queue failure must not become success");}
    assert(allocated==1&&queued==1&&!waited&&!info.charge);return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
