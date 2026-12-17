#include "tumospectrum_analysis.h"
#include "tumospectrum_band_map.h"
#include "tumospectrum_band_session.h"
#include "tumospectrum_capture_flow.h"
#include "tumospectrum_envelope.h"
#include "tumospectrum_inference.h"
#include "tumospectrum_parser.h"
#include "tumospectrum_profile_builder.h"
#include "tumospectrum_protocol_runtime.h"
#include "tumospectrum_storage.h"
#include "signal_workbench_icons.h"

#include <bt/bt_service/bt.h>
#include <dialogs/dialogs.h>
#include <furi.h>
#include <furi_hal_info.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_box.h>
#include <gui/modules/text_input.h>
#include <gui/modules/number_input.h>
#include "sensor_fit.h"
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <loader/loader.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <tumoflip_device_services/tumoflip_device_services.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TUMOSPECTRUM_SUBGHZ_DIR      EXT_PATH("subghz")
#define TUMOSPECTRUM_INFRARED_DIR    EXT_PATH("infrared")
#define TUMOSPECTRUM_SCOPE_DIR       EXT_PATH("apps_data/tumoscope/captures")
#define TUMOSPECTRUM_BRIDGE_APP_ID   "signal_workbench"
#define TUMOSPECTRUM_BRIDGE_COMMAND  "report"
#define TUMOSPECTRUM_LATEST_SET_ARG  "tumospectrum_latest_set"
#define TUMOSPECTRUM_PROFILES_ARG    "tumospectrum_profiles"
#define TUMOSPECTRUM_DEMO_PROFILE_ID "035084cd0da9ab62"

typedef enum {
    TumoSpectrumViewMenu,
    TumoSpectrumViewCaptureSets,
    TumoSpectrumViewBandMap,
    TumoSpectrumViewResult,
    TumoSpectrumViewActions,
    TumoSpectrumViewText,
    TumoSpectrumViewNote,
    TumoSpectrumViewSourceCheck,
    TumoSpectrumViewCaptureSet,
    TumoSpectrumViewSetActions,
    TumoSpectrumViewSetInput,
    TumoSpectrumViewProfileName,
    TumoSpectrumViewProfileMenu,
    TumoSpectrumViewProtocol,
    TumoSpectrumViewSensorMenu,
    TumoSpectrumViewSensorInput,
    TumoSpectrumViewBandPeaks,
    TumoSpectrumViewEnvelope,
} TumoSpectrumView;

typedef enum {
    TumoSpectrumMenuBandMap,
    TumoSpectrumMenuCaptureSubGhz,
    TumoSpectrumMenuCaptureInfrared,
    TumoSpectrumMenuOpenSubGhz,
    TumoSpectrumMenuOpenInfrared,
    TumoSpectrumMenuNewSubGhzSet,
    TumoSpectrumMenuNewInfraredSet,
    TumoSpectrumMenuCaptureSets,
    TumoSpectrumMenuOpenScope,
    TumoSpectrumMenuImportAnalyzer,
    TumoSpectrumMenuProtocolProfiles,
    TumoSpectrumMenuNotebook,
    TumoSpectrumMenuAbout,
    TumoSpectrumMenuEnvelope,
    TumoSpectrumMenuSensorWatch,
} TumoSpectrumMenuAction;

typedef enum {
    TumoSpectrumActionNote,
    TumoSpectrumActionSave,
    TumoSpectrumActionCompare,
    TumoSpectrumActionHandoff,
    TumoSpectrumActionCompanion,
    TumoSpectrumActionDetails,
} TumoSpectrumResultAction;

typedef enum {
    TumoSpectrumSetActionCreateProfile,
    TumoSpectrumSetActionCompanion,
    TumoSpectrumSetActionHandoff,
    TumoSpectrumSetActionDetails,
    TumoSpectrumSetActionClearSession,
    TumoSpectrumSetActionSensorHelper,
    TumoSpectrumSetActionCheckSources,
    TumoSpectrumSetActionExportReport,
} TumoSpectrumSetAction;

typedef enum {
    TumoSpectrumArchiveJobNone,
    TumoSpectrumArchiveJobSave,
    TumoSpectrumArchiveJobLoad,
    TumoSpectrumArchiveJobCheck,
} TumoSpectrumArchiveJob;

typedef enum {
    TumoSpectrumCaptureSetsLatest,
    TumoSpectrumCaptureSetsBrowse,
} TumoSpectrumCaptureSetsAction;

typedef enum {
    TumoSpectrumSetInputDevice,
    TumoSpectrumSetInputControl,
} TumoSpectrumSetInputStage;

typedef struct TumoSpectrumApp TumoSpectrumApp;

typedef struct {
    TumoSpectrumApp* app;
    uint8_t page;
} TumoSpectrumResultModel;

typedef struct {
    TumoSpectrumApp* app;
} TumoSpectrumSetModel;

typedef struct {
    TumoSpectrumApp* app;
} TumoSpectrumProtocolModel;

typedef struct {
    TumoSpectrumApp* app;
} TumoSpectrumBandMapModel;

typedef struct {
    TumoEnvelopeSnapshot snapshot;
} TumoSpectrumEnvelopeModel;

struct TumoSpectrumApp {
    Gui* gui;
    Storage* storage;
    DialogsApp* dialogs;
    Loader* loader;
    Bt* bt;
    NotificationApp* notification;
    ViewDispatcher* view_dispatcher;
    Submenu* menu;
    Submenu* capture_sets_menu;
    Submenu* source_menu;
    Submenu* actions;
    Submenu* set_actions;
    Submenu* profile_menu;
    Submenu* peak_menu;
    View* result_view;
    View* capture_set_view;
    View* protocol_view;
    View* band_map_view;
    View* envelope_view;
    TextBox* text_box;
    TextInput* note_input;
    TextInput* set_input;
    TextInput* profile_name_input;
    FuriString* text;
    TumoSpectrumCapture capture;
    TumoSpectrumCapture compared;
    TumoSpectrumComparison comparison;
    char note_buffer[TUMOSPECTRUM_NOTE_SIZE];
    char report_path[TUMOSPECTRUM_PATH_SIZE];
    TumoSpectrumCaptureSet capture_set;
    FuriThread* archive_worker;
    TumoSpectrumArchiveJob archive_job;
    bool archive_job_success;
    bool archive_cancel_requested;
    char archive_path[TUMOSPECTRUM_PATH_SIZE];
    uint32_t capture_set_return_view;
    TumoSpectrumSetInputStage set_input_stage;
    char set_input_buffer[TUMOSPECTRUM_SET_LABEL_SIZE];
    char profile_name_buffer[ProtocolProfileNameSize];
    char set_profile_path[TUMOSPECTRUM_PATH_SIZE];
    char set_report_path[TUMOSPECTRUM_PATH_SIZE];
    TumoSpectrumProtocolRuntime* protocol_runtime;
    TumoSpectrumBandMap* band_map;
    TumoSpectrumEnvelope* envelope;
    ProtocolProfilePackage protocol_packages[ProtocolProfileMaximumProfiles];
    TumoSpectrumProtocolObservation protocol_observation;
    size_t protocol_package_count;
    size_t selected_protocol_package;
    uint32_t current_api;
    ProtocolProfileStatus protocol_result_status;
    bool has_protocol_observation;
    bool protocol_demo_result;
    bool smart_capture_set;
    uint32_t smart_capture_frequency_hz;
    uint8_t smart_capture_sample_count;
    uint8_t result_page;
    TumoflipDeviceServicesClient* device_services;
    FuriMutex* device_services_mutex;
    TumoflipDeviceLocation phone_location;
    bool phone_location_valid;
    Submenu* sensor_menu;
    NumberInput* sensor_input;
    int32_t sensor_values[4];
    uint8_t sensor_entered;
    uint8_t sensor_selected;
    char sensor_header[32];
    FuriString* sensor_report;
    SensorFitResult sensor_result;
};

static const NotificationSequence tumospectrum_sequence_ok = {
    &message_display_backlight_on,
    &message_green_255,
    &message_delay_10,
    NULL,
};

static const NotificationSequence tumospectrum_sequence_error = {
    &message_display_backlight_on,
    &message_red_255,
    &message_delay_10,
    NULL,
};

static void __attribute__((unused)) tumospectrum_device_services_callback(
    const TumoflipDeviceServicesResult* result,
    void* context) {
    TumoSpectrumApp* app = context;
    if(result->request != TumoflipDeviceServicesRequestLocation ||
       result->code == TumoflipDeviceServicesResultCancelled) {
        return;
    }
    furi_check(furi_mutex_acquire(app->device_services_mutex, FuriWaitForever) == FuriStatusOk);
    app->phone_location_valid = result->code == TumoflipDeviceServicesResultOk;
    if(app->phone_location_valid) app->phone_location = result->value.location;
    furi_check(furi_mutex_release(app->device_services_mutex) == FuriStatusOk);
}

static void tumospectrum_write_report_sidecar(
    TumoSpectrumApp* app,
    const char* report_path,
    const char* kind) {
    TumoflipDeviceLocation location;
    furi_check(furi_mutex_acquire(app->device_services_mutex, FuriWaitForever) == FuriStatusOk);
    const bool valid = app->phone_location_valid;
    location = app->phone_location;
    furi_check(furi_mutex_release(app->device_services_mutex) == FuriStatusOk);
    if(valid && report_path && report_path[0]) {
        tumoflip_device_services_write_sidecar(app->storage, report_path, kind, &location);
    }
}

static void tumospectrum_refresh_result(TumoSpectrumApp* app) {
    with_view_model(
        app->result_view,
        TumoSpectrumResultModel * model,
        {
            model->app = app;
            model->page = app->result_page;
        },
        true);
}

static void tumospectrum_refresh_set(TumoSpectrumApp* app) {
    with_view_model(
        app->capture_set_view, TumoSpectrumSetModel * model, { model->app = app; }, true);
}

static void tumospectrum_refresh_protocol(TumoSpectrumApp* app) {
    with_view_model(
        app->protocol_view, TumoSpectrumProtocolModel * model, { model->app = app; }, true);
}

static void tumospectrum_refresh_band_map(TumoSpectrumApp* app) {
    with_view_model(
        app->band_map_view, TumoSpectrumBandMapModel * model, { model->app = app; }, true);
}

static void tumospectrum_refresh_envelope(TumoSpectrumApp* app) {
    with_view_model(
        app->envelope_view,
        TumoSpectrumEnvelopeModel * model,
        { tumospectrum_envelope_snapshot(app->envelope, &model->snapshot); },
        true);
}

static const char* tumospectrum_badge(TumoSpectrumCaptureType type) {
    switch(type) {
    case TumoSpectrumCaptureSubGhzRaw:
        return "SUB RAW";
    case TumoSpectrumCaptureSubGhzDecoded:
        return "SUB KEY";
    case TumoSpectrumCaptureInfraredRaw:
        return "IR RAW";
    case TumoSpectrumCaptureInfraredParsed:
        return "IR KEY";
    case TumoSpectrumCaptureTumoScope:
        return "GPIO";
    case TumoSpectrumCaptureFrequencyObservation:
        return "RF NOTE";
    default:
        return "EMPTY";
    }
}

static void tumospectrum_draw_badge(Canvas* canvas, const char* text) {
    canvas_draw_rframe(canvas, 80, 0, 48, 13, 2);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 104, 10, AlignCenter, AlignBottom, text);
}

static void tumospectrum_draw_summary(Canvas* canvas, const TumoSpectrumCapture* capture) {
    char line[64];
    canvas_set_font(canvas, FontSecondary);
    snprintf(line, sizeof(line), "Name: %.18s", capture->name[0] ? capture->name : "--");
    canvas_draw_str(canvas, 2, 25, line);
    if(capture->frequency_hz >= 1000000U) {
        snprintf(
            line,
            sizeof(line),
            "Freq: %lu.%03lu MHz",
            (unsigned long)(capture->frequency_hz / 1000000U),
            (unsigned long)((capture->frequency_hz % 1000000U) / 1000U));
    } else if(capture->frequency_hz > 0U) {
        snprintf(line, sizeof(line), "Freq: %lu Hz", (unsigned long)capture->frequency_hz);
    } else {
        strlcpy(line, "Freq: --", sizeof(line));
    }
    canvas_draw_str(canvas, 2, 36, line);
    snprintf(
        line,
        sizeof(line),
        "%s: %.17s",
        capture->protocol[0] ? "Protocol" : "Status",
        capture->protocol[0] ? capture->protocol : tumospectrum_status_name(capture->status));
    canvas_draw_str(canvas, 2, 47, line);
}

static void tumospectrum_draw_stats(Canvas* canvas, const TumoSpectrumCapture* capture) {
    char line[64];
    const TumoSpectrumAnalysis* analysis = &capture->analysis;
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        line,
        sizeof(line),
        "Pulse: %lu%s  Burst: %u",
        (unsigned long)analysis->count,
        capture->truncated ? "+" : "",
        analysis->burst_count);
    canvas_draw_str(canvas, 2, 23, line);
    snprintf(
        line,
        sizeof(line),
        "Min/Avg/Max %lu/%lu/%lu us",
        (unsigned long)analysis->minimum_us,
        (unsigned long)analysis->average_us,
        (unsigned long)analysis->maximum_us);
    canvas_draw_str(canvas, 2, 33, line);
    snprintf(
        line,
        sizeof(line),
        "Duration %llu us  Repeat %u%%",
        (unsigned long long)analysis->duration_us,
        analysis->repeat_score);
    canvas_draw_str(canvas, 2, 43, line);
    snprintf(line, sizeof(line), "Candidate: %.18s", analysis->candidate);
    canvas_draw_str(canvas, 2, 51, line);
}

static void tumospectrum_draw_histogram(Canvas* canvas, const TumoSpectrumCapture* capture) {
    const TumoSpectrumAnalysis* analysis = &capture->analysis;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 23, "Pulse / gap distribution");
    canvas_draw_line(canvas, 8, 49, 120, 49);
    for(size_t index = 0U; index < TUMOSPECTRUM_HISTOGRAM_BUCKETS; index++) {
        const uint8_t height = (uint8_t)(analysis->histogram[index] * 22U / 100U);
        const uint8_t x = (uint8_t)(10U + index * 14U);
        if(height > 0U) canvas_draw_box(canvas, x, (uint8_t)(48U - height), 9, height);
    }
}

static void tumospectrum_draw_comparison(Canvas* canvas, const TumoSpectrumApp* app) {
    char line[64];
    canvas_set_font(canvas, FontSecondary);
    if(!app->comparison.compatible) {
        canvas_draw_str(canvas, 2, 29, "No compatible comparison");
        canvas_draw_str(canvas, 2, 41, "Select second RAW");
        return;
    }
    if(app->comparison.preset_changed || app->comparison.protocol_changed) {
        snprintf(line, sizeof(line), "Configuration differs");
    } else {
        snprintf(
            line,
            sizeof(line),
            "%s  Signal %u%%",
            app->comparison.likely_same ? "Likely same" : "Different",
            app->comparison.overall_similarity);
    }
    canvas_draw_str(canvas, 2, 25, line);
    snprintf(
        line,
        sizeof(line),
        "Histogram %u%%  dF %+ld Hz",
        app->comparison.histogram_similarity,
        (long)app->comparison.frequency_delta_hz);
    canvas_draw_str(canvas, 2, 36, line);
    if(app->comparison.preset_changed || app->comparison.protocol_changed) {
        const char* config_label = app->comparison.preset_changed &&
                                           app->comparison.protocol_changed ?
                                       "Preset + protocol differ" :
                                   app->comparison.preset_changed ? "Preset differs" :
                                                                    "Protocol differs";
        snprintf(line, sizeof(line), "%s", config_label);
    } else {
        snprintf(
            line,
            sizeof(line),
            "dPulse %+ld  dTime %+ld%%",
            (long)app->comparison.pulse_delta,
            (long)app->comparison.duration_delta_percent);
    }
    canvas_draw_str(canvas, 2, 47, line);
}

static void tumospectrum_result_draw(Canvas* canvas, void* context) {
    const TumoSpectrumResultModel* model = context;
    const TumoSpectrumApp* app = model->app;
    const TumoSpectrumCapture* capture = &app->capture;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, "TumoSpectrum");
    tumospectrum_draw_badge(canvas, tumospectrum_badge(capture->type));
    canvas_draw_line(canvas, 0, 15, 127, 15);

    if(capture->status != TumoSpectrumStatusOk) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 30, tumospectrum_status_name(capture->status));
        canvas_draw_str(canvas, 4, 43, "File was not modified");
    } else if(model->page == 0U) {
        tumospectrum_draw_summary(canvas, capture);
    } else if(model->page == 1U && tumospectrum_type_has_timings(capture->type)) {
        tumospectrum_draw_stats(canvas, capture);
    } else if(model->page == 2U && tumospectrum_type_has_timings(capture->type)) {
        tumospectrum_draw_histogram(canvas, capture);
    } else {
        tumospectrum_draw_comparison(canvas, app);
    }

    const bool compare_page = tumospectrum_type_has_timings(capture->type) && model->page == 3U;
    elements_button_left(canvas, "Prev");
    elements_button_center(canvas, capture->status == TumoSpectrumStatusOk ? "Actions" : "Menu");
    elements_button_right(canvas, compare_page ? "Compare" : "Next");
}

static uint8_t tumospectrum_page_count(const TumoSpectrumCapture* capture) {
    return tumospectrum_type_has_timings(capture->type) ? 4U : 1U;
}

static void tumospectrum_build_actions(TumoSpectrumApp* app);
static void tumospectrum_compare_capture(TumoSpectrumApp* app);
static void tumospectrum_start_smart_capture(TumoSpectrumApp* app, uint32_t frequency_hz);
static void tumospectrum_show_text(
    TumoSpectrumApp* app,
    const char* title,
    const char* body,
    uint32_t return_view);

static bool tumospectrum_result_input(InputEvent* event, void* context) {
    TumoSpectrumApp* app = context;
    if(event->type != InputTypeShort) return false;
    const uint8_t page_count = tumospectrum_page_count(&app->capture);
    if(event->key == InputKeyLeft) {
        app->result_page = app->result_page == 0U ? page_count - 1U : app->result_page - 1U;
    } else if(event->key == InputKeyRight) {
        if(tumospectrum_type_has_timings(app->capture.type) && app->result_page == 3U) {
            tumospectrum_compare_capture(app);
            return true;
        }
        app->result_page = (uint8_t)((app->result_page + 1U) % page_count);
    } else if(event->key == InputKeyOk) {
        if(app->capture.status == TumoSpectrumStatusOk) {
            tumospectrum_build_actions(app);
            view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewActions);
        } else {
            view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewMenu);
        }
        return true;
    } else {
        return false;
    }
    tumospectrum_refresh_result(app);
    return true;
}

static uint8_t tumospectrum_band_map_rssi_y(int8_t rssi) {
    const int16_t clamped = rssi < -110 ? -110 : rssi > -35 ? -35 : rssi;
    return (uint8_t)(40 - ((clamped + 110) * 20) / 75);
}

static const char* tumospectrum_envelope_status_name(const TumoEnvelopeSnapshot* snapshot) {
    switch(snapshot->status) {
    case TumoEnvelopeRunning:
        return snapshot->calibrated ? tumo_envelope_kind_name(snapshot->kind) : "Release TX";
    case TumoEnvelopeBusy:
        return "Radio busy";
    case TumoEnvelopeMissing:
        return "No radio";
    case TumoEnvelopeError:
        return "Read error";
    default:
        return "Stopped";
    }
}

static void tumospectrum_envelope_draw(Canvas* canvas, void* context) {
    const TumoSpectrumEnvelopeModel* model = context;
    const TumoEnvelopeSnapshot* snapshot = &model->snapshot;
    char text[32];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        text,
        sizeof(text),
        "%lu.%03lu MHz",
        (unsigned long)(snapshot->frequency_hz / 1000000U),
        (unsigned long)((snapshot->frequency_hz % 1000000U) / 1000U));
    canvas_draw_str(canvas, 1, 8, text);
    canvas_draw_str_aligned(
        canvas, 127, 8, AlignRight, AlignBottom, snapshot->external ? "EXT" : "INT");
    canvas_draw_line(canvas, 0, 10, 127, 10);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 22, tumospectrum_envelope_status_name(snapshot));
    canvas_set_font(canvas, FontSecondary);
    if(snapshot->agreement) {
        snprintf(text, sizeof(text), "%u%%", snapshot->agreement);
        canvas_draw_str_aligned(canvas, 127, 22, AlignRight, AlignBottom, text);
    }

    if(snapshot->status == TumoEnvelopeRunning && snapshot->calibrated) {
        for(unsigned x = 0; x < TUMO_ENVELOPE_SAMPLES; x++) {
            const int16_t value = snapshot->samples[x] < TUMO_ENVELOPE_RSSI_MIN ? TUMO_ENVELOPE_RSSI_MIN :
                                 snapshot->samples[x] > -25 ? -25 : snapshot->samples[x];
            const unsigned y = 40 - ((value - TUMO_ENVELOPE_RSSI_MIN) * 14) /
                                        (-25 - TUMO_ENVELOPE_RSSI_MIN);
            canvas_draw_line(canvas, x, 40, x, y);
        }
        snprintf(text, sizeof(text), "R%d N%d", snapshot->high_dbm, snapshot->floor_dbm);
        canvas_draw_str(canvas, 1, 50, text);
        canvas_draw_str_aligned(canvas, 127, 50, AlignRight, AlignBottom, "RX only");
    } else {
        canvas_draw_str_aligned(
            canvas,
            64,
            39,
            AlignCenter,
            AlignBottom,
            snapshot->status == TumoEnvelopeRunning ? "CAL with TX off" : "OK: retry / Back: exit");
    }
    elements_button_left(canvas, "Tune");
    elements_button_center(canvas, "CAL");
    elements_button_right(canvas, "Tune");
}

static uint32_t tumospectrum_envelope_previous(void* context) {
    TumoSpectrumApp* app = context;
    tumospectrum_envelope_free(app->envelope);
    app->envelope = NULL;
    return TumoSpectrumViewMenu;
}

static bool tumospectrum_envelope_input(InputEvent* event, void* context) {
    TumoSpectrumApp* app = context;
    if(event->type != InputTypeShort || event->key == InputKeyBack) return false;
    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        tumospectrum_envelope_tune(app->envelope, event->key == InputKeyRight ? 1 : -1);
    } else if(event->key == InputKeyUp) {
        tumospectrum_envelope_cycle_radio(app->envelope);
    } else if(event->key == InputKeyDown) {
        tumospectrum_envelope_next_band(app->envelope);
    } else if(event->key == InputKeyOk) {
        TumoEnvelopeSnapshot snapshot;
        tumospectrum_envelope_snapshot(app->envelope, &snapshot);
        if(snapshot.status == TumoEnvelopeRunning) {
            tumospectrum_envelope_calibrate(app->envelope);
        } else {
            tumospectrum_envelope_start(
                app->envelope, snapshot.frequency_hz, snapshot.external);
        }
    } else {
        return false;
    }
    tumospectrum_refresh_envelope(app);
    return true;
}

static void tumospectrum_open_envelope(TumoSpectrumApp* app) {
    if(!app->envelope) app->envelope = tumospectrum_envelope_alloc();
    if(!app->envelope) {
        tumospectrum_show_text(app, "Envelope Check", "Not enough memory.", TumoSpectrumViewMenu);
        return;
    }
    TumoSpectrumBandMapSnapshot snapshot;
    tumospectrum_band_map_get_snapshot(app->band_map, &snapshot);
    tumospectrum_band_map_stop(app->band_map);
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    tumospectrum_envelope_start(
        app->envelope,
        snapshot.selected_frequency_hz,
        snapshot.radio == TumoSpectrumBandMapRadioExternal);
    tumospectrum_refresh_envelope(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewEnvelope);
}

static const char* tumospectrum_band_map_status_name(TumoSpectrumBandMapStatus status) {
    switch(status) {
    case TumoSpectrumBandMapStatusScanning:
        return "RUN";
    case TumoSpectrumBandMapStatusHold:
        return "HOLD";
    case TumoSpectrumBandMapStatusBusy:
        return "BUSY";
    case TumoSpectrumBandMapStatusNoRadio:
        return "NO RF";
    case TumoSpectrumBandMapStatusError:
        return "ERROR";
    case TumoSpectrumBandMapStatusIdle:
    default:
        return "IDLE";
    }
}

static void tumospectrum_band_map_draw(Canvas* canvas, void* context) {
    const TumoSpectrumBandMapModel* model = context;
    const TumoSpectrumApp* app = model->app;
    TumoSpectrumBandMapSnapshot snapshot;
    tumospectrum_band_map_get_snapshot(app->band_map, &snapshot);
    const TumoSpectrumBandMapBand* band = tumospectrum_band_map_band(snapshot.band_index);
    char text[32];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);
    snprintf(text, sizeof(text), "%s", band ? band->name : "---");
    canvas_draw_str(canvas, 1, 8, text);
    snprintf(
        text,
        sizeof(text),
        "%03lu.%03lu",
        (unsigned long)(snapshot.selected_frequency_hz / 1000000U),
        (unsigned long)((snapshot.selected_frequency_hz % 1000000U) / 1000U));
    canvas_draw_str_aligned(canvas, 62, 8, AlignCenter, AlignBottom, text);
    snprintf(
        text,
        sizeof(text),
        "%s",
        snapshot.radio == TumoSpectrumBandMapRadioDual ? "INT+EXT" :
        snapshot.radio == TumoSpectrumBandMapRadioExternal ? "EXT" : "INT");
    canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, text);
    canvas_draw_line(canvas, 0, 10, 127, 10);

    snprintf(
        text,
        sizeof(text),
        "Z%u %s",
        snapshot.zoom,
        tumospectrum_band_map_status_name(snapshot.status));
    canvas_draw_str(canvas, 1, 18, text);
    snprintf(text, sizeof(text), "R%d N%d", snapshot.selected_rssi_dbm, snapshot.noise_floor_dbm);
    canvas_draw_str_aligned(canvas, 78, 18, AlignCenter, AlignBottom, text);
    snprintf(text, sizeof(text), "%u/4", app->smart_capture_sample_count);
    canvas_draw_str_aligned(canvas, 127, 18, AlignRight, AlignBottom, text);

    const uint8_t noise_y = tumospectrum_band_map_rssi_y(snapshot.noise_floor_dbm);
    for(uint8_t x = 0U; x < 128U; x += 4U) {
        canvas_draw_dot(canvas, x, noise_y);
    }
    for(uint8_t bin = 0U; bin < TUMOSPECTRUM_BAND_MAP_BINS; bin++) {
        const uint8_t x = (uint8_t)(bin * 2U);
        const uint8_t y = tumospectrum_band_map_rssi_y(snapshot.bins[bin]);
        canvas_draw_line(canvas, x, 40, x, y);
        const uint8_t peak_y = tumospectrum_band_map_rssi_y(snapshot.peaks[bin]);
        canvas_draw_dot(canvas, x, peak_y);
    }

    const uint8_t cursor_x = (uint8_t)(snapshot.selected_bin * 2U);
    canvas_draw_line(canvas, cursor_x, 19, cursor_x, 41);
    canvas_draw_triangle(canvas, cursor_x, 19, 2, 2, CanvasDirectionBottomToTop);

    for(uint8_t row = 0U; row < TUMOSPECTRUM_BAND_MAP_HISTORY_ROWS; row++) {
        for(uint8_t bin = 0U; bin < TUMOSPECTRUM_BAND_MAP_BINS; bin++) {
            const int16_t above_floor =
                (int16_t)snapshot.history[row][bin] - snapshot.noise_floor_dbm;
            if(above_floor > 7) {
                const uint8_t x = (uint8_t)(bin * 2U);
                const uint8_t y = (uint8_t)(42U + row);
                canvas_draw_dot(canvas, x, y);
                if(above_floor > 15 && x < 127U) canvas_draw_dot(canvas, x + 1U, y);
            }
        }
    }
    canvas_draw_line(canvas, 0, 51, 127, 51);

    elements_button_left(canvas, "Tune");
    elements_button_center(canvas, "Capture");
    elements_button_right(canvas, "Tune");
}

static void tumospectrum_peak_selected(void* context, uint32_t index) {
    TumoSpectrumApp* app = context;
    if(index == 16) tumospectrum_band_map_clear_peaks(app->band_map);
    else tumospectrum_band_map_select_peak(app->band_map, index);
    tumospectrum_refresh_band_map(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewBandMap);
}
static uint32_t tumospectrum_peaks_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewBandMap;
}
static void tumospectrum_open_peak_history(TumoSpectrumApp* app) {
    TumoSpectrumBandMapSnapshot snapshot;
    tumospectrum_band_map_get_snapshot(app->band_map, &snapshot);
    submenu_reset(app->peak_menu);
    submenu_set_header(app->peak_menu, "Peak history");
    if(!snapshot.peak_count)
        submenu_add_item(app->peak_menu, "No peaks yet", 17, tumospectrum_peak_selected, app);
    for(unsigned i = 0; i < snapshot.peak_count && i < 16; i++) {
        const TumoSpectrumBandPeak* peak = &snapshot.observed_peaks[i];
        char label[32];
        snprintf(label, sizeof(label), "%03lu.%03lu  %d dBm",
                 (unsigned long)(peak->frequency_hz / 1000000U),
                 (unsigned long)((peak->frequency_hz % 1000000U) / 1000U), peak->rssi_dbm);
        submenu_add_item(app->peak_menu, label, i, tumospectrum_peak_selected, app);
    }
    if(snapshot.peak_count)
        submenu_add_item(app->peak_menu, "Clear peak history", 16, tumospectrum_peak_selected, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewBandPeaks);
}
static bool tumospectrum_band_map_input(InputEvent* event, void* context) {
    TumoSpectrumApp* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        if(event->key == InputKeyLeft || event->key == InputKeyRight) {
            tumospectrum_band_map_move_cursor(app->band_map, event->key == InputKeyLeft ? -1 : 1);
        } else if(event->type == InputTypeRepeat) {
            return false;
        } else if(event->key == InputKeyUp) {
            TumoSpectrumBandMapSnapshot snapshot;
            tumospectrum_band_map_get_snapshot(app->band_map, &snapshot);
            tumospectrum_band_map_set_band(
                app->band_map, (snapshot.band_index + 1U) % tumospectrum_band_map_band_count());
        } else if(event->key == InputKeyDown) {
            tumospectrum_band_map_cycle_radio(app->band_map);
        } else if(event->key == InputKeyOk) {
            TumoSpectrumBandMapSnapshot snapshot;
            tumospectrum_band_map_get_snapshot(app->band_map, &snapshot);
            if(snapshot.selected_frequency_hz != 0U) {
                tumospectrum_start_smart_capture(app, snapshot.selected_frequency_hz);
                return true;
            }
        } else if(event->key == InputKeyBack) {
            tumospectrum_band_map_stop(app->band_map);
            view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewMenu);
            return true;
        } else {
            return false;
        }
        tumospectrum_refresh_band_map(app);
        return true;
    }
    if(event->type == InputTypeLong) {
        if(event->key == InputKeyOk) {
            tumospectrum_band_map_toggle_hold(app->band_map);
        } else if(event->key == InputKeyUp) {
            tumospectrum_band_map_cycle_zoom(app->band_map);
        } else if(event->key == InputKeyDown) {
            tumospectrum_band_map_snap_to_peak(app->band_map);
        } else if(event->key == InputKeyRight) {
            tumospectrum_open_peak_history(app);
            return true;
        } else {
            return false;
        }
        tumospectrum_refresh_band_map(app);
        return true;
    }
    return false;
}

static void tumospectrum_capture_set_add_sample(TumoSpectrumApp* app);
static bool tumospectrum_capture_set_fingerprint_source(
    Storage* storage,
    const TumoSpectrumCapture* sample,
    TumoSpectrumArchiveSource* source);
static void tumospectrum_capture_set_infer(TumoSpectrumApp* app);
static void tumospectrum_capture_set_show_details(TumoSpectrumApp* app);
static void tumospectrum_capture_set_send(TumoSpectrumApp* app);
static void tumospectrum_capture_set_build_actions(TumoSpectrumApp* app);
static void tumospectrum_capture_set_build_source_menu(TumoSpectrumApp* app);
static void tumospectrum_archive_job_finish(TumoSpectrumApp* app);
static bool tumospectrum_archive_job_start(
    TumoSpectrumApp* app,
    TumoSpectrumArchiveJob job,
    const char* path,
    uint32_t return_view);
static void tumospectrum_open_latest_set(TumoSpectrumApp* app, uint32_t return_view);
static void tumospectrum_open_archive(TumoSpectrumApp* app);
static void tumospectrum_capture_sets_callback(void* context, uint32_t action);
static void tumospectrum_capture_set_begin_profile(TumoSpectrumApp* app);
static void tumospectrum_open_protocol_profiles(TumoSpectrumApp* app);
static void tumospectrum_handoff_capture(
    TumoSpectrumApp* app,
    const TumoSpectrumCapture* capture,
    const char* return_argument);

static void tumospectrum_capture_set_source_summary(
    const TumoSpectrumCaptureSet* capture_set,
    char* output,
    size_t output_size) {
    unsigned unchanged = 0U;
    unsigned changed = 0U;
    unsigned missing = 0U;
    unsigned unverified = 0U;
    unsigned read_error = 0U;
    for(size_t index = 0U; index < capture_set->sample_count; index++) {
        switch(capture_set->sources[index].status) {
        case TumoSpectrumArchiveSourceUnchanged:
            unchanged++;
            break;
        case TumoSpectrumArchiveSourceChanged:
            changed++;
            break;
        case TumoSpectrumArchiveSourceMissing:
            missing++;
            break;
        case TumoSpectrumArchiveSourceReadError:
            read_error++;
            break;
        case TumoSpectrumArchiveSourceUnverified:
        default:
            unverified++;
            break;
        }
    }
    if(read_error) {
        snprintf(output, output_size, "Sources: %u read error", read_error);
    } else if(missing) {
        snprintf(output, output_size, "Sources: %u missing", missing);
    } else if(changed) {
        snprintf(output, output_size, "Sources: %u changed", changed);
    } else if(unverified) {
        strlcpy(output, "Sources: unverified", output_size);
    } else {
        snprintf(output, output_size, "Sources: %u/%u OK", unchanged, (unsigned)capture_set->sample_count);
    }
}

static bool tumospectrum_capture_set_sources_verified(const TumoSpectrumCaptureSet* capture_set) {
    if(!capture_set || capture_set->sample_count == 0U) return false;
    for(size_t index = 0U; index < capture_set->sample_count; index++) {
        if(capture_set->sources[index].status != TumoSpectrumArchiveSourceUnchanged) return false;
    }
    return true;
}

static void tumospectrum_capture_set_draw(Canvas* canvas, void* context) {
    const TumoSpectrumSetModel* model = context;
    const TumoSpectrumApp* app = model->app;
    const TumoSpectrumCaptureSet* capture_set = &app->capture_set;
    char line[64];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, "Capture Set");
    tumospectrum_draw_badge(
        canvas, capture_set->type == TumoSpectrumCaptureSubGhzRaw ? "SUB RAW" : "IR RAW");
    canvas_draw_line(canvas, 0, 15, 127, 15);
    canvas_set_font(canvas, FontSecondary);
    snprintf(line, sizeof(line), "Device: %.18s", capture_set->device_label);
    canvas_draw_str(canvas, 2, 25, line);
    snprintf(line, sizeof(line), "Control: %.17s", capture_set->control_label);
    canvas_draw_str(canvas, 2, 35, line);
    if(capture_set->inferred) {
        tumospectrum_capture_set_source_summary(capture_set, line, sizeof(line));
        canvas_draw_str(canvas, 2, 45, line);
        canvas_draw_str(
            canvas, 2, 53, tumospectrum_replay_class_name(capture_set->inference.replay_class));
        elements_button_center(canvas, "Details");
        elements_button_right(canvas, "More");
    } else {
        snprintf(
            line,
            sizeof(line),
            "Samples %u/%u",
            (unsigned int)capture_set->sample_count,
            TUMOSPECTRUM_SET_MAX_SAMPLES);
        canvas_draw_str(canvas, 2, 45, line);
        canvas_draw_str(
            canvas,
            2,
            53,
            capture_set->sample_count < TUMOSPECTRUM_SET_MIN_SAMPLES ? "Add at least 3 RAW files" :
                                                                       "Ready to infer");
        elements_button_center(canvas, app->smart_capture_set ? "Capture" : "Add");
        if(capture_set->sample_count >= TUMOSPECTRUM_SET_MIN_SAMPLES) {
            elements_button_right(canvas, "Infer");
        }
    }
    elements_button_left(canvas, "Back");
}

static bool tumospectrum_capture_set_input(InputEvent* event, void* context) {
    TumoSpectrumApp* app = context;
    if(event->type != InputTypeShort) return false;
    if(event->key == InputKeyLeft || event->key == InputKeyBack) {
        view_dispatcher_switch_to_view(app->view_dispatcher, app->capture_set_return_view);
        return true;
    }
    if(event->key == InputKeyOk) {
        if(app->capture_set.inferred) {
            tumospectrum_capture_set_show_details(app);
        } else if(app->smart_capture_set && app->smart_capture_frequency_hz != 0U) {
            tumospectrum_start_smart_capture(app, app->smart_capture_frequency_hz);
        } else {
            tumospectrum_capture_set_add_sample(app);
        }
        return true;
    }
    if(event->key == InputKeyRight) {
        if(app->capture_set.inferred) {
            tumospectrum_capture_set_build_actions(app);
            view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSetActions);
        } else if(app->capture_set.sample_count >= TUMOSPECTRUM_SET_MIN_SAMPLES) {
            tumospectrum_capture_set_infer(app);
        }
        return true;
    }
    return false;
}

static const ProtocolProfilePackage* tumospectrum_selected_protocol(const TumoSpectrumApp* app) {
    if(app->selected_protocol_package >= app->protocol_package_count) return NULL;
    return &app->protocol_packages[app->selected_protocol_package];
}

static bool tumospectrum_protocol_has_demo(const ProtocolProfilePackage* package) {
    return package != NULL && (strcmp(package->profile_id, TUMOSPECTRUM_DEMO_PROFILE_ID) == 0 ||
                               strcmp(package->filename, PROTOCOL_PROFILE_DEMO_FILENAME) == 0);
}

static const char* tumospectrum_protocol_status_short(ProtocolProfileStatus status) {
    switch(status) {
    case ProtocolProfileStatusOk:
        return "Match";
    case ProtocolProfileStatusUnsupportedVersion:
        return "Bad version";
    case ProtocolProfileStatusApiMismatch:
        return "API mismatch";
    case ProtocolProfileStatusUnsafeProfile:
        return "Unsafe profile";
    case ProtocolProfileStatusUnsupportedCapture:
        return "RAW only";
    case ProtocolProfileStatusNotReceiveOnly:
        return "RX gate failed";
    case ProtocolProfileStatusStableMismatch:
        return "Stable mismatch";
    case ProtocolProfileStatusChecksumMismatch:
        return "Checksum fail";
    case ProtocolProfileStatusNoMatch:
        return "No match";
    case ProtocolProfileStatusInvalidArgument:
    default:
        return "Invalid input";
    }
}

static void tumospectrum_protocol_observation_callback(
    const TumoSpectrumProtocolObservation* observation,
    void* context) {
    TumoSpectrumApp* app = context;
    app->protocol_observation = *observation;
    app->protocol_result_status = ProtocolProfileStatusOk;
    app->has_protocol_observation = true;
    app->protocol_demo_result = false;
    const ProtocolProfilePackage* package = tumospectrum_selected_protocol(app);
    if(package != NULL && (observation->match_count == 1U || observation->changed_mask != 0U)) {
        protocol_profile_observation_append(
            app->storage,
            package,
            &observation->decode,
            observation->changed_mask,
            observation->match_count);
    }
    tumospectrum_refresh_protocol(app);
}

static void tumospectrum_protocol_draw(Canvas* canvas, void* context) {
    const TumoSpectrumProtocolModel* model = context;
    const TumoSpectrumApp* app = model->app;
    const ProtocolProfilePackage* package = tumospectrum_selected_protocol(app);
    const bool listening = tumospectrum_protocol_runtime_is_listening(app->protocol_runtime);
    const int32_t rssi_dbm = (int32_t)tumospectrum_protocol_runtime_rssi(app->protocol_runtime);
    char line[64];
    char badge[8];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, "Protocol RX");
    const char* badge_text = "READY";
    if(listening && app->has_protocol_observation) {
        const uint32_t visible_count = app->protocol_observation.match_count > 999U ?
                                           999U :
                                           app->protocol_observation.match_count;
        snprintf(badge, sizeof(badge), "L#%lu", (unsigned long)visible_count);
        badge_text = badge;
    } else if(listening) {
        badge_text = "LIVE";
    } else if(app->protocol_demo_result) {
        badge_text = "DEMO";
    }
    tumospectrum_draw_badge(canvas, badge_text);
    canvas_draw_line(canvas, 0, 15, 127, 15);
    canvas_set_font(canvas, FontSecondary);

    if(package == NULL) {
        canvas_draw_str(canvas, 2, 29, "No .tproto profiles");
        canvas_draw_str(canvas, 2, 41, "Install FW Packages");
        elements_button_left(canvas, "Back");
        return;
    }
    snprintf(line, sizeof(line), "%.20s", package->name[0] ? package->name : package->filename);
    canvas_draw_str(canvas, 2, 23, line);
    if(package->status != ProtocolProfileStatusOk) {
        canvas_draw_str(canvas, 2, 36, protocol_profile_status_name(package->status));
        canvas_draw_str(canvas, 2, 47, "Check profile / API");
        elements_button_left(canvas, "Back");
        if(!tumospectrum_protocol_has_demo(package)) elements_button_right(canvas, "Delete");
        return;
    }

    snprintf(
        line,
        sizeof(line),
        "%lu.%03luM %ub %lddB",
        (unsigned long)(package->profile.frequency_hz / 1000000U),
        (unsigned long)((package->profile.frequency_hz / 1000U) % 1000U),
        package->profile.bit_count,
        (long)rssi_dbm);
    canvas_draw_str(canvas, 2, 32, line);
    if(app->has_protocol_observation) {
        const uint8_t digits = (uint8_t)((app->protocol_observation.decode.bit_count + 3U) / 4U);
        snprintf(
            line,
            sizeof(line),
            "V 0x%0*llX",
            digits,
            (unsigned long long)app->protocol_observation.decode.value);
        canvas_draw_str(canvas, 2, 41, line);
        snprintf(
            line,
            sizeof(line),
            "D 0x%0*llX",
            digits,
            (unsigned long long)app->protocol_observation.changed_mask);
        canvas_draw_str(canvas, 2, 50, line);
    } else {
        const ProtocolProfileStatus decode_status =
            listening ? tumospectrum_protocol_runtime_decode_status(app->protocol_runtime) :
                        app->protocol_result_status;
        canvas_draw_str(
            canvas,
            2,
            41,
            listening ? "Waiting for match..." :
                        tumospectrum_protocol_radio_status_name(
                            tumospectrum_protocol_runtime_status(app->protocol_runtime)));
        snprintf(
            line,
            sizeof(line),
            "%s P%u",
            tumospectrum_protocol_status_short(decode_status),
            tumospectrum_protocol_runtime_pulse_count(app->protocol_runtime));
        canvas_draw_str(canvas, 2, 50, line);
    }
    elements_button_left(canvas, "Back");
    elements_button_center(canvas, listening ? "Stop" : "Start");
    if(!listening) {
        elements_button_right(canvas, tumospectrum_protocol_has_demo(package) ? "Demo" : "Delete");
    }
}

static void tumospectrum_protocol_delete(TumoSpectrumApp* app) {
    const ProtocolProfilePackage* package = tumospectrum_selected_protocol(app);
    if(package == NULL || tumospectrum_protocol_has_demo(package)) return;

    char prompt[64];
    snprintf(
        prompt,
        sizeof(prompt),
        "Delete %.18s?",
        package->name[0] ? package->name : package->filename);
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Delete profile?", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, prompt, 64, 26, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, "Delete", NULL, "Keep");
    const DialogMessageButton result = dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
    if(result != DialogMessageButtonLeft) return;

    if(protocol_profile_package_delete(app->storage, package)) {
        notification_message(app->notification, &tumospectrum_sequence_ok);
        tumospectrum_open_protocol_profiles(app);
    } else {
        notification_message(app->notification, &tumospectrum_sequence_error);
        dialog_message_show_storage_error(app->dialogs, "Cannot delete\nprofile");
    }
}

static void tumospectrum_protocol_demo(TumoSpectrumApp* app) {
    const ProtocolProfilePackage* package = tumospectrum_selected_protocol(app);
    if(package == NULL || package->status != ProtocolProfileStatusOk ||
       !tumospectrum_protocol_has_demo(package)) {
        return;
    }

    int32_t* pulses = malloc(sizeof(int32_t) * ProtocolProfileMaximumCapturePulses);
    if(pulses == NULL) {
        app->protocol_result_status = ProtocolProfileStatusInvalidArgument;
        app->has_protocol_observation = false;
        app->protocol_demo_result = true;
        tumospectrum_refresh_protocol(app);
        return;
    }
    ProtocolProfileCaptureInfo capture_info = {0};
    ProtocolProfileDecodeResult decode = {0};
    ProtocolProfileStatus status = protocol_profile_capture_load(
        app->storage,
        PROTOCOL_PROFILE_DEMO_CAPTURE,
        pulses,
        ProtocolProfileMaximumCapturePulses,
        &capture_info);
    if(status == ProtocolProfileStatusOk && package->profile.frequency_hz > 0U &&
       capture_info.frequency_hz != package->profile.frequency_hz) {
        status = ProtocolProfileStatusNoMatch;
    } else if(status == ProtocolProfileStatusOk) {
        status = protocol_profile_decode(
            &package->profile, app->current_api, pulses, capture_info.pulse_count, &decode);
    }
    free(pulses);
    app->protocol_result_status = status;
    app->protocol_demo_result = true;
    app->has_protocol_observation = status == ProtocolProfileStatusOk;
    if(app->has_protocol_observation) {
        app->protocol_observation = (TumoSpectrumProtocolObservation){
            .decode = decode,
            .changed_mask = 0U,
            .match_count = 1U,
        };
    }
    notification_message(
        app->notification,
        status == ProtocolProfileStatusOk ? &tumospectrum_sequence_ok :
                                            &tumospectrum_sequence_error);
    tumospectrum_refresh_protocol(app);
}

static bool tumospectrum_protocol_input(InputEvent* event, void* context) {
    TumoSpectrumApp* app = context;
    if(event->type != InputTypeShort) return false;
    const bool listening = tumospectrum_protocol_runtime_is_listening(app->protocol_runtime);
    if(event->key == InputKeyBack || event->key == InputKeyLeft) {
        tumospectrum_protocol_runtime_stop(app->protocol_runtime);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewProfileMenu);
        return true;
    }
    if(event->key == InputKeyOk) {
        if(listening) {
            tumospectrum_protocol_runtime_stop(app->protocol_runtime);
        } else {
            const ProtocolProfilePackage* package = tumospectrum_selected_protocol(app);
            app->has_protocol_observation = false;
            app->protocol_demo_result = false;
            app->protocol_result_status = ProtocolProfileStatusNoMatch;
            tumospectrum_protocol_runtime_start(
                app->protocol_runtime,
                package,
                app->current_api,
                tumospectrum_protocol_observation_callback,
                app);
        }
        tumospectrum_refresh_protocol(app);
        return true;
    }
    if(event->key == InputKeyRight && !listening) {
        if(tumospectrum_protocol_has_demo(tumospectrum_selected_protocol(app))) {
            tumospectrum_protocol_demo(app);
        } else {
            tumospectrum_protocol_delete(app);
        }
        return true;
    }
    return false;
}

static uint32_t tumospectrum_protocol_previous(void* context) {
    TumoSpectrumApp* app = context;
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    return TumoSpectrumViewProfileMenu;
}

static void tumospectrum_protocol_profile_callback(void* context, uint32_t index) {
    TumoSpectrumApp* app = context;
    app->selected_protocol_package = index;
    app->has_protocol_observation = false;
    app->protocol_demo_result = false;
    const ProtocolProfilePackage* package = tumospectrum_selected_protocol(app);
    app->protocol_result_status = package != NULL ? package->status :
                                                    ProtocolProfileStatusInvalidArgument;
    tumospectrum_refresh_protocol(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewProtocol);
}

static void tumospectrum_open_protocol_profiles(TumoSpectrumApp* app) {
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    app->protocol_package_count = protocol_profile_packages_load(
        app->storage, app->current_api, app->protocol_packages, ProtocolProfileMaximumProfiles);
    submenu_reset(app->profile_menu);
    submenu_set_header(app->profile_menu, "Protocol Profiles");
    if(app->protocol_package_count == 0U) {
        submenu_add_item(
            app->profile_menu,
            "No profiles installed",
            ProtocolProfileMaximumProfiles,
            tumospectrum_protocol_profile_callback,
            app);
    } else {
        for(size_t index = 0U; index < app->protocol_package_count; index++) {
            const ProtocolProfilePackage* package = &app->protocol_packages[index];
            char label[48];
            snprintf(
                label,
                sizeof(label),
                "%s%s",
                package->name[0] ? package->name : package->filename,
                package->status == ProtocolProfileStatusOk ? "" : " [blocked]");
            submenu_add_item(
                app->profile_menu,
                label,
                (uint32_t)index,
                tumospectrum_protocol_profile_callback,
                app);
        }
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewProfileMenu);
}

static void tumospectrum_tick(void* context) {
    TumoSpectrumApp* app = context;
    tumospectrum_archive_job_finish(app);
    if(app->envelope) {
        tumospectrum_envelope_tick(app->envelope);
        tumospectrum_refresh_envelope(app);
    }
    if(tumospectrum_band_map_is_running(app->band_map)) {
        tumospectrum_band_map_tick(app->band_map);
        tumospectrum_refresh_band_map(app);
    }
    if(tumospectrum_protocol_runtime_is_listening(app->protocol_runtime)) {
        tumospectrum_protocol_runtime_tick(app->protocol_runtime);
        tumospectrum_refresh_protocol(app);
    }
}

static uint32_t tumospectrum_band_map_previous(void* context) {
    TumoSpectrumApp* app = context;
    tumospectrum_band_map_stop(app->band_map);
    return TumoSpectrumViewMenu;
}

static uint32_t tumospectrum_result_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewMenu;
}

static uint32_t tumospectrum_actions_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewResult;
}

static uint32_t tumospectrum_set_actions_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewCaptureSet;
}

static uint32_t tumospectrum_capture_set_previous(void* context) {
    const TumoSpectrumApp* app = context;
    return app->capture_set_return_view;
}

static uint32_t tumospectrum_capture_sets_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewMenu;
}

static uint32_t tumospectrum_source_check_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewCaptureSet;
}

static uint32_t tumospectrum_text_previous_menu(void* context) {
    UNUSED(context);
    return TumoSpectrumViewMenu;
}

static uint32_t tumospectrum_text_previous_capture_sets(void* context) {
    UNUSED(context);
    return TumoSpectrumViewCaptureSets;
}

static uint32_t tumospectrum_text_previous_source_check(void* context) {
    UNUSED(context);
    return TumoSpectrumViewSourceCheck;
}

static uint32_t tumospectrum_text_previous_result(void* context) {
    UNUSED(context);
    return TumoSpectrumViewResult;
}

static uint32_t tumospectrum_text_previous_set(void* context) {
    UNUSED(context);
    return TumoSpectrumViewCaptureSet;
}

static uint32_t tumospectrum_note_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewResult;
}

static uint32_t tumospectrum_set_input_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewMenu;
}

static uint32_t tumospectrum_profile_name_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewSetActions;
}

static bool tumospectrum_back(void* context) {
    TumoSpectrumApp* app = context;
    if(app->archive_worker) {
        app->archive_cancel_requested = true;
        furi_thread_flags_set(
            furi_thread_get_id(app->archive_worker), TUMOSPECTRUM_ARCHIVE_CANCEL_FLAG);
        return true;
    }
    tumospectrum_band_map_stop(app->band_map);
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

static void tumospectrum_show_text(
    TumoSpectrumApp* app,
    const char* title,
    const char* body,
    uint32_t return_view) {
    furi_string_reset(app->text);
    if(title && title[0]) furi_string_cat_printf(app->text, "%s\n\n", title);
    furi_string_cat(app->text, body ? body : "");
    text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
    text_box_set_focus(app->text_box, TextBoxFocusStart);
    view_set_previous_callback(
        text_box_get_view(app->text_box),
        return_view == TumoSpectrumViewMenu       ? tumospectrum_text_previous_menu :
        return_view == TumoSpectrumViewCaptureSets ? tumospectrum_text_previous_capture_sets :
        return_view == TumoSpectrumViewSourceCheck ? tumospectrum_text_previous_source_check :
        return_view == TumoSpectrumViewCaptureSet ? tumospectrum_text_previous_set :
                                                    tumospectrum_text_previous_result);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewText);
}

static TumoSpectrumStatus tumospectrum_parse_selected(
    TumoSpectrumApp* app,
    TumoSpectrumCaptureType requested,
    const char* path,
    TumoSpectrumCapture* destination) {
    if(requested == TumoSpectrumCaptureSubGhzRaw ||
       requested == TumoSpectrumCaptureSubGhzDecoded) {
        return tumospectrum_parse_subghz(app->storage, path, destination);
    }
    if(requested == TumoSpectrumCaptureInfraredRaw ||
       requested == TumoSpectrumCaptureInfraredParsed) {
        return tumospectrum_parse_infrared(app->storage, path, destination);
    }
    if(requested == TumoSpectrumCaptureTumoScope) {
        return tumospectrum_parse_tumoscope(app->storage, path, destination);
    }
    return TumoSpectrumStatusUnsupported;
}

static bool tumospectrum_select_file(
    TumoSpectrumApp* app,
    TumoSpectrumCaptureType requested,
    TumoSpectrumCapture* destination) {
    const char* extension = NULL;
    const char* base_path = NULL;
    const Icon* icon = NULL;
    if(requested == TumoSpectrumCaptureSubGhzRaw ||
       requested == TumoSpectrumCaptureSubGhzDecoded) {
        extension = ".sub";
        base_path = TUMOSPECTRUM_SUBGHZ_DIR;
        icon = &I_sub1_10px;
    } else if(
        requested == TumoSpectrumCaptureInfraredRaw ||
        requested == TumoSpectrumCaptureInfraredParsed) {
        extension = ".ir";
        base_path = TUMOSPECTRUM_INFRARED_DIR;
        icon = &I_ir_10px;
    } else {
        extension = ".vcd";
        base_path = TUMOSPECTRUM_SCOPE_DIR;
        icon = &I_file_10px;
    }

    FuriString* path = furi_string_alloc_set(base_path);
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, extension, icon);
    options.base_path = base_path;
    const bool selected = dialog_file_browser_show(app->dialogs, path, path, &options);
    if(selected) {
        tumospectrum_parse_selected(app, requested, furi_string_get_cstr(path), destination);
    }
    furi_string_free(path);
    return selected;
}

static void tumospectrum_present_capture(TumoSpectrumApp* app) {
    memset(&app->compared, 0, sizeof(app->compared));
    memset(&app->comparison, 0, sizeof(app->comparison));
    app->report_path[0] = '\0';
    app->result_page = 0U;
    tumospectrum_refresh_result(app);
    notification_message(
        app->notification,
        app->capture.status == TumoSpectrumStatusOk ? &tumospectrum_sequence_ok :
                                                      &tumospectrum_sequence_error);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewResult);
}

static void tumospectrum_load_capture_path(
    TumoSpectrumApp* app,
    TumoSpectrumCaptureType requested,
    const char* path) {
    tumospectrum_parse_selected(app, requested, path, &app->capture);
    tumospectrum_present_capture(app);
}

static void tumospectrum_open_capture(TumoSpectrumApp* app, TumoSpectrumCaptureType requested) {
    if(!tumospectrum_select_file(app, requested, &app->capture)) return;
    tumospectrum_present_capture(app);
}

static void tumospectrum_start_capture_route(
    TumoSpectrumApp* app,
    TumoSpectrumCaptureType type,
    TumoSpectrumCaptureResume resume,
    uint32_t frequency_hz) {
    const char* target = type == TumoSpectrumCaptureSubGhzRaw ? "Sub-GHz" : "Infrared";
    FuriString* self_path = furi_string_alloc();
    const bool self_found = loader_get_application_launch_path(app->loader, self_path);
    if(!self_found ||
       !tumospectrum_capture_flow_prepare_route(app->storage, type, resume, frequency_hz)) {
        furi_string_free(self_path);
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Capture",
            self_found ? "Could not prepare the SD capture snapshot." :
                         "Could not resolve the TumoSpectrum app path.",
            TumoSpectrumViewMenu);
        return;
    }

    char launch_argument[48];
    const char* argument = TUMOSPECTRUM_CAPTURE_LAUNCH_ARG;
    if(resume == TumoSpectrumCaptureResumeBandMap) {
        const int length = snprintf(
            launch_argument,
            sizeof(launch_argument),
            TUMOSPECTRUM_CAPTURE_LAUNCH_ARG ":%lu",
            (unsigned long)frequency_hz);
        if(length <= 0 || (size_t)length >= sizeof(launch_argument)) {
            furi_string_free(self_path);
            notification_message(app->notification, &tumospectrum_sequence_error);
            return;
        }
        argument = launch_argument;
    }

    tumospectrum_band_map_stop(app->band_map);
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    loader_clear_launch_queue(app->loader);
    loader_enqueue_launch(app->loader, target, argument, LoaderDeferredLaunchFlagGui);
    loader_enqueue_launch(
        app->loader, furi_string_get_cstr(self_path), NULL, LoaderDeferredLaunchFlagGui);
    furi_string_free(self_path);
    view_dispatcher_stop(app->view_dispatcher);
}

static void tumospectrum_start_capture(TumoSpectrumApp* app, TumoSpectrumCaptureType type) {
    tumospectrum_start_capture_route(app, type, TumoSpectrumCaptureResumeResult, 0U);
}

static void tumospectrum_start_smart_capture(TumoSpectrumApp* app, uint32_t frequency_hz) {
    tumospectrum_start_capture_route(
        app, TumoSpectrumCaptureSubGhzRaw, TumoSpectrumCaptureResumeBandMap, frequency_hz);
}

static void tumospectrum_capture_set_add_sample(TumoSpectrumApp* app) {
    TumoSpectrumCaptureSet* capture_set = &app->capture_set;
    if(capture_set->sample_count >= TUMOSPECTRUM_SET_MAX_SAMPLES) {
        tumospectrum_show_text(
            app,
            "Capture Set",
            "This set already contains the maximum of four captures.",
            TumoSpectrumViewCaptureSet);
        return;
    }

    TumoSpectrumCapture* sample = &capture_set->samples[capture_set->sample_count];
    memset(sample, 0, sizeof(*sample));
    if(!tumospectrum_select_file(app, capture_set->type, sample)) return;
    if(sample->status != TumoSpectrumStatusOk || sample->type != capture_set->type ||
       !tumospectrum_type_has_timings(sample->type)) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "RAW Required",
            "Select a saved RAW capture. Decoded key files do not contain the timing sequence required for inference.",
            TumoSpectrumViewCaptureSet);
        memset(sample, 0, sizeof(*sample));
        return;
    }
    for(size_t index = 0U; index < capture_set->sample_count; index++) {
        if(strcmp(capture_set->samples[index].path, sample->path) == 0) {
            notification_message(app->notification, &tumospectrum_sequence_error);
            tumospectrum_show_text(
                app,
                "Duplicate Capture",
                "Choose a different recording. Reusing one file would produce a misleading stability score.",
                TumoSpectrumViewCaptureSet);
            memset(sample, 0, sizeof(*sample));
            return;
        }
    }

    if(!tumospectrum_capture_set_fingerprint_source(
           app->storage, sample, &capture_set->sources[capture_set->sample_count])) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Capture Changed",
            "Could not verify the selected file. It was not added to this set.",
            TumoSpectrumViewCaptureSet);
        memset(sample, 0, sizeof(*sample));
        return;
    }

    capture_set->sample_count++;
    capture_set->inferred = false;
    memset(&capture_set->inference, 0, sizeof(capture_set->inference));
    app->set_profile_path[0] = '\0';
    app->set_report_path[0] = '\0';
    tumospectrum_refresh_set(app);
    notification_message(app->notification, &tumospectrum_sequence_ok);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
}

static bool tumospectrum_capture_set_fingerprint_source(
    Storage* storage,
    const TumoSpectrumCapture* sample,
    TumoSpectrumArchiveSource* source) {
    if(!storage || !sample || !source || sample->status != TumoSpectrumStatusOk ||
       !sample->path[0]) {
        return false;
    }
    uint32_t actual_size = 0U;
    uint8_t digest[TUMOSPECTRUM_ARCHIVE_DIGEST_SIZE];
    if(!tumospectrum_storage_hash_source(storage, sample->path, digest, &actual_size) ||
       actual_size != sample->file_size) {
        return false;
    }
    memset(source, 0, sizeof(*source));
    source->fingerprinted = true;
    source->size = actual_size;
    memcpy(source->sha256, digest, sizeof(digest));
    source->status = TumoSpectrumArchiveSourceUnchanged;
    return true;
}

static void tumospectrum_capture_set_infer(TumoSpectrumApp* app) {
    TumoSpectrumCaptureSet* capture_set = &app->capture_set;
    capture_set->inference =
        tumospectrum_infer_captures(capture_set->samples, capture_set->sample_count);
    if(!capture_set->inference.compatible) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Inference Failed",
            "The RAW captures are not compatible. Use recordings of the same control at the same frequency and signal family.",
            TumoSpectrumViewCaptureSet);
        return;
    }

    capture_set->inferred = true;
    if(!tumospectrum_archive_job_start(
           app,
           TumoSpectrumArchiveJobSave,
           NULL,
           app->capture_set_return_view)) {
        capture_set->inferred = false;
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Save Failed",
            "The archive save could not start. Check the SD card and try again.",
            TumoSpectrumViewCaptureSet);
    }
}

static void tumospectrum_capture_set_show_details(TumoSpectrumApp* app) {
    tumospectrum_storage_build_set_text(&app->capture_set, app->text);
    text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
    text_box_set_focus(app->text_box, TextBoxFocusStart);
    view_set_previous_callback(text_box_get_view(app->text_box), tumospectrum_text_previous_set);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewText);
}

static void tumospectrum_capture_set_send(TumoSpectrumApp* app) {
    if(!app->set_report_path[0] || !storage_file_exists(app->storage, app->set_report_path)) {
        tumospectrum_show_text(
            app,
            "Companion",
            "No JSON report is available for this set. Export its text report or create a new analysis.",
            TumoSpectrumViewCaptureSet);
        return;
    }
    const char* report_path = app->set_report_path;
    const char* filename = strrchr(report_path, '/');
    filename = filename ? filename + 1U : report_path;
    char payload[BT_APP_BRIDGE_V2_PAYLOAD_LEN_MAX + 1U];
    const int length = snprintf(
        payload,
        sizeof(payload),
        "schema=2;file=%s;kind=capture_set;samples=%u;stable=%u",
        filename,
        (unsigned int)app->capture_set.sample_count,
        app->capture_set.inference.stable_percent);
    const bool success =
        app->bt && length > 0 && (size_t)length < sizeof(payload) &&
        bt_app_bridge_send_text_v2(
            app->bt, TUMOSPECTRUM_BRIDGE_APP_ID, TUMOSPECTRUM_BRIDGE_COMMAND, 0U, 0U, payload);
    notification_message(
        app->notification, success ? &tumospectrum_sequence_ok : &tumospectrum_sequence_error);
    tumospectrum_show_text(
        app,
        "Companion",
        success ? "Capture-set report announced over FAB2." :
                  "The report is saved, but no FAB2 link accepted the announcement.",
        TumoSpectrumViewCaptureSet);
}

static void tumospectrum_capture_set_clear_session(TumoSpectrumApp* app) {
    if(!app->smart_capture_set) return;
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Clear Smart Set?", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(
        message,
        "Forget the current\nBand Map capture list?\nRAW files stay on SD.",
        64,
        28,
        AlignCenter,
        AlignCenter);
    dialog_message_set_buttons(message, "Clear", NULL, "Keep");
    const DialogMessageButton result = dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
    if(result != DialogMessageButtonLeft) return;

    if(tumospectrum_band_session_clear(app->storage)) {
        app->smart_capture_set = false;
        app->smart_capture_frequency_hz = 0U;
        app->smart_capture_sample_count = 0U;
        memset(&app->capture_set, 0, sizeof(app->capture_set));
        notification_message(app->notification, &tumospectrum_sequence_ok);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewMenu);
    } else {
        notification_message(app->notification, &tumospectrum_sequence_error);
        dialog_message_show_storage_error(app->dialogs, "Cannot clear\nsession");
    }
}

enum {
    SensorBegin = 0x5000,
    SensorValue,
    SensorAnalyze = 0x5010,
    SensorExport,
    SensorAbout,
    SensorDone,
    SensorEdit,
    SensorCandidateBase = 0x5100,
};
static uint32_t tumospectrum_sensor_previous(void* context) {
    UNUSED(context);
    return TumoSpectrumViewSensorMenu;
}
static uint32_t tumospectrum_sensor_parent(void* context) {
    UNUSED(context);
    return TumoSpectrumViewSetActions;
}
static void tumospectrum_sensor_action(void* context, uint32_t event) {
    view_dispatcher_send_custom_event(((TumoSpectrumApp*)context)->view_dispatcher, event);
}
static void tumospectrum_sensor_menu(TumoSpectrumApp* app) {
    submenu_reset(app->sensor_menu);
    submenu_set_header(app->sensor_menu, "Sensor Helper");
    for(unsigned i = 0; i < 4; i++) {
        char label[48];
        int32_t mag = abs(app->sensor_values[i]);
        if(app->sensor_entered & (1U << i))
            snprintf(
                label,
                sizeof(label),
                "%u %s: %s%ld.%ld",
                i + 1,
                i == 3 ? "Check" : "Train",
                app->sensor_values[i] < 0 ? "-" : "",
                (long)(mag / 10),
                (long)(mag % 10));
        else
            snprintf(label, sizeof(label), "%u %s: not set", i + 1, i == 3 ? "Check" : "Train");
        submenu_add_item(
            app->sensor_menu, label, SensorValue + i, tumospectrum_sensor_action, app);
    }
    submenu_add_item(
        app->sensor_menu, "Find hypotheses", SensorAnalyze, tumospectrum_sensor_action, app);
    submenu_add_item(
        app->sensor_menu, "Export report", SensorExport, tumospectrum_sensor_action, app);
    submenu_add_item(
        app->sensor_menu, "How to measure", SensorAbout, tumospectrum_sensor_action, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSensorMenu);
}
static void tumospectrum_sensor_results_menu(TumoSpectrumApp* app) {
    submenu_reset(app->sensor_menu);
    submenu_set_header(app->sensor_menu, "Hypotheses");
    for(unsigned i = 0; i < app->sensor_result.count; i++) {
        const SensorCandidate* c = &app->sensor_result.candidates[i];
        char label[48];
        snprintf(
            label,
            sizeof(label),
            "%u %s / %u..%u",
            i + 1,
            c->holdout_match ? "MATCH" : "FAIL",
            c->start,
            c->start + c->width - 1);
        submenu_add_item(
            app->sensor_menu, label, SensorCandidateBase + i, tumospectrum_sensor_action, app);
    }
    submenu_add_item(
        app->sensor_menu, "Measurements", SensorEdit, tumospectrum_sensor_action, app);
    submenu_add_item(
        app->sensor_menu, "Export full report", SensorExport, tumospectrum_sensor_action, app);
    submenu_add_item(
        app->sensor_menu, "Scope / limits", SensorAbout, tumospectrum_sensor_action, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSensorMenu);
}
static void tumospectrum_sensor_text(TumoSpectrumApp* app, const char* text) {
    if(text != furi_string_get_cstr(app->text)) furi_string_set(app->text, text);
    text_box_reset(app->text_box);
    text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
    view_set_previous_callback(text_box_get_view(app->text_box), tumospectrum_sensor_previous);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewText);
}
static void tumospectrum_sensor_number(void* context, int32_t value) {
    TumoSpectrumApp* app = context;
    app->sensor_values[app->sensor_selected] = value;
    view_dispatcher_send_custom_event(app->view_dispatcher, SensorDone);
}
static bool tumospectrum_sensor_event(void* context, uint32_t event) {
    TumoSpectrumApp* app = context;
    if(event == SensorBegin) {
        app->sensor_entered = 0;
        app->sensor_result.count = 0;
        memset(app->sensor_values, 0, sizeof(app->sensor_values));
        furi_string_reset(app->sensor_report);
        tumospectrum_sensor_menu(app);
    } else if(event >= SensorValue && event < SensorValue + 4) {
        app->sensor_selected = event - SensorValue;
        snprintf(
            app->sensor_header,
            sizeof(app->sensor_header),
            "Sample %u: value x10",
            app->sensor_selected + 1);
        number_input_set_header_text(app->sensor_input, app->sensor_header);
        number_input_set_result_callback(
            app->sensor_input,
            tumospectrum_sensor_number,
            app,
            app->sensor_values[app->sensor_selected],
            -1000000,
            1000000);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSensorInput);
    } else if(event == SensorDone) {
        app->sensor_entered |= 1U << app->sensor_selected;
        app->sensor_result.count = 0;
        furi_string_reset(app->sensor_report);
        tumospectrum_sensor_menu(app);
    } else if(event == SensorAnalyze) {
        SensorObservation samples[4] = {0};
        uint8_t bits = 0;
        if(app->sensor_entered != 15 ||
           !tumospectrum_sensor_decode(&app->capture_set, samples, &bits)) {
            tumospectrum_sensor_text(
                app,
                "Need four short, complete\nRAW files from one sensor,\nsame frequency / preset,\nand four measured values.\nNo hypothesis generated.");
            return true;
        }
        for(unsigned i = 0; i < 4; i++)
            samples[i].measured10 = app->sensor_values[i];
        SensorFitResult result;
        if(!sensor_fit(samples, bits, &result)) {
            tumospectrum_sensor_text(
                app,
                "No matching hypothesis.\nNeed distinct training\nvalues or another encoding.");
            return true;
        }
        furi_string_printf(
            app->sensor_report,
            "Sensor hypotheses v1\n%lu fits; showing %u\n\nNot a proven decoder.\nFirst 3 samples train;\n4th is held out.\n\n",
            result.total,
            result.count);
        for(unsigned i = 0; i < 4; i++)
            furi_string_cat_printf(
                app->sensor_report,
                "Sample %u (x10): %ld\n%s\n",
                i + 1,
                (long)app->sensor_values[i],
                app->capture_set.samples[i].path);
        for(unsigned i = 0; i < result.count; i++) {
            const SensorCandidate* c = &result.candidates[i];
            char description[192];
            if(sensor_candidate_text(
                   c, i + 1, app->sensor_values[3], description, sizeof(description)))
                furi_string_cat_printf(app->sensor_report, "\n%s", description);
        }
        app->sensor_result = result;
        tumospectrum_sensor_results_menu(app);
    } else if(event >= SensorCandidateBase && event < (uint32_t)SensorCandidateBase + app->sensor_result.count) {
        char description[192];
        unsigned index = event - SensorCandidateBase;
        if(sensor_candidate_text(
               &app->sensor_result.candidates[index],
               index + 1,
               app->sensor_values[3],
               description,
               sizeof(description)))
            tumospectrum_sensor_text(app, description);
    } else if(event == SensorEdit) {
        tumospectrum_sensor_menu(app);
    } else if(event == SensorExport) {
        if(furi_string_empty(app->sensor_report)) {
            tumospectrum_sensor_text(app, "Analyze measurements first.");
            return true;
        }
        FuriString* path = furi_string_alloc();
        File* file = storage_file_alloc(app->storage);
        bool ok = false;
        for(unsigned i = 0; i < 1000; i++) {
            furi_string_printf(path, TUMOSPECTRUM_REPORT_DIR "/sensor_%03u.txt", i);
            if(storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_NEW)) {
                ok = storage_file_write(
                         file,
                         furi_string_get_cstr(app->sensor_report),
                         furi_string_size(app->sensor_report)) ==
                         furi_string_size(app->sensor_report) &&
                     storage_file_sync(file);
                ok = storage_file_close(file) && ok;
                if(!ok) storage_common_remove(app->storage, furi_string_get_cstr(path));
                break;
            }
            FS_Error error = storage_file_get_error(file);
            storage_file_close(file);
            if(error != FSE_EXIST) break;
        }
        storage_file_free(file);
        if(ok) furi_string_printf(app->text, "Report saved:\n%s", furi_string_get_cstr(path));
        tumospectrum_sensor_text(
            app,
            ok ? furi_string_get_cstr(app->text) :
                 "Report save failed.\nCheck SD / report limit.");
        furi_string_free(path);
    } else if(event == SensorAbout)
        tumospectrum_sensor_text(
            app,
            "Sensor Helper\n\nUse four recordings of one sensor with known measurements in the same unit.\n\nEnter value x10: 24.5 C -> 245. First three must differ. The fourth validates, never trains.\n\nSearch: 4..16-bit fields, signed/unsigned, 16-bit byte order, scales 0.1 / 1 / 10 with an offset.\n\nFits can be accidental. Confirm with more recordings. No TX or automatic protocol installation.");
    else
        return false;
    return true;
}

static void tumospectrum_capture_set_action_callback(void* context, uint32_t index) {
    TumoSpectrumApp* app = context;
    switch(index) {
    case TumoSpectrumSetActionSensorHelper:
        view_dispatcher_send_custom_event(app->view_dispatcher, SensorBegin);
        break;
    case TumoSpectrumSetActionCreateProfile:
        tumospectrum_capture_set_begin_profile(app);
        break;
    case TumoSpectrumSetActionCompanion:
        tumospectrum_capture_set_send(app);
        break;
    case TumoSpectrumSetActionHandoff:
        if(app->capture_set.inference.replay_class == TumoSpectrumReplayStaticLike &&
           app->capture_set.sample_count > 0U) {
            tumospectrum_handoff_capture(
                app, &app->capture_set.samples[0], TUMOSPECTRUM_LATEST_SET_ARG);
        }
        break;
    case TumoSpectrumSetActionDetails:
        tumospectrum_capture_set_show_details(app);
        break;
    case TumoSpectrumSetActionClearSession:
        tumospectrum_capture_set_clear_session(app);
        break;
    case TumoSpectrumSetActionCheckSources:
        if(!tumospectrum_archive_job_start(
               app,
               TumoSpectrumArchiveJobCheck,
               NULL,
               app->capture_set_return_view)) {
            notification_message(app->notification, &tumospectrum_sequence_error);
        }
        break;
    case TumoSpectrumSetActionExportReport:
        {
            char exported_path[TUMOSPECTRUM_PATH_SIZE];
            if(tumospectrum_storage_export_set_report(
                   app->storage,
                   &app->capture_set,
                   exported_path,
                   sizeof(exported_path))) {
                furi_string_printf(app->text, "Report saved:\n%s", exported_path);
            tumospectrum_show_text(
                app, "Report Export", furi_string_get_cstr(app->text), TumoSpectrumViewCaptureSet);
            notification_message(app->notification, &tumospectrum_sequence_ok);
            } else {
                notification_message(app->notification, &tumospectrum_sequence_error);
                tumospectrum_show_text(
                    app,
                    "Report Export",
                    "Could not create a new report. Existing files were not overwritten.",
                    TumoSpectrumViewCaptureSet);
            }
        }
        break;
    default:
        break;
    }
}

static void tumospectrum_capture_set_build_actions(TumoSpectrumApp* app) {
    submenu_reset(app->set_actions);
    submenu_set_header(app->set_actions, "Capture Set Actions");
    if(app->capture_set.type == TumoSpectrumCaptureSubGhzRaw && app->capture_set.sample_count == 4)
        submenu_add_item(
            app->set_actions,
            "Sensor Helper",
            TumoSpectrumSetActionSensorHelper,
            tumospectrum_capture_set_action_callback,
            app);
    if(app->capture_set.type == TumoSpectrumCaptureSubGhzRaw && app->capture_set.inferred &&
       app->capture_set.inference.compatible &&
       app->capture_set.sample_count >= TUMOSPECTRUM_SET_MIN_SAMPLES) {
        submenu_add_item(
            app->set_actions,
            "Create Live Profile",
            TumoSpectrumSetActionCreateProfile,
            tumospectrum_capture_set_action_callback,
            app);
    }
    submenu_add_item(
        app->set_actions,
        "Send to Companion",
        TumoSpectrumSetActionCompanion,
        tumospectrum_capture_set_action_callback,
        app);
    if(app->capture_set.inference.replay_class == TumoSpectrumReplayStaticLike &&
       app->capture_set.sample_count > 0U) {
        submenu_add_item(
            app->set_actions,
            app->capture_set.type == TumoSpectrumCaptureSubGhzRaw ? "Open Source in Sub-GHz" :
                                                                    "Open Source in Infrared",
            TumoSpectrumSetActionHandoff,
            tumospectrum_capture_set_action_callback,
            app);
    }
    submenu_add_item(
        app->set_actions,
        "Profile Details",
        TumoSpectrumSetActionDetails,
        tumospectrum_capture_set_action_callback,
        app);
    submenu_add_item(
        app->set_actions,
        "Check source files",
        TumoSpectrumSetActionCheckSources,
        tumospectrum_capture_set_action_callback,
        app);
    submenu_add_item(
        app->set_actions,
        "Export report",
        TumoSpectrumSetActionExportReport,
        tumospectrum_capture_set_action_callback,
        app);
    if(app->smart_capture_set) {
        submenu_add_item(
            app->set_actions,
            "Clear Smart Session",
            TumoSpectrumSetActionClearSession,
            tumospectrum_capture_set_action_callback,
            app);
    }
}

static void tumospectrum_source_check_callback(void* context, uint32_t index) {
    TumoSpectrumApp* app = context;
    if(index < app->capture_set.sample_count) {
        const TumoSpectrumCapture* sample = &app->capture_set.samples[index];
        const TumoSpectrumArchiveSource* source = &app->capture_set.sources[index];
        furi_string_printf(
            app->text,
            "Source %u\nStatus: %s\n\n%s\n\nThe saved analysis remains available.",
            (unsigned int)index + 1U,
            tumospectrum_archive_source_status_name(source->status),
            sample->path);
        text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
        text_box_set_focus(app->text_box, TextBoxFocusStart);
        view_set_previous_callback(
            text_box_get_view(app->text_box), tumospectrum_text_previous_source_check);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewText);
    } else {
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
    }
}

static void tumospectrum_capture_set_build_source_menu(TumoSpectrumApp* app) {
    submenu_reset(app->source_menu);
    submenu_set_header(app->source_menu, "Source Check");
    for(size_t index = 0U; index < app->capture_set.sample_count; index++) {
        char label[48];
        snprintf(
            label,
            sizeof(label),
            "%u %.12s %s",
            (unsigned int)index + 1U,
            app->capture_set.samples[index].name[0] ? app->capture_set.samples[index].name :
                                                        "Source",
            tumospectrum_archive_source_status_name(app->capture_set.sources[index].status));
        submenu_add_item(
            app->source_menu,
            label,
            (uint32_t)index,
            tumospectrum_source_check_callback,
            app);
    }
    submenu_add_item(
        app->source_menu,
        "Back to set",
        TUMOSPECTRUM_SET_MAX_SAMPLES + 1U,
        tumospectrum_source_check_callback,
        app);
}

static void tumospectrum_capture_set_profile_done(void* context) {
    TumoSpectrumApp* app = context;
    ProtocolProfilePackage built = {0};
    const TumoSpectrumProfileBuildStatus build_status = tumospectrum_profile_builder_build(
        &app->capture_set, app->profile_name_buffer, app->current_api, &built);
    if(build_status != TumoSpectrumProfileBuildOk) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Profile Rejected",
            tumospectrum_profile_builder_status_name(build_status),
            TumoSpectrumViewCaptureSet);
        return;
    }

    char saved_path[TUMOSPECTRUM_PATH_SIZE];
    if(!protocol_profile_package_save(app->storage, &built, saved_path, sizeof(saved_path))) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Save Failed",
            "The profile is valid, but its atomic SD save failed. Check the SD card and retry.",
            TumoSpectrumViewCaptureSet);
        return;
    }

    tumospectrum_open_protocol_profiles(app);
    size_t selected = app->protocol_package_count;
    for(size_t index = 0U; index < app->protocol_package_count; index++) {
        if(strcmp(app->protocol_packages[index].profile_id, built.profile_id) == 0) {
            selected = index;
            break;
        }
    }
    if(selected >= app->protocol_package_count) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Reload Failed",
            "The profile was saved, but could not be reopened. Check the Profiles folder.",
            TumoSpectrumViewCaptureSet);
        return;
    }

    app->selected_protocol_package = selected;
    if(app->smart_capture_set) {
        tumospectrum_band_session_clear(app->storage);
        app->smart_capture_set = false;
        app->smart_capture_frequency_hz = 0U;
        app->smart_capture_sample_count = 0U;
    }
    app->has_protocol_observation = false;
    app->protocol_demo_result = false;
    app->protocol_result_status = ProtocolProfileStatusNoMatch;
    tumospectrum_protocol_runtime_start(
        app->protocol_runtime,
        &app->protocol_packages[selected],
        app->current_api,
        tumospectrum_protocol_observation_callback,
        app);
    tumospectrum_refresh_protocol(app);
    notification_message(app->notification, &tumospectrum_sequence_ok);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewProtocol);
}

static void tumospectrum_capture_set_begin_profile(TumoSpectrumApp* app) {
    snprintf(
        app->profile_name_buffer,
        sizeof(app->profile_name_buffer),
        "%.14s %.14s",
        app->capture_set.device_label[0] ? app->capture_set.device_label : "Device",
        app->capture_set.control_label[0] ? app->capture_set.control_label : "Control");
    text_input_reset(app->profile_name_input);
    text_input_set_header_text(app->profile_name_input, "Live profile name");
    text_input_set_result_callback(
        app->profile_name_input,
        tumospectrum_capture_set_profile_done,
        app,
        app->profile_name_buffer,
        sizeof(app->profile_name_buffer),
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewProfileName);
}

static void tumospectrum_set_input_done(void* context) {
    TumoSpectrumApp* app = context;
    if(app->set_input_stage == TumoSpectrumSetInputDevice) {
        strlcpy(
            app->capture_set.device_label,
            app->set_input_buffer[0] ? app->set_input_buffer : "Device",
            sizeof(app->capture_set.device_label));
        app->set_input_stage = TumoSpectrumSetInputControl;
        app->set_input_buffer[0] = '\0';
        text_input_reset(app->set_input);
        text_input_set_header_text(app->set_input, "Control name");
        text_input_set_result_callback(
            app->set_input,
            tumospectrum_set_input_done,
            app,
            app->set_input_buffer,
            sizeof(app->set_input_buffer),
            false);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSetInput);
        return;
    }

    strlcpy(
        app->capture_set.control_label,
        app->set_input_buffer[0] ? app->set_input_buffer : "Control",
        sizeof(app->capture_set.control_label));
    tumospectrum_refresh_set(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
    tumospectrum_capture_set_add_sample(app);
}

static void tumospectrum_begin_capture_set(TumoSpectrumApp* app, TumoSpectrumCaptureType type) {
    memset(&app->capture_set, 0, sizeof(app->capture_set));
    app->capture_set_return_view = TumoSpectrumViewMenu;
    app->smart_capture_set = false;
    app->smart_capture_frequency_hz = 0U;
    app->capture_set.type = type;
    app->capture_set_return_view = TumoSpectrumViewMenu;
    app->set_profile_path[0] = '\0';
    app->set_report_path[0] = '\0';
    app->set_input_stage = TumoSpectrumSetInputDevice;
    app->set_input_buffer[0] = '\0';
    text_input_reset(app->set_input);
    text_input_set_header_text(app->set_input, "Device name");
    text_input_set_result_callback(
        app->set_input,
        tumospectrum_set_input_done,
        app,
        app->set_input_buffer,
        sizeof(app->set_input_buffer),
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSetInput);
}

static int32_t tumospectrum_archive_worker(void* context) {
    TumoSpectrumApp* app = context;
    switch(app->archive_job) {
    case TumoSpectrumArchiveJobSave:
        app->archive_job_success = tumospectrum_storage_save_set(
            app->storage,
            &app->capture_set,
            app->set_profile_path,
            sizeof(app->set_profile_path),
            app->set_report_path,
            sizeof(app->set_report_path));
        if(app->archive_job_success) {
            tumospectrum_storage_check_set_sources(app->storage, &app->capture_set);
        }
        break;
    case TumoSpectrumArchiveJobLoad:
        app->archive_job_success = tumospectrum_storage_load_set(
            app->storage, app->archive_path, &app->capture_set);
        if(app->archive_job_success) {
            // Source identity is checked after the archived analysis has been read.
            // Missing or changed source files do not invalidate the saved snapshot.
            tumospectrum_storage_check_set_sources(app->storage, &app->capture_set);
            app->archive_job_success =
                (furi_thread_flags_get() & TUMOSPECTRUM_ARCHIVE_CANCEL_FLAG) == 0U;
        }
        break;
    case TumoSpectrumArchiveJobCheck:
        app->archive_job_success =
            tumospectrum_storage_check_set_sources(app->storage, &app->capture_set);
        break;
    case TumoSpectrumArchiveJobNone:
    default:
        app->archive_job_success = false;
        break;
    }
    return 0;
}

static bool tumospectrum_archive_job_start(
    TumoSpectrumApp* app,
    TumoSpectrumArchiveJob job,
    const char* path,
    uint32_t return_view) {
    if(!app || app->archive_worker || job == TumoSpectrumArchiveJobNone) return false;
    if(job == TumoSpectrumArchiveJobLoad) {
        if(!path || strlcpy(app->archive_path, path, sizeof(app->archive_path)) >=
                        sizeof(app->archive_path)) {
            return false;
        }
    }
    app->capture_set_return_view = return_view;
    app->archive_job = job;
    app->archive_job_success = false;
    app->archive_cancel_requested = false;
    app->archive_worker =
        furi_thread_alloc_ex("TumoArchive", 3072U, tumospectrum_archive_worker, app);
    if(!app->archive_worker) {
        app->archive_job = TumoSpectrumArchiveJobNone;
        return false;
    }
    furi_thread_set_priority(app->archive_worker, FuriThreadPriorityLow);
    view_dispatcher_show_loading(app->view_dispatcher);
    furi_thread_start(app->archive_worker);
    return true;
}

static void tumospectrum_archive_report_path(TumoSpectrumApp* app) {
    app->set_report_path[0] = '\0';
    if(strcmp(app->archive_path, TUMOSPECTRUM_LATEST_SET) == 0) {
        strlcpy(
            app->set_report_path,
            TUMOSPECTRUM_LATEST_SET_REPORT,
            sizeof(app->set_report_path));
        return;
    }
    const char* filename = strrchr(app->archive_path, '/');
    filename = filename ? filename + 1U : app->archive_path;
    const size_t length = strlen(filename);
    if(length <= 4U || strcmp(filename + length - 4U, ".tsp") != 0) return;
    const int written = snprintf(
        app->set_report_path,
        sizeof(app->set_report_path),
        TUMOSPECTRUM_REPORT_DIR "/%.*s.json",
        (int)(length - 4U),
        filename);
    if(written <= 0 || (size_t)written >= sizeof(app->set_report_path) ||
       !storage_file_exists(app->storage, app->set_report_path)) {
        app->set_report_path[0] = '\0';
    }
}

static void tumospectrum_archive_job_finish(TumoSpectrumApp* app) {
    if(!app || !app->archive_worker ||
       furi_thread_get_state(app->archive_worker) != FuriThreadStateStopped) {
        return;
    }
    const TumoSpectrumArchiveJob job = app->archive_job;
    const bool success = app->archive_job_success;
    const bool cancelled = app->archive_cancel_requested;
    furi_thread_join(app->archive_worker);
    furi_thread_free(app->archive_worker);
    app->archive_worker = NULL;
    app->archive_job = TumoSpectrumArchiveJobNone;
    app->archive_cancel_requested = false;

    if(cancelled && !success) {
        if(job == TumoSpectrumArchiveJobCheck) tumospectrum_refresh_set(app);
        if(job == TumoSpectrumArchiveJobLoad) {
            tumospectrum_show_text(
                app,
                "Check Cancelled",
                "The saved analysis and source files were not changed.",
                app->capture_set_return_view);
        } else if(job == TumoSpectrumArchiveJobSave) {
            app->capture_set.inferred = false;
            tumospectrum_show_text(
                app,
                "Save Cancelled",
                "No archive entry was created. Source files were not changed.",
                TumoSpectrumViewCaptureSet);
        } else {
            view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
        }
        notification_message(app->notification, &tumospectrum_sequence_error);
        return;
    }

    if(job == TumoSpectrumArchiveJobSave) {
        if(!success) {
            app->capture_set.inferred = false;
            notification_message(app->notification, &tumospectrum_sequence_error);
            tumospectrum_show_text(
                app,
                "Save Failed",
                "The set could not be archived. Check the SD card and source files.",
                TumoSpectrumViewCaptureSet);
            return;
        }
        strlcpy(app->archive_path, app->set_profile_path, sizeof(app->archive_path));
        tumospectrum_write_report_sidecar(app, app->set_report_path, "signal_set");
        notification_message(
            app->notification,
            tumospectrum_capture_set_sources_verified(&app->capture_set) ?
                &tumospectrum_sequence_ok :
                &tumospectrum_sequence_error);
        tumospectrum_refresh_set(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
        return;
    }

    if(job == TumoSpectrumArchiveJobLoad) {
        if(!success) {
            notification_message(app->notification, &tumospectrum_sequence_error);
            tumospectrum_show_text(
                app,
                "Set Unavailable",
                "The archive record is invalid or unsupported. Other saved sets are untouched.",
                app->capture_set_return_view);
            return;
        }
        app->smart_capture_set = false;
        app->smart_capture_frequency_hz = 0U;
        app->smart_capture_sample_count = 0U;
        strlcpy(app->set_profile_path, app->archive_path, sizeof(app->set_profile_path));
        tumospectrum_archive_report_path(app);
        tumospectrum_capture_set_build_actions(app);
        tumospectrum_refresh_set(app);
        notification_message(
            app->notification,
            tumospectrum_capture_set_sources_verified(&app->capture_set) ?
                &tumospectrum_sequence_ok :
                &tumospectrum_sequence_error);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
        return;
    }

    if(job == TumoSpectrumArchiveJobCheck) {
        tumospectrum_capture_set_build_source_menu(app);
        tumospectrum_refresh_set(app);
        notification_message(app->notification, success ? &tumospectrum_sequence_ok :
                                                           &tumospectrum_sequence_error);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewSourceCheck);
    }
}

static void tumospectrum_open_latest_set(TumoSpectrumApp* app, uint32_t return_view) {
    tumospectrum_archive_job_start(
        app, TumoSpectrumArchiveJobLoad, TUMOSPECTRUM_LATEST_SET, return_view);
}

static void tumospectrum_open_archive(TumoSpectrumApp* app) {
    FuriString* path = furi_string_alloc_set(TUMOSPECTRUM_SET_DIR);
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".tsp", &I_file_10px);
    options.base_path = TUMOSPECTRUM_SET_DIR;
    options.hide_ext = true;
    const bool selected = dialog_file_browser_show(app->dialogs, path, path, &options);
    if(selected && !tumospectrum_archive_job_start(
                       app,
                       TumoSpectrumArchiveJobLoad,
                       furi_string_get_cstr(path),
                       TumoSpectrumViewCaptureSets)) {
        notification_message(app->notification, &tumospectrum_sequence_error);
    }
    furi_string_free(path);
}

static void tumospectrum_open_capture_sets(TumoSpectrumApp* app) {
    submenu_reset(app->capture_sets_menu);
    submenu_set_header(app->capture_sets_menu, "Capture Sets");
    submenu_add_item(
        app->capture_sets_menu,
        "Latest set",
        TumoSpectrumCaptureSetsLatest,
        tumospectrum_capture_sets_callback,
        app);
    submenu_add_item(
        app->capture_sets_menu,
        "Browse archive",
        TumoSpectrumCaptureSetsBrowse,
        tumospectrum_capture_sets_callback,
        app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSets);
}

static void tumospectrum_capture_sets_callback(void* context, uint32_t action) {
    TumoSpectrumApp* app = context;
    if(action == TumoSpectrumCaptureSetsLatest) {
        tumospectrum_open_latest_set(app, TumoSpectrumViewCaptureSets);
    } else if(action == TumoSpectrumCaptureSetsBrowse) {
        tumospectrum_open_archive(app);
    }
}

static bool tumospectrum_load_band_session_set(
    TumoSpectrumApp* app,
    const TumoSpectrumBandSession* session) {
    if(!app || !session || session->frequency_hz == 0U || session->sample_count == 0U) {
        return false;
    }

    memset(&app->capture_set, 0, sizeof(app->capture_set));
    app->capture_set.type = TumoSpectrumCaptureSubGhzRaw;
    app->capture_set_return_view = TumoSpectrumViewMenu;
    strlcpy(app->capture_set.device_label, "Band Map", sizeof(app->capture_set.device_label));
    snprintf(
        app->capture_set.control_label,
        sizeof(app->capture_set.control_label),
        "%03lu.%03lu MHz",
        (unsigned long)(session->frequency_hz / 1000000U),
        (unsigned long)((session->frequency_hz % 1000000U) / 1000U));

    for(size_t index = 0U; index < session->sample_count &&
                           app->capture_set.sample_count < TUMOSPECTRUM_SET_MAX_SAMPLES;
        index++) {
        TumoSpectrumCapture* sample = &app->capture_set.samples[app->capture_set.sample_count];
        tumospectrum_parse_selected(
            app, TumoSpectrumCaptureSubGhzRaw, session->sample_paths[index], sample);
        if(sample->status == TumoSpectrumStatusOk &&
           sample->type == TumoSpectrumCaptureSubGhzRaw &&
           tumospectrum_type_has_timings(sample->type) &&
           tumospectrum_capture_set_fingerprint_source(
               app->storage, sample, &app->capture_set.sources[app->capture_set.sample_count])) {
            app->capture_set.sample_count++;
        } else {
            memset(sample, 0, sizeof(*sample));
        }
    }

    if(app->capture_set.sample_count == 0U) return false;
    app->smart_capture_set = true;
    app->smart_capture_frequency_hz = session->frequency_hz;
    app->smart_capture_sample_count = (uint8_t)app->capture_set.sample_count;
    app->set_profile_path[0] = '\0';
    app->set_report_path[0] = '\0';
    return true;
}

static void tumospectrum_open_band_map(TumoSpectrumApp* app) {
    TumoSpectrumBandSession session;
    app->smart_capture_sample_count = tumospectrum_band_session_load(app->storage, &session) ?
                                          (uint8_t)session.sample_count :
                                          0U;
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    if(!tumospectrum_band_map_start(app->band_map, true)) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Band Map",
            "Radio is busy or unavailable. Close other Sub-GHz tools and try again.",
            TumoSpectrumViewMenu);
        return;
    }
    tumospectrum_refresh_band_map(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewBandMap);
}

static void tumospectrum_resume_band_map_capture(
    TumoSpectrumApp* app,
    uint32_t frequency_hz,
    const char* path,
    bool needs_selection) {
    TumoSpectrumCapture* capture = &app->capture;
    memset(capture, 0, sizeof(*capture));
    if(path && path[0]) {
        tumospectrum_parse_selected(app, TumoSpectrumCaptureSubGhzRaw, path, capture);
    } else if(needs_selection) {
        if(!tumospectrum_select_file(app, TumoSpectrumCaptureSubGhzRaw, capture)) return;
    } else {
        tumospectrum_show_text(
            app,
            "Smart Capture",
            "No new RAW capture was found. Existing files were not changed.",
            TumoSpectrumViewMenu);
        return;
    }

    if(capture->status != TumoSpectrumStatusOk || capture->type != TumoSpectrumCaptureSubGhzRaw ||
       !tumospectrum_type_has_timings(capture->type)) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "RAW Required",
            "Smart Capture needs a saved Sub-GHz RAW file with timing data.",
            TumoSpectrumViewMenu);
        return;
    }

    TumoSpectrumBandSession session;
    if(!tumospectrum_band_session_append(app->storage, frequency_hz, capture->path, &session) ||
       !tumospectrum_load_band_session_set(app, &session)) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Smart Capture",
            "The RAW file is valid, but the bounded capture session could not be saved.",
            TumoSpectrumViewMenu);
        return;
    }

    tumospectrum_refresh_set(app);
    notification_message(app->notification, &tumospectrum_sequence_ok);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
}

static bool tumospectrum_resume_capture(TumoSpectrumApp* app) {
    TumoSpectrumCaptureType type = TumoSpectrumCaptureNone;
    TumoSpectrumCaptureResume resume = TumoSpectrumCaptureResumeResult;
    uint32_t frequency_hz = 0U;
    char path[TUMOSPECTRUM_PATH_SIZE];
    bool needs_selection = false;
    if(!tumospectrum_capture_flow_resume_route(
           app->storage, &type, &resume, &frequency_hz, path, sizeof(path), &needs_selection)) {
        return false;
    }
    if(resume == TumoSpectrumCaptureResumeBandMap) {
        tumospectrum_resume_band_map_capture(app, frequency_hz, path, needs_selection);
        return true;
    }
    if(path[0]) {
        tumospectrum_load_capture_path(app, type, path);
    } else if(needs_selection) {
        tumospectrum_open_capture(app, type);
    } else {
        tumospectrum_show_text(
            app,
            "Capture",
            "No new saved capture was found. The original files were not changed.",
            TumoSpectrumViewMenu);
    }
    return true;
}

static void tumospectrum_menu_callback(void* context, uint32_t index) {
    TumoSpectrumApp* app = context;
    switch(index) {
    case TumoSpectrumMenuSensorWatch: {
        const char* target = "/ext/apps/Sub-GHz/sensor_watch.fap";
        if(!storage_file_exists(app->storage, target)) {
            tumospectrum_show_text(app, "Sensor Watch", "Install Sensor Watch\nfrom FW Packages first.", TumoSpectrumViewMenu);
            break;
        }
        tumospectrum_band_map_stop(app->band_map);
        tumospectrum_protocol_runtime_stop(app->protocol_runtime);
        loader_clear_launch_queue(app->loader);
        loader_enqueue_launch(app->loader, target, NULL, LoaderDeferredLaunchFlagGui);
        FuriString* self = furi_string_alloc();
        if(loader_get_application_launch_path(app->loader, self))
            loader_enqueue_launch(app->loader, furi_string_get_cstr(self), NULL, LoaderDeferredLaunchFlagGui);
        furi_string_free(self);
        view_dispatcher_stop(app->view_dispatcher);
        break;
    }
    case TumoSpectrumMenuBandMap:
        tumospectrum_open_band_map(app);
        break;
    case TumoSpectrumMenuEnvelope:
        tumospectrum_open_envelope(app);
        break;
    case TumoSpectrumMenuCaptureSubGhz:
        tumospectrum_start_capture(app, TumoSpectrumCaptureSubGhzRaw);
        break;
    case TumoSpectrumMenuCaptureInfrared:
        tumospectrum_start_capture(app, TumoSpectrumCaptureInfraredRaw);
        break;
    case TumoSpectrumMenuOpenSubGhz:
        tumospectrum_open_capture(app, TumoSpectrumCaptureSubGhzRaw);
        break;
    case TumoSpectrumMenuOpenInfrared:
        tumospectrum_open_capture(app, TumoSpectrumCaptureInfraredRaw);
        break;
    case TumoSpectrumMenuNewSubGhzSet:
        tumospectrum_begin_capture_set(app, TumoSpectrumCaptureSubGhzRaw);
        break;
    case TumoSpectrumMenuNewInfraredSet:
        tumospectrum_begin_capture_set(app, TumoSpectrumCaptureInfraredRaw);
        break;
    case TumoSpectrumMenuCaptureSets:
        tumospectrum_open_capture_sets(app);
        break;
    case TumoSpectrumMenuOpenScope:
        tumospectrum_open_capture(app, TumoSpectrumCaptureTumoScope);
        break;
    case TumoSpectrumMenuImportAnalyzer:
        tumospectrum_import_frequency_observation(app->storage, &app->capture);
        memset(&app->comparison, 0, sizeof(app->comparison));
        app->report_path[0] = '\0';
        app->result_page = 0U;
        tumospectrum_refresh_result(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewResult);
        break;
    case TumoSpectrumMenuProtocolProfiles:
        tumospectrum_open_protocol_profiles(app);
        break;
    case TumoSpectrumMenuNotebook:
        furi_string_reset(app->text);
        if(tumospectrum_storage_load_latest(app->storage, app->text)) {
            text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
            text_box_set_focus(app->text_box, TextBoxFocusStart);
            view_set_previous_callback(
                text_box_get_view(app->text_box), tumospectrum_text_previous_menu);
            view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewText);
        } else {
            tumospectrum_show_text(
                app,
                "Notebook",
                "No saved observations.\n\nOpen a capture, choose Actions, add a note and save a report.",
                TumoSpectrumViewMenu);
        }
        break;
    case TumoSpectrumMenuAbout:
        tumospectrum_show_text(
            app,
            "TumoSpectrum 3.6",
            "Autonomous receive-only Band Map, Smart Capture, profile building and multi-capture signal research workspace.\n\n"
            "Band Map: Left/Right tunes, Up changes band, Down selects radio. Long Up zooms, long Down snaps to peak and long OK holds the scan.\n\n"
            "Envelope Check:\nRelease TX before open\nor OK CAL (quiet floor).\n\nLeft/Right: tune 25 kHz\nUp: INT/EXT CC1101\nDown: next common band\nBack: release radio.\n\n"
            "RSSI envelope only:\nPulsed / Flat / Unclear\nis NOT AM/FM or protocol\nidentification. Percent\nmeans window agreement,\nnot confidence. Flat may\nbe FM, CW or interference.\nFast bursts may be missed.\n\n"
            "Protocol Profiles performs bounded receive-only decoding on Flipper and logs changed observations to SD.\n\n"
            "Capture Sets opens the latest analysis or browses saved sessions. Source files are checked by content digest and never modified.\n\n"
            "A Sub-GHz capture set can build a receive-only live profile from three or four RAW recordings without a computer.\n\n"
            "Source files are never modified. Static-like is not a cryptographic or replay guarantee. Any handoff stays in stock apps and their regional TX gate.\n\n"
            "github.com/squazaryu/tumoflip\nIssues #123 / #153 / #155 / #170",
            TumoSpectrumViewMenu);
        break;
    default:
        break;
    }
}

static bool tumospectrum_save_report(TumoSpectrumApp* app) {
    const bool success = tumospectrum_storage_save(
        app->storage,
        &app->capture,
        app->comparison.compatible ? &app->compared : NULL,
        app->comparison.compatible ? &app->comparison : NULL,
        app->report_path,
        sizeof(app->report_path));
    if(success) tumospectrum_write_report_sidecar(app, app->report_path, "signal_report");
    notification_message(
        app->notification, success ? &tumospectrum_sequence_ok : &tumospectrum_sequence_error);
    return success;
}

static void tumospectrum_note_done(void* context) {
    TumoSpectrumApp* app = context;
    strlcpy(app->capture.note, app->note_buffer, sizeof(app->capture.note));
    app->report_path[0] = '\0';
    tumospectrum_refresh_result(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewResult);
}

static void tumospectrum_begin_note(TumoSpectrumApp* app) {
    strlcpy(app->note_buffer, app->capture.note, sizeof(app->note_buffer));
    text_input_reset(app->note_input);
    text_input_set_header_text(app->note_input, "Observation note");
    text_input_set_result_callback(
        app->note_input,
        tumospectrum_note_done,
        app,
        app->note_buffer,
        sizeof(app->note_buffer),
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewNote);
}

static void tumospectrum_compare_capture(TumoSpectrumApp* app) {
    if(!tumospectrum_select_file(app, app->capture.type, &app->compared)) return;
    app->comparison = tumospectrum_compare(&app->capture, &app->compared);
    app->report_path[0] = '\0';
    if(!app->comparison.compatible) {
        tumospectrum_show_text(
            app,
            "Compare",
            "Captures are not compatible.\n\nUse two RAW captures from the same signal family.",
            TumoSpectrumViewResult);
        notification_message(app->notification, &tumospectrum_sequence_error);
        return;
    }
    app->result_page = 3U;
    tumospectrum_refresh_result(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewResult);
}

static void tumospectrum_handoff_capture(
    TumoSpectrumApp* app,
    const TumoSpectrumCapture* capture,
    const char* return_argument) {
    const char* target = NULL;
    if(capture->type == TumoSpectrumCaptureSubGhzRaw ||
       capture->type == TumoSpectrumCaptureSubGhzDecoded) {
        target = "Sub-GHz";
    } else if(
        capture->type == TumoSpectrumCaptureInfraredRaw ||
        capture->type == TumoSpectrumCaptureInfraredParsed) {
        target = "Infrared";
    }
    if(!target || !storage_file_exists(app->storage, capture->path)) {
        notification_message(app->notification, &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Source Missing",
            "The saved source capture is no longer available on the SD card.",
            return_argument ? TumoSpectrumViewCaptureSet : TumoSpectrumViewResult);
        return;
    }

    loader_clear_launch_queue(app->loader);
    loader_enqueue_launch(app->loader, target, capture->path, LoaderDeferredLaunchFlagGui);
    FuriString* self_path = furi_string_alloc();
    if(loader_get_application_launch_path(app->loader, self_path)) {
        loader_enqueue_launch(
            app->loader,
            furi_string_get_cstr(self_path),
            return_argument,
            LoaderDeferredLaunchFlagGui);
    }
    furi_string_free(self_path);
    view_dispatcher_stop(app->view_dispatcher);
}

static void tumospectrum_handoff(TumoSpectrumApp* app) {
    tumospectrum_handoff_capture(app, &app->capture, NULL);
}

static bool tumospectrum_send_companion(TumoSpectrumApp* app) {
    if(!app->report_path[0] && !tumospectrum_save_report(app)) return false;
    const char* filename = strrchr(app->report_path, '/');
    filename = filename ? filename + 1U : app->report_path;
    char payload[BT_APP_BRIDGE_V2_PAYLOAD_LEN_MAX + 1U];
    const int length = snprintf(
        payload,
        sizeof(payload),
        "schema=1;file=%s;type=%s;freq=%lu;sim=%u",
        filename,
        tumospectrum_badge(app->capture.type),
        (unsigned long)app->capture.frequency_hz,
        app->comparison.compatible ? app->comparison.overall_similarity : 0U);
    if(!app->bt) return false;
    return length > 0 && (size_t)length < sizeof(payload) &&
           bt_app_bridge_send_text_v2(
               app->bt, TUMOSPECTRUM_BRIDGE_APP_ID, TUMOSPECTRUM_BRIDGE_COMMAND, 0U, 0U, payload);
}

static void tumospectrum_action_callback(void* context, uint32_t index) {
    TumoSpectrumApp* app = context;
    switch(index) {
    case TumoSpectrumActionNote:
        tumospectrum_begin_note(app);
        break;
    case TumoSpectrumActionSave: {
        const bool success = tumospectrum_save_report(app);
        char body[256];
        snprintf(
            body,
            sizeof(body),
            "%s\n\n%s",
            success ? "Report and notebook saved." : "Could not save report.",
            success ? app->report_path : "Check SD card.");
        tumospectrum_show_text(app, "Save Report", body, TumoSpectrumViewResult);
        break;
    }
    case TumoSpectrumActionCompare:
        tumospectrum_compare_capture(app);
        break;
    case TumoSpectrumActionHandoff:
        tumospectrum_handoff(app);
        break;
    case TumoSpectrumActionCompanion: {
        const bool success = tumospectrum_send_companion(app);
        notification_message(
            app->notification, success ? &tumospectrum_sequence_ok : &tumospectrum_sequence_error);
        tumospectrum_show_text(
            app,
            "Companion",
            success ?
                "Report announced over FAB2.\n\nOpen TumoSpectrum in Companion to fetch and visualize the saved JSON report." :
                "Report is saved, but no FAB2 link accepted the announcement.",
            TumoSpectrumViewResult);
        break;
    }
    case TumoSpectrumActionDetails:
        tumospectrum_storage_build_text(
            &app->capture,
            app->comparison.compatible ? &app->compared : NULL,
            app->comparison.compatible ? &app->comparison : NULL,
            app->text);
        text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
        text_box_set_focus(app->text_box, TextBoxFocusStart);
        view_set_previous_callback(
            text_box_get_view(app->text_box), tumospectrum_text_previous_result);
        view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewText);
        break;
    default:
        break;
    }
}

static void tumospectrum_build_actions(TumoSpectrumApp* app) {
    submenu_reset(app->actions);
    submenu_set_header(app->actions, "TumoSpectrum Actions");
    submenu_add_item(
        app->actions,
        app->capture.note[0] ? "Edit Note" : "Add Note",
        TumoSpectrumActionNote,
        tumospectrum_action_callback,
        app);
    submenu_add_item(
        app->actions, "Save Report", TumoSpectrumActionSave, tumospectrum_action_callback, app);
    if(tumospectrum_type_has_timings(app->capture.type)) {
        submenu_add_item(
            app->actions,
            "Compare Capture",
            TumoSpectrumActionCompare,
            tumospectrum_action_callback,
            app);
    }
    if(tumospectrum_type_can_handoff(app->capture.type)) {
        submenu_add_item(
            app->actions,
            app->capture.type == TumoSpectrumCaptureSubGhzRaw ||
                    app->capture.type == TumoSpectrumCaptureSubGhzDecoded ?
                "Open in Sub-GHz" :
                "Open in Infrared",
            TumoSpectrumActionHandoff,
            tumospectrum_action_callback,
            app);
    }
    submenu_add_item(
        app->actions,
        "Send to Companion",
        TumoSpectrumActionCompanion,
        tumospectrum_action_callback,
        app);
    submenu_add_item(
        app->actions, "Full Details", TumoSpectrumActionDetails, tumospectrum_action_callback, app);
}

static TumoSpectrumApp* tumospectrum_alloc(void) {
    TumoSpectrumApp* app = malloc(sizeof(*app));
    if(!app) return NULL;
    memset(app, 0, sizeof(*app));
    app->protocol_runtime = tumospectrum_protocol_runtime_alloc();
    if(app->protocol_runtime == NULL) {
        free(app);
        return NULL;
    }
    app->band_map = tumospectrum_band_map_alloc();
    if(app->band_map == NULL) {
        tumospectrum_protocol_runtime_free(app->protocol_runtime);
        free(app);
        return NULL;
    }

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->loader = furi_record_open(RECORD_LOADER);
    app->bt = NULL;
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->device_services_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    // Defer opening the BT record and the device-services client: bringing up
    // the Bluetooth stack at launch consumes most of the Flipper heap and
    // causes an OOM before the main menu is drawn.
    app->device_services = NULL;
    app->view_dispatcher = view_dispatcher_alloc();
    app->menu = submenu_alloc();
    app->capture_sets_menu = submenu_alloc();
    app->source_menu = submenu_alloc();
    app->actions = submenu_alloc();
    app->set_actions = submenu_alloc();
    app->profile_menu = submenu_alloc();
    app->peak_menu = submenu_alloc();
    app->result_view = view_alloc();
    app->capture_set_view = view_alloc();
    app->protocol_view = view_alloc();
    app->band_map_view = view_alloc();
    app->envelope_view = view_alloc();
    app->text_box = text_box_alloc();
    app->note_input = text_input_alloc();
    app->set_input = text_input_alloc();
    app->profile_name_input = text_input_alloc();
    app->text = furi_string_alloc();
    app->sensor_report = furi_string_alloc();
    app->sensor_menu = submenu_alloc();
    app->sensor_input = number_input_alloc();
    view_set_previous_callback(submenu_get_view(app->sensor_menu), tumospectrum_sensor_parent);
    view_set_previous_callback(
        number_input_get_view(app->sensor_input), tumospectrum_sensor_previous);
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewSensorMenu, submenu_get_view(app->sensor_menu));
    view_dispatcher_add_view(
        app->view_dispatcher,
        TumoSpectrumViewSensorInput,
        number_input_get_view(app->sensor_input));
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, tumospectrum_sensor_event);

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, tumospectrum_back);
    view_dispatcher_set_tick_event_callback(app->view_dispatcher, tumospectrum_tick, 100U);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    submenu_set_header(app->menu, "TumoSpectrum");
    submenu_add_item(
        app->menu, "Band Map", TumoSpectrumMenuBandMap, tumospectrum_menu_callback, app);
    submenu_add_item(
        app->menu, "Sensor Watch", TumoSpectrumMenuSensorWatch, tumospectrum_menu_callback, app);
    submenu_add_item(
        app->menu, "Envelope Check", TumoSpectrumMenuEnvelope, tumospectrum_menu_callback, app);
    submenu_add_item(
        app->menu,
        "Capture Sub-GHz RAW",
        TumoSpectrumMenuCaptureSubGhz,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "Capture Infrared RAW",
        TumoSpectrumMenuCaptureInfrared,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "Open Saved Sub-GHz",
        TumoSpectrumMenuOpenSubGhz,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "Open Saved Infrared",
        TumoSpectrumMenuOpenInfrared,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "New Sub-GHz Set",
        TumoSpectrumMenuNewSubGhzSet,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "New Infrared Set",
        TumoSpectrumMenuNewInfraredSet,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "Capture Sets",
        TumoSpectrumMenuCaptureSets,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu, "Open TumoScope", TumoSpectrumMenuOpenScope, tumospectrum_menu_callback, app);
    submenu_add_item(
        app->menu,
        "Import Analyzer",
        TumoSpectrumMenuImportAnalyzer,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu,
        "Protocol Profiles",
        TumoSpectrumMenuProtocolProfiles,
        tumospectrum_menu_callback,
        app);
    submenu_add_item(
        app->menu, "Notebook", TumoSpectrumMenuNotebook, tumospectrum_menu_callback, app);
    submenu_add_item(app->menu, "About", TumoSpectrumMenuAbout, tumospectrum_menu_callback, app);

    view_allocate_model(app->result_view, ViewModelTypeLocking, sizeof(TumoSpectrumResultModel));
    view_set_context(app->result_view, app);
    view_set_draw_callback(app->result_view, tumospectrum_result_draw);
    view_set_input_callback(app->result_view, tumospectrum_result_input);
    view_set_previous_callback(app->result_view, tumospectrum_result_previous);
    view_allocate_model(app->capture_set_view, ViewModelTypeLocking, sizeof(TumoSpectrumSetModel));
    view_set_context(app->capture_set_view, app);
    view_set_draw_callback(app->capture_set_view, tumospectrum_capture_set_draw);
    view_set_input_callback(app->capture_set_view, tumospectrum_capture_set_input);
    view_set_previous_callback(app->capture_set_view, tumospectrum_capture_set_previous);
    view_set_previous_callback(submenu_get_view(app->actions), tumospectrum_actions_previous);
    view_set_previous_callback(
        submenu_get_view(app->set_actions), tumospectrum_set_actions_previous);
    view_set_previous_callback(
        submenu_get_view(app->profile_menu), tumospectrum_text_previous_menu);
    view_allocate_model(
        app->protocol_view, ViewModelTypeLocking, sizeof(TumoSpectrumProtocolModel));
    view_set_context(app->protocol_view, app);
    view_set_draw_callback(app->protocol_view, tumospectrum_protocol_draw);
    view_set_input_callback(app->protocol_view, tumospectrum_protocol_input);
    view_set_previous_callback(app->protocol_view, tumospectrum_protocol_previous);
    view_allocate_model(
        app->band_map_view, ViewModelTypeLocking, sizeof(TumoSpectrumBandMapModel));
    view_set_context(app->band_map_view, app);
    view_set_draw_callback(app->band_map_view, tumospectrum_band_map_draw);
    view_set_input_callback(app->band_map_view, tumospectrum_band_map_input);
    view_set_previous_callback(app->band_map_view, tumospectrum_band_map_previous);
    view_allocate_model(
        app->envelope_view, ViewModelTypeLocking, sizeof(TumoSpectrumEnvelopeModel));
    view_set_context(app->envelope_view, app);
    view_set_draw_callback(app->envelope_view, tumospectrum_envelope_draw);
    view_set_input_callback(app->envelope_view, tumospectrum_envelope_input);
    view_set_previous_callback(app->envelope_view, tumospectrum_envelope_previous);

    text_box_set_font(app->text_box, TextBoxFontText);
    text_box_set_focus(app->text_box, TextBoxFocusStart);
    view_set_previous_callback(text_box_get_view(app->text_box), tumospectrum_text_previous_menu);
    view_set_previous_callback(text_input_get_view(app->note_input), tumospectrum_note_previous);
    view_set_previous_callback(
        text_input_get_view(app->set_input), tumospectrum_set_input_previous);
    view_set_previous_callback(
        text_input_get_view(app->profile_name_input), tumospectrum_profile_name_previous);

    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewMenu, submenu_get_view(app->menu));
    view_set_previous_callback(
        submenu_get_view(app->capture_sets_menu), tumospectrum_capture_sets_previous);
    view_dispatcher_add_view(
        app->view_dispatcher,
        TumoSpectrumViewCaptureSets,
        submenu_get_view(app->capture_sets_menu));
    view_set_previous_callback(submenu_get_view(app->source_menu), tumospectrum_source_check_previous);
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewSourceCheck, submenu_get_view(app->source_menu));
    view_dispatcher_add_view(app->view_dispatcher, TumoSpectrumViewBandMap, app->band_map_view);
    view_dispatcher_add_view(app->view_dispatcher, TumoSpectrumViewEnvelope, app->envelope_view);
    view_set_previous_callback(submenu_get_view(app->peak_menu), tumospectrum_peaks_previous);
    view_dispatcher_add_view(app->view_dispatcher, TumoSpectrumViewBandPeaks, submenu_get_view(app->peak_menu));
    view_dispatcher_add_view(app->view_dispatcher, TumoSpectrumViewResult, app->result_view);
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewActions, submenu_get_view(app->actions));
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewText, text_box_get_view(app->text_box));
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewNote, text_input_get_view(app->note_input));
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewCaptureSet, app->capture_set_view);
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewSetActions, submenu_get_view(app->set_actions));
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewSetInput, text_input_get_view(app->set_input));
    view_dispatcher_add_view(
        app->view_dispatcher,
        TumoSpectrumViewProfileName,
        text_input_get_view(app->profile_name_input));
    view_dispatcher_add_view(
        app->view_dispatcher, TumoSpectrumViewProfileMenu, submenu_get_view(app->profile_menu));
    view_dispatcher_add_view(app->view_dispatcher, TumoSpectrumViewProtocol, app->protocol_view);
    view_dispatcher_switch_to_view(app->view_dispatcher, TumoSpectrumViewMenu);
    tumospectrum_storage_prepare(app->storage);
    protocol_profile_storage_prepare(app->storage);
    uint16_t api_major = 0U;
    uint16_t api_minor = 0U;
    furi_hal_info_get_api_version(&api_major, &api_minor);
    UNUSED(api_minor);
    app->current_api = api_major;
    app->protocol_result_status = ProtocolProfileStatusNoMatch;
    if(app->device_services) {
        tumoflip_device_services_client_request_location(app->device_services, "service");
    }
    return app;
}

static void tumospectrum_free(TumoSpectrumApp* app) {
    if(app->archive_worker) {
        furi_thread_flags_set(
            furi_thread_get_id(app->archive_worker), TUMOSPECTRUM_ARCHIVE_CANCEL_FLAG);
        furi_thread_join(app->archive_worker);
        furi_thread_free(app->archive_worker);
        app->archive_worker = NULL;
    }
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewSensorInput);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewSensorMenu);
    number_input_free(app->sensor_input);
    submenu_free(app->sensor_menu);
    furi_string_free(app->sensor_report);
    tumoflip_device_services_client_free(app->device_services);
    furi_mutex_free(app->device_services_mutex);
    tumospectrum_band_map_stop(app->band_map);
    tumospectrum_protocol_runtime_stop(app->protocol_runtime);
    tumospectrum_envelope_free(app->envelope);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewProtocol);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewProfileMenu);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewProfileName);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewSetInput);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewSetActions);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewCaptureSet);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewNote);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewText);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewActions);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewResult);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewBandMap);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewEnvelope);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewBandPeaks);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewCaptureSets);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewSourceCheck);
    view_dispatcher_remove_view(app->view_dispatcher, TumoSpectrumViewMenu);
    text_input_free(app->profile_name_input);
    text_input_free(app->set_input);
    text_input_free(app->note_input);
    text_box_free(app->text_box);
    view_free(app->protocol_view);
    view_free(app->band_map_view);
    view_free(app->envelope_view);
    view_free(app->capture_set_view);
    view_free(app->result_view);
    submenu_free(app->set_actions);
    submenu_free(app->actions);
    submenu_free(app->profile_menu);
    submenu_free(app->peak_menu);
    submenu_free(app->capture_sets_menu);
    submenu_free(app->source_menu);
    submenu_free(app->menu);
    view_dispatcher_free(app->view_dispatcher);
    furi_string_free(app->text);
    furi_record_close(RECORD_NOTIFICATION);
    if(app->bt) furi_record_close(RECORD_BT);
    furi_record_close(RECORD_LOADER);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    tumospectrum_band_map_free(app->band_map);
    tumospectrum_protocol_runtime_free(app->protocol_runtime);
    free(app);
}

int32_t signal_workbench_app(void* context) {
    TumoSpectrumApp* app = tumospectrum_alloc();
    if(!app) return -1;
    if(context && strcmp(context, TUMOSPECTRUM_LATEST_SET_ARG) == 0) {
        tumospectrum_open_latest_set(app, TumoSpectrumViewMenu);
    } else if(context && strcmp(context, TUMOSPECTRUM_PROFILES_ARG) == 0) {
        tumospectrum_open_protocol_profiles(app);
    } else {
        tumospectrum_resume_capture(app);
    }
    view_dispatcher_run(app->view_dispatcher);
    tumospectrum_free(app);
    return 0;
}
