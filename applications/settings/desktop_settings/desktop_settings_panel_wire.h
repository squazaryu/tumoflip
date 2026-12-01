#pragma once
#include "../../services/desktop/desktop_panel_layout_i.h"
#include "../../services/desktop/desktop_panel_cycle_i.h"
#include <stdio.h>
#include <stddef.h>

#define DESKTOP_PANEL_REMOTE_APP "desktop_panels"
#define DESKTOP_PANEL_REMOTE_MAX 32U

static inline bool desktop_settings_panel_hex(const uint8_t* data, uint32_t* result) {
    uint32_t value = 0;
    for(unsigned i = 0; i < 8; ++i) {
        const uint8_t c = data[i];
        unsigned digit;
        if(c >= '0' && c <= '9')
            digit = c - '0';
        else if(c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if(c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else
            return false;
        value = (value << 4) | digit;
    }
    if(!value) return false;
    *result = value;
    return true;
}

static inline bool desktop_settings_panel_session(const char* args, uint32_t* session) {
    if(!args) return false;
    size_t length = 0;
    while(length < 22 && args[length])
        ++length;
    return length == 21 && !memcmp(args, "panel_remote:", 13) &&
           desktop_settings_panel_hex((const uint8_t*)args + 13, session);
}

static inline bool
    desktop_settings_panel_auth(const uint8_t* data, size_t size, uint32_t session) {
    uint32_t supplied;
    return size >= 8 && size <= DESKTOP_PANEL_REMOTE_MAX &&
           desktop_settings_panel_hex(data, &supplied) && supplied == session;
}

static inline bool desktop_settings_panel_number(
    const uint8_t* data,
    size_t size,
    size_t* cursor,
    uint32_t* value) {
    const size_t start = *cursor;
    uint32_t number = 0;
    while(*cursor < size && data[*cursor] >= '0' && data[*cursor] <= '9') {
        const uint32_t digit = data[(*cursor)++] - '0';
        if(number > (UINT32_MAX - digit) / 10U) return false;
        number = number * 10U + digit;
    }
    if(*cursor == start) return false;
    *value = number;
    return true;
}

static inline bool desktop_settings_panel_parse_layout(
    const uint8_t* data,
    size_t size,
    uint32_t session,
    DesktopPanelLayoutRecord* result) {
    if(!desktop_settings_panel_auth(data, size, session) || size < 16 || data[8] != ':')
        return false;
    size_t cursor = 9;
    DesktopPanelLayoutRecord next = {0};
    if(!desktop_settings_panel_number(data, size, &cursor, &next.generation) ||
       cursor + 7 != size || data[cursor++] != ':')
        return false;
    for(unsigned i = 0; i < DesktopPanelPageCount; ++i) {
        const uint8_t c = data[cursor++];
        if(c == 'x')
            next.layout.pages[i] = UINT8_MAX;
        else if(c >= '0' && c <= '3') {
            next.layout.pages[i] = c - '0';
            ++next.layout.count;
        } else
            return false;
    }
    if(data[cursor++] != ':' || data[cursor] < '0' || data[cursor] > '3') return false;
    next.layout.start = data[cursor] - '0';
    if(!desktop_panel_layout_valid(&next.layout)) return false;
    *result = next;
    return true;
}

static inline bool desktop_settings_panel_parse_cycle(
    const uint8_t* data,
    size_t size,
    uint32_t session,
    uint8_t* expected,
    uint8_t* seconds) {
    if(!desktop_settings_panel_auth(data, size, session) || size < 12 || data[8] != ':')
        return false;
    size_t cursor = 9;
    uint32_t before, after;
    if(!desktop_settings_panel_number(data, size, &cursor, &before) || cursor >= size ||
       data[cursor++] != ':' || !desktop_settings_panel_number(data, size, &cursor, &after) ||
       cursor != size || before > UINT8_MAX || after > UINT8_MAX ||
       !desktop_panel_cycle_valid(before) || !desktop_panel_cycle_valid(after))
        return false;
    *expected = before;
    *seconds = after;
    return true;
}

static inline bool desktop_settings_panel_format(
    char* output,
    size_t size,
    const DesktopPanelLayoutRecord* record,
    uint8_t cycle,
    bool panel,
    bool dirty) {
    if(!output || !size) return false;
    if(!record || !desktop_panel_layout_valid(&record->layout) ||
       !desktop_panel_cycle_valid(cycle)) {
        output[0] = '\0';
        return false;
    }
    char pages[5] = {0};
    for(unsigned i = 0; i < DesktopPanelPageCount; ++i)
        pages[i] = record->layout.pages[i] == UINT8_MAX ? 'x' : '0' + record->layout.pages[i];
    int written = snprintf(
        output,
        size,
        "schema=1;gen=%lu;pages=%s;start=%u;cycle=%u;mode=%u;dirty=%u",
        (unsigned long)record->generation,
        pages,
        (unsigned)record->layout.start,
        (unsigned)cycle,
        (unsigned)panel,
        (unsigned)dirty);
    if(written < 0 || (size_t)written >= size) {
        output[0] = '\0';
        return false;
    }
    return true;
}
