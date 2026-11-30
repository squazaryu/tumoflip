"""Coverage of named extracted Panel/Quick Settings logic, excluding hardware doubles."""
from tools.tumoflip.measure_upstream_1435_tests import measure

FUNCTIONS = {
    'desktop_panel_init', 'desktop_panel_refresh', 'desktop_panel_move_impl',
    'desktop_panel_move', 'desktop_panel_cycle_tick', 'desktop_panel_pause',
    'desktop_panel_sync', 'desktop_panel_wanted', 'desktop_panel_reload',
    'desktop_input_event_callback', 'desktop_quick_settings_input_callback',
    'desktop_scene_quick_settings_save', 'desktop_scene_quick_settings_info',
    'desktop_scene_quick_settings_on_enter', 'desktop_scene_quick_settings_on_event',
    'desktop_scene_quick_settings_on_exit', 'desktop_settings_store_panel',
    'desktop_settings_scene_start_panel_cycle_changed', 'desktop_settings_entry_for_index',
}


def main():
    from tools.tumoflip import (
        test_panel_runtime, test_panel_lifecycle, test_panel_settings,
        test_quick_panel_diagnostics, test_quick_panel_scene,
    )
    modules = (test_panel_runtime, test_panel_lifecycle, test_panel_settings,
               test_quick_panel_diagnostics, test_quick_panel_scene)
    for module in modules:
        module.native = lambda body, module=module: module.run_c(body)
    return measure(modules, FUNCTIONS)


if __name__ == '__main__':
    raise SystemExit(main())
