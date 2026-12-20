"""Keep the transmitter bound to the device API, not a copied implementation.

Adaptation boundary: Unleashed 030df611e157 / PR1228. Full firmware/FAL builds
separately verify the actual compiler/linker contract; this test performs no RF IO.
"""
from pathlib import Path
import re
import unittest
from tools.tumoflip.test_hotplug_assets import function
from tools.tumoflip.native_optional_memory import native

ROOT = Path(__file__).resolve().parents[2]


class TransmitterDeviceIncludeTests(unittest.TestCase):
    def test_transmitter_includes_the_public_device_declarations(self):
        source = (ROOT / "applications/main/subghz/scenes/subghz_scene_transmitter.c").read_text()
        self.assertTrue("#include <lib/subghz/devices/devices.h>" in source,
                        "Transmitter must include devices.h, not the device implementation")
        self.assertNotRegex(source, r'#include\s*[<\"]lib/subghz/devices/[^>\"]+\.c[>\"]')

    def test_device_api_retains_required_declarations(self):
        header = (ROOT / "lib/subghz/devices/devices.h").read_text()
        for name in ("subghz_devices_begin", "subghz_devices_end", "subghz_devices_set_frequency"):
            self.assertRegex(header, rf"\b{re.escape(name)}\s*\(")

    def test_optional_sidecar_warning_stays_compact_and_actionable(self):
        source = (ROOT / "applications/main/subghz/subghz.c").read_text()
        body = function(source, "static void\n    subghz_device_services_callback(")
        message = re.search(r'FURI_LOG_W\(TAG, "([^"]+)"\)', body).group(1)
        self.assertLessEqual(len(message.encode()), 24)
        for word in ("sidecar", "write", "failed"):
            self.assertIn(word, message.lower())

    def test_optional_sidecar_failure_keeps_the_nonfatal_callback_contract(self):
        source = (ROOT / "applications/main/subghz/subghz.c").read_text()
        body = function(source, "static void\n    subghz_device_services_callback(")
        native(r'''
#include <assert.h>
#include <stdbool.h>
#include <string.h>
enum {TumoflipDeviceServicesRequestLocation=1,TumoflipDeviceServicesResultOk=2};
typedef struct {int request,code; struct {int location;} value;} TumoflipDeviceServicesResult;
typedef struct {const char* text;} FuriString;
typedef struct {void* storage;FuriString* sidecar_path;} SubGhz;
static unsigned writes,warnings;
static bool save_ok;
static bool furi_string_empty(FuriString* s){return !s->text[0];}
static const char* furi_string_get_cstr(FuriString* s){return s->text;}
static bool tumoflip_device_services_write_sidecar(void* storage,const char* path,const char* kind,const int* location){
 assert(storage && !strcmp(path,"fixture") && !strcmp(kind,"subghz") && *location==7);
 writes++;return save_ok;
}
#define TAG "SubGhzApp"
#define FURI_LOG_W(tag,message) do{assert(!strcmp(tag,"SubGhzApp"));assert(strstr(message,"sidecar")||strstr(message,"Sidecar"));warnings++;}while(0)
''' + body + r'''
int main(void){
 FuriString path={"fixture"};SubGhz s={(void*)1,&path};
 TumoflipDeviceServicesResult r={0,2,{7}};
 subghz_device_services_callback(&r,&s);assert(!writes && !warnings);
 r.request=1;r.code=0;subghz_device_services_callback(&r,&s);assert(!writes && !warnings);
 r.code=2;path.text="";subghz_device_services_callback(&r,&s);assert(!writes && !warnings);
 path.text="fixture";save_ok=true;subghz_device_services_callback(&r,&s);assert(writes==1 && !warnings);
 save_ok=false;subghz_device_services_callback(&r,&s);assert(writes==2 && warnings==1);
 assert(!strcmp(path.text,"fixture"));return 0;
}
''')


if __name__ == "__main__":
    unittest.main()
