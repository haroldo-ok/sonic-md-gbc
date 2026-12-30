#pragma bank 76
/* SEGA screen (`GM_Sega`): white screen, a light band sweeps through the logo's letters (`PalCycle_Sega`), the blue
   logo fades in, and only then the voice speaks; 30 frames later the title screen follows. Data: tools/sega_screen.py */
#include "engine.h"
#include "sega_screen.h"

#define SEGA_T0 128U            /* first tile */
#define FADE_AT SEGA_FRAMES
#define VOICE_AT (FADE_AT + 20U)
#define END_AT (VOICE_AT + 99U + 30U)      /* the voice lasts 98.4 frames */

void sega_init(void) BANKED {
    uint16_t white[8];
    uint8_t i, c, r, col[SEGA_ROWS];
    for (i = 0; i < 4; i++) white[i] = 0x7FFF;
    for (i = 0; i < 8; i++) set_bkg_palette(i, 1, white);
    WY_REG = 144;
    WX_REG = 7;
    SCX_REG = 0;
    SCY_REG = 0;
    VBK_REG = 0;
    for (i = 0; i < 8; i++) white[i] = 0;
    for (i = 0; i <= SEGA_COLS * SEGA_ROWS; i++) {
        set_bkg_data(SEGA_T0 + i, 1, (const uint8_t *)white);
    }
    VBK_REG = 1;
    fill_bkg_rect(0, 0, 32, 32, 0);
    VBK_REG = 0;
    fill_bkg_rect(0, 0, 32, 32, SEGA_T0 + SEGA_COLS * SEGA_ROWS);
    for (c = 0; c < SEGA_COLS; c++) {
        for (r = 0; r < SEGA_ROWS; r++) col[r] = SEGA_T0 + c * SEGA_ROWS + r;
        set_bkg_tiles(c + 4, 7, 1, SEGA_ROWS, col);
    }
    set_bkg_palette(0, 1, sega_band_pal);
}

/* One frame; returns 1 when the screen is over. */
uint8_t sega_step(uint16_t t) BANKED {
    if (t < SEGA_FRAMES) {
        uint8_t n = sega_n[(uint8_t)t];
        if (n) set_bkg_data(SEGA_T0 + sega_first[(uint8_t)t] * SEGA_ROWS, n * SEGA_ROWS, sega_sweep + sega_offs[(uint8_t)t]);
    } else if (t < VOICE_AT) {
        uint8_t k = (uint8_t)(t - FADE_AT);
        if (k == 0) set_bkg_data(SEGA_T0, SEGA_COLS * SEGA_ROWS, sega_logo);
        if (k % 5 == 0) set_bkg_palette(0, 1, sega_fade_pal + (k / 5) * 4);
    } else if (t == VOICE_AT) {
        hw_start_sega_chant();
    }
    return t >= END_AT;
}
