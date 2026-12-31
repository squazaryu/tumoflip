#include "subghz_history.h"
#include "subghz_diversity.h"
#include <lib/subghz/receiver.h>
#include <lib/subghz/blocks/custom_btn.h>
#include <lib/subghz/protocols/alutech_at_4n.h>
#include <lib/subghz/protocols/hcs362.h>
#include <lib/subghz/protocols/came_twee.h>
#include <lib/subghz/protocols/keeloq.h>
#include <lib/subghz/protocols/public_api.h>
#include <lib/subghz/protocols/history_name.h>

#include <furi.h>

#define TAG "SubGhzHistory"

typedef struct {
    FuriString* item_str;
    FlipperFormat* flipper_string;
    const SubGhzProtocol* protocol;
    uint8_t type;
    SubGhzRadioPreset* preset;
    SubGhzRadioDeviceType source;
    float rssi;
    DateTime datetime;
} SubGhzHistoryItem;

ARRAY_DEF(SubGhzHistoryItemArray, SubGhzHistoryItem, M_POD_OPLIST) //-V658

#define M_OPL_SubGhzHistoryItemArray_t() ARRAY_OPLIST(SubGhzHistoryItemArray, M_POD_OPLIST)

typedef struct {
    SubGhzHistoryItemArray_t data;
} SubGhzHistoryStruct;

struct SubGhzHistory {
    uint32_t last_update_air_time;
    uint16_t last_index_write;
    uint8_t code_last_hash_data;
    bool code_last_hash_data_set;
    bool code_last_identity_set;
    uint32_t code_last_identity[SUBGHZ_PRESS_IDENTITY_WORDS];
    const SubGhzProtocol* code_last_protocol;
    uint32_t code_last_frequency;
    bool full;
    FuriString* tmp_string;
    bool listed;
    SubGhzHistoryStruct* history;
};

static bool subghz_history_is_duplicate(
    SubGhzHistory* instance,
    SubGhzProtocolDecoderBase* decoder,
    SubGhzRadioPreset* preset,
    uint8_t code_hash_data,
    uint32_t air_time_ms) {
    uint32_t identity[SUBGHZ_PRESS_IDENTITY_WORDS];
    const bool identity_set = subghz_protocol_decoder_get_press_identity(decoder, identity);
    const bool same_value =
        identity_set ?
            (instance->code_last_identity_set &&
             memcmp(identity, instance->code_last_identity, sizeof(identity)) == 0) :
            (!instance->code_last_identity_set && instance->code_last_hash_data == code_hash_data);
    const bool duplicate = instance->code_last_hash_data_set &&
                           instance->code_last_protocol == decoder->protocol &&
                           instance->code_last_frequency == preset->frequency && same_value &&
                           ((air_time_ms - instance->last_update_air_time) < 500);
    instance->code_last_hash_data = code_hash_data;
    instance->code_last_hash_data_set = true;
    instance->code_last_identity_set = identity_set;
    instance->code_last_protocol = decoder->protocol;
    instance->code_last_frequency = preset->frequency;
    instance->last_update_air_time = air_time_ms;
    if(identity_set) memcpy(instance->code_last_identity, identity, sizeof(identity));
    return duplicate;
}

SubGhzHistory* subghz_history_alloc(void) {
    SubGhzHistory* instance = calloc(1, sizeof(SubGhzHistory));
    instance->tmp_string = furi_string_alloc();
    instance->history = malloc(sizeof(SubGhzHistoryStruct));
    SubGhzHistoryItemArray_init(instance->history->data);
    instance->full = false;
    return instance;
}

void subghz_history_free(SubGhzHistory* instance) {
    furi_assert(instance);
    furi_string_free(instance->tmp_string);
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            furi_string_free(item->item_str);
            furi_string_free(item->preset->name);
            free(item->preset);
            flipper_format_free(item->flipper_string);
            item->type = 0;
        }
    SubGhzHistoryItemArray_clear(instance->history->data);
    free(instance->history);
    free(instance);
}

uint32_t subghz_history_get_frequency(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->preset->frequency;
}

SubGhzRadioPreset* subghz_history_get_radio_preset(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->preset;
}

const char* subghz_history_get_preset(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return furi_string_get_cstr(item->preset->name);
}

void subghz_history_reset(SubGhzHistory* instance) {
    furi_assert(instance);
    furi_string_reset(instance->tmp_string);
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            furi_string_free(item->item_str);
            furi_string_free(item->preset->name);
            free(item->preset);
            flipper_format_free(item->flipper_string);
            item->type = 0;
        }
    SubGhzHistoryItemArray_reset(instance->history->data);
    subghz_txrx_tx_block_reserve(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
    instance->full = false;
    instance->last_index_write = 0;
    instance->code_last_hash_data = 0;
    instance->code_last_hash_data_set = false;
    instance->last_update_air_time = 0;
}

void subghz_history_restart_duplicate_timeout(SubGhzHistory* instance) {
    furi_assert(instance);
    // A scene transition pauses decoding. Forget the previous frame instead of
    // letting the wall-clock pause decide whether the next frame is a duplicate.
    instance->code_last_hash_data_set = false;
}

// The held send block only has to cover the widest protocol still in the list
static size_t subghz_history_tx_block_need(SubGhzHistory* instance) {
    size_t need = SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT;
    for(size_t i = 0; i < SubGhzHistoryItemArray_size(instance->history->data); i++) {
        const size_t item_need = subghz_txrx_tx_block_need(
            SubGhzHistoryItemArray_get(instance->history->data, i)->protocol->name);
        if(item_need > need) need = item_need;
    }
    return need;
}

void subghz_history_delete_item(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);

    if(idx < SubGhzHistoryItemArray_size(instance->history->data)) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
        furi_string_free(item->item_str);
        furi_string_free(item->preset->name);
        free(item->preset);
        flipper_format_free(item->flipper_string);
        item->type = 0;
        SubGhzHistoryItemArray_remove_v(instance->history->data, idx, idx + 1);
        instance->last_index_write--;
        // Something real changed, so the next check measures the heap as it is now
        instance->full = false;
        subghz_txrx_tx_block_shrink(subghz_history_tx_block_need(instance));
    }
}

void subghz_history_set_listed(SubGhzHistory* instance, bool listed) {
    furi_assert(instance);
    instance->listed = listed;
    if(!listed) return;
    // A send can have taken the send block back out of the memory kept for the menu. Twice the
    // margin, because long names need more than was kept
    const size_t menu = instance->last_index_write * SUBGHZ_HISTORY_RESERVE_MENU;
    if(memmgr_get_free_heap() < menu + 2 * SUBGHZ_TX_BLOCK_LEAVE) {
        subghz_txrx_tx_block_drop();
    }
    // The screen over Read is closed and its memory is free again, so check without the slack
    instance->full = false;
}

bool subghz_history_is_listed(SubGhzHistory* instance) {
    furi_assert(instance);
    return instance->listed;
}

uint16_t subghz_history_get_item(SubGhzHistory* instance) {
    furi_assert(instance);
    return instance->last_index_write;
}

uint8_t subghz_history_get_type_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->type;
}

const SubGhzProtocol* subghz_history_get_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item ? item->protocol : NULL;
}

const char* subghz_history_get_protocol_name(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(!item || !item->flipper_string) {
        FURI_LOG_E(TAG, "Missing Item");
        furi_string_reset(instance->tmp_string);
        return furi_string_get_cstr(instance->tmp_string);
    }
    flipper_format_rewind(item->flipper_string);
    if(!flipper_format_read_string(item->flipper_string, "Protocol", instance->tmp_string)) {
        FURI_LOG_E(TAG, "Missing Protocol");
        furi_string_reset(instance->tmp_string);
    }
    return furi_string_get_cstr(instance->tmp_string);
}

DateTime subghz_history_get_datetime(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(item) {
        return item->datetime;
    } else {
        return (DateTime){};
    }
}

FlipperFormat* subghz_history_get_raw_data(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(item->flipper_string) {
        return item->flipper_string;
    } else {
        return NULL;
    }
}


// Is there a free block for the largest allocation one more signal of this type makes
static bool subghz_history_has_block_for(SubGhzHistory* instance, uint8_t type, size_t slack) {
    size_t block = (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_BLOCK_RAW :
                                                        SUBGHZ_HISTORY_BLOCK_ITEM;
    // A list without a free slot is copied to one of twice the size, which can end up in the
    // same block
    const size_t slots = SubGhzHistoryItemArray_capacity(instance->history->data);
    if(SubGhzHistoryItemArray_size(instance->history->data) == slots) {
        block += 2 * slots * sizeof(SubGhzHistoryItem);
    }
    // Only what the record itself asks for is measured here. Whether a send is still
    // possible is the send block's business and the popup's: a receiver that stops
    // receiving because a send might not fit is the wrong way round, and the block it
    // would be waiting for is one that dropping records cannot produce
    return subghz_txrx_tx_memory_available(block + slack);
}

static size_t subghz_history_reserve_for(SubGhzHistory* instance, uint8_t type) {
    size_t reserve = (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_RESERVE_RAW :
                                                          SUBGHZ_HISTORY_RESERVE_ITEM;
    if(!instance->listed) reserve += instance->last_index_write * SUBGHZ_HISTORY_RESERVE_MENU;
    return reserve;
}

// Is there heap left for one more signal of this type. The slack is what a history that
// already reads full has to get back before it reads otherwise
static bool subghz_history_has_room_for(SubGhzHistory* instance, uint8_t type, size_t slack) {
    return (memmgr_get_free_heap() >= subghz_history_reserve_for(instance, type) + slack) &&
           subghz_history_has_block_for(instance, type, slack);
}

// Widen the send block, unless the list would then read full before this signal is stored, or
// a signal of this type would no longer fit
static void subghz_history_tx_block_widen(SubGhzHistory* instance, size_t need, uint8_t type) {
    const size_t held = subghz_txrx_tx_block_size();
    if((need > held) && subghz_txrx_tx_block_reserve(need) &&
       (subghz_history_needs_heap(instance, SubGhzProtocolTypeStatic) ||
        !subghz_history_has_block_for(instance, type, 0))) {
        if(held != 0) {
            subghz_txrx_tx_block_reserve(held);
        } else {
            // The next RX start tries again and does not check that a signal still fits next to
            // it, so only for the default
            subghz_txrx_tx_block_drop();
            subghz_txrx_tx_block_shrink(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
        }
    }
}

bool subghz_history_is_full(SubGhzHistory* instance, uint8_t type) {
    furi_assert(instance);
    if(instance->last_index_write >= SUBGHZ_HISTORY_CAPACITY) return true;
    instance->full = !subghz_history_has_room_for(
        instance, type, instance->full ? SUBGHZ_HISTORY_FULL_CLEAR_SLACK : 0);
    return instance->full;
}

bool subghz_history_needs_heap(SubGhzHistory* instance, uint8_t type) {
    furi_assert(instance);
    return memmgr_get_free_heap() < subghz_history_reserve_for(instance, type);
}

bool subghz_history_get_text_space_left(
    SubGhzHistory* instance,
    FuriString* output,
    uint8_t type,
    bool unlimited) {
    furi_assert(instance);
    if(!unlimited && subghz_history_is_full(instance, type)) {
        if(output != NULL) furi_string_printf(output, "   Memory is FULL");
        return true;
    }
    if(output != NULL) furi_string_printf(output, "%02u", instance->last_index_write);
    return false;
}

uint16_t subghz_history_get_last_index(SubGhzHistory* instance) {
    return instance->last_index_write;
}
void subghz_history_get_text_item_menu(SubGhzHistory* instance, FuriString* output, uint16_t idx) {
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    furi_string_set(output, item->item_str);
}

void subghz_history_get_time_item_menu(SubGhzHistory* instance, FuriString* output, uint16_t idx) {
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    DateTime* t = &item->datetime;
    if(item->source == SubGhzRadioDeviceTypeAuto) {
        furi_string_printf(output, "%.2d:%.2d:%.2d", t->hour, t->minute, t->second);
        return;
    }
    const char* source = item->source == SubGhzRadioDeviceTypeExternalCC1101 ? "E" : "I";
    furi_string_printf(output, "%.2d:%.2d %s%.0f", t->hour, t->minute, source, (double)item->rssi);
}


static bool subghz_history_is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

static bool subghz_history_find_hex(
    const char* text,
    const char* key,
    const char** start_out,
    size_t* len_out) {
    const size_t klen = strlen(key);
    const char* p = text;
    while((p = strstr(p, key)) != NULL) {
        if((p == text) || (p[-1] == ' ') || (p[-1] == '\n') || (p[-1] == '\r')) {
            const char* v = p + klen;
            if((v[0] == '0') && ((v[1] == 'x') || (v[1] == 'X'))) v += 2;
            const char* end = v;
            while(subghz_history_is_hex(*end)) {
                end++;
            }
            if((end > v) &&
               ((*end == '\0') || (*end == ' ') || (*end == '\r') || (*end == '\n'))) {
                *start_out = v;
                *len_out = (size_t)(end - v);
                return true;
            }
        }
        p += klen;
    }
    return false;
}

static bool subghz_history_all_zeros(const char* s, size_t len) {
    for(size_t i = 0; i < len; i++) {
        if(s[i] != '0') return false;
    }
    return true;
}

static bool subghz_history_format_dynamic_item(
    SubGhzProtocolDecoderBase* decoder_base,
    FuriString* scratch,
    const char* display_name,
    FuriString* out_item) {
    furi_string_reset(scratch);
    if(!subghz_protocol_decoder_base_get_string(decoder_base, scratch)) return false;
    subghz_custom_btns_reset();

    const char* text = furi_string_get_cstr(scratch);
    const char* id = NULL;
    size_t id_len = 0;
    bool from_fix = false;

    if(!subghz_history_find_hex(text, "Sn:", &id, &id_len) &&
       !subghz_history_find_hex(text, "Serial:", &id, &id_len) &&
       !subghz_history_find_hex(text, "Id:", &id, &id_len)) {
        if(!subghz_history_find_hex(text, "Fix:", &id, &id_len)) return false;
        from_fix = true;
    }

    const char* proto = decoder_base->protocol->name;
    // KeeLoq and HCS362 Fix is 4-bit btn + 28-bit serial; strip the button nibble to show actual Sn
    if(from_fix && (id_len == 8) &&
       (!strcmp(proto, SUBGHZ_PROTOCOL_KEELOQ_NAME) ||
        !strcmp(proto, SUBGHZ_PROTOCOL_HCS362_NAME))) {
        id++;
        id_len--;
    }

    const char* btn = NULL;
    size_t btn_len = 0;
    if(!subghz_history_find_hex(text, "Btn:", &btn, &btn_len)) {
        subghz_history_find_hex(text, "SwID:", &btn, &btn_len);
    }

    if(subghz_history_all_zeros(id, id_len) && (!btn || subghz_history_all_zeros(btn, btn_len))) {
        return false;
    }

    while(btn && (btn_len > 1) && (*btn == '0')) {
        btn++;
        btn_len--;
    }

    const char sep = (!strcmp(proto, SUBGHZ_PROTOCOL_ALUTECH_AT_4N_NAME)) ? '\v' : '\t';
    if(btn) {
        furi_string_printf(
            out_item, "%s%c%.*s/%.*s", display_name, sep, (int)id_len, id, (int)btn_len, btn);
    } else {
        furi_string_printf(out_item, "%s%c%.*s", display_name, sep, (int)id_len, id);
    }
    return true;
}

SubGhzHistoryAddResult subghz_history_add_to_history_with_source(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzRadioDeviceType source,
    float rssi,
    uint32_t air_time_ms) {
    furi_assert(instance);
    furi_assert(context);

    SubGhzProtocolDecoderBase* decoder_base = context;
    if(subghz_history_is_full(instance, decoder_base->protocol->type))
        return SubGhzHistoryAddResultRejected;

    uint8_t code_hash_data = subghz_protocol_decoder_base_get_hash_data(decoder_base);
    //the "have we seen anything at all" flag matters: without it a signal whose hash is
    //zero would match the value the filter starts out with and never reach the history
    if(subghz_history_is_duplicate(instance, decoder_base, preset, code_hash_data, air_time_ms)) {
        SubGhzHistoryAddResult result = SubGhzHistoryAddResultDuplicate;
        if(instance->last_index_write > 0) {
            SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(
                instance->history->data, instance->last_index_write - 1U);
            if(item && rssi > item->rssi) {
                item->source = source;
                item->rssi = rssi;
                result = SubGhzHistoryAddResultUpdated;
            }
        }
        return result;
    }

    // Widen the held block so this signal stays sendable. Failing is allowed: the record
    // is kept either way and the send reports it if it comes to that.
    subghz_history_tx_block_widen(
        instance, subghz_history_tx_block_need(instance), decoder_base->protocol->type);
    subghz_history_tx_block_widen(
        instance,
        subghz_txrx_tx_block_need(decoder_base->protocol->name),
        decoder_base->protocol->type);
    FuriString* text = furi_string_alloc();
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_push_raw(instance->history->data);
    item->preset = malloc(sizeof(SubGhzRadioPreset));
    item->type = decoder_base->protocol->type;
    item->protocol = decoder_base->protocol;
    item->preset->frequency = preset->frequency;
    item->preset->name = furi_string_alloc();
    furi_string_set(item->preset->name, preset->name);
    item->preset->data = preset->data;
    item->preset->data_size = preset->data_size;
    item->source = source;
    item->rssi = rssi;
    furi_hal_rtc_get_datetime(&item->datetime);

    item->item_str = furi_string_alloc();
    item->flipper_string = flipper_format_string_alloc();
    subghz_protocol_decoder_base_serialize(decoder_base, item->flipper_string, preset);

    do {
        if(!flipper_format_rewind(item->flipper_string)) {
            FURI_LOG_E(TAG, "Rewind error");
            break;
        }
        if(!flipper_format_read_string(item->flipper_string, "Protocol", instance->tmp_string)) {
            FURI_LOG_E(TAG, "Missing Protocol");
            break;
        }
        if(!strcmp(furi_string_get_cstr(instance->tmp_string), "KeeLoq")) {
            furi_string_set(instance->tmp_string, "KL ");
            if(!flipper_format_read_string(item->flipper_string, "Manufacture", text)) {
                FURI_LOG_E(TAG, "Missing Protocol");
                break;
            }
            furi_string_cat(instance->tmp_string, text);
        }
        subghz_history_name_variant(instance->tmp_string, item->flipper_string, text);
        if(!flipper_format_rewind(item->flipper_string)) {
            FURI_LOG_E(TAG, "Rewind error");
            break;
        }
        uint8_t key_data[sizeof(uint64_t)] = {0};
        if(!flipper_format_read_hex(item->flipper_string, "Key", key_data, sizeof(uint64_t))) {
            FURI_LOG_D(TAG, "No Key");
        }
        uint64_t data = 0;
        for(uint8_t i = 0; i < sizeof(uint64_t); i++) {
            data = (data << 8) | key_data[i];
        }
        const bool show_sn = (item->type == SubGhzProtocolTypeDynamic) ||
                             !strcmp(decoder_base->protocol->name, SUBGHZ_PROTOCOL_CAME_TWEE_NAME);
        if(show_sn &&
           subghz_history_format_dynamic_item(
               decoder_base, text, furi_string_get_cstr(instance->tmp_string), item->item_str)) {
        } else if(data != 0) {
            if(!(uint32_t)(data >> 32)) {
                furi_string_printf(
                    item->item_str,
                    "%s %lX",
                    furi_string_get_cstr(instance->tmp_string),
                    (uint32_t)(data & 0xFFFFFFFF));
            } else {
                furi_string_printf(
                    item->item_str,
                    "%s %lX%08lX",
                    furi_string_get_cstr(instance->tmp_string),
                    (uint32_t)(data >> 32),
                    (uint32_t)(data & 0xFFFFFFFF));
            }
        } else {
            furi_string_printf(item->item_str, "%s", furi_string_get_cstr(instance->tmp_string));
        }

    } while(false);

    furi_string_free(text);
    instance->last_index_write++;
    return SubGhzHistoryAddResultAdded;
}

bool subghz_history_add_to_history(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    uint32_t air_time_ms) {
    return subghz_history_add_to_history_with_source(
               instance, context, preset, SubGhzRadioDeviceTypeAuto, -127.0f, air_time_ms) ==
           SubGhzHistoryAddResultAdded;
}
