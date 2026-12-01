#pragma once
#include "desktop_panel_layout_i.h"
#include <stddef.h>
#include <saved_struct.h>
#include <crc32_calc.h>
#include "desktop_panel_saved_i.h"

#define DESKTOP_PANEL_LAYOUT_MAGIC   0xDB
#define DESKTOP_PANEL_LAYOUT_VERSION 1

_Static_assert(sizeof(DesktopPanelLayoutRecord) == 16, "Phone layout wire contract");

static inline const char* desktop_panel_layout_path(uint8_t bank) {
    return bank ? "/int/.desktop_pages.1" : "/int/.desktop_pages.0";
}

static inline bool desktop_panel_layout_read_bank(uint8_t bank, DesktopPanelLayoutRecord* record) {
    const char* path = desktop_panel_layout_path(bank);
    return desktop_panel_read_saved(
               path,
               record,
               sizeof(*record),
               DESKTOP_PANEL_LAYOUT_MAGIC,
               DESKTOP_PANEL_LAYOUT_VERSION) &&
           record->generation && desktop_panel_layout_valid(&record->layout) &&
           record->crc == crc32_calc_buffer(0, record, offsetof(DesktopPanelLayoutRecord, crc));
}

static inline bool desktop_panel_layout_latest(DesktopPanelLayoutRecord* record, uint8_t* bank) {
    bool found = false;
    DesktopPanelLayoutRecord candidate;
    for(uint8_t i = 0; i < 2; ++i) {
        if(desktop_panel_layout_read_bank(i, &candidate) &&
           (!found || (int32_t)(candidate.generation - record->generation) > 0)) {
            *record = candidate;
            if(bank) *bank = i;
            found = true;
        }
    }
    return found;
}

static inline bool desktop_panel_layout_load(DesktopPanelLayoutRecord* record) {
    return desktop_panel_layout_latest(record, NULL);
}

/* Compare the observed generation before replacing only the inactive bank.
 * A read-back retry adopts an identical complete record without another write. */
static inline bool desktop_panel_layout_store(DesktopPanelLayoutRecord* desired) {
    if(!desktop_panel_layout_valid(&desired->layout)) return false;
    DesktopPanelLayoutRecord current;
    uint8_t bank = 1;
    if(desktop_panel_layout_latest(&current, &bank)) {
        if(!memcmp(&current.layout, &desired->layout, sizeof(current.layout))) {
            *desired = current;
            return true;
        }
        if(current.generation != desired->generation) return false;
    } else if(desired->generation) {
        return false;
    }
    DesktopPanelLayoutRecord next = *desired, verified;
    next.generation = desired->generation + 1;
    if(!next.generation) next.generation = 1;
    next.crc = crc32_calc_buffer(0, &next, offsetof(DesktopPanelLayoutRecord, crc));
    const uint8_t target = bank ^ 1U;
    if(!saved_struct_save(
           desktop_panel_layout_path(target),
           &next,
           sizeof(next),
           DESKTOP_PANEL_LAYOUT_MAGIC,
           DESKTOP_PANEL_LAYOUT_VERSION) ||
       !desktop_panel_layout_read_bank(target, &verified) ||
       memcmp(&next, &verified, sizeof(next)))
        return false;
    *desired = next;
    return true;
}
