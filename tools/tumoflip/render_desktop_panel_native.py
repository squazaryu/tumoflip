"""Render actual local Panel C, repository U8g2/fonts/icons, synthetic status only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from tools.tumoflip.render_weather_native import ROOT, SUPPORT, MODELS, function

SOURCE = ROOT / "applications/services/desktop/views/desktop_view_panel.c"

DRIVER = (ROOT / "tools/tumoflip/fixtures/panel_dashboard_render.c").read_text()


def settings_chunks(elements):
    """Actual list renderer; controlled display fixtures from production labels."""
    scene = (ROOT / "applications/settings/desktop_settings/scenes/desktop_settings_scene_start.c").read_text()
    labels = [re.search(r'variable_item_list,\s*"([^"]+)",\s*2,\s*' + callback, scene)[1]
              for callback in ("desktop_settings_scene_start_mode_changed",
                               "desktop_settings_scene_start_shortcut_set_changed",
                               "desktop_settings_scene_start_panel_motion_changed")]
    labels.append(re.search(r'variable_item_list,\s*"([^"]+)",\s*DESKTOP_PANEL_CYCLE_COUNT,', scene)[1])
    model = MODELS[:MODELS.index("typedef struct {FuriString* label;size_t index;")]
    chunks = [model]
    for signature in ("void elements_scrollbar_pos(", "void elements_scrollbar(",
                      "void elements_slightly_rounded_box(", "void elements_slightly_rounded_frame(",
                      "void elements_string_fit_width(", "void elements_scrollable_text_line_str(",
                      "static size_t\n    elements_get_max_chars_to_fit(",
                      "void elements_multiline_text_aligned("):
        chunks.append(function(elements, signature))
    source = (ROOT / "applications/services/gui/modules/variable_item_list.c").read_text()
    chunks.append(function(source, "static void variable_item_list_draw_callback("))
    chunks.append(re.search(r'static const char\* const desktop_cycle_text\[\].*?;', scene, re.DOTALL)[0])
    chunks.append(r'''
static void save(Canvas*,const char*,const char*);
static void panel_choices(Canvas*c,const char*dir,const char*name,const char**labels,
                          const char**values,const uint8_t*indices,const uint8_t*counts,
                          unsigned n,unsigned selected,unsigned window){
 VariableItemListModel m={0};VariableItemArray_init(m.items);m.position=selected;m.window_position=window;
 for(unsigned i=0;i<n;i++){
  VariableItem item={.label=labels[i],.current_value_index=indices[i],
                    .current_value_text=furi_string_alloc_set(values[i]),.values_count=counts[i]};
  VariableItemArray_push_back(m.items,item);
 }
 layout_frame=name;canvas_set_color(c,ColorBlack);minimum_text_y=0;bounds_check=true;
 variable_item_list_draw_callback(c,&m);save(c,dir,name);minimum_text_y=20;
 for(unsigned i=0;i<n;i++)furi_string_free(VariableItemArray_get(m.items,i)->current_value_text);
 VariableItemArray_clear(m.items);
}
static void render_panel_settings(Canvas*c,const char*dir){
 const char* labels[]={"PIN Setup",LABELS};
 const char* classic[]={"","Classic","Classic","On","Off"};
 const char* panel[]={"","Panel","Panel","On","Off"};
 const char* no_motion[]={"","Panel","Panel","Off","Off"};
 const uint8_t counts[]={1,2,2,2,6},classic_index[]={0,0,0,1,0},panel_index[]={0,1,1,1,0},off_index[]={0,1,1,0,0};
 panel_choices(c,dir,"12-settings-classic",labels,classic,classic_index,counts,5,1,0);
 panel_choices(c,dir,"13-settings-panel",labels,panel,panel_index,counts,5,1,0);
 panel_choices(c,dir,"14-settings-motion-off",labels,no_motion,off_index,counts,5,3,0);
 for(unsigned i=0;i<COUNT_OF(desktop_cycle_text);i++){
  char name[32];snprintf(name,sizeof(name),"60-settings-cycle-%u",i);
  const char* values[]={"","Panel","Panel","On",desktop_cycle_text[i]};
  const uint8_t indices[]={0,1,1,1,i};
  panel_choices(c,dir,name,labels,values,indices,counts,5,4,1);
 }
 const char* held[]={"Left short","Left hold","Right short","Right hold","OK hold"};
 const char* values[]={"Prev","","Next","",""};const uint8_t one[]={1,1,1,1,1},zero[]={0,0,0,0,0};
 panel_choices(c,dir,"15-settings-held",held,values,zero,one,5,1,0);
 panel_choices(c,dir,"16-settings-held-bottom",held,values,zero,one,5,4,1);
}
'''.replace("LABELS", ",".join(json.dumps(label) for label in labels)))
    return chunks


def lock_chunks(elements):
    source = (ROOT / "applications/services/desktop/views/desktop_view_locked.c").read_text()
    start = source.index("typedef enum {")
    end = source.index("} DesktopViewLockedModel;") + len("} DesktopViewLockedModel;")
    constants = [re.search(r"^#define " + name + r"\s+[^\n]+", source, re.MULTILINE)[0]
                 for name in ("DOOR_L_FINAL_POS", "DOOR_R_FINAL_POS")]
    chunks = [source[start:end], "\n".join(constants) + "\n#define STATUS_BAR_Y_SHIFT 13"]
    for signature in ("void elements_frame(", "void elements_bold_rounded_frame(",
                      "void elements_multiline_text(", "void elements_multiline_text_framed("):
        chunks.append(function(elements, signature))
    chunks.append(function(source, "static void desktop_view_locked_doors_draw("))
    chunks.append(function(source, "static void desktop_view_locked_draw("))
    return chunks


def quick_chunks(elements):
    """Unmodified production quick-menu renderer; only its model is synthetic."""
    source = (ROOT / "applications/services/desktop/views/desktop_view_quick_settings.c").read_text()
    header = (ROOT / "applications/services/desktop/views/desktop_view_quick_settings.h").read_text()
    model = re.search(r'typedef struct \{\s*uint8_t idx;.*?} DesktopQuickSettingsViewModel;', header, re.DOTALL)[0]
    prefix = re.sub(r'^#include .*\n', '', source[:source.index('static uint8_t desktop_quick_settings_level_from_value')], flags=re.MULTILINE)
    return [model, prefix, '#define DESKTOP_QUICK_SETTINGS_LEVELS 21',
            function(elements, 'void elements_progress_bar_with_text('),
            function(source, 'static float desktop_quick_settings_value_from_level('),
            function(source, 'static void desktop_quick_settings_draw_callback(')]


def info_chunks():
    """Real diagnostic strings and Popup draw callback with read-only fake status."""
    source = (ROOT / 'applications/services/desktop/scenes/desktop_scene_quick_settings.c').read_text()
    popup = (ROOT / 'applications/services/gui/modules/popup.c').read_text()
    journal = (ROOT / 'lib/tumoflip_crash_journal/crash_journal.h').read_text()
    kind = re.search(r'typedef enum \{.*?} TumoflipCrashKind;', journal, re.DOTALL)[0]
    models = popup[popup.index('typedef struct {'):popup.index('static FuriString* popup_fit_text')]
    adapter = r'''
typedef struct { PopupModel model; } Popup;
typedef struct {
 Popup* popup; DesktopSettings settings; char panel_info_text[64];
 void* scene_manager; void* view_dispatcher;
} Desktop;
typedef struct {TumoflipCrashKind kind;uint32_t commit;} TumoflipCrashReport;
static bool diag_valid;
static TumoflipCrashKind diag_kind;
static uint32_t diag_commit;
static uint16_t diag_holds;
#define DESKTOP_QUICK_SETTINGS_INFO 2
enum {DesktopSceneQuickSettings,DesktopViewIdPopup};
static bool tumoflip_crash_journal_read(TumoflipCrashReport*r){r->kind=diag_kind;r->commit=diag_commit;return diag_valid;}
static uint16_t furi_hal_power_insomnia_level(void){return diag_holds;}
static void desktop_scene_quick_settings_save(Desktop*d){assert(d);}
static void scene_manager_set_scene_state(void*m,unsigned scene,unsigned state){(void)m;assert(scene==DesktopSceneQuickSettings&&state==DESKTOP_QUICK_SETTINGS_INFO);}
static void view_dispatcher_switch_to_view(void*d,unsigned view){(void)d;assert(view==DesktopViewIdPopup);}
static void popup_reset(Popup*p){memset(&p->model,0,sizeof(p->model));}
static void popup_disable_timeout(Popup*p){assert(p);}
static void popup_set_header(Popup*p,const char*t,uint8_t x,uint8_t y,Align h,Align v){p->model.header=(TextElement){t,x,y,h,v};}
static void popup_set_text(Popup*p,const char*t,uint8_t x,uint8_t y,Align h,Align v){p->model.text=(TextElement){t,x,y,h,v};}
static void popup_set_icon(Popup*p,uint8_t x,uint8_t y,const Icon*i){p->model.icon=(IconElement){x,y,i};}
static FuriString* popup_fit_text(Canvas*c,const char*t,uint8_t w){(void)c;(void)t;(void)w;assert(!"unexpected text fitting");return NULL;}
'''
    names = (ROOT / 'furi/core/crash_journal.c').read_text()
    return [kind, models, adapter, function(names, 'const char* tumoflip_crash_journal_kind_name('),
            function(source, 'static void desktop_scene_quick_settings_info('),
            function(popup, 'static void popup_view_draw_callback(')]


def build_source():
    support = SUPPORT.replace(
        "int offset_x,offset_y;", "int offset_x,offset_y;size_t width,height;"
    ).replace("return 128;", "return c->width;").replace("return 64;", "return c->height;")
    support = support.replace("x,y,i->width", "x+c->offset_x,y+c->offset_y,i->width")
    support = support.replace("#ifndef __APPLE__", "#if 1 /* portable host strlcpy */")
    support = support.replace("static void canvas_draw_icon(",
                              "static void host_record_icon(int,int,size_t,size_t);\nstatic void canvas_draw_icon(")
    support = support.replace("{u8g2_DrawXBMP(&c->fb,",
                              "{host_record_icon(x+c->offset_x,y+c->offset_y,i->width,i->height);u8g2_DrawXBMP(&c->fb,")
    chunks = [support, r'''
static unsigned critical_depth,text_calls;
static bool bounds_check;
static int minimum_text_y=20;
static FILE* layout_trace;
static const char* layout_frame;
#define FURI_CRITICAL_ENTER() ++critical_depth
#define FURI_CRITICAL_EXIT() --critical_depth
static size_t icon_get_width(const Icon*i){return i->width;}
static size_t icon_get_height(const Icon*i){return i->height;}
static void host_record_icon(int x,int y,size_t w,size_t h){
 if(layout_trace&&layout_frame)fprintf(layout_trace,"I\t%s\t%d\t%d\t%zu\t%zu\t0\n",layout_frame,x,y,w,h);
}
static void host_draw_utf8(u8g2_t*fb,int x,int y,const char*s){
 assert(!critical_depth);text_calls++;
 if(bounds_check){assert(x>=0&&x+u8g2_GetUTF8Width(fb,s)<=128);assert(y>=minimum_text_y&&y<=61);}
 if(layout_trace&&layout_frame){
  int font=fb->font==u8g2_font_helvB08_tr?FontPrimary:fb->font==u8g2_font_5x7_tr?FontBatteryPercent:FontSecondary;
  fprintf(layout_trace,"T\t%s\t%d\t%d\t%u\t%d\t",layout_frame,x,y,u8g2_GetUTF8Width(fb,s),font);
  for(const unsigned char*p=(const unsigned char*)s;*p;p++)fprintf(layout_trace,"%02x",*p);
  fputc('\n',layout_trace);
 }
 u8g2_DrawUTF8(fb,x,y,s);
}
''', '#include "' + str(ROOT / "applications/services/desktop/desktop_panel_i.h") + '"']
    canvas = (ROOT / "applications/services/gui/canvas.c").read_text()
    chunks.append(canvas[canvas.index("const CanvasFontParameters canvas_font_params"):canvas.index("Canvas* canvas_init")])
    for signature in ("void canvas_clear(", "void canvas_frame_set(", "void canvas_set_color(",
                      "void canvas_set_font(", "void canvas_invert_color(",
                      "void canvas_draw_str(", "void canvas_draw_str_aligned(",
                      "uint16_t canvas_string_width(", "void canvas_draw_box(",
                      "void canvas_draw_rframe(", "void canvas_draw_line(", "void canvas_draw_rbox(",
                      "void canvas_draw_dot(", "void canvas_draw_glyph(", "size_t canvas_glyph_width(",
                      "const CanvasFontParameters* canvas_get_font_params(", "void canvas_draw_frame("):
        body = function(canvas, signature).replace("u8g2_DrawUTF8", "host_draw_utf8")
        if signature == "void canvas_draw_rframe(":
            body = body.replace("furi_check(canvas);", 'furi_check(canvas);\n    if(layout_trace&&layout_frame)fprintf(layout_trace,"R\\t%s\\t%d\\t%d\\t%zu\\t%zu\\t%zu\\n",layout_frame,x,y,width,height,radius);', 1)
        chunks.append(body)
    elements = (ROOT / "applications/services/gui/elements.c").read_text()
    chunks.append(function(elements, "void elements_button_center("))
    chunks.extend(settings_chunks(elements))
    chunks.extend(lock_chunks(elements))
    chunks.extend(quick_chunks(elements))
    chunks.extend(info_chunks())
    if SOURCE.exists():
        draw = re.sub(r"^#include .*\n", "", SOURCE.read_text(), flags=re.MULTILINE)
        chunks.append(f'\n#line 1 "{SOURCE}"\n' + draw)
    else:
        chunks.append("extern void desktop_panel_draw(Canvas*,void*);")
    chunks.append(DRIVER)
    assets = []
    for symbol in sorted(set(re.findall(r"\b[IA]_[A-Za-z0-9_]+", "\n".join(chunks)))):
        from PIL import Image
        candidates = list((ROOT / "assets/icons").rglob(symbol[2:] + ".png"))
        if not candidates:
            candidates = list((ROOT / "assets/icons").rglob(symbol[2:] + "/frame_01.png"))
        if not candidates:
            raise RuntimeError("Missing stock icon: " + symbol)
        im = Image.open(candidates[0]).convert("1")
        width, height = im.size
        data = [sum(1 << bit for bit in range(8)
                    if xb * 8 + bit < width and im.getpixel((xb * 8 + bit, y)) == 0)
                for y in range(height) for xb in range((width + 7) // 8)]
        assets += [f"static const uint8_t {symbol}_data[]={{" + ",".join(map(str, data)) + "};",
                   f"static const Icon {symbol}={{{width},{height},{symbol}_data}};"]
    chunks.insert(1, "\n".join(assets))
    return "\n".join(chunks)


def render(output):
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    source = build_source()
    with tempfile.TemporaryDirectory(prefix="local-panel-render-") as directory:
        work = Path(directory)
        (work / "render.c").write_text(source)
        u8g2 = sorted(p for p in (ROOT / "lib/u8g2").glob("*.c") if p.name != "u8g2_glue.c")
        gc = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        flags = ["-fprofile-instr-generate", "-fcoverage-mapping"] if os.environ.get("TUMO_PANEL_RENDER_COVERAGE") else []
        subprocess.run(["cc", "-std=c11", "-O1", "-g", "-Wno-unused-function", "-Wno-unused-parameter",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-ffunction-sections",
                        *flags, gc, "-I", str(ROOT / "lib/u8g2"), "-I", str(ROOT / "lib/mlib"),
                        str(work / "render.c"), *map(str, u8g2), "-lm", "-o", str(work / "render")],
                       check=True, capture_output=True, text=True)
        subprocess.run([str(work / "render"), str(output)], check=True, capture_output=True, text=True,
                       env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0" if sys.platform == "darwin" else "detect_leaks=1",
                            "LLVM_PROFILE_FILE": str(work / "render.profraw")})
        if flags:
            profile = work / "render.profdata"
            subprocess.run(["xcrun", "llvm-profdata", "merge", "-sparse", str(work / "render.profraw"),
                            "-o", str(profile)], check=True, capture_output=True)
            result = subprocess.check_output(["xcrun", "llvm-cov", "export", str(work / "render"),
                                              "-instr-profile=" + str(profile)], text=True)
            (output / "coverage.json").write_text(result)
    paths = sorted(output.glob("*.pgm"))
    from PIL import Image, ImageDraw
    sheet = Image.new("RGB", (3 * 536, ((len(paths) + 2) // 3) * 294), "#e8e8e8")
    draw = ImageDraw.Draw(sheet)
    for index, path in enumerate(paths):
        x, y = index % 3 * 536 + 12, index // 3 * 294 + 26
        im = Image.open(path)
        sheet.paste(im.resize((512, 256), Image.Resampling.NEAREST), (x, y))
        im.resize((768, 384), Image.Resampling.NEAREST).save(path.with_suffix(".png"))
        draw.text((x, y - 20), path.stem, fill="black")
    sheet.save(output / "all-screens.png")
    for filename, selected in (
        ("overview.png", ("01-status", "24-energy-discharging", "31-storage-ready",
                          "53-quick-sleep", "04-idle-off", "07-last-fault")),
        ("navigation-overview.png", ("01-status", "24-energy-discharging", "31-storage-ready",
                                    "60-settings-cycle-0", "60-settings-cycle-2", "53-quick-sleep")),
        ("metrics-overview.png", ("24-energy-discharging", "25-energy-charging", "28-energy-gauge-error",
                                  "31-storage-ready", "32-storage-low", "36-storage-off")),
    ):
        overview = Image.new("RGB", (3 * 536, 2 * 294), "#e8e8e8")
        title = ImageDraw.Draw(overview)
        for index, name in enumerate(selected):
            x, y = index % 3 * 536 + 12, index // 3 * 294 + 26
            overview.paste(Image.open(output / (name + ".pgm")).resize((512, 256), Image.Resampling.NEAREST), (x, y))
            title.text((x, y - 20), name, fill="black")
        overview.save(output / filename)
    (output / "evidence.json").write_text(json.dumps({
        "renderer": "actual C + repository fonts/stock PNG assets", "sanitizers": ["address", "undefined"],
        "hardware_tested": False, "generated_c_sha256": hashlib.sha256(source.encode()).hexdigest(),
        "frames": {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in paths},
    }, indent=2) + "\n")
    return paths


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    print(render(parser.parse_args().output))
