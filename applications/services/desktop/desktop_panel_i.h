#pragma once

/* Private extension: the public DesktopSettings v21 ABI is deliberately unchanged. */
#include "desktop_settings.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "../storage/storage_panel_i.h"
#include "desktop_panel_cycle_i.h"
#include "desktop_panel_layout_i.h"
#include "desktop_panel_clock_i.h"

/* Presence denotes the feature, not a specific firmware tag or SDK minor. */
#define RECORD_DESKTOP_PANEL "tumoflip_desktop_panel_v2"

typedef enum {
    DesktopModeWallpaper,
    DesktopModeDashboard
} DesktopMode;

typedef struct {
    int16_t current_ma;
    uint8_t charge;
    uint8_t health;
    bool charging;
    bool sampled;
} DesktopPanelEnergy;

typedef struct {
    uint32_t generation;
    uint8_t mode;
    uint8_t motion;
    uint8_t reserved[2];
    FavoriteApp held[3];
} DesktopPanelSettings;

typedef struct {
    uint16_t heap_kb;
    uint8_t sd_state; /* 0 unknown/error, 1 unmounted, 2 ready. */
    bool bt_on;
    StoragePanelSpace space;
    DesktopPanelEnergy energy;
    DesktopPanelClock clock;
    uint8_t reserved[2]; /* No implicit bytes in snapshot comparisons. */
} DesktopPanelSnapshot;

typedef struct {
    DesktopPanelSnapshot snapshot;
    DesktopPanelLayout layout;
    uint32_t began;
    int16_t offset;
    int8_t direction;
    uint8_t page; /* Visible position, not the persisted page ID. */
    bool active;
    bool motion;
} DesktopPanelModel;

static inline FavoriteApp*
    desktop_panel_held(DesktopPanelSettings* panel, FavoriteAppShortcut shortcut) {
    if(!panel) return NULL;
    switch(shortcut) {
    case FavoriteAppLeftLong:
        return &panel->held[0];
    case FavoriteAppRightLong:
        return &panel->held[1];
    case FavoriteAppOkLong:
        return &panel->held[2];
    default:
        return NULL;
    }
}

static inline void
    desktop_panel_defaults(DesktopPanelSettings* panel, const DesktopSettings* wallpaper) {
    memset(panel, 0, sizeof(*panel));
    panel->motion = 1;
    static const FavoriteAppShortcut held[] = {
        FavoriteAppLeftLong, FavoriteAppRightLong, FavoriteAppOkLong};
    for(size_t i = 0; i < 3; ++i) {
        panel->held[i] = wallpaper->favorite_apps[held[i]];
        panel->held[i].name_or_path[127] = '\0';
    }
}

static inline bool desktop_panel_valid(const DesktopPanelSettings* panel) {
    if(!panel || panel->mode > DesktopModeDashboard || panel->motion > 1 || panel->reserved[0] ||
       panel->reserved[1])
        return false;
    for(size_t i = 0; i < 3; ++i)
        if(!memchr(panel->held[i].name_or_path, '\0', sizeof(panel->held[i].name_or_path)))
            return false;
    return true;
}

static inline uint8_t desktop_panel_page(uint8_t page, int8_t direction) {
    /* Default carousel retained for older private callers. */
    const DesktopPanelLayout layout = desktop_panel_layout_default();
    return desktop_panel_layout_move(&layout, page, direction);
}

/* One clipped incoming page; no screen-sized framebuffer allocation. */
static inline int16_t
    desktop_panel_offset(uint32_t began, uint32_t now, int8_t direction, bool awake) {
    uint32_t elapsed = now - began;
    if(!awake || !direction || elapsed >= 160) return 0;
    return (direction < 0 ? -1 : 1) * (int16_t)((160 - elapsed) * 112 / 160);
}

static inline uint32_t desktop_panel_period(bool awake, bool moving) {
    return awake && moving ? 40 : 0;
}

static inline uint8_t desktop_panel_icon_frame(uint32_t now, uint8_t count) {
    return count ? (now / 250) % count : 0;
}
