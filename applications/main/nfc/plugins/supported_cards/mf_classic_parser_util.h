/**
 * @file mf_classic_parser_util.h
 * @brief Shared helpers for the MIFARE Classic supported-card parsers.
 */
#pragma once

#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>

/**
 * @brief Tell whether a sector opens with key A or, failing that, key B.
 *
 * A cheap identity check to run before mf_classic_poller_sync_read(): on a card the keys do not
 * fit, that read tries both keys on every block and costs ~1.9 s on a 1K, which every Classic card
 * without a key cache pays while NFC Read shows "Don't move".
 *
 * @param[in] nfc pointer to the Nfc instance.
 * @param[in] sector sector to authenticate to.
 * @param[in] key_a key A to try first.
 * @param[in] key_b key B to try if key A fails.
 * @returns true if either key authenticates.
 */
static inline bool mf_classic_parser_sector_auth(
    Nfc* nfc,
    uint8_t sector,
    MfClassicKey* key_a,
    MfClassicKey* key_b) {
    const uint8_t block_num = mf_classic_get_first_block_num_of_sector(sector);
    if(mf_classic_poller_sync_auth(nfc, block_num, key_a, MfClassicKeyTypeA, NULL) ==
       MfClassicErrorNone)
        return true;
    return mf_classic_poller_sync_auth(nfc, block_num, key_b, MfClassicKeyTypeB, NULL) ==
           MfClassicErrorNone;
}

/**
 * @brief Tell whether a block holds data worth rendering.
 *
 * Known sector keys and blocks read are tracked independently. An unread
 * block is zero-filled, except in legacy dumps saved before the read mask was
 * introduced: their non-zero bytes are still valid data and must remain
 * parseable. A zero value is therefore trusted only when its read bit is set.
 *
 * @param[in] data card data to inspect.
 * @param[in] block_num data block to test; never pass a sector trailer.
 * A dictionary attack can place recovered keys in a trailer without reading
 * it, so its non-zero bytes are not evidence of card data.
 * @returns true when the block may be rendered.
 */
static inline bool mf_classic_parser_block_has_data(const MfClassicData* data, uint8_t block_num) {
    if(block_num >= mf_classic_get_total_block_num(data->type)) return false;
    if(mf_classic_is_block_read(data, block_num)) return true;

    for(size_t i = 0; i < MF_CLASSIC_BLOCK_SIZE; i++) {
        if(data->block[block_num].data[i] != 0) return true;
    }

    return false;
}
