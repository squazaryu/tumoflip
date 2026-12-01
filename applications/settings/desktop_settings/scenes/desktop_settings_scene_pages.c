#include "../desktop_settings_app.h"
#include "desktop_settings_scene.h"

static const char* const desktop_pages_names[] = {"Status", "Energy", "SD card", "Time"};
static const char* const desktop_pages_order[] = {"Off", "1", "2", "3", "4"};

static void desktop_settings_pages_refresh(DesktopSettingsApp* app) {
    const DesktopPanelLayout* layout = &app->layout.layout;
    for(uint8_t page = 0; page < DesktopPanelPageCount; ++page) {
        VariableItem* item = variable_item_list_get(app->variable_item_list, page);
        const uint8_t position = desktop_panel_layout_position(layout, page);
        const uint8_t index = position == UINT8_MAX ? 0 : position + 1;
        variable_item_set_current_value_index(item, index);
        variable_item_set_current_value_text(item, desktop_pages_order[index]);
    }
    VariableItem* start = variable_item_list_get(app->variable_item_list, DesktopPanelPageCount);
    variable_item_set_values_count(start, layout->count);
    variable_item_set_current_value_index(
        start, desktop_panel_layout_position(layout, layout->start));
    variable_item_set_current_value_text(start, desktop_pages_names[layout->start]);
}

static void desktop_settings_pages_changed(VariableItem* item) {
    DesktopSettingsApp* app = variable_item_get_context(item);
    if(!app->supports_layout) return;
    DesktopPanelLayout* layout = &app->layout.layout;
    const DesktopPanelLayout before = *layout;
    const uint8_t row = variable_item_list_get_selected_item_index(app->variable_item_list);
    const uint8_t index = variable_item_get_current_value_index(item);
    if(row < DesktopPanelPageCount) {
        if(!desktop_panel_layout_set(layout, row, index))
            view_dispatcher_send_custom_event(app->view_dispatcher, DESKTOP_PANEL_KEEP_ONE);
    } else if(row == DesktopPanelPageCount && index < layout->count) {
        desktop_panel_layout_start(layout, layout->pages[index]);
    }
    if(memcmp(&before, layout, sizeof(before))) app->layout_dirty = true;
    desktop_settings_pages_refresh(app);
}

void desktop_settings_scene_pages_on_enter(void* context) {
    DesktopSettingsApp* app = context;
    if(!app->supports_layout) {
        scene_manager_previous_scene(app->scene_manager);
        return;
    }
    if(app->remote_mode) {
        popup_reset(app->popup);
        popup_disable_timeout(app->popup);
        popup_set_header(app->popup, "iPhone editor", 64, 12, AlignCenter, AlignTop);
        popup_set_text(
            app->popup, "Use phone to edit.\nBack to close.", 64, 34, AlignCenter, AlignTop);
        view_dispatcher_switch_to_view(app->view_dispatcher, DesktopSettingsAppViewIdPopup);
        return;
    }
    for(uint8_t page = 0; page < DesktopPanelPageCount; ++page)
        variable_item_list_add(
            app->variable_item_list,
            desktop_pages_names[page],
            5,
            desktop_settings_pages_changed,
            app);
    variable_item_list_add(
        app->variable_item_list,
        "Start page",
        app->layout.layout.count,
        desktop_settings_pages_changed,
        app);
    desktop_settings_pages_refresh(app);
    variable_item_list_set_selected_item(
        app->variable_item_list,
        scene_manager_get_scene_state(app->scene_manager, DesktopSettingsAppScenePages));
    view_dispatcher_switch_to_view(app->view_dispatcher, DesktopSettingsAppViewVarItemList);
}

bool desktop_settings_scene_pages_on_event(void* context, SceneManagerEvent event) {
    DesktopSettingsApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event != DESKTOP_PANEL_KEEP_ONE)
        return false;
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Keep one page", 64, 5, AlignCenter, AlignTop);
    dialog_message_set_text(
        message, "At least one page\nmust stay enabled.", 64, 27, AlignCenter, AlignTop);
    dialog_message_set_buttons(message, NULL, NULL, "OK");
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
    return true;
}

void desktop_settings_scene_pages_on_exit(void* context) {
    DesktopSettingsApp* app = context;
    if(app->remote_mode) {
        popup_reset(app->popup);
        return;
    }
    scene_manager_set_scene_state(
        app->scene_manager,
        DesktopSettingsAppScenePages,
        variable_item_list_get_selected_item_index(app->variable_item_list));
    variable_item_list_reset(app->variable_item_list);
}
