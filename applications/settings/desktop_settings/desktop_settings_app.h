#pragma once

#include <gui/gui.h>
#include <gui/modules/popup.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/text_input.h>
#include <gui/modules/dialog_ex.h>
#include <dialogs/dialogs.h>
#include <assets_icons.h>
#include <bt/bt_service/bt.h>

#include <desktop/desktop_settings.h>
#include "../../services/desktop/desktop_panel_i.h"
#include <desktop/views/desktop_view_pin_input.h>
#include "views/desktop_settings_view_pin_setup_howto.h"
#include "views/desktop_settings_view_pin_setup_howto2.h"

#include <furi_hal_version.h>

typedef enum {
    DesktopSettingsAppViewMenu,
    DesktopSettingsAppViewVarItemList,
    DesktopSettingsAppViewIdPopup,
    DesktopSettingsAppViewIdPinInput,
    DesktopSettingsAppViewIdPinSetupHowto,
    DesktopSettingsAppViewIdPinSetupHowto2,
    DesktopSettingsAppViewTextInput,
    DesktopSettingsAppViewDialogEx,
} DesktopSettingsAppView;

typedef struct {
    DesktopSettings settings;
    DesktopPanelSettings panel;
    DesktopMode shortcut_profile;
    bool panel_dirty;
    bool supports_panel;
    bool supports_cycle;
    bool cycle_dirty;
    uint8_t cycle_seconds;
    DesktopPanelLayoutRecord layout;
    bool supports_layout;
    bool layout_dirty;
    bool remote_mode;
    bool remote_applied;
    uint32_t remote_session;
    Bt* panel_bt;
    FuriPubSubSubscription* panel_subscription;
    BtAppBridgeEvent panel_request;
    bool panel_request_pending;

    Gui* gui;
    DialogsApp* dialogs;
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    VariableItemList* variable_item_list;
    Submenu* submenu;
    TextInput* text_input;
    Popup* popup;
    DesktopViewPinInput* pin_input_view;
    DesktopSettingsViewPinSetupHowto* pin_setup_howto_view;
    DesktopSettingsViewPinSetupHowto2* pin_setup_howto2_view;
    DialogEx* dialog_ex;

    DesktopPinCode pincode_buffer;
    bool pincode_buffer_filled;

    bool save_name;
    char device_name[FURI_HAL_VERSION_ARRAY_NAME_LENGTH];

    uint8_t menu_idx;
    uint32_t pin_menu_idx;
} DesktopSettingsApp;

#define DESKTOP_PANEL_REFRESH      1000
#define DESKTOP_PANEL_KEEP_ONE     1001
#define DESKTOP_PANEL_BRIDGE_EVENT 1010
FavoriteApp* desktop_settings_favorite(DesktopSettingsApp* app, FavoriteAppShortcut shortcut);
bool desktop_settings_store_panel(DesktopSettingsApp* app);
uint32_t desktop_settings_entry_for_index(DesktopSettingsApp* app, uint32_t index);
bool desktop_settings_panel_bridge_start(DesktopSettingsApp* app);
void desktop_settings_panel_bridge_handle(DesktopSettingsApp* app);
void desktop_settings_panel_bridge_stop(DesktopSettingsApp* app);
