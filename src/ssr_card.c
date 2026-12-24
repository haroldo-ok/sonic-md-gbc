#pragma bank 48
/* Special stage results screen (`7E, 7F Special Stage Results and Chaos Emeralds.asm`) on the full-screen window:
   white, the header and its oval from the left, the tallies from the right (16 MD px = one map column a frame).
   Art: tools/ssr_card.py; emeralds: src/giant_ring.c. BG palettes: 0 tallies, 1..6 emeralds, 7 header. */
#include <gb/gb.h>
#include <gb/cgb.h>
#include <string.h>
#include "engine.h"
#include "ssr_card.h"

#define ROW_HEAD  4
#define ROW_EMER  8
#define ROW_TALLY 11            /* SCORE, RING BONUS, CONTINUE */

static const uint8_t s_first[2] = { 13, 15 };           /* first digit column of the score / the ring bonus (to col 19) */

/* tally row r as 20 tiles; numbers right-aligned, leading zeros blank */
static void tally_row(uint8_t r, uint8_t *t) {
    uint32_t v = r ? (uint32_t)g_ring_bonus : g_score;
    uint8_t i;
    memcpy(t, ssr_tally[r], 20);
    if (r == 2) return;
    for (i = 20; i-- > s_first[r];) {
        t[i] = (uint8_t)(1U + (uint8_t)(v % 10U));
        v /= 10U;
        if (!v) break;
    }
}

void ssr_numbers(void) BANKED {
    uint8_t t[20], r;
    for (r = 0; r < 2; r++) {
        tally_row(r, t);
        set_win_tiles(13, ROW_TALLY + r, 7, 1, t + 13);
    }
}

void ssr_show(void) BANKED {
    uint8_t row[20], t[3][20], i, r, c, cnt = 0, head, rows = g_rings >= 50 ? 3 : 2;
    for (i = 0; i < 6; i++) if (g_emeralds & (uint8_t)(1U << i)) cnt++;
    /* `Map_SSR`: "SPECIAL STAGE" with no emerald, "SONIC GOT THEM ALL" with 6, else "CHAOS EMERALDS" */
    head = cnt >= 6 ? 2 : cnt ? 1 : 0;

    WX_REG = 167;
    g_oam_next = 0;
    hw_clear_remaining_oam();
    VBK_REG = 1;
    set_bkg_data(0, SSR_NTILES, ssr_tiles);
    set_sprite_data(ZSPR_GIANTRING, 12, ssr_mini);
    memset(row, 0x08, 20);
    for (r = 0; r < 18; r++) {
        if (r == ROW_HEAD) memset(row, 0x08 | 7, 20);
        if (r == ROW_HEAD + 4) memset(row, 0x08, 20);
        set_win_tiles(0, r, 20, 1, row);
    }
    VBK_REG = 0;
    memset(row, 0, 20);
    for (r = 0; r < 18; r++) set_win_tiles(0, r, 20, 1, row);
    vsync();
    set_bkg_palette(7, 1, ssr_pal[0]);
    set_bkg_palette(0, 1, ssr_pal[1]);
    set_sprite_palette(0, 8, ssr_mini_pals[0]);
    WY_REG = 0;
    WX_REG = 7;

    for (r = 0; r < rows; r++) tally_row(r, t[r]);
    for (i = 0; i <= (uint8_t)(32 + 4 * (rows - 1)); i++) {
        vsync();
        if (i <= 16) {                                  /* header: starts 16 columns left of its place */
            uint8_t d = (uint8_t)(16 - i);
            for (r = 0; r < 4; r++) {
                for (c = 0; c < 20; c++) row[c] = (uint8_t)(c + d) < 20 ? ssr_head[head][r][c + d] : 0;
                set_win_tiles(0, ROW_HEAD + r, 20, 1, row);
            }
        }
        for (r = 0; r < rows; r++) {                    /* tallies: 32, 36 and 40 columns right of theirs */
            uint8_t d = (uint8_t)(32 + 4 * r);
            if (i > d || (uint8_t)(d - i) > 20) continue;
            d -= i;
            for (c = 0; c < 20; c++) row[c] = c >= d ? t[r][c - d] : 0;
            set_win_tiles(0, ROW_TALLY + r, 20, 1, row);
        }
    }
    emerald_draw_results(ROW_EMER);
}

/* mini Sonic taps his foot next to CONTINUE (`SSR_ContAni`: a new frame every 16) */
void ssr_mini_sonic(void) BANKED {
    uint8_t f = (sys_time & 16) ? 6 : 0, i;
    g_oam_next = 0;
    for (i = 0; i < 6; i++)
        hw_put_sprite8((int16_t)(144 + ((i & 1) << 3)), (int16_t)(104 + ((i >> 1) << 3)),
                       (uint8_t)(ZSPR_GIANTRING + f + i), (uint8_t)(0x08 | ssr_mini_pal[f + i]));
    hw_clear_remaining_oam();
}

/* `PaletteWhiteOut` */
void ssr_white_out(void) BANKED {
    uint16_t p[32];
    uint8_t s, i;
    memcpy(p, ssr_pal[1], 8);
    memcpy(p + 28, ssr_pal[0], 8);
    emerald_palettes(p + 4);
    for (s = 0; s < 10; s++) {
        for (i = 0; i < 32; i++) {
            uint16_t c = p[i];
            uint8_t r = (uint8_t)(c & 31), g = (uint8_t)((c >> 5) & 31), b = (uint8_t)((c >> 10) & 31);
            r = r > 27 ? 31 : r + 4;
            g = g > 27 ? 31 : g + 4;
            b = b > 27 ? 31 : b + 4;
            p[i] = (uint16_t)r | ((uint16_t)g << 5) | ((uint16_t)b << 10);
        }
        vsync();
        set_bkg_palette(0, 8, p);
        vsync();
    }
    g_oam_next = 0;
    hw_clear_remaining_oam();
    set_sprite_palette(0, 8, g_default_obj_pals);
}
