#include <furi.h>
#include <gui/scene_manager.h>
#include <assets_icons.h>
#include <stdio.h>

#include "../desktop_i.h"
#include "../views/desktop_view_quick_settings.h"
#include "desktop_scene.h"
#include <tumoflip_crash_journal/crash_journal.h>

// The same short beep LCD & Notifications plays, so the new volume can be judged by ear.
static const NotificationSequence sequence_volume_probe = {
    &message_note_c5,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

// Scene state holds whether a value was touched but not written to storage yet.
#define DESKTOP_QUICK_SETTINGS_CLEAN 0
#define DESKTOP_QUICK_SETTINGS_DIRTY 1
#define DESKTOP_QUICK_SETTINGS_INFO  2

static void desktop_scene_quick_settings_callback(DesktopEvent event, void* context) {
    Desktop* desktop = (Desktop*)context;
    view_dispatcher_send_custom_event(desktop->view_dispatcher, event);
}

static void desktop_scene_quick_settings_save(Desktop* desktop) {
    const uint32_t state =
        scene_manager_get_scene_state(desktop->scene_manager, DesktopSceneQuickSettings);
    if(!(state & DESKTOP_QUICK_SETTINGS_DIRTY)) {
        return;
    }
    scene_manager_set_scene_state(
        desktop->scene_manager, DesktopSceneQuickSettings, state & ~DESKTOP_QUICK_SETTINGS_DIRTY);
    notification_message_save_settings(desktop->notification);
}

static void desktop_scene_quick_settings_info(Desktop* desktop, bool fault) {
    desktop_scene_quick_settings_save(desktop);
    Popup* popup = desktop->popup;
    popup_reset(popup);
    popup_disable_timeout(popup);
    const Icon* icon;
    uint8_t icon_x, icon_y;
    if(fault) {
        TumoflipCrashReport report;
        const bool valid = tumoflip_crash_journal_read(&report);
        icon = valid ? &I_Warning_30x23 : &I_FaceNormal_29x14;
        icon_x = 3;
        icon_y = 31;
        if(valid) {
            snprintf(
                desktop->panel_info_text,
                sizeof(desktop->panel_info_text),
                "%s\nCommit: %08lX",
                tumoflip_crash_journal_kind_name(report.kind),
                (unsigned long)report.commit);
        } else {
            strlcpy(
                desktop->panel_info_text,
                "No saved record\nRead-only status",
                sizeof(desktop->panel_info_text));
        }
    } else {
        const uint32_t seconds = desktop->settings.auto_lock_delay_ms / 1000U;
        char lock[24];
        if(seconds)
            snprintf(lock, sizeof(lock), "%lus", (unsigned long)seconds);
        else
            strlcpy(lock, "Off", sizeof(lock));
        snprintf(
            desktop->panel_info_text,
            sizeof(desktop->panel_info_text),
            "Auto-lock: %s\nSleep holds: %u",
            lock,
            furi_hal_power_insomnia_level());
        icon = &A_Clock_14;
        icon_x = 5;
        icon_y = 14;
    }
    popup_set_header(
        popup, fault ? "Last fault" : "Sleep & lock", 64, 24, AlignCenter, AlignBottom);
    popup_set_icon(popup, icon_x, icon_y, icon);
    popup_set_text(popup, desktop->panel_info_text, fault ? 40 : 5, 35, AlignLeft, AlignTop);
    scene_manager_set_scene_state(
        desktop->scene_manager, DesktopSceneQuickSettings, DESKTOP_QUICK_SETTINGS_INFO);
    view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdPopup);
}

void desktop_scene_quick_settings_on_enter(void* context) {
    Desktop* desktop = (Desktop*)context;

    scene_manager_set_scene_state(
        desktop->scene_manager, DesktopSceneQuickSettings, DESKTOP_QUICK_SETTINGS_CLEAN);
    desktop_quick_settings_set_callback(
        desktop->quick_settings, desktop_scene_quick_settings_callback, desktop);
    desktop_quick_settings_reset(
        desktop->quick_settings,
        desktop->notification->settings.display_brightness,
        desktop->notification->settings.speaker_volume,
        desktop->notification->settings.vibro_on);

    view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdQuickSettings);
}

bool desktop_scene_quick_settings_on_event(void* context, SceneManagerEvent event) {
    Desktop* desktop = (Desktop*)context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case DesktopQuickSettingsEventSleepInfo:
        case DesktopQuickSettingsEventFaultInfo:
            desktop_scene_quick_settings_info(
                desktop, event.event == DesktopQuickSettingsEventFaultInfo);
            consumed = true;
            break;
        // Every change goes into the live notification settings and is played back at once,
        // exactly like the matching item in LCD & Notifications does. The two bars only write
        // to storage once the item is left, so holding a direction does not hammer the flash;
        // the checkbox is a single press, so it writes straight away.
        case DesktopQuickSettingsEventBrightnessChanged:
            desktop->notification->settings.display_brightness =
                desktop_quick_settings_get_brightness(desktop->quick_settings);
            notification_message(desktop->notification, &sequence_display_backlight_force_on);
            scene_manager_set_scene_state(
                desktop->scene_manager, DesktopSceneQuickSettings, DESKTOP_QUICK_SETTINGS_DIRTY);
            consumed = true;
            break;
        case DesktopQuickSettingsEventVolumeChanged:
            desktop->notification->settings.speaker_volume =
                desktop_quick_settings_get_volume(desktop->quick_settings);
            notification_message(desktop->notification, &sequence_volume_probe);
            scene_manager_set_scene_state(
                desktop->scene_manager, DesktopSceneQuickSettings, DESKTOP_QUICK_SETTINGS_DIRTY);
            consumed = true;
            break;
        case DesktopQuickSettingsEventVibroChanged:
            desktop->notification->settings.vibro_on =
                desktop_quick_settings_get_vibro(desktop->quick_settings);
            notification_message(desktop->notification, &sequence_single_vibro);
            scene_manager_set_scene_state(
                desktop->scene_manager, DesktopSceneQuickSettings, DESKTOP_QUICK_SETTINGS_DIRTY);
            desktop_scene_quick_settings_save(desktop);
            consumed = true;
            break;
        case DesktopQuickSettingsEventSave:
            desktop_scene_quick_settings_save(desktop);
            consumed = true;
            break;
        case DesktopQuickSettingsEventClose:
            scene_manager_previous_scene(desktop->scene_manager);
            consumed = true;
            break;
        default:
            break;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        if(scene_manager_get_scene_state(desktop->scene_manager, DesktopSceneQuickSettings) &
           DESKTOP_QUICK_SETTINGS_INFO) {
            scene_manager_set_scene_state(
                desktop->scene_manager, DesktopSceneQuickSettings, DESKTOP_QUICK_SETTINGS_CLEAN);
            view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdQuickSettings);
            popup_reset(desktop->popup);
            return true;
        }
        // Back is only unconsumed by the view when no item is being edited, and then it
        // means "done with the menu", not "one page left" - sideways does that.
        scene_manager_search_and_switch_to_previous_scene(
            desktop->scene_manager, DesktopSceneMain);
        consumed = true;
    }

    return consumed;
}

void desktop_scene_quick_settings_on_exit(void* context) {
    Desktop* desktop = (Desktop*)context;
    desktop_scene_quick_settings_save(desktop);
    if(scene_manager_get_scene_state(desktop->scene_manager, DesktopSceneQuickSettings) &
       DESKTOP_QUICK_SETTINGS_INFO)
        popup_reset(desktop->popup);
}
