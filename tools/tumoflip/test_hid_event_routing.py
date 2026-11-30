"""Execute the HID service's real lifecycle/handler with synthetic GATT events."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "lib/ble_profile/extra_services/hid_service.c"


def fixture():
    source = SOURCE.read_text()
    macros = "\n".join(re.findall(r"^#define (?:[^\n\\]|\\\n)*", source, re.M))
    return r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define UNUSED(x) ((void)(x))
#define COUNT_OF(x) (sizeof(x) / sizeof((x)[0]))
#define furi_assert assert
enum { BleEventNotAck, BleEventAckFlowEnable, HCI_VENDOR_SPECIFIC_DEBUG_EVT_CODE=255,
       ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE=1, ACI_GATT_SERVER_CONFIRMATION_VSEVT_CODE,
       UUID_TYPE_16, PRIMARY_SERVICE };
typedef int BleEventAckStatus;
typedef struct __attribute__((packed)) { uint8_t type, data[254]; } hci_uart_pckt;
typedef struct __attribute__((packed)) { uint8_t evt, plen, data[250]; } hci_event_pckt;
typedef struct __attribute__((packed)) { uint16_t ecode; uint8_t data[240]; } evt_blecore_aci;
typedef struct __attribute__((packed)) { uint16_t Attr_Handle; } aci_gatt_attribute_modified_event_rp0;
typedef int BleGattCharacteristicInstance;
typedef struct { struct { void* context; } data_callback; } BleGattCharacteristicDescriptorParams;
typedef struct { BleGattCharacteristicDescriptorParams* descriptor_params; } BleGattCharacteristicParams;
typedef struct { uint8_t report_idx, report_type; } HidSvcReportId;
typedef int GapSvcEventHandler;
typedef struct BleServiceHid BleServiceHid;
static int ble_svc_hid_uuid;
static bool add_ok, added, registered_after_add;
static unsigned registrations, unregistrations, initialized, deleted, updates, reserved;
static BleEventAckStatus (*registered_callback)(void*,void*);
static void* registered_context;
static const BleGattCharacteristicDescriptorParams ble_svc_hid_char_descr_template = {0};
static const BleGattCharacteristicParams ble_svc_hid_report_template = {0};
static GapSvcEventHandler token;
static bool ble_gatt_service_add(int a,const void* b,int c,unsigned count,uint16_t* handle) {
    (void)a;(void)b;(void)c;reserved=count;
    if(add_ok) { *handle=100;added=true; }
    return add_ok;
}
static GapSvcEventHandler* ble_event_dispatcher_register_svc_handler(
    BleEventAckStatus (*callback)(void*,void*),void* context) {
    registrations++;registered_after_add=added;registered_callback=callback;registered_context=context;
    return &token;
}
static void ble_event_dispatcher_unregister_svc_handler(GapSvcEventHandler* handler) {
    assert(handler==&token);unregistrations++;registered_callback=NULL;registered_context=NULL;
}
static void ble_gatt_characteristic_init(uint16_t handle,const BleGattCharacteristicParams* p,
                                         BleGattCharacteristicInstance* out) {
    assert(handle==100);(void)p;*out=++initialized;
}
static bool ble_gatt_characteristic_update(uint16_t handle,void* c,const void* data) {
    assert(handle==100);(void)c;(void)data;updates++;return true;
}
static void ble_gatt_characteristic_delete(uint16_t handle,void* c) {
    assert(handle==100);(void)c;deleted++;
}
static void ble_gatt_service_delete(uint16_t handle) {assert(handle==100);added=false;}
""" + macros + "\n" + source[source.index("typedef enum {"):source.index("typedef struct {", source.index("typedef enum {"))] + r"""
static const BleGattCharacteristicParams ble_svc_hid_chars[HidSvcGattCharacteristicCount] = {0};
""" + source[source.index("struct BleServiceHid {"):source.index("static BleEventAckStatus ble_svc_hid_event_handler")] + "\n" + "\n".join(
        function(source, signature) for signature in (
            "static BleEventAckStatus ble_svc_hid_event_handler(",
            "BleServiceHid* ble_svc_hid_start(",
            "void ble_svc_hid_stop(",
        )
    ) + r"""
static int send_event(unsigned code,unsigned handle,bool vendor) {
    hci_uart_pckt packet={0};
    hci_event_pckt* event=(void*)packet.data;
    event->evt=vendor?HCI_VENDOR_SPECIFIC_DEBUG_EVT_CODE:0;
    evt_blecore_aci* aci=(void*)event->data;aci->ecode=code;
    aci_gatt_attribute_modified_event_rp0* modified=(void*)aci->data;
    modified->Attr_Handle=handle;
    assert(registered_callback);
    return registered_callback(&packet,registered_context);
}
"""


class HidEventRoutingTests(unittest.TestCase):
    def test_foreign_writes_and_confirmations_reach_the_next_service(self):
        native(fixture() + r"""
int main(void) {
    add_ok=true;BleServiceHid* hid=ble_svc_hid_start();assert(hid);
    for(unsigned handle=0;handle<=65535;handle++) {
        int expected=(handle>100 && handle<100+reserved)?BleEventAckFlowEnable:BleEventNotAck;
        assert(send_event(ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE,handle,true)==expected);
    }
    assert(send_event(ACI_GATT_SERVER_CONFIRMATION_VSEVT_CODE,101,true)==BleEventNotAck);
    assert(send_event(99,101,true)==BleEventNotAck);
    assert(send_event(ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE,101,false)==BleEventNotAck);
    ble_svc_hid_stop(hid);assert(deleted==initialized);return 0;
}
""")

    def test_failed_service_add_leaves_no_registered_dangling_handler(self):
        native(fixture() + r"""
int main(void) {
    assert(!ble_svc_hid_start());assert(registrations==0);assert(initialized==0);
    add_ok=true;BleServiceHid* hid=ble_svc_hid_start();assert(hid);
    assert(registrations==1 && registered_after_add && registered_context==hid);
    assert(initialized==7 && updates==1 && reserved==21);
    assert(send_event(ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE,101,true)==BleEventAckFlowEnable);
    ble_svc_hid_stop(hid);assert(unregistrations==1 && !registered_callback && !added);
    assert(deleted==initialized);return 0;
}
""")


if __name__ == "__main__":
    unittest.main()
