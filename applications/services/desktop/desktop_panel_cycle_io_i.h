#pragma once
#include "desktop_panel_cycle_i.h"
#include <saved_struct.h>

/* Separate cosmetic setting: do not repurpose the v2 profile's reserved bytes. */
#define DESKTOP_PANEL_CYCLE_PATH "/int/.desktop_cycle"

static inline bool desktop_panel_cycle_read(uint8_t* seconds) {
    uint8_t magic, version, value;
    size_t size;
    if(!saved_struct_get_metadata(DESKTOP_PANEL_CYCLE_PATH, &magic, &version, &size) ||
       magic != 0xDA || version != 1 || size != sizeof(value) ||
       !saved_struct_load(DESKTOP_PANEL_CYCLE_PATH, &value, sizeof(value), 0xDA, 1) ||
       !desktop_panel_cycle_valid(value))
        return false;
    *seconds = value;
    return true;
}

static inline uint8_t desktop_panel_cycle_load(void) {
    uint8_t seconds = 0;
    desktop_panel_cycle_read(&seconds);
    return seconds;
}

static inline bool desktop_panel_cycle_store(uint8_t seconds) {
    uint8_t confirmed;
    return desktop_panel_cycle_valid(seconds) &&
           saved_struct_save(DESKTOP_PANEL_CYCLE_PATH, &seconds, sizeof(seconds), 0xDA, 1) &&
           desktop_panel_cycle_read(&confirmed) && confirmed == seconds;
}
