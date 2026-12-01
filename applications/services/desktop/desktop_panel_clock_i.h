#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint16_t year;
    uint8_t month, day, hour, minute;
    uint8_t format; /* bit0:12h, bits1..2: DMY/MDY/YMD. */
    uint8_t reserved;
} DesktopPanelClock;

static inline bool desktop_panel_clock_valid(const DesktopPanelClock* clock) {
    if(!clock || clock->year < 2000 || clock->year > 2099 || clock->month < 1 ||
       clock->month > 12 || clock->hour > 23 || clock->minute > 59 || clock->format > 5 ||
       clock->reserved)
        return false;
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return clock->day >= 1 &&
           clock->day <= days[clock->month - 1] + (clock->month == 2 && clock->year % 4 == 0);
}

static inline void desktop_panel_clock_text(
    const DesktopPanelClock* clock,
    char time[6],
    char date[11],
    const char** period) {
    *period = "";
    if(!desktop_panel_clock_valid(clock)) {
        memcpy(time, "--:--", 6);
        memcpy(date, "?", 2);
        return;
    }
    unsigned hour = clock->hour;
    if(clock->format & 1) {
        *period = hour < 12 ? "AM" : "PM";
        if(hour > 12) hour -= 12;
        if(!hour) hour = 12;
    }
    snprintf(time, 6, "%02u:%02u", hour, (unsigned)clock->minute);
    unsigned a = clock->day, b = clock->month, c = clock->year;
    const char* format = "%02u.%02u.%04u";
    if((clock->format >> 1) == 1) {
        a = clock->month;
        b = clock->day;
        format = "%02u/%02u/%04u";
    } else if((clock->format >> 1) == 2) {
        a = clock->year;
        b = clock->month;
        c = clock->day;
        format = "%04u-%02u-%02u";
    }
    snprintf(date, 11, format, a, b, c);
}
