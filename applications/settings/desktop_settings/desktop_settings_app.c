#include <furi.h>
#include <gui/modules/popup.h>
#include <gui/modules/dialog_ex.h>
#include <gui/scene_manager.h>
#include <namechanger/namechanger.h>
#include <flipper_format/flipper_format.h>
#include <power/power_service/power.h>

#include <desktop/desktop.h>
#include <desktop/views/desktop_view_pin_input.h>

#include <desktop/desktop.h>
#include <desktop/views/desktop_view_pin_input.h>

#include "desktop_settings_app.h"
#include "../../services/desktop/desktop_panel_io_i.h"
#include "../../services/desktop/desktop_panel_cycle_io_i.h"
#include "../../services/desktop/desktop_panel_layout_io_i.h"
#include "desktop_settings_panel_wire.h"
#include "scenes/desktop_settings_scene.h"

FavoriteApp* desktop_settings_favorite(DesktopSettingsApp* app, FavoriteAppShortcut shortcut) {
    if((unsigned)shortcut >= FavoriteAppNumber) return NULL;
    return app->supports_panel && app->shortcut_profile == DesktopModeDashboard ?
               desktop_panel_held(&app->panel, shortcut) :
               &app->settings.favorite_apps[shortcut];
}

bool desktop_settings_store_panel(DesktopSettingsApp* app) {
    if(app->panel_dirty) {
        if(!desktop_panel_store(&app->panel)) return false;
        app->panel_dirty = false;
    }
    if(app->cycle_dirty) {
        if(!desktop_panel_cycle_store(app->cycle_seconds)) return false;
        app->cycle_dirty = false;
    }
    if(app->layout_dirty) {
        if(!app->supports_layout || !desktop_panel_layout_store(&app->layout)) return false;
        app->layout_dirty = false;
    }
    return true;
}

static bool desktop_settings_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    DesktopSettingsApp* app = context;
    if(event == DESKTOP_PANEL_BRIDGE_EVENT) {
        desktop_settings_panel_bridge_handle(app);
        return true;
    }
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool desktop_settings_back_event_callback(void* context) {
    furi_assert(context);
    DesktopSettingsApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

DesktopSettingsApp* desktop_settings_app_alloc(void) {
    DesktopSettingsApp* app = malloc(sizeof(DesktopSettingsApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&desktop_settings_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);

    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, desktop_settings_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, desktop_settings_back_event_callback);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    // Claim the viewport before the first settings scene builds its list. This prevents the
    // settings menu that launched us from showing through the startup work.
    view_dispatcher_show_loading(app->view_dispatcher);

    app->popup = popup_alloc();
    app->submenu = submenu_alloc();
    app->variable_item_list = variable_item_list_alloc();
    app->pin_input_view = desktop_view_pin_input_alloc();
    app->pin_setup_howto_view = desktop_settings_view_pin_setup_howto_alloc();
    app->pin_setup_howto2_view = desktop_settings_view_pin_setup_howto2_alloc();
    app->dialog_ex = dialog_ex_alloc();

    view_dispatcher_add_view(
        app->view_dispatcher, DesktopSettingsAppViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(
        app->view_dispatcher,
        DesktopSettingsAppViewVarItemList,
        variable_item_list_get_view(app->variable_item_list));
    view_dispatcher_add_view(
        app->view_dispatcher, DesktopSettingsAppViewIdPopup, popup_get_view(app->popup));
    view_dispatcher_add_view(
        app->view_dispatcher,
        DesktopSettingsAppViewIdPinInput,
        desktop_view_pin_input_get_view(app->pin_input_view));
    view_dispatcher_add_view(
        app->view_dispatcher,
        DesktopSettingsAppViewIdPinSetupHowto,
        desktop_settings_view_pin_setup_howto_get_view(app->pin_setup_howto_view));
    view_dispatcher_add_view(
        app->view_dispatcher,
        DesktopSettingsAppViewIdPinSetupHowto2,
        desktop_settings_view_pin_setup_howto2_get_view(app->pin_setup_howto2_view));
    view_dispatcher_add_view(
        app->view_dispatcher, DesktopSettingsAppViewDialogEx, dialog_ex_get_view(app->dialog_ex));

    // Text Input
    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher,
        DesktopSettingsAppViewTextInput,
        text_input_get_view(app->text_input));

    return app;
}

void desktop_settings_app_free(DesktopSettingsApp* app) {
    furi_assert(app);

    bool temp_save_name = app->save_name;
    // Save name if set or remove file
    if(temp_save_name) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        if(strcmp(app->device_name, "") == 0) {
            storage_simply_remove(storage, NAMECHANGER_PATH);
        } else {
            FlipperFormat* file = flipper_format_file_alloc(storage);

            do {
                if(!flipper_format_file_open_always(file, NAMECHANGER_PATH)) break;
                if(!flipper_format_write_header_cstr(file, NAMECHANGER_HEADER, NAMECHANGER_VERSION))
                    break;
                if(!flipper_format_write_string_cstr(file, "Name", app->device_name)) break;
            } while(0);

            flipper_format_free(file);
        }
        furi_record_close(RECORD_STORAGE);
    }

    // Variable item list
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewVarItemList);
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewIdPopup);
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewIdPinInput);
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewIdPinSetupHowto);
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewIdPinSetupHowto2);
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewDialogEx);
    // TextInput
    view_dispatcher_remove_view(app->view_dispatcher, DesktopSettingsAppViewTextInput);
    text_input_free(app->text_input);

    variable_item_list_free(app->variable_item_list);
    submenu_free(app->submenu);
    popup_free(app->popup);
    desktop_view_pin_input_free(app->pin_input_view);
    desktop_settings_view_pin_setup_howto_free(app->pin_setup_howto_view);
    desktop_settings_view_pin_setup_howto2_free(app->pin_setup_howto2_view);
    dialog_ex_free(app->dialog_ex);
    // View dispatcher
    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);
    // Records
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_GUI);
    free(app);

    if(temp_save_name) {
        Power* power = furi_record_open(RECORD_POWER);
        power_reboot(power, PowerBootModeNormal);
    }
}

extern int32_t desktop_settings_app(void* p) {
    DesktopSettingsApp* app = desktop_settings_app_alloc();
    Desktop* desktop = furi_record_open(RECORD_DESKTOP);

    desktop_api_get_settings(desktop, &app->settings);
    desktop_panel_defaults(&app->panel, &app->settings);
    app->supports_panel = furi_record_exists(RECORD_DESKTOP_PANEL);
    app->supports_cycle = app->supports_panel && furi_record_exists(RECORD_DESKTOP_PANEL_CYCLE);
    app->supports_layout = false;
    if(app->supports_panel) {
        const uint32_t* capability = furi_record_open(RECORD_DESKTOP_PANEL);
        app->supports_layout = *capability >= DESKTOP_PANEL_LAYOUT_CAPABILITY;
        furi_record_close(RECORD_DESKTOP_PANEL);
    }
    app->layout = (DesktopPanelLayoutRecord){.layout = desktop_panel_layout_default()};
    if(app->supports_layout) desktop_panel_layout_load(&app->layout);
    app->layout_dirty = false;
    app->remote_session = 0;
    app->remote_mode = app->supports_layout &&
                       desktop_settings_panel_session(p, &app->remote_session);
    app->remote_applied = false;
    app->cycle_seconds = app->supports_cycle ? desktop_panel_cycle_load() : 0;
    app->cycle_dirty = false;
    if(app->supports_panel) desktop_panel_load(&app->panel);
    app->shortcut_profile = app->panel.mode;
    app->panel_dirty = false;
    app->menu_idx = 0;

    desktop_settings_panel_bridge_start(app);
    scene_manager_next_scene(
        app->scene_manager,
        app->remote_mode ? DesktopSettingsAppScenePages : DesktopSettingsAppSceneStart);

    view_dispatcher_run(app->view_dispatcher);
    desktop_settings_panel_bridge_stop(app);

    while(!desktop_settings_store_panel(app)) {
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_header(message, "Save not confirmed", 64, 3, AlignCenter, AlignTop);
        dialog_message_set_text(
            message,
            "Saved state is unknown.\nReopen Desktop to check.",
            64,
            25,
            AlignCenter,
            AlignTop);
        dialog_message_set_buttons(message, "Retry", NULL, "Close");
        DialogMessageButton result = dialog_message_show(app->dialogs, message);
        dialog_message_free(message);
        if(result != DialogMessageButtonLeft) break;
    }

    if(!app->remote_mode || app->remote_applied) desktop_api_set_settings(desktop, &app->settings);
    furi_record_close(RECORD_DESKTOP);

    desktop_settings_app_free(app);

    return 0;
}
