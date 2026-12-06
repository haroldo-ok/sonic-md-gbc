#pragma bank 123
#define ZP_WANT_COMMON
#include "zp_common.h"
#include "zp_mz.h"
#include "zp_syz.h"
#include "zp_slz.h"
#include "zp_lz.h"
#include "zp_sbz.h"

/* =============================================================================================== */
/* MARBLE ZONE                                                                                      */
/* =============================================================================================== */

/* 0x46 Bricks: static / wobble (ceiling) / fall when Sonic is near / slow wobble on lava (`46 MZ Bricks.asm`). */
/* 0x31 Chained stompers (`31 MZ Chained Stompers.asm`): vx = extension (8.8), vy = speed, hp = rising, timer = delay. */
static void mz_stomper(ActiveObj *o) {
    static const uint16_t k_len[7] = { 0x7000, 0xA000, 0x5000, 0x7800, 0x3800, 0x5800, 0xB800 };
    uint8_t t, big, up;
    uint16_t cur, mx;
    int16_t by, sx, sy, hw;
    uint8_t k;

    if (o->state == 0) {
        o->state = 1;
        o->hp = 0;
        o->timer = 0;
        o->vy = 0;
        o->vx = ((o->subtype & 0x0FU) == 0 || (o->subtype & 0x80U)) ? (int16_t)k_len[0] : 0;
    }
    t = (uint8_t)(o->subtype & 0x0FU);
    /* subtype upper digit: 0 = wide block + spikes, 1 = medium block + spikes, 2 = small spikeless block */
    up = (uint8_t)((o->subtype >> 4) & 7U);
    big = (uint8_t)(up != 2U);
    hw = (up == 0U) ? 56 : (up == 1U) ? 48 : 16;   /* `CStom_Var2` half widths */
    mx = k_len[t > 6 ? 0 : t];
    cur = (uint16_t)o->vx;

    if (o->subtype & 0x80U) {
        /* switch controlled: rise while the switch is pressed, else fall */
        if (g_button_state & 1U) {
            uint8_t blk = 0, j;
            for (j = 0; j < MAX_ACTIVE_OBJS; j++)
                if (g_objs[j].active && g_objs[j].id == 0x33 && g_objs[j].base_y == 1) blk = 1;
            if (blk && (cur >> 8) <= 0x10U) {
                o->vy = 0;
            } else if (cur) {
                cur = (cur > 0x80U) ? (uint16_t)(cur - 0x80U) : 0;
                if (!(g_frame_counter & 15U)) hw_play_sfx(SFX_CHAIN);
            }
            o->vy = 0;
        } else if (cur != mx) {
            uint16_t spd = (uint16_t)o->vy;
            o->vy += 0x70;
            cur += spd;
            if (cur >= mx || cur < spd) {
                cur = mx;
                o->vy = 0;
                hw_play_sfx(SFX_CHAINSTOMP);
            }
        }
    } else {
        if ((t == 3 || t == 5) && o->hp == 0 && o->vy == 0 && cur == 0) {
            int16_t dx = g_sonic.x - o->x;
            if (dx < 0) dx = -dx;
            if (dx < 0x90) o->subtype = (uint8_t)((o->subtype & 0xF0U) | (uint8_t)(t + 1U));
        } else if (t != 3 && t != 5) {
            if (o->hp) {
                if (o->timer) {
                    o->timer--;
                } else {
                    cur = (cur > 0x80U) ? (uint16_t)(cur - 0x80U) : 0;
                    if (cur == 0) o->hp = 0;
                    else if (!(g_frame_counter & 15U)) hw_play_sfx(SFX_CHAIN);
                }
            } else {
                uint16_t spd = (uint16_t)o->vy;
                o->vy += 0x70;
                cur += spd;
                if (cur >= mx) {
                    cur = mx;
                    o->vy = 0;
                    o->hp = 1;
                    o->timer = 60;
                    hw_play_sfx(SFX_CHAINSTOMP);
                }
            }
        }
    }
    o->vx = (int16_t)cur;
    by = o->base_y + (int16_t)(cur >> 8);
    {
        int16_t sy0 = o->y;
        o->y = by;
        pr_solid(o, hw + 11, 12, hw);
        if (g_stand_obj == o && (cur >> 8) < 0x10) sonic_hurt_or_kill(1);
        if (big) zp_hurt(o, 56, 12);
        o->y = sy0;
    }
    sx = ZP_SX(o);
    sy = ((by + (o->y - o->base_y) * 0) - g_cam_y) >> 1;
    /* chain from the ceiling to the block */
    for (k = 0; k < 6; k++) {
        int16_t cy = (int16_t)((o->base_y - 36) + ((int16_t)k << 5));
        if (cy > by - 20) break;
        pr_cells(sx, (cy - g_cam_y) >> 1, zp_mz_stchn, ZP_MZ_STCHN_N, 0);
    }
    if (up == 0U) pr_cells(sx, sy, zp_mz_stblk, ZP_MZ_STBLK_N, 0);
    else if (up == 1U) pr_cells(sx, sy, zp_mz_stblkmed, ZP_MZ_STBLKMED_N, 0);
    else pr_cells(sx, sy, zp_mz_stblksml, ZP_MZ_STBLKSML_N, 0);
    if (big) pr_cells(sx, sy + 14, zp_mz_stspk, ZP_MZ_STSPK_N, 0);
}


/* `PushB_SpawnLavaGeysers`: hard-coded lava jets spawned by the block as it crosses the lava in MZ2 (moving left) and
   MZ3 (moving right). Each jet is a 0x4C geyser maker placed 32 px ahead of the block, 16 px lower. */
static void mz_block_lava_geysers(ActiveObj *o) {
    /* MZ2 block moves left (triggers 0DD0/0CC0/0BA0, jet 32 px left); MZ3 block moves right (0560/05C0, 32 px right) */
    static const uint16_t k_trig[5] = { 0x0DD0, 0x0CC0, 0x0BA0, 0x0560, 0x05C0 };
    uint8_t k, lo = 0, hi = 0, slot = 0xFF, ev = 0xFF;
    int16_t d2, far = -1, dx;
    ActiveObj *n;
    if (g_cur_act == 4) { lo = 0; hi = 3; d2 = -32; }
    else if (g_cur_act == 5) { lo = 3; hi = 5; d2 = 32; }
    else return;
    for (k = lo; k < hi && o->x != (int16_t)k_trig[k]; k++) ;
    if (k == hi) return;
    /* Object slots are scarce (24): take a free one, else reclaim the object farthest from the camera */
    for (k = 0; k < MAX_ACTIVE_OBJS; k++) {
        n = &g_objs[k];
        if (!n->active) { slot = k; break; }
        if (n->id == 0x33 || n->id == 0x0D || n->state == 99) continue;
        dx = (int16_t)(n->x - g_cam_x - 160);
        if (dx < 0) dx = -dx;
        if (dx > far) { far = dx; ev = k; }
    }
    if (slot == 0xFF) slot = ev;
    if (slot == 0xFF) return;
    n = &g_objs[slot];
    memset(n, 0, sizeof(*n));
    n->active = 1;
    n->id = 0x4C;
    n->spawn_slot = 0xFF;
    n->x = o->x + d2;
    n->y = o->y + 16;
    n->state = 1;                 /* fire on the next frame: the block that triggered it is still in reach */
    n->timer = 1;
}

/* 0x33 Pushable block (`33 MZ Pushable Blocks.asm`): pushed 1 px/frame, falls off ledges, floats over lava.
   States: 1 = normal (pushable/falling), 3 = floating on lava (drifts 0.5 px/frame, vx = direction),
   2 = sinking in lava (vx = frame counter). vx doubles as the carried push direction while in state 1. */
static void mz_push(ActiveObj *o) {
    uint8_t ang;
    int16_t d, dir;
    int16_t hw = o->subtype ? 64 : 16;
    int16_t old_x = o->x;
    uint8_t was = (g_stand_obj == o);
    if (o->state == 0) {
        o->state = 1;
        o->vy = 0;
        o->timer = 0;
        o->vx = 0;
    }
    if (o->state == 2) {                       /* sinking in lava */
        o->y++;
        if (++o->vx > 160) {
            o->active = 0;
            pr_taken(o);
            if (g_stand_obj == o) g_stand_obj = 0;
            return;
        }
    } else if (o->state == 4) {                /* shot up by a lava geyser (`PushB_OnLava`): falls back under gravity */
        zp_fall(o, 0x18);
        if (o->vy >= 0) {
            d = zp_floor(o, 16);
            if (d < 0) {
                o->y += d;
                o->vy = 0;
                o->timer = 0;
                if (zp_is_lava(o->x, o->y + 16)) {   /* `PushB_OnLava`: still drifting -> float on, else sink */
                    o->state = o->vx ? 3 : 2;
                } else {
                    o->vx = 0;
                    o->state = 1;
                }
            }
        }
    } else if (o->state == 3) {                /* floating on lava: moves at 0.5 px/frame until it hits a wall */
        dir = o->vx;
        o->timer ^= 1;
        if (o->timer) {
            d = hw_rwall_distance(dir > 0 ? o->x + hw : o->x - hw - 1, o->y, &ang);
            if (d < 0) {
                o->state = 2;                  /* stopped: start sinking */
                o->vx = 0;
                o->timer = 0;
            } else {
                o->x += dir;
                mz_block_lava_geysers(o);     /* `PushB_SpawnLavaGeysers` */
            }
        }
    } else if (o->base_y == 1 || (g_cur_act == 3 && o->x >= 0xA20 && o->x < 0xAA1 && o->state == 1)) {
        /* Hard-coded MZ1 case in `33 MZ, LZ Pushable Blocks.asm`: the block rides on the spiked stomper's top */
        uint8_t k;
        o->base_y = 0;
        for (k = 0; k < MAX_ACTIVE_OBJS; k++) {
            ActiveObj *s = &g_objs[k];
            if (s->active && s->id == 0x31 && (s->subtype & 0x80U) && o->x >= 0xA20 && o->x < 0xAA1) {
                o->y = s->base_y + (int16_t)((uint16_t)s->vx >> 8) - 0x1C;
                o->vy = 0;
                o->base_y = 1;
                break;
            }
        }
        if (o->base_y == 0) goto fall;
    } else {
fall:
        d = zp_floor(o, 16);
        if (d > 0 || o->vy) {
            if (o->vx) o->x += o->vx;          /* keep horizontal momentum when pushed off a ledge */
            zp_fall(o, 0x18);
            d = zp_floor(o, 16);
            if (d < 0) {
                o->y += d;
                o->vy = 0;
                o->timer = 0;
                if (zp_is_lava(o->x, o->y + 16)) {
                    /* Landed on lava: float if still moving (`PushB_OnLava`), otherwise sink */
                    if (o->vx) o->state = 3;
                    else o->state = 2;
                } else {
                    o->vx = 0;
                }
            }
        }
    }
    /* `MvSonicOnPtfm`: Sonic rides the block's horizontal motion (lava drift, falling off ledges, etc.) */
    if (was && g_stand_obj == o) pr_move_x(o->x - old_x);
    {
        uint8_t push = pr_solid(o, (o->subtype ? 64 : 16) + 11, 16, o->subtype ? 64 : 16);
        if (push && o->state == 1 && o->vy == 0) {
            dir = (g_sonic.x < o->x) ? 1 : -1;
            d = hw_rwall_distance(o->x + (dir > 0 ? hw : -hw - 1), o->y, &ang);
            if (d >= 0) {
                o->x += dir;
                o->vx = dir;
                if (!(g_frame_counter & 15U)) hw_play_sfx(SFX_PUSH);
            }
        }
    }
    {
        int16_t sx = ZP_SX(o), sy = ZP_SY(o);
        uint8_t k, nb = (uint8_t)(o->subtype ? 4 : 1);
        for (k = 0; k < nb; k++)
            pr_cells(sx + ((int16_t)k << 4) - ((int16_t)(nb - 1U) << 3), sy, zp_mz_push, ZP_MZ_PUSH_N, 0);
    }
}


/* 0x4C Lava geyser maker: a column of lava shoots up, then falls back (`4C, 4D MZ Lava Geyser and Maker.asm`).
   vx = height (px), vy = velocity (8.8), timer = cooldown. */
static void mz_geyser(ActiveObj *o) {
    int16_t sx, sy, h, k;
    if (o->state == 0) {
        o->state = 1;
        o->timer = 120;                           /* `GMake_Main`: 2 s between jets */
        o->vx = 0;
        o->vy = 0;
    }
    if (o->state == 1) {
        if (--o->timer == 0) {
            /* `GMake_Wait`: fire only while Sonic is within $170 above the maker, else re-arm */
            if (g_sonic.y >= o->y || g_sonic.y < o->y - 0x170) {
                o->timer = 120;
                return;
            }
            o->state = 2;
            o->vy = -0x500;
            hw_play_sfx(SFX_BURN);
            /* the jet lifts any pushable block resting over it (`PushB_OnLava` shot-up branch) */
            for (k = 0; k < MAX_ACTIVE_OBJS; k++) {
                ActiveObj *b = &g_objs[k];
                int16_t hw, ddx;
                if (!b->active || b->id != 0x33 || (b->state != 1 && b->state != 3) || b->base_y == 1) continue;
                hw = b->subtype ? 64 : 16;
                ddx = b->x - o->x;
                if (ddx < 0) ddx = -ddx;
                if (ddx < hw + 40 && b->y >= o->y - 32 && b->y <= o->y + 16) {
                    b->state = 4;
                    b->vy = -0x500;
                    b->timer = 0;
                }
            }
        }
    } else {
        int16_t dh = -(int16_t)(o->vy >> 8);
        o->vx += dh;
        o->vy += 0x18;
        if (o->vx < 0 || (o->vy > 0 && o->vx <= 0)) {
            o->vx = 0;
            o->state = 1;
            o->timer = 90;
        }
    }
    h = o->vx;
    sx = ZP_SX(o);
    sy = ZP_SY(o);
    if (h > 0) {
        for (k = 0; k < (h >> 4); k++)
            pr_cells(sx - 8, sy - 8 - (k << 3), zp_mz_gycol, ZP_MZ_GYCOL_N, 0);
        pr_cells(sx, sy - (h >> 1) - 8, zp_mz_gyhead, ZP_MZ_GYHEAD_N, 0);
        if (!g_sonic.dead && g_sonic.x > o->x - 20 && g_sonic.x < o->x + 20 &&
            g_sonic.y < o->y + 8 && g_sonic.y > o->y - h - 14) sonic_hurt_or_kill(0);
    }
}

/* 0x54 Invisible lava tag: a hurt box sized by the subtype (`54 MZ Invisible Lava Tag.asm`). */
static void mz_lavatag(ActiveObj *o) {
    static const uint8_t k_w[3] = { 32, 64, 128 };
    uint8_t s = (uint8_t)(o->subtype & 0x0FU);
    if (s > 2) s = 0;
    zp_hurt(o, k_w[s], 32);
}


/* 0x4E Lava wall (`4E MZ Wall of Lava.asm`): starts creeping at 1.5 px/frame when Sonic is near, hurts on touch. */
static void mz_lavawall(ActiveObj *o) {
    int16_t sx, sy;
    uint8_t r, c;
    if (o->state == 0) {
        o->state = 1;
        o->vx = 0;
        o->timer = 0;
    }
    if (o->state == 1) {
        int16_t dx = g_sonic.x - o->x, dy = g_sonic.y - o->y;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx < 192 && dy < 96) o->state = 2;
    } else if (o->x < 0x6A0) {
        uint16_t s = (uint16_t)o->timer + 0x80U;
        o->x += 1 + (int16_t)(s >> 8);
        o->timer = (uint8_t)s;
    }
    zp_hurt(o, 40, 48);
    sx = ZP_SX(o);
    sy = ZP_SY(o);
    for (r = 0; r < 6; r++)
        for (c = 0; c < 4; c++)
            pr_cells(sx - 32 + ((int16_t)c << 4), sy - 24 + ((int16_t)r << 3), zp_mz_gycol, ZP_MZ_GYCOL_N, 0);
}

/* 0x30 Glass pillar (`30 MZ Large Green Glass Blocks.asm`): 64 px wide, 144 px tall for subtypes 0..2 and 112 px for
   the rest (`Glass_Main`), with its caps at both ends. Types: 0 static, 1/2 wobble (+$12), 3 pushed down by Sonic
   landing, 4 moved by switch. Drawn whole around the object's centre like the original (only the two edge cell
   columns: the thin middle lines would double the sprites), solid over its full height. */
static void mz_glass(ActiveObj *o) {
    uint8_t t = (uint8_t)(o->subtype & 7U);
    uint8_t tall = (uint8_t)(o->subtype < 3U);
    int16_t d = 0;

    /* `Glass_Types` / `Glass_UpdateY`: y = origin - d. hp = `glass_distanceY` (144 at start), state bit 7 = set up,
       bit 0 = Sonic on it, bit 1 = touched once, bit 2 = switch seen, bit 6 = stomped and moving down,
       vx = pixels left of this stomp, timer = delay before it moves. */
    if (!(o->state & 0x80U)) {
        o->state = 0x80U;
        o->hp = 144;
    }
    if (t == 1) {                                   /* rises up to 64 px with oscillator $12 */
        d = (int16_t)OSC_HI(0x12);
    } else if (t == 2) {                            /* the same, opposite phase */
        d = 64 - (int16_t)OSC_HI(0x12);
    } else if (t == 3) {                            /* sinks 16 px per landing after the first, the 6th time 64 */
        if (g_stand_obj == o) {
            if (!(o->state & 0x41U)) {
                o->state |= 1U;
                if (o->state & 2U) {
                    o->state |= 0x40U;
                    o->vx = (o->hp == 64) ? 64 : 16;
                    o->timer = 10;
                } else {
                    o->state |= 2U;
                }
            }
        } else {
            o->state &= (uint8_t)~1U;
        }
        if ((o->state & 0x40U) && (o->timer == 0 || --o->timer == 0)) {
            if (o->hp == 0 || --o->vx == 0) o->state &= (uint8_t)~0x40U;
            if (o->hp) o->hp--;
        }
        d = o->hp;
    } else if (t == 4) {                            /* starts 144 px up, comes down 2 px a frame after its switch */
        if (!(o->state & 4U) && (g_button_state & (uint8_t)(1U << ((o->subtype >> 4) & 7U)))) o->state |= 4U;
        if ((o->state & 4U) && o->hp) o->hp -= 2;
        d = o->hp;
    }
    o->y = o->base_y - d;
    pr_solid(o, 32 + 11, tall ? 72 : 56, 32);
    if (tall) pr_cells(ZP_SX(o), ZP_SY(o), zp_mz_gltall, ZP_MZ_GLTALL_N, 0);
    else pr_cells(ZP_SX(o), ZP_SY(o), zp_mz_glshort, ZP_MZ_GLSHORT_N, 0);
}

/* ------------------------------------------------------------------------------------------------ */
extern uint8_t zp_mz2_object(ActiveObj *o) BANKED;
static uint8_t zp_marble(ActiveObj *o) {
    switch (o->id) {
    case 0x2F: case 0x46: case 0x51: return zp_mz2_object(o);
    case 0x30: mz_glass(o); return 1;
    case 0x31: mz_stomper(o); return 1;
    case 0x33: mz_push(o); return 1;
    case 0x4C: mz_geyser(o); return 1;
    case 0x4E: mz_lavawall(o); return 1;
    case 0x52: zp_mblock(o, zp_mz_mblk, ZP_MZ_MBLK_N, 0); return 1;
    case 0x54: mz_lavatag(o); return 1;
    default: return 0;
    }
}



extern uint8_t zp_syz_slz_object(ActiveObj *o) BANKED;
extern uint8_t zp_lz_sbz_object(ActiveObj *o) BANKED;
extern uint8_t zp_swing_object(ActiveObj *o) BANKED;

/* Entry point called by `objects.c` for the non-GHZ zones (bank 123): returns 1 when the object was handled. */
uint8_t zp_object(ActiveObj *o) BANKED {
    uint8_t v = g_ram_act.vset_idx;
    switch (o->id) {                                         /* objects shared by several zones live here */
    case 0x13:
        if (v == 3) zp_fireball(o, zp_slz_fire0, ZP_SLZ_FIRE0_N, zp_slz_fireh, ZP_SLZ_FIREH_N);
        else zp_fireball(o, zp_mz_fire0, ZP_MZ_FIRE0_N, zp_mz_fireh, ZP_MZ_FIREH_N);
        return 1;
    case 0x32:
        if (v == 4) zp_button(o, zp_syz_but0, zp_syz_but1, ZP_SYZ_BUT0_N);
        else if (v == 1 || v == 7) zp_button(o, zp_lz_but0, zp_lz_but1, ZP_LZ_BUT0_N);
        else if (v == 5 || v == 6) zp_button(o, zp_sbz_but0, zp_sbz_but1, ZP_SBZ_BUT0_N);
        else zp_button(o, zp_mz_but0, zp_mz_but1, ZP_MZ_BUT0_N);
        return 1;
    case 0x71:
        zp_barrier(o);
        return 1;
    case 0x15:
        if (v == 2) return zp_swing_object(o);       /* MZ swinging platform: `src/zp_swing.c` (bank 124) */
        return 0;
    case 0x53:
        if (v == 3) zp_cflo(o, zp_slz_cflo, ZP_SLZ_CFLO_N);
        else if (v >= 5) return zp_lz_sbz_object(o);
        else return 0;
        return 1;
    case 0x52:
        if (v == 5 || v == 6) return zp_lz_sbz_object(o);
        if (v == 1 || v == 7) {
            if ((o->subtype & 0x0FU) == 7 && !(g_button_state & 4U)) return 1;
            zp_mblock(o, zp_lz_raft, ZP_LZ_RAFT_N, 7);
            return 1;
        }
        break;
    default:
        break;
    }
    if (v == 2) return zp_marble(o);
    if (v == 1 || v >= 5) return zp_lz_sbz_object(o);
    return zp_syz_slz_object(o);
}
