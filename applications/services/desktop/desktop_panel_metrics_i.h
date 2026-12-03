#pragma once
#include "desktop_panel_i.h"
#include <power/power_service/power.h>

static inline int16_t desktop_panel_current_ma(float amps) {
    float ma = amps * 1000.0f;
    ma += ma < 0 ? -0.5f : 0.5f;
    /* These comparisons reject NaN and infinities before an integer conversion. */
    return ma > INT16_MIN && ma < 32768.0f ? (int16_t)ma : INT16_MIN;
}

static inline DesktopPanelEnergy desktop_panel_energy(const PowerInfo* info) {
    DesktopPanelEnergy energy = {
        .current_ma = INT16_MIN,
        .charge = UINT8_MAX,
        .health = UINT8_MAX,
    };
    if(info) {
        energy.sampled = true;
        energy.charging = info->is_charging;
        if(info->gauge_is_ok) {
            if(info->charge <= 100) energy.charge = info->charge;
            if(info->health <= 100) energy.health = info->health;
            energy.current_ma = desktop_panel_current_ma(info->current_gauge);
        }
    }
    return energy;
}
