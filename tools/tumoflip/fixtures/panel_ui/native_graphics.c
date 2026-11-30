/* Host-only UI fixture: memory canvas and repository fonts/icons, no Furi/HAL. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <u8g2.h>

/* FONT_DATA */
/* ICON_DATA */

static u8g2_t frame, layer;
static uint8_t frame_bits[1024], layer_bits[1024];
static const u8x8_display_info_t display = {
    .tile_width = 16, .tile_height = 8, .pixel_width = 128, .pixel_height = 64};

static const uint8_t* font(unsigned index) {
    switch(index) {
    case 0: return u8g2_font_helvB08_tr;
    case 1: return u8g2_font_haxrcorp4089_tr;
    case 2: return u8g2_font_5x7_tr;
    case 3: return u8g2_font_haxrcorp4089_t_cyrillic;
    case 4: return u8g2_font_5x8_t_cyrillic;
    case 5: return u8g2_font_6x13B_t_cyrillic;
    default: assert(!"Unknown fixture font"); return NULL;
    }
}

static void init(u8g2_t* canvas, uint8_t* bits) {
    canvas->u8x8.display_info = &display;
    u8g2_SetupBuffer(canvas, bits, 8, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8g2_SetDrawColor(canvas, 1);
    u8g2_SetFontMode(canvas, 1);
}

static unsigned codepoint(const unsigned char** text) {
    const unsigned char* p = *text;
    unsigned c = *p++, extra = 0;
    if(c >= 0xF0) {c &= 7; extra = 3;}
    else if(c >= 0xE0) {c &= 15; extra = 2;}
    else if(c >= 0xC0) {c &= 31; extra = 1;}
    for(unsigned i = 0; i < extra; ++i) {
        if(!*p || (*p & 0xC0) != 0x80) {*text = p; return 0xFFFD;}
        c = (c << 6) | (*p++ & 63);
    }
    *text = p;
    return c;
}

static void measure(unsigned index, const char* text) {
    u8g2_SetFont(&frame, font(index));
    printf("{\"width\":%u,\"ascent\":%d,\"descent\":%d,\"missing\":[",
           u8g2_GetUTF8Width(&frame, text), u8g2_GetAscent(&frame), u8g2_GetDescent(&frame));
    const unsigned char* p = (const void*)text;
    unsigned count = 0;
    while(*p) {
        unsigned c = codepoint(&p);
        if(c > 0xFFFF || !u8g2_IsGlyph(&frame, c)) {
            printf("%s%u", count++ ? "," : "", c);
        }
    }
    puts("]}");
}

static unsigned black(const uint8_t* bits, unsigned x, unsigned y) {
    return (bits[(y / 8) * 128 + x] >> (y % 8)) & 1;
}

static void draw_text(unsigned index, int x, int y, const char* text) {
    u8g2_SetFont(&frame, font(index));
    u8g2_SetFont(&layer, font(index));
    u8g2_ClearBuffer(&layer);
    u8g2_DrawUTF8(&frame, x, y, text);
    u8g2_DrawUTF8(&layer, x, y, text);
    int left = 128, top = 64, right = -1, bottom = -1;
    for(unsigned row = 0; row < 64; ++row) {
        for(unsigned col = 0; col < 128; ++col) {
            if(black(layer_bits, col, row)) {
                if((int)col < left) left = col;
                if((int)col > right) right = col;
                if((int)row < top) top = row;
                if((int)row > bottom) bottom = row;
            }
        }
    }
    if(right < 0) puts("{\"ink\":null}");
    else printf("{\"ink\":[%d,%d,%d,%d]}\n", left, top, right + 1, bottom + 1);
}

static void save(const char* path) {
    FILE* file = fopen(path, "wb");
    assert(file);
    fputs("P5\n128 64\n255\n", file);
    for(unsigned y = 0; y < 64; ++y) {
        for(unsigned x = 0; x < 128; ++x) {
            assert(fputc(black(frame_bits, x, y) ? 0 : 255, file) != EOF);
        }
    }
    assert(!fclose(file));
    puts("{\"ok\":true}");
}

int main(void) {
    init(&frame, frame_bits);
    init(&layer, layer_bits);
    char line[4096];
    while(fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = '\0';
        char* item[7] = {line};
        unsigned count = 1;
        for(char* p = line; *p; ++p) {
            if(*p == '\t' && count < 7) {*p = '\0'; item[count++] = p + 1;}
        }
        if(!strcmp(item[0], "Q")) break;
        if(!strcmp(item[0], "C")) {u8g2_ClearBuffer(&frame); puts("{\"ok\":true}");}
        else if(!strcmp(item[0], "M") && count == 3) measure(atoi(item[1]), item[2]);
        else if(!strcmp(item[0], "T") && count == 5) {
            draw_text(atoi(item[1]), atoi(item[2]), atoi(item[3]), item[4]);
        } else if(!strcmp(item[0], "B") && count == 5) {
            u8g2_DrawRFrame(&frame, atoi(item[1]), atoi(item[2]), atoi(item[3]), atoi(item[4]), 3);
            puts("{\"ok\":true}");
        } else if(!strcmp(item[0], "I") && count == 4) {
            unsigned which = atoi(item[1]);
            assert(which < 2);
            u8g2_DrawXBMP(&frame, atoi(item[2]), atoi(item[3]), 11, 8,
                         which ? sd_failed : sd_mounted);
            puts("{\"ok\":true}");
        } else if(!strcmp(item[0], "W") && count == 2) save(item[1]);
        else assert(!"Invalid fixture command");
        fflush(stdout);
    }
    return 0;
}
