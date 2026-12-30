#pragma bank 120
/* `26, 2E Monitors and Power-Ups.asm`: the unbroken monitor (`Mon_Solid`, `Mon_SolidSides`, `React_Monitor`), and the
   stage rings that cannot be drawn on the background. */
#include "props_common.h"

static const uint8_t s_mon_tile[8] = { 0, 16, 16, 4, 8, 12, 0, 12 };    /* +SPR_TILE_MONITOR, by subtype */
static const uint8_t s_mon_pal[8] = { 2, 1, 0, 1, 4, 2, 2, 2 };

/* Returns 1 when Sonic breaks it (the caller starts the explosion and the power-up).
   o->state: 0 on the ground, 4 falling (bumped from below; vy = speed, base_y keeps the spawn position) */
uint8_t monitor_step(ActiveObj *o, int16_t sx, int16_t sy, uint8_t spinning) BANKED {
    int16_t dx = g_sonic.x - o->x, dy = g_sonic.y - o->y, h = pr_h(), d;
    uint8_t sub = o->subtype & 0x0F;

    if (!g_sonic.dead && !g_debug_active) {
        /* `ReactToItem`: Sonic's box 8 x (height - 3) against 16 x 16 */
        if (dx > -24 && dx < 24 && dy > -(13 + h) && dy < 13 + h) {
            if (g_sonic.ysp < 0 && !g_sonic.on_ground) {
                if (dy >= 16) {                             /* bumped from below: it hops up, then falls */
                    g_sonic.ysp = -g_sonic.ysp;
                    o->vy = -0x180;
                    if (o->state == 0) o->state = 4;
                }
            } else if (spinning) {
                g_sonic.ysp = -g_sonic.ysp;
                if (g_stand_obj == o) g_stand_obj = 0;
                return 1;
            }
        }
        if (g_stand_obj == o) {
            /* `ExitPlatform` / `MvSonicOnPtfm` */
            if (g_sonic.ysp < 0 || dx < -26 || dx >= 26) g_stand_obj = 0;
            else pr_set_y(o->y - 16 - h);
        } else if (o->state == 0 && dx >= -26 && dx <= 26 && (g_sonic.ysp < 0 || !spinning)) {
            /* `Mon_SolidSides`: 26 px to each side, 15 + Sonic's height up and down */
            d = dy + 15 + h;
            if (d >= 0 && d < ((15 + h) << 1)) {
                if (d < 16 && dx >= -19 && dx < 19) {
                    if (g_sonic.ysp >= 0) pr_land(o, o->y - 16 - h);
                } else {
                    d = dx >= 0 ? dx - 26 : dx + 26;        /* how far he is inside, from the nearer side */
                    if (d) {
                        if (d < 0 ? (g_sonic.xsp < 0) : (g_sonic.xsp >= 0)) {
                            g_sonic.xsp = 0;
                            g_sonic.gsp = 0;
                        }
                        pr_move_x(-d);
                    }
                    if (g_sonic.on_ground && (g_joy & (dx < 0 ? J_RIGHT : J_LEFT))) g_sonic.anim = ANI_PUSH;
                }
            }
        }
    }
    if (o->state == 4) {
        uint8_t ang = 0;
        o->vy += 0x38;
        o->y += (int16_t)(o->vy >> 8);
        if (o->vy >= 0) {
            d = hw_floor_distance(o->x, o->y + 14, &ang);
            if (d < 0) {
                o->y += d;
                o->vy = 0;
                o->state = 0;
            }
        }
        sy = (o->y - g_cam_y) >> 1;
    }
    hw_put_sprite16(sx, sy, SPR_TILE_MONITOR + s_mon_tile[sub & 7], s_mon_pal[sub & 7]);
    return 0;
}

/* A stage ring is drawn on the background where the four map cells it touches are empty (o->state 1). In front of
   scenery that is impossible: such rings used to be collectable but invisible, or cut in half. They are sprites
   (state 2), and so is a ring whose cells have not been looked at yet (state 0). Returns 1 for a background ring. */
uint8_t ring_sprite_step(ActiveObj *o) BANKED {
    int16_t dx = o->x - g_cam_x, dy = o->y - g_cam_y;
    /* only well inside the streamed part of the map: cells near its edge may not have been written yet */
    if (o->state == 0 && dx >= 16 && dx <= 300 && dy >= 16 && dy <= 256) {
        uint8_t c = (uint8_t)((uint16_t)o->x >> 4), r = (uint8_t)((uint16_t)o->y >> 4), i, t, hit = 0;
        VBK_REG = 0;
        for (i = 0; i < 4; i++) {
            const volatile uint8_t *p = (const volatile uint8_t *)(0x9800U +
                ((uint16_t)((uint8_t)(r - (i >> 1)) & 31U) << 5) + ((uint8_t)(c - (i & 1)) & 31U));
            while (STAT_REG & STATF_BUSY) {}
            t = *p;
            if (t && t < BKG_RING_TILE_BASE) hit = 1;
        }
        o->state = hit ? 2 : 1;
        if (!hit) return 1;
    }
    hw_put_sprite8((dx >> 1) - 4, (dy >> 1) - 4, SPR_TILE_RING + ((g_frame_counter >> 3) & 3), 2);
    return 0;
}
