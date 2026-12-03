#include "desktop_settings_app.h"
#include "desktop_settings_panel_wire.h"
#include "../../services/desktop/desktop_panel_layout_io_i.h"
#include "../../services/desktop/desktop_panel_cycle_io_i.h"
#include <furi_hal_rtc.h>

static const char* desktop_settings_panel_process(
    DesktopSettingsApp* app,
    const char* command,
    const uint8_t* data,
    size_t size,
    bool* close) {
    *close = false;
    if(!app->supports_layout || !app->remote_mode ||
       !desktop_settings_panel_auth(data, size, app->remote_session))
        return "panel_session";
    if(!strcmp(command, "close")) {
        if(size != 8) return "payload";
        *close = true;
        return NULL;
    }
    if(!strcmp(command, "get")) {
        if(size != 8) return "payload";
        DesktopPanelLayoutRecord fresh = app->layout;
        if(desktop_panel_layout_load(&fresh)) {
            if(memcmp(&fresh, &app->layout, sizeof(fresh))) app->remote_applied = true;
            app->layout = fresh;
        } else if(app->layout.generation)
            return "panel_read";
        app->cycle_seconds = desktop_panel_cycle_load();
        return NULL;
    }
    if(app->layout_dirty || app->cycle_dirty) return "panel_busy";
    if(furi_hal_rtc_is_flag_set(FuriHalRtcFlagLock)) return "panel_locked";
    if(!strcmp(command, "layout")) {
        DesktopPanelLayoutRecord desired;
        if(!desktop_settings_panel_parse_layout(data, size, app->remote_session, &desired))
            return "payload";
        if(!desktop_panel_layout_store(&desired)) return "panel_save";
        app->layout = desired;
    } else if(!strcmp(command, "cycle")) {
        uint8_t expected, seconds;
        if(!desktop_settings_panel_parse_cycle(
               data, size, app->remote_session, &expected, &seconds))
            return "payload";
        if(desktop_panel_cycle_load() != expected) return "panel_conflict";
        if(!desktop_panel_cycle_store(seconds)) return "panel_save";
        app->cycle_seconds = seconds;
    } else
        return "badcmd";
    app->remote_applied = true;
    return NULL;
}

static void desktop_settings_panel_received(const void* message, void* context) {
    const BtAppBridgeEvent* event = message;
    DesktopSettingsApp* app = context;
    if(strcmp(event->app_id, DESKTOP_PANEL_REMOTE_APP) || event->protocol_version != 2 ||
       !event->request_id || (event->flags & (BtAppBridgeFlagResponse | BtAppBridgeFlagError)))
        return;
    FURI_CRITICAL_ENTER();
    if(app->panel_request_pending) {
        FURI_CRITICAL_EXIT();
        return;
    }
    app->panel_request_pending = true;
    app->panel_request = *event;
    FURI_CRITICAL_EXIT();
    /* Exactly one pending request; the remote screen produces no custom timer
     * events. Keep the slot busy until the reply is submitted, not just copied. */
    view_dispatcher_send_custom_event(app->view_dispatcher, DESKTOP_PANEL_BRIDGE_EVENT);
}

bool desktop_settings_panel_bridge_start(DesktopSettingsApp* app) {
    app->panel_bt = NULL;
    app->panel_subscription = NULL;
    app->panel_request_pending = false;
    if(!app->remote_mode) return true;
    if(!furi_record_exists(RECORD_BT)) return false;
    app->panel_bt = furi_record_open(RECORD_BT);
    app->panel_subscription = furi_pubsub_subscribe(
        bt_app_bridge_get_pubsub(app->panel_bt), desktop_settings_panel_received, app);
    return true;
}

void desktop_settings_panel_bridge_handle(DesktopSettingsApp* app) {
    bool pending;
    BtAppBridgeEvent request = {0};
    {
        FURI_CRITICAL_ENTER();
        pending = app->panel_request_pending;
        if(pending) request = app->panel_request;
        FURI_CRITICAL_EXIT();
    }
    if(!pending || !app->panel_bt) return;
    bool close = false;
    const char* error =
        request.chunk_index || request.chunk_count != 1 ?
            "chunk" :
            desktop_settings_panel_process(
                app, request.command, request.payload, request.payload_len, &close);
    char response[96];
    if(!error && !close &&
       !desktop_settings_panel_format(
           response,
           sizeof(response),
           &app->layout,
           app->cycle_seconds,
           app->panel.mode == DesktopModeDashboard,
           app->layout_dirty || app->cycle_dirty))
        error = "panel_read";
    bt_app_bridge_send_text_v2(
        app->panel_bt,
        DESKTOP_PANEL_REMOTE_APP,
        request.command,
        request.request_id,
        BtAppBridgeFlagResponse | (error ? BtAppBridgeFlagError : 0),
        error ? error :
        close ? "closed" :
                response);
    {
        FURI_CRITICAL_ENTER();
        app->panel_request_pending = false;
        FURI_CRITICAL_EXIT();
    }
    if(close && !error) view_dispatcher_stop(app->view_dispatcher);
}

void desktop_settings_panel_bridge_stop(DesktopSettingsApp* app) {
    if(app->panel_subscription) {
        furi_pubsub_unsubscribe(bt_app_bridge_get_pubsub(app->panel_bt), app->panel_subscription);
        app->panel_subscription = NULL;
    }
    if(app->panel_bt) {
        furi_record_close(RECORD_BT);
        app->panel_bt = NULL;
    }
}
