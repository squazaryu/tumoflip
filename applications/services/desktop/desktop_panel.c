#include "desktop_i.h"
#include "desktop_panel.h"
#include "desktop_panel_io_i.h"
#include "desktop_panel_cycle_io_i.h"
#include "desktop_panel_layout_io_i.h"
#include "desktop_panel_metrics_i.h"
#include "scenes/desktop_scene.h"
#include "views/desktop_view_panel.h"
#include <gui/gui_i.h>
#include <furi_hal.h>
#include <core/memmgr.h>
#include <locale/locale.h>
#include <power/power_service/power_snapshot_i.h>

static bool desktop_panel_display_on(Desktop* desktop) {
    FURI_CRITICAL_ENTER();
    const unsigned layer = desktop->notification->display.index;
    const bool awake = layer < LayerMAX && desktop->notification->display.value[layer] != 0;
    FURI_CRITICAL_EXIT();
    return awake;
}

bool desktop_panel_wanted(Desktop* desktop) {
    return desktop->panel_ready && !desktop->panel_safe_boot && !desktop->app_running &&
           desktop->panel_settings.mode == DesktopModeDashboard &&
           scene_manager_get_current_scene(desktop->scene_manager) ==
               (desktop->locked ? DesktopSceneLocked : DesktopSceneMain) &&
           desktop_panel_display_on(desktop) &&
           !gui_active_view_port_count(desktop->gui, GuiLayerFullscreen) &&
           !gui_active_view_port_count(desktop->gui, GuiLayerWindow);
}

static void desktop_panel_refresh(Desktop* desktop) {
    DesktopPanelSnapshot snapshot = {0};
    snapshot.heap_kb = memmgr_get_free_heap() / 1024U;
    snapshot.bt_on = furi_hal_bt_is_active();
    FURI_CRITICAL_ENTER();
    snapshot.sd_state = desktop->panel_sd_state;
    FURI_CRITICAL_EXIT();
    const uint8_t page =
        desktop_panel_layout_page(&desktop->panel_model.layout, desktop->panel_model.page);
    if(page == DesktopPanelPageEnergy) {
        if(!desktop->panel_power && furi_record_exists(RECORD_POWER))
            desktop->panel_power = furi_record_open(RECORD_POWER);
        PowerInfo info;
        if(desktop->panel_power) power_get_info_cached(desktop->panel_power, &info);
        snapshot.energy = desktop_panel_energy(desktop->panel_power ? &info : NULL);
    } else if(page == DesktopPanelPageStorage && snapshot.sd_state == 2) {
        const uint32_t now = furi_get_tick();
        const bool request = !desktop->panel_space_queried ||
                             (uint32_t)(now - desktop->panel_space_at) >= furi_ms_to_ticks(15000);
        storage_panel_read(desktop->storage, &snapshot.space, request);
        if(request) {
            desktop->panel_space_at = now;
            desktop->panel_space_queried = true;
        }
    } else if(page == DesktopPanelPageTime) {
        DateTime date;
        furi_hal_rtc_get_datetime(&date);
        if(datetime_validate_datetime(&date)) {
            const uint8_t order = locale_get_date_format();
            snapshot.clock = (DesktopPanelClock){
                .year = date.year,
                .month = date.month,
                .day = date.day,
                .hour = date.hour,
                .minute = date.minute,
                .format = (locale_get_time_format() == LocaleTimeFormat12h) |
                          ((order <= LocaleDateFormatYMD ? order : 0) << 1),
            };
        }
    }
    bool changed;
    {
        FURI_CRITICAL_ENTER();
        changed = memcmp(&desktop->panel_model.snapshot, &snapshot, sizeof(snapshot)) != 0;
        desktop->panel_model.snapshot = snapshot;
        FURI_CRITICAL_EXIT();
    }
    if(changed) view_request_update(&desktop->panel_view);
}

static void desktop_panel_bind(Desktop* desktop, bool panel) {
    if(panel == desktop->panel_attached) return;
    View* wallpaper = animation_manager_get_animation_view(desktop->animation_manager);
    /* A shared view must finish binding to the currently visible stack. */
    ViewStack* stacks[] = {
        desktop->locked ? desktop->main_view_stack : desktop->locked_view_stack,
        desktop->locked ? desktop->locked_view_stack : desktop->main_view_stack,
    };
    for(size_t i = 0; i < COUNT_OF(stacks); ++i) {
        view_stack_remove_view(stacks[i], panel ? wallpaper : &desktop->panel_view);
        view_stack_add_view(stacks[i], panel ? &desktop->panel_view : wallpaper);
    }
    desktop->panel_attached = panel;
}

static void desktop_panel_stop_motion(Desktop* desktop) {
    if(desktop->panel_timer_armed) {
        furi_timer_stop(desktop->panel_motion_timer);
        furi_timer_flush();
        desktop->panel_timer_armed = false;
    }
}

static void desktop_panel_move_impl(Desktop* desktop, int8_t direction, bool automatic) {
    const uint32_t period =
        automatic ? furi_ms_to_ticks((uint32_t)desktop->panel_cycle_seconds * 1000U) : 0;
    bool moving;
    FURI_CRITICAL_ENTER();
    const uint32_t now = furi_get_tick();
    DesktopPanelModel* model = &desktop->panel_model;
    const bool allowed = model->active && !desktop->locked;
    if(automatic) {
        if(!desktop_panel_cycle_due(&desktop->panel_cycle, now, period, allowed)) {
            FURI_CRITICAL_EXIT();
            return;
        }
    } else {
        desktop_panel_cycle_touch(&desktop->panel_cycle, now);
        if(!allowed) {
            FURI_CRITICAL_EXIT();
            return;
        }
    }
    if(model->page >= model->layout.count)
        model->page = desktop_panel_layout_position(&model->layout, model->layout.start);
    if(direction > 0)
        model->page = (model->page + 1) % model->layout.count;
    else if(direction < 0)
        model->page = (model->page + model->layout.count - 1) % model->layout.count;
    model->began = now;
    model->direction = model->motion ? direction : 0;
    model->offset = desktop_panel_offset(now, now, model->direction, true);
    moving = model->offset != 0;
    FURI_CRITICAL_EXIT();
    if(moving) {
        desktop->panel_timer_armed = true;
        furi_timer_start(desktop->panel_motion_timer, furi_ms_to_ticks(40));
    } else {
        desktop_panel_stop_motion(desktop);
    }
    view_request_update(&desktop->panel_view);
}

static void desktop_panel_cycle_tick(Desktop* desktop) {
    desktop_panel_move_impl(desktop, 1, true);
}

void desktop_panel_pause(Desktop* desktop) {
    FURI_CRITICAL_ENTER();
    desktop->panel_model.active = false;
    desktop->panel_model.offset = 0;
    desktop->panel_model.direction = 0;
    desktop->panel_cycle.armed = false;
    FURI_CRITICAL_EXIT();
    desktop_panel_stop_motion(desktop);
}

void desktop_panel_sync(Desktop* desktop) {
    if(desktop->app_running || !desktop->panel_ready) {
        desktop_panel_pause(desktop);
        return;
    }
    if(desktop->panel_settings.mode != DesktopModeDashboard || desktop->panel_safe_boot) {
        desktop_panel_pause(desktop);
        desktop_panel_bind(desktop, false);
        if(desktop->panel_stalled) {
            animation_manager_load_and_continue_animation(desktop->animation_manager);
            desktop->panel_stalled = false;
        }
        return;
    }
    if(!desktop_panel_wanted(desktop)) {
        desktop_panel_pause(desktop);
        return;
    }
    if(!desktop->panel_stalled) {
        animation_manager_unload_and_stall_animation(desktop->animation_manager);
        desktop->panel_stalled = true;
    }
    desktop_panel_refresh(desktop);
    bool active_changed;
    bool moving;
    {
        FURI_CRITICAL_ENTER();
        active_changed = desktop->panel_model.active != !desktop->locked;
        desktop->panel_model.active = !desktop->locked;
        desktop->panel_model.motion = desktop->panel_settings.motion;
        moving = desktop->panel_model.offset != 0;
        FURI_CRITICAL_EXIT();
    }
    desktop_panel_bind(desktop, true);
    if(!moving) desktop_panel_stop_motion(desktop);
    if(active_changed) view_request_update(&desktop->panel_view);
    desktop_panel_cycle_tick(desktop);
}

void desktop_panel_prepare_lock(Desktop* desktop) {
    desktop_panel_pause(desktop);
}

void desktop_panel_after_app(Desktop* desktop) {
    /* The ordinary BeforeApp path or Panel already stalled the wallpaper. */
    desktop->panel_stalled = true;
    desktop->app_running = false;
    desktop_panel_sync(desktop);
}

FavoriteApp* desktop_panel_favorite(Desktop* desktop, FavoriteAppShortcut shortcut) {
    if((unsigned)shortcut >= FavoriteAppNumber) return NULL;
    FavoriteApp* panel =
        desktop->panel_attached ? desktop_panel_held(&desktop->panel_settings, shortcut) : NULL;
    return panel ? panel : &desktop->settings.favorite_apps[shortcut];
}

static void desktop_panel_motion_tick(void* context) {
    Desktop* desktop = context;
    bool changed = false;
    FURI_CRITICAL_ENTER();
    DesktopPanelModel* model = &desktop->panel_model;
    if(model->active && model->direction) {
        const int16_t offset =
            desktop_panel_offset(model->began, furi_get_tick(), model->direction, true);
        changed = offset != model->offset;
        model->offset = offset;
        if(!offset) model->direction = 0;
    }
    FURI_CRITICAL_EXIT();
    /* No allocation, I/O, timer commands or blocking event-queue writes here. */
    if(changed) view_request_update(&desktop->panel_view);
}

void desktop_panel_move(Desktop* desktop, int8_t direction) {
    desktop_panel_move_impl(desktop, direction, false);
}

static bool desktop_panel_input(InputEvent* event, void* context) {
    Desktop* desktop = context;
    if(event->type != InputTypeShort ||
       (event->key != InputKeyLeft && event->key != InputKeyRight))
        return false;
    FURI_CRITICAL_ENTER();
    const bool unlocked = !desktop->locked;
    FURI_CRITICAL_EXIT();
    if(!unlocked) return false;
    view_dispatcher_send_custom_event(
        desktop->view_dispatcher,
        event->key == InputKeyLeft ? DesktopPanelEventPrevious : DesktopPanelEventNext);
    return true;
}

void desktop_panel_reload(Desktop* desktop) {
    desktop_panel_defaults(&desktop->panel_settings, &desktop->settings);
    desktop_panel_load(&desktop->panel_settings);
    desktop->panel_cycle_seconds = desktop_panel_cycle_load();
    desktop->panel_cycle.armed = false;
    DesktopPanelLayoutRecord record = {.layout = desktop_panel_layout_default()};
    desktop_panel_layout_load(&record);
    FURI_CRITICAL_ENTER();
    const uint8_t previous =
        desktop_panel_layout_page(&desktop->panel_model.layout, desktop->panel_model.page);
    desktop->panel_model.layout = record.layout;
    uint8_t position =
        desktop->panel_ready ? desktop_panel_layout_position(&record.layout, previous) : UINT8_MAX;
    if(position == UINT8_MAX)
        position = desktop_panel_layout_position(&record.layout, record.layout.start);
    desktop->panel_model.page = position;
    FURI_CRITICAL_EXIT();
}

void desktop_panel_init(Desktop* desktop) {
    memset(&desktop->panel_model, 0, sizeof(desktop->panel_model));
    desktop->panel_model.layout = desktop_panel_layout_default();
    memset(&desktop->panel_settings, 0, sizeof(desktop->panel_settings));
    desktop->panel_settings.motion = 1;
    desktop->panel_attached = desktop->panel_stalled = desktop->panel_timer_armed = false;
    desktop->panel_ready = false;
    desktop->panel_sd_state = 0;
    desktop->panel_power = NULL;
    desktop->panel_space_at = 0;
    desktop->panel_space_queried = false;
    desktop->panel_cycle = (DesktopPanelCycle){0};
    desktop->panel_cycle_seconds = 0;
    desktop->panel_safe_boot = !furi_hal_gpio_read(&gpio_button_back);
    view_init(&desktop->panel_view);
    desktop->panel_view.model_type = ViewModelTypeLockFree;
    desktop->panel_view.model = &desktop->panel_model;
    view_set_context(&desktop->panel_view, desktop);
    view_set_draw_callback(&desktop->panel_view, desktop_panel_draw);
    view_set_input_callback(&desktop->panel_view, desktop_panel_input);
    desktop->panel_motion_timer =
        furi_timer_alloc(desktop_panel_motion_tick, FuriTimerTypePeriodic, desktop);
    static const uint32_t capability = DESKTOP_PANEL_LAYOUT_CAPABILITY;
    furi_record_create(RECORD_DESKTOP_PANEL, (void*)&capability);
    static const uint32_t cycle_capability = 1;
    furi_record_create(RECORD_DESKTOP_PANEL_CYCLE, (void*)&cycle_capability);
}
