#pragma bank 4
/* Dr. Eggman's ship for the act 3 bosses (and the ending / Try Again screens): drawing and the arena movement.
 *
 * Art: `tools/boss_art.py` (ship + face at true half scale, 28x28, cells in ZSPR_BOSS). The old art was squeezed to
 * a third of the size. The art faces left; `flip` mirrors it.
 *
 * Movement follows the disassembly's arena constants (`boss_*_x/y` in `_Constants.asm`) instead of an invented
 * figure-8 that spawned 52 px above wherever Sonic stood and crossed the arena at up to 3 px/frame:
 *   GHZ  spawns at (x+$100, y-$80) above the screen, comes down to y+$38 and patrols x+$60..x+$E0 at 1 px/frame
 *   MZ   spawns at (x+$1F0, y+$1C), glides left to x+$110 and patrols x+$30..x+$110 at 1 px/frame
 *   SLZ  spawns at (x+$188, y+$18), glides left to x+$120 and patrols x+$28..x+$120 at 2 px/frame ($200)
 *   SYZ  spawns at (x+$1B0, y+$E) and hovers at y+$E (its tracking / dive stays in bosses_and_gimmicks.c)
 * pausing a second at each end and bobbing +-4 px (`CalcSine >> 6`, counter +2 a frame). LZ keeps its own code.
 *
 * Patrol state lives in the boss object: state 0 = entering, 1 = patrolling, 2 = pausing (values stay below the
 * 0x70.. defeated states); vx = signed speed in px/frame; vy = pause counter. `timer` is the hit flash. */
#include "engine.h"
#include "eggman_cells.h"

typedef struct { int16_t bx, by, sx, sy, hy, left, right; int8_t speed; } BossArena;

/* act 2 GHZ3, 5 MZ3, 8 SYZ3, 14 SLZ3 (`boss_*_x`, `boss_*_y` and the offsets used by each boss object) */
static const BossArena k_arenas[4] = {
    { 0x2960, 0x300, 0x100, -0x80, 0x38, 0x60, 0xE0, 1 },
    { 0x1800, 0x210, 0x1F0, 0x1C, 0x1C, 0x30, 0x110, 1 },
    { 0x2C00, 0x4CC, 0x1B0, 0x0E, 0x0E, 0x08, 0x138, 1 },
    { 0x2000, 0x210, 0x188, 0x18, 0x18, 0x08, 0x138, 2 },
};

/* MZ3 / SLZ3 boss state (see mz_boss, slz_boss) */
static uint8_t s_slz_wait = 0;
static uint8_t s_mz_yfrac = 0;
static uint8_t s_mz_wait = 0;
static uint8_t s_mz_lava = 64;

static const BossArena *arena(void) {
    if (g_cur_act == 2) return &k_arenas[0];
    if (g_cur_act == 5) return &k_arenas[1];
    if (g_cur_act == 8) return &k_arenas[2];
    if (g_cur_act == 14) return &k_arenas[3];
    return 0;
}

BANKREF(eggman_draw)
void eggman_draw(int16_t sx, int16_t sy, uint8_t flip) BANKED {
    const PropCell *c = eggman_cells;
    uint8_t n = EGGMAN_CELLS_N;
    if (sx < -24 || sx > 184 || sy < -24 || sy > 168) return;
    while (n--) {
        if (flip) hw_put_sprite8(sx - c->dx - 8, sy + c->dy, c->tile, (uint8_t)(c->attr ^ 0x20));
        else hw_put_sprite8(sx + c->dx, sy + c->dy, c->tile, c->attr);
        c++;
    }
}

/* Spawn point for the boss object; returns 0 when the act has no table (LZ / FZ keep their own placement). */
BANKREF(eggman_spawn)
uint8_t eggman_spawn(ActiveObj *o) BANKED {
    const BossArena *a = arena();
    if (!a) return 0;
    o->x = a->bx + a->sx;
    o->y = a->by + a->sy;
    o->base_x = o->x;
    o->base_y = a->by + a->hy;
    o->vx = -a->speed;
    o->vy = 0;
    o->state = 0;
    o->subtype = 0;                               /* MZ: bit 7 = facing right */
    s_mz_lava = 64;
    s_slz_wait = 0;
    s_mz_yfrac = 0;
    return 1;
}

/* MZ3 (`73 Boss - MZ Main`): enter, then swoop / rise / drop fire, with lava balls from the pool. */
#define MZ_SWOOP 3
#define MZ_RISE  4
#define MZ_WAIT  5

static void mz_vmove(ActiveObj *o) {
    uint16_t f = (uint16_t)s_mz_yfrac + (uint8_t)o->vy;
    o->y += (int16_t)(o->vy >> 8) + (int16_t)(f >> 8);
    s_mz_yfrac = (uint8_t)f;
}

static void mz_boss(ActiveObj *o, const BossArena *a) {
    int16_t hover = a->by + a->hy;
    if (o->state == 0) {                          /* `BMZ_ShipStart`: left at $100 with a sine bob */
        o->vy = hw_sin((uint8_t)(g_frame_counter << 1)) >> 2;
        mz_vmove(o);
        if (--o->base_x <= a->bx + 0x110) {
            o->base_x = a->bx + 0x110;
            o->state = MZ_SWOOP;
            o->vx = 0;
        }
        o->x = o->base_x;
        return;
    }
    /* `BossMarble_MakeLava`: a lava ball leaps from a random point of the pool every 64..95 frames */
    if (--s_mz_lava == 0) {
        uint8_t r = (uint8_t)(g_frame_counter * 37U + (uint8_t)g_sonic.x);
        spawn_enemy_projectile(a->bx + 0x78 + (int16_t)(r % 0x50U), a->by + 0xD8, 0, -0x700, PROJ_ARC);
        s_mz_lava = (uint8_t)(0x40 + (r & 0x1F));
    }
    if (o->state == MZ_SWOOP) {                   /* `BMZ_ChgDir`: a U-shaped swoop across the lava */
        if (o->vx == 0) {
            if (o->y != hover) {
                o->vy = (o->y < hover) ? 0x40 : -0x40;
                mz_vmove(o);
                if ((o->vy > 0 && o->y >= hover) || (o->vy < 0 && o->y <= hover)) o->y = hover;
                return;
            }
            o->vx = (o->subtype & 0x80) ? 2 : -2;
            o->vy = 0x100;
        }
        o->base_x += o->vx;
        mz_vmove(o);
        o->vy -= 4;
        if ((o->vx > 0 && o->base_x >= a->bx + 0x110) || (o->vx < 0 && o->base_x <= a->bx + 0x30)) {
            o->base_x = (o->vx > 0) ? a->bx + 0x110 : a->bx + 0x30;
            o->vy = (o->y >= hover) ? -0x180 : 0x180;
            o->state = MZ_RISE;
        }
    } else if (o->state == MZ_RISE) {             /* `BMZ_DropFire`: back to the hover height, turn, drop fire */
        mz_vmove(o);
        if ((o->vy < 0 && o->y <= hover) || (o->vy > 0 && o->y >= hover)) {
            o->y = hover;
            o->vy = 0;
            o->subtype ^= 0x80;                   /* `bchg #status_xflip_bit`: face the other way */
            spawn_enemy_projectile(o->base_x, o->y + 0x18, 0, 1, PROJ_BOSSFIRE);
            hw_play_sfx(SFX_FIREBALL);
            s_mz_wait = 80;
            o->state = MZ_WAIT;
        }
    } else if (o->state == MZ_WAIT) {
        if (--s_mz_wait == 0) {
            o->state = MZ_SWOOP;
            o->vx = 0;
        }
    }
    o->x = o->base_x;
}

/* SLZ3 (`7A Boss - SLZ Main`): patrol x+8..x+$138 at $200 without pausing; on passing over a seesaw end ($28 from
   its centre, ahead of the ship) whose seesaw has no ball and is not carrying Sonic, hover 40 frames and drop a spike
   ball onto that end (`BSLZ_MakeBall`). The ball then lives in the seesaw object (zp_syz_slz.c): bit 7 of its state
   = has a ball, bits 5-6 = 3 for a dropped ball (no horizontal drift), base_y = ball dx (8.8), timer = ball dy. */
static void slz_drop(ActiveObj *o) {
    uint8_t i;
    for (i = 0; i < MAX_ACTIVE_OBJS; i++) {
        ActiveObj *s = &g_objs[i];
        int16_t tx, d, dy;
        if (!s->active || s->id != 0x5E || s->subtype == 0 || (s->state & 0x80) || g_stand_obj == s) continue;
        tx = s->x + ((o->vx > 0) ? 0x28 : -0x28);
        d = o->x - tx;
        if (d < -1 || d > 1) continue;
        dy = o->y + 0x20 - s->y;
        s->base_y = (int16_t)((o->x - s->x) << 8);
        s->vx = dy;                               /* ball dy while it falls (seesaw keeps it in vx in flight) */
        s->vy = 0;
        s->hp = 0;
        s->state = (uint8_t)((s->state & 0x03U) | 0x80U | 0x10U | 0x60U | ((o->x < s->x) ? 0x08U : 0U));
        s_slz_wait = 40;
        return;
    }
}

static void slz_boss(ActiveObj *o, const BossArena *a) {
    int16_t bob = hw_sin((uint8_t)(g_frame_counter << 1)) >> 6;
    if (o->state == 0) {                          /* `BSLZ_ShipStart` */
        if (--o->base_x <= a->bx + 0x120) {
            o->state = 1;
            o->vx = -2;
        }
    } else if (s_slz_wait) {
        s_slz_wait--;                             /* hovering over the seesaw it just loaded */
    } else {
        o->base_x += o->vx;
        if (o->base_x <= a->bx + a->left) { o->base_x = a->bx + a->left; o->vx = 2; }
        else if (o->base_x >= a->bx + a->right) { o->base_x = a->bx + a->right; o->vx = -2; }
        o->x = o->base_x;
        slz_drop(o);
    }
    o->x = o->base_x;
    o->y = o->base_y + bob;
}

/* One frame of arena movement (GHZ / MZ / SLZ patrol; SYZ only the entry). Returns 0 if the act is not covered. */
BANKREF(eggman_move)
uint8_t eggman_move(ActiveObj *o) BANKED {
    const BossArena *a = arena();
    int16_t right, left, bob;
    if (!a) return 0;
    right = a->bx + a->right;
    left = a->bx + a->left;
    bob = hw_sin((uint8_t)(g_frame_counter << 1)) >> 6;
    if (o->base_x < a->bx - 0x80 || o->base_x > a->bx + 0x280) {
        /* a boss placed away from its arena (tests, debug placement): hover where it is */
        o->x = o->base_x;
        o->y = o->base_y + bob;
        return 1;
    }

    if (g_cur_act == 5) {
        mz_boss(o, a);
        return 1;
    }
    if (g_cur_act == 14) {
        slz_boss(o, a);
        return 1;
    }
    if (o->state == 0) {
        /* entering: down to the hover height, then across to the right end of the patrol */
        if (o->base_x > right) o->base_x--;
        if (o->y < o->base_y) {
            o->y++;
        } else if (o->base_x <= right) {
            o->state = 1;
            o->vx = -a->speed;
        }
        if (o->y >= o->base_y) o->y = o->base_y + bob;
        o->x = o->base_x;
        return 1;
    }
    if (g_cur_act == 8) {                       /* SYZ: hover height only, its own tracking moves it */
        return 1;
    }
    if (o->state == 2) {
        if (--o->vy <= 0) o->state = 1;
    } else {
        o->base_x += o->vx;
        if (o->base_x <= left) { o->base_x = left; o->vx = a->speed; o->state = 2; o->vy = 60; }
        else if (o->base_x >= right) { o->base_x = right; o->vx = -a->speed; o->state = 2; o->vy = 60; }
    }
    o->x = o->base_x;
    o->y = o->base_y + bob;
    return 1;
}
