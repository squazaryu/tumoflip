#include <gui/gui.h>
#include <gui/icon_i.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/menu.h>
#include <gui/modules/menu_style.h>
#include <gui/modules/submenu.h>
#include <assets_icons.h>
#include <applications.h>
#include <archive/helpers/archive_favorites.h>

#include "loader.h"
#include "loader_asset_pack.h"
#include "loader_menu_config.h"
#include "loader_menu.h"

#define TAG "LoaderMenu"
#define MODULE_ONE_MENU_NAME "8/1"
#define MODULE_ONE_APPS_PATH EXT_PATH("apps/Module One")
#define ARF_TOOLS_MENU_NAME "Cockpit"
#define JS_RUNNER_MENU_NAME "JS Runner"
#define ARF_SUBGHZ_FULL_APP_PATH EXT_PATH("apps/ARF Tools/arf_subghz_full.fap")
#define MODULE_ONE_COCKPIT_APP_PATH EXT_PATH("apps/Module One/Diagnostics/cockpit.fap")

struct LoaderMenu {
    FuriThread* thread;
    void (*closed_cb)(void*);
    void* context;
    bool start_in_settings;
};

typedef enum {
    LoaderMenuViewPrimary,
    LoaderMenuViewSettings,
} LoaderMenuView;

// A pinned .fap. Its menu item points at the icon and strings, so it never moves and is freed only
// after the menu has let go of it.
typedef struct LoaderMenuPinnedApp {
    struct LoaderMenuPinnedApp* next;
    Icon icon;
    const uint8_t* frame;
    uint8_t frame_data[1 + LOADER_MENU_CONFIG_ICON_BYTES]; // [0] = 0: an uncompressed frame
    char* name; // Points into strings, after the path
    char strings[]; // The path, then the name
} LoaderMenuPinnedApp;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Menu* primary_menu;
    Submenu* settings_menu;
    LoaderAssetPack* asset_pack;
    LoaderMenuPinnedApp* pinned_apps;
    bool start_in_settings;
    bool settings_app_started;
    uint32_t settings_index;
} LoaderMenuApp;

typedef struct {
    LoaderMenuApp* app;
    size_t count;
    const char* settings_name;
    bool module_one_added;
} LoaderMenuBuild;

static int32_t loader_menu_thread(void* p);

static LoaderMenu* loader_menu_alloc_internal(
    void (*closed_cb)(void*),
    void* context,
    bool start_in_settings) {
    LoaderMenu* loader_menu = malloc(sizeof(LoaderMenu));
    loader_menu->closed_cb = closed_cb;
    loader_menu->context = context;
    loader_menu->start_in_settings = start_in_settings;
    loader_menu->thread = furi_thread_alloc_ex(TAG, 1024, loader_menu_thread, loader_menu);
    furi_thread_start(loader_menu->thread);
    return loader_menu;
}

LoaderMenu* loader_menu_alloc(void (*closed_cb)(void*), void* context) {
    return loader_menu_alloc_internal(closed_cb, context, false);
}

LoaderMenu* loader_menu_alloc_settings(void (*closed_cb)(void*), void* context) {
    return loader_menu_alloc_internal(closed_cb, context, true);
}

void loader_menu_free(LoaderMenu* loader_menu) {
    furi_assert(loader_menu);
    furi_thread_join(loader_menu->thread);
    furi_thread_free(loader_menu->thread);
    free(loader_menu);
}

static LoaderStatus loader_menu_start_with_args_status(const char* name, const char* args) {
    Loader* loader = furi_record_open(RECORD_LOADER);
    LoaderStatus status = loader_start_with_gui_error(loader, name, args);
    furi_record_close(RECORD_LOADER);
    return status;
}

static void loader_menu_start_with_args(const char* name, const char* args) {
    loader_menu_start_with_args_status(name, args);
}

static void loader_menu_start(const char* name) {
    loader_menu_start_with_args(name, NULL);
}

static bool loader_menu_is_external_name(const char* name) {
    for(size_t i = 0; i < FLIPPER_EXTERNAL_APPS_COUNT; i++) {
        if(strcmp(FLIPPER_EXTERNAL_APPS[i].name, name) == 0) return true;
    }
    return false;
}

static void loader_menu_apps_callback(void* context, uint32_t index) {
    UNUSED(context);
    const char* name = (const char*)index;
    if(strcmp(name, "Sub-GHz") == 0) {
        name = ARF_SUBGHZ_FULL_APP_PATH;
    }
    loader_menu_start(name);
}

static void loader_menu_external_apps_callback(void* context, uint32_t index) {
    UNUSED(context);
    const char* path = (const char*)index;
    if(strcmp(path, "Sub-GHz Remote") == 0) {
        path = MODULE_ONE_COCKPIT_APP_PATH;
    }
    loader_menu_start(path);
}

static void loader_menu_module_one_callback(void* context, uint32_t index) {
    UNUSED(index);
    UNUSED(context);
    loader_menu_start_with_args(LOADER_APPLICATIONS_NAME, MODULE_ONE_APPS_PATH);
}

static void
    loader_menu_settings_menu_callback(void* context, InputType input_type, uint32_t index) {
    LoaderMenuApp* app = context;
    if(input_type == InputTypeShort) {
        if(loader_menu_start_with_args_status((const char*)index, NULL) == LoaderStatusOk) {
            app->settings_app_started = true;
        }
    } else if(input_type == InputTypeLong) {
        archive_favorites_handle_setting_pin_unpin((const char*)index, NULL);
    }
}

static void loader_menu_switch_to_settings(void* context, uint32_t index) {
    UNUSED(index);
    LoaderMenuApp* app = context;
    view_dispatcher_switch_to_view(app->view_dispatcher, LoaderMenuViewSettings);
}

static uint32_t loader_menu_exit(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static void loader_menu_free_pinned_apps(LoaderMenuApp* app) {
    LoaderMenuPinnedApp* pinned = app->pinned_apps;
    app->pinned_apps = NULL;
    while(pinned) {
        LoaderMenuPinnedApp* next = pinned->next;
        free(pinned);
        pinned = next;
    }
}

static void loader_menu_add_module_one(LoaderMenuBuild* build) {
    menu_add_item(
        build->app->primary_menu,
        MODULE_ONE_MENU_NAME,
        loader_asset_pack_get_icon(
            build->app->asset_pack, LoaderAssetPackIconModuleOne, &A_ModuleOne_14),
        0,
        loader_menu_module_one_callback,
        build->app);
    build->count++;
    build->module_one_added = true;
}

static void loader_menu_add_builtin(LoaderMenuBuild* build, const LoaderMenuConfigItem* item) {
    const Icon* icon = item->app_icon; // NULL: menu_add_item() gives Apps the default icon
    MenuItemCallback callback = loader_menu_is_external_name(item->name) ?
                                    loader_menu_external_apps_callback :
                                    loader_menu_apps_callback;
    const char* label = item->name;
    if(item->locked) {
        icon = &A_Settings_14;
        callback = loader_menu_switch_to_settings;
        build->settings_name = item->name;
        build->app->settings_index = (uint32_t)item->name;
    } else if(strcmp(item->name, "Sub-GHz Remote") == 0) {
        label = ARF_TOOLS_MENU_NAME;
        icon = loader_asset_pack_get_icon(
            build->app->asset_pack, LoaderAssetPackIconModuleOne, &A_ModuleOne_14);
    }
    menu_add_item(
        build->app->primary_menu,
        label,
        icon,
        (uint32_t)item->name,
        callback,
        build->app);
    build->count++;
    if(!item->locked && strcmp(item->name, LOADER_APPLICATIONS_NAME) == 0) {
        loader_menu_add_module_one(build);
    }
}

static void loader_menu_add_pinned(LoaderMenuBuild* build, const LoaderMenuConfigItem* item) {
    LoaderMenuApp* app = build->app;
    // The settings app always caches a name, so only a hand-edited file leaves it out
    const char* name = item->name[0] ? item->name : item->path;
    const size_t path_size = strlen(item->path) + 1;
    LoaderMenuPinnedApp* pinned =
        calloc(1, sizeof(LoaderMenuPinnedApp) + path_size + strlen(name) + 1);
    memcpy(pinned->strings, item->path, path_size);
    pinned->name = &pinned->strings[path_size];
    strcpy(pinned->name, name);

    const Icon* icon = &A_Plugins_14;
    if(item->icon) {
        memcpy(&pinned->frame_data[1], item->icon, LOADER_MENU_CONFIG_ICON_BYTES);
        pinned->frame = pinned->frame_data;
        // Icon's fields are const, so it is built whole and copied in
        const Icon pinned_icon = {
            .width = LOADER_MENU_CONFIG_ICON_SIZE,
            .height = LOADER_MENU_CONFIG_ICON_SIZE,
            .frame_count = 1,
            .frame_rate = 1,
            .frames = &pinned->frame,
        };
        memcpy(&pinned->icon, &pinned_icon, sizeof(Icon));
        icon = &pinned->icon;
    }

    pinned->next = app->pinned_apps;
    app->pinned_apps = pinned;
    menu_add_item(
        app->primary_menu,
        pinned->name,
        icon,
        (uint32_t)pinned->strings,
        loader_menu_external_apps_callback,
        app);
    build->count++;
}

static void loader_menu_add_config_item(const LoaderMenuConfigItem* item, void* context) {
    LoaderMenuBuild* build = context;
    if(item->hidden) return;
    if(!item->path &&
       (strcmp(item->name, "Clock") == 0 || strcmp(item->name, JS_RUNNER_MENU_NAME) == 0)) {
        return;
    }
    if(item->path) {
        loader_menu_add_pinned(build, item);
    } else {
        loader_menu_add_builtin(build, item);
    }
}

static void loader_menu_build_menu(LoaderMenuApp* app) {
    LoaderMenuBuild build = {.app = app};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    // Return ignored: Main Menu settings reports a damaged file when opened; until then whatever
    // was read shows
    loader_menu_config_load(storage, loader_menu_add_config_item, &build, NULL);
    furi_record_close(RECORD_STORAGE);
    if(!build.module_one_added) {
        loader_menu_add_module_one(&build);
    }
}

static void loader_menu_rebuild_menu(LoaderMenuApp* app) {
    menu_reset(app->primary_menu);
    loader_menu_free_pinned_apps(app);
    loader_menu_build_menu(app);
    menu_set_selected_item(app->primary_menu, app->settings_index);
}

static bool loader_menu_back_from_settings(void* context) {
    LoaderMenuApp* app = context;
    if(app->start_in_settings) return false;
    if(app->settings_app_started) {
        app->settings_app_started = false;
        loader_menu_rebuild_menu(app);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, LoaderMenuViewPrimary);
    return true;
}

static void loader_menu_build_submenu(LoaderMenuApp* app) {
    for(size_t i = 0; i < FLIPPER_EXTSETTINGS_APPS_COUNT; i++) {
        submenu_add_item_ex(
            app->settings_menu,
            FLIPPER_EXTSETTINGS_APPS[i].name,
            (uint32_t)FLIPPER_EXTSETTINGS_APPS[i].name,
            loader_menu_settings_menu_callback,
            app);
    }
    for(size_t i = 0; i < FLIPPER_SETTINGS_APPS_COUNT; i++) {
        submenu_add_item_ex(
            app->settings_menu,
            FLIPPER_SETTINGS_APPS[i].name,
            (uint32_t)FLIPPER_SETTINGS_APPS[i].name,
            loader_menu_settings_menu_callback,
            app);
    }
}

static LoaderMenuApp* loader_menu_app_alloc(LoaderMenu* loader_menu) {
    LoaderMenuApp* app = malloc(sizeof(LoaderMenuApp));
    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    app->primary_menu = menu_alloc();
    app->settings_menu = submenu_alloc();
    app->asset_pack = loader_asset_pack_alloc();
    app->pinned_apps = NULL;
    app->start_in_settings = loader_menu->start_in_settings;
    app->settings_app_started = false;
    app->settings_index = 0;

    loader_menu_build_menu(app);
    loader_menu_build_submenu(app);

    // Primary menu
    View* primary_view = menu_get_view(app->primary_menu);
    view_set_context(primary_view, app->primary_menu);
    view_set_previous_callback(primary_view, loader_menu_exit);
    view_dispatcher_add_view(app->view_dispatcher, LoaderMenuViewPrimary, primary_view);

    // Settings menu
    View* settings_view = submenu_get_view(app->settings_menu);
    if(menu_style_load() == MenuStyleVertical) {
        submenu_set_orientation(app->settings_menu, ViewOrientationVertical);
    }
    view_set_context(settings_view, app->settings_menu);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, loader_menu_back_from_settings);
    view_dispatcher_add_view(app->view_dispatcher, LoaderMenuViewSettings, settings_view);
    view_dispatcher_switch_to_view(
        app->view_dispatcher,
        loader_menu->start_in_settings ? LoaderMenuViewSettings : LoaderMenuViewPrimary);

    return app;
}

static void loader_menu_app_free(LoaderMenuApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, LoaderMenuViewPrimary);
    view_dispatcher_remove_view(app->view_dispatcher, LoaderMenuViewSettings);
    view_dispatcher_free(app->view_dispatcher);

    menu_free(app->primary_menu);
    loader_menu_free_pinned_apps(app);
    submenu_free(app->settings_menu);
    loader_asset_pack_free(app->asset_pack);
    furi_record_close(RECORD_GUI);
    free(app);
}

static int32_t loader_menu_thread(void* p) {
    LoaderMenu* loader_menu = p;
    furi_assert(loader_menu);

    LoaderMenuApp* app = loader_menu_app_alloc(loader_menu);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_run(app->view_dispatcher);

    if(loader_menu->closed_cb) {
        loader_menu->closed_cb(loader_menu->context);
    }

    loader_menu_app_free(app);

    return 0;
}
