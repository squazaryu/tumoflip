"""Targeted production-function coverage; service I/O remains synthetic."""
from tools.tumoflip.measure_upstream_1435_tests import measure

FUNCTIONS = {
    'power_update_info', 'power_get_info_cached',
    'storage_panel_read', 'storage_panel_tick', 'storage_panel_invalidate',
    'desktop_panel_current_ma', 'desktop_panel_energy',
    'desktop_panel_init', 'desktop_panel_refresh',
}


def main():
    from tools.tumoflip import test_panel_metric_sources, test_panel_runtime
    modules = (test_panel_metric_sources, test_panel_runtime)
    for module in modules:
        module.native = lambda body, module=module: module.run_c(body)
    return measure(modules, FUNCTIONS)


if __name__ == '__main__':
    raise SystemExit(main())
