"""Targeted production-function coverage; service I/O remains synthetic."""
from tools.tumoflip.measure_upstream_1435_tests import measure

FUNCTIONS = {
    'power_update_info', 'power_get_info_cached',
    'storage_panel_read', 'storage_panel_tick', 'storage_panel_invalidate',
    'desktop_panel_current_ma', 'desktop_panel_energy',
    'desktop_panel_init', 'desktop_panel_refresh',
    'storage_api_call', 'storage_file_command_bool', 'storage_file_command_uint64',
    'storage_file_read_underlying', 'storage_sd_command', 'storage_sd_status',
    'storage_common_fs_info', 'storage_common_resolve_path_and_ensure_app_directory',
    'power_api_request', 'power_off', 'power_reboot', 'power_get_info',
    'power_is_battery_healthy', 'power_enable_low_battery_level_notification',
    'power_enable_otg', 'power_api_get_settings', 'power_api_set_settings',
}


def main():
    from tools.tumoflip import (test_panel_metric_sources, test_panel_runtime,
                               test_storage_dispatch_outline, test_power_dispatch_outline)
    modules = (test_panel_metric_sources, test_panel_runtime,
               test_storage_dispatch_outline, test_power_dispatch_outline)
    for module in modules:
        module.native = lambda body, module=module: module.run_c(body)
    return measure(modules, FUNCTIONS)


if __name__ == '__main__':
    raise SystemExit(main())
