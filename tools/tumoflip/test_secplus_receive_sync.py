"""Receive-only regressions on synthetic timing; no encoder, radio or key search."""
from pathlib import Path
import re
import unittest

from tools.tumoflip.native_optional_memory import native
from tools.tumoflip.test_hotplug_assets import function

ROOT = Path(__file__).resolve().parents[2]
COMMON = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define furi_assert assert
#define DURATION_DIFF(a,b) ((a) > (b) ? (a)-(b) : (b)-(a))
typedef struct Base {void (*callback)(struct Base*,void*);void* context;} SubGhzProtocolDecoderBase;
typedef struct {uint32_t parser_step,te_last;uint64_t decode_data;uint8_t decode_count_bit;} SubGhzBlockDecoder;
typedef struct {uint64_t data;uint16_t data_count_bit;} SubGhzBlockGeneric;
typedef struct {uint32_t te_short,te_long,te_delta;uint16_t min_count_bit_for_found;} SubGhzBlockConst;
static unsigned received;
static void capture(SubGhzProtocolDecoderBase* base,void* context) {(void)base;(void)context;received++;}
"""


def receiver(version):
    source = (ROOT / f"lib/subghz/protocols/secplus_v{version}.c").read_text()
    body = COMMON + "\n" + "\n".join(re.findall(r"^#define SECPLUS_[^\n]*", source, re.M))
    name = f"SubGhzProtocolDecoderSecPlus_v{version}"
    start = source.index("static const SubGhzBlockConst")
    end = source.index(f"SUBGHZ_ASSERT_DECODER_COMMON_LAYOUT({name})")
    body += f"\ntypedef struct {name} {name};\n" + source[start:end]
    start = source.index("typedef enum {")
    body += "\n" + source[start:source.index("DecoderStep;", start) + len("DecoderStep;")]
    if version == 1:
        # This fixture tests framing/timing, not the unchanged trit-to-value reconstruction.
        body += "\nstatic void subghz_protocol_secplus_v1_decode(SubGhzProtocolDecoderSecPlus_v1* d){(void)d;}\n"
    else:
        decoder = (ROOT / "lib/toolbox/manchester_decoder.c").read_text()
        header = (ROOT / "lib/toolbox/manchester_decoder.h").read_text()
        definitions = header[header.index("typedef enum {"):header.index("bool manchester_advance(")]
        body = definitions + "\n" + body
        # The enums only need bool in the function prototype, which is supplied above.
        body += "\n" + decoder[decoder.index("static const uint8_t transitions"):]
        body += "\n" + function(source, "static bool subghz_protocol_secplus_v2_check_packet(")
        for signature in (
            "static bool subghz_protocol_secplus_v2_is_lead_in_burst(",
            "static void subghz_protocol_secplus_v2_manchester_reset(",
        ):
            if signature in source:
                body += "\n" + function(source, signature)
    body += "\n" + function(source, f"void subghz_protocol_decoder_secplus_v{version}_feed(")
    return body


V2_BITS = r"""
/* Emit only in-memory decoder events, independently of the firmware encoder. */
static void bit(SubGhzProtocolDecoderSecPlus_v2* d,bool value) {
    if(d->manchester_saved_state==ManchesterStateStart0) {
        assert(!value);subghz_protocol_decoder_secplus_v2_feed(d,true,250);
    } else if(d->manchester_saved_state==ManchesterStateMid0) {
        subghz_protocol_decoder_secplus_v2_feed(d,false,value?500:250);
        if(!value) subghz_protocol_decoder_secplus_v2_feed(d,true,250);
    } else {
        assert(d->manchester_saved_state==ManchesterStateMid1);
        subghz_protocol_decoder_secplus_v2_feed(d,true,value?250:500);
        if(value) subghz_protocol_decoder_secplus_v2_feed(d,false,250);
    }
}
static void half(SubGhzProtocolDecoderSecPlus_v2* d,uint64_t data,unsigned width) {
    for(unsigned n=width;n;n--) bit(d,(data>>(n-1))&1);
}
"""


class SecplusReceiveSyncTests(unittest.TestCase):
    def test_v2_reset_matches_the_real_manchester_state_machine(self):
        native(receiver(2) + r"""
int main(void) {
    (void)capture;
    for(unsigned initial=0;initial<4;initial++) {
        for(unsigned burst=0;burst<2;burst++) {
            SubGhzProtocolDecoderSecPlus_v2 d={.manchester_saved_state=initial};
            ManchesterState expected=initial;
            manchester_advance(expected,ManchesterEventReset,&expected,NULL);
            manchester_advance(expected,ManchesterEventLongHigh,&expected,NULL);
            if(!burst) manchester_advance(expected,ManchesterEventShortLow,&expected,NULL);
            subghz_protocol_secplus_v2_manchester_reset(&d,burst);
            assert(d.manchester_saved_state==expected);
        }
    }
    return 0;
}
""")

    def test_v1_shortened_start_pulses_pair_without_relaxing_data_timing(self):
        native(receiver(1) + r"""
int main(void) {
    SubGhzProtocolDecoderSecPlus_v1 d={.base.callback=capture};
    subghz_protocol_decoder_secplus_v1_feed(&d,false,60000);
    const unsigned starts[]={350,1300};
    for(unsigned p=0;p<2;p++) {
        subghz_protocol_decoder_secplus_v1_feed(&d,true,starts[p]);
        assert(d.decoder.parser_step==SecPlus_v1DecoderStepSaveDuration);
        for(unsigned n=1;n<21;n++) {
            subghz_protocol_decoder_secplus_v1_feed(&d,false,1500);
            subghz_protocol_decoder_secplus_v1_feed(&d,true,500);
        }
        subghz_protocol_decoder_secplus_v1_feed(&d,false,60000);
    }
    assert(received==1);
    memset(&d,0,sizeof(d));subghz_protocol_decoder_secplus_v1_feed(&d,false,60000);
    subghz_protocol_decoder_secplus_v1_feed(&d,true,500);
    subghz_protocol_decoder_secplus_v1_feed(&d,false,1500);
    subghz_protocol_decoder_secplus_v1_feed(&d,true,350);
    assert(d.decoder.parser_step==SecPlus_v1DecoderStepReset);return 0;
}
""")

    def test_v1_start_windows_are_disjoint_and_strict_at_edges(self):
        native(receiver(1) + r"""
int main(void) {
    (void)capture;
    const struct {unsigned width;int index;} cases[]={
        {0,-1},{200,-1},{201,0},{350,0},{799,0},{800,-1},{1000,-1},
        {1200,-1},{1201,21},{1300,21},{1799,21},{1800,-1},{UINT32_MAX,-1}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++) {
        SubGhzProtocolDecoderSecPlus_v1 d={0};
        subghz_protocol_decoder_secplus_v1_feed(&d,false,60000);
        subghz_protocol_decoder_secplus_v1_feed(&d,true,cases[i].width);
        assert(d.decoder.decode_count_bit==(cases[i].index>=0));
        if(cases[i].index>=0) assert(d.base_packet_index==cases[i].index);
    }
    return 0;
}
""")

    def test_v2_multiprotocol_bursts_pair_both_halves(self):
        native(receiver(2) + V2_BITS + r"""
int main(void) {
    SubGhzProtocolDecoderSecPlus_v2 d={.base.callback=capture};
    const uint64_t first=SECPLUS_V2_HEADER|0x123456,second=SECPLUS_V2_HEADER|SECPLUS_V2_PACKET_2|0x654321;
    subghz_protocol_decoder_secplus_v2_feed(&d,false,4500);
    for(unsigned p=0;p<2;p++) {
        subghz_protocol_decoder_secplus_v2_feed(&d,true,1000);
        assert(d.decoder.parser_step==SecPlus_v2DecoderStepDecoderData);
        assert(d.manchester_saved_state==ManchesterStateMid0);
        subghz_protocol_decoder_secplus_v2_feed(&d,false,250);
        half(&d,p?second:first,62);
        assert(d.decoder.decode_count_bit==62);
        subghz_protocol_decoder_secplus_v2_feed(&d,false,4500);
    }
    assert(received==1 && d.generic.data==second && d.secplus_packet_1==first);
    assert(d.generic.data_count_bit==62 && d.secplus_packet_1_count_bit==62);return 0;
}
""")

    def test_v2_ordinary_sync_and_pair_width_timeout_remain_intact(self):
        native(receiver(2) + V2_BITS + r"""
int main(void) {
    SubGhzProtocolDecoderSecPlus_v2 d={.base.callback=capture};
    subghz_protocol_decoder_secplus_v2_feed(&d,false,65000);
    half(&d,SECPLUS_V2_HEADER|123,62);
    subghz_protocol_decoder_secplus_v2_feed(&d,false,69000);
    half(&d,SECPLUS_V2_HEADER|SECPLUS_V2_PACKET_2|456,62);
    subghz_protocol_decoder_secplus_v2_feed(&d,false,69000);assert(received==1);
    d.decoder.parser_step=SecPlus_v2DecoderStepDecoderData;
    d.decoder.decode_count_bit=86;d.decoder.decode_data=UINT64_C(1)<<62;d.packet_id=0;
    subghz_protocol_decoder_secplus_v2_feed(&d,false,91000);
    assert(d.secplus_packet_1_count_bit==86);
    d.decoder.decode_count_bit=62;d.decoder.decode_data=SECPLUS_V2_HEADER|SECPLUS_V2_PACKET_2;
    subghz_protocol_decoder_secplus_v2_feed(&d,false,4500);assert(received==1);
    subghz_protocol_decoder_secplus_v2_feed(&d,false,179001);
    assert(!d.secplus_packet_1 && !d.secplus_packet_1_count_bit);return 0;
}
""")

    def test_v2_burst_requires_silence_and_strict_width_limits(self):
        native(receiver(2) + r"""
int main(void) {
    (void)capture;
    const struct {unsigned gap,width;bool valid;} cases[]={
        {0,1000,false},{1109,1000,false},{1110,1000,true},
        {4500,780,false},{4500,781,true},{4500,1219,true},{4500,1220,false},
        {4500,UINT32_MAX,false}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++) {
        SubGhzProtocolDecoderSecPlus_v2 d={0};
        subghz_protocol_decoder_secplus_v2_feed(&d,false,cases[i].gap);
        subghz_protocol_decoder_secplus_v2_feed(&d,true,cases[i].width);
        assert((d.decoder.parser_step==SecPlus_v2DecoderStepDecoderData)==cases[i].valid);
    }
    return 0;
}
""")


if __name__ == "__main__":
    unittest.main()
