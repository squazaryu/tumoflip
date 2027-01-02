#include "subghz_txrx_i.h" // IWYU pragma: keep

#include <lib/subghz/protocols/protocol_items.h>
#include <lib/subghz/protocols/public_api.h>
#include <lib/subghz/protocols/nice_flor_s.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/blocks/custom_btn.h>
#include <lib/subghz/blocks/generic.h>
#include <lib/subghz/subghz_hopper_plan.h>
#include <lib/subghz/subghz_preset_modulation.h>
#include <lib/subghz/subghz_rx_profiles.h>
#include <lib/subghz/subghz_worker_i.h>
#include <lib/subghz/protocols/bin_raw.h>
#include <lib/subghz/protocols/keeloq.h>
#include <lib/subghz/protocols/hormann.h>
#include <lib/subghz/protocols/came_twee.h>

#define TAG "SubGhzTxRx"

static void subghz_txrx_clear_nice_press(SubGhzReceiver* receiver) {
    SubGhzProtocolDecoderBase* nice =
        subghz_receiver_search_decoder_base_by_name(receiver, SUBGHZ_PROTOCOL_NICE_FLOR_S_NAME);
    if(nice) subghz_protocol_decoder_nice_flor_s_set_skip_o_code(nice, false);
}

#define SUBGHZ_HOPPER_DWELL_TICKS        2U
#define SUBGHZ_HOPPER_RELEASE_TICKS      4U
#define SUBGHZ_HOPPER_MAX_HOLD_TICKS     30U
#define SUBGHZ_PROTOCOL_PLUGIN_PATH      EXT_PATH("apps_data/subghz/plugins")
#define SUBGHZ_DIVERSITY_STREAM_CAPACITY 1024U

static void subghz_txrx_add_air_time(SubGhzTxRx* instance, uint32_t duration) {
    furi_check(furi_mutex_acquire(instance->air_time_mutex, FuriWaitForever) == FuriStatusOk);
    instance->air_time_us += duration;
    furi_mutex_release(instance->air_time_mutex);
}

// Free block a send needs once the encoder is allocated: the driver's buffer, the same size for
// the external module, and a name the encoder may keep. All else it reads is freed by then
#define SUBGHZ_TX_RADIO_BLOCK (FURI_HAL_SUBGHZ_ASYNC_TX_BUFFER_FULL * sizeof(uint32_t) + 64)

// An upload buffer has to come out of one block, and the five below are the only ones that
// need more than the default. RAW only gets the default: it takes its buffers later, when it
// reads the signal
static const struct {
    const char* name;
    uint16_t block;
} subghz_txrx_tx_block_table[] = {
    {SUBGHZ_PROTOCOL_NICE_FLOR_S_NAME, 15360}, // 3648 timings, an O-Code cert press
    {SUBGHZ_PROTOCOL_BIN_RAW_NAME, SUBGHZ_PROTOCOL_BIN_RAW_TX_BLOCK}, // 2560 timings and data
    {SUBGHZ_PROTOCOL_KEELOQ_NAME, 8192}, // 1872 timings, a counter mode resync pack
    {SUBGHZ_PROTOCOL_HORMANN_HSM_NAME, 8192}, // 1850 timings
    {SUBGHZ_PROTOCOL_CAME_TWEE_NAME, 6656}, // 1536 timings
};

size_t subghz_txrx_tx_block_need(const char* protocol) {
    if(protocol != NULL) {
        for(size_t i = 0; i < COUNT_OF(subghz_txrx_tx_block_table); i++) {
            if(strcmp(protocol, subghz_txrx_tx_block_table[i].name) == 0) {
                return subghz_txrx_tx_block_table[i].block;
            }
        }
    }
    return SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT;
}

// An encoder wants its upload buffer in one piece, and a heap the history has cut into
// small pieces has none to give. So one block is held, sized to the widest protocol the
// history actually holds - a KeeLoq only session does not pay for Nice FloR-S - and handed
// back at send time, the only moment it is needed
static void* subghz_txrx_tx_block = NULL;
static size_t subghz_txrx_tx_block_held = 0;
static size_t subghz_txrx_tx_block_wanted = 0;

void subghz_txrx_tx_block_drop(void) {
    free(subghz_txrx_tx_block);
    subghz_txrx_tx_block = NULL;
    subghz_txrx_tx_block_held = 0;
}

// The largest free block is reported with the allocator header counted in, and a request
// spends that header too, so the slack has to be what the header actually costs and
// no more: asking for more than that fails to take back the very block just freed
bool subghz_txrx_tx_memory_available(size_t need) {
    return memmgr_heap_get_max_free_block() >= need + 8;
}

static bool subghz_txrx_tx_block_take(size_t need) {
    if((need == 0) || (subghz_txrx_tx_block != NULL)) return true;
    if(!subghz_txrx_tx_memory_available(need)) return false;
    subghz_txrx_tx_block = malloc(need);
    subghz_txrx_tx_block_held = need;
    return true;
}

void subghz_txrx_tx_block_take_back(void) {
    if(memmgr_get_free_heap() < subghz_txrx_tx_block_wanted + SUBGHZ_TX_BLOCK_LEAVE) return;
    subghz_txrx_tx_block_take(subghz_txrx_tx_block_wanted);
}

size_t subghz_txrx_tx_block_size(void) {
    return subghz_txrx_tx_block_held;
}

void subghz_txrx_tx_block_shrink(size_t need) {
    subghz_txrx_tx_block_wanted = MIN(subghz_txrx_tx_block_wanted, need);
    if(need < subghz_txrx_tx_block_held) subghz_txrx_tx_block_reserve(need);
}

bool subghz_txrx_tx_block_reserve(size_t need) {
    if(subghz_txrx_tx_block_held == need) {
        subghz_txrx_tx_block_wanted = need;
        return true;
    }
    const size_t previous = subghz_txrx_tx_block_held;
    subghz_txrx_tx_block_drop();
    if(subghz_txrx_tx_block_take(need)) {
        subghz_txrx_tx_block_wanted = need;
        return true;
    }
    // Growing failed, so put back what was there rather than leave the history unguarded
    subghz_txrx_tx_block_take(previous);
    return false;
}

static void subghz_txrx_worker_pair_callback(void* context, bool level, uint32_t duration) {
    SubGhzTxRxReceiverContext* receiver_context = context;
    furi_check(receiver_context);
    subghz_receiver_decode(receiver_context->receiver, level, duration);
    // Count samples after decode: a decoder callback is emitted before the
    // terminating gap has been consumed, matching the upstream air-time model.
    subghz_txrx_add_air_time(receiver_context->instance, duration);
}

static void subghz_txrx_worker_overrun_callback(void* context) {
    SubGhzTxRxReceiverContext* receiver_context = context;
    furi_check(receiver_context);
    subghz_receiver_reset(receiver_context->receiver);
    subghz_txrx_clear_nice_press(receiver_context->receiver);
}

static void subghz_txrx_radio_device_power_on(SubGhzTxRx* instance) {
    subghz_radio_broker_external_power_on(instance->radio_broker, &instance->radio_lease);
}

static void subghz_txrx_radio_device_power_off(SubGhzTxRx* instance) {
    subghz_radio_broker_external_power_off(instance->radio_broker, &instance->radio_lease);
}

static void subghz_txrx_radio_state(SubGhzTxRx* instance, SubGhzRadioBrokerState state) {
    subghz_radio_broker_set_state(instance->radio_broker, &instance->radio_lease, state);
}

static SubGhzRadioBrokerDevice subghz_txrx_broker_device(SubGhzTxRx* instance) {
    if(instance->radio_device_type == SubGhzRadioDeviceTypeInternal) {
        return SubGhzRadioBrokerDeviceInternal;
    }
    if(instance->radio_device_type == SubGhzRadioDeviceTypeExternalCC1101) {
        return SubGhzRadioBrokerDeviceExternalCC1101;
    }
    return SubGhzRadioBrokerDeviceDual;
}

static void subghz_txrx_receiver_callback(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    SubGhzTxRxReceiverContext* receiver_context = context;
    SubGhzTxRx* instance = receiver_context->instance;

    furi_check(furi_mutex_acquire(instance->rx_callback_mutex, FuriWaitForever) == FuriStatusOk);
    const SubGhzDevice* source_device = receiver_context->source == SubGhzRadioDeviceTypeInternal ?
                                            instance->diversity_radio_device :
                                            instance->radio_device;
    if(instance->radio_device_type != SubGhzRadioDeviceTypeAuto) {
        source_device = instance->radio_device;
    }
    const float source_rssi = source_device ? subghz_devices_get_rssi(source_device) : -127.0f;
    const uint8_t source_hash = subghz_protocol_decoder_base_get_hash_data(decoder_base);
    const uint32_t now = furi_get_tick();
    const bool same_frame = source_hash == instance->last_rx_hash &&
                            (now - instance->last_rx_tick) < 500U;
    if(!same_frame || source_rssi > instance->last_rx_rssi) {
        instance->last_rx_device_type = receiver_context->source;
        instance->last_rx_rssi = source_rssi;
        instance->last_rx_hash = source_hash;
    }
    instance->last_rx_tick = now;
    if(instance->rx_callback) {
        instance->rx_callback(receiver, decoder_base, instance->rx_context);
    }
    furi_mutex_release(instance->rx_callback_mutex);
}

static void subghz_txrx_configure_receiver(
    SubGhzTxRx* instance,
    SubGhzWorker* worker,
    SubGhzReceiver* receiver,
    SubGhzTxRxReceiverContext* context) {
    subghz_receiver_set_filter(receiver, instance->receiver_filter);
    subghz_receiver_set_modulation_filter(
        receiver,
        subghz_preset_modulation(
            furi_string_get_cstr(instance->preset->name),
            instance->preset->data,
            instance->preset->data_size));
    subghz_receiver_set_rx_callback(receiver, subghz_txrx_receiver_callback, context);
    context->receiver = receiver;
    subghz_worker_set_overrun_callback(worker, subghz_txrx_worker_overrun_callback);
    subghz_worker_set_pair_callback(worker, subghz_txrx_worker_pair_callback);
    subghz_worker_set_context(worker, context);
}

static void subghz_txrx_diversity_free(SubGhzTxRx* instance) {
    if(instance->diversity_worker) {
        furi_check(!subghz_worker_is_running(instance->diversity_worker));
        subghz_worker_free(instance->diversity_worker);
        instance->diversity_worker = NULL;
    }
    if(instance->diversity_receiver) {
        subghz_receiver_free(instance->diversity_receiver);
        instance->diversity_receiver = NULL;
    }
    instance->diversity_decoder_result = NULL;
    instance->diversity_radio_device = NULL;
    instance->diversity_rx_active = false;
}

static void subghz_txrx_diversity_alloc(SubGhzTxRx* instance) {
    if(instance->diversity_worker) return;

    instance->diversity_worker =
        subghz_worker_alloc_with_capacity(SUBGHZ_DIVERSITY_STREAM_CAPACITY);
    instance->diversity_receiver = subghz_receiver_alloc_init(instance->environment);
    instance->diversity_radio_device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    instance->diversity_receiver_context.instance = instance;
    instance->diversity_receiver_context.source = SubGhzRadioDeviceTypeInternal;
    subghz_txrx_configure_receiver(
        instance,
        instance->diversity_worker,
        instance->diversity_receiver,
        &instance->diversity_receiver_context);
}

SubGhzTxRx* subghz_txrx_alloc(SubGhzProtocolPackGroup protocol_pack_group) {
    SubGhzTxRx* instance = calloc(1, sizeof(SubGhzTxRx));
    instance->radio_broker = furi_record_open(RECORD_SUBGHZ_RADIO_BROKER);
    furi_check(subghz_radio_broker_acquire(
        instance->radio_broker, "system_subghz", FuriWaitForever, &instance->radio_lease));
    subghz_txrx_tx_block_reserve(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
    instance->setting = subghz_setting_alloc();
    subghz_setting_load(instance->setting, EXT_PATH("subghz/assets/setting_user"));
    instance->rx_profile_preset_owned = subghz_rx_profiles_init(instance->setting);

    instance->preset = malloc(sizeof(SubGhzRadioPreset));
    instance->preset->name = furi_string_alloc();
    subghz_txrx_set_default_preset(instance, 0);

    instance->txrx_state = SubGhzTxRxStateSleep;

    subghz_txrx_hopper_set_state(instance, SubGhzHopperStateOFF);
    instance->hopper_idx_frequency = 0;
    instance->preset_hopper_idx = 0;
    subghz_txrx_speaker_set_state(instance, SubGhzSpeakerStateDisable);
    subghz_txrx_set_debug_pin_state(instance, false);

    instance->worker = subghz_worker_alloc();
    instance->rx_callback_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    instance->air_time_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    instance->air_time_us = 0;
    instance->fff_data = flipper_format_string_alloc();
    instance->tx_from_internal_fff = false;
    instance->rx_callback = NULL;
    instance->rx_context = NULL;
    instance->receiver_filter = SubGhzProtocolFlag_Decodable;

    instance->environment = subghz_environment_alloc();
    instance->is_database_loaded =
        subghz_environment_load_keystore(instance->environment, SUBGHZ_KEYSTORE_DIR_NAME);
    subghz_environment_load_keystore(instance->environment, SUBGHZ_KEYSTORE_DIR_EXTENDED);
    subghz_environment_load_keystore(instance->environment, SUBGHZ_KEYSTORE_DIR_USER_NAME);
    subghz_environment_set_alutech_at_4n_rainbow_table_file_name(
        instance->environment, SUBGHZ_ALUTECH_AT_4N_DIR_NAME);
    subghz_environment_set_nice_flor_s_rainbow_table_file_name(
        instance->environment, SUBGHZ_NICE_FLOR_S_DIR_NAME);
    instance->protocol_pack_registry = subghz_protocol_pack_registry_alloc(
        &subghz_protocol_registry, SUBGHZ_PROTOCOL_PLUGIN_PATH, protocol_pack_group);
    instance->protocol_pack_group = protocol_pack_group;
    subghz_environment_set_protocol_registry(
        instance->environment,
        subghz_protocol_pack_registry_get(instance->protocol_pack_registry));
    instance->receiver = subghz_receiver_alloc_init(instance->environment);
    instance->primary_receiver_context.instance = instance;
    instance->primary_receiver_context.source = SubGhzRadioDeviceTypeInternal;
    instance->last_rx_device_type = SubGhzRadioDeviceTypeInternal;
    instance->last_rx_rssi = -127.0f;
    subghz_txrx_configure_receiver(
        instance, instance->worker, instance->receiver, &instance->primary_receiver_context);

    //set default device External
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateProbing);
    subghz_devices_init();
    instance->radio_device_type = SubGhzRadioDeviceTypeInternal;
    instance->radio_device_type =
        subghz_txrx_radio_device_set(instance, SubGhzRadioDeviceTypeExternalCC1101);
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateInitialized);

    return instance;
}

bool subghz_txrx_reload_protocol_pack(
    SubGhzTxRx* instance,
    SubGhzProtocolPackGroup protocol_pack_group) {
    furi_assert(instance);

    if(protocol_pack_group >= SubGhzProtocolPackGroupCount) return false;
    if(protocol_pack_group == instance->protocol_pack_group) return true;
    if(instance->txrx_state == SubGhzTxRxStateTx) return false;

    const bool resume_rx = instance->txrx_state == SubGhzTxRxStateRx;
    subghz_txrx_stop(instance);

    const bool diversity_enabled = instance->radio_device_type == SubGhzRadioDeviceTypeAuto;
    subghz_txrx_diversity_free(instance);
    subghz_worker_set_context(instance->worker, NULL);
    subghz_receiver_free(instance->receiver);
    subghz_protocol_pack_registry_free(instance->protocol_pack_registry);

    instance->protocol_pack_registry = subghz_protocol_pack_registry_alloc(
        &subghz_protocol_registry, SUBGHZ_PROTOCOL_PLUGIN_PATH, protocol_pack_group);
    instance->protocol_pack_group = protocol_pack_group;
    subghz_environment_set_protocol_registry(
        instance->environment,
        subghz_protocol_pack_registry_get(instance->protocol_pack_registry));

    instance->receiver = subghz_receiver_alloc_init(instance->environment);
    subghz_txrx_configure_receiver(
        instance, instance->worker, instance->receiver, &instance->primary_receiver_context);
    if(diversity_enabled) subghz_txrx_diversity_alloc(instance);
    instance->decoder_result = subghz_receiver_search_decoder_base_by_name(
        instance->receiver, SUBGHZ_PROTOCOL_BIN_RAW_NAME);
    if(instance->diversity_receiver) {
        instance->diversity_decoder_result = subghz_receiver_search_decoder_base_by_name(
            instance->diversity_receiver, SUBGHZ_PROTOCOL_BIN_RAW_NAME);
    }

    if(resume_rx) subghz_txrx_rx_start(instance);
    return true;
}

SubGhzProtocolPackGroup subghz_txrx_get_protocol_pack_group(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->protocol_pack_group;
}

const SubGhzProtocolPackReport* subghz_txrx_get_protocol_pack_report(SubGhzTxRx* instance) {
    furi_assert(instance);
    return subghz_protocol_pack_registry_get_report(instance->protocol_pack_registry);
}

void subghz_txrx_free(SubGhzTxRx* instance) {
    furi_assert(instance);

    subghz_txrx_stop(instance);
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateCleaningUp);
    subghz_txrx_tx_block_wanted = 0;
    subghz_txrx_tx_block_drop();
    if(instance->radio_device_type != SubGhzRadioDeviceTypeInternal) {
        subghz_txrx_radio_device_power_off(instance);
        subghz_devices_end(instance->radio_device);
    }

    subghz_devices_deinit();
    subghz_radio_broker_release(instance->radio_broker, &instance->radio_lease);
    furi_record_close(RECORD_SUBGHZ_RADIO_BROKER);

    subghz_txrx_diversity_free(instance);
    subghz_worker_free(instance->worker);
    subghz_receiver_free(instance->receiver);
    subghz_protocol_pack_registry_free(instance->protocol_pack_registry);
    subghz_environment_free(instance->environment);
    flipper_format_free(instance->fff_data);
    furi_string_free(instance->preset->name);
    subghz_setting_free(instance->setting);
    furi_mutex_free(instance->rx_callback_mutex);
    furi_mutex_free(instance->air_time_mutex);

    free(instance->preset);
    free(instance);
}

bool subghz_txrx_is_database_loaded(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->is_database_loaded;
}

void subghz_txrx_set_preset(
    SubGhzTxRx* instance,
    const char* preset_name,
    uint32_t frequency,
    uint8_t* preset_data,
    size_t preset_data_size) {
    furi_assert(instance);
    furi_string_set(instance->preset->name, preset_name);

    SubGhzRadioPreset* preset = instance->preset;
    preset->frequency = frequency;
    preset->data = preset_data;
    preset->data_size = preset_data_size;
    const SubGhzProtocolFlag modulation =
        subghz_preset_modulation(preset_name, preset_data, preset_data_size);
    if(instance->receiver) subghz_receiver_set_modulation_filter(instance->receiver, modulation);
    // AUTO diversity programs the same preset into both radios. Receivers still
    // own separate gates and decoder state; no broker-global modulation state.
    if(instance->diversity_receiver)
        subghz_receiver_set_modulation_filter(instance->diversity_receiver, modulation);
}

uint8_t*
    subghz_txrx_set_tx_power(uint8_t* preset_data, size_t preset_data_size, uint8_t tx_power) {
#define PRESET_POWER_OFFSET_FM 8
#define PRESET_POWER_OFFSET_AM 7
#define TX_PATABLE_OFFSET_AM   8
#define TX_PATABLE_COUNT       17

    //I had to skip the +10dBM and -6dBm Values, use only ones AM/FM have in common.
    //Highest Value is 12dBm for AM, 10 for FM. So Menu needs to reflect that.
    const uint8_t tx_pa_table[TX_PATABLE_COUNT] = {
        0,
        0xC0, //12dBm
        0xCD, //7dBm
        0x86, //5dBm
        0x50, //0dBm
        0x26, // -10dBm
        0x1D, // -15dBm
        0x17, //-20dBm
        0x03, //-30dBm
        0xC0, // 10dBm
        0xC8, //7dBm
        0x84, //5dBm
        0x60, //0dBm
        0x34, //-10dBm
        0x1D, //-15dBm
        0x0E, // -20dBm
        0x12, //-30dBm
    };

    //Grab the AM and FM byte now, so we can do proper checks.
    uint8_t fm_byte = preset_data[preset_data_size - PRESET_POWER_OFFSET_FM];
    uint8_t am_byte = preset_data[preset_data_size - PRESET_POWER_OFFSET_AM];

    //Set the TX Power Here in the CC1101 register...

    //If we have both bytes 1st bytes set or none, this isnt a preset we can deal with here.
    if(fm_byte && !am_byte) {
        //Use FM Table
        if(tx_power) {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_FM] =
                tx_pa_table[TX_PATABLE_OFFSET_AM + tx_power];
        } else {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_FM] =
                tx_pa_table[1]; //Max Power 0xC0 10dBm
        }
    } else if(am_byte && !fm_byte) {
        //Use AM Table
        if(tx_power) {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_AM] = tx_pa_table[tx_power];
        } else {
            preset_data[preset_data_size - PRESET_POWER_OFFSET_AM] =
                tx_pa_table[1]; //Max Power 0xC0 12dBm
        }
    }

    //Pass back the preset_so we can call one liners.
    return preset_data;
}

const char* subghz_txrx_get_preset_name(SubGhzTxRx* instance, const char* preset) {
    UNUSED(instance);
    const char* preset_name = "";
    if(!strcmp(preset, "FuriHalSubGhzPresetOok270Async")) {
        preset_name = "AM270";
    } else if(!strcmp(preset, "FuriHalSubGhzPresetOok650Async")) {
        preset_name = "AM650";
    } else if(!strcmp(preset, "FuriHalSubGhzPreset2FSKDev238Async")) {
        preset_name = "FM238";
    } else if(!strcmp(preset, "FuriHalSubGhzPreset2FSKDev12KAsync")) {
        preset_name = "FM12K";
    } else if(!strcmp(preset, "FuriHalSubGhzPreset2FSKDev476Async")) {
        preset_name = "FM476";
    } else if(!strcmp(preset, "FuriHalSubGhzPresetCustom")) {
        preset_name = "CUSTOM";
    } else {
        FURI_LOG_E(TAG, "Unknown preset");
    }
    return preset_name;
}

SubGhzRadioPreset subghz_txrx_get_preset(SubGhzTxRx* instance) {
    furi_assert(instance);
    return *instance->preset;
}

void subghz_txrx_get_frequency_and_modulation(
    SubGhzTxRx* instance,
    FuriString* frequency,
    FuriString* modulation,
    bool long_name) {
    furi_assert(instance);
    SubGhzRadioPreset* preset = instance->preset;
    if(frequency != NULL) {
        furi_string_printf(
            frequency,
            "%03ld.%02ld",
            preset->frequency / 1000000 % 1000,
            preset->frequency / 10000 % 100);
    }
    if(modulation != NULL) {
        if(long_name) {
            furi_string_printf(modulation, "%s", furi_string_get_cstr(preset->name));
        } else {
            furi_string_printf(modulation, "%.2s", furi_string_get_cstr(preset->name));
        }
    }
}

static void subghz_txrx_begin(SubGhzTxRx* instance, uint8_t* preset_data) {
    furi_assert(instance);
    subghz_txrx_radio_device_poll_active(instance);
    subghz_devices_reset(instance->radio_device);
    subghz_devices_idle(instance->radio_device);
    subghz_devices_load_preset(instance->radio_device, FuriHalSubGhzPresetCustom, preset_data);
    if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
       instance->diversity_radio_device) {
        subghz_devices_reset(instance->diversity_radio_device);
        subghz_devices_idle(instance->diversity_radio_device);
        subghz_devices_load_preset(
            instance->diversity_radio_device, FuriHalSubGhzPresetCustom, preset_data);
    }
    instance->txrx_state = SubGhzTxRxStateIDLE;
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateInitialized);
}

static uint32_t subghz_txrx_rx(SubGhzTxRx* instance, uint32_t frequency) {
    furi_assert(instance);
    furi_assert(
        instance->txrx_state != SubGhzTxRxStateRx && instance->txrx_state != SubGhzTxRxStateSleep);

    subghz_devices_idle(instance->radio_device);

    uint32_t value = subghz_devices_set_frequency(instance->radio_device, frequency);
    if(value == 0U) {
        if(instance->radio_device_type != SubGhzRadioDeviceTypeInternal) {
            FURI_LOG_W(TAG, "External radio retune failed, falling back to internal");
            subghz_txrx_radio_device_fallback_internal(instance);
            subghz_txrx_begin(instance, instance->preset->data);
            return subghz_txrx_rx(instance, frequency);
        }

        FURI_LOG_E(TAG, "Internal radio retune failed");
        return 0U;
    }

    subghz_devices_flush_rx(instance->radio_device);
    if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
       instance->diversity_radio_device) {
        subghz_devices_idle(instance->diversity_radio_device);
        subghz_devices_set_frequency(instance->diversity_radio_device, frequency);
        subghz_devices_flush_rx(instance->diversity_radio_device);
    }
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateRx);
    subghz_txrx_speaker_on(instance);

    subghz_devices_start_async_rx(
        instance->radio_device, subghz_worker_rx_callback, instance->worker);
    if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
       instance->diversity_radio_device && instance->diversity_worker) {
        subghz_devices_start_async_rx(
            instance->diversity_radio_device,
            subghz_worker_rx_callback,
            instance->diversity_worker);
        instance->diversity_rx_active = true;
    }
    subghz_worker_start(instance->worker);
    if(instance->diversity_rx_active) subghz_worker_start(instance->diversity_worker);
    instance->txrx_state = SubGhzTxRxStateRx;
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateAsyncRx);
    return value;
}

static void subghz_txrx_idle(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->txrx_state != SubGhzTxRxStateSleep) {
        subghz_devices_idle(instance->radio_device);
        if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
           instance->diversity_radio_device) {
            subghz_devices_idle(instance->diversity_radio_device);
        }
        subghz_txrx_speaker_off(instance);
        instance->txrx_state = SubGhzTxRxStateIDLE;
        subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateInitialized);
    }
}

static void subghz_txrx_rx_end(SubGhzTxRx* instance) {
    furi_assert(instance);
    furi_assert(instance->txrx_state == SubGhzTxRxStateRx);

    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateCleaningUp);
    if(subghz_worker_is_running(instance->worker)) {
        subghz_worker_stop(instance->worker);
    }
    subghz_devices_stop_async_rx(instance->radio_device);
    if(instance->diversity_rx_active) {
        if(subghz_worker_is_running(instance->diversity_worker)) {
            subghz_worker_stop(instance->diversity_worker);
        }
        subghz_devices_stop_async_rx(instance->diversity_radio_device);
        instance->diversity_rx_active = false;
    }
    subghz_txrx_speaker_off(instance);
    instance->txrx_state = SubGhzTxRxStateIDLE;
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateInitialized);
}

void subghz_txrx_sleep(SubGhzTxRx* instance) {
    furi_assert(instance);
    subghz_devices_sleep(instance->radio_device);
    if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
       instance->diversity_radio_device) {
        subghz_devices_sleep(instance->diversity_radio_device);
    }
    instance->txrx_state = SubGhzTxRxStateSleep;
}

static bool subghz_txrx_tx(SubGhzTxRx* instance, uint32_t frequency) {
    furi_assert(instance);
    furi_assert(instance->txrx_state != SubGhzTxRxStateSleep);

    subghz_devices_idle(instance->radio_device);
    if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
       instance->diversity_radio_device) {
        subghz_devices_idle(instance->diversity_radio_device);
    }
    subghz_devices_set_frequency(instance->radio_device, frequency);

    bool ret = subghz_devices_set_tx(instance->radio_device);
    if(ret) {
        subghz_txrx_speaker_on(instance);
        instance->txrx_state = SubGhzTxRxStateTx;
        subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateTx);
    }

    return ret;
}

SubGhzTxRxStartTxState subghz_txrx_tx_start(SubGhzTxRx* instance, FlipperFormat* flipper_format) {
    furi_assert(instance);
    furi_assert(flipper_format);

    subghz_txrx_stop(instance);

    // Only the internal format is bound to the currently opened file.
    // History and RX signals use a separate format and must never trigger save-back.
    instance->tx_from_internal_fff = (flipper_format == instance->fff_data);
    instance->last_validation = SubGhzRadioBrokerValidationOk;

    SubGhzTxRxStartTxState ret = SubGhzTxRxStartTxStateErrorParserOthers;
    FuriString* temp_str = furi_string_alloc();
    do {
        if(!flipper_format_rewind(flipper_format)) {
            FURI_LOG_E(TAG, "Rewind error");
            break;
        }
        if(!flipper_format_read_string(flipper_format, "Protocol", temp_str)) {
            FURI_LOG_E(TAG, "Missing Protocol");
            break;
        }
        SubGhzRadioPreset* preset = instance->preset;
        // Asked first: nobody may delete signals or move a rolling counter for a send that is
        // refused anyway. The driver of the external module does not block any frequency
        if((instance->radio_device_type == SubGhzRadioDeviceTypeInternal) && preset->frequency &&
           !furi_hal_subghz_is_tx_allowed(preset->frequency)) {
            FURI_LOG_E(TAG, "Only Rx");
            ret = SubGhzTxRxStartTxStateErrorOnlyRx;
            break;
        }
        // Hand the held block back so the encoder can take it, and measure after that: together
        // with free heap next to it, it can serve a wider protocol than it was held for
        subghz_txrx_tx_block_drop();
        ret = SubGhzTxRxStartTxStateOk;

        bool fits = subghz_txrx_tx_memory_available(
            subghz_txrx_tx_block_need(furi_string_get_cstr(temp_str)));
        if(fits) {
            instance->transmitter = subghz_transmitter_alloc_init(
                instance->environment, furi_string_get_cstr(temp_str));
            // The radio is asked for before the encoder reads the signal, as that can move a
            // rolling counter. KeeLoq and Alutech packs grow their buffer only after this
            fits = subghz_txrx_tx_memory_available(SUBGHZ_TX_RADIO_BLOCK);
        }

        if(!fits) {
            FURI_LOG_E(TAG, "Not enough free heap");
            ret = SubGhzTxRxStartTxStateErrorNoMemory;
        } else if(instance->transmitter) {
            const SubGhzProtocolEncoderBase* encoder =
                subghz_transmitter_get_protocol_instance(instance->transmitter);
            instance->last_validation = subghz_radio_broker_validate_protocol(
                encoder ? encoder->protocol : NULL,
                preset->frequency,
                subghz_radio_broker_preset_from_short_name(
                    furi_string_get_cstr(preset->name)),
                subghz_txrx_broker_device(instance),
                true);

            if(instance->last_validation != SubGhzRadioBrokerValidationOk) {
                FURI_LOG_W(TAG, "Protocol capability rejected: %u", instance->last_validation);
                ret = SubGhzTxRxStartTxStateErrorCapability;
            } else if(
                subghz_transmitter_deserialize(instance->transmitter, flipper_format) ==
                SubGhzProtocolStatusOk) {
                uint8_t* preset_data = NULL;
                if(strcmp(furi_string_get_cstr(preset->name), "") != 0) {
                    preset_data = subghz_setting_get_preset_data_by_name(
                        instance->setting, furi_string_get_cstr(preset->name));
                }
                if(preset_data != NULL) {
                    subghz_txrx_begin(instance, preset_data);
                    if(preset->frequency) {
                        if(!subghz_txrx_tx(instance, preset->frequency)) {
                            FURI_LOG_E(TAG, "Only Rx");
                            ret = SubGhzTxRxStartTxStateErrorOnlyRx;
                        }
                    } else {
                        ret = SubGhzTxRxStartTxStateErrorParserOthers;
                    }

                } else {
                    FURI_LOG_E(
                        TAG, "Unknown name preset \" %s \"", furi_string_get_cstr(preset->name));
                    ret = SubGhzTxRxStartTxStateErrorParserOthers;
                }

                if(ret == SubGhzTxRxStartTxStateOk) {
                    //Start TX
                    subghz_devices_start_async_tx(
                        instance->radio_device, subghz_transmitter_yield, instance->transmitter);
                    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateAsyncTx);
                }
            } else {
                ret = SubGhzTxRxStartTxStateErrorParserOthers;
            }
        } else {
            FURI_LOG_E(TAG, "Protocol \"%s\" has no encoder", furi_string_get_cstr(temp_str));
            ret = SubGhzTxRxStartTxStateErrorParserOthers;
        }
        if(ret != SubGhzTxRxStartTxStateOk) {
            if(instance->transmitter) {
                subghz_transmitter_free(instance->transmitter);
                instance->transmitter = NULL;
            }
            if(instance->txrx_state != SubGhzTxRxStateIDLE) {
                subghz_txrx_idle(instance);
            }
            subghz_txrx_tx_block_take_back();
        }

    } while(false);
    furi_string_free(temp_str);
    return ret;
}

SubGhzRadioBrokerValidation subghz_txrx_get_last_validation(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->last_validation;
}

bool subghz_txrx_rebuild_from_fff(SubGhzTxRx* instance, FlipperFormat* flipper_format) {
    furi_assert(instance);
    furi_assert(flipper_format);

    subghz_txrx_stop(instance);

    bool rebuilt = false;
    FuriString* temp_str = furi_string_alloc();
    SubGhzTransmitter* transmitter = NULL;

    do {
        if(!flipper_format_rewind(flipper_format)) {
            FURI_LOG_E(TAG, "Rewind error");
            break;
        }
        if(!flipper_format_read_string(flipper_format, "Protocol", temp_str)) {
            FURI_LOG_E(TAG, "Missing Protocol");
            break;
        }

        transmitter =
            subghz_transmitter_alloc_init(instance->environment, furi_string_get_cstr(temp_str));
        if(!transmitter) {
            FURI_LOG_E(TAG, "Protocol not found");
            break;
        }

        rebuilt = subghz_transmitter_deserialize(transmitter, flipper_format) ==
                  SubGhzProtocolStatusOk;
        if(!rebuilt) {
            FURI_LOG_E(TAG, "Protocol rebuild failed");
            break;
        }
    } while(false);

    if(transmitter) {
        subghz_transmitter_free(transmitter);
    }
    furi_string_free(temp_str);

    return rebuilt;
}

void subghz_txrx_rx_start(SubGhzTxRx* instance) {
    furi_assert(instance);
    subghz_txrx_stop(instance);
    // Start a fresh asynchronous session only after every decoder is reset.
    subghz_txrx_receiver_reset(instance);
    // A send that ended on a tight heap can leave the block untaken. Everything it used is
    // back by now, so this is the moment to try again rather than go without it all session
    subghz_txrx_tx_block_take_back();
    uint8_t* preset_data = subghz_setting_get_preset_data_by_name(
        subghz_txrx_get_setting(instance), furi_string_get_cstr(instance->preset->name));
    if(!preset_data) {
        FURI_LOG_E(TAG, "Unknown preset; radio remains stopped");
        return;
    }
    subghz_txrx_begin(instance, preset_data);
    subghz_txrx_rx(instance, instance->preset->frequency);
}

void subghz_txrx_set_need_save_callback(
    SubGhzTxRx* instance,
    SubGhzTxRxNeedSaveCallback callback,
    void* context) {
    furi_assert(instance);
    instance->need_save_callback = callback;
    instance->need_save_context = context;
}

static void subghz_txrx_tx_stop(SubGhzTxRx* instance) {
    furi_assert(instance);
    furi_assert(instance->txrx_state == SubGhzTxRxStateTx);
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateCleaningUp);
    //Stop TX
    subghz_devices_stop_async_tx(instance->radio_device);
    subghz_transmitter_stop(instance->transmitter);
    subghz_transmitter_free(instance->transmitter);
    instance->transmitter = NULL;
    subghz_txrx_tx_block_take_back();

    // Persist a dynamic counter only when TX used the format bound to file_path.
    if(instance->tx_from_internal_fff &&
       instance->decoder_result->protocol->type == SubGhzProtocolTypeDynamic) {
        if(instance->need_save_callback) {
            instance->need_save_callback(instance->need_save_context);
        }
    }
    subghz_txrx_idle(instance);
    subghz_txrx_speaker_off(instance);
}

FlipperFormat* subghz_txrx_get_fff_data(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->fff_data;
}

SubGhzSetting* subghz_txrx_get_setting(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->setting;
}

void subghz_txrx_stop(SubGhzTxRx* instance) {
    furi_assert(instance);

    switch(instance->txrx_state) {
    case SubGhzTxRxStateTx:
        subghz_txrx_tx_stop(instance);
        subghz_txrx_speaker_unmute(instance);
        break;
    case SubGhzTxRxStateRx:
        subghz_txrx_rx_end(instance);
        subghz_txrx_speaker_mute(instance);
        break;

    default:
        break;
    }
}

void subghz_txrx_hopper_update(
    SubGhzTxRx* instance,
    float stay_threshold,
    bool hop_frequency,
    bool hop_preset) {
    furi_assert(instance);

    switch(instance->hopper_state) {
    case SubGhzHopperStateOFF:
    case SubGhzHopperStatePause:
        return;
    default:
        break;
    }

    bool signal_present = subghz_txrx_radio_device_get_rssi(instance) > stay_threshold;
    if(instance->hopper_state == SubGhzHopperStateRSSITimeOut) {
        instance->hopper_hold_ticks++;
        if(signal_present) {
            instance->hopper_timeout = SUBGHZ_HOPPER_RELEASE_TICKS;
        }
        if(instance->hopper_hold_ticks < SUBGHZ_HOPPER_MAX_HOLD_TICKS &&
           (signal_present || instance->hopper_timeout > 0)) {
            if(!signal_present) instance->hopper_timeout--;
            return;
        }
        instance->hopper_state = SubGhzHopperStateRunning;
        instance->hopper_hold_ticks = 0;
    } else {
        if(signal_present) {
            instance->hopper_timeout = SUBGHZ_HOPPER_RELEASE_TICKS;
            instance->hopper_hold_ticks = 0;
            instance->hopper_state = SubGhzHopperStateRSSITimeOut;
            return;
        }
        instance->hopper_hold_ticks = 0;
        if(instance->hopper_timeout > 0) {
            instance->hopper_timeout--;
            return;
        }
    }

    size_t frequency_count = subghz_setting_get_hopper_frequency_count(instance->setting);
    size_t configured_preset_count = subghz_setting_get_hopper_preset_count(instance->setting);
    size_t preset_count = configured_preset_count > 0 ?
                              configured_preset_count :
                              subghz_setting_get_preset_count(instance->setting);
    const int profile_preset_index =
        hop_preset && configured_preset_count == 0 && instance->rx_profile_preset_owned ?
            subghz_setting_get_inx_preset_by_name(instance->setting, SUBGHZ_RX_CUSTOM_NAME) :
            -1;
    if(profile_preset_index >= 0) preset_count--;
    size_t frequency_index = instance->hopper_idx_frequency;
    size_t preset_hopper_index = instance->preset_hopper_idx;
    if(!subghz_hopper_plan_next(
           &frequency_index,
           &preset_hopper_index,
           hop_frequency,
           hop_preset,
           frequency_count,
           preset_count,
           NULL)) {
        return;
    }
    instance->hopper_idx_frequency = (uint8_t)frequency_index;
    instance->preset_hopper_idx = preset_hopper_index;

    // Resolve the table index before stopping RX. Only the two updated indices
    // from the planner are needed; its optional change-report struct is unused.
    size_t preset_index = preset_hopper_index;
    if(hop_preset) {
        if(configured_preset_count > 0) {
            preset_index =
                subghz_setting_get_hopper_preset_index(instance->setting, preset_hopper_index);
        } else if(profile_preset_index >= 0 && preset_index >= (size_t)profile_preset_index) {
            preset_index++;
        }
    }

    uint32_t frequency =
        hop_frequency ?
            subghz_setting_get_hopper_frequency(instance->setting, frequency_index) :
            instance->preset->frequency;

    if(instance->txrx_state == SubGhzTxRxStateRx) {
        subghz_txrx_rx_end(instance);
    }
    if(instance->txrx_state == SubGhzTxRxStateIDLE) {
        subghz_txrx_receiver_reset(instance);
        if(hop_preset) {
            subghz_txrx_set_preset_internal(instance, frequency, preset_index, 0);
            subghz_devices_load_preset(
                instance->radio_device, FuriHalSubGhzPresetCustom, instance->preset->data);
            if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
               instance->diversity_radio_device) {
                subghz_devices_load_preset(
                    instance->diversity_radio_device,
                    FuriHalSubGhzPresetCustom,
                    instance->preset->data);
            }
        } else {
            instance->preset->frequency = frequency;
        }
        subghz_txrx_rx(instance, frequency);
        instance->hopper_timeout = SUBGHZ_HOPPER_DWELL_TICKS;
    }
}

SubGhzHopperState subghz_txrx_hopper_get_state(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->hopper_state;
}

void subghz_txrx_hopper_set_state(SubGhzTxRx* instance, SubGhzHopperState state) {
    furi_assert(instance);
    instance->hopper_state = state;
    instance->hopper_timeout = state == SubGhzHopperStateRunning ? SUBGHZ_HOPPER_DWELL_TICKS : 0;
    instance->hopper_hold_ticks = 0;
}

void subghz_txrx_hopper_unpause(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->hopper_state == SubGhzHopperStatePause) {
        instance->hopper_state = SubGhzHopperStateRunning;
    }
}

void subghz_txrx_hopper_pause(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->hopper_state == SubGhzHopperStateRunning) {
        instance->hopper_state = SubGhzHopperStatePause;
    }
}

void subghz_txrx_speaker_on(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->debug_pin_state) {
        subghz_devices_set_async_mirror_pin(instance->radio_device, &gpio_ibutton);
    }

    if(instance->speaker_state == SubGhzSpeakerStateEnable) {
        if(furi_hal_speaker_acquire(30)) {
            if(!instance->debug_pin_state) {
                subghz_devices_set_async_mirror_pin(instance->radio_device, &gpio_speaker);
            }
        }
    }
}

void subghz_txrx_speaker_off(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->debug_pin_state) {
        subghz_devices_set_async_mirror_pin(instance->radio_device, NULL);
    }
    if(instance->speaker_state != SubGhzSpeakerStateDisable) {
        if(furi_hal_speaker_is_mine()) {
            if(!instance->debug_pin_state) {
                subghz_devices_set_async_mirror_pin(instance->radio_device, NULL);
            }
            furi_hal_speaker_release();
            if(instance->speaker_state == SubGhzSpeakerStateShutdown)
                instance->speaker_state = SubGhzSpeakerStateDisable;
        }
    }
}

void subghz_txrx_speaker_mute(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->debug_pin_state) {
        subghz_devices_set_async_mirror_pin(instance->radio_device, NULL);
    }
    if(instance->speaker_state == SubGhzSpeakerStateEnable) {
        if(furi_hal_speaker_is_mine()) {
            if(!instance->debug_pin_state) {
                subghz_devices_set_async_mirror_pin(instance->radio_device, NULL);
            }
        }
    }
}

void subghz_txrx_speaker_unmute(SubGhzTxRx* instance) {
    furi_assert(instance);
    if(instance->debug_pin_state) {
        subghz_devices_set_async_mirror_pin(instance->radio_device, &gpio_ibutton);
    }
    if(instance->speaker_state == SubGhzSpeakerStateEnable) {
        if(furi_hal_speaker_is_mine()) {
            if(!instance->debug_pin_state) {
                subghz_devices_set_async_mirror_pin(instance->radio_device, &gpio_speaker);
            }
        }
    }
}

void subghz_txrx_speaker_set_state(SubGhzTxRx* instance, SubGhzSpeakerState state) {
    furi_assert(instance);
    instance->speaker_state = state;
}

SubGhzSpeakerState subghz_txrx_speaker_get_state(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->speaker_state;
}

bool subghz_txrx_load_decoder_by_name_protocol(SubGhzTxRx* instance, const char* name_protocol) {
    furi_assert(instance);
    furi_assert(name_protocol);
    bool res = false;
    instance->decoder_result =
        subghz_receiver_search_decoder_base_by_name(instance->receiver, name_protocol);
    if(instance->decoder_result) {
        res = true;
    }
    if(instance->diversity_receiver) {
        instance->diversity_decoder_result = subghz_receiver_search_decoder_base_by_name(
            instance->diversity_receiver, name_protocol);
        res = res && instance->diversity_decoder_result;
    }
    return res;
}

SubGhzProtocolDecoderBase* subghz_txrx_get_decoder(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->decoder_result;
}

SubGhzProtocolDecoderBase* subghz_txrx_get_diversity_decoder(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->diversity_decoder_result;
}

bool subghz_txrx_protocol_is_serializable(SubGhzTxRx* instance) {
    furi_assert(instance);
    return (instance->decoder_result->protocol->flag & SubGhzProtocolFlag_Save) ==
           SubGhzProtocolFlag_Save;
}

bool subghz_txrx_protocol_is_transmittable(SubGhzTxRx* instance, bool check_type) {
    furi_assert(instance);
    const SubGhzProtocol* protocol = instance->decoder_result->protocol;
    if(!protocol->encoder) return false;
    if(protocol == &subghz_protocol_nice_flor_s &&
       !subghz_protocol_decoder_nice_flor_s_can_transmit(instance->decoder_result))
        return false;
    if(check_type) {
        return ((protocol->flag & SubGhzProtocolFlag_Send) == SubGhzProtocolFlag_Send) &&
               protocol->encoder->deserialize && protocol->type == SubGhzProtocolTypeStatic;
    }
    return ((protocol->flag & SubGhzProtocolFlag_Send) == SubGhzProtocolFlag_Send) &&
           protocol->encoder->deserialize;
}

void subghz_txrx_receiver_set_filter(SubGhzTxRx* instance, SubGhzProtocolFlag filter) {
    furi_assert(instance);
    instance->receiver_filter = filter;
    subghz_receiver_set_filter(instance->receiver, filter);
    if(instance->diversity_receiver) {
        subghz_receiver_set_filter(instance->diversity_receiver, filter);
    }
}

void subghz_txrx_set_rx_callback(
    SubGhzTxRx* instance,
    SubGhzReceiverCallback callback,
    void* context) {
    instance->rx_callback = callback;
    instance->rx_context = context;
}

void subghz_txrx_set_raw_file_encoder_worker_callback_end(
    SubGhzTxRx* instance,
    SubGhzProtocolEncoderRAWCallbackEnd callback,
    void* context) {
    subghz_protocol_raw_file_encoder_worker_set_callback_end(
        (SubGhzProtocolEncoderRAW*)subghz_transmitter_get_protocol_instance(instance->transmitter),
        callback,
        context);
}

bool subghz_txrx_radio_device_is_external_connected(SubGhzTxRx* instance, const char* name) {
    furi_assert(instance);

    bool is_connect = false;
    bool is_otg_enabled = furi_hal_power_is_otg_enabled();

    if(!is_otg_enabled) {
        subghz_txrx_radio_device_power_on(instance);
    }

    const SubGhzDevice* device = subghz_devices_get_by_name(name);
    if(device) {
        is_connect = subghz_devices_is_connect(device);
    }

    if(!is_otg_enabled) {
        subghz_txrx_radio_device_power_off(instance);
    }
    return is_connect;
}

static SubGhzRadioDeviceType
    subghz_txrx_radio_device_apply(SubGhzTxRx* instance, SubGhzRadioDeviceType radio_device_type) {
    furi_assert(instance);

    subghz_txrx_stop(instance);
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateProbing);
    const bool wants_external = radio_device_type == SubGhzRadioDeviceTypeExternalCC1101 ||
                                radio_device_type == SubGhzRadioDeviceTypeAuto;
    const bool external_was_active = instance->radio_device &&
                                     instance->radio_device_type != SubGhzRadioDeviceTypeInternal;
    // Workers are stopped before driver teardown. Re-run the hardware self-test
    // even when the previous selection was External or Auto.
    if(external_was_active) subghz_devices_end(instance->radio_device);
    instance->radio_device_probe_tick = furi_get_tick();
    bool external_ready = false;

    if(wants_external) {
        subghz_txrx_radio_device_power_on(instance);
        const SubGhzDevice* external = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_EXT_NAME);
        external_ready = external && subghz_devices_begin(external);
        if(external && !external_ready) subghz_devices_end(external);
        if(external_ready) {
            instance->radio_device = external;
            instance->primary_receiver_context.source = SubGhzRadioDeviceTypeExternalCC1101;
            if(radio_device_type == SubGhzRadioDeviceTypeAuto) {
                subghz_txrx_diversity_alloc(instance);
                instance->radio_device_type = SubGhzRadioDeviceTypeAuto;
                subghz_radio_broker_set_selected_device(
                    instance->radio_broker, &instance->radio_lease, SubGhzRadioBrokerDeviceDual);
            } else {
                subghz_txrx_diversity_free(instance);
                instance->radio_device_type = SubGhzRadioDeviceTypeExternalCC1101;
                subghz_radio_broker_set_selected_device(
                    instance->radio_broker,
                    &instance->radio_lease,
                    SubGhzRadioBrokerDeviceExternalCC1101);
            }
        }
    }

    if(!external_ready) {
        subghz_txrx_diversity_free(instance);
        subghz_txrx_radio_device_power_off(instance);
        instance->radio_device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
        instance->radio_device_type = SubGhzRadioDeviceTypeInternal;
        instance->primary_receiver_context.source = SubGhzRadioDeviceTypeInternal;
        subghz_radio_broker_set_selected_device(
            instance->radio_broker, &instance->radio_lease, SubGhzRadioBrokerDeviceInternal);
    }

    instance->last_rx_device_type = instance->primary_receiver_context.source;
    instance->last_rx_rssi = -127.0f;
    instance->last_rx_tick = 0;
    instance->last_rx_hash = 0;
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateInitialized);
    return instance->radio_device_type;
}

SubGhzRadioDeviceType
    subghz_txrx_radio_device_set(SubGhzTxRx* instance, SubGhzRadioDeviceType radio_device_type) {
    furi_assert(instance);

    instance->preferred_radio_device_type = radio_device_type;
    return subghz_txrx_radio_device_apply(instance, radio_device_type);
}

SubGhzRadioDeviceType subghz_txrx_radio_device_reprobe_preferred(SubGhzTxRx* instance) {
    furi_assert(instance);

    const SubGhzRadioDeviceType preferred = instance->preferred_radio_device_type;
    if(preferred == SubGhzRadioDeviceTypeInternal) {
        return instance->radio_device_type == SubGhzRadioDeviceTypeInternal ?
                   instance->radio_device_type :
                   subghz_txrx_radio_device_apply(instance, SubGhzRadioDeviceTypeInternal);
    }

    if(instance->radio_device_type != SubGhzRadioDeviceTypeInternal &&
       subghz_devices_is_connect(instance->radio_device)) {
        return instance->radio_device_type;
    }

    // apply() owns teardown and the cold self-test, including failed begin().
    return subghz_txrx_radio_device_apply(instance, preferred);
}

SubGhzRadioDeviceType subghz_txrx_radio_device_fallback_internal(SubGhzTxRx* instance) {
    furi_assert(instance);
    return subghz_txrx_radio_device_apply(instance, SubGhzRadioDeviceTypeInternal);
}

bool subghz_txrx_radio_device_poll_active(SubGhzTxRx* instance) {
    if(instance->radio_device_type == SubGhzRadioDeviceTypeInternal ||
       instance->txrx_state == SubGhzTxRxStateTx)
        return false;
    const bool was_rx = instance->txrx_state == SubGhzTxRxStateRx;
    // Analyzers own synchronous RX and must perform their own shutdown.
    if(was_rx && !subghz_worker_is_running(instance->worker)) return false;
    if(subghz_devices_is_connect(instance->radio_device)) return false;
    subghz_txrx_stop(instance);
    subghz_txrx_radio_device_fallback_internal(instance);
    if(was_rx) {
        // RAW reset discards its pending SD write buffer. Keep it intact across
        // the radio change; decoded frames must restart on the new receiver.
        if(instance->receiver_filter != SubGhzProtocolFlag_RAW) {
            subghz_txrx_receiver_reset(instance);
        }
        uint8_t* preset_data = subghz_setting_get_preset_data_by_name(
            instance->setting, furi_string_get_cstr(instance->preset->name));
        if(!preset_data) {
            FURI_LOG_E(TAG, "Unknown preset; radio remains stopped");
            return true;
        }
        subghz_txrx_begin(instance, preset_data);
        subghz_txrx_rx(instance, instance->preset->frequency);
    }
    return true;
}

void subghz_txrx_radio_device_poll_reacquire(SubGhzTxRx* instance) {
    if(instance->preferred_radio_device_type == SubGhzRadioDeviceTypeInternal ||
       (instance->txrx_state != SubGhzTxRxStateIDLE &&
        instance->txrx_state != SubGhzTxRxStateSleep))
        return;
    if(instance->radio_device_type != SubGhzRadioDeviceTypeInternal) {
        subghz_txrx_radio_device_poll_active(instance);
    } else if(furi_get_tick() - instance->radio_device_probe_tick >= furi_ms_to_ticks(5000)) {
        subghz_txrx_radio_device_reprobe_preferred(instance);
    }
}

SubGhzRadioDeviceType subghz_txrx_radio_device_get(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->radio_device_type;
}

SubGhzRadioDeviceType subghz_txrx_radio_device_get_last_rx(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->last_rx_device_type;
}

float subghz_txrx_radio_device_get_rssi(SubGhzTxRx* instance) {
    furi_assert(instance);
    const float primary_rssi = subghz_devices_get_rssi(instance->radio_device);
    if(instance->radio_device_type == SubGhzRadioDeviceTypeAuto &&
       instance->diversity_radio_device) {
        const float diversity_rssi = subghz_devices_get_rssi(instance->diversity_radio_device);
        return MAX(primary_rssi, diversity_rssi);
    }
    return primary_rssi;
}

float subghz_txrx_radio_device_get_last_rx_rssi(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->last_rx_rssi;
}

const char* subghz_txrx_radio_device_get_name(SubGhzTxRx* instance) {
    furi_assert(instance);
    return subghz_devices_get_name(instance->radio_device);
}

bool subghz_txrx_radio_device_is_frequency_valid(SubGhzTxRx* instance, uint32_t frequency) {
    furi_assert(instance);
    return subghz_devices_is_frequency_valid(instance->radio_device, frequency);
}

bool subghz_txrx_analyzer_begin(SubGhzTxRx* instance, size_t preset_index, uint32_t frequency) {
    furi_assert(instance);

    if(preset_index >= subghz_setting_get_preset_count(instance->setting) ||
       !subghz_devices_is_frequency_valid(instance->radio_device, frequency)) {
        return false;
    }

    if(instance->radio_device_type != SubGhzRadioDeviceTypeInternal &&
       !subghz_devices_is_connect(instance->radio_device)) {
        subghz_txrx_radio_device_fallback_internal(instance);
        if(!subghz_devices_is_frequency_valid(instance->radio_device, frequency)) return false;
    }

    subghz_txrx_stop(instance);
    subghz_devices_reset(instance->radio_device);
    subghz_devices_idle(instance->radio_device);
    subghz_devices_load_preset(
        instance->radio_device,
        FuriHalSubGhzPresetCustom,
        subghz_setting_get_preset_data(instance->setting, preset_index));
    subghz_devices_set_frequency(instance->radio_device, frequency);
    subghz_devices_flush_rx(instance->radio_device);
    subghz_devices_set_rx(instance->radio_device);
    instance->txrx_state = SubGhzTxRxStateRx;
    subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateRx);
    return true;
}

void subghz_txrx_analyzer_end(SubGhzTxRx* instance) {
    furi_assert(instance);

    if(instance->txrx_state == SubGhzTxRxStateRx) {
        subghz_devices_idle(instance->radio_device);
        instance->txrx_state = SubGhzTxRxStateIDLE;
        subghz_txrx_radio_state(instance, SubGhzRadioBrokerStateInitialized);
    }
}

bool subghz_txrx_radio_device_is_tx_allowed(SubGhzTxRx* instance, uint32_t frequency) {
    // TODO: Remake this function to check if the frequency is allowed on specific module - for modules not based on CC1101
    furi_assert(instance);
    UNUSED(frequency);
    /*
    furi_assert(instance->txrx_state != SubGhzTxRxStateSleep);

    subghz_devices_idle(instance->radio_device);
    subghz_devices_set_frequency(instance->radio_device, frequency);

    bool ret = subghz_devices_set_tx(instance->radio_device);
    subghz_devices_idle(instance->radio_device);

    return ret;
    */
    return true;
}

void subghz_txrx_set_debug_pin_state(SubGhzTxRx* instance, bool state) {
    furi_assert(instance);
    instance->debug_pin_state = state;
}

bool subghz_txrx_get_debug_pin_state(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->debug_pin_state;
}

void subghz_txrx_reset_dynamic_and_custom_btns(SubGhzTxRx* instance) {
    furi_assert(instance);
    subghz_environment_reset_keeloq(instance->environment);

    faac_slh_reset_prog_mode();

    subghz_custom_btns_reset();

    // A scene left with the button held gets no release, and the flag outlives the app
    subghz_block_generic_global.endless_tx = false;
}

void subghz_txrx_receiver_reset(SubGhzTxRx* instance) {
    furi_assert(instance);

    subghz_receiver_reset(instance->receiver);
    subghz_txrx_clear_nice_press(instance->receiver);
    if(instance->diversity_receiver) {
        subghz_receiver_reset(instance->diversity_receiver);
        subghz_txrx_clear_nice_press(instance->diversity_receiver);
    }
}

void subghz_txrx_decode(SubGhzTxRx* instance, bool level, uint32_t duration) {
    furi_assert(instance);
    subghz_receiver_decode(instance->receiver, level, duration);
    subghz_txrx_add_air_time(instance, duration);
}

uint32_t subghz_txrx_get_air_time_ms(SubGhzTxRx* instance) {
    furi_assert(instance);
    furi_check(furi_mutex_acquire(instance->air_time_mutex, FuriWaitForever) == FuriStatusOk);
    uint32_t air_time_ms = (uint32_t)(instance->air_time_us / 1000U);
    furi_mutex_release(instance->air_time_mutex);
    return air_time_ms;
}

SubGhzReceiver* subghz_txrx_get_receiver(SubGhzTxRx* instance) {
    furi_assert(instance);
    return instance->receiver;
}

void subghz_txrx_set_default_preset(SubGhzTxRx* instance, uint32_t frequency) {
    furi_assert(instance);

    const char* default_modulation = "AM650";
    if(frequency == 0) {
        frequency = subghz_setting_get_default_frequency(subghz_txrx_get_setting(instance));
    }
    subghz_txrx_set_preset(instance, default_modulation, frequency, NULL, 0);
}

const char* subghz_txrx_set_preset_internal(
    SubGhzTxRx* instance,
    uint32_t frequency,
    uint8_t index,
    uint8_t tx_power) {
    furi_assert(instance);

    //Grab the prset name.
    SubGhzSetting* setting = subghz_txrx_get_setting(instance);
    const char* preset_name = subghz_setting_get_preset_name(setting, index);
    subghz_setting_set_default_frequency(setting, frequency);

    //Get the preset data now so we can set TX power.
    uint8_t* preset_data = subghz_setting_get_preset_data(setting, index);
    size_t preset_data_size = subghz_setting_get_preset_data_size(setting, index);

    //Edit TX power, if necessary.
    subghz_txrx_set_tx_power(preset_data, preset_data_size, tx_power);

    //Set the Updated Preset.
    subghz_txrx_set_preset(instance, preset_name, frequency, preset_data, preset_data_size);

    return preset_name;
}
