#pragma bank 52
/* Giant ring to the special stage (objects $4B / $7C, `4B, 7C Giant Ring and Flash.asm`) and the chaos emeralds of
   the results (`$7F`), ending (`$88`) and TRY AGAIN (`$8C`) screens. Art: tools/giant_ring.py. */
#include <string.h>
#include "engine.h"
#include "giant_ring.h"

/* o->state: 0 not shown, 1 spinning, 2 collected (timer = flash frame * 2), 3 gone */
void giant_ring_step(ActiveObj *o, int16_t sx, int16_t sy) BANKED {
    const PropCell *c;
    uint8_t n, f;

    if (o->state == 3) return;
    if (o->state == 0) {
        /* `GRing_Main`: decided when it comes on screen; art loaded then, like `v_gfxbigring` */
        if (sx < -16 || sx > 176 || sy < -16 || sy > 144) return;
        if (g_rings < 50 || (g_emeralds & 0x3F) == 0x3F) return;
        VBK_REG = 1;
        set_sprite_data(GRING_SLOT0, GRING_NTILES, gring_tiles);
        VBK_REG = 0;
        o->state = 1;
    }
    if (o->state == 1 && g_signpost_passed != 3 && !g_sonic.dead) {
        int16_t dx = g_sonic.x - o->x, dy = g_sonic.y - o->y;
        if (dx > -28 && dx < 28 && dy > -34 && dy < 34) {
            hw_play_sfx(SFX_GIANTRING);
            o->state = 2;
            o->timer = 0;
            o->subtype = (uint8_t)(dx >= 0);            /* entered from the right: the flash is mirrored */
        }
    }
    if (o->state == 2) {
        /* `Flash_Collect`: 8 frames of 2; at frame 3 the ring and Sonic vanish and `f_bigring` is set */
        f = o->timer >> 1;
        o->timer++;
        if (f >= 8) {
            o->state = 3;
            return;
        }
        if (f == 3) {
            g_signpost_passed = 3;
            g_sonic.invinc = 0;
            g_sonic.shield = 0;
        }
        c = gflash_cells + gflash_ofs[f];
        for (n = gflash_ofs[f + 1] - gflash_ofs[f]; n; n--, c++) {
            if (o->subtype) hw_put_sprite8(sx - c->dx - 8, sy + c->dy, c->tile, (uint8_t)(c->attr ^ 0x20));
            else hw_put_sprite8(sx + c->dx, sy + c->dy, c->tile, c->attr);
        }
        if (f >= 3) return;
    }
    f = (uint8_t)(g_frame_counter >> 3) & 3;            /* `v_ani1_frame`: 8 frames each */
    c = gring_cells + gring_ofs[f];
    for (n = gring_ofs[f + 1] - gring_ofs[f]; n; n--, c++) hw_put_sprite8(sx + c->dx, sy + c->dy, c->tile, c->attr);
}

/* `SSRChaos`: the emeralds held, 24 px apart and centred, on the window (row = top cell row) */
void emerald_draw_results(uint8_t row) BANKED {
    uint8_t e, n = 0, x, t[4], a[4];
    for (e = 0; e < 6U; e++) if (g_emeralds & (uint8_t)(1U << e)) n++;
    if (!n) return;
    set_bkg_data(0, 24, em_res_tiles);
    set_bkg_palette(1, 6, em_res_pal[0]);
    x = (uint8_t)(10U - ((3U * n) >> 1));
    for (e = 0; e < 6U; e++) {
        if (!(g_emeralds & (uint8_t)(1U << e))) continue;
        t[0] = e << 2; t[1] = t[0] + 1; t[2] = t[0] + 2; t[3] = t[0] + 3;
        a[0] = a[1] = a[2] = a[3] = e + 1;
        VBK_REG = 1;
        set_win_tiles(x, row, 2, 2, a);
        VBK_REG = 0;
        set_win_tiles(x, row, 2, 2, t);
        x += 3;
    }
}

void emerald_palettes(uint16_t *to) BANKED {
    memcpy(to, em_res_pal, sizeof em_res_pal);
}

/* Emerald sprites: tiles into the old ring slots, colours into the 6 OBJ palettes listed in s_em_pal
   (Sonic keeps 0 and 1 on the ending, Eggman 1 and 5 on TRY AGAIN). */
static const uint8_t s_em_pal[2][6] = { { 2, 3, 4, 5, 6, 7 }, { 0, 2, 3, 4, 6, 7 } };

void emerald_load_sprites(uint8_t set) BANKED {
    uint8_t e;
    set_sprite_palette(0, 8, g_default_obj_pals);
    VBK_REG = 1;
    set_sprite_data(ZSPR_GIANTRING, 6, em_end_tiles);
    VBK_REG = 0;
    for (e = 0; e < 6U; e++) set_sprite_palette(s_em_pal[set][e], 1, em_end_pal[e]);
}

static void em_put(int16_t sx, int16_t sy, uint8_t e, uint8_t set) {
    hw_put_sprite8(sx - 4, sy - 4, ZSPR_GIANTRING + e, 0x08 | s_em_pal[set][e]);
}

/* `ECha_Move`: 6 emeralds circle around (sx, sy); t = frames since they appeared (radius and speed grow for 256) */
void emerald_circle(int16_t sx, int16_t sy, uint16_t t, uint8_t set) BANKED {
    uint8_t e, r, ang;
    if (t < 256U) {
        r = (uint8_t)(t >> 4);
        ang = (uint8_t)((uint16_t)(t * t) >> 4);
    } else {
        r = 16;
        ang = (uint8_t)(t << 5);
    }
    if (set) {                                           /* END screen: a steady circle */
        r = 22;
        ang = (uint8_t)t;
    }
    for (e = 0; e < 6U; e++, ang += 43U)
        em_put(sx + ((hw_cos(ang) * (int16_t)r) >> 8), sy + ((hw_sin(ang) * (int16_t)r) >> 8), e, set);
}

/* `TCha_JuggleEmeralds`: Eggman throws the emeralds you missed from hand to hand, 10 frames apart, 2 / 256 of a turn
   a frame over the top; then the other way */
void emerald_juggle(int16_t sx, int16_t sy, uint16_t t) BANKED {
    uint8_t e, k = 0, u = (uint8_t)(t & 127U), back = (uint8_t)((t >> 7) & 1U);
    for (e = 0; e < 6U; e++) {
        uint8_t a;
        if (g_emeralds & (uint8_t)(1U << e)) continue;
        a = u > k ? (uint8_t)(u - k) : 0;
        if (a > 64U) a = 64U;
        a <<= 1;
        a = back ? (uint8_t)(0U - a) : (uint8_t)(0x80U + a);
        em_put(sx + ((hw_cos(a) * 20) >> 8), sy + ((hw_sin(a) * 22) >> 8), e, 1);
        k += 10U;
    }
}
