#pragma bank 78
/* Scrap Brain gimmicks from the original: $66 rotating junction, $67 running disc, $72 teleporter, and Eggman's trap at the
   end of act 2 ($82 / $83). Art: tools/zone_extra.py. */
#define ZX_HELPERS
#include "zone_extra.h"
#include "zone_extra_sbz.h"

void sbz_zone_init(void) BANKED {
    VBK_REG = 1;
    if (g_cur_act == 15) set_sprite_data(68, ZX_SBZ1_TILES, zx_sbz1_tiles);
    else set_sprite_data(68, ZX_SBZ2_TILES, zx_sbz2_tiles);
    VBK_REG = 0;
}

/* ---- Scrap Brain 2: Eggman's trap (objects $82 / $83, `DLE_SBZ2`) -------------------------------------------------- */
#define BX 0x2050
#define BY 0x510

static ActiveObj *spawn(uint8_t id, int16_t x, int16_t y) {
    ActiveObj *o = g_objs;
    uint8_t i;
    for (i = MAX_ACTIVE_OBJS; i; i--, o++) {
        if (o->active) continue;
        memset(o, 0, sizeof(ActiveObj));
        o->active = 1;
        o->id = id;
        o->x = o->base_x = x;
        o->y = o->base_y = y;
        o->spawn_slot = 0x3FF;
        return o;
    }
    return 0;
}

void sbz2_events(void) BANKED {
    if (W->dle == 0) return;
    if (g_dyn_right_bound < 0x2100) g_dyn_right_bound += 2;               /* `Got_SBZ2_Boundary` */
    if (W->dle == 1 && g_cam_x >= BX - 0x1A0) { if (spawn(0x83, BX + 0x30, BY + 0xC0)) W->dle = 2; }
    else if (W->dle == 2 && g_cam_x >= BX - 0xF0) { if (spawn(0x82, BX + 0x110, BY + 0x94)) W->dle = 3; }
    if (W->dle >= 2 && g_cam_x > g_dyn_left_bound) g_dyn_left_bound = g_cam_x;
}

/* The 8 floor blocks are background cells (sprites could not show 16 tiles in a row): copies of the steel floor in
   front of the gap. Redrawn when the camera's cell or the number of missing blocks changes. */
static void bg_cell(int16_t wx, int16_t wy, uint16_t bw) {
    uint16_t bidx = bw & 0x3FFU, e;
    uint8_t t = 0, a = 0;
    volatile uint8_t *p = (volatile uint8_t *)(0x9800U + ((((uint16_t)wy >> 4) & 31U) << 5) + (((uint16_t)wx >> 4) & 31U));
    if (bidx) {
        e = hw_map16_entry(bidx);
        t = (uint8_t)e;
        a = (uint8_t)(((uint8_t)(e >> 8) & 0x7FU) ^ (((bw >> 11) & 1U) << 5) ^ (((bw >> 12) & 1U) << 6));
    }
    VBK_REG = 0;
    while (STAT_REG & STATF_BUSY) {}
    *p = t;
    VBK_REG = 1;
    while (STAT_REG & STATF_BUSY) {}
    *p = a;
    VBK_REG = 0;
}

static void trap_floor_draw(uint8_t gone) {
    uint8_t c, r;
    int16_t key = (g_cam_x >> 4) ^ ((g_cam_y >> 4) << 7);
    if (key == W->fl_x && gone == W->fl_n) return;
    for (c = 0; c < 16; c++) {
        int16_t x = BX - 0x40 + ((int16_t)c << 4);
        if ((uint16_t)(x - g_cam_x + 16) > 352U) continue;
        for (r = 0; r < 2; r++) {
            int16_t y = BY + 0xB0 + ((int16_t)r << 4);
            bg_cell(x, y, (c >> 1) < gone ? 0 : hw_get_chunk_word(BX - 0x80 + ((int16_t)(c & 1) << 4), y, 0));
        }
    }
    /* the streamer's new cells land a frame later: draw once more next time unless nothing moved */
    W->fl_x = (key == W->fl_x || gone != W->fl_n) ? key : (int16_t)(key ^ 0x4000);
    W->fl_n = gone;
}

static void trap_floor(ActiveObj *o) {                       /* state = blocks gone, hp = 1 once triggered */
    int16_t d;
    if (o->hp && ++o->timer >= 18U) {
        int16_t x = BX - 0x30 + ((int16_t)o->state << 5);
        o->timer = 0;
        o->state++;
        hw_play_sfx(SFX_WALLSMASH);
        spawn_enemy_projectile(x - 8, BY + 0xB8, -0x60, 0x80, PROJ_DEBRIS);
        spawn_enemy_projectile(x + 8, BY + 0xB8, 0x60, 0, PROJ_DEBRIS);
        spawn_enemy_projectile(x - 8, BY + 0xC8, -0x30, 0x120, PROJ_DEBRIS);
        spawn_enemy_projectile(x + 8, BY + 0xC8, 0x30, 0xC0, PROJ_DEBRIS);
        if (o->state >= 8U) {
            trap_floor_draw(8);
            if (g_stand_obj == o) { g_stand_obj = 0; g_sonic.on_ground = 0; }
            o->active = 0;
            return;
        }
    }
    trap_floor_draw(o->state);
    d = (int16_t)(8 - o->state) << 4;
    o->x = BX + 0xB0 - d;
    if (g_stand_obj == o && (g_sonic.x < o->x - d - 8)) { g_stand_obj = 0; g_sonic.on_ground = 0; }
    pr_solid(o, d + 11, 16, d);
}

static void trap_eggman(ActiveObj *o) {                      /* state 0 stands, 1 laughs, 2 leaps, 3 done */
    static const PropCell *const k_egg[5] = { zx_egg0, zx_egg1, zx_egg2, zx_egg3, zx_egg4 };
    static const uint8_t k_n[5] = { ZX_EGG0_N, ZX_EGG1_N, ZX_EGG2_N, ZX_EGG3_N, ZX_EGG4_N };
    uint8_t f = 0, i;
    if (o->timer) o->timer--;
    if (o->state == 0) {
        if (o->x - g_sonic.x < 128) { o->state = 1; o->timer = 180; }
    } else if (o->state == 1) {
        f = 1 + ((g_frame_counter >> 3) & 1);
        if (!o->timer) { o->state = 2; o->y += 4; o->timer = 15; }
    } else if (o->state == 2) {
        uint16_t s;
        f = o->timer ? 3 : 4;
        if (o->timer == 1) { o->vx = -0xFC; o->vy = -0x3C0; }
        if (!o->timer) {
            if (o->x <= BX + 0xE2) o->vx = 0;
            o->vy += 0x24;
            s = (uint16_t)o->base_x + (uint8_t)o->vx;        /* fractions in base_x / base_y */
            o->base_x = (uint8_t)s;
            o->x += (o->vx >> 8) + (int16_t)(s >> 8);
            s = (uint16_t)o->base_y + (uint8_t)o->vy;
            o->base_y = (uint8_t)s;
            o->y += (o->vy >> 8) + (int16_t)(s >> 8);
            if (o->vy > 0 && o->y >= BY + 0x85) o->hp = 1;   /* on the switch */
            if (o->vy > 0 && o->y >= BY + 0x8B) {
                o->y = BY + 0x8B;
                o->state = 3;
                hw_play_sfx(SFX_SWITCH);
                for (i = 0; i < MAX_ACTIVE_OBJS; i++) if (g_objs[i].active && g_objs[i].id == 0x83) g_objs[i].hp = 1;
            }
        } else { o->base_x = o->base_y = 0; }
    } else f = 1 + ((g_frame_counter >> 3) & 1);
    pr_cells(SX(o), SY(o), k_egg[f], k_n[f], 0);
    pr_cells((BX + 0xE0 - g_cam_x) >> 1, (BY + 0xAC - g_cam_y) >> 1, o->hp ? zx_but1 : zx_but0, o->hp ? ZX_BUT1_N : ZX_BUT0_N, 0);
}

/* hp = frame (0-15, the gap's direction, 0 = left, 4 = down), vx = direction, vy = frame he entered at; state 1 set up,
   2 inside, 4 switch down */
static void junction(ActiveObj *o) {
    static const int8_t k_pos[16][2] = {
        { -0x20, 0 }, { -0x1E, 0x0E }, { -0x18, 0x18 }, { -0x0E, 0x1E }, { 0, 0x20 }, { 0x0E, 0x1E }, { 0x18, 0x18 }, { 0x1E, 0x0E },
        { 0x20, 0 }, { 0x1E, -0x0E }, { 0x18, -0x18 }, { 0x0E, -0x1E }, { 0, -0x20 }, { -0x0E, -0x1E }, { -0x18, -0x18 }, { -0x1E, -0x0E } };
    static const PropCell *const k_c[5] = { zx_gap0, zx_gap1, zx_gap2, zx_gap3, zx_gap4 };
    static const uint8_t k_n[5] = { ZX_GAP0_N, ZX_GAP1_N, ZX_GAP2_N, ZX_GAP3_N, ZX_GAP4_N };
    uint8_t f, flip;
    if (!(o->state & 1)) { o->state = 1; o->vx = 1; o->hp = 0; o->timer = 7; }
    if (o->state & 2) {
        f = o->hp;
        if ((f == 4 || f == 7) && f != (uint8_t)o->vy) {
            g_sonic.xsp = f == 4 ? 0 : 0x800;
            g_sonic.ysp = 0x800;
            g_objctl = 0;
            o->state &= (uint8_t)~2U;
        }
    }
    if (g_button_state & (uint8_t)(1U << (o->subtype & 7))) {
        if (!(o->state & 4)) { o->state |= 4; o->vx = -o->vx; }
    } else o->state &= (uint8_t)~4U;
    if (o->timer-- == 0) {
        o->timer = 7;
        o->hp = (uint8_t)(o->hp + o->vx) & 15;
    }
    f = o->hp;
    if (o->state & 2) place(o->x + k_pos[f][0], o->y + k_pos[f][1]);
    else if (!g_sonic.dead && !(g_objctl & LOCK) && pr_solid(o, 37 + 11, 37 + 11, 37)) {
        uint8_t want = g_sonic.x < o->x ? 14 : 7;
        if (f == want) {
            o->vy = f;
            o->state |= 2;
            g_objctl = LOCK | ANI_ROLL;
            g_sonic.rolling = 1;
            g_sonic.on_ground = 0;
            g_sonic.jumping = 0;
            g_sonic.gsp = 0x800;
            g_sonic.xsp = g_sonic.ysp = 0;
            place((g_sonic.x + o->x + k_pos[f][0]) >> 1, (g_sonic.y + o->y + k_pos[f][1]) >> 1);
            hw_play_sfx(SFX_ROLL);
        }
    }
    if (f <= 4) flip = 0;
    else if (f <= 8) { f = 8 - f; flip = 1; }
    else if (f <= 12) { f = f - 8; flip = 3; }
    else { f = 16 - f; flip = 2; }
    cells(SX(o), SY(o), k_c[f], k_n[f], flip);
    pr_cells(SX(o), SY(o), zx_ring, ZX_RING_N, 0);
}

static void disc(ActiveObj *o) {                             /* the disc itself is terrain; this is its spot and its spin */
    uint8_t r = (o->subtype & 0x0F) ? 0x38 : 0x48, a;
    int16_t dx = g_sonic.x - o->base_x, dy = g_sonic.y - o->base_y;
    if (dx >= -(int16_t)r && dx < (int16_t)r && dy >= -(int16_t)r && dy < (int16_t)r) {
        if (g_sonic.on_ground) {
            o->state = 1;
            g_stick = 1;                                     /* `sticktoconvex` */
            if (g_sonic.gsp < 0x400) g_sonic.gsp = 0x400;
            else if (g_sonic.gsp > 0xF00) g_sonic.gsp = 0xF00;
        } else o->state = 0;
    } else if (o->state) {
        o->state = 0;
        g_stick = 0;
    }
    a = (uint8_t)(g_frame_counter << 1);
    r = (o->subtype & 0x0F) ? 0x10 : 0x18;
    dx = o->base_x + ((hw_cos(a) * (int16_t)r) >> 8);
    dy = o->base_y + ((hw_sin(a) * (int16_t)r) >> 8);
    pr_cells((dx - g_cam_x) >> 1, (dy - g_cam_y) >> 1, zx_disc, ZX_DISC_N, 0);
}

/* $72: state 0 waits, 1 bobs in the mouth, 2 travels; hp = next bend, timer = bob phase */
static const int16_t k_tele[] = {
    0x794, 0x98C,
    0x94, 0x38C,
    0x794, 0x2E8, 0x7A4, 0x2C0, 0x7D0, 0x2AC, 0x858, 0x2AC, 0x884, 0x298, 0x894, 0x270, 0x894, 0x190,
    0x894, 0x690,
    0x1194, 0x470, 0x1184, 0x498, 0x1158, 0x4AC, 0xFD0, 0x4AC, 0xFA4, 0x4C0, 0xF94, 0x4E8, 0xF94, 0x590,
    0x1294, 0x490,
    0x1594, 0x7E8 - 0x800, 0x1584, 0x7C0 - 0x800, 0x1560, 0x7AC - 0x800, 0x14D0, 0x7AC - 0x800, 0x14A4, 0x798 - 0x800,
    0x1494, 0x770 - 0x800, 0x1494, 0x590 - 0x800,
    0x894, 0x90 };
static const uint8_t k_tele_at[9] = { 0, 1, 2, 9, 10, 17, 18, 25, 26 };

static void tele_next(const int16_t *t) {                    /* `Tele_NextDirection`: 16 px a frame on the longer axis */
    int16_t dx = t[0] - (int16_t)(W->tx >> 8), dy = t[1] - (int16_t)(W->ty >> 8);
    int16_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = (ax > ay ? ax : ay) >> 4;
    if (n < 1) n = 1;
    W->tn = n;
    W->tvx = (int16_t)(((int32_t)dx << 8) / n);
    W->tvy = (int16_t)(((int32_t)dy << 8) / n);
}

static void teleporter(ActiveObj *o) {
    uint8_t s = o->subtype & 7;
    int16_t dx = g_sonic.x - o->x, dy = g_sonic.y - o->y;
    if (o->state == 0) {
        if (o->subtype & 0x40) dx += 15;
        if (dx < 0 || dx >= 16 || dy < -32 || dy >= 32 || (g_objctl & LOCK) || g_sonic.dead || g_debug_active) return;
        if (s == 7 && g_rings < 50) return;
        o->state = 1;
        o->id = 0x8F;                                        /* keeps running off screen (`obj_prefilter`) */
        o->timer = 0;
        g_objctl = LOCK | ANI_ROLL;
        g_stick = 0;
        g_sonic.rolling = 1;
        g_sonic.jumping = 0;
        g_sonic.on_ground = 0;
        g_sonic.gsp = 0x800;
        g_sonic.xsp = g_sonic.ysp = 0;
        place(o->x, o->y);
        hw_play_sfx(SFX_ROLL);
    } else if (o->state == 1) {
        pr_set_y(o->y - (hw_sin(o->timer) >> 5));
        o->timer += 2;
        if (o->timer == 0x80) {
            o->state = 2;
            o->hp = k_tele_at[s];
            W->tx = (int32_t)g_sonic.x << 8;
            W->ty = (int32_t)g_sonic.y << 8;
            tele_next(k_tele + ((uint16_t)o->hp << 1));
            hw_play_sfx(SFX_TELEPORT);
        }
    } else {
        int16_t y;
        if (W->tn-- > 0) {
            W->tx += W->tvx;
            W->ty += W->tvy;
        }
        if (W->tn <= 0) {
            const int16_t *t = k_tele + ((uint16_t)o->hp << 1);
            W->tx = (int32_t)t[0] << 8;
            W->ty = (int32_t)t[1] << 8;
            if (++o->hp >= k_tele_at[s + 1]) {
                o->state = 0;
                o->id = 0x72;
                g_objctl = 0;
                g_sonic.rolling = 0;
                g_sonic.xsp = 0;
                g_sonic.ysp = 0x200;
            } else tele_next(t + 2);
        }
        y = (int16_t)(W->ty >> 8);
        /* above the top of the map the level goes on at the bottom; `zone_wrap` has moved the camera along */
        if (y < 0 && g_sonic.y > 0x400) y += 0x800;
        place((int16_t)(W->tx >> 8), y);
    }
}

uint8_t sbz_zone_object(ActiveObj *o) BANKED {
    switch (o->id) {
    case 0x66: junction(o); return 1;
    case 0x67: disc(o); return 1;
    case 0x72: case 0x8F: teleporter(o); return 1;
    case 0x82: trap_eggman(o); return 1;
    case 0x83: trap_floor(o); return 1;
    }
    return 0;
}
