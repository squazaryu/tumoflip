/* Synthetic host fixtures; no services, device data, timers or hardware IO. */
static void save(Canvas* c, const char* dir, const char* name) {
    char path[2048];
    snprintf(path, sizeof(path), "%s/%s.pgm", dir, name);
    FILE* file = fopen(path, "wb");
    assert(file);
    fprintf(file, "P5\n128 64\n255\n");
    for(unsigned y = 0; y < 64; y++) {
        for(unsigned x = 0; x < 128; x++) {
            uint8_t pixel = (c->fb.tile_buf_ptr[(y / 8) * 128 + x] >> (y % 8) & 1) ? 0 : 255;
            assert(fwrite(&pixel, 1, 1, file) == 1);
        }
    }
    assert(!fclose(file));
}

static void render(Canvas* c, DesktopPanelModel* model, const char* dir, const char* name) {
    layout_frame = name;
    minimum_text_y = 20;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    bounds_check = model->offset == 0;
    desktop_panel_draw(c, model);
    assert(c->offset_x == 0 && c->offset_y == 0);
    assert(c->width == 128 && c->height == 64);
    save(c, dir, name);
}

static void render_locked(
    Canvas* c,
    DesktopPanelModel* model,
    const char* dir,
    const char* name,
    bool pin,
    DesktopViewLockedState state) {
    layout_frame = name;
    canvas_set_color(c, ColorBlack);
    bounds_check = true;
    desktop_panel_draw(c, model);
    DesktopViewLockedModel lock = {.pin_locked = pin, .view_state = state};
    desktop_view_locked_draw(c, &lock);
    save(c, dir, name);
}

static void
    render_quick(Canvas* c, const char* dir, const char* name, uint8_t index, bool editing) {
    DesktopQuickSettingsViewModel model = {
        .idx = index, .brightness = 20, .volume = 10, .vibro = true, .editing = editing};
    layout_frame = name;
    minimum_text_y = 20;
    bounds_check = true;
    canvas_clear(c);
    desktop_quick_settings_draw_callback(c, &model);
    save(c, dir, name);
}

static void render_info(
    Canvas* c,
    const char* dir,
    const char* name,
    bool fault,
    bool valid,
    uint32_t lock_ms,
    uint16_t holds,
    TumoflipCrashKind kind,
    uint32_t commit) {
    Popup popup = {0};
    Desktop desktop = {.popup = &popup, .settings.auto_lock_delay_ms = lock_ms};
    diag_valid = valid;
    diag_kind = kind;
    diag_commit = commit;
    diag_holds = holds;
    desktop_scene_quick_settings_info(&desktop, fault);
    layout_frame = name;
    minimum_text_y = 13;
    bounds_check = true;
    popup_view_draw_callback(c, &popup.model);
    save(c, dir, name);
    minimum_text_y = 20;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    Canvas c = {.width = 128, .height = 64};
    static uint8_t buffer[1024];
    char trace_path[2048];
    snprintf(trace_path, sizeof(trace_path), "%s/layout.tsv", argv[1]);
    layout_trace = fopen(trace_path, "w");
    assert(layout_trace);
    static const u8x8_display_info_t info = {
        .tile_width = 16, .tile_height = 8, .pixel_width = 128, .pixel_height = 64};
    c.fb.u8x8.display_info = &info;
    u8g2_SetupBuffer(&c.fb, buffer, 8, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    DesktopPanelModel model = {
        .active = true, .snapshot = {.heap_kb = 135, .sd_state = 2, .bt_on = true}};
    render(&c, &model, argv[1], "01-status");
    model.snapshot.sd_state = 1;
    model.snapshot.bt_on = false;
    model.snapshot.heap_kb = 0;
    render(&c, &model, argv[1], "02-status-no-card");
    model.snapshot.sd_state = 255;
    model.snapshot.heap_kb = UINT16_MAX;
    render(&c, &model, argv[1], "03-status-unknown");
    render_info(&c, argv[1], "04-idle-off", false, false, 0, 0, TumoflipCrashKindNone, 0);
    render_info(
        &c, argv[1], "05-idle-max", false, false, UINT32_MAX, UINT16_MAX, TumoflipCrashKindNone, 0);
    render_info(&c, argv[1], "06-fault-unavailable", true, false, 0, 0, TumoflipCrashKindNone, 0);
    render_info(
        &c, argv[1], "07-last-fault", true, true, 0, 0, TumoflipCrashKindOutOfMemory, 0x85F6E39D);
    render_info(
        &c, argv[1], "08-fault-long", true, true, 0, 0, TumoflipCrashKindNullPointer, UINT32_MAX);
    model.page = 255;
    model.snapshot.sd_state = 2;
    render(&c, &model, argv[1], "09-invalid-page");
    model.page = DesktopPanelPageEnergy;
    model.snapshot.energy =
        (DesktopPanelEnergy){.sampled = true, .charge = 72, .health = 93, .current_ma = -34};
    for(int i = 0; i < 5; i++) {
        char name[32];
        snprintf(name, sizeof(name), "10-slide-%d", i);
        model.offset = desktop_panel_offset(0, i * 40, 1, true);
        render(&c, &model, argv[1], name);
    }
    model.page = DesktopPanelPageStatus;
    for(int i = 0; i < 5; i++) {
        char name[32];
        snprintf(name, sizeof(name), "11-slide-left-%d", i);
        model.offset = desktop_panel_offset(0, i * 40, -1, true);
        render(&c, &model, argv[1], name);
    }
    model = (DesktopPanelModel){
        .active = true,
        .snapshot = {
            .heap_kb = 135,
            .sd_state = 2,
            .bt_on = true,
            .energy = {.sampled = true, .charge = 72, .health = 93, .current_ma = -34},
            .space = {.valid = true, .total_mib = 32768, .free_mib = 24576}}};
    render_locked(&c, &model, argv[1], "17-locked-status", false, DesktopViewLockedStateLocked);
    model.page = DesktopPanelPageEnergy;
    render_locked(&c, &model, argv[1], "18-locked-energy", false, DesktopViewLockedStateLocked);
    model.page = DesktopPanelPageStorage;
    render_locked(&c, &model, argv[1], "19-locked-storage", false, DesktopViewLockedStateLocked);
    model.page = DesktopPanelPageStatus;
    render_locked(&c, &model, argv[1], "20-locked-status-pin", true, DesktopViewLockedStateLocked);
    render_locked(
        &c, &model, argv[1], "21-locked-hint", false, DesktopViewLockedStateLockedHintShown);
    model = (DesktopPanelModel){.page = DesktopPanelPageEnergy, .active = true};
    render(&c, &model, argv[1], "22-energy-unknown");
    model.page = DesktopPanelPageStorage;
    render(&c, &model, argv[1], "23-storage-unknown");
    model.page = DesktopPanelPageEnergy;
    model.snapshot.energy =
        (DesktopPanelEnergy){.sampled = true, .charge = 72, .health = 93, .current_ma = -34};
    render(&c, &model, argv[1], "24-energy-discharging");
    model.snapshot.energy.charging = true;
    model.snapshot.energy.current_ma = 150;
    render(&c, &model, argv[1], "25-energy-charging");
    model.snapshot.energy = (DesktopPanelEnergy){.sampled = true, .charge = 100, .health = 100};
    render(&c, &model, argv[1], "26-energy-full");
    model.snapshot.energy = (DesktopPanelEnergy){.sampled = true};
    render(&c, &model, argv[1], "27-energy-zero-valid");
    model.snapshot.energy = (DesktopPanelEnergy){
        .sampled = true, .charge = 255, .health = 255, .current_ma = INT16_MIN, .charging = true};
    render(&c, &model, argv[1], "28-energy-gauge-error");
    model.snapshot.energy =
        (DesktopPanelEnergy){.sampled = true, .health = 100, .current_ma = -32767};
    render(&c, &model, argv[1], "29-energy-min-current");
    model.snapshot.energy.current_ma = 32767;
    render(&c, &model, argv[1], "30-energy-max-current");
    model.page = DesktopPanelPageStorage;
    model.snapshot.sd_state = 2;
    model.snapshot.space =
        (StoragePanelSpace){.valid = true, .total_mib = 32768, .free_mib = 24576};
    render(&c, &model, argv[1], "31-storage-ready");
    model.snapshot.space.free_mib = 320;
    render(&c, &model, argv[1], "32-storage-low");
    model.snapshot.space.free_mib = 0;
    render(&c, &model, argv[1], "33-storage-full");
    model.snapshot.space = (StoragePanelSpace){.valid = true, .total_mib = 1000, .free_mib = 500};
    render(&c, &model, argv[1], "34-storage-mib");
    model.snapshot.space.total_mib = model.snapshot.space.free_mib = UINT32_MAX;
    render(&c, &model, argv[1], "35-storage-max");
    model.snapshot.space = (StoragePanelSpace){0};
    model.snapshot.sd_state = 1;
    render(&c, &model, argv[1], "36-storage-off");
    model.snapshot.sd_state = 0;
    render(&c, &model, argv[1], "37-storage-error");
    model.snapshot.sd_state = 2;
    render(&c, &model, argv[1], "38-storage-pending");
    model.page = DesktopPanelPageEnergy;
    model.snapshot.energy =
        (DesktopPanelEnergy){.sampled = true, .charge = 72, .health = 93, .current_ma = -34};
    render_locked(&c, &model, argv[1], "39-locked-energy", false, DesktopViewLockedStateLocked);
    render_locked(
        &c, &model, argv[1], "40-locked-energy-hint", true, DesktopViewLockedStateLockedHintShown);
    model.page = DesktopPanelPageStorage;
    model.snapshot.space = (StoragePanelSpace){.valid = true, .total_mib = 32768, .free_mib = 320};
    render_locked(&c, &model, argv[1], "41-locked-storage", true, DesktopViewLockedStateLocked);
    model.page = DesktopPanelPageEnergy;
    model.offset = 56;
    render(&c, &model, argv[1], "42-energy-slide");
    model.page = DesktopPanelPageStorage;
    model.offset = -56;
    render(&c, &model, argv[1], "43-storage-slide");
    bounds_check = false;
    layout_frame = NULL;
    c.offset_x = 3;
    c.offset_y = 2;
    c.width = 120;
    c.height = 60;
    model.active = false;
    model.offset = 112;
    desktop_panel_draw(&c, &model);
    assert(c.offset_x == 3 && c.offset_y == 2 && c.width == 120 && c.height == 60);
    c.offset_x = c.offset_y = 0;
    c.width = 128;
    c.height = 64;
    render_panel_settings(&c, argv[1]);
    render_quick(&c, argv[1], "50-quick-brightness", 0, false);
    render_quick(&c, argv[1], "51-quick-volume", 1, false);
    render_quick(&c, argv[1], "52-quick-vibro", 2, false);
    render_quick(&c, argv[1], "53-quick-sleep", 3, false);
    render_quick(&c, argv[1], "54-quick-fault", 4, false);
    render_quick(&c, argv[1], "55-quick-brightness-edit", 0, true);
    for(unsigned kind = 1; kind <= 8; kind++) {
        char name[32];
        snprintf(name, sizeof(name), "70-fault-kind-%u", kind);
        render_info(&c, argv[1], name, true, true, 0, 0, kind, UINT32_MAX);
    }
    model = (DesktopPanelModel){
        .active = true,
        .page = DesktopPanelPageTime,
        .layout = desktop_panel_layout_default(),
        .snapshot.clock = {.year = 2026, .month = 12, .day = 1, .hour = 23, .minute = 9}};
    assert(desktop_panel_layout_set(&model.layout, DesktopPanelPageTime, 4));
    render(&c, &model, argv[1], "80-clock-24");
    model.snapshot.clock.hour = 0;
    model.snapshot.clock.format = 1;
    render(&c, &model, argv[1], "81-clock-am");
    model.snapshot.clock.hour = 12;
    render(&c, &model, argv[1], "82-clock-noon");
    model.snapshot.clock.hour = model.snapshot.clock.minute = 0;
    model.snapshot.clock.format = 4;
    render(&c, &model, argv[1], "83-clock-ymd");
    model.snapshot.clock = (DesktopPanelClock){.year = 2025, .month = 2, .day = 29};
    render(&c, &model, argv[1], "84-clock-invalid");
    model.snapshot.clock = (DesktopPanelClock){0};
    render(&c, &model, argv[1], "85-clock-unknown");
    model.snapshot.clock = (DesktopPanelClock){
        .year = 2099, .month = 12, .day = 31, .hour = 23, .minute = 59, .format = 5};
    render(&c, &model, argv[1], "86-clock-max");
    model.layout = (DesktopPanelLayout){
        .pages = {DesktopPanelPageTime, DesktopPanelPageStatus, UINT8_MAX, UINT8_MAX},
        .count = 2,
        .start = DesktopPanelPageTime};
    model.page = 0;
    render(&c, &model, argv[1], "87-clock-reordered");
    assert(desktop_panel_layout_set(&model.layout, DesktopPanelPageStatus, 0));
    render(&c, &model, argv[1], "88-clock-only");
    model.layout = desktop_panel_layout_default();
    assert(desktop_panel_layout_set(&model.layout, DesktopPanelPageTime, 4));
    model.page = 3;
    model.snapshot.clock =
        (DesktopPanelClock){.year = 2026, .month = 12, .day = 1, .hour = 23, .minute = 9};
    render_locked(&c, &model, argv[1], "89-locked-clock", true, DesktopViewLockedStateLocked);
    model.offset = 56;
    render(&c, &model, argv[1], "90-clock-slide");
    for(unsigned page = 0; page < DesktopPanelPageCount; ++page) {
        for(unsigned count = 1; count <= DesktopPanelPageCount; ++count) {
            for(unsigned position = 0; position < count; ++position) {
                model = (DesktopPanelModel){
                    .active = true,
                    .page = position,
                    .snapshot =
                        {.heap_kb = 135,
                         .sd_state = 2,
                         .bt_on = true,
                         .energy = {.sampled = true, .charge = 72, .health = 93, .current_ma = -34},
                         .space = {.valid = true, .total_mib = 32768, .free_mib = 24576},
                         .clock = {.year = 2026, .month = 12, .day = 1, .hour = 23, .minute = 9}},
                    .layout = {.pages = {255, 255, 255, 255}, .count = count, .start = page}};
                unsigned other = 0;
                for(unsigned i = 0; i < count; ++i) {
                    if(i == position)
                        model.layout.pages[i] = page;
                    else {
                        if(other == page) ++other;
                        model.layout.pages[i] = other++;
                    }
                }
                assert(desktop_panel_layout_valid(&model.layout));
                char name[48];
                snprintf(name, sizeof(name), "91-asset-%u-%u-%u", page, position + 1, count);
                render(&c, &model, argv[1], name);
            }
        }
    }
    assert(!critical_depth && text_calls > 100);
    assert(!fclose(layout_trace));
    return 0;
}
