#pragma bank 125
/* Baked decorations (`tools/bake_decor.py`): static scenery sprites (GHZ bridge stumps / edge walls, SLZ lava
   throwers) are composited into spare BG tiles; every covered map cell is patched here while its column / row streams
   in (`enqueue_world_span`, src/main.c). Cells are sorted by (bx, by); a binary search finds the span's first cell. */
#include "engine.h"
#include "decor.h"
#include "see_bake.h"

/* SLZ3 boss arena see-saws baked into the BG (`tools/bake_seesaw.py`): tilt of each one as last streamed. */
uint8_t g_see_on = 0;
uint8_t g_see_tilt[SEE_N];

/* Overlay the see-saw cells (current tilt) that fall inside this span, then the cells two see-saws share. */
static void see_apply(uint8_t *t, int16_t wx0, int16_t wy0, uint8_t is_col, uint8_t n) {
    uint8_t i, k, v;
    uint16_t d;
    const uint8_t *c;
    for (i = 0; i < SEE_N; i++) {
        v = g_see_tilt[i];
        if (is_col) {
            d = (uint16_t)(wx0 - see_bx0[i]);
            if (d >= SEE_W) continue;
            for (k = 0; k < SEE_H; k++) {
                uint16_t r = (uint16_t)(SEE_BY0 + k - wy0);
                c = see_cells[i][v][k][(uint8_t)d];
                if (r < n && c[1] != 0xFFU) { t[r] = c[0]; t[r + 23U] = c[1]; }
            }
        } else {
            d = (uint16_t)(wy0 - SEE_BY0);
            if (d >= SEE_H) continue;
            for (k = 0; k < SEE_W; k++) {
                uint16_t r = (uint16_t)(see_bx0[i] + k - wx0);
                c = see_cells[i][v][(uint8_t)d][k];
                if (r < n && c[1] != 0xFFU) { t[r] = c[0]; t[r + 23U] = c[1]; }
            }
        }
    }
    for (k = 0; k < SEE_NPAIR; k++) {
        const SeePair *p = &see_pairs[k];
        d = is_col ? (uint16_t)(p->bx - wx0) : (uint16_t)(p->by - wy0);
        if (d != 0) continue;
        d = is_col ? (uint16_t)(p->by - wy0) : (uint16_t)(p->bx - wx0);
        if (d >= n) continue;
        c = p->ta[g_see_tilt[p->a] * 3U + g_see_tilt[p->b]];
        t[d] = c[0];
        t[d + 23U] = c[1];
    }
}

uint16_t g_decor_cnt = 0;
static const DecorCell *s_decor_p = 0;    /* sorted by (bx, by) */
static const DecorCell *s_decor_r = 0;    /* sorted by (by, bx) */
static const uint8_t *s_decor_cb = 0, *s_decor_rb = 0;   /* per-column / per-row presence bits */
static uint16_t s_decor_cbn = 0;
static uint8_t s_decor_rbn = 0;

void decor_select_act(uint8_t act) BANKED {
    s_decor_p = act < 20U ? g_decor_tab[act] : 0;
    s_decor_r = act < 20U ? g_decor_rtab[act] : 0;
    s_decor_cb = act < 20U ? g_decor_colbits[act] : 0;
    s_decor_rb = act < 20U ? g_decor_rowbits[act] : 0;
    s_decor_cbn = act < 20U ? g_decor_colbytes[act] : 0;
    s_decor_rbn = act < 20U ? g_decor_rowbytes[act] : 0;
    g_decor_cnt = s_decor_p ? g_decor_n[act] : 0;
    g_see_on = (act == SEE_ACT);
    g_see_tilt[0] = g_see_tilt[1] = g_see_tilt[2] = 1;   /* arena see-saws start level (`slz_seesaw` init) */
}

/* `t` = the span's 23 tile bytes, followed by its 23 attribute bytes. Columns search the (bx, by) table on bx,
   rows the (by, bx) table on by; only the cells of that one column / row are then visited. */
void decor_apply_b(uint8_t *t, int16_t wx0, int16_t wy0, uint8_t is_col) BANKED {
    const DecorCell *p;
    uint16_t lo = 0, hi = g_decor_cnt, mid, rem, d;
    uint8_t n = is_col ? 20U : 23U;
    if (g_see_on) see_apply(t, wx0, wy0, is_col, n);
    if (wx0 < -(int16_t)n || wy0 < -(int16_t)n) return;
    if (is_col) {
        /* column spans only ever touch column wx0: reject it with one bit test */
        if (wx0 < 0 || (uint16_t)((uint16_t)wx0 >> 3) >= s_decor_cbn ||
            !(s_decor_cb[(uint16_t)wx0 >> 3] & (uint8_t)(1U << ((uint8_t)wx0 & 7U)))) return;
        p = s_decor_p;
        while (lo < hi) {
            mid = (lo + hi) >> 1;
            if ((int16_t)p[mid].bx < wx0) lo = mid + 1; else hi = mid;
        }
        p += lo;
        rem = g_decor_cnt - lo;
        while (rem-- && (int16_t)p->bx == wx0) {
            d = (uint16_t)(p->by - (uint16_t)wy0);
            if (d < n) { t[d] = p->tile; t[d + 23U] = p->attr; }
            p++;
        }
    } else {
        if (wy0 < 0 || (uint16_t)((uint16_t)wy0 >> 3) >= s_decor_rbn ||
            !(s_decor_rb[(uint16_t)wy0 >> 3] & (uint8_t)(1U << ((uint8_t)wy0 & 7U)))) return;
        p = s_decor_r;
        while (lo < hi) {
            mid = (lo + hi) >> 1;
            if ((int16_t)p[mid].by < wy0) lo = mid + 1; else hi = mid;
        }
        p += lo;
        rem = g_decor_cnt - lo;
        while (rem-- && (int16_t)p->by == wy0) {
            d = (uint16_t)(p->bx - (uint16_t)wx0);
            if (d < n) { t[d] = p->tile; t[d + 23U] = p->attr; }
            p++;
        }
    }
}
