#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LFRFID_T5577_BLOCK_COUNT 8
#define T5577_BLOCKS_IN_PAGE_0   8
#define T5577_BLOCKS_IN_PAGE_1   4

// T5577 block 0 definitions, thanks proxmark3!
#define LFRFID_T5577_POR_DELAY             0x00000001
#define LFRFID_T5577_ST_TERMINATOR         0x00000008
#define LFRFID_T5577_PWD                   0x00000010
#define LFRFID_T5577_MAXBLOCK_SHIFT        5
#define LFRFID_T5577_MAXBLOCK_MASK         0x7
#define LFRFID_T5577_AOR                   0x00000200
#define LFRFID_T5577_PSKCF_RF_2            0
#define LFRFID_T5577_PSKCF_RF_4            0x00000400
#define LFRFID_T5577_PSKCF_RF_8            0x00000800
// PSK carrier is a two bit field, so RF/2 is the value zero rather than a bit, and
// both bits set is a combination the chip leaves reserved.
#define LFRFID_T5577_PSKCF_MASK            0x00000C00
// Modulation occupies bits 12..16 of block 0 and, in basic mode, the bit rate bits 18..20; the
// named values below are field values, so isolating either field needs its mask.
#define LFRFID_T5577_MODULATION_MASK       0x0001F000
#define LFRFID_T5577_BITRATE_MASK          0x001C0000
#define LFRFID_T5577_BITRATE_SHIFT         18
#define LFRFID_T5577_MODULATION_DIRECT     0
#define LFRFID_T5577_MODULATION_PSK1       0x00001000
#define LFRFID_T5577_MODULATION_PSK2       0x00002000
#define LFRFID_T5577_MODULATION_PSK3       0x00003000
#define LFRFID_T5577_MODULATION_FSK1       0x00004000
#define LFRFID_T5577_MODULATION_FSK2       0x00005000
#define LFRFID_T5577_MODULATION_FSK1a      0x00006000
#define LFRFID_T5577_MODULATION_FSK2a      0x00007000
#define LFRFID_T5577_MODULATION_MANCHESTER 0x00008000
#define LFRFID_T5577_MODULATION_BIPHASE    0x00010000
#define LFRFID_T5577_MODULATION_DIPHASE    0x00018000
#define LFRFID_T5577_X_MODE                0x00020000
#define LFRFID_T5577_BITRATE_RF_8          0
#define LFRFID_T5577_BITRATE_RF_16         0x00040000
#define LFRFID_T5577_BITRATE_RF_32         0x00080000
#define LFRFID_T5577_BITRATE_RF_40         0x000C0000
#define LFRFID_T5577_BITRATE_RF_50         0x00100000
#define LFRFID_T5577_BITRATE_RF_64         0x00140000
#define LFRFID_T5577_BITRATE_RF_100        0x00180000
#define LFRFID_T5577_BITRATE_RF_128        0x001C0000
#define LFRFID_T5577_TESTMODE_DISABLED     0x60000000
// Extended mode (X_MODE, master key 6 or 9 in bits 28..31): bits 18..23 hold n, rate RF/(2n + 2)
#define LFRFID_T5577_X_BITRATE(rf)         ((((rf) - 2) / 2) << LFRFID_T5577_BITRATE_SHIFT)
#define LFRFID_T5577_X_BITRATE_MASK        0x00FC0000

/** Modulation a configuration word asks for, as a field rather than a bit.
 *
 * Has to be compared whole: DIPHASE is MANCHESTER|BIPHASE, so testing the Manchester bit
 * on its own accepts the two protocols that write diphase.
 */
static inline uint32_t t5577_config_modulation(uint32_t block0) {
    return block0 & LFRFID_T5577_MODULATION_MASK;
}

/** Bit rate field, right in basic mode only: t5577_config_rate() covers both modes. */
static inline uint32_t t5577_config_bitrate(uint32_t block0) {
    return block0 & LFRFID_T5577_BITRATE_MASK;
}

/** Whether a configuration word selects extended mode.
 *
 * The X bit counts only under master key 6 or 9, without one the chip stays in basic mode.
 */
static inline bool t5577_config_is_extended(uint32_t block0) {
    const uint32_t master = block0 >> 28;
    return (block0 & LFRFID_T5577_X_MODE) && (master == 0x6 || master == 0x9);
}

/** Bit rate field of a configuration word, which is wider in extended mode. */
static inline uint32_t t5577_config_rate_mask(uint32_t block0) {
    return t5577_config_is_extended(block0) ? LFRFID_T5577_X_BITRATE_MASK :
                                              LFRFID_T5577_BITRATE_MASK;
}

/** Field clocks per bit, the number after "RF/", in basic and extended mode. */
static inline uint8_t t5577_config_rate(uint32_t block0) {
    static const uint8_t basic[] = {8, 16, 32, 40, 50, 64, 100, 128};
    const uint32_t field = (block0 & t5577_config_rate_mask(block0)) >> LFRFID_T5577_BITRATE_SHIFT;

    return t5577_config_is_extended(block0) ? (uint8_t)(2 * field + 2) : basic[field];
}

/** PSK carrier a configuration word asks for. RF/2 is the field's zero. */
static inline uint32_t t5577_config_psk_carrier(uint32_t block0) {
    return block0 & LFRFID_T5577_PSKCF_MASK;
}

/** Blocks a configuration word says the chip broadcasts. */
static inline uint8_t t5577_config_max_block(uint32_t block0) {
    return (uint8_t)((block0 >> LFRFID_T5577_MAXBLOCK_SHIFT) & LFRFID_T5577_MAXBLOCK_MASK);
}

/** Whether a configuration word asks for a password.
 *
 * Answer-on-request counts. The bit that protects writes is LFRFID_T5577_PWD, but a chip with
 * LFRFID_T5577_AOR set says nothing at all until a password frame wakes it, so a reader without
 * one gets no further than a reader turned away - and t5577_detect_both() already keeps a
 * password on exactly this test.
 */
static inline bool t5577_config_needs_password(uint32_t block0) {
    return (block0 & (LFRFID_T5577_PWD | LFRFID_T5577_AOR)) != 0;
}

/** Whether a block holds the factory traceability data.
 *
 * Page 1 blocks 1 and 2 are programmed at manufacture and locked, so a genuine chip refuses to
 * change them: the year and quarter, the wafer and the die the chip came off. Some clones do
 * allow the write, which is the only case in which putting them back means anything - and the
 * reason a refusal there is the chip behaving correctly rather than a write that failed.
 */
static inline bool t5577_block_is_trace(uint8_t page, uint8_t block) {
    return page == 1 && (block == 1 || block == 2);
}

/** The block the chip takes its password from.
 *
 * Writing it replaces the word the chip will ask for, so every frame sent after it has to carry
 * the new one - which is why a write order puts it back before block 0 turns protection on,
 * rather than anywhere in particular among the data blocks.
 */
#define LFRFID_T5577_PASSWORD_BLOCK 7

typedef struct {
    uint32_t block[LFRFID_T5577_BLOCK_COUNT];
    uint32_t blocks_to_write;
    uint8_t mask;
} LFRFIDT5577;

/**
 * @brief Write T5577 tag data to tag
 * 
 * @param data 
 */
void t5577_write(LFRFIDT5577* data);

void t5577_write_with_pass(LFRFIDT5577* data, uint32_t password);

void t5577_write_with_mask(LFRFIDT5577* data, uint8_t page, bool with_pass, uint32_t password);

#ifdef __cplusplus
}
#endif
