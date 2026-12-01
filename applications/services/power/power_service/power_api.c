#include "power_i.h"
#include "power_snapshot_i.h"

void power_api_request(Power* power, PowerMessage* message, bool wait) {
    message->lock = wait ? api_lock_alloc_locked() : NULL;
    furi_check(
        furi_message_queue_put(power->message_queue, message, FuriWaitForever) == FuriStatusOk);
    if(wait) {
        api_lock_wait_unlock_and_free(message->lock);
    }
}

void power_get_info_cached(Power* power, PowerInfo* info) {
    FURI_CRITICAL_ENTER();
    *info = power->info;
    FURI_CRITICAL_EXIT();
}

void power_off(Power* power) {
    furi_check(power);

    PowerMessage msg = {
        .type = PowerMessageTypeShutdown,
    };

    power_api_request(power, &msg, false);
}

void power_reboot(Power* power, PowerBootMode mode) {
    PowerMessage msg = {
        .type = PowerMessageTypeReboot,
        .boot_mode = mode,
    };

    power_api_request(power, &msg, false);
}

void power_get_info(Power* power, PowerInfo* info) {
    furi_check(power);
    furi_check(info);

    PowerMessage msg = {
        .type = PowerMessageTypeGetInfo,
        .power_info = info,
    };

    power_api_request(power, &msg, true);
}

FuriPubSub* power_get_pubsub(Power* power) {
    furi_check(power);
    return power->event_pubsub;
}

bool power_is_battery_healthy(Power* power) {
    furi_check(power);

    bool ret = false;

    PowerMessage msg = {
        .type = PowerMessageTypeIsBatteryHealthy,
        .bool_param = &ret,
    };

    power_api_request(power, &msg, true);

    return ret;
}

void power_enable_low_battery_level_notification(Power* power, bool enable) {
    furi_check(power);

    PowerMessage msg = {
        .type = PowerMessageTypeShowBatteryLowWarning,
        .bool_value = enable,
    };

    power_api_request(power, &msg, false);
}

void power_enable_otg(Power* power, bool enable) {
    furi_check(power);

    PowerMessage msg = {
        .type = PowerMessageTypeSwitchOTG,
        .bool_param = &enable,
    };

    power_api_request(power, &msg, true);
}

bool power_is_otg_enabled(Power* power) {
    furi_check(power);
    return power->is_otg_requested;
}
