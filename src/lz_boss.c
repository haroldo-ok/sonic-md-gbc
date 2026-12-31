#pragma bank 120
#include "zone_extra.h"

/* ---- Labyrinth boss ($77) ----------------------------------------------------------------------------------------- */
#define LX 0x1DE0
#define LY 0xC0

uint8_t lz_boss_step(ActiveObj *o) BANKED {
    /* state = ob2ndRout / 2; vx, vy = speeds; timer = hit flash; hp = hits left; subtype bit 0 = beaten */
    int16_t bx, by;
    uint8_t ok, face = 0;
    if (!W->boss_gfx) {
        W->boss_gfx = 1;
        hw_load_boss_sprites();                              /* over the waterfall / wheel tiles of the act */
        o->x = LX + 0x30;
        o->y = LY + 0x500;
        W->bx = (int32_t)o->x << 8;
        W->by = (int32_t)o->y << 8;
        o->state = 0;
        o->subtype = 0;
        o->vx = o->vy = 0;
        o->hp = 8;
        o->timer = 0;
        W->btimer = 0;
        W->bsine = 0;
    }
    if (o->state != 3) {                                     /* `BossMove` */
        W->bx += o->vx;
        W->by += o->vy;
    }
    bx = (int16_t)(W->bx >> 8);
    by = (int16_t)(W->by >> 8);
    switch (o->state) {
    case 0:
        if (g_sonic.x >= LX - 0x40) { o->vx = 0x60; o->vy = -0x180; o->state = 1; }
        break;
    case 1: case 2: case 4: {
        static const int16_t k_x[5] = { 0, LX + 0x68, LX + 0x90, 0, LX + 0x16C };
        static const int16_t k_y[5] = { 0, LY + 0x440, LY + 0x400, 0, LY };
        ok = 0;
        if (bx >= k_x[o->state]) { bx = k_x[o->state]; W->bx = (int32_t)bx << 8; o->vx = 0; ok++; }
        if (by <= k_y[o->state]) { by = k_y[o->state]; W->by = (int32_t)by << 8; o->vy = 0; ok++; }
        if (ok == 2) {
            if (o->state == 1) { o->vx = 0x140; o->vy = -0x200; }
            else if (o->state == 2) { o->vy = -0x180; W->bsine = 0; }
            o->state++;
        }
        break;
    }
    case 3: {                                                /* up the shaft, waiting for Sonic if he falls behind */
        int16_t v = o->vy, d = g_sonic.y - by;
        if (by <= LY + 0x40) {
            W->by = (int32_t)(LY + 0x40) << 8;
            o->vx = (o->subtype & 1) ? 0x280 : 0x140;
            o->vy = (o->subtype & 1) ? -0x100 : -0x80;
            o->state = 4;
            break;
        }
        W->bsine += 2;
        if (d >= 152) v = 0; else if (d >= 112) v >>= 2; else if (d >= 72) v >>= 1;
        if (o->subtype & 1) v <<= 1;
        W->by += v;
        by = (int16_t)(W->by >> 8);
        bx += hw_sin(W->bsine) >> 4;
        break;
    }
    case 5:
        if ((o->subtype & 1) || (g_sonic.x >= LX + 0xE8 && g_sonic.y <= LY + 0x30)) {
            W->btimer = (o->subtype & 1) ? 1 : 50;
            hw_play_bgm(g_ram_act.music_id);
            o->state = 6;
        }
        break;
    case 6:
        if (--W->btimer == 0) {
            o->vx = 0x400;
            o->vy = -0x40;
            o->subtype &= (uint8_t)~1U;                      /* the explosions stop */
            o->state = 7;
            g_boss_defeated = 1;                             /* the capsule can be opened either way */
        }
        break;
    default:
        if (bx > g_cam_x + 400) { o->active = 0; return 1; }
        break;
    }
    o->x = bx;
    o->y = by;
    if (o->subtype & 1) {
        if ((g_frame_counter & 7) == 0) hw_play_sfx(SFX_BOMB);
        hw_put_sprite16(SX(o) - 16 + (int16_t)((g_frame_counter * 11U) & 31U), SY(o) - 12 + (int16_t)((g_frame_counter * 7U) & 23U),
                        SPR_TILE_EXPLODE + ((g_frame_counter & 4) ? 4 : 0), 1);
    } else if (o->hp && !g_sonic.dead) {
        int16_t dx = g_sonic.x - bx, dy = g_sonic.y - by;
        if (o->timer) o->timer--;
        else if (dx > -32 && dx < 32 && dy > -38 && dy < 38) {
            if (g_sonic.rolling || g_sonic.invinc) {
                g_sonic.xsp = -g_sonic.xsp;
                g_sonic.ysp = -g_sonic.ysp;
                o->timer = 32;
                hw_play_sfx(SFX_HITBOSS);
                if (--o->hp == 0) {
                    o->subtype |= 1;
                    add_score_points(1000);
                }
            } else sonic_hurt_or_kill(0);
        }
    }
    if (o->state >= 6 || (o->state == 3 && hw_cos(W->bsine) >= 0)) face = 1;
    if (!(o->timer & 1)) eggman_draw(SX(o), SY(o), face);
    return 1;
}


/* $64 bubble maker: small bubbles all the time, a big one to breathe every (subtype + 1) cycles. The original gives
   every bubble an object; here the maker moves and draws its own. vx = frame of the cycle, hp = cycles to the next big
   one, timer = 1 while this cycle has one (2: burst). */
void lz_bubbles(ActiveObj *o) BANKED {
    static const uint8_t k_at[4] = { 0, 26, 70, 90 };
    uint8_t i;
    int16_t wob;
    if (o->y <= g_water_y || !near_view(o->x, o->y)) return;
    if (!(o->state & 1)) { o->state = 1; o->hp = 0; o->vx = 255; }
    if (++o->vx >= 256) {
        o->vx = 0;
        o->timer = 0;
        if (o->hp-- == 0) { o->hp = o->subtype & 0x0F; o->timer = 1; }
    }
    for (i = 0; i < 4; i++) {
        int16_t p = o->vx - k_at[i], y;
        if (p < 0) continue;
        y = o->y - (p >> 1) - (p >> 5);                      /* $88 a frame */
        if (y <= g_water_y) continue;
        wob = hw_sin((uint8_t)((p << 1) + (i << 5))) >> 6;
        if (i == 3) {
            if (o->timer != 1) continue;
            if (p < 24) hw_put_sprite8(((o->x + wob - g_cam_x) >> 1) - 4, ((y - g_cam_y) >> 1) - 4, SPR_TILE_BUBBLE + (p >> 3), 4);
            else {
                int16_t dx = g_sonic.x - o->x - wob, dy = g_sonic.y - y;
                hw_put_sprite16((o->x + wob - g_cam_x) >> 1, (y - g_cam_y) >> 1, SPR_TILE_BUBBLE_BIG, 4);
                if (dx > -16 && dx < 16 && dy > 0 && dy < 16 && !g_sonic.dead && !(g_objctl & LOCK)) {   /* `Bub_ChkSonic` */
                    o->timer = 2;
                    g_sonic.air_frames = 1800;
                    g_sonic.xsp = g_sonic.ysp = g_sonic.gsp = 0;
                    if (g_sonic.rolling) { g_sonic.rolling = 0; pr_set_y(g_sonic.y - 5); }
                    g_sonic.jumping = 0;
                    g_sonic.lock_ctrl = 35;
                    g_objctl = ANI_GETAIR;
                    W->getair = 35;
                    hw_play_sfx(SFX_BUBBLE);
                    if (g_cur_bgm == BGM_DROWNING) hw_play_bgm(g_boss_active && !g_boss_defeated ? BGM_BOSS : g_ram_act.music_id);
                }
            }
        } else hw_put_sprite8(((o->x + wob + ((int16_t)i << 2) - 4 - g_cam_x) >> 1) - 4, ((y - g_cam_y) >> 1) - 4, SPR_TILE_BUBBLE + (i == 1), 4);
    }
}
