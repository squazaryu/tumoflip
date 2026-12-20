#include "menu_style_model.h"

#include <furi.h>
#include <furi_hal_version.h>
#include <gui/elements.h>
#include <gui/gui_i.h>
#include <gui/icon_animation_i.h>
#include <gui/icon_i.h>
#include <dolphin/dolphin.h>
#include <string.h>

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

static const char* menu_style_label(const MenuItem* item, bool shorter) {
    if(shorter) {
        if(strcmp(item->label, "125 kHz RFID") == 0) return "RFID";
        if(strcmp(item->label, "Sub-GHz") == 0) return "SubGHz";
    }
    return item->label;
}

static size_t menu_style_scroll(const MenuStyleModel* model, bool selected) {
    UNUSED(selected);
    return model->scroll_counter > 0 ? model->scroll_counter - 1 : 0;
}

static size_t menu_style_navigate_wrap(const MenuStyleModel* model, InputKey key) {
    if(key == InputKeyLeft) return model->position ? model->position - 1 : model->count - 1;
    if(key == InputKeyRight) return (model->position + 1) % model->count;
    return model->position;
}

static size_t menu_style_navigate_list(const MenuStyleModel* model, InputKey key) {
    if(key == InputKeyUp) return model->position ? model->position - 1 : model->count - 1;
    if(key == InputKeyDown) return (model->position + 1) % model->count;
    return model->position;
}

static size_t menu_style_navigate_two_columns(const MenuStyleModel* model, size_t rows) {
    size_t position = model->position;
    size_t right_column = position - (position % (rows * 2)) + rows;
    if(right_column >= model->count) return position;
    size_t target = position < right_column ? position + rows : position - rows;
    return MIN(target, model->count - 1);
}

static void menu_style_icon_centered(
    Canvas* canvas, IconAnimation* icon, int32_t x, int32_t y, int32_t width, int32_t height) {
    canvas_draw_icon_animation(
        canvas,
        x + (width - icon_animation_get_width(icon)) / 2,
        y + (height - icon_animation_get_height(icon)) / 2,
        icon);
}

static void menu_style_scrollbar_horizontal(
    Canvas* canvas, int32_t x, int32_t y, size_t width, size_t pos, size_t total) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x, y - 3, width, 3);
    canvas_set_color(canvas, ColorBlack);
    for(size_t i = x; i < width + x; i += 2) canvas_draw_dot(canvas, i, y - 2);
    if(total) {
        size_t block = width / total;
        canvas_draw_box(canvas, x + (width * pos) / total, y - 3, block ? block : 1, 3);
    }
}

#include <dolphin/dolphin.h>
#include <furi_hal_version.h>

// dolphin_stats() is a blocking round trip to another service, and this runs in the draw
// callback, on the GUI thread, under the model lock - cache it so it cannot stall every frame.
// A MenuStyle has no lifecycle hook to fetch it from instead. `known` is not redundant with
// next_refresh: that starts at 0, so on a first draw past ~24.8 days of uptime the tick
// comparison is already negative and the level would sit at 0 until the tick counter wrapped.
static uint8_t menu_style_ps4_level(void) {
    static uint32_t next_refresh;
    static uint8_t level;
    static bool known;
    if(!known || (int32_t)(furi_get_tick() - next_refresh) >= 0) {
        Dolphin* dolphin = furi_record_open(RECORD_DOLPHIN);
        level = dolphin_stats(dolphin).level;
        furi_record_close(RECORD_DOLPHIN);
        next_refresh = furi_get_tick() + furi_ms_to_ticks(5000);
        known = true;
    }
    return level;
}

void menu_style_unleashed_ps4_draw(Canvas* canvas, MenuStyleModel* model) {
    size_t position = model->position;
    size_t count = model->count;

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 1, 1, AlignLeft, AlignTop, furi_hal_version_get_name_ptr());
    char level[12];
    snprintf(level, sizeof(level), "Level %u", menu_style_ps4_level());
    canvas_draw_str_aligned(canvas, 127, 1, AlignRight, AlignTop, level);

    for(int32_t i = -1; i <= 4; i++) {
        size_t item_i = position + i;
        if(item_i >= count) continue;
        const MenuItem* item = &model->items[item_i];
        int32_t width = 20;
        int32_t height = 20;
        int32_t x = 36;
        int32_t y = 27;
        if(i == 0) {
            width += 10;
            height += 10;
            y += 2;
            canvas_draw_box(canvas, x - width / 2, y + height / 2, width, 9);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontBatteryPercent);
            canvas_draw_str_aligned(canvas, x, y + height / 2 + 1, AlignCenter, AlignTop, "Start");

            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontSecondary);
            elements_scrollable_text_line_str(
                canvas,
                x + width / 2 + 2,
                y + height / 2 + 7,
                74,
                menu_style_label(item, true),
                menu_style_scroll(model, true),
                false,
                false);
        } else {
            x += (width + 1) * i + (i < 0 ? -6 : 6);
        }
        canvas_draw_frame(canvas, x - width / 2, y - height / 2, width, height);
        menu_style_icon_centered(canvas, item->icon, x - 7, y - 7, 14, 14);
    }

    menu_style_scrollbar_horizontal(canvas, 0, 64, 128, position, count);
}

size_t menu_style_unleashed_ps4_navigate(MenuStyleModel* model, InputKey key) {
    return menu_style_navigate_wrap(model, key);
}


#define MENU_STYLE_C64_ROWS 5 // Two columns of five, so a page of ten

void menu_style_unleashed_c64_draw(Canvas* canvas, MenuStyleModel* model) {
    size_t position = model->position;
    size_t count = model->count;
    char line[48];

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, "* FLIPPADORE 64 BASIC *");
    snprintf(line, sizeof(line), "%zu BASIC BYTES FREE", memmgr_get_free_heap());
    canvas_draw_str_aligned(canvas, 64, 9, AlignCenter, AlignTop, line);

    canvas_set_font(canvas, FontKeyboard);
    for(size_t i = 0; i < 2; i++) {
        for(size_t j = 0; j < MENU_STYLE_C64_ROWS; j++) {
            size_t index =
                i * MENU_STYLE_C64_ROWS + j + (position - (position % (MENU_STYLE_C64_ROWS * 2)));
            if(index >= count) continue;
            int32_t y = 9 * j + 13;
            int32_t x = 64 * i;
            bool selected = index == position;
            if(selected) {
                canvas_draw_box(canvas, x, y + 4, 64, 9);
                canvas_set_color(canvas, ColorWhite);
            }
            snprintf(
                line, sizeof(line), "%zu.%s", index, menu_style_label(&model->items[index], true));
            elements_scrollable_text_line_str(
                canvas, x + 2, y + 12, 60, line, menu_style_scroll(model, selected), false, false);
            if(selected) {
                canvas_set_color(canvas, ColorBlack);
            }
        }
    }
}

size_t menu_style_unleashed_c64_navigate(MenuStyleModel* model, InputKey key) {
    switch(key) {
    case InputKeyLeft:
    case InputKeyRight:
        return menu_style_navigate_two_columns(model, MENU_STYLE_C64_ROWS);
    default:
        return menu_style_navigate_list(model, key);
    }
}


#define MENU_STYLE_COMPACT_ROWS 8 // Two columns of eight, so a page of sixteen

void menu_style_unleashed_compact_draw(Canvas* canvas, MenuStyleModel* model) {
    size_t position = model->position;
    size_t count = model->count;

    canvas_set_font(canvas, FontBatteryPercent);
    for(size_t i = 0; i < 2; i++) {
        for(size_t j = 0; j < MENU_STYLE_COMPACT_ROWS; j++) {
            size_t index = i * MENU_STYLE_COMPACT_ROWS + j +
                           (position - (position % (MENU_STYLE_COMPACT_ROWS * 2)));
            if(index >= count) continue;
            int32_t y = 8 * j;
            int32_t x = 64 * i;
            bool selected = index == position;
            if(selected) {
                canvas_draw_box(canvas, x, y, 64, 8);
                canvas_set_color(canvas, ColorWhite);
            }
            elements_scrollable_text_line_str(
                canvas,
                x + 1,
                y + 7,
                62,
                menu_style_label(&model->items[index], true),
                menu_style_scroll(model, selected),
                false,
                false);
            if(selected) {
                canvas_set_color(canvas, ColorBlack);
            }
        }
    }
}

size_t menu_style_unleashed_compact_navigate(MenuStyleModel* model, InputKey key) {
    switch(key) {
    case InputKeyLeft:
    case InputKeyRight:
        return menu_style_navigate_two_columns(model, MENU_STYLE_COMPACT_ROWS);
    default:
        return menu_style_navigate_list(model, key);
    }
}


static const uint8_t menu_style_coverflow_lines[][4] = {
    {5, 36, 1, 37},   {4, 9, 1, 8},       {6, 41, 17, 36},   {19, 41, 30, 36},   {32, 41, 43, 36},
    {6, 4, 17, 9},    {19, 4, 30, 9},     {32, 4, 43, 9},    {5, 5, 5, 40},      {18, 5, 18, 40},
    {31, 5, 31, 40},  {95, 41, 84, 36},   {108, 41, 97, 36}, {121, 41, 110, 36}, {84, 9, 95, 4},
    {97, 9, 108, 4},  {110, 9, 121, 4},   {96, 5, 96, 40},   {109, 5, 109, 40},  {122, 5, 122, 40},
    {123, 9, 126, 8}, {123, 36, 126, 37},
};

// canvas_set_orientation() only changes how u8g2 transforms draw calls, never the tile buffer, so
// the buffer is always device-native and a flipped canvas has to be read back flipped. Only the
// two horizontal orientations can reach here: nothing sets a vertical orientation on the menu's
// View, and the hand orientation flag only swaps Horizontal for HorizontalFlip.
static bool menu_style_coverflow_pixel(const uint8_t* buffer, bool flipped, int32_t x, int32_t y) {
    if(flipped) {
        x = 127 - x;
        y = 63 - y;
    }
    return buffer[(y >> 3) * 128 + x] & (1 << (y & 7));
}

// There is no scaled icon draw in this firmware, so the half-width icons are made by hand, via a
// scratch area at the bottom left. That area is clear of everything drawn before it, and is
// erased again before the label and the scrollbar are drawn over it. Assumes an icon of at most
// 20x20: taller than that and the scratch runs up into the frame lines at y=41, which the
// read-back would then pick up as icon pixels.
static void menu_style_unleashed_coverflow_draw_icon_narrow(
    Canvas* canvas,
    IconAnimation* icon,
    int32_t x,
    int32_t y) {
    int32_t width = icon_animation_get_width(icon);
    int32_t height = icon_animation_get_height(icon);
    int32_t scratch_x = 2;
    int32_t scratch_y = 62 - height;
    bool flipped = canvas_get_orientation(canvas) == CanvasOrientationHorizontalFlip;
    const uint8_t* buffer = canvas_get_buffer(canvas);

    canvas_draw_icon_animation(canvas, scratch_x, scratch_y, icon);
    for(int32_t py = 0; py < height; py++) {
        for(int32_t px = 0; px < width; px += 2) {
            bool set = menu_style_coverflow_pixel(buffer, flipped, scratch_x + px, scratch_y + py);
            if(px + 1 < width) {
                set |= menu_style_coverflow_pixel(
                    buffer, flipped, scratch_x + px + 1, scratch_y + py);
            }
            if(set) canvas_draw_dot(canvas, x + px / 2, y + py);
        }
    }
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, scratch_x, scratch_y, width, height);
    canvas_set_color(canvas, ColorBlack);
}

void menu_style_unleashed_coverflow_draw(Canvas* canvas, MenuStyleModel* model) {
    size_t position = model->position;
    size_t count = model->count;

    canvas_set_font(canvas, FontPrimary);
    canvas_set_bitmap_mode(canvas, true);
    canvas_draw_frame(canvas, 0, 0, 128, 64);
    canvas_draw_rframe(canvas, 45, 4, 38, 38, 3);
    for(size_t i = 0; i < COUNT_OF(menu_style_coverflow_lines); i++) {
        const uint8_t* l = menu_style_coverflow_lines[i];
        canvas_draw_line(canvas, l[0], l[1], l[2], l[3]);
    }

    for(int32_t i = -3; i <= 3; i++) {
        const MenuItem* item = &model->items[(position + count + i) % count];
        int32_t x;
        if(i < 0) {
            x = 48 + 13 * i;
        } else if(i > 0) {
            x = 68 + 13 * i;
        } else {
            x = 54;
        }
        int32_t icon_x = x + (20 - icon_animation_get_width(item->icon)) / 2;
        int32_t icon_y = 13 + (20 - icon_animation_get_height(item->icon)) / 2;
        if(i) {
            menu_style_unleashed_coverflow_draw_icon_narrow(canvas, item->icon, icon_x, icon_y);
        } else {
            canvas_draw_icon_animation(canvas, icon_x, icon_y, item->icon);
        }
    }

    elements_scrollable_text_line_str(
        canvas,
        64,
        54,
        124,
        menu_style_label(&model->items[position], false),
        menu_style_scroll(model, true),
        false,
        true);
    menu_style_scrollbar_horizontal(canvas, 0, 60, 128, position, count);
    canvas_set_bitmap_mode(canvas, false);
}

size_t menu_style_unleashed_coverflow_navigate(MenuStyleModel* model, InputKey key) {
    return menu_style_navigate_wrap(model, key);
}


#define MENU_STYLE_GRID_COLS 5
#define MENU_STYLE_GRID_ROWS 3
#define MENU_STYLE_GRID_PAGE (MENU_STYLE_GRID_COLS * MENU_STYLE_GRID_ROWS)

void menu_style_unleashed_grid_draw(Canvas* canvas, MenuStyleModel* model) {
    size_t position = model->position;
    size_t count = model->count;
    size_t page_start = position - position % MENU_STYLE_GRID_PAGE;

    canvas_set_font(canvas, FontPrimary);
    elements_scrollable_text_line_str(
        canvas,
        2,
        9,
        92,
        menu_style_label(&model->items[position], false),
        menu_style_scroll(model, true),
        false,
        false);
    canvas_set_font(canvas, FontSecondary);
    char counter[16];
    snprintf(counter, sizeof(counter), "%zu/%zu", position + 1, count);
    canvas_draw_str_aligned(canvas, 126, 2, AlignRight, AlignTop, counter);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    for(size_t i = 0; i < MENU_STYLE_GRID_PAGE; i++) {
        size_t item_i = page_start + i;
        if(item_i >= count) break;
        int32_t x = 2 + (i % MENU_STYLE_GRID_COLS) * 25;
        int32_t y = 14 + (i / MENU_STYLE_GRID_COLS) * 17;
        bool selected = item_i == position;
        if(selected) {
            canvas_draw_rbox(canvas, x, y, 24, 16, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        menu_style_icon_centered(canvas, model->items[item_i].icon, x, y, 24, 16);
        if(selected) canvas_set_color(canvas, ColorBlack);
    }
}

size_t menu_style_unleashed_grid_navigate(MenuStyleModel* model, InputKey key) {
    size_t position = model->position;
    size_t count = model->count;
    size_t page_start = position - position % MENU_STYLE_GRID_PAGE;
    size_t page_end = MIN(page_start + MENU_STYLE_GRID_PAGE, count);
    size_t column = (position - page_start) % MENU_STYLE_GRID_COLS;
    switch(key) {
    case InputKeyDown: {
        size_t next = position + MENU_STYLE_GRID_COLS;
        return next < page_end ? next : page_start + column;
    }
    case InputKeyUp: {
        if(position - page_start >= MENU_STYLE_GRID_COLS) return position - MENU_STYLE_GRID_COLS;
        size_t bottom = position;
        while(bottom + MENU_STYLE_GRID_COLS < page_end)
            bottom += MENU_STYLE_GRID_COLS;
        return bottom;
    }
    default:
        return menu_style_navigate_wrap(model, key);
    }
}


#include <furi_hal_version.h>
#include <gui/gui.h>
#include <gui/icon_animation_i.h>
#include <gui/icon_i.h>

#define MAC_LCD_W 128
#define MAC_LCD_H 64

#define GLYPH_W 4
#define GLYPH_H 6

#define WINDOW_BAR_H 8
#define WIN_X        0
#define WIN_Y        0
#define WIN_W        128
#define WIN_H        64

#define GRID_X    16
#define GRID_Y    13
#define GRID_DX   36
#define GRID_DY   24
#define GRID_COLS 3
#define GRID_ROWS 2
#define ICON_W    14
#define ICON_H    14
#define MAC_LABEL_MAX 8

#define ARROW_W 9
#define ARROW_H 11

#define HILITE_TICKS 250

#define ANIM_FRAMES   8
#define MAC_FRAME_TICKS   48
#define MAC_RESTART_TICKS 1000

#define hline(x, y, w) fill((x), (y), (w), 1, true)
#define vline(x, y, h) fill((x), (y), 1, (h), true)

static const uint8_t font4x6[96][2] = {
    {0x00, 0x00}, {0x49, 0x08}, {0xb4, 0x00}, {0xbe, 0xf6}, {0x7b, 0x7a}, {0xa5, 0x94},
    {0x55, 0xb8}, {0x48, 0x00}, {0x29, 0x44}, {0x44, 0x2a}, {0x15, 0xa0}, {0x0b, 0x42},
    {0x00, 0x50}, {0x03, 0x02}, {0x00, 0x08}, {0x25, 0x90}, {0x76, 0xba}, {0x59, 0x5c},
    {0xc5, 0x9e}, {0xc5, 0x38}, {0x92, 0xe6}, {0xf3, 0x3a}, {0x73, 0xba}, {0xe5, 0x90},
    {0x77, 0xba}, {0x77, 0x3a}, {0x08, 0x40}, {0x08, 0x50}, {0x2a, 0x44}, {0x1c, 0xe0},
    {0x88, 0x52}, {0xe5, 0x08}, {0x56, 0x8e}, {0x77, 0xb6}, {0x77, 0xb8}, {0x72, 0x8c},
    {0xd6, 0xba}, {0x73, 0x9e}, {0x73, 0x92}, {0x72, 0xae}, {0xb7, 0xb6}, {0xe9, 0x5c},
    {0x64, 0xaa}, {0xb7, 0xb4}, {0x92, 0x9c}, {0xbe, 0xb6}, {0xd6, 0xb6}, {0x56, 0xaa},
    {0xd7, 0x92}, {0x76, 0xee}, {0x77, 0xb4}, {0x71, 0x38}, {0xe9, 0x48}, {0xb6, 0xae},
    {0xb6, 0xaa}, {0xb6, 0xf6}, {0xb5, 0xb4}, {0xb5, 0x48}, {0xe5, 0x9c}, {0x69, 0x4c},
    {0x91, 0x24}, {0x64, 0x2e}, {0x54, 0x00}, {0x00, 0x1c}, {0x44, 0x00}, {0x0e, 0xae},
    {0x9a, 0xba}, {0x0e, 0x8c}, {0x2e, 0xae}, {0x0e, 0xce}, {0x56, 0xd0}, {0x55, 0x3B},
    {0x93, 0xb4}, {0x41, 0x44}, {0x41, 0x51}, {0x97, 0xb4}, {0x49, 0x44}, {0x17, 0xb6},
    {0x1a, 0xb6}, {0x0a, 0xaa}, {0xd6, 0xd3}, {0x76, 0x67}, {0x17, 0x90}, {0x0f, 0x38},
    {0x9a, 0x8c}, {0x16, 0xae}, {0x16, 0xba}, {0x16, 0xf6}, {0x15, 0xb4}, {0xb5, 0x2b},
    {0x1c, 0x5e}, {0x6b, 0x4c}, {0x49, 0x48}, {0xc9, 0x5a}, {0x54, 0x00}, {0x56, 0xe2},
};

enum {
    SpriteUp,
    SpriteDown,
};

static const uint8_t sprites[][ARROW_W * 2] = {
    {0xcf,
     0xd7,
     0x1b,
     0xfd,
     0xfe,
     0xfd,
     0x1b,
     0xd7,
     0xcf,
     0x3,
     0x3,
     0x2,
     0x2,
     0x2,
     0x2,
     0x2,
     0x3,
     0x3},
    {0x9e,
     0x5e,
     0xc2,
     0xfa,
     0xfa,
     0xfa,
     0xc2,
     0x5e,
     0x9e,
     0x7,
     0x7,
     0x6,
     0x5,
     0x3,
     0x5,
     0x6,
     0x7,
     0x7},
};

static struct {
    uint8_t* fb;
    bool flipped;
    uint32_t anim_start;
    uint32_t last_draw;
    FuriTimer* timer;
    uint32_t key_time;
    uint8_t key_dir;
    Gui* gui;
    ViewPort* poke;
} mac;

static inline __attribute__((always_inline)) size_t text_len(const char* s) {
    size_t len = 0;
    while(s[len])
        len++;
    return len;
}

static void plot(int x, int y, bool black) {
    if((unsigned)x >= MAC_LCD_W || (unsigned)y >= MAC_LCD_H) return;
    if(mac.flipped) {
        x = MAC_LCD_W - 1 - x;
        y = MAC_LCD_H - 1 - y;
    }
    uint8_t* p = mac.fb + (y >> 3) * MAC_LCD_W + x;
    if(black) {
        *p |= 1 << (y & 7);
    } else {
        *p &= ~(1 << (y & 7));
    }
}

static void fill(int x, int y, int w, int h, bool black) {
    if(x < 0) {
        w += x;
        x = 0;
    }
    if(y < 0) {
        h += y;
        y = 0;
    }
    if(x + w > MAC_LCD_W) w = MAC_LCD_W - x;
    if(y + h > MAC_LCD_H) h = MAC_LCD_H - y;
    if(w <= 0 || h <= 0) return;
    if(mac.flipped) {
        x = MAC_LCD_W - x - w;
        y = MAC_LCD_H - y - h;
    }
    for(int row = y; row < y + h; row++) {
        uint8_t* p = mac.fb + (row >> 3) * MAC_LCD_W + x;
        uint8_t mask = 1 << (row & 7);
        for(int i = 0; i < w; i++) {
            if(black) {
                p[i] |= mask;
            } else {
                p[i] &= ~mask;
            }
        }
    }
}

static void rect(int x, int y, int w, int h) {
    hline(x, y, w);
    hline(x, y + h - 1, w);
    vline(x, y, h);
    vline(x + w - 1, y, h);
}

static void arrow_at(int x, int y, const uint8_t* sprite, bool invert) {
    for(int page = 0; page < 2; page++) {
        int rows = page ? ARROW_H - 8 : 8;
        for(int col = 0; col < ARROW_W; col++) {
            uint8_t image = sprite[page * ARROW_W + col];
            for(int bit = 0; bit < rows; bit++) {
                plot(x + col, y + page * 8 + bit, !(image & (1 << bit)) != invert);
            }
        }
    }
}

static void text_at(int x, int y, const char* s, size_t len, bool black) {
    for(size_t i = 0; i < len; i++) {
        unsigned index = (uint8_t)s[i] - 32;
        if(index >= 96) continue;
        uint8_t d1 = font4x6[index][0];
        uint8_t d2 = font4x6[index][1];
        uint16_t glyph = (d1 << 7) | ((d2 & 2) << 5) | ((d2 >> 2) & 0x3f);
        int top = (d2 & 1) ? y + 1 : y;
        uint16_t bit = 0x4000;
        for(int r = 0; r < 5; r++) {
            for(int c = 0; c < 3; c++, bit >>= 1) {
                if(glyph & bit) plot(x + c, top + r, black);
            }
        }
        x += GLYPH_W;
    }
}

static void tick(void* context) {
    UNUSED(context);
    if(!mac.poke) {
        mac.gui = furi_record_open(RECORD_GUI);
        mac.poke = view_port_alloc();
        view_port_enabled_set(mac.poke, false);
        gui_add_view_port(mac.gui, mac.poke, GuiLayerDesktop);
    }
    gui_view_port_send_to_front(mac.gui, mac.poke);
}

static inline __attribute__((always_inline)) void schedule(uint32_t ticks) {
    if(!mac.timer) mac.timer = furi_timer_alloc(tick, FuriTimerTypeOnce, NULL);
    furi_timer_start(mac.timer, ticks);
}

static inline __attribute__((always_inline)) void draw_window(const char* title, size_t len) {
    rect(WIN_X, WIN_Y, WIN_W, WIN_H);
    hline(WIN_X, WIN_Y + WINDOW_BAR_H, WIN_W);
    for(int j = 2; j < WINDOW_BAR_H - 1; j += 2) {
        hline(WIN_X + 2, WIN_Y + j, WIN_W - 4);
    }
    int tl = len * GLYPH_W;
    fill(WIN_X + WIN_W / 2 - tl / 2 - 2, WIN_Y + 1, tl + 4, WINDOW_BAR_H - 2, false);
    text_at(WIN_X + WIN_W / 2 - tl / 2, WIN_Y + 2, title, len, true);
    fill(WIN_X + 4, WIN_Y + 1, 7, WINDOW_BAR_H - 1, false);
    rect(WIN_X + 5, WIN_Y + 2, 5, 5);
}

static inline __attribute__((always_inline)) void
    draw_scrollbar(size_t current, size_t max, uint8_t hilite) {
    const int bar_x = WIN_X + WIN_W - 10;
    const int y1 = WIN_Y + 9;
    const int len = WIN_H - 10;
    const int y2 = WIN_Y + WIN_H - 1;
    for(int j = 0; j < len; j += 2) {
        int offset = 0;
        for(int i = 0; i < 10; i += 2) {
            plot(bar_x + i, y1 + j + offset, true);
            offset = !offset;
        }
    }
    vline(bar_x - 1, y1, len);
    arrow_at(bar_x, y1, sprites[SpriteUp], hilite == 1);
    arrow_at(bar_x, y2 - ARROW_H, sprites[SpriteDown], hilite == 2);
    if(max) {
        int pos = y1 + 11 + (current * (len - 22 - 9)) / max;
        fill(bar_x, pos, 9, 9, false);
        rect(bar_x, pos, 9, 9);
    }
}

static inline __attribute__((always_inline)) void
    draw_items(Canvas* canvas, MenuStyleModel* model, size_t first_row) {
    for(size_t r = 0; r < GRID_ROWS; r++) {
        for(size_t c = 0; c < GRID_COLS; c++) {
            size_t i = (first_row + r) * GRID_COLS + c;
            if(i >= model->count) return;
            const MenuItem* item = &model->items[i];
            bool selected = i == model->position;
            int x = WIN_X + GRID_X + c * GRID_DX;
            int y = WIN_Y + GRID_Y + r * GRID_DY;
            const char* label = menu_style_label(item, true);
            size_t len = text_len(label);
            if(len > MAC_LABEL_MAX) {
                label += menu_style_scroll(model, selected) % (len - MAC_LABEL_MAX + 1);
                len = MAC_LABEL_MAX;
            }
            canvas_draw_icon_animation(
                canvas,
                x + (ICON_W - item->icon->icon->width) / 2,
                y + (ICON_H - item->icon->icon->height) / 2,
                item->icon);
            int label_w = len * GLYPH_W + 2;
            int label_x = x + ICON_W / 2 - label_w / 2;
            int label_y = y + ICON_H + 1;
            fill(label_x, label_y, label_w, GLYPH_H + 2, selected);
            text_at(label_x + 1, label_y + 1, label, len, !selected);
        }
    }
}

void menu_style_unleashed_macintosh_draw(Canvas* canvas, MenuStyleModel* model) {
    mac.fb = canvas_get_buffer(canvas);
    mac.flipped = canvas_get_orientation(canvas) == CanvasOrientationHorizontalFlip;
    uint32_t now = furi_get_tick();
    if(now - mac.last_draw > MAC_RESTART_TICKS) mac.anim_start = now;
    mac.last_draw = now;
    uint32_t frame = (now - mac.anim_start) / MAC_FRAME_TICKS;
    if(frame < ANIM_FRAMES) {
        int w = WIN_W * (frame + 1) / ANIM_FRAMES;
        int h = WIN_H * (frame + 1) / ANIM_FRAMES;
        rect((MAC_LCD_W - w) / 2, (MAC_LCD_H - h) / 2, w, h);
        schedule(MAC_FRAME_TICKS);
        return;
    }

    const char* name = furi_hal_version_get_device_name_ptr();
    draw_window(name, text_len(name));

    size_t rows = (model->count + GRID_COLS - 1) / GRID_COLS;
    size_t max_scroll = rows > GRID_ROWS ? rows - GRID_ROWS : 0;
    size_t row = model->position / GRID_COLS;
    size_t offset = MIN(model->offset, max_scroll);
    if(offset > row) {
        offset = row;
    } else if(offset + GRID_ROWS <= row) {
        offset = row - GRID_ROWS + 1;
    }
    model->offset = offset;
    draw_items(canvas, model, offset);

    if(now - mac.key_time > HILITE_TICKS) mac.key_dir = 0;
    draw_scrollbar(offset, max_scroll, mac.key_dir);
}

size_t menu_style_unleashed_macintosh_navigate(MenuStyleModel* model, InputKey key) {
    size_t position = model->position;
    size_t count = model->count;
    if(key == InputKeyUp || key == InputKeyDown) {
        mac.key_dir = key == InputKeyUp ? 1 : 2;
        mac.key_time = furi_get_tick();
    }
    switch(key) {
    case InputKeyDown:
        return position + GRID_COLS < count ? position + GRID_COLS : position % GRID_COLS;
    case InputKeyUp:
        if(position >= GRID_COLS) return position - GRID_COLS;
        while(position + GRID_COLS < count) {
            position += GRID_COLS;
        }
        return position;
    default:
        return menu_style_navigate_wrap(model, key);
    }
}


#include <gui/gui.h>
#include <gui/icon_animation_i.h>
#include <gui/icon_i.h>

#define TD_LCD_W 128
#define TD_LCD_H 64

#define RING_SLOTS  5
#define SLOT_FRAMES 30
#define PATH_FRAMES (RING_SLOTS * SLOT_FRAMES)
#define HALF_PATH   (PATH_FRAMES / 2)
#define HALF_STEP   (SLOT_FRAMES / 2)

#define ZOOM_FRAMES 18
#define ZOOM_MIN    100
#define ZOOM_MAX    200
#define ICON_MAX    16

#define STEP_TICKS    320
#define TD_FRAME_TICKS   32
#define TD_RESTART_TICKS 1000

#define TD_LABEL_MAX 24

static const uint8_t path[][2] = {
    {64, 37}, {64, 37}, {64, 37}, {63, 37}, {63, 37}, {62, 37}, {61, 37}, {60, 37}, {59, 37},
    {57, 37}, {55, 37}, {52, 37}, {49, 36}, {46, 35}, {43, 35}, {39, 33}, {36, 32}, {34, 31},
    {32, 30}, {31, 29}, {30, 28}, {29, 27}, {29, 26}, {28, 26}, {28, 26}, {28, 25}, {28, 25},
    {28, 25}, {28, 25}, {28, 25}, {28, 25}, {28, 25}, {28, 25}, {28, 24}, {28, 24}, {28, 24},
    {27, 24}, {27, 23}, {27, 23}, {27, 22}, {28, 22}, {28, 21}, {28, 20}, {29, 18}, {30, 17},
    {32, 16}, {33, 15}, {35, 14}, {37, 13}, {39, 12}, {40, 12}, {41, 11}, {42, 11}, {43, 11},
    {44, 10}, {44, 10}, {45, 10}, {45, 10}, {45, 10}, {45, 10}, {46, 10}, {46, 10}, {46, 10},
    {46, 10}, {46, 10}, {47, 10}, {47, 10}, {48, 9},  {49, 9},  {50, 9},  {51, 9},  {53, 9},
    {55, 8},  {58, 8},  {61, 8},  {64, 8},
};

_Static_assert(COUNT_OF(path) == HALF_PATH + 1, "path table must cover half a turn");

static struct {
    uint8_t* fb;
    bool flipped;
    uint32_t anim_start;
    uint32_t last_draw;
    FuriTimer* timer;
    Gui* gui;
    ViewPort* poke;
    size_t position;
    int32_t dir;
} ring;

static inline __attribute__((always_inline)) uint8_t* cell(int x, int y, uint8_t* mask) {
    if(ring.flipped) {
        x = TD_LCD_W - 1 - x;
        y = TD_LCD_H - 1 - y;
    }
    *mask = 1 << (y & 7);
    return &ring.fb[(y >> 3) * TD_LCD_W + x];
}

static inline __attribute__((always_inline)) void
    draw_icon(Canvas* canvas, IconAnimation* icon, int cx, int cy, int percent) {
    int sw = icon->icon->width;
    int sh = icon->icon->height;
    int x = cx - sw / 2;
    int y = cy - sh / 2;
    canvas_draw_icon_animation(canvas, x, y, icon);
    if(percent <= ZOOM_MIN || sw > ICON_MAX || sh > ICON_MAX) return;

    uint8_t mask;
    uint32_t rows[ICON_MAX];
    for(int r = 0; r < sh; r++) {
        uint32_t bits = 0;
        for(int c = 0; c < sw; c++) {
            if((unsigned)(x + c) >= TD_LCD_W || (unsigned)(y + r) >= TD_LCD_H) continue;
            uint8_t* p = cell(x + c, y + r, &mask);
            if(*p & mask) bits |= 1u << c;
            *p &= ~mask;
        }
        rows[r] = bits;
    }

    int dw = sw * percent / 100;
    int dh = sh * percent / 100;
    x = cx - dw / 2;
    y = cy - dh / 2;
    for(int r = 0; r < dh; r++) {
        uint32_t bits = rows[r * sh / dh];
        int py = y + r;
        if((unsigned)py >= TD_LCD_H) continue;
        for(int c = 0; c < dw; c++) {
            int px = x + c;
            if((unsigned)px >= TD_LCD_W) continue;
            if(bits & (1u << (c * sw / dw))) {
                uint8_t* p = cell(px, py, &mask);
                *p |= mask;
            }
        }
    }
}

static void poke(void* context) {
    UNUSED(context);
    if(!ring.poke) {
        ring.gui = furi_record_open(RECORD_GUI);
        ring.poke = view_port_alloc();
        view_port_enabled_set(ring.poke, false);
        gui_add_view_port(ring.gui, ring.poke, GuiLayerDesktop);
    }
    gui_view_port_send_to_front(ring.gui, ring.poke);
}

void menu_style_unleashed_3d_draw(Canvas* canvas, MenuStyleModel* model) {
    ring.fb = canvas_get_buffer(canvas);
    ring.flipped = canvas_get_orientation(canvas) == CanvasOrientationHorizontalFlip;

    uint32_t now = furi_get_tick();
    uint32_t step = STEP_TICKS;
    if(now - ring.last_draw > TD_RESTART_TICKS) {
        ring.position = model->position;
        ring.anim_start = now - step;
    } else if(model->position != ring.position) {
        ring.position = model->position;
        ring.anim_start = now;
    }
    ring.last_draw = now;

    uint32_t elapsed = now - ring.anim_start;
    int32_t phase = 0;
    if(elapsed < step) {
        phase = ring.dir * (int32_t)(SLOT_FRAMES * (step - elapsed) / step);
        if(!ring.timer) {
            ring.timer = furi_timer_alloc(poke, FuriTimerTypeOnce, NULL);
        }
        furi_timer_start(ring.timer, TD_FRAME_TICKS);
    }

    int count = model->count;
    int slots = MIN(count, RING_SLOTS);
    for(int d = -(slots / 2); d < slots - slots / 2; d++) {
        int frame = (PATH_FRAMES - SLOT_FRAMES * d - phase) % PATH_FRAMES;
        int dist = frame < HALF_PATH ? frame : PATH_FRAMES - frame;
        int mirror = frame > HALF_PATH;
        const uint8_t* point = path[mirror ? PATH_FRAMES - frame : frame];
        int percent = ZOOM_MIN;
        if(dist < ZOOM_FRAMES) {
            percent += (ZOOM_MAX - ZOOM_MIN) * (ZOOM_FRAMES - dist) / ZOOM_FRAMES;
        }
        draw_icon(
            canvas,
            model->items[((int)model->position + count + d) % count].icon,
            mirror ? TD_LCD_W - point[0] : point[0],
            point[1],
            percent);
    }

    uint32_t away = phase < 0 ? -phase : phase;
    int index = (int)model->position;
    if(away > HALF_STEP) {
        index = (index + count - ring.dir) % count;
        away -= HALF_STEP;
    } else {
        away = HALF_STEP - away;
    }
    const char* label = model->items[index].label;
    size_t len = 0;
    while(label[len])
        len++;
    len = len * away / HALF_STEP;
    if(len > (size_t)(TD_LABEL_MAX - 1)) len = TD_LABEL_MAX - 1;
    char text[TD_LABEL_MAX];
    for(size_t i = 0; i < len; i++)
        text[i] = label[i];
    text[len] = '\0';
    canvas_draw_str_aligned(canvas, TD_LCD_W / 2, TD_LCD_H - 1, AlignCenter, AlignBottom, text);
}

size_t menu_style_unleashed_3d_navigate(MenuStyleModel* model, InputKey key) {
    bool back = key == InputKeyUp || key == InputKeyLeft;
    ring.dir = back ? -1 : 1;
    if(back) return model->position ? model->position - 1 : model->count - 1;
    return (model->position + 1) % model->count;
}


