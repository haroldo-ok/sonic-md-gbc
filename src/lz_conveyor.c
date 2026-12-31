#pragma bank 69
/* Labyrinth conveyor platforms and wheels; path tables: tools/zone_extra.py */
#define ZX_HELPERS
#include "zone_extra.h"
#include "zone_extra_conv.h"

/* $63: subtype $7F is a wheel, $80 + n drives all platforms of group n (vx = frames travelled round the loop). */
void lz_conveyor(ActiveObj *o) BANKED {
    uint8_t g = o->subtype, i, n, me = (uint8_t)(o - g_objs) + 1;
    const int16_t *d;
    const uint16_t *st;
    const uint8_t *path;
    int16_t bx, by, T, ox = o->x, oy = o->y;
    if (!(g & 0x80)) {
        uint8_t f = (uint8_t)(g_frame_counter >> 2) & 3;
        if (W->rev) f = 3 - f;
        cells(SX(o), SY(o), (f & 1) ? zx_whl1 : zx_whl0, (f & 1) ? ZX_WHL1_N : ZX_WHL0_N, (f & 2) ? 3 : 0);
        return;
    }
    g &= 7;
    if (g > 5) return;
    i = W->conv_id[g];                                       /* `v_obj63`: one spawner of a group is enough */
    if (i != me) {
        ActiveObj *p = &g_objs[i - 1];
        if (i && p->active && p->id == 0x63 && (p->subtype & 0x87) == (0x80 | g)) return;
        W->conv_id[g] = me;
        o->vx = 0;
        o->hp = 0xFF;
    }
    if (g_button_hi & 0x40) W->rev = 1;                      /* switch $E turns all conveyors around */
    d = lcon_grp + ((uint16_t)g << 2);
    bx = d[0];
    by = d[1];
    T = d[2];
    n = (uint8_t)d[3];
    st = lcon_start + g * 12U;
    path = lcon_path + lcon_off[g];
    if (W->rev) { if (--o->vx < 0) o->vx = T - 1; }
    else if (++o->vx >= T) o->vx = 0;
    if (g_stand_obj != o) o->hp = 0xFF;
    for (i = 0; i < n; i++) {
        int16_t t = (int16_t)st[i] + o->vx, x, y;
        const uint8_t *q;
        if (t >= T) t -= T;
        q = path + (t & ~1);
        x = bx + ((int16_t)q[0] << 1);
        y = by + ((int16_t)q[1] << 1);
        if (o->hp != i && !near_view(x, y)) continue;
        o->x = x;
        o->y = y;
        if (o->hp == i) {                                    /* `MvSonicOnPtfm2` */
            if (!pr_still_on(16, x)) { g_stand_obj = 0; o->hp = 0xFF; }
            else {
                pr_move_x(x - o->base_x);
                pr_set_y(y - 8 - pr_h());
                o->base_x = x;
            }
        } else if (o->hp == 0xFF && pr_try_land(o, 16, y - 8, x)) {
            o->hp = i;
            o->base_x = x;
        }
        pr_cells(SX(o), SY(o), zx_plat, ZX_PLAT_N, 0);
    }
    o->x = ox;
    o->y = oy;
}
