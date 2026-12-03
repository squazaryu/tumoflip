#pragma once
#include <stdint.h>
#include <stdbool.h>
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

static __attribute__((noinline, unused)) void desktop_panel_clock_pair(char* out, unsigned value) {
    out[0] = '0' + value / 10;
    out[1] = '0' + value % 10;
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
    desktop_panel_clock_pair(time, hour);
    time[2] = ':';
    desktop_panel_clock_pair(time + 3, clock->minute);
    time[5] = '\0';
    const uint8_t order = clock->format >> 1;
    if(order == 2) {
        date[0] = '2';
        date[1] = '0';
        desktop_panel_clock_pair(date + 2, clock->year % 100);
        date[4] = date[7] = '-';
        desktop_panel_clock_pair(date + 5, clock->month);
        desktop_panel_clock_pair(date + 8, clock->day);
    } else {
        desktop_panel_clock_pair(date, order ? clock->month : clock->day);
        date[2] = date[5] = order ? '/' : '.';
        desktop_panel_clock_pair(date + 3, order ? clock->day : clock->month);
        date[6] = '2';
        date[7] = '0';
        desktop_panel_clock_pair(date + 8, clock->year % 100);
    }
    date[10] = '\0';
}
