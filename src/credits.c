#pragma bank 78
/* Staff roll (`GM_Credits`, object 8A) and recorded demos (`MoveSonicInDemo`). Data: tools/credits.py */
#include "engine.h"
#include "credits_data.h"

/* Credits order (`EndDemo_Levels`): GHZ1, MZ2, SYZ3, LZ3, SLZ3, SBZ1, SBZ2, GHZ1 */
static const uint8_t s_cred_act[8] = { 0, 4, 8, 11, 14, 15, 16, 0 };

static void pal_all(uint8_t step) {
    uint16_t p[4];
    uint8_t i;
    for (i = 0; i < 4; i++) {
        uint16_t c = cred_pal[i];
        p[i] = (uint16_t)(((c & 31U) * step) >> 3) | ((uint16_t)((((c >> 5) & 31U) * step) >> 3) << 5) |
               ((uint16_t)((((c >> 10) & 31U) * step) >> 3) << 10);
    }
    for (i = 0; i < 8; i++) set_bkg_palette(i, 1, p);
}

/* Draws page `n` (0-8 staff, 9 TRY AGAIN, 10 END) on a black screen. */
void cred_page(uint8_t n) BANKED {
    const uint8_t *p;
    uint8_t k, c[2];
    uint8_t y0 = n >= 9 ? 6 : 0;                 /* the last two stand below Eggman */
    pal_all(0);
    WY_REG = 144;
    WX_REG = 7;
    SCX_REG = 0;
    SCY_REG = 0;
    vsync();
    VBK_REG = 1;
    fill_bkg_rect(0, 0, 32, 32, 0);
    VBK_REG = 0;
    fill_bkg_rect(0, 0, 32, 32, 0);
    set_bkg_data(0, 64, cred_tiles);
    set_bkg_data(64, CRED_TILES - 64, cred_tiles + 1024);
    if (g_jp_credits) n += CRED_PAGES;           /* cheat: the staff's real names */
    for (p = cred_pages + cred_page_offs[n]; *p != 255; p += 4) {
        for (k = 0; k < p[3]; k++) {
            c[0] = p[2] + k * 2;
            c[1] = c[0] + 1;
            set_bkg_tiles(p[0] + k, p[1] + y0, 1, 2, c);
        }
    }
    if (y0) pal_all(8);
}

/* One pass of a staff page: fade in, 2 s, fade out. Returns 1 when it is over. */
uint8_t cred_step(uint16_t t) BANKED {
    if (t < 16U) { if (t & 1U) pal_all((uint8_t)((t + 1U) >> 1)); }
    else if (t >= 136U && (t & 1U)) pal_all((uint8_t)((152U - t) >> 1));
    return t >= 152U;
}

/* After page `n`: set up its demo level. */
void cred_demo(uint8_t n) BANKED {
    g_demo_mode = n + 2;
    g_demo_timer = n == 3 ? 510 : 540;
    g_lives = 3;
    g_cur_act = s_cred_act[n];
    g_checkpoint_active = 1;
    g_checkpoint_act = g_cur_act;
    g_checkpoint_x = cred_start[n * 2];
    g_checkpoint_y = cred_start[n * 2 + 1];
}

/* Demo pad for this pass. g_demo_mode: 1 = title screen demo of g_cur_act, 2-9 = credits demo. `*pressed` gets the
   buttons that went down. Bit 7 of g_demo_btn remembers that A / B / C was held on the last pass. */
uint8_t demo_input(uint8_t *pressed) BANKED {
    static const uint8_t k_dir[16] = {
        0, J_UP, J_DOWN, J_UP | J_DOWN, J_LEFT, J_LEFT | J_UP, J_LEFT | J_DOWN, J_LEFT,
        J_RIGHT, J_RIGHT | J_UP, J_RIGHT | J_DOWN, J_RIGHT, 0, 0, 0, 0 };
    uint8_t j, held = g_demo_btn & 0x80;
    if (g_demo_btn_timer == 0) {
        uint8_t d = g_demo_mode >= 2 ? g_demo_mode - 2 : g_cur_act >= 6 ? 10 : g_cur_act >= 3 ? 9 : 8;
        const uint8_t *q = demo_data + demo_offs[d] + g_demo_pos;
        g_demo_btn = q[0];
        g_demo_btn_timer = q[1];
        g_demo_pos += 2;
    } else g_demo_btn_timer--;
    j = k_dir[g_demo_btn & 15];
    g_demo_btn &= 0x7F;
    *pressed = 0;
    if (g_demo_btn & 0x70) {
        j |= J_A;
        if (!held) *pressed = J_A;
        g_demo_btn |= 0x80;
    }
    g_joy = j;                                   /* objects read it (pushing, seesaws, ...) */
    return j;
}
