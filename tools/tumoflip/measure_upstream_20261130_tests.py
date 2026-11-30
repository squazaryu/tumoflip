"""Measure only the adapted production functions, not whole-firmware coverage."""
from tools.tumoflip.measure_upstream_1435_tests import measure

FUNCTIONS = {
    "ble_svc_hid_event_handler",
    "ble_svc_hid_start",
    "ble_svc_hid_stop",
    "subghz_protocol_decoder_secplus_v1_feed",
    "subghz_protocol_decoder_secplus_v2_feed",
    "subghz_protocol_secplus_v2_check_packet",
    "subghz_protocol_secplus_v2_is_lead_in_burst",
    "subghz_protocol_secplus_v2_manchester_reset",
}


def main():
    from tools.tumoflip import test_hid_event_routing, test_secplus_receive_sync

    modules = (test_hid_event_routing, test_secplus_receive_sync)
    # The common measurement runner supplies run_c; normal tests keep using the
    # ASan/UBSan native runner and do not retain temporary build products.
    for module in modules:
        module.native = lambda body, module=module: module.run_c(body)
    return measure(modules, FUNCTIONS)


if __name__ == "__main__":
    raise SystemExit(main())
