#include "../subghz_i.h"
#include <gui/elements.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <storage/storage.h>

#define TAG "SubGhzIgnoreList"

#define TMP_PATH      SUBGHZ_IGNORE_LIST_PATH ".tmp"
// Growing a text needs the old and the new buffer, and a full Read has little to spare.
#define KEPT_SIZE_MAX 512

#define ROW_HEIGHT     12
#define ROWS_ON_SCREEN 4
#define ROW_LISTEN_ALL 0
#define ROW_IGNORE_ALL 1
#define ROW_FIRST      2

typedef struct {
    const SubGhzProtocol* protocol;
    bool ignored;
} Row;

typedef struct {
    Row* rows;
    uint8_t count;
    uint8_t cursor;
    uint8_t top;
    bool changed;
} Model;

static View* view = NULL;

// Names in the file that this firmware does not know. Saving the list keeps them
static FuriString* unknown_names = NULL;

static void subghz_ignore_list_draw(Canvas* canvas, void* _model) {
    const Model* model = _model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);

    for(uint8_t i = 0; i < ROWS_ON_SCREEN; i++) {
        const uint8_t index = model->top + i;
        if(index >= model->count) break;
        const Row* row = &model->rows[index];
        const int32_t y = i * ROW_HEIGHT;
        if(index == model->cursor) {
            canvas_draw_rbox(canvas, 0, y, 127, ROW_HEIGHT, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        if(index < ROW_FIRST) {
            canvas_draw_str(
                canvas, 4, y + 9, (index == ROW_LISTEN_ALL) ? "Listen to all" : "Ignore all");
        } else {
            canvas_draw_frame(canvas, 3, y + 2, 8, 8);
            if(row->ignored) {
                canvas_draw_line(canvas, 5, y + 4, 8, y + 7);
                canvas_draw_line(canvas, 8, y + 4, 5, y + 7);
            }
            canvas_draw_str(canvas, 15, y + 9, row->protocol->name);
        }
        canvas_set_color(canvas, ColorBlack);
    }
    elements_scrollbar_pos(canvas, 128, 0, 49, model->cursor, model->count);
    if(model->cursor >= ROW_FIRST) {
        elements_button_center(canvas, model->rows[model->cursor].ignored ? "Listen" : "Ignore");
    } else {
        elements_button_center(canvas, "Apply");
    }
}

static void scroll_to_cursor(Model* model) {
    const int32_t top = CLAMP(model->top, model->cursor - 1, model->cursor - (ROWS_ON_SCREEN - 2));
    model->top = CLAMP(top, model->count - ROWS_ON_SCREEN, 0);
}

static bool subghz_ignore_list_input(InputEvent* event, void* context) {
    UNUSED(context);
    if((event->type != InputTypeShort) && (event->type != InputTypeRepeat)) return false;
    if(event->key == InputKeyBack) return false;

    with_view_model(
        view,
        Model * model,
        {
            if(event->key == InputKeyUp) {
                model->cursor = (model->cursor + model->count - 1) % model->count;
            } else if(event->key == InputKeyDown) {
                model->cursor = (model->cursor + 1) % model->count;
            } else if(event->key == InputKeyOk) {
                model->changed = true;
                if(model->cursor == ROW_LISTEN_ALL) {
                    for(uint8_t i = ROW_FIRST; i < model->count; i++) model->rows[i].ignored = false;
                } else if(model->cursor == ROW_IGNORE_ALL) {
                    for(uint8_t i = ROW_FIRST; i < model->count; i++) model->rows[i].ignored = true;
                } else {
                    model->rows[model->cursor].ignored = !model->rows[model->cursor].ignored;
                }
            }
            scroll_to_cursor(model);
        },
        true);
    return true;
}

// RAW and BinRAW are not protocols, and BinRAW has a switch of its own
static bool is_listed(const SubGhzProtocol* protocol) {
    return (protocol->type == SubGhzProtocolTypeStatic) ||
           (protocol->type == SubGhzProtocolTypeDynamic);
}

static const SubGhzProtocol* selected_signal_protocol(SubGhz* subghz) {
    if(!subghz->history_item_open) return NULL;
    const SubGhzProtocol* protocol =
        subghz_history_get_protocol(subghz->history, subghz->idx_menu_chosen);
    return is_listed(protocol) ? protocol : NULL;
}

// Adds the protocols in the file to list (can be NULL), and all other names to unknown_names.
static const char* read_names(File* file, SubGhzIgnoreList* list, FuriString* line) {
    char text[32];
    size_t size;
    do {
        size = storage_file_read(file, text, sizeof(text));
        if(storage_file_get_error(file) != FSE_OK) return storage_file_get_error_desc(file);
        if(!size) text[0] = '\n';

        for(size_t i = 0; i < MAX(size, 1U); i++) {
            if(text[i] != '\n') {
                if((text[i] == '\0') || (text[i] == '\xEF')) return "not plain text";
                if(furi_string_size(unknown_names) + furi_string_size(line) >= KEPT_SIZE_MAX) {
                    return "too many unknown names";
                }
                furi_string_push_back(line, text[i]);
                continue;
            }
            furi_string_trim(line);
            const SubGhzProtocol* protocol = subghz_protocol_registry_get_by_name(
                &subghz_protocol_registry, furi_string_get_cstr(line));
            if(protocol) {
                if(list) subghz_ignore_list_set(list, protocol, true);
            } else if(!furi_string_empty(line)) {
                furi_string_push_back(line, '\n');
                furi_string_cat(unknown_names, line);
            }
            furi_string_reset(line);
        }
    } while(size);
    return NULL;
}

static bool read_file(SubGhzIgnoreList* list) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    FuriString* line = furi_string_alloc();

    FS_Error error = storage_common_stat(storage, SUBGHZ_IGNORE_LIST_PATH, NULL);
    if(error == FSE_NOT_EXIST) {
        error = storage_common_rename(storage, TMP_PATH, SUBGHZ_IGNORE_LIST_PATH);
        if(error == FSE_OK) FURI_LOG_W(TAG, "Took back the last save");
    }

    const char* problem = NULL;
    if(error == FSE_OK) {
        problem = storage_file_open(file, SUBGHZ_IGNORE_LIST_PATH, FSAM_READ, FSOM_OPEN_EXISTING) ?
                      read_names(file, list, line) :
                      storage_file_get_error_desc(file);
    } else if(error != FSE_NOT_EXIST) {
        problem = filesystem_api_error_get_desc(error);
    }
    if(problem) FURI_LOG_E(TAG, "Cannot read: %s", problem);

    furi_string_free(line);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return problem == NULL;
}

static bool write_text(File* file, const char* text) {
    const size_t size = strlen(text);
    return storage_file_write(file, text, size) == size;
}

static bool write_file(const SubGhzIgnoreList* list) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool written = storage_file_open(file, TMP_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    const size_t count = subghz_protocol_registry_count(&subghz_protocol_registry);
    for(size_t i = 0; written && (i < count); i++) {
        const SubGhzProtocol* protocol =
            subghz_protocol_registry_get_by_index(&subghz_protocol_registry, i);
        if(subghz_ignore_list_get(list, protocol)) {
            written = write_text(file, protocol->name) && write_text(file, "\n");
        }
    }
    written = written && write_text(file, furi_string_get_cstr(unknown_names));
    written = storage_file_close(file) && written;
    storage_file_free(file);
    if(written) {
        written = storage_common_rename(storage, TMP_PATH, SUBGHZ_IGNORE_LIST_PATH) == FSE_OK;
    } else {
        storage_common_remove(storage, TMP_PATH);
    }
    furi_record_close(RECORD_STORAGE);
    return written;
}

static void save(SubGhz* subghz, bool on) {
    SubGhzLastSettings* settings = subghz->last_settings;
    settings->ignore_list_on = on && !subghz_ignore_list_is_empty(subghz->ignore_list);

    const bool written = write_file(subghz->ignore_list);

    subghz->ignore_list_unsaved = !subghz_last_settings_save(settings) || !written;
    if(subghz->ignore_list_unsaved) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot save\nIgnore List");
    }
}

static void ask_about_signal(SubGhz* subghz, const SubGhzProtocol* protocol) {
    const bool on = subghz->last_settings->ignore_list_on;
    const bool ignored = on && subghz_ignore_list_get(subghz->ignore_list, protocol);
    const char* text = ignored ? "Listen to it again?" : "Ignore all its signals?";

    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, protocol->name, 64, 3, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, "Back", NULL, ignored ? "Listen" : "Ignore");
    const bool agreed = dialog_message_show(subghz->dialogs, message) == DialogMessageButtonRight;
    dialog_message_free(message);

    if(agreed) {
        subghz_ignore_list_set(subghz->ignore_list, protocol, !ignored);
        save(subghz, true);
    }
}

static void open_list(SubGhz* subghz, const SubGhzProtocol* signal) {
    const size_t registry_count = subghz_protocol_registry_count(&subghz_protocol_registry);
    Row* rows = malloc((ROW_FIRST + registry_count) * sizeof(Row));
    uint8_t count = ROW_FIRST;
    for(size_t i = 0; i < registry_count; i++) {
        const SubGhzProtocol* protocol =
            subghz_protocol_registry_get_by_index(&subghz_protocol_registry, i);
        if(!is_listed(protocol)) continue;
        rows[count].protocol = protocol;
        rows[count].ignored = subghz_ignore_list_get(subghz->ignore_list, protocol);
        count++;
    }

    view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(Model));
    view_set_draw_callback(view, subghz_ignore_list_draw);
    view_set_input_callback(view, subghz_ignore_list_input);
    with_view_model(
        view,
        Model * model,
        {
            model->rows = rows;
            model->count = count;
            // A failed save is tried again even if the user only looks
            model->changed = subghz->ignore_list_unsaved;
            model->cursor = ROW_FIRST;
            for(uint8_t i = ROW_FIRST; i < count; i++) {
                if(rows[i].protocol == signal) model->cursor = i;
            }
            scroll_to_cursor(model);
        },
        false);

    view_dispatcher_add_view(subghz->view_dispatcher, SubGhzViewIdIgnoreList, view);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdIgnoreList);
}

void subghz_scene_ignore_list_on_enter(void* context) {
    SubGhz* subghz = context;
    unknown_names = furi_string_alloc();
    if(!read_file(subghz->ignore_list_unsaved ? NULL : subghz->ignore_list)) {
        dialog_message_show_storage_error(subghz->dialogs, "Cannot read\nIgnore List");
        view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventSceneExit);
        return;
    }

    const SubGhzProtocol* signal = selected_signal_protocol(subghz);
    if(signal &&
       !scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneReceiverConfig)) {
        ask_about_signal(subghz, signal);
        view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventSceneExit);
    } else {
        open_list(subghz, signal);
    }
}

bool subghz_scene_ignore_list_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == SubGhzCustomEventSceneExit) {
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    }
    return false;
}

static void close_list(SubGhz* subghz) {
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdWidget);
    view_dispatcher_remove_view(subghz->view_dispatcher, SubGhzViewIdIgnoreList);

    Model* model = view_get_model(view);
    Row* rows = model->rows;
    const bool changed = model->changed;
    bool any_ignored = false;
    for(uint8_t i = ROW_FIRST; i < model->count; i++) {
        subghz_ignore_list_set(subghz->ignore_list, rows[i].protocol, rows[i].ignored);
        any_ignored |= rows[i].ignored;
    }
    view_commit_model(view, false);
    view_free(view);
    view = NULL;
    free(rows);

    if(changed) save(subghz, any_ignored || subghz->last_settings->ignore_list_on);
}

void subghz_scene_ignore_list_on_exit(void* context) {
    if(view) close_list(context);
    furi_string_free(unknown_names);
}
