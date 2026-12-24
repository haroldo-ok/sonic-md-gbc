#pragma bank 50
/* Final Zone boss (`85,84,86 Boss - FZ Main, Cylinders, and Plasma Balls.asm`), ported routine by routine.
 *
 * The boss object (id $3D) is the controller (`BossFinal_Eggman`). Its parts are id $85 objects that it spawns when
 * the camera reaches the arena (role in `subtype`): 0..3 the cylinders (`EggmanCylinder`: floor left / right, ceiling
 * left / right), $10 the plasma launcher (`BossPlasma`), $20..$23 the plasma balls. All state lives in the objects:
 *
 *   Eggman ($3D)  state = routine (Wait, Crush, Plasma, Fall, Run, Jump, Ship, Escape), hp = hits (8),
 *                 timer = hit flash (100) / legs clock, subtype = attack state ($FF = -1: pick a pair; else the
 *                 cylinder Eggman hides in), spawn_slot = child counter (signed) / escape timer, vx / vy = speed
 *                 (8.8), base_x / base_y = sub-pixel x / y
 *   cylinder      x = column, base_y = home y, vx = displacement (1/128 px), timer = command, hp = holds Eggman,
 *                 state = routine (0 Action, 1 Move), vy = rows drawn (first << 8 | last), base_x = camera key,
 *                 spawn_slot = last drawn head row | frame << 12
 *   launcher      state = routine (Generator, MakeBalls, Finish), timer = command, vx = balls still spreading,
 *                 hp = balls alive, vy = spread offset
 *   ball          spawn_slot = target x, vx / vy = speed, base_x / base_y = sub-pixels, timer = timer,
 *                 state = 0 Spread, 1 Drop (hover), 2 Move (falling at Sonic)
 *
 * Drawing: the cylinders are BG cells (tools/fz_boss.py: 146 tiles in the bank-1 slots the FZ arena leaves free,
 * 4 shifts per cell); Eggman in a cylinder is a sprite *behind* the BG (OAM priority bit), so like the original
 * (sprite priority 4 under the cylinders' 3) he only shows through the head's opening. */
#include "engine.h"
#include "props_common.h"
#include "fz_boss.h"
#include "eggman_cells.h"

#define BX      0x2450                         /* boss_fz_x */
#define BY      0x510                          /* boss_fz_y */
#define BEND    (BX + 0x2B0)                   /* boss_fz_end */
#define ROLE_LAUNCH 0x10
#define ROLE_BALL   0x20
#define SFX_RUMBLING 0xB7

enum { EG_WAIT, EG_CRUSH, EG_PLASMA, EG_FALL, EG_RUN, EG_JUMP, EG_SHIP, EG_ESCAPE };

static const int16_t k_cyl_x[4] = { BX + 0x80, BX + 0x100, BX + 0x40, BX + 0xC0 };
static const int16_t k_cyl_y[4] = { BY + 0x110, BY + 0x110, BY - 0x50, BY - 0x50 };
static const uint8_t k_pairs[4][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 } };   /* `BossFinal_CylinderPairs` */

/* ---- helpers ---------------------------------------------------------------------------------------------- */

static uint16_t fz_random(void) {
    uint16_t r = (uint16_t)(g_frame_counter * 0x4E35U) ^ (uint16_t)g_sonic.x ^ ((uint16_t)g_sonic.y << 5);
    return (uint16_t)(r ^ (r >> 7));
}

/* one pass over the object list: parts[0..3] cylinders, [4] the launcher, [5..8] plasma balls */
static void fz_find_all(ActiveObj **parts) {
    ActiveObj *o = g_objs;
    uint8_t i;
    for (i = 0; i < 9U; i++) parts[i] = 0;
    for (i = MAX_ACTIVE_OBJS; i; i--, o++) {
        uint8_t r;
        if (o->id != 0x85 || !o->active) continue;
        r = o->subtype;
        if (r < 4U) parts[r] = o;
        else if (r == ROLE_LAUNCH) parts[4] = o;
        else if ((uint8_t)(r - ROLE_BALL) < 4U) parts[5 + (uint8_t)(r - ROLE_BALL)] = o;
    }
}

static ActiveObj *fz_spawn(uint8_t role, int16_t x, int16_t y) {
    ActiveObj *o = g_objs;
    uint8_t i;
    for (i = 0; i < MAX_ACTIVE_OBJS; i++, o++) {
        if (o->active) continue;
        memset(o, 0, sizeof(ActiveObj));
        o->active = 1;
        o->id = 0x85;
        o->subtype = role;
        o->spawn_slot = 0xFFFFU;              /* not from the objpos data */
        o->x = x;
        o->y = y;
        o->base_y = y;
        return o;
    }
    return 0;
}

/* `SpeedToPos` with the sub-pixels in base_x / base_y (low bytes) */
static void fz_speed(ActiveObj *o) {
    int32_t px = ((int32_t)o->x << 8) | (uint8_t)o->base_x;
    int32_t py = ((int32_t)o->y << 8) | (uint8_t)o->base_y;
    px += o->vx;
    py += o->vy;
    o->x = (int16_t)(px >> 8);
    o->base_x = (int16_t)(uint8_t)px;
    o->y = (int16_t)(py >> 8);
    o->base_y = (int16_t)(uint8_t)py;
}

/* `SolidObject` with its squash test (`Solid_Squash`: pressed from above while standing = killed) and the side
   result for any side contact (d4 > 0), grounded or not. */
static uint8_t fz_solid(ActiveObj *o, int16_t d1, int16_t d2, int16_t actw) {
    int16_t h = pr_h();
    int16_t d0, d3, d4, d5, t;

    if (g_stand_obj == o) {
        d0 = g_sonic.x - o->x + d1;
        if (g_sonic.ysp < 0 || d0 < 0 || d0 >= (d1 << 1)) {
            g_stand_obj = 0;
            return 0;
        }
        pr_set_y(o->y - d2 - h);
        return 0;
    }
    if (g_sonic.dead) return 0;
    d0 = g_sonic.x - o->x + d1;
    if (d0 < 0 || d0 > (d1 << 1)) return 0;
    d2 += h;
    d3 = g_sonic.y - o->y + 4 + d2;
    d4 = d2 << 1;
    if (d3 < 0 || d3 >= d4) return 0;
    d5 = d0;
    if (d1 < d0) {
        d0 -= (d1 << 1);
        d5 = -d0;
    }
    t = d3;
    if (d2 < d3) {
        d3 -= 4;
        d3 -= d4;
        t = -d3;
    }
    if (d5 > t) {
        if (d3 >= 0) {
            if (d3 < 0x10) {
                d3 -= 4;
                t = actw + g_sonic.x - o->x;
                if (t >= 0 && t < (actw << 1) && g_sonic.ysp >= 0) pr_land(o, g_sonic.y - d3 - 1);
            }
        } else if (g_sonic.ysp == 0) {
            if (g_sonic.on_ground) sonic_hurt_or_kill(1);           /* squashed */
        } else if (g_sonic.ysp < 0) {
            pr_set_y(g_sonic.y - d3);
            g_sonic.ysp = 0;
        }
        return 0;
    }
    if (t <= 4) return 0;
    if (d0 != 0) {
        if (d0 > 0 ? (g_sonic.xsp >= 0) : (g_sonic.xsp < 0)) {
            g_sonic.xsp = 0;
            g_sonic.gsp = 0;
        }
        pr_move_x(-d0);
    }
    return 1;
}

/* touch test against Sonic (his box +-9 x +-19 / +-14 rolling, `ReactToItem`) */
static uint8_t pr_box(int16_t x, int16_t y, int16_t hw, int16_t hh) {
    int16_t dx = g_sonic.x - x, dy = g_sonic.y - y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return (uint8_t)(dx < hw + 9 && dy < hh + pr_h());
}

static void fz_cells(int16_t sx, int16_t sy, const PropCell *c, uint8_t n, uint8_t xflip, uint8_t prio) {
    if (sx < -32 || sx > 192 || sy < -32 || sy > 160) return;
    while (n--) {
        if (xflip) hw_put_sprite8(sx - c->dx - 8, sy + c->dy, c->tile, (uint8_t)(c->attr ^ 0x20U) | prio);
        else hw_put_sprite8(sx + c->dx, sy + c->dy, c->tile, c->attr | prio);
        c++;
    }
}
#define SX(x) ((int16_t)(((x) - g_cam_x) >> 1))
#define SY(y) ((int16_t)(((y) - g_cam_y) >> 1))

/* Write one cylinder row: 4 adjacent map cells (no wrap at the 32-cell edge) from buf = t0..t3, a0..a3, all 8
   bytes in one go. It waits for the start of an HBlank (the end of mode 3), which leaves >= 83 M-cycles of VRAM
   access at double speed (the shortest HBlank + the next OAM scan), or writes at once in VBlank (LY 144..151); the
   writes take ~60. One line wait per row. sdcccall(1): dst in DE, buf in BC. */
static void fz_row4(volatile uint8_t *dst, const uint8_t *buf) __naked {
    (void)dst; (void)buf;
    __asm
    push de
    ld   h, b
    ld   l, c
    ld   a, (hl+)
    ld   b, a
    ld   a, (hl+)
    ld   c, a
    ld   a, (hl+)
    ld   d, a
    ld   a, (hl+)
    ld   e, a
    push hl
    ldhl sp, #2
    ld   a, (hl+)
    ld   h, (hl)
    ld   l, a
    di
    ldh  a, (_LY_REG + 0)
    cp   a, #144
    jr   c, 2$
    cp   a, #152
    jr   c, 4$
1$:
    ldh  a, (_LY_REG + 0)
    cp   a, #144
    jr   nc, 1$
2$:
    ldh  a, (_STAT_REG + 0)
    and  a, #0x03
    cp   a, #0x03
    jr   z, 3$
    dec  a
    jr   z, 4$
    jr   2$
3$:
    ldh  a, (_STAT_REG + 0)
    and  a, #0x03
    cp   a, #0x03
    jr   z, 3$
4$:
    xor  a, a
    ldh  (_VBK_REG + 0), a
    ld   (hl), b
    inc  l
    ld   (hl), c
    inc  l
    ld   (hl), d
    inc  l
    ld   (hl), e
    dec  l
    dec  l
    dec  l
    pop  de
    inc  a
    ldh  (_VBK_REG + 0), a
    ld   a, (de)
    ld   (hl+), a
    inc  de
    ld   a, (de)
    ld   (hl+), a
    inc  de
    ld   a, (de)
    ld   (hl+), a
    inc  de
    ld   a, (de)
    ld   (hl), a
    xor  a, a
    ldh  (_VBK_REG + 0), a
    ei
    pop  hl
    ret
    __endasm;
}

/* ---- the cylinders on the BG layer ------------------------------------------------------------------------- */
/* frame of `Map_EggCyl` from the displacement (`.calcFloorFrame` / `.calcCeilingFrame`) */
static uint8_t cyl_frame(ActiveObj *c) {
    int16_t d = c->vx >> 7, f = 0;
    if (c->subtype < 2) {
        d = -d;
        if (d >= 8) f = 1 + ((d - 8) >> 4);
    } else if (d >= 0x27) {
        f = 1 + ((d - 0x27) >> 4);
    }
    return (uint8_t)(f > 10 ? 10 : f);
}

/* Draw a cylinder into the BG map. Cache (per cylinder object): spawn_slot = edge | frame << 12 last drawn,
   vy = rows covered (n0 << 8 | n1), base_x = camera key (^ 0x5A5A: draw once more next frame, after the streamer).
   The head tiles exist only at even CGB-px shifts, so the edge is kept even and a cylinder moving 0.5 MD px a
   frame redraws every 4th frame; when only the cylinder moved, just the head rows and the far end are redrawn
   (the rod rows in between do not change). */
static const uint8_t k_zero8[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

static void cyl_draw(ActiveObj *c) {
    uint8_t ceil = (uint8_t)(c->subtype >= 2), fr = cyl_frame(c), vis = fzc_len[fr], col, s, full, any = 0;
    int16_t edge = (ceil ? (int16_t)((c->y + 96) >> 1) : (int16_t)((c->y - 96) >> 1)) & ~1;
    int16_t camkey = (int16_t)(((uint16_t)g_cam_x >> 4) ^ (((uint16_t)g_cam_y >> 4) << 8));
    uint16_t key = ((uint16_t)edge & 0x0FFFU) | ((uint16_t)fr << 12);
    int16_t lo = fzc_rows[c->subtype][0][0], hi = fzc_rows[c->subtype][0][1], r0, r1, n0, n1, on0, on1;
    int16_t h0, h1, t0, t1, e8, v;
    uint8_t again = (uint8_t)(c->base_x == (int16_t)(camkey ^ 0x5A5A));
    uint8_t r, re, hh0, hh1, tt0, tt1, kend, lx;
    int8_t k, dk;
    const uint8_t *rows, *rod;

    if (key == c->spawn_slot && camkey == c->base_x) return;
    if (!ceil) {
        n0 = edge >> 3;
        n1 = (edge + vis - 1) >> 3;
        s = (uint8_t)(edge & 7);
    } else {
        n1 = (edge - 1) >> 3;
        n0 = (edge - vis) >> 3;
        s = (uint8_t)((-edge) & 7);
    }
    full = (uint8_t)(camkey != c->base_x || c->vy == -1);
    on0 = (int16_t)((uint16_t)c->vy >> 8);
    on1 = (int16_t)(c->vy & 0xFF);
    if (full) {                                 /* camera moved / first time: the whole column */
        r0 = h0 = t0 = lo;
        r1 = h1 = t1 = hi;
    } else {
        r0 = n0 < on0 ? n0 : on0;
        r1 = n1 > on1 ? n1 : on1;
        if (!ceil) {                            /* head at the top (rows n0 .. n0+KH), far end at n1 */
            h0 = r0;
            h1 = (n0 > on0 ? n0 : on0) + FZC_KH;
            t0 = (n1 < on1 ? n1 : on1) - 1;
            t1 = r1;
        } else {                                /* head at the bottom, far end at n0 */
            h0 = (n1 < on1 ? n1 : on1) - FZC_KH;
            h1 = r1;
            t0 = r0;
            t1 = (n0 > on0 ? n0 : on0) + 1;
        }
    }
    /* clip to the cylinder's rows and to the streamed window's rows */
    v = (g_cam_y + 15 - 16) >> 4;
    if (r0 < lo) r0 = lo;
    if (r0 < v) r0 = v;
    v = (g_cam_y + 288) >> 4;
    if (r1 > hi) r1 = hi;
    if (r1 > v) r1 = v;
    if (n0 < lo) n0 = lo;
    if (n1 > hi) n1 = hi;
    c->vy = (int16_t)(((uint16_t)n0 << 8) | (uint8_t)n1);
    c->spawn_slot = key;
    c->base_x = (again || camkey == c->base_x) ? camkey : (int16_t)(camkey ^ 0x5A5A);
    if (r0 > r1) return;
    /* the 4 columns are adjacent; skip if none is in the window (columns just outside it are not shown and
       get rewritten by the streamer when they come in) */
    v = c->x - 32 - g_cam_x + 16;
    for (col = 0; col < 4U; col++, v += 16)
        if ((uint16_t)v <= 352U) any = 1;
    if (!any) return;
    lx = (uint8_t)(((uint16_t)(c->x - 32) >> 4) & 31U);
    rows = &fzc_row8[ceil][s >> 1][0][0];
    rod = fzc_rod8[ceil];
    e8 = ceil ? (int16_t)((edge + s - 8) >> 3) : (int16_t)(edge >> 3);
    kend = (uint8_t)((vis + s + 7) >> 3);       /* rows k >= kend are past the visible length */
    hh0 = h0 < r0 ? (uint8_t)r0 : (uint8_t)h0;
    hh1 = h1 > r1 ? (uint8_t)r1 : (h1 < r0 ? 0 : (uint8_t)h1);
    tt0 = t0 < r0 ? (uint8_t)r0 : (uint8_t)t0;
    tt1 = t1 > r1 ? (uint8_t)r1 : (t1 < r0 ? 0 : (uint8_t)t1);
    r = (uint8_t)r0;
    re = (uint8_t)r1;
    k = (int8_t)(ceil ? e8 - r0 : r0 - e8);
    dk = ceil ? -1 : 1;
    for (;; r++, k += dk) {
        const uint8_t *src;
        if (full || (r >= hh0 && r <= hh1) || (r >= tt0 && r <= tt1)) {
            if (k < 0 || (uint8_t)k >= kend) src = k_zero8;
            else if ((uint8_t)k >= FZC_KH) src = rod;
            else src = rows + ((uint8_t)k << 3);
            {
                volatile uint8_t *row = (volatile uint8_t *)(0x9800U + ((uint16_t)(r & 31U) << 5));
                if (lx <= 28U) {
                    fz_row4(row + lx, src);
                } else {                        /* the row wraps round the 32-cell map edge */
                    for (col = 0; col < 4U; col++) {
                        volatile uint8_t *p = row + ((lx + col) & 31U);
                        uint8_t t = src[col], at = src[col + 4];
                        VBK_REG = 0;
                        while (STAT_REG & STATF_BUSY) {}
                        *p = t;
                        VBK_REG = 1;
                        while (STAT_REG & STATF_BUSY) {}
                        *p = at;
                    }
                    VBK_REG = 0;
                }
            }
        }
        if (r == re) break;
    }
}

/* `EggmanCylinder_Action` / `_Move` / `_UpdatePos` */
static void cyl_step(ActiveObj *c, ActiveObj *egg) {
    uint8_t floor = (uint8_t)(c->subtype < 2);
    if (c->state == 0) {
        c->vx = 0;
        if (c->timer) c->state = 1;
    } else if (c->timer) {                      /* extending: 0.5 px a frame, +2.5 after the first 16 px, to $A0 */
        if (floor) {
            if (c->vx < -(0x10 << 7)) c->vx -= 320;
            c->vx -= 64;
            if (c->vx <= -(0xA0 << 7)) { c->vx = -(0xA0 << 7); c->timer = 0; }
        } else {
            if (c->vx >= (0x10 << 7)) c->vx += 320;
            c->vx += 64;
            if (c->vx >= (0xA0 << 7)) { c->vx = 0xA0 << 7; c->timer = 0; }
        }
    } else {                                    /* retracting 2 px a frame (1 once Eggman is beaten) */
        int16_t sp = egg->hp ? 256 : 128;
        if (!egg->hp && (g_frame_counter & 7) == 0) hw_play_sfx(SFX_BOMB);
        if (floor) {
            c->vx += sp;
            if (c->vx >= 0) goto home;
        } else {
            c->vx -= sp;
            if (c->vx <= 0) goto home;
        }
    }
    goto pos;
home:
    c->vx = 0;
    c->state = 0;
    egg->spawn_slot = (uint16_t)((int16_t)egg->spawn_slot - 1);   /* one child done */
    egg->subtype = 0;                                             /* attack state 0: no new pair yet */
pos:
    c->y = c->base_y + (c->vx >> 7);
    if (c->state == 1 && c->hp) {               /* Eggman rides in it: 10 px above / 14 px below the centre */
        egg->y = c->y + (floor ? -10 : 14);
        egg->x = c->x;
    }
    fz_solid(c, 32 + 11, 96, 32);
    cyl_draw(c);
}

/* ---- the plasma launcher and balls ------------------------------------------------------------------------ */
static void launcher_step(ActiveObj *l, ActiveObj *egg) {
    static const uint8_t k_spark[4] = { 0, 2, 0, 2 };   /* .redsparking 0 2 0 3 (frame 3 not kept: slots) */
    uint8_t fr = 0, k;
    if (egg->state == EG_FALL) {                /* `BossPlasma_Generator`: becomes an explosion */
        hw_play_sfx(SFX_BOMB);
        l->active = 0;
        return;
    }
    if (l->state == 0) {
        if (l->timer) l->state = 1;
    } else if (l->state == 1) {                 /* `BossPlasma_MakeBalls` */
        fr = k_spark[(g_frame_counter >> 1) & 3];
        if (l->timer) {
            l->timer = 0;
            l->vx = 0;
            for (k = 0; k < 4U; k++) {
                ActiveObj *b = fz_spawn((uint8_t)(ROLE_BALL + k), l->x, BY + 0x2C);
                if (!b) break;
                b->spawn_slot = (uint16_t)(BX + 0x128 - (int16_t)k * 0x4F + (int16_t)(fz_random() & 0x1F) - 0x10);
                b->base_x = b->base_y = 0;
                l->vx++;
                l->hp = (uint8_t)l->vx;
            }
        }
        if (l->vx == 0) l->state = 2;
    } else {                                    /* `BossPlasma_Finish` */
        fr = (uint8_t)((g_frame_counter & 2) ? 2 : 1);   /* .whitesparking 1 2 1 3 */
        if (l->hp == 0) {
            l->state = 0;
            egg->spawn_slot = 0xFFFFU;          /* -1: the balls are gone */
        }
    }
    fz_solid(l, 8 + 11, 8, 8);
    fz_cells(SX(l->x), SY(l->y), fr == 0 ? fzs_launch0 : (fr == 1 ? fzs_launch1 : fzs_launch2), 1, 0, 0);
}

static void ball_step(ActiveObj *b, ActiveObj *l) {
    /* `Ani_Plasma` .full (hovering, a blank frame between each) and .short (falling); 8 / 9 / 2..4 are shown as
       0 / 1 / 5 (the frames kept) */
    static const uint8_t k_full[15] = { 0, 0, 1, 1, 6, 7, 0, 0, 1, 1, 6, 7, 5, 5, 5 };
    static const uint8_t k_short[8] = { 6, 5, 1, 5, 7, 5, 1, 5 };
    uint8_t f, blank = 0;
    if (b->state == 0) {                        /* `BossPlasma_Spread` */
        b->vx = (int16_t)(((int16_t)b->spawn_slot - b->x) << 4);
        b->timer = 180;
        b->state = 1;
    }
    if (b->state == 1) {                        /* `BossPlasma_Drop`: glide to the target, hover, then aim */
        if (b->vx) {
            fz_speed(b);
            if (b->x < (int16_t)b->spawn_slot) {
                b->vx = 0;
                b->x = (int16_t)b->spawn_slot;
                if (l && l->vx) l->vx--;
            }
        }
        if (--b->timer == 0) {
            b->state = 2;
            b->timer = 180;
            b->vx = g_sonic.x - b->x;           /* `move.w d0,obVelX`: the distance as 8.8 speed */
            b->vy = 0x140;
        }
        f = k_full[(g_frame_counter >> 1) % 15U];
        blank = (uint8_t)(g_frame_counter & 2);
    } else {                                    /* `BossPlasma_Move` */
        fz_speed(b);
        if (b->y >= BY + 0xD0 || --b->timer == 0) {
            if (l && l->hp) l->hp--;
            b->active = 0;
            return;
        }
        if (!g_sonic.dead && pr_box(b->x, b->y, 12, 12)) sonic_hurt_or_kill(0);
        f = k_short[g_frame_counter & 7];
    }
    if (blank) return;
    {
        int16_t sx = SX(b->x), sy = SY(b->y);
        const PropCell *c = f == 0 ? fzs_ball0 : f == 1 ? fzs_ball1 : f == 5 ? fzs_ball5 : f == 6 ? fzs_ball6 : fzs_ball7;
        uint8_t n = f == 0 ? FZS_BALL0_N : f == 1 ? FZS_BALL1_N : f == 5 ? FZS_BALL5_N : f == 6 ? FZS_BALL6_N : FZS_BALL7_N;
        fz_cells(sx, sy, c, n, 0, 0);
    }
}

/* ---- Eggman ------------------------------------------------------------------------------------------------ */
static void egg_draw_foot(ActiveObj *o, uint8_t f, uint8_t xflip, uint8_t prio) {
    const PropCell *c;
    uint8_t n;
    switch (f) {
    case 1: c = fzs_egg1; n = FZS_EGG1_N; break;
    case 2: c = fzs_egg2; n = FZS_EGG2_N; break;
    case 4: c = fzs_egg4; n = FZS_EGG4_N; break;
    case 5: c = fzs_egg5; n = FZS_EGG5_N; break;
    case 6: c = fzs_egg6; n = FZS_EGG6_N; break;
    case 7: c = fzs_egg7; n = FZS_EGG7_N; break;
    case 8: c = fzs_egg8; n = FZS_EGG8_N; break;
    default: c = fzs_egg9; n = FZS_EGG9_N; break;
    }
    fz_cells(SX(o->x), SY(o->y), c, n, xflip, prio);
}

/* the parked Eggmobile (`BossFinal_EmptyShip` + cockpit + legs): the ship's cells without Eggman's head row */
static void ship_parked(void) {
    int16_t sx = SX(BX + 0x290), sy = SY(BY + 0x86);
    fz_cells(sx, sy, eggman_cells + 4, EGGMAN_CELLS_N - 4, 1, 0);
    fz_cells(sx, sy - 8, fzs_cockpit, FZS_COCKPIT_N, 1, 0);
    fz_cells(sx, sy, fzs_legs0, FZS_LEGS0_N, 1, 0);
}

/* `BossFinal_EggmanScreenScroll`: unlock the screen 2 px a frame up to boss_fz_end; solid while on foot */
static void egg_scroll_solid(ActiveObj *o) {
    int16_t max_r = (int16_t)g_ram_act.fg_w * 256 - 320;
    int16_t lim = BEND < max_r ? BEND : max_r;
    if (g_dyn_right_bound < lim) g_dyn_right_bound += 2;
    if (o->state < EG_SHIP) fz_solid(o, 16 + 11, 112, 113);
}

static void egg_explosions(ActiveObj *o) {
    if ((g_frame_counter & 7) == 0) hw_play_sfx(SFX_BOMB);
    hw_put_sprite16(SX(o->x) - 16 + (int16_t)((g_frame_counter * 11U) & 31U),
                    SY(o->y) - 12 + (int16_t)((g_frame_counter * 7U) & 23U),
                    SPR_TILE_EXPLODE + ((g_frame_counter & 4) ? 4 : 0), 1);
}

uint8_t fz_boss_step(ActiveObj *o) BANKED {
    ActiveObj *part[9], **cyl = part, *l;
    uint8_t i, xflip = 0;
    int16_t cnt = (int16_t)o->spawn_slot;

    if (o->state == EG_WAIT) {                  /* `BossFinal_Eggman_Wait` until the screen reaches the arena */
        if (g_cam_x < BX) return 1;
        for (i = 0; i < 4U; i++) {
            ActiveObj *c = fz_spawn(i, k_cyl_x[i], k_cyl_y[i]);
            if (c) c->vy = -1;
        }
        fz_spawn(ROLE_LAUNCH, BX + 0x138, BY + 0x2C);
        o->state = EG_CRUSH;
        o->hp = 8;
        o->subtype = 0xFF;
        o->spawn_slot = 0;
        o->timer = 0;
        return 1;
    }
    fz_find_all(part);
    l = part[4];

    switch (o->state) {
    case EG_CRUSH:                              /* `BossFinal_Eggman_Crush` */
        if (o->subtype == 0xFF) {
            uint16_t r = fz_random();
            uint8_t p = (uint8_t)((r >> 2) & 3U), a = k_pairs[p][0], b = k_pairs[p][1];
            if (r & 0x8000U) { uint8_t t = a; a = b; b = t; }
            o->subtype = a;
            if (cyl[a]) { cyl[a]->timer = 1; cyl[a]->hp = 1; }
            if (cyl[b]) { cyl[b]->timer = 1; cyl[b]->hp = 0; }
            o->spawn_slot = 1;
            o->timer = 0;
            hw_play_sfx(SFX_RUMBLING);
        }
        break;
    case EG_PLASMA:                             /* `BossFinal_Eggman_Plasma` */
        if (o->subtype == 0xFF) {
            o->subtype = 0;
            if (l) l->timer = 1;
            hw_play_sfx(SFX_ELECTRIC);
        }
        if ((g_frame_counter & 15) == 0) hw_play_sfx(SFX_ELECTRIC);
        if (cnt != 0) {
            o->state = EG_CRUSH;
            o->subtype = 0xFF;
            o->spawn_slot = 0;
        }
        break;
    }

    /* the parts (children after the parent, as in the object list) */
    for (i = 0; i < 4U; i++) if (cyl[i]) cyl_step(cyl[i], o);
    if (l) launcher_step(l, o);
    for (i = 5; i < 9U; i++) if (part[i]) ball_step(part[i], l);
    cnt = (int16_t)o->spawn_slot;

    switch (o->state) {
    case EG_CRUSH:
        if (cnt < 0) {                          /* `.checkDefeat` */
            if (o->hp) {
                o->state = EG_PLASMA;
                o->subtype = 0xFF;
                o->spawn_slot = 0;
            } else {
                add_score_points(1000);
                o->state = EG_FALL;
                o->x = BX + 0x170;
                o->y = BY + 0x2C;
                o->vx = o->vy = 0;
                o->base_x = o->base_y = 0;
            }
            break;
        }
        xflip = (uint8_t)(g_sonic.x >= o->x);   /* faces Sonic */
        if (fz_solid(o, 32 + 11, 20, 20)) {     /* `.checkHit`: Sonic against his side */
            if (g_sonic.anim == ANI_ROLL || g_sonic.rolling) {
                g_sonic.xsp = xflip ? 0x300 : -0x300;
                if (!o->timer && o->hp) {
                    o->hp--;
                    o->timer = 100;
                    hw_play_sfx(SFX_HITBOSS);
                }
            }
        }
        if (o->timer) o->timer--;
        /* .intube (5 / 9) while flashing, else .laugh (1 / 2, 7 frames each); only through the cylinder opening */
        if (o->y > BY + 0x20 && o->y < BY + 0xB8) {
            uint8_t f = o->timer ? (uint8_t)((g_frame_counter & 1) ? 9 : 5) : (uint8_t)(((g_frame_counter / 7U) & 1) ? 2 : 1);
            egg_draw_foot(o, f, xflip, 0x80);
        }
        break;
    case EG_PLASMA:
        break;
    case EG_FALL:                               /* `BossFinal_Eggman_Fall` */
        fz_speed(o);
        o->vy += 0x10;
        if (o->y >= BY + 0x8C) {
            o->y = BY + 0x8C;
            o->state = EG_RUN;
            o->vx = 0x100;
            o->vy = -0x100;
        }
        egg_scroll_solid(o);
        egg_draw_foot(o, 6, 1, 0);
        ship_parked();
        break;
    case EG_RUN: {                              /* `BossFinal_Eggman_Run` */
        static const uint8_t k_run[4] = { 7, 4, 8, 4 };
        int16_t d;
        fz_speed(o);
        o->vy += 0x10;
        if (o->y >= BY + 0x93) o->vy = -0x40;
        o->vx = 0x400;
        d = o->x - g_sonic.x;
        if (d < 0) {
            o->vx = 0x500;                      /* Sonic caught up */
        } else if ((d -= 0x70) >= 0) {
            o->vx -= 0x100;
            if ((d -= 8) >= 0) { o->vx -= 0x100;
            if ((d -= 8) >= 0) { o->vx -= 0x80;
            if ((d -= 8) >= 0) { o->vx -= 0x80;
            if ((d -= 8) >= 0) { o->vx -= 0x80;
            if ((d -= 0x38) >= 0) o->vx = 0; } } } }
        }
        if (o->x >= BX + 0x250) {
            o->x = BX + 0x250;
            o->vx = 0x240;
            o->vy = -0x4C0;
            o->state = EG_JUMP;
        }
        egg_scroll_solid(o);
        egg_draw_foot(o, k_run[(g_frame_counter / 7U) & 3], 1, 0);
        ship_parked();
        break;
    }
    case EG_JUMP:                               /* `BossFinal_Eggman_Jump` into the ship */
        fz_speed(o);
        if (o->x >= BX + 0x290) o->vx = 0;
        o->vy += 0x34;
        if (o->vy >= 0 && o->y >= BY + 0x82) {
            o->y = BY + 0x82;
            o->vy = 0;
        }
        if (!o->vx && !o->vy) {
            o->state = EG_SHIP;
            o->vy = -0x180;
            o->hp = 1;
            o->timer = 0;                       /* legs clock */
            o->spawn_slot = 0;                  /* escape timer */
        }
        egg_scroll_solid(o);
        if (o->state == EG_JUMP) {
            egg_draw_foot(o, 4, 1, 0);
            ship_parked();
        }
        break;
    case EG_SHIP:                               /* `BossFinal_Eggman_Ship`: rise, legs tucking in */
        fz_speed(o);
        if (o->y < BY + 0x34) {
            o->vx = 0x180;
            o->vy = -0x18;
            o->state = EG_ESCAPE;
        }
        egg_scroll_solid(o);
        eggman_draw(SX(o->x), SY(o->y), 1);
        if (o->timer < 60) {
            o->timer++;
            fz_cells(SX(o->x), SY(o->y), o->timer < 20 ? fzs_legs0 : fzs_legs2,
                     o->timer < 20 ? FZS_LEGS0_N : FZS_LEGS2_N, 1, 0);
        }
        break;
    case EG_ESCAPE: {                           /* `BossFinal_Eggman_Escape`: one hit left */
        uint8_t esc = (uint8_t)o->spawn_slot;
        fz_speed(o);
        if (o->hp && !g_sonic.dead && pr_box(o->x, o->y, 24, 24)) {
            if (g_sonic.anim == ANI_ROLL || g_sonic.rolling) {
                o->hp = 0;                      /* beaten: after 30 frames he sinks slowly, exploding */
                esc = 30;
                hw_play_sfx(SFX_HITBOSS);
                g_sonic.xsp = -g_sonic.xsp;
                g_sonic.ysp = -g_sonic.ysp;
            } else {
                sonic_hurt_or_kill(0);
            }
        }
        if (esc && --esc == 0 && !o->hp) o->vy = 0x60;
        o->spawn_slot = esc;
        if (g_sonic.x >= BEND + 0x90) {         /* Sonic stops at the edge and watches */
            g_sonic.lock_ctrl = 1;
            g_sonic.gsp = g_sonic.xsp = 0;
            if (o->vy < 0) g_sonic.anim = ANI_LOOKUP;
        }
        if (g_sonic.x >= BEND + 0xE0) {
            g_sonic.x = BEND + 0xE0;
            g_sonic.x_sub = (int32_t)g_sonic.x << 8;
        }
        egg_scroll_solid(o);
        if (o->hp || (g_frame_counter & 2)) eggman_draw(SX(o->x), SY(o->y), 1);
        if (!o->hp) egg_explosions(o);
        if (o->x >= BEND + 0x200 && SX(o->x) > 168) g_next_mode = GM_ENDING;
        break;
    }
    }
    return 1;
}
