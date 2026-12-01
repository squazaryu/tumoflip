#include "desktop_view_panel.h"
#include "../desktop_panel_i.h"
#include <furi.h>
#include <gui/canvas_i.h>
#include <assets_icons.h>

static void desktop_panel_badge(
    Canvas* canvas,
    uint8_t center,
    const Icon* icon,
    const char* label,
    const char* value) {
    canvas_draw_rframe(canvas, center - 21, 29, 42, 34, 3);
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, value) > 36) canvas_set_font(canvas, FontBatteryPercent);
    canvas_draw_str_aligned(canvas, center, 42, AlignCenter, AlignBottom, value);
    canvas_set_font(canvas, FontSecondary);
    const uint8_t icon_space = icon ? icon_get_width(icon) + 2 : 0;
    const int32_t x = center - (icon_space + canvas_string_width(canvas, label)) / 2;
    if(icon) canvas_draw_icon(canvas, x, 57 - icon_get_height(icon), icon);
    canvas_draw_str(canvas, x + icon_space, 57, label);
}

static void desktop_panel_capacity(char* value, size_t size, uint32_t mib, bool valid) {
    if(!valid) {
        strlcpy(value, "?", size);
    } else if(mib < 1024) {
        snprintf(value, size, "%luM", (unsigned long)mib);
    } else {
        const bool tib = mib >= 1024U * 1024U;
        const uint32_t unit = tib ? 1024U * 1024U : 1024U;
        snprintf(
            value,
            size,
            "%lu.%lu%c",
            (unsigned long)(mib / unit),
            (unsigned long)((mib % unit) * 10 / unit),
            tib ? 'T' : 'G');
    }
}

static void desktop_panel_draw_page(Canvas* canvas, const DesktopPanelModel* model)
    __attribute__((noinline));

static __attribute__((noinline)) void
    desktop_panel_draw_clock(Canvas* canvas, const DesktopPanelClock* clock) {
    char time[6], date[11];
    const char* period;
    desktop_panel_clock_text(clock, time, date, &period);
    canvas_draw_rframe(canvas, 0, 29, 128, 34, 3);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 64, 51, AlignCenter, AlignBottom, time);
    canvas_set_font(canvas, FontSecondary);
    if(*period) canvas_draw_str_aligned(canvas, 123, 42, AlignRight, AlignBottom, period);
    canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, date);
}

static void desktop_panel_draw_page(Canvas* canvas, const DesktopPanelModel* model) {
    const DesktopPanelSnapshot* status = &model->snapshot;
    const uint8_t page = desktop_panel_layout_page(&model->layout, model->page);
    static const char* const titles[] = {"Status", "Energy", "SD card", "Time"};
    static const char* const labels[3][3] = {
        {"SD", "BT", "RAM"}, {"Charge", "mA", "Health"}, {"Free", "Total", "State"}};
    char value[24];
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 24, titles[page]);
    canvas_set_font(canvas, FontSecondary);
    _Static_assert(DesktopPanelPageCount <= 9, "Panel counter is one digit");
    value[0] = '1' + model->page;
    value[1] = '/';
    value[2] = '0' + model->layout.count;
    value[3] = '\0';
    canvas_draw_str_aligned(canvas, 126, 24, AlignRight, AlignBottom, value);

    if(page == DesktopPanelPageTime) {
        desktop_panel_draw_clock(canvas, &status->clock);
        return;
    }

    /* Share the tile layout and numeric buffer, not three independent draw paths. */
    for(uint8_t tile = 0; tile < 3; ++tile) {
        const Icon* icon = NULL;
        const char* label = labels[page][tile];
        const char* text = value;
        value[0] = '?';
        value[1] = '\0';
        if(page == DesktopPanelPageStatus) {
            static const Icon* const icons[] = {
                &I_SDcardMounted_11x8, &I_Bluetooth_Idle_5x8, &I_Rpc_active_7x8};
            icon = icons[tile];
            if(tile == 0) {
                text = status->sd_state == 2 ? "Ready" : status->sd_state == 1 ? "Offline" : "?";
            } else if(tile == 1) {
                /* Enabled is not a verified phone/RPC connection. */
                text = status->bt_on ? "On" : "Off";
            } else {
                snprintf(value, sizeof(value), "%uK", status->heap_kb);
            }
        } else if(page == DesktopPanelPageEnergy) {
            const DesktopPanelEnergy* energy = &status->energy;
            if(tile == 0 && energy->charging) label = "Chrg";
            if(energy->sampled) {
                if(tile == 1) {
                    if(energy->current_ma != INT16_MIN)
                        snprintf(value, sizeof(value), "%+d", energy->current_ma);
                } else {
                    const uint8_t percent = tile == 0 ? energy->charge : energy->health;
                    if(percent <= 100) snprintf(value, sizeof(value), "%u%%", percent);
                }
            }
        } else {
            const StoragePanelSpace* space = &status->space;
            icon = &I_SDcardMounted_11x8;
            if(tile < 2) {
                desktop_panel_capacity(
                    value,
                    sizeof(value),
                    tile == 0 ? space->free_mib : space->total_mib,
                    space->valid);
            } else {
                const bool low = space->valid &&
                                 (space->free_mib < 16 || space->free_mib < space->total_mib / 20);
                text = status->sd_state == 2 ? (space->valid ? (low ? "Low" : "OK") : "?") :
                       status->sd_state == 1 ? "Off" :
                                               "?";
                if(low) icon = &I_SDcardFail_11x8;
            }
        }
        desktop_panel_badge(canvas, 21 + 43 * tile, icon, label, text);
    }
}

void desktop_panel_draw(Canvas* canvas, void* context) {
    DesktopPanelModel model;
    {
        FURI_CRITICAL_ENTER();
        model = *(const DesktopPanelModel*)context;
        FURI_CRITICAL_EXIT();
    }
    canvas_clear(canvas);
    if(!desktop_panel_layout_valid(&model.layout)) model.layout = desktop_panel_layout_default();
    if(model.page >= model.layout.count)
        model.page = desktop_panel_layout_position(&model.layout, model.layout.start);
    const int32_t x = canvas->offset_x, y = canvas->offset_y;
    const size_t width = canvas_width(canvas), height = canvas_height(canvas);
    const int16_t offset = model.offset < -112 ? -112 : model.offset > 112 ? 112 : model.offset;
    if(offset) canvas_frame_set(canvas, x + offset, y, width, height);
    desktop_panel_draw_page(canvas, &model);
    if(offset) canvas_frame_set(canvas, x, y, width, height);
}
