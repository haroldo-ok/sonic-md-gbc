#pragma bank 79
/* Labyrinth (acts 1-3 and Scrap Brain 3) from the original:
     `LZWaterFeatures`: water levels that change with the camera, currents, water slides
     $0B pole, $0C flapping door, $62 gargoyle, $63 conveyor platforms and wheels, $64 air bubbles, $65 waterfalls
   Scrap Brain's gimmicks are in src/sbz_zone.c, the Labyrinth boss in src/lz_boss.c.
   Art and path tables: tools/zone_extra.py. */
#define ZX_HELPERS
#include "zone_extra.h"
#include "zone_extra_lz.h"

/* ---- act start ---------------------------------------------------------------------------------------------------- */
void zone_extra_init(void) BANKED {
    memset(W, 0, sizeof(Zone));
    g_objctl = 0;
    g_stick = 0;
    g_button_hi = 0;
    g_wrap = (uint8_t)(g_cur_act == 11 || g_cur_act == 16);     /* `LevelSizeArray`: top -$100, bottom $800 */
    W->base = W->target = g_ram_act.water_y;
    W->fl_x = -1;
    if (g_demo_mode == 5) { W->wtr = 1; W->base = W->target = 0x308; }      /* `EndDemo_LampVar`: Labyrinth 3 in the credits */
    else if (g_checkpoint_active && LAMP->x == g_checkpoint_x && LAMP->act == g_cur_act) {   /* lampposts keep the water */
        W->wtr = LAMP->wtr;
        W->base = W->target = LAMP->base;
    }
    if (g_cur_act != 16 || !g_checkpoint_active) g_sbz2_out = 0;
    if (g_ram_act.vset_idx == 1 || g_ram_act.vset_idx == 7) {
        VBK_REG = 1;
        set_sprite_data(24, 16, zx_lz_tiles);
        set_sprite_data(68, ZX_LZ_TILES - 16, zx_lz_tiles + 256);
        VBK_REG = 0;
    } else if (g_cur_act == 15 || g_cur_act == 16) sbz_zone_init();
    if (g_cur_act == 16 && g_sbz2_out) W->dle = 1;
}

/* ---- water -------------------------------------------------------------------------------------------------------- */
static void sw(uint8_t n) {
    if (n & 8) g_button_hi |= (uint8_t)(1U << (n & 7)); else g_button_state |= (uint8_t)(1U << n);
}

static void lz3_wall(uint8_t id) {
    if (hw_get_raw_chunk_id(0x600, 0x200) == id) return;
    hw_set_chunk(6, 2, id);
    hw_play_sfx(SFX_RUMBLING);
}

static void dyn_water(void) {
    int16_t cx = g_cam_x, sy = g_sonic.y, t = W->target;
    uint8_t snap = 0;
    if (g_cur_act == 9) {                                   /* `DynWater_LZ1` */
        if (W->wtr == 0) {
            t = 0xB8;
            if (cx >= 0x600) {
                t = 0x108;
                if (sy < 0x200) {
                    if (cx >= 0xC80) t = cx >= 0x1500 ? 0x108 : 0xE8;
                } else if (cx >= 0xC00) {
                    t = 0x318;
                    if (cx >= 0x1080) {
                        g_button_state |= 0x20;             /* the original closes this door behind him with bit 7 */
                        t = 0x5C8;
                        if (cx >= 0x1380) {
                            t = 0x3A8;
                            if (W->base == t) W->wtr = 1;
                        }
                    }
                }
            }
        } else if (W->wtr == 1 && sy < 0x2E0) {
            t = 0x3A8;
            if (cx >= 0x1300) { t = 0x108; W->wtr = 2; }
        }
    } else if (g_cur_act == 10) {
        t = cx < 0x500 ? 0x328 : cx < 0xB00 ? 0x3C8 : 0x428;
    } else if (g_cur_act == 17) {
        t = cx < 0xF00 ? 0x228 : 0x4C8;
    } else {                                                /* `DynWater_LZ3` */
        if (g_button_hi & 0x80) lz3_wall(7);                /* `DLE_LZ3`: switch $F */
        switch (W->wtr) {
        case 0:
            t = 0x900;
            snap = 1;
            if (cx >= 0x600 && sy >= 0x3C0 && sy < 0x600) {
                t = 0x4C8;
                lz3_wall(0x4B);
                W->wtr = 1;
            }
            break;
        case 1:
            t = 0x4C8;
            if (cx >= 0x770) {
                t = 0x308;
                if (cx >= 0x1400 && (W->target == 0x508 || sy >= 0x600 || sy < 0x280)) {
                    t = 0x508;
                    snap = 1;
                    if (cx >= 0x1770) W->wtr = 2;
                }
            }
            break;
        case 2:
            t = 0x508;
            if (cx >= 0x1860) {
                t = 0x188;
                if (cx >= 0x1AF0 || W->base == t) W->wtr = 3;
            }
            break;
        case 3:
            t = 0x188;
            snap = 1;
            if (cx >= 0x1AF0) {
                t = 0x900;
                if (cx >= 0x1BC0) {
                    W->wtr = 4;
                    t = 0x608;
                    W->base = 0x7C0;
                    snap = 0;
                    sw(8);                                  /* opens the hidden door */
                }
            }
            break;
        default:
            if (cx >= 0x1DA0) t = 0x128;                    /* the shaft floods during the chase */
            break;
        }
    }
    W->target = t;
    if (g_checkpoint_active && g_checkpoint_act == g_cur_act && (LAMP->x != g_checkpoint_x || LAMP->act != g_cur_act)) {
        LAMP->x = g_checkpoint_x;
        LAMP->act = g_cur_act;
        LAMP->wtr = W->wtr;
        LAMP->base = W->base;
    }
    if (snap) W->base = t;
    else if (W->base < t) W->base++;
    else if (W->base > t) W->base--;
}

static void wind_tunnels(uint8_t pad) {
    static const int16_t k_wind[5][4] = {
        { 0xA80, 0x300, 0xC10, 0x380 }, { 0xF80, 0x100, 0x1410, 0x180 }, { 0x460, 0x400, 0x710, 0x480 },
        { 0xA20, 0x600, 0x1610, 0x6E0 }, { 0xC80, 0x600, 0x13D0, 0x680 } };
    uint8_t i = g_cur_act == 9 ? 0 : g_cur_act == 17 ? 4 : g_cur_act - 8, n = g_cur_act == 9 ? 2 : 1;
    const int16_t *w = k_wind[i];
    for (; n; n--, w += 4) {
        if (g_sonic.x < w[0] || g_sonic.x >= w[2] || g_sonic.y < w[1] || g_sonic.y >= w[3]) continue;
        if ((g_frame_counter & 0x3F) == 0) hw_play_sfx(SFX_WATERFALL);
        if (W->nowind) return;
        if (g_sonic.anim == ANI_HURT) break;
        W->wind = 1;
        if (g_sonic.x - 128 < w[0]) pr_set_y(g_sonic.y + (g_cur_act == 10 ? -2 : 2));      /* sucked in */
        pr_move_x(4);
        g_sonic.xsp = 0x400;
        g_sonic.ysp = 0;
        g_sonic.on_ground = 0;
        g_sonic.rolling = 0;
        g_sonic.jumping = 0;
        g_objctl = ANI_FLOAT2;
        if ((pad & J_UP) && g_sonic.y > w[1]) pr_set_y(g_sonic.y - 1);
        if (pad & J_DOWN) pr_set_y(g_sonic.y + 1);
        if (g_sonic.x - 128 >= w[0] && !(pad & (J_UP | J_DOWN))) {                      /* the half-scale terrain can catch him in a bend: keep off its sides */
            uint8_t ang;
            int16_t f = hw_floor_distance(g_sonic.x + 20, g_sonic.y, &ang), c = hw_ceil_distance(g_sonic.x + 20, g_sonic.y);
            if (f < 26 && c > f) pr_set_y(g_sonic.y - 3);
            else if (c < 26 && f > c) pr_set_y(g_sonic.y + 3);
        }
        return;
    }
    if (W->wind) {
        W->wind = 0;
        g_objctl = 0;
    }
}

static void water_slides(void) {
    static const uint8_t k_chunk[7] = { 2, 7, 3, 0x4C, 0x4B, 8, 4 };
    static const int8_t k_speed[7] = { 0x0A, -0x0B, 0x0A, -0x0A, -0x0B, -0x0C, 0x0B };
    uint8_t c, i;
    if (g_sonic.on_ground && !g_stand_obj) {
        c = hw_get_raw_chunk_id(g_sonic.x, g_sonic.y) & 0x7F;
        for (i = 0; i < 7; i++) {
            if (c != k_chunk[i]) continue;
            g_sonic.gsp = (int16_t)k_speed[i] * 256;
            g_sonic.facing_left = (uint8_t)(k_speed[i] < 0);
            g_objctl = ANI_SLIDE;
            W->slide = 1;
            if ((g_frame_counter & 0x1F) == 0) hw_play_sfx(SFX_WATERFALL);
            return;
        }
    }
    if (W->slide) {
        W->slide = 0;
        g_objctl = 0;
        g_sonic.lock_ctrl = 5;
    }
}

/* ---- every frame, before Sonic moves (`LZWaterFeatures` runs before the objects) ------------------------------------ */
/* Returns the pad Sonic may use. */
uint8_t zone_extra_step(uint8_t pad) BANKED {
    if (g_cur_act == 16) sbz2_events();
    if (g_ram_act.vset_idx == 1 || g_ram_act.vset_idx == 7) {
        if (!W->pal) {
            W->pal = 1;
            set_sprite_palette(3, 1, zx_green);              /* no badnik here uses palette 3 */
        }
        if (W->getair) {
            if (--W->getair == 0) g_objctl = 0;
        } else if (!(g_objctl & LOCK)) {
            wind_tunnels(pad);
            if (!W->wind) water_slides();
        }
        dyn_water();
        g_water_y = W->base + (int16_t)((uint8_t)(g_osc_val[0] >> 8) >> 1);
    }
    if (g_objctl) pad &= (uint8_t)~(J_LEFT | J_RIGHT | J_DOWN | J_UP);
    return pad;
}

/* The level wraps vertically: Sonic, the camera and everything near him move by $800 together. */
int16_t zone_wrap(int16_t old_cy) BANKED {
    int16_t d;
    uint8_t i;
    if (g_dyn_bottom_bound < 0x800) return old_cy;
    if (g_sonic.y >= 0x800) d = -0x800;
    else if (g_sonic.y < 0) d = 0x800;
    else return old_cy;
    pr_set_y(g_sonic.y + d);
    g_cam_y += d;
    for (i = 0; i < MAX_ACTIVE_OBJS; i++) {
        ActiveObj *o = &g_objs[i];
        if (!o->active || (d < 0 ? o->y < 0x600 : o->y > 0x200)) continue;
        if (o->spawn_slot < 512U) o->active = 0;             /* comes back from the object list if still near */
        else { o->y += d; o->base_y += d; }
    }
    hw_force_scan();
    return old_cy + d;
}

/* ---- objects ------------------------------------------------------------------------------------------------------ */
static void pole(ActiveObj *o) {                             /* state 1 touched, 2 held, 4 broken / done */
    int16_t dx = g_sonic.x - o->x, dy = g_sonic.y - o->y;
    if (!o->state) { o->state = 16; o->vx = (int16_t)(o->subtype & 0x3F) * 60 + 1; }
    if (o->state & 2) {
        uint8_t off = 0;
        if (g_sonic.dead) { o->state = 4; return; }
        if (--o->vx == 0) { o->state = 4 | 8; off = 1; o->vx = 1; }
        else {
            if ((g_joy & J_UP) && dy > -24) pr_set_y(g_sonic.y - 1);
            if ((g_joy & J_DOWN) && dy < 12) pr_set_y(g_sonic.y + 1);
            if (g_joy_pressed & (J_A | J_B)) { o->state = 4; off = 1; }
        }
        if (off) { g_objctl = 0; W->nowind = 0; }
    } else if (!(o->state & 4) && !g_sonic.dead) {
        if (dx > -12 && dx < 12 && dy > -48 && dy < 48) o->state |= 1;
        if ((o->state & 1) && dx > 20 && dx < 64 && !(g_objctl & LOCK)) {
            g_sonic.xsp = g_sonic.ysp = g_sonic.gsp = 0;
            place(o->x + 20, g_sonic.y);
            g_sonic.facing_left = 0;
            g_objctl = LOCK | ANI_HANG;
            W->wind = 0;
            W->nowind = 1;
            o->state = 2;
        }
    }
    if (o->state & 8) pr_cells(SX(o), SY(o), zx_polb, ZX_POLB_N, 0);
    else pr_cells(SX(o), SY(o), zx_pole, ZX_POLE_N, 0);
}

static void flap_door(ActiveObj *o) {                        /* state 1 = open, hp = drawn frame * 4 */
    if (o->vx-- <= 0) {
        o->vx = (int16_t)(o->subtype & 0x3F) * 60;
        o->state ^= 1;
        if (near_view(o->x, o->y)) hw_play_sfx(SFX_DOOR);
    }
    if (o->state & 1) { if (o->hp < 8) o->hp++; } else if (o->hp) o->hp--;
    if (!g_objctl || !(g_objctl & LOCK)) W->nowind = 0;
    if (o->hp < 4) {
        if (g_sonic.x < o->x) {
            W->nowind = 1;
            pr_solid(o, 8 + 11, 32, 8);
        }
        pr_cells(SX(o), SY(o), zx_flap0, ZX_FLAP0_N, 0);
    } else if (o->hp < 8) pr_cells(SX(o), SY(o), zx_flap1, ZX_FLAP1_N, 0);
    else pr_cells(SX(o), SY(o), zx_flap2, ZX_FLAP2_N, 0);
}

static void gargoyle(ActiveObj *o) {
    static const uint8_t k_rate[8] = { 30, 60, 90, 120, 150, 180, 210, 240 };
    uint8_t right = o->subtype & 0x40;
    if (o->timer == 0) o->timer = k_rate[o->subtype & 7];
    else if (--o->timer == 0) {
        o->timer = k_rate[o->subtype & 7];
        if (near_view(o->x, o->y)) {
            spawn_enemy_projectile(o->x, o->y + 8, right ? 0x200 : -0x200, 0, PROJ_FIREBALL);
            hw_play_sfx(SFX_FIREBALL);
        }
    }
    pr_cells(SX(o), SY(o), zx_garg, ZX_GARG_N, right ? 1 : 0);
}

static void waterfall(ActiveObj *o) {
    static const PropCell *const k_c[9] = { zx_wf0, zx_wf1, zx_wf4, zx_wf3, zx_wf4, zx_wf3, zx_wf3, zx_wf0, zx_wf8 };
    static const uint8_t k_n[9] = { ZX_WF0_N, ZX_WF1_N, ZX_WF4_N, ZX_WF3_N, ZX_WF4_N, ZX_WF3_N, ZX_WF3_N, ZX_WF0_N, ZX_WF8_N };
    uint8_t f = o->subtype & 0x0F;
    if (W->boss_gfx) return;
    if (f >= 9) {
        if (o->subtype & 0x40) o->y = g_water_y - 16;
        cells(SX(o), SY(o), zx_wf9, ZX_WF9_N, (uint8_t)(g_frame_counter >> 2) & 1);
    } else cells(SX(o), SY(o), k_c[f], k_n[f], (o->subtype & 0x40) ? 1 : 0);
}

uint8_t zone_extra_object(ActiveObj *o) BANKED {
    uint8_t lz = (uint8_t)(g_ram_act.vset_idx == 1 || g_ram_act.vset_idx == 7);
    if (lz) {
        switch (o->id) {
        case 0x0B: pole(o); return 1;
        case 0x0C: flap_door(o); return 1;
        case 0x62: gargoyle(o); return 1;
        case 0x63: lz_conveyor(o); return 1;                     /* src/lz_conveyor.c */
        case 0x64: lz_bubbles(o); return 1;                       /* src/lz_boss.c */
        case 0x65: waterfall(o); return 1;
        }
        return 0;
    }
    if (o->id == 0x66 || o->id == 0x67 || o->id == 0x72 || o->id >= 0x82) return sbz_zone_object(o);
    return 0;
}
