#ifndef ZONE_EXTRA_STATE_H
#define ZONE_EXTRA_STATE_H
/* State and helpers shared by src/lz_zone.c, src/sbz_zone.c and src/lz_boss.c */
#include "props_common.h"

/* Work RAM: the special stage's layout buffer, free during levels. */
extern uint8_t s_ss_ram[4096];
typedef struct {
    uint8_t wtr, pal, wind, nowind, slide, rev, getair, dle, boss_gfx, stick;
    int16_t base, target;                       /* water height without the sway, and where it is going */
    uint8_t conv_id[6];                         /* active spawner of each platform group + 1 */
    int32_t bx, by;                             /* Labyrinth boss: obBossX / obBossY (24.8) */
    uint8_t bsine, btimer;
    int16_t tvx, tvy, tn;                       /* teleporter: speed (8.8) and frames to the next bend */
    int32_t tx, ty;
    int16_t fl_x;                               /* trap floor: camera cell drawn last */
    uint8_t fl_n;
} Zone;
#define W ((Zone *)(s_ss_ram + 2048))
typedef struct { int16_t x, base; uint8_t act, wtr; } Lamp;
#define LAMP ((Lamp *)(s_ss_ram + 2048 + 240))

#define LOCK 0x80U                              /* g_objctl: `f_playerctrl`; the low bits force Sonic's animation */
#define ANI_FLOAT2 0x0F
#define ANI_HANG 0x11
#define SX(o) (((o)->x - g_cam_x) >> 1)
#define SY(o) (((o)->y - g_cam_y) >> 1)

static uint8_t near_view(int16_t x, int16_t y) {
    return (uint16_t)(x - g_cam_x + 48) < 416U && (uint16_t)(y - g_cam_y + 48) < 352U;
}

#ifdef ZX_HELPERS
static void place(int16_t x, int16_t y) {
    g_sonic.x = x;
    g_sonic.x_sub = (int32_t)x << 8;
    pr_set_y(y);
}

/* Cells with both flips (1 = X, 2 = Y): the mirrored copy is made once, then drawn by the fast path like the rest. */
#define FLIPPED ((PropCell *)(s_ss_ram + 2048 + 256))
#define FLIP_KEY (*(const PropCell **)(s_ss_ram + 2048 + 248))
#define FLIP_DIR s_ss_ram[2048 + 250]
static void cells(int16_t sx, int16_t sy, const PropCell *c, uint8_t n, uint8_t flip) {
    if ((uint16_t)(sx + 72) >= 304U || (uint16_t)(sy + 72) >= 272U) return;
    if (flip) {
        if (FLIP_KEY != c || FLIP_DIR != flip) {
            uint8_t i = n;
            uint8_t a = ((flip & 1) ? 0x20 : 0) | ((flip & 2) ? 0x40 : 0);
            PropCell *d = FLIPPED;
            FLIP_KEY = c;
            FLIP_DIR = flip;
            while (i--) {
                d->dx = (flip & 1) ? -8 - c->dx : c->dx;
                d->dy = (flip & 2) ? -8 - c->dy : c->dy;
                d->tile = c->tile;
                d->attr = c->attr ^ a;
                d++;
                c++;
            }
        }
        c = FLIPPED;
    }
    pr_cells_fast(sx, sy, c, n);
}

#endif

#endif
