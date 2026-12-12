#!/usr/bin/env python3
"""Host-execute the menu draw -> canvas framebuffer-callback metadata contract.

Rendering primitives are fakes: this checks orientation/lifecycle, not LCD pixels.
The production draw callback, both rotated renderers and canvas_commit are used
unchanged. Source guards check that GUI resets before each new viewport; real
GUI scheduling, LCD pixels and RPC protobuf transport need a device pass.
"""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

try:
    from .test_main_menu_layouts import function_definition, menu_style_enum_c, numeric_define
except ImportError:
    from test_main_menu_layouts import function_definition, menu_style_enum_c, numeric_define


ROOT = Path(__file__).resolve().parents[2]


class MenuStreamOrientationTest(unittest.TestCase):
    def test_gui_resets_orientation_before_frame_geometry_and_draw(self) -> None:
        gui = (ROOT / "applications/services/gui/gui.c").read_text()
        for name in ("gui_redraw_fs", "gui_redraw_window", "gui_redraw_desktop"):
            with self.subTest(path=name):
                body = function_definition(gui, name)
                reset = body.index("canvas_set_orientation(")
                frame = body.index("canvas_frame_set(")
                draw = body.index("view_port_draw(")
                self.assertLess(reset, frame)
                self.assertLess(frame, draw)

    def test_fullscreen_draw_is_not_reoriented_before_commit(self) -> None:
        gui = (ROOT / "applications/services/gui/gui.c").read_text()
        redraw = function_definition(gui, "gui_redraw")
        self.assertNotIn("canvas_set_orientation(", redraw)
        self.assertLess(redraw.index("gui_redraw_fs("), redraw.index("canvas_commit("))
        loader = (ROOT / "applications/services/loader/loader_menu.c").read_text()
        self.assertIn("app->gui, ViewDispatcherTypeFullscreen", loader)

    def test_fullscreen_frames_keep_draw_orientation_until_commit(self) -> None:
        menu = (ROOT / "applications/services/gui/modules/menu.c").read_text()
        canvas = (ROOT / "applications/services/gui/canvas.c").read_text()
        functions = "\n\n".join(
            function_definition(menu, name)
            for name in (
                "menu_wrap_position",
                "menu_draw_vertical",
                "menu_draw_wii_vertical",
                "menu_draw_callback",
            )
        ) + "\n" + function_definition(canvas, "canvas_commit")
        production_layouts = (ROOT / "applications/services/gui/modules/menu_unleashed_layouts_i.h").read_text()
        production_layouts = "\n".join(
            line for line in production_layouts.splitlines()
            if not line.startswith(("#pragma", "#include"))
        )
        names = ("MENU_SCREEN_WIDTH", "MENU_SCREEN_HEIGHT", "MENU_UNLEASHED_C64_ROWS",
                 "MENU_UNLEASHED_COMPACT_ROWS", "MENU_UNLEASHED_GRID_COLUMNS",
                 "MENU_UNLEASHED_GRID_ROWS", "MENU_UNLEASHED_MAC_COLUMNS")
        dimensions = "\n".join(f"#define {name} {numeric_define(menu, name)}U" for name in names)
        harness = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    CanvasOrientationHorizontal, CanvasOrientationHorizontalFlip,
    CanvasOrientationVertical, CanvasOrientationVerticalFlip,
} CanvasOrientation;
@MENU_STYLE_ENUM@
enum { FontPrimary, FontSecondary, FontKeyboard, FontBatteryPercent, ColorWhite, ColorBlack,
       AlignCenter, AlignBottom, AlignLeft, AlignRight, AlignTop,
       CanvasDirectionBottomToTop, CanvasDirectionTopToBottom };
typedef struct {
    void (*callback)(uint8_t*, size_t, CanvasOrientation, void*);
    void* context;
} CanvasCallbackPair;
typedef struct {
    int fb;
    void* compress_icon;
    CanvasOrientation orientation;
    CanvasOrientation painted_orientation;
    size_t draw_calls;
    uint8_t buffer[1024];
    CanvasCallbackPair canvas_callback_pair[1];
} Canvas;
typedef struct { size_t width, height; uint8_t pixels[512]; } IconAnimation;
typedef struct { const char* label; IconAnimation* icon; } MenuItem;
typedef struct { MenuItem data[40]; size_t count; } MenuItemArray_t;
typedef struct {
    MenuItemArray_t items;
    size_t position;
    size_t vertical_offset;
    MenuStyle style;
    char label_scratch[128];
} MenuModel;

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))
#define furi_check(x) assert(x)
#define M_EACH(p, array, type) \
    (CanvasCallbackPair* p = (array); p < (array) + 1; ++p)
static size_t MenuItemArray_size(MenuItemArray_t items) { return items.count; }
static MenuItem* MenuItemArray_get(MenuItemArray_t* items, size_t pos) {
    assert(pos < items->count);
    return &items->data[pos];
}
#define MenuItemArray_get(items, pos) MenuItemArray_get(&(items), pos)
static void canvas_set_orientation(Canvas* c, CanvasOrientation o) { c->orientation = o; }
static CanvasOrientation canvas_get_orientation(Canvas* c) { return c->orientation; }
static void canvas_clear(Canvas* c) { c->draw_calls = 0; }
static void canvas_set_font(Canvas* c, int f) { (void)c; (void)f; }
static void canvas_set_color(Canvas* c, int v) { (void)c; (void)v; }
static void paint(Canvas* c) {
    if(c->draw_calls) assert(c->painted_orientation == c->orientation);
    c->painted_orientation = c->orientation;
    c->draw_calls++;
}
static void elements_slightly_rounded_box(Canvas* c, int x, int y, int w, int h) {
    (void)x; (void)y; (void)w; (void)h; paint(c);
}
static void elements_frame(Canvas* c, int x, int y, int w, int h) {
    (void)x; (void)y; (void)w; (void)h; paint(c);
}
static void elements_scrollbar(Canvas* c, size_t pos, size_t count) {
    (void)pos; (void)count; paint(c);
}
static void menu_centered_icon(Canvas* c, MenuItem* item, int x, int y, int w, int h) {
    assert(item); (void)x; (void)y; (void)w; (void)h; paint(c);
}
static const char* menu_compact_name(const char* name) { return name; }
static void menu_draw_fit_label(
    Canvas* c, MenuModel* m, const char* text, int x, int y, int a, int b, size_t width) {
    (void)m; assert(text); (void)x; (void)y; (void)a; (void)b; (void)width; paint(c);
}
static void menu_draw_list(Canvas* c, MenuModel* m) { (void)m; paint(c); }
static void menu_draw_signal_matrix(Canvas* c, MenuModel* m) { (void)m; paint(c); }
static void menu_draw_signal_rail(Canvas* c, MenuModel* m) { (void)m; paint(c); }
static void menu_draw_wii_classic(Canvas* c, MenuModel* m) { (void)m; paint(c); }
static void u8g2_SendBuffer(int* fb) { (void)fb; }
static void canvas_lock(Canvas* c) { (void)c; }
static void canvas_unlock(Canvas* c) { (void)c; }
static uint8_t* canvas_get_buffer(Canvas* c) { return c->buffer; }
static size_t canvas_get_buffer_size(Canvas* c) { return sizeof(c->buffer); }


static void box(Canvas* c, int x, int y, size_t w, size_t h) {
    assert(x >= 0 && y >= 0 && w && h && (size_t)x+w <= 128 && (size_t)y+h <= 64);
    paint(c);
}
#define canvas_draw_box box
#define canvas_draw_frame box
static void canvas_draw_rbox(Canvas* c,int x,int y,size_t w,size_t h,int radius) {
    (void)radius; box(c,x,y,w,h);
}
#define canvas_draw_rframe canvas_draw_rbox
#define elements_bold_rounded_frame box
#define elements_slightly_rounded_frame box
static void canvas_draw_dot(Canvas* c,int x,int y) { box(c,x,y,1,1); }
static void canvas_draw_line(Canvas* c,int x0,int y0,int x1,int y1) {
    assert(x0 >= 0 && x0 < 128 && x1 >= 0 && x1 < 128);
    assert(y0 >= 0 && y0 < 64 && y1 >= 0 && y1 < 64);
    paint(c);
}
static void canvas_draw_str(Canvas* c,int x,int y,const char* s) {
    assert(s && x >= 0 && x < 128 && y >= 0 && y < 64); paint(c);
}
static void canvas_draw_str_aligned(Canvas* c,int x,int y,int a,int b,const char* s) {
    (void)a;(void)b;canvas_draw_str(c,x,y,s);
}
static size_t canvas_string_width(Canvas* c,const char* s) { (void)c;return strlen(s)*4U; }
static void canvas_draw_triangle(Canvas* c,int x,int y,int w,int h,int direction) {
    (void)w;(void)h;(void)direction;box(c,x,y,1,1);
}
static void canvas_draw_xbm(Canvas* c,int x,int y,size_t w,size_t h,const uint8_t* data) {
    assert(data && w <= 32 && h <= 32);
    box(c,x,y,w,h);
}
static size_t icon_animation_get_width(IconAnimation* icon) { return icon->width; }
static size_t icon_animation_get_height(IconAnimation* icon) { return icon->height; }
static uint8_t* icon_animation_get_data(IconAnimation* icon) { return icon->pixels; }
static void compress_icon_decode(void* decoder,uint8_t* pixels,uint8_t** result) {
    (void)decoder;*result=pixels;
}
static const char* furi_hal_version_get_device_name_ptr(void) { return "Test Flipper"; }
static size_t memmgr_get_free_heap(void) { return 32768; }
static void furi_string_printf(char* storage, const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(storage, 128, format, args);
    va_end(args);
}
static const char* furi_string_get_cstr(const char* storage) { return storage; }

static void menu_draw_header(Canvas* c, MenuModel* model) { (void)model;paint(c); }


@FUNCTIONS@

typedef struct { size_t frames; CanvasOrientation orientation; } Receiver;
static void receive(uint8_t* data, size_t size, CanvasOrientation orientation, void* ctx) {
    assert(data && size == 1024);
    Receiver* receiver = ctx;
    receiver->frames++;
    receiver->orientation = orientation;
}
int main(void) {
    Receiver receiver = {0};
    Canvas c = {.canvas_callback_pair = {{.callback = receive, .context = &receiver}}};
    MenuModel model = {0};
    IconAnimation icons[] = {{.width = 14, .height = 14}, {.width = 37, .height = 29}};
    for(size_t i = 0; i < 40; i++) {
        model.items.data[i].label = "Long example item for clipping";
        model.items.data[i].icon = &icons[i % 2];
    }
    for(size_t count = 0; count <= 40; count++) {
        model.items.count = count;
        for(size_t pos = 0; pos < (count ? count : 1); pos++) {
            model.position = pos;
            for(int style = 0; style < MenuStyleCount; style++) {
                model.style = style;
                for(int flipped = 0; flipped < 2; flipped++) {
                    // gui_redraw_fs + view_port_setup_canvas_orientation reset each frame.
                    CanvasOrientation initial = flipped ? CanvasOrientationHorizontalFlip :
                                                          CanvasOrientationHorizontal;
                    canvas_set_orientation(&c, initial);
                    menu_draw_callback(&c, &model);
                    assert(c.draw_calls > 0);
                    size_t previous = receiver.frames;
                    canvas_commit(&c);
                    assert(receiver.frames == previous + 1);
                    CanvasOrientation expected = count &&
                        (style == MenuStyleVertical || style == MenuStyleWiiVertical) ?
                        CanvasOrientationVertical : initial;
                    if(receiver.orientation != expected ||
                       receiver.orientation != c.painted_orientation) {
                        fprintf(stderr, "frame orientation mismatch: style=%d count=%zu "
                                "position=%zu flipped=%d drawn=%d sent=%d expected=%d\n",
                                style, count, pos, flipped, c.painted_orientation,
                                receiver.orientation, expected);
                        return 1;
                    }
                    // Leaving a rotated menu must not rotate the next ordinary viewport.
                    canvas_set_orientation(&c, initial);
                    model.style = MenuStyleList;
                    menu_draw_callback(&c, &model);
                    canvas_commit(&c);
                    assert(receiver.orientation == initial);
                    model.style = style;
                }
            }
        }
    }
    printf("orientation frames checked: %zu\n", receiver.frames);
    return 0;
}
"""
        # Compile the eight real renderers. Low-level Canvas primitives are fakes.
        callback = functions.index("static void menu_draw_callback(")
        functions = (functions[:callback] + "\n" + dimensions + "\n" + production_layouts
                     + "\n" + functions[callback:])
        harness = (harness.replace("@MENU_STYLE_ENUM@", menu_style_enum_c())
                   .replace("@FUNCTIONS@", functions))
        compiler = shutil.which("cc")
        self.assertIsNotNone(compiler, "host C compiler is required")
        with tempfile.TemporaryDirectory(prefix="menu-stream-orientation-") as temp:
            path = Path(temp)
            source = path / "orientation.c"
            binary = path / "orientation"
            source.write_text(harness)
            compiled = subprocess.run(
                [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(binary)],
                capture_output=True,
                text=True,
            )
            self.assertEqual(compiled.returncode, 0, compiled.stdout + compiled.stderr)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
