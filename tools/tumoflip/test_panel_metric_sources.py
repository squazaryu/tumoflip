"""Synthetic cached Power and Storage service contracts; no hardware or files."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

ROOT = Path(__file__).resolve().parents[2]
COMMON = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
static unsigned depth,enters __attribute__((unused));
#define FURI_CRITICAL_ENTER() const unsigned __furi_critical_info=depth++;enters++
#define FURI_CRITICAL_EXIT() do{assert(depth==__furi_critical_info+1);depth--;}while(0)
'''


def body_if_present(path, signature):
    source = path.read_text() if path.exists() else ''
    return function(source, signature) if signature in source else ''


def power_info():
    source = (ROOT / 'applications/services/power/power_service/power.h').read_text()
    end = source.index('} PowerInfo;') + len('} PowerInfo;')
    return source[source.rfind('typedef struct {', 0, end):end]


def storage_source():
    return COMMON + r'''
enum {ST_EXT=0,FSE_OK=0,StorageStatusOK=0,StorageStatusNotReady,StorageStatusNotMounted,
      StorageStatusNoFS,StorageStatusNotAccessible,StorageStatusErrorInternal};
typedef struct {uint32_t total_mib,free_mib;bool valid;} StoragePanelSpace;
typedef struct Data StorageData;
typedef struct {struct {int (*fs_info)(void*,const char*,uint64_t*,uint64_t*);} common;} FS_Api;
struct Data {int status;const FS_Api*fs_api;};
typedef struct {StorageData storage[1];StoragePanelSpace panel_space;bool panel_space_requested;} Storage;
static unsigned reads;static uint64_t total=32ULL<<30,available=24ULL<<30;
static int result;static bool storage_thread;
static int info(void*ctx,const char*root,uint64_t*t,uint64_t*f){
    assert(ctx&&root&&!strcmp(root,"/")&&!depth&&storage_thread);reads++;
    *t=total;*f=available;return result;
}
static const FS_Api api={.common.fs_info=info};
void storage_panel_read(Storage*,StoragePanelSpace*,bool);
void storage_panel_tick(Storage*);
void storage_panel_invalidate(Storage*);
''' + '\n'.join(body_if_present(ROOT / 'applications/services/storage/storage_panel.c', signature)
                 for signature in ('void storage_panel_read(', 'void storage_panel_invalidate(',
                                   'void storage_panel_tick('))


class PanelMetricSourcesTests(unittest.TestCase):
    def test_storage_queries_are_deferred_coalesced_and_read_only(self):
        native(storage_source() + r'''
int main(void){
    Storage s={.storage={{.status=StorageStatusOK,.fs_api=&api}}};StoragePanelSpace out;
    for(unsigned i=0;i<100;i++)storage_panel_read(&s,&out,true);
    assert(!out.valid&&!reads&&s.panel_space_requested);
    storage_thread=true;storage_panel_tick(&s);storage_thread=false;
    assert(reads==1&&!s.panel_space_requested);storage_panel_read(&s,&out,false);
    assert(out.valid&&out.total_mib==32768&&out.free_mib==24576);
    for(unsigned i=0;i<100;i++)storage_panel_read(&s,&out,false);
    storage_thread=true;storage_panel_tick(&s);storage_thread=false;
    assert(reads==1&&!depth);return 0;
}
''')

    def test_storage_errors_removal_and_bad_metadata_never_become_zero_capacity(self):
        native(storage_source() + r'''
int main(void){
    Storage s={.storage={{.status=StorageStatusOK,.fs_api=&api}}};StoragePanelSpace out;
    for(unsigned state=StorageStatusNotReady;state<=StorageStatusErrorInternal;state++){
        s.storage[0].status=state;storage_panel_read(&s,&out,true);
        storage_thread=true;storage_panel_tick(&s);storage_thread=false;
        storage_panel_read(&s,&out,false);assert(!out.valid&&!reads);
    }
    s.storage[0].status=StorageStatusOK;
    const struct{uint64_t total,free;int error;bool valid;} cases[]={
        {0,0,0,false},{1,0,0,false},{1024,2048,0,false},
        {UINT64_MAX,0,0,false},{32ULL<<30,33ULL<<30,0,false},
        {32ULL<<30,24ULL<<30,2,false},{32ULL<<30,0,0,true},
        {32ULL<<30,32ULL<<30,0,true}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++){
        total=cases[i].total;available=cases[i].free;result=cases[i].error;
        storage_panel_read(&s,&out,true);storage_thread=true;storage_panel_tick(&s);storage_thread=false;
        storage_panel_read(&s,&out,false);assert(out.valid==cases[i].valid);
        if(!out.valid)assert(!out.total_mib&&!out.free_mib);
    }
    storage_panel_invalidate(&s);storage_panel_read(&s,&out,false);assert(!out.valid);
    total=64ULL<<30;available=60ULL<<30;storage_panel_read(&s,&out,true);
    storage_thread=true;storage_panel_tick(&s);storage_thread=false;storage_panel_read(&s,&out,false);
    assert(out.valid&&out.total_mib==65536&&out.free_mib==61440&&!depth);return 0;
}
''')

    def test_power_snapshot_uses_published_cache_without_querying_hardware(self):
        source = (ROOT / 'applications/services/power/power_service/power.c').read_text()
        update = function(source, 'static bool power_update_info(')
        getters = re.findall(r'\.(\w+) = (furi_hal_\w+)\(([^)]*)\),', update)
        macros = []
        for field, name, argument in getters:
            if not argument:
                macros.append(f'#define {name}(...) (assert(!depth),next.{field})')
        for name, key in (('current', 'current'), ('voltage', 'voltage'), ('temperature', 'temperature')):
            macros.append(f'#define furi_hal_power_get_battery_{name}(ic) (assert(!depth),'
                          f'(ic)?next.{key}_gauge:next.{key}_charger)')
        cached = body_if_present(ROOT / 'applications/services/power/power_service/power_api.c',
                                 'void power_get_info_cached(')
        native(COMMON + power_info() + r'''
enum{FuriHalPowerICCharger,FuriHalPowerICFuelGauge};
typedef struct{PowerInfo info;}Power;
static PowerInfo next;
void power_get_info_cached(Power*,PowerInfo*);
''' + '\n'.join(macros) + '\n' + update + '\n' + cached + r'''
int main(void){
    Power p={0};PowerInfo out;
    next=(PowerInfo){.charge=72,.health=93,.gauge_is_ok=true,.current_gauge=-0.034f};
    assert(power_update_info(&p));power_get_info_cached(&p,&out);
    assert(enters==2&&!depth&&!memcmp(&out,&next,sizeof(out)));
    next.current_gauge=-0.051f;next.health=90;
    assert(!power_update_info(&p));power_get_info_cached(&p,&out);
    assert(enters==4&&!depth&&!memcmp(&out,&next,sizeof(out)));return 0;
}
''')

    def test_energy_validates_gauge_ranges_and_current_before_integer_conversion(self):
        helper = ROOT / 'applications/services/desktop/desktop_panel_metrics_i.h'
        helpers = '\n'.join(body_if_present(helper, signature) for signature in (
            'static inline int16_t desktop_panel_current_ma(',
            'static inline DesktopPanelEnergy desktop_panel_energy(',
        ))
        native(COMMON + power_info() + r'''
typedef struct{int16_t current_ma;uint8_t charge,health;bool charging,sampled;}DesktopPanelEnergy;
''' + helpers + ('' if helpers.strip() else '\nextern DesktopPanelEnergy desktop_panel_energy(const PowerInfo*);\n') + r'''
int main(void){
    (void)enters;(void)depth;
    PowerInfo p={.gauge_is_ok=true,.charge=72,.health=93,.current_gauge=-0.034f};
    DesktopPanelEnergy e=desktop_panel_energy(&p);
    assert(e.charge==72&&e.health==93&&e.current_ma==-34&&!e.charging);
    p.is_charging=true;p.current_gauge=0.150f;e=desktop_panel_energy(&p);
    assert(e.charging&&e.current_ma==150);
    const float currents[]={NAN,INFINITY,-INFINITY,32.768f,-32.768f,1e30f};
    for(unsigned i=0;i<sizeof(currents)/sizeof(currents[0]);i++){
        p.current_gauge=currents[i];e=desktop_panel_energy(&p);assert(e.current_ma==INT16_MIN);
    }
    p.current_gauge=0;p.charge=101;p.health=255;e=desktop_panel_energy(&p);
    assert(e.charge==255&&e.health==255&&e.current_ma==0);
    p.gauge_is_ok=false;p.charge=72;p.health=93;e=desktop_panel_energy(&p);
    assert(e.charge==255&&e.health==255&&e.current_ma==INT16_MIN&&e.charging);
    e=desktop_panel_energy(NULL);assert(e.charge==255&&e.health==255&&e.current_ma==INT16_MIN&&!e.charging);
    return 0;
}
''')


if __name__ == '__main__':
    unittest.main()
