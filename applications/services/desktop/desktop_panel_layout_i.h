#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define DESKTOP_PANEL_LAYOUT_CAPABILITY 3U

enum {
    DesktopPanelPageStatus,
    DesktopPanelPageEnergy,
    DesktopPanelPageStorage,
    DesktopPanelPageTime,
    DesktopPanelPageCount
};

/* Explicit byte contract shared with Desktop Settings and the phone editor. */
typedef struct {
    uint8_t pages[DesktopPanelPageCount];
    uint8_t count;
    uint8_t start;
    uint8_t reserved[2];
} DesktopPanelLayout;

typedef struct {
    uint32_t generation;
    DesktopPanelLayout layout;
    uint32_t crc;
} DesktopPanelLayoutRecord;

static inline DesktopPanelLayout desktop_panel_layout_default(void) {
    return (DesktopPanelLayout){
        .pages =
            {DesktopPanelPageStatus, DesktopPanelPageEnergy, DesktopPanelPageStorage, UINT8_MAX},
        .count = 3,
        .start = DesktopPanelPageStatus,
    };
}

static inline bool desktop_panel_layout_valid(const DesktopPanelLayout* layout) {
    if(!layout || !layout->count || layout->count > DesktopPanelPageCount ||
       layout->start >= DesktopPanelPageCount || layout->reserved[0] || layout->reserved[1])
        return false;
    uint8_t seen = 0;
    for(uint8_t i = 0; i < DesktopPanelPageCount; ++i) {
        const uint8_t page = layout->pages[i];
        if(i >= layout->count) {
            if(page != UINT8_MAX) return false;
        } else {
            if(page >= DesktopPanelPageCount || (seen & (1U << page))) return false;
            seen |= 1U << page;
        }
    }
    return seen & (1U << layout->start);
}

static inline uint8_t
    desktop_panel_layout_position(const DesktopPanelLayout* layout, uint8_t page) {
    for(uint8_t i = 0; i < layout->count; ++i)
        if(layout->pages[i] == page) return i;
    return UINT8_MAX;
}

static inline uint8_t
    desktop_panel_layout_page(const DesktopPanelLayout* layout, uint8_t position) {
    return position < layout->count ? layout->pages[position] : layout->start;
}

static inline uint8_t
    desktop_panel_layout_move(const DesktopPanelLayout* layout, uint8_t page, int8_t direction) {
    const uint8_t position = desktop_panel_layout_position(layout, page);
    if(position == UINT8_MAX) return layout->start;
    return layout->pages
        [direction > 0 ? (position + 1) % layout->count :
         direction < 0 ? (position + layout->count - 1) % layout->count :
                         position];
}

static inline bool desktop_panel_layout_start(DesktopPanelLayout* layout, uint8_t page) {
    if(!desktop_panel_layout_valid(layout) ||
       desktop_panel_layout_position(layout, page) == UINT8_MAX)
        return false;
    layout->start = page;
    return true;
}

/* Position 0 hides; positions 1..4 move/insert and preserve the other ordering.
 * Rejecting the final hide leaves the original record untouched. */
static inline bool
    desktop_panel_layout_set(DesktopPanelLayout* layout, uint8_t page, uint8_t position) {
    if(!desktop_panel_layout_valid(layout) || page >= DesktopPanelPageCount ||
       position > DesktopPanelPageCount)
        return false;
    uint8_t old = desktop_panel_layout_position(layout, page);
    if(!position && layout->count == 1 && old != UINT8_MAX) return false;
    if(old != UINT8_MAX) {
        --layout->count;
        memmove(&layout->pages[old], &layout->pages[old + 1], layout->count - old);
        layout->pages[layout->count] = UINT8_MAX;
    }
    if(position) {
        uint8_t target = position - 1;
        if(target > layout->count) target = layout->count;
        memmove(&layout->pages[target + 1], &layout->pages[target], layout->count - target);
        layout->pages[target] = page;
        ++layout->count;
    } else if(layout->start == page) {
        layout->start = layout->pages[0];
    }
    return true;
}
