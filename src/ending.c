#pragma bank 62
/* Ending sequence (`GM_Ending`, `End_MoveSonic`, objects 87 Sonic, 88 emeralds, 89 logo; object 28's animals).

   Sonic runs left through the ending act with the normal level engine until he passes X $90, turns, skids and stops at
   $A0. Then:
     bad ending:  he looks at the camera for 216 frames and leaps at it;
     good ending: he looks at his hands, the emeralds come out and circle ever faster and wider above him, the screen
                  turns white, the flowers are out when it comes back, he looks around confused, then leaps.
   "SONIC THE HEDGEHOG" slides in with the leap and stays for 5 seconds, then the credits start.
   Pictures and sprites: tools/ending.py; the tiles are in src/ending_art.c. */
#include "engine.h"
#include "ending_data.h"

uint8_t ending_art_tiles(uint8_t good, uint8_t first, uint8_t n, const uint8_t *slot, const uint8_t *vbk) BANKED;
void ending_art_sprites(uint8_t good) BANKED;

/* Work RAM: the special stage's layout buffer, not needed here. */
extern uint8_t s_ss_ram[4096];
#define SLOT (s_ss_ram)                         /* VRAM tile of each picture tile */
#define SBNK (s_ss_ram + 256)                   /* and its VRAM bank */
typedef struct {
    uint8_t phase;                              /* 0 run left, 1 turn right, 2 bad: wait, 3 good: emeralds, 4 leap */
    uint8_t good, scy, loaded, map;
    uint16_t c;                                 /* frames in this phase */
    uint16_t bg[32], ob[32];                    /* palettes to fade from / to */
    uint16_t t;                                 /* video frame this pass belongs to */
} EndState;
#define E ((EndState *)(s_ss_ram + 512))

#define ROW_ENGINE 15                           /* map rows of the engine's view at camera Y 240 (SCY 120) */
#define ROW_OTHER 31                            /* the other half of the 32 x 32 map (SCY 248) */
#define CAM_Y 240
#define SKY 0x7E40U

/* `p`: (dx, dy, tile, attr) up to 128. Sprites are written straight to the table: this runs for a dozen objects a
   frame. Sprites past an edge of the view get hidden coordinates by themselves (x >= 168, y >= 144, or wrapped). */
static void draw_list(const uint8_t *p, int16_t x, int16_t y, uint8_t flip) {
    uint8_t *q, x8, y8;
    if (x < -24 || x > 184 || y < -48 || y > 150) return;
    q = (uint8_t *)shadow_OAM + (uint8_t)(g_oam_next << 2);
    x8 = (uint8_t)x + 8;
    y8 = (uint8_t)y + 16;
    if (flip) {
        x8 -= 8;
        while (*p != 128U && g_oam_next < 40U) {
            x = x8 - *p++;
            *q++ = y8 + *p++;
            *q++ = (uint8_t)x;
            *q++ = *p++;
            *q++ = *p++ | 0x20;
            g_oam_next++;
        }
    } else {
        while (*p != 128U && g_oam_next < 40U) {
            x = x8 + *p++;
            *q++ = y8 + *p++;
            *q++ = (uint8_t)x;
            *q++ = *p++;
            *q++ = *p++;
            g_oam_next++;
        }
    }
}

/* ---- animals (object 28, subtypes $A-$14) ---------------------------------------------------------------------- */
/* art, x speed, y speed, moves: 0 bounce on the spot facing Sonic, 1 straight left, 2 turn at each bounce,
   4 turn at every second bounce; +8 slow gravity (birds), +16 moves from the start */
typedef struct { uint8_t art; int16_t vx, vy; uint8_t kind; } Beast;
static const Beast k_beast[11] = {
    { 0, -0x440, -0x400, 1 | 8 }, { 0, -0x440, -0x400, 1 | 8 }, { 0, 0, -0x400, 8 },      /* A, B, C flicky */
    { 2, -0x300, -0x400, 1 }, { 2, 0, -0x400, 0 },                                        /* D, E rabbit */
    { 4, -0x180, -0x300, 2 }, { 4, 0, -0x300, 0 },                                        /* F, 10 penguin */
    { 6, -0x140, -0x180, 2 }, { 8, 0, -0x300, 0 },                                        /* 11 seal, 12 pig */
    { 10, -0x200, -0x300, 4 | 8 }, { 12, -0x280, -0x380, 4 | 16 }                         /* 13 chicken, 14 squirrel */
};
/* The last screen has 21 animals, more than the sprite hardware can show next to Sonic: these 9 stay */
static const uint16_t k_keep[9] = { 0x10, 0x40, 0x5B, 0xD8, 0xE8, 0xF8, 0x110, 0x114, 0x128 };

/* o->state: 1 set up, 2 moving, 4 second-bounce flag, 8 facing right; timer / hp: x / y fractions */
void ending_animal(ActiveObj *o) BANKED {
    const Beast *b;
    int16_t d = g_sonic.x - o->x;
    uint8_t f = o->subtype - 0x0AU, kind;
    if (f > 10) f = 0;
    b = &k_beast[f];
    kind = b->kind;
    if (!(o->state & 1)) {
        o->state = 1;
        o->vx = b->vx;
        o->vy = b->vy;
        o->timer = o->hp = 0;
        o->base_y = 0;                                       /* height of the ground he last touched */
        if (o->x < 0x140) {
            for (f = 0; f < 9 && k_keep[f] != (uint16_t)o->x; f++) {}
            if (f == 9 || (o->x == 0x128 && o->subtype != 0x0E)) {
                g_obj_taken[o->spawn_slot >> 3] |= (uint8_t)(1U << (o->spawn_slot & 7U));
                o->active = 0;
                return;
            }
        }
    }
    if (d < 184 || (kind & 16)) o->state |= 2;              /* `Anml_CheckCloseToSonic` */
    /* every animal moves on every second frame, two steps at once: with all of them the scene ran at 30 Hz */
    if ((o->state & 2) && (((uint8_t)o->spawn_slot ^ (uint8_t)g_frame_counter) & 1U)) {
        int16_t v = o->vx, y = o->y;
        if (v) {
            v = (v << 1) + o->timer;
            o->timer = (uint8_t)v;
            o->x += (int8_t)(v >> 8);
        }
        v = o->vy;
        o->vy = v + ((kind & 8) ? 0x30 : 0x70);
        v = (v << 1) + o->hp + ((kind & 8) ? 0x18 : 0x38);
        o->hp = (uint8_t)v;
        y += (int8_t)(v >> 8);
        if (v >= 0 && y > o->base_y - 24) {                  /* the floor probe is slow: only near the ground */
            uint8_t ang = 0;
            d = hw_floor_distance(o->x, y + 12, &ang);
            if (d < 0) {
                y += d;
                o->vy = b->vy;
                o->base_y = y;
                f = kind & 7;
                if (f == 4) { o->state ^= 4; if (o->state & 4) f = 0; }
                if (f & 6) o->vx = -o->vx;
            }
        }
        o->y = y;
        if (!(kind & 7) ? o->x < g_sonic.x : o->vx > 0) o->state |= 8;
        else o->state &= (uint8_t)~8U;
    }
    f = (kind & 8) ? (uint8_t)((g_frame_counter >> 1) & 1U) : (o->vy < 0);
    /* the originals face right and are mirrored while looking left */
    d = (o->x - g_cam_x) >> 1;
    if (g_game_mode == GM_ENDING && E->phase == 4 && E->c > 16U && d > 8 && d < 134) {
        /* the big Sonic and the logo are background now, but still in front of the animals */
        int16_t y = (o->y - CAM_Y) >> 1;
        if (d < 54 ? (y > 48 && y < 74) : (y > 32 && y < 98)) return;
    }
    draw_list(end_animal_spr + end_animal_off[b->art + f], d, (o->y - g_cam_y) >> 1, !(o->state & 8));
}

static void animals(void) {
    uint8_t i;
    ActiveObj *o = g_objs;
    for (i = MAX_ACTIVE_OBJS; i; i--, o++) {
        if (!o->active || o->id != 0x28) continue;
        if ((uint16_t)(o->x - g_cam_x + 16) > 352U) {        /* off screen: gone once passed (`Anml_End_ChkDel`) */
            if (o->x > g_cam_x) {
                g_obj_taken[o->spawn_slot >> 3] |= (uint8_t)(1U << (o->spawn_slot & 7U));
                o->active = 0;
            }
        } else ending_animal(o);
    }
}

/* ---- pictures ---------------------------------------------------------------------------------------------------- */
/* Picture tiles go to slots no cell of the visible background or of the HUD uses. */
static void find_slots(void) {
    uint8_t *used = s_ss_ram + 1024;                         /* [bank][tile] */
    uint8_t r, c, t[20], a[20], n = 0, i;
    uint16_t k;
    memset(used, 0, 512);
    for (r = 0; r < 18; r++) {
        if (r < 16) {
            get_bkg_tiles(0, (ROW_ENGINE + r) & 31, 20, 1, t);
            VBK_REG = 1;
            get_bkg_tiles(0, (ROW_ENGINE + r) & 31, 20, 1, a);
        } else {
            get_win_tiles(0, r - 16, 20, 1, t);
            VBK_REG = 1;
            get_win_tiles(0, r - 16, 20, 1, a);
        }
        VBK_REG = 0;
        for (c = 0; c < 20; c++) used[((a[c] & 8U) ? 256U : 0U) + t[c]] = 1;
    }
    for (i = 80; i < 128; i++) used[256U + i] = 1;           /* HUD font, animated tile */
    for (k = 0; k < 512U; k++) {
        if (used[k]) continue;
        SLOT[n] = (uint8_t)k;
        SBNK[n] = (uint8_t)(k >> 8);
        if (++n == 255) break;
    }
}

/* Writes picture map `m` at map row `row`; `was` = map already there (only the differences are written) or 255. */
static void put_map(uint8_t m, uint8_t row, uint8_t was) {
    const uint8_t *p = (E->good ? end_good_map : end_bad_map) + (uint16_t)m * 640U;
    const uint8_t *q = (E->good ? end_good_map : end_bad_map) + (uint16_t)was * 640U;
    uint8_t r, c, x, w, t[20], a[20];
    for (r = 0; r < 16; r++, row = (row + 1) & 31, p += 20, q += 20) {
        x = 0;
        w = 20;
        if (was != 255) {
            for (; x < 20 && p[x] == q[x] && p[x + 320U] == q[x + 320U]; x++) {}
            if (x == 20) continue;
            for (; p[w - 1] == q[w - 1] && p[w + 319U] == q[w + 319U]; w--) {}
        }
        for (c = x; c < w; c++) {
            t[c] = SLOT[p[c]];
            a[c] = p[c + 320U] | (uint8_t)(SBNK[p[c]] << 3);
        }
        w -= x;
        set_bkg_tiles(x, row, w, 1, t + x);
        VBK_REG = 1;
        set_bkg_tiles(x, row, w, 1, a + x);
        VBK_REG = 0;
    }
}

/* ---- white flash ------------------------------------------------------------------------------------------------- */
/* `WhiteOut_ToWhite`: each step raises one component of each colour, red first, then green, then blue. */
static uint16_t whiter(uint16_t c, uint8_t k) {
    uint8_t v[3], i;
    v[0] = c & 31U;
    v[1] = (uint8_t)(c >> 5) & 31U;
    v[2] = (uint8_t)(c >> 10) & 31U;
    for (i = 0; i < 3; i++) {
        while (k && v[i] < 31) { v[i] = v[i] > 26 ? 31 : v[i] + 5; k--; }
    }
    return v[0] | ((uint16_t)v[1] << 5) | ((uint16_t)v[2] << 10);
}

static void show_pals(uint8_t k) {
    uint8_t i, p;
    uint16_t c[32];
    for (i = 0; i < 32; i++) c[i] = whiter(E->bg[i], k);
    for (p = 0; p < 8; p++) set_bkg_palette(p, 1, c + p * 4);
    for (i = 0; i < 32; i++) c[i] = whiter(E->ob[i], k);
    for (p = 0; p < 8; p++) set_sprite_palette(p, 1, c + p * 4);
}

static void obj_pal(uint8_t slot, const uint16_t *p) {
    memcpy(E->ob + slot * 4, p, 8);
    set_sprite_palette(slot, 1, p);
}

/* ---- sequence ---------------------------------------------------------------------------------------------------- */
void ending_init(void) BANKED {
    uint8_t i;
    memset(E, 0, sizeof(EndState));
    E->good = (g_emeralds & 0x3F) == 0x3F;
    E->scy = CAM_Y / 2;
    ending_art_sprites(E->good);
    memcpy(E->ob, g_default_obj_pals, 64);
    for (i = 0; i < 2; i++) obj_pal(2 + i, end_pose_pal + i * 4);
    for (i = 0; i < 3; i++) obj_pal(5 + i, end_animal_pal + i * 4);
    memcpy(E->bg, g_ram_vset.bg_pal, 56);
    E->bg[28] = E->bg[0];                                    /* HUD palette (`hw_set_hud_palette`) */
    E->bg[29] = RGB8(80, 80, 0);
    E->bg[30] = RGB8(248, 248, 0);
    E->bg[31] = RGB8(248, 248, 248);
    g_sonic.facing_left = 1;
    g_sonic.gsp = -0x600;                                    /* -$800 in the original, capped at once */
    g_sonic.xsp = -0x600;
    g_dyn_top_bound = CAM_Y;
    g_dyn_bottom_bound = CAM_Y;
}

#define SX ((int16_t)(g_sonic.x - g_cam_x) >> 1)
#define SY ((int16_t)(g_sonic.y - g_cam_y) >> 1)

static void next(uint8_t phase) {
    E->phase = phase;
    E->c = 0;
}

static void pose(uint8_t n) {                                /* frames of `Map_ESon`: 0-3, 4 = 3 mirrored, 5, 6 */
    uint8_t flip = n == 4;
    if (n >= 4) n--;
    draw_list(end_pose_spr + end_pose_off[n], SX, SY, flip);
}

static void emeralds(uint16_t t) {                           /* object 88, t = frames since they appeared */
    uint16_t a;
    uint8_t rad, i, ang;
    int16_t y = g_sonic.y - (int16_t)t;
    if (y < 0x140) y = 0x140;
    a = t <= 256U ? (t * (t + 1U)) << 4 : (uint16_t)(0x1010U + ((t - 256U) << 13));
    rad = t >= 256U ? 32 : (uint8_t)(t >> 3);
    ang = (uint8_t)(a >> 8);
    for (i = 0; i < 6; i++) {
        int16_t x = 160 + ((hw_cos(ang) * rad) >> 8), yy = y + ((hw_sin(ang) * rad) >> 8);
        draw_list(end_em_spr + end_em_off[i], x >> 1, (yy - CAM_Y) >> 1, 0);
        ang += 42;
    }
}

/* Loads the picture's tiles, 24 a frame; the map is written by the caller once this returns 1. */
static uint8_t load_picture(void) {
    if (E->loaded == 255) return 1;
    if (E->loaded == 0) find_slots();
    if (ending_art_tiles(E->good, E->loaded, 24, SLOT, SBNK) == 0) {
        E->loaded = 255;
        return 1;
    }
    E->loaded += 24;
    return 0;
}

/* One frame of the ending; returns 1 when the credits are due. */
/* Counts this pass; are `n` or more video frames missing against the clock of the music? */
static uint8_t late(uint8_t n) {
    return (int16_t)(sys_time - ++E->t) >= n;
}

uint8_t ending_step(void) BANKED {
    static const uint8_t k_hold[12] = { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 2 };
    uint16_t c = E->c++;
    uint8_t i;

    if (E->phase < 2) {                                      /* `End_MoveSonic` */
        g_joy = E->phase ? J_RIGHT : J_LEFT;
        if (E->phase == 0 && c == 0) E->t = sys_time;
        i = 1;
        if (late(1)) { i = 2; E->t++; }                      /* the screen may drop to 30 Hz, his run may not: the skid
                                                                and the leap belong to bars of the music */
        do {
            g_oam_next = 0;
            g_joy_pressed = 0;
            g_level_frames = 0;                              /* the clock stands still */
            physics_update_level();
            if (E->phase == 0 ? g_sonic.x < 0x90 : (g_sonic.x >= 0xA0 && g_sonic.on_ground)) break;
        } while (--i);
        SCX_REG = (uint8_t)(g_cam_x >> 1);
        SCY_REG = (uint8_t)(g_cam_y >> 1);
        hw_draw_sonic_sprite();                              /* the act holds nothing but animals */
        animals();
        if (E->phase == 0 && g_sonic.x < 0x90) next(1);
        else if (E->phase == 1 && g_sonic.x >= 0xA0 && g_sonic.on_ground) {
            g_sonic.x = 0xA0;
            g_sonic.xsp = g_sonic.gsp = 0;
            g_sonic.anim = ANI_WAIT;
            if (E->good) {
                obj_pal(0, end_em_pal);
                obj_pal(1, end_em_pal + 4);
                obj_pal(4, end_em_pal + 8);
            }
            next(E->good ? 3 : 2);
        }
        return 0;
    }

    if (late(2) && (E->phase == 4 ? c > 16U : (E->phase == 3 && c >= 470U && (c < 528U || c > 530U)))) {
        E->t += 2;
        E->c += 2;                                           /* nothing in these stretches needs every single frame */
    }
    SCY_REG = E->scy;
    SCX_REG = (uint8_t)(g_cam_x >> 1);
    g_oam_next = 0;
    if (g_cam_x) {                                           /* the view settles at the left edge */
        int16_t old = g_cam_x;
        g_cam_x = old > 2 ? old - 2 : 0;
        hw_stream_viewport_delta(old, g_cam_y);
    }

    if (E->phase == 2) {                                     /* `ESon_BadEnding` */
        hw_step_sonic_anim();
        hw_draw_sonic_sprite();
        if (c >= 40U && load_picture() && !E->map) {
            put_map(0, ROW_OTHER, 255);
            E->map = 1;
        }
        if (c >= 215U && E->map) next(4);
    } else if (E->phase == 3) {
        if (c < 80U) pose(0);
        else if (c < 128U) pose(k_hold[(uint8_t)(c - 80U) >> 2]);
        else if (c < 514U) pose(2);
        else if (c < 556U) pose((uint8_t)((uint16_t)(c - 514U) / 6U) & 1U ? 4 : 3);
        else pose(3);
        if (c >= 124U && c < 470U) emeralds(c - 124U);
        if (c >= 380U && c <= 443U) {
            i = (uint8_t)(c - 380U);
            if (i % 3U == 0) show_pals(i / 3U + 1U);
        } else if (c > 443U && c < 468U) {                   /* all white: swap in the scene with the flowers */
            if (load_picture() && !E->map) {
                E->map = 1;
                put_map(0, ROW_OTHER, 255);
                E->scy = ROW_OTHER * 8;
                memcpy(E->bg, end_good_pal, 56);
                E->bg[28] = SKY;
            }
        } else if (c >= 470U && c < 514U) {                  /* `PaletteWhiteIn` */
            i = (uint8_t)(c - 470U);
            if (!(i & 1U)) show_pals(21U - (i >> 1));
        } else if (c == 530U) put_map(2, ROW_ENGINE, 255);
        if (c >= 616U) {
            E->map = 1;
            next(4);
        }
    } else {                                                 /* the leap (object 87) and the logo (object 89) */
        if (c == 0) obj_pal(1, end_logo_pal);
        if (c == 16U) {
            E->scy = E->good ? ROW_ENGINE * 8 : ROW_OTHER * 8;
            SCY_REG = E->scy;
            set_bkg_palette(0, 7, E->good ? end_good_pal : end_bad_pal);
            hw_set_hud_palette(SKY);
            set_sprite_palette(0, 5, E->good ? end_good_ovpal : end_bad_ovpal);
        }
        if (c < 16U) {
            int16_t x = -80 + 8 * (int16_t)c;
            draw_list(end_logo_spr, x > 32 ? 32 : x, 60, 0);
            pose(c < 12U ? 5 : 6);
        } else {
            const uint8_t *p = E->good ? end_good_ov : end_bad_ov;
            for (i = END_OV_T0; *p != 255; p += 3, i++) hw_put_sprite8(p[0], p[1], i, p[2] | 8);
        }
        if (c >= 316U) return 1;
    }
    /* the flowers sway (`AniArt_Ending`): two states of each picture */
    if (E->good && E->map && ((E->phase == 3 && c > 470U && c != 530U) || c > 16U) && (g_frame_counter & 15U) == 0) {
        i = E->phase == 4 ? 2 : 0;
        put_map(i + (E->map == 1), E->scy >> 3, i + (E->map != 1));
        E->map ^= 3;
    }
    animals();
    return 0;
}
