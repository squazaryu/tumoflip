// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi_hal_version.h>
#include <stdio.h>

/*
 * Adapted for Tumoflip from Unleashed 097, applications/system/menu_styles:
 * https://github.com/DarkFlippers/unleashed-firmware/tree/e3b4af94f13482980da53df8b35194c8d621c6a2/applications/system/menu_styles
 *
 * PS4 and DSi: Willy-JL (@WillyJL), Momentum Firmware (GPL-3.0).
 * C64: Sil (@Sil333033), Momentum Firmware (GPL-3.0).
 * Compact: @MatthewKuKanich, Momentum Firmware (GPL-3.0).
 * CoverFlow: Cody Tolene (@CodyTolene) and Alexander Bays (@956MB), Momentum Firmware (GPL-3.0).
 * Grid, Macintosh and 3D: @apfxtech, Unleashed Firmware (GPL-3.0).
 *
 * Macintosh and 3D draw on the designs of the following MIT-licensed projects:
 * Ardutosh, https://github.com/jhhoward/Ardutosh
 * Copyright (c) 2019 James Howard
 * Arduino 3D OLED Menu, https://github.com/upiir/arduino_3d_menu_oled
 * Copyright (c) 2024 upir
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#define MENU_UNLEASHED_SCALED_ICON_LIMIT 32U

// Read the current animation frame with the Canvas decoder. The bounded XBM
// scratch preserves narrow strokes during reduction and follows Canvas rotation.
static void menu_unleashed_draw_scaled_icon(
    Canvas* canvas,
    MenuItem* item,
    int32_t center_x,
    int32_t center_y,
    size_t width,
    size_t height) {
    const size_t source_width = icon_animation_get_width(item->icon);
    const size_t source_height = icon_animation_get_height(item->icon);
    if(!source_width || !source_height || !width || !height) return;
    width = MIN(width, MENU_UNLEASHED_SCALED_ICON_LIMIT);
    height = MIN(height, MENU_UNLEASHED_SCALED_ICON_LIMIT);

    const int32_t x = center_x - (int32_t)width / 2;
    const int32_t y = center_y - (int32_t)height / 2;
    if(width == source_width && height == source_height) {
        menu_centered_icon(canvas, item, x, y, width, height);
        return;
    }

    uint8_t* source;
    compress_icon_decode(canvas->compress_icon, icon_animation_get_data(item->icon), &source);
    const size_t source_stride = (source_width + 7U) / 8U;
    const size_t stride = (width + 7U) / 8U;
    uint8_t bitmap[MENU_UNLEASHED_SCALED_ICON_LIMIT * MENU_UNLEASHED_SCALED_ICON_LIMIT / 8U] = {0};

    for(size_t dy = 0; dy < height; dy++) {
        const size_t top = dy * source_height / height;
        const size_t bottom = MAX(top + 1U, (dy + 1U) * source_height / height);
        for(size_t dx = 0; dx < width; dx++) {
            const size_t left = dx * source_width / width;
            const size_t right = MAX(left + 1U, (dx + 1U) * source_width / width);
            uint8_t pixel = 0;
            for(size_t sy = top; sy < bottom; sy++) {
                for(size_t sx = left; sx < right; sx++) {
                    pixel |= (source[sy * source_stride + sx / 8U] >> (sx % 8U)) & 1U;
                }
            }
            bitmap[dy * stride + dx / 8U] |= pixel << (dx % 8U);
        }
    }
    canvas_draw_xbm(canvas, x, y, width, height, bitmap);
}

static void menu_unleashed_draw_fit_icon(
    Canvas* canvas,
    MenuItem* item,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height) {
    size_t icon_width = icon_animation_get_width(item->icon);
    size_t icon_height = icon_animation_get_height(item->icon);
    if(icon_width <= width && icon_height <= height) {
        menu_centered_icon(canvas, item, x, y, width, height);
        return;
    }

    if(icon_width * height > icon_height * width) {
        icon_height = MAX(1U, icon_height * width / icon_width);
        icon_width = width;
    } else {
        icon_width = MAX(1U, icon_width * height / icon_height);
        icon_height = height;
    }
    menu_unleashed_draw_scaled_icon(
        canvas, item, x + (int32_t)width / 2, y + (int32_t)height / 2, icon_width, icon_height);
}

static void menu_unleashed_draw_horizontal_scrollbar(
    Canvas* canvas,
    size_t position,
    size_t count,
    int32_t x,
    int32_t y,
    size_t width) {
    for(size_t i = 0; i < width; i += 2U) {
        canvas_draw_dot(canvas, x + (int32_t)i, y + 1);
    }
    const size_t block = MAX(1U, width / count);
    canvas_draw_box(canvas, x + (int32_t)(width * position / count), y, block, 3);
}

static void menu_draw_unleashed_ps4(Canvas* canvas, MenuModel* model) {
    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;

    canvas_set_font(canvas, FontSecondary);
    furi_string_printf(
        model->label_scratch, "%u/%u", (unsigned int)(position + 1U), (unsigned int)count);
    canvas_draw_str_aligned(
        canvas, 127, 1, AlignRight, AlignTop, furi_string_get_cstr(model->label_scratch));
    menu_draw_fit_label(
        canvas, model, furi_hal_version_get_device_name_ptr(), 1, 1, AlignLeft, AlignTop, 86);

    // Keep the active tile anchored and show the preceding app and up to four following apps.
    for(int32_t offset = -1; offset <= 4; offset++) {
        if(offset < 0 && position == 0) continue;
        const size_t index = offset < 0 ? position - 1U : position + (size_t)offset;
        if(index >= count) break;

        MenuItem* item = MenuItemArray_get(model->items, index);
        if(offset == 0) {
            canvas_draw_frame(canvas, 21, 14, 30, 30);
            canvas_draw_box(canvas, 21, 44, 30, 9);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontBatteryPercent);
            canvas_draw_str_aligned(canvas, 36, 51, AlignCenter, AlignBottom, "Start");
            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontSecondary);
            menu_draw_fit_label(
                canvas, model, menu_compact_name(item->label), 53, 51, AlignLeft, AlignBottom, 74);
            menu_unleashed_draw_fit_icon(canvas, item, 29, 22, 14, 14);
        } else {
            const int32_t x = offset < 0 ? 2 : 53 + 18 * (offset - 1);
            canvas_draw_frame(canvas, x, 17, 17, 20);
            menu_unleashed_draw_fit_icon(canvas, item, x + 1, 20, 15, 14);
        }
    }

    menu_unleashed_draw_horizontal_scrollbar(canvas, position, count, 0, 61, MENU_SCREEN_WIDTH);
}

static void menu_draw_unleashed_dsi(Canvas* canvas, MenuModel* model) {
    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;
    const int32_t slots = (int32_t)MIN(count, 5U);
    const int32_t first = -(slots - 1) / 2;
    MenuItem* selected = MenuItemArray_get(model->items, position);

    for(int32_t offset = first; offset < first + slots; offset++) {
        if(offset == 0) continue;
        const size_t index = menu_wrap_position(position + count + offset, count);
        const int32_t x = 64 + 30 * offset;
        // The outer tiles are narrower so both icons fit the clipped ends of the carousel.
        const int32_t width = offset == -2 || offset == 2 ? 18 : 24;
        const int32_t left = MAX(0, MIN(x - width / 2, (int32_t)MENU_SCREEN_WIDTH - width));
        elements_slightly_rounded_frame(canvas, left, 25, width, 26);
        menu_unleashed_draw_fit_icon(
            canvas, MenuItemArray_get(model->items, index), left, 31, width, 14);
    }

    elements_bold_rounded_frame(canvas, 49, 21, 30, 35);
    menu_unleashed_draw_fit_icon(canvas, selected, 57, 29, 14, 14);
    canvas_set_font(canvas, FontBatteryPercent);
    canvas_draw_str_aligned(canvas, 55, 51, AlignCenter, AlignBottom, "S");
    canvas_draw_str_aligned(canvas, 64, 51, AlignCenter, AlignBottom, "TAR");
    canvas_draw_str_aligned(canvas, 73, 51, AlignCenter, AlignBottom, "T");

    canvas_draw_rframe(canvas, 0, 0, MENU_SCREEN_WIDTH, 18, 3);
    canvas_draw_line(canvas, 60, 18, 64, 26);
    canvas_draw_line(canvas, 64, 26, 68, 18);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_line(canvas, 60, 17, 68, 17);
    canvas_draw_box(canvas, 62, 21, 5, 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    menu_draw_fit_label(canvas, model, selected->label, 64, 13, AlignCenter, AlignBottom, 122);

    menu_unleashed_draw_horizontal_scrollbar(canvas, position, count, 0, 61, MENU_SCREEN_WIDTH);
}

static void menu_unleashed_draw_text_columns(
    Canvas* canvas,
    MenuModel* model,
    size_t rows,
    int32_t top,
    size_t row_height,
    bool numbered) {
    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;
    const size_t page_size = rows * 2U;
    const size_t first = position - position % page_size;

    canvas_set_font(canvas, numbered ? FontKeyboard : FontBatteryPercent);
    for(size_t slot = 0; slot < page_size && first + slot < count; slot++) {
        const size_t index = first + slot;
        const int32_t x = (int32_t)(slot / rows) * 64;
        const int32_t y = top + (int32_t)(slot % rows * row_height);
        const bool selected = index == position;
        if(selected) {
            canvas_draw_box(canvas, x, y, 64, row_height);
            canvas_set_color(canvas, ColorWhite);
        }

        const MenuItem* item = MenuItemArray_get(model->items, index);
        int32_t label_x = x + 1;
        const int32_t label_y = y + 7;
        if(numbered) {
            char prefix[sizeof(size_t) * 3U + 2U];
            snprintf(prefix, sizeof(prefix), "%zu.", index);
            canvas_draw_str(canvas, label_x, label_y, prefix);
            label_x += canvas_string_width(canvas, prefix);
        }
        const int32_t label_width = x + 63 - label_x;
        if(label_width >= (int32_t)canvas_string_width(canvas, "...")) {
            menu_draw_fit_label(
                canvas,
                model,
                menu_compact_name(item->label),
                label_x,
                label_y,
                AlignLeft,
                AlignBottom,
                label_width);
        }
        if(selected) canvas_set_color(canvas, ColorBlack);
    }
}

static void menu_draw_unleashed_c64(Canvas* canvas, MenuModel* model) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, "* FLIPPADORE 64 BASIC *");
    furi_string_printf(
        model->label_scratch, "%u BASIC BYTES FREE", (unsigned int)memmgr_get_free_heap());
    canvas_draw_str_aligned(
        canvas, 64, 9, AlignCenter, AlignTop, furi_string_get_cstr(model->label_scratch));

    menu_unleashed_draw_text_columns(canvas, model, MENU_UNLEASHED_C64_ROWS, 17, 9, true);
}

static void menu_draw_unleashed_compact(Canvas* canvas, MenuModel* model) {
    menu_unleashed_draw_text_columns(canvas, model, MENU_UNLEASHED_COMPACT_ROWS, 0, 8, false);
}

static void menu_draw_unleashed_coverflow(Canvas* canvas, MenuModel* model) {
    static const uint8_t lines[][4] = {
        {5, 36, 1, 37},    {4, 9, 1, 8},       {6, 41, 17, 36},   {19, 41, 30, 36},
        {32, 41, 43, 36},  {6, 4, 17, 9},      {19, 4, 30, 9},    {32, 4, 43, 9},
        {5, 5, 5, 40},     {18, 5, 18, 40},    {31, 5, 31, 40},   {95, 41, 84, 36},
        {108, 41, 97, 36}, {121, 41, 110, 36}, {84, 9, 95, 4},    {97, 9, 108, 4},
        {110, 9, 121, 4},  {96, 5, 96, 40},    {109, 5, 109, 40}, {122, 5, 122, 40},
        {123, 9, 126, 8},  {123, 36, 126, 37},
    };
    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;
    const int32_t slots = (int32_t)MIN(count, 7U);
    const int32_t first = -(slots - 1) / 2;
    MenuItem* selected = MenuItemArray_get(model->items, position);

    canvas_draw_frame(canvas, 0, 0, MENU_SCREEN_WIDTH, MENU_SCREEN_HEIGHT);
    canvas_draw_rframe(canvas, 45, 4, 38, 38, 3);
    for(size_t i = 0; i < COUNT_OF(lines); i++) {
        const uint8_t* line = lines[i];
        canvas_draw_line(canvas, line[0], line[1], line[2], line[3]);
    }

    for(int32_t offset = first; offset < first + slots; offset++) {
        if(offset == 0) continue;
        const size_t index = menu_wrap_position(position + count + offset, count);
        MenuItem* item = MenuItemArray_get(model->items, index);
        const int32_t x = (offset < 0 ? 50 : 77) + 13 * offset;
        const size_t width = MIN(10U, (icon_animation_get_width(item->icon) + 1U) / 2U);
        const size_t height = MIN(20U, icon_animation_get_height(item->icon));
        menu_unleashed_draw_scaled_icon(canvas, item, x, 23, width, height);
    }
    menu_unleashed_draw_fit_icon(canvas, selected, 54, 13, 20, 20);
    canvas_set_font(canvas, FontPrimary);
    menu_draw_fit_label(canvas, model, selected->label, 64, 54, AlignCenter, AlignBottom, 122);
    menu_unleashed_draw_horizontal_scrollbar(canvas, position, count, 1, 57, 126);
}

static void menu_draw_unleashed_grid(Canvas* canvas, MenuModel* model) {
    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;
    const size_t page_size = MENU_UNLEASHED_GRID_COLUMNS * MENU_UNLEASHED_GRID_ROWS;
    const size_t first = position - position % page_size;

    menu_draw_header(canvas, model);
    for(size_t slot = 0; slot < page_size && first + slot < count; slot++) {
        const size_t index = first + slot;
        const int32_t x = 2 + (int32_t)(slot % MENU_UNLEASHED_GRID_COLUMNS) * 25;
        const int32_t y = 14 + (int32_t)(slot / MENU_UNLEASHED_GRID_COLUMNS) * 17;
        const bool selected = index == position;
        if(selected) {
            canvas_draw_rbox(canvas, x, y, 24, 16, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        menu_unleashed_draw_fit_icon(
            canvas, MenuItemArray_get(model->items, index), x + 1, y + 1, 22, 14);
        if(selected) canvas_set_color(canvas, ColorBlack);
    }
}

static void menu_draw_unleashed_macintosh(Canvas* canvas, MenuModel* model) {
    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;
    const size_t row = position / MENU_UNLEASHED_MAC_COLUMNS;
    const size_t rows = (count + MENU_UNLEASHED_MAC_COLUMNS - 1U) / MENU_UNLEASHED_MAC_COLUMNS;
    const size_t max_scroll = rows > 2U ? rows - 2U : 0U;
    size_t first_row = MIN(model->vertical_offset, max_scroll);
    if(row < first_row) first_row = row;
    if(row >= first_row + 2U) first_row = row - 1U;
    model->vertical_offset = first_row;

    canvas_draw_frame(canvas, 0, 0, MENU_SCREEN_WIDTH, MENU_SCREEN_HEIGHT);
    for(int32_t y = 2; y <= 6; y += 2) {
        canvas_draw_line(canvas, 2, y, 125, y);
    }
    canvas_draw_line(canvas, 0, 8, 127, 8);
    canvas_set_font(canvas, FontBatteryPercent);
    const char* title = furi_hal_version_get_device_name_ptr();
    const size_t title_width = MIN(90U, canvas_string_width(canvas, title));
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 62 - (int32_t)title_width / 2, 1, title_width + 4U, 7);
    canvas_draw_box(canvas, 4, 1, 7, 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 5, 2, 5, 5);
    menu_draw_fit_label(canvas, model, title, 64, 7, AlignCenter, AlignBottom, 90);

    const size_t first = first_row * MENU_UNLEASHED_MAC_COLUMNS;
    for(size_t slot = 0; slot < 2U * MENU_UNLEASHED_MAC_COLUMNS && first + slot < count; slot++) {
        const size_t index = first + slot;
        MenuItem* item = MenuItemArray_get(model->items, index);
        const int32_t x = 23 + (int32_t)(slot % MENU_UNLEASHED_MAC_COLUMNS) * 36;
        const int32_t y = 13 + (int32_t)(slot / MENU_UNLEASHED_MAC_COLUMNS) * 24;
        menu_unleashed_draw_fit_icon(canvas, item, x - 7, y, 14, 14);
        const char* label = menu_compact_name(item->label);
        const size_t label_width = MIN(32U, canvas_string_width(canvas, label));
        if(index == position) {
            canvas_draw_box(canvas, x - 1 - (int32_t)label_width / 2, y + 14, label_width + 2U, 9);
            canvas_set_color(canvas, ColorWhite);
        }
        menu_draw_fit_label(canvas, model, label, x, y + 22, AlignCenter, AlignBottom, 32);
        if(index == position) canvas_set_color(canvas, ColorBlack);
    }

    canvas_draw_line(canvas, 117, 9, 117, 62);
    canvas_draw_line(canvas, 118, 19, 126, 19);
    canvas_draw_line(canvas, 118, 52, 126, 52);
    canvas_draw_triangle(canvas, 122, 12, 5, 4, CanvasDirectionBottomToTop);
    canvas_draw_triangle(canvas, 122, 59, 5, 4, CanvasDirectionTopToBottom);
    for(int32_t y = 20; y < 52; y += 2) {
        for(int32_t x = 118; x < 127; x += 2) {
            canvas_draw_dot(canvas, x, y + (x - 118) / 2 % 2);
        }
    }
    if(max_scroll) {
        const int32_t y = 20 + (int32_t)(first_row * 23U / max_scroll);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 118, y, 9, 9);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, 118, y, 9, 9);
    }
}

static void menu_draw_unleashed_3d(Canvas* canvas, MenuModel* model) {
    // Resting points of the upstream perspective carousel. Draw back to front.
    static const struct {
        int8_t offset;
        uint8_t x;
        uint8_t y;
    } slots[] = {
        {-2, 46, 10},
        {2, 82, 10},
        {-1, 28, 25},
        {1, 100, 25},
    };

    const size_t count = MenuItemArray_size(model->items);
    const size_t position = model->position;
    const int32_t visible = (int32_t)MIN(count, 5U);
    const int32_t first = -visible / 2;
    for(size_t i = 0; i < COUNT_OF(slots); i++) {
        const int32_t offset = slots[i].offset;
        if(offset < first || offset >= first + visible) continue;
        const size_t index = menu_wrap_position(position + count + offset, count);
        menu_unleashed_draw_fit_icon(
            canvas, MenuItemArray_get(model->items, index), slots[i].x - 7, slots[i].y - 7, 14, 14);
    }

    MenuItem* selected = MenuItemArray_get(model->items, position);
    const size_t width = 2U * icon_animation_get_width(selected->icon);
    const size_t height = 2U * icon_animation_get_height(selected->icon);
    menu_unleashed_draw_scaled_icon(canvas, selected, 64, 37, width, height);
    canvas_set_font(canvas, FontSecondary);
    menu_draw_fit_label(canvas, model, selected->label, 64, 62, AlignCenter, AlignBottom, 124);
}
