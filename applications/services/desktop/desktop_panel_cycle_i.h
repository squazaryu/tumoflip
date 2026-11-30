#pragma once
#include <stdbool.h>
#include <stdint.h>

#define RECORD_DESKTOP_PANEL_CYCLE "tumoflip_desktop_cycle_v1"
#define DESKTOP_PANEL_CYCLE_COUNT 6

static const uint8_t desktop_panel_cycle_seconds[DESKTOP_PANEL_CYCLE_COUNT] = {0, 5, 10, 15, 30, 60};

typedef struct {
    uint32_t last;
    bool armed;
} DesktopPanelCycle;

static inline uint8_t desktop_panel_cycle_index(uint8_t seconds) {
    for(uint8_t i = 0; i < DESKTOP_PANEL_CYCLE_COUNT; ++i)
        if(desktop_panel_cycle_seconds[i] == seconds) return i;
    return 0;
}

static inline bool desktop_panel_cycle_valid(uint8_t seconds) {
    return desktop_panel_cycle_seconds[desktop_panel_cycle_index(seconds)] == seconds;
}

static inline void desktop_panel_cycle_touch(DesktopPanelCycle* cycle, uint32_t now) {
    cycle->last = now;
}

static inline bool desktop_panel_cycle_due(
    DesktopPanelCycle* cycle,
    uint32_t now,
    uint32_t period,
    bool allowed) {
    if(!allowed || !period) {
        cycle->armed = false;
        return false;
    }
    if(!cycle->armed) {
        cycle->last = now;
        cycle->armed = true;
        return false;
    }
    if((uint32_t)(now - cycle->last) < period) return false;
    cycle->last = now;
    return true;
}
