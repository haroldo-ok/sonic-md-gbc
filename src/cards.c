/* Original zone title cards (object 34) and end-of-act card (object 3A), drawn in the window from art baked by
   tools/cards.py (generated/cards_data.h). Both borrow the window font slots (VRAM bank 1 tiles 80..127) and BG
   palette 7; the caller reloads the font (`hw_load_win_font`) and the HUD palette afterwards. */
#pragma bank 48

#include <gb/gb.h>
#include <gb/cgb.h>
#include <string.h>
#include "engine.h"
#include "cards_data.h"

static const uint16_t s_black[4] = { 0, 0, 0, 0 };
/* the credits' demos and the ending have no title card */
#define NO_CARD (g_demo_mode >= 2 || g_game_mode == GM_ENDING || (g_sbz2_out && g_checkpoint_active && g_cur_act == 16))
#define GOT_Y 5                                       /* end-of-act card rows on the full-screen window */

/* Load card `id`: its tiles to 81.. (blank to 80) and palette 7. */
static void card_prepare(uint8_t id) {
    const uint8_t *c = card_list[id];
    uint8_t k, n = c[4];
    VBK_REG = 1;
    set_bkg_data(80, 1, card_tiles[0]);
    for (k = 0; k < n; k++) set_bkg_data((uint8_t)(81 + k), 1, card_tiles[c[5 + k]]);
    VBK_REG = 0;
    set_bkg_palette(7, 1, card_pal);
}

/* Write card `id`'s cells `dx` columns left of their place (clipped at the left edge), with a blank column
   before them so a card moving right leaves no trail. */
static void card_draw(uint8_t id, uint8_t dx, uint8_t yoff) {
    const uint8_t *c = card_list[id];
    uint8_t w = c[2], h = c[3], k, r, skip, x, vw;
    const uint8_t *map = c + 5 + c[4];
    uint8_t row_t[21], row_a[21];
    if (dx > c[0]) {                                   /* part of the card is still off the left edge */
        skip = (uint8_t)(dx - c[0]);
        if (skip >= w) return;
        x = 0;
        vw = (uint8_t)(w - skip);
    } else {
        skip = 0;
        x = (uint8_t)(c[0] - dx);
        vw = w;
    }
    memset(row_a, 0x08 | 7, sizeof row_a);
    for (r = 0; r < h; r++) {
        uint8_t n = 0;
        if (x) row_t[n++] = 80;                        /* trail */
        for (k = 0; k < vw; k++) row_t[n++] = (uint8_t)(80 + map[r * w + skip + k]);
        VBK_REG = 1;
        set_win_tiles(x ? (uint8_t)(x - 1) : 0, (uint8_t)(c[1] + yoff + r), n, 1, row_a);
        VBK_REG = 0;
        set_win_tiles(x ? (uint8_t)(x - 1) : 0, (uint8_t)(c[1] + yoff + r), n, 1, row_t);
    }
}

/* Zone title card: a black screen, then the card moves in from the left (starting half in, so its oval and act
   number are on the first frame) one column (8 px, the MD's 16 px a frame) per frame and stays while the act
   loads behind it. Act index 0..19 in the port's order. */
void card_title_show(uint8_t act) BANKED {
    uint8_t i, dx;
    if (act >= 20) act = 0;
    if (NO_CARD) {                                     /* black meanwhile */
        for (i = 0; i < 8; i++) set_bkg_palette(i, 1, s_black);
        g_oam_next = 0;
        hw_clear_remaining_oam();
        hw_fill_win_rect(0, 0, 20, 18, 80);
        WY_REG = 0;
        WX_REG = 7;
        return;
    }
    WX_REG = 167;                                      /* hidden while it is drawn */
    card_prepare(act);
    hw_fill_win_rect(0, 0, 20, 18, 80);
    /* starts half in (a first all-black frame reads as a dead screen), 1 column a frame after that */
    dx = (uint8_t)(card_list[act][0] + (card_list[act][2] >> 1));
    card_draw(act, dx, 0);
    vsync();                                           /* switch at VBlank: no half-drawn first frame */
    WY_REG = 0;
    WX_REG = 7;                                        /* shown only once the first position is drawn */
    g_oam_next = 0;
    hw_clear_remaining_oam();
    for (i = 0; i < 7; i++) set_bkg_palette(i, 1, s_black);
    for (; dx > 0; dx--) {
        vsync();
        card_draw(act, (uint8_t)(dx - 1), 0);
    }
}

/* Title card leaves to the right (16 px a frame) uncovering the act. */
void card_title_out(void) BANKED {
    uint8_t wx;
    if (NO_CARD) { WX_REG = 167; return; }
    for (wx = 7; wx < 167; wx += 16) {
        WX_REG = wx;
        vsync();
    }
    WX_REG = 167;
}

/* Tally numbers: right-aligned HUD digits (tile 81 + d), leading zeros blank, as `HUD_Bonus`. */
void card_got_numbers(uint32_t score, uint16_t tbonus, uint16_t rbonus) BANKED {
    uint8_t r, i, t[7];
    uint32_t v;
    for (r = 0; r < 3; r++) {
        uint8_t n = card_rows[r][2];
        v = (r == 0) ? score : (r == 1) ? tbonus : rbonus;
        for (i = n; i-- > 0;) {
            t[i] = (uint8_t)(81 + (uint8_t)(v % 10U));
            v /= 10U;
            if (v == 0) {
                while (i-- > 0) t[i] = 80;
                break;
            }
        }
        set_win_tiles(card_rows[r][1], (uint8_t)(card_rows[r][0] + GOT_Y), n, 1, t);
    }
}

/* End-of-act card on a full-screen black window (its 7 rows centred: rows 5..11), sliding in from the right
   over the act. `act3` = 0..2 for "ACT 1".."ACT 3". */
void card_got_show(uint8_t act3, uint32_t score, uint16_t tbonus, uint16_t rbonus) BANKED {
    uint8_t wx;
    if (act3 >= 3) act3 = 0;
    WX_REG = 167;
    card_prepare((uint8_t)(CARD_GOT0 + act3));
    hw_fill_win_rect(0, 0, 20, 18, 80);
    card_draw((uint8_t)(CARD_GOT0 + act3), 0, GOT_Y);
    card_got_numbers(score, tbonus, rbonus);
    WY_REG = 0;
    for (wx = 167; wx > 7; wx -= 16) {
        WX_REG = wx;
        vsync();
    }
    WX_REG = 7;
}
