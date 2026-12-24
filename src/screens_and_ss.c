#pragma bank 3
#include "engine.h"
#include "title_isr.h"
#include <string.h>

/* Exposed for PyBoy E2E Verification of Live 360° Special Stage Rotation! */
volatile uint16_t g_ss_rot_angle = 0;

static uint16_t s_mode_timer = 0;
static uint8_t s_ls_sel = 0;
static uint8_t s_ls_top = 0;
static uint8_t s_ls_sound = 0x81;
static uint8_t s_ls_dirty = 1;
static uint8_t s_attract_idx = 0;
/* Title-screen cheat codes: `flag` = CHEAT_* bit to toggle, 0xFE = debug mode, 0xFF = Japanese credits. */
typedef struct { const uint8_t *seq; uint8_t len; uint8_t flag; } CheatCode;
static const uint8_t s_seq_ls[4]    = { J_UP, J_DOWN, J_LEFT, J_RIGHT };
static const uint8_t s_seq_inv[6]   = { J_UP, J_A, J_A, J_DOWN, J_LEFT, J_RIGHT };
static const uint8_t s_seq_lives[6] = { J_A, J_B, J_A, J_B, J_B, J_A };
static const uint8_t s_seq_noen[5]  = { J_B, J_UP, J_A, J_DOWN, J_DOWN };
static const uint8_t s_seq_dbg[8]   = { J_UP, J_B, J_DOWN, J_B, J_LEFT, J_B, J_RIGHT, J_B };
static const uint8_t s_seq_jp[5]    = { J_DOWN, J_DOWN, J_DOWN, J_LEFT, J_RIGHT };
#define N_CHEATS 6
static const CheatCode s_cheat_codes[N_CHEATS] = {
    { s_seq_ls, 4, CHEAT_LEVELSEL }, { s_seq_inv, 6, CHEAT_INVINCIBLE }, { s_seq_lives, 6, CHEAT_LIVES },
    { s_seq_noen, 5, CHEAT_NOENEMY }, { s_seq_dbg, 8, 0xFE }, { s_seq_jp, 5, 0xFF },
};
/* Code progress lives in the enemy-projectile table: unused outside levels and cleared by every act load
   (`boss_and_gimmick_reset`), so the title screen can borrow it without costing WRAM (`l__DATA` is at its limit). */
#define s_cheat_pos ((uint8_t *)g_projs)
static uint8_t s_cred_idx = 0;

static const char *const s_cred_en_role[9] = {
    "SONIC THE HEDGEHOG  ",
    "EXECUTIVE PRODUCER  ",
    "PROJECT MANAGER     ",
    "PRODUCER            ",
    "PROGRAM             ",
    "CHARACTER DESIGN    ",
    "ZONE DESIGN         ",
    "SOUND PRODUCE       ",
    "PRESENTED BY SEGA   "
};
static const char *const s_cred_en_name[9] = {
    "STAFF CREDITS       ",
    "HAYAO NAKAYAMA      ",
    "HISASHI SUZUKI      ",
    "SHINOBU TOYODA      ",
    "YUJI NAKA           ",
    "NAOTO OHSHIMA       ",
    "HIROKAZU YASUHARA   ",
    "MASATO NAKAMURA     ",
    "THANK YOU FOR PLAY! "
};
static const char *const s_cred_jp_name[9] = {
    "JP SECRET CREDITS!  ",
    "HAYAO NAKAYAMA      ",
    "HISASHI SUZUKI      ",
    "SHINOBU TOYODA      ",
    "YU2  (YUJI NAKA)    ",
    "BIG ISLAND (OHSHIMA)",
    "CAROL YAS (YASUHARA)",
    "DREAMS COME TRUE +BO",
    "SONIC TEAM 1991 JP! "
};

/* Live 4KB internal WRAM copy of active `64x64` Special Stage Maze (`l__DATA = 0x1ACD < 0x1F60`, 1.1KB stack free!) */
uint8_t s_ss_ram[4096];
static int16_t s_ss_px = 0;          /* renderer origin: Sonic's position in layout cells (8.8) */
static int16_t s_ss_py = 0;
static int16_t s_ss_vx = 0;          /* obVelX / obVelY (8.8) */
static int16_t s_ss_vy = 0;
static int16_t s_ss_rot_spd = 0x40;  /* v_ssrotate (added to the 16-bit angle each frame) */

/* `09 Sonic in Special Stage.asm` state: position in MD pixels (16.16, obX / obY), ground speed, modes */
int32_t s_ss_x, s_ss_y;
static int16_t s_ss_inertia;
static uint8_t s_ss_air;             /* status_in_air */
uint8_t s_ss_exit;            /* 0 = playing, 1 = spinning up (`SonicSS_ExitStage`), 2 = white fade */
static uint8_t s_ss_touch_id;        /* sonss_touchedblock_id */
static uint8_t s_ss_touch_r, s_ss_touch_c;  /* its padded layout row / column (layout + $20) */
static uint8_t s_ss_to_ud, s_ss_to_r;       /* UP/DOWN and R timeouts */
static uint8_t s_ss_ghost;           /* sonss_ghoststate */
typedef struct { uint8_t id, delay, frame, keep; uint16_t idx; } SsAni;   /* v_ss_animations slot */
#define SS_NANI 8
static SsAni s_ss_ani[SS_NANI];

static const char *const s_ls_names[23] = {
    "GREEN HILL 1", "GREEN HILL 2", "GREEN HILL 3",
    "MARBLE ZONE 1","MARBLE ZONE 2","MARBLE ZONE 3",
    "SPRING YARD 1","SPRING YARD 2","SPRING YARD 3",
    "LABYRINTH 1  ","LABYRINTH 2  ","LABYRINTH 3  ",
    "STAR LIGHT 1 ","STAR LIGHT 2 ","STAR LIGHT 3 ",
    "SCRAP BRAIN 1","SCRAP BRAIN 2","SCRAP BRAIN 3",
    "FINAL ZONE   ","SPECIAL STAGE","SOUND TEST   ",
    "ENDING DEMO  ","TITLE SCREEN "
};

static const uint16_t s_ui_pal[8] = {
    RGB8(16, 32, 108), RGB8(228, 28, 24), RGB8(252, 216, 0),  RGB8(252, 252, 252),
    RGB8(16, 32, 108), RGB8(64, 176, 252),RGB8(252, 216, 0),  RGB8(252, 252, 252)
};

/* Level select colours of the original (`Pal_LevelSel`, `LevSelTextLoad`): the `Art_Text` glyphs (colour 6) in
   white ($EEE, line 4) on black, the selected line in yellow ($0EE, line 3). The window font tiles hold exactly
   those glyph pixels in colour 3 plus a drop shadow in colour 1, so a black colour 1 drops the shadow. Colour 2 is
   only used by the port's ':' (the MD font has none), so it takes the text colour too.
   Palette 6 = selected line, 7 = the rest. */
static const uint16_t s_ls_pal[8] = {
    RGB8(0, 0, 0), RGB8(0, 0, 0), RGB8(255, 255, 0), RGB8(255, 255, 0),
    RGB8(0, 0, 0), RGB8(0, 0, 0), RGB8(222, 255, 255), RGB8(222, 255, 255)
};

static void ls_row_pal(uint8_t row, uint8_t pal) {
    uint8_t a[19];
    memset(a, 0x08 | pal, sizeof a);
    VBK_REG = 1;
    set_win_tiles(1, row, 19, 1, a);
    VBK_REG = 0;
}

/* Repaint the level select: the cursor line only, or every line when s_ls_dirty >= 2 / the list scrolled. */
static void ls_draw(uint8_t prev_sel) {
    if (s_ls_dirty) {
        uint8_t old_top = s_ls_top;
        uint8_t full = (s_ls_dirty >= 2);
        s_ls_dirty = 0;
        if (s_ls_sel < s_ls_top) s_ls_top = s_ls_sel;
        if (s_ls_sel >= s_ls_top + 12) s_ls_top = s_ls_sel - 11;
        if (s_ls_top != old_top || prev_sel == 20 || s_ls_sel == 20) full = 1;

        if (!full) {
            /* Single-frame update: recolour the old and the new selected line (white / yellow) */
            ls_row_pal((uint8_t)(3 + (prev_sel - s_ls_top)), 7);
            ls_row_pal((uint8_t)(3 + (s_ls_sel - s_ls_top)), 6);
        } else {
            uint8_t r;
            char sline[21];
            if (g_debug_unlocked) {
                hw_print_win(1, 1, g_rev_mode ? "LEVEL SELECT DBG R0" : "LEVEL SELECT DBG ON");
            } else if (g_rev_mode) {
                hw_print_win(1, 1, "LEVEL SELECT REV00 ");
            } else {
                hw_print_win(1, 1, "SONIC LEVEL SELECT ");
            }
            for (r = 0; r < 12; r++) {
                uint8_t idx = s_ls_top + r;
                hw_print_win(1, 3 + r, " ");
                if (idx == 19) {
                    char ss_buf[16];
                    memcpy(ss_buf, "SPECIAL STG 1", 13);
                    ss_buf[12] = (char)('1' + (g_cur_ss % 6));
                    ss_buf[13] = '\0';
                    hw_print_win(3, 3 + r, ss_buf);
                } else {
                    hw_print_win(3, 3 + r, s_ls_names[idx]);
                }
            }
            if (s_ls_sel == 20) {
                memcpy(sline, "SOUND 81  A:PLAY   ", 20);
                sline[19] = '\0';
                sline[6] = "0123456789ABCDEF"[(s_ls_sound >> 4) & 0xF];
                sline[7] = "0123456789ABCDEF"[s_ls_sound & 0xF];
                hw_print_win(1, 16, sline);
            } else {
                hw_print_win(1, 16, "UD:LVL LR:ZN A:PLAY");
            }
            ls_row_pal((uint8_t)(3 + (s_ls_sel - s_ls_top)), 6);
            if (s_ls_sel == 20) ls_row_pal(16, 6);   /* sound test number in yellow while selected */
        }
    }
}

static void write_u32_win(uint8_t x_right, uint8_t y, uint32_t val, uint8_t width) {
    char buf[12];
    uint8_t i;
    buf[width] = '\0';
    for (i = 0; i < width; i++) {
        buf[width - 1 - i] = (char)('0' + (val % 10));
        val /= 10;
    }
    hw_print_win(x_right - width + 1, y, buf);
}

static void write_hex16(char *dst, uint16_t v) {
    static const char hx[] = "0123456789ABCDEF";
    dst[0] = hx[(v >> 12) & 0xF];
    dst[1] = hx[(v >> 8) & 0xF];
    dst[2] = hx[(v >> 4) & 0xF];
    dst[3] = hx[v & 0xF];
}

/* ============================================================================================
 * REAL-TIME 360° ROTATING CHAOS EMERALD SPECIAL STAGE RASTERIZER (`09 Sonic in Special Stage.asm`)
 * Uses incremental fixed-point row scanning (`u += cos_a, v -= sin_a` — ZERO inner multiplies!)
 * ============================================================================================ */
static uint8_t ss_is_solid(uint8_t c) {
    return (c >= 0x01 && c <= 0x28) || (c >= 0x29 && c <= 0x30) || (c >= 0x41 && c <= 0x4B);
}

/* block id -> tile / palette, from the original art (tools/ss_tiles.py) */
#include "ss_tiles.h"
/* The renderer's block id -> tile / attribute tables change with `SS_AnimateBlocks`, so they live in RAM. WRAM is
   full: they borrow the level's object table, unused in the special stage (the next act re-creates it). */
#define s_ss_tile_lut ((uint8_t *)(void *)g_objs)
#define s_ss_pal_lut (s_ss_tile_lut + 0x50)

/* `SS_AnimateBlocks` timers / frames: rings (8 frames, 4), 2-frame blocks (8, 2), glass (5, 4), wall blink (8, 8) */
#define s_ssa_time (s_ss_tile_lut + 0xA0)          /* also in the borrowed object table */
#define s_ssa_frame (s_ss_tile_lut + 0xA4)
#define s_ssa_wall (s_ss_tile_lut[0xA8])
static const uint8_t s_ssa_delay[4] = { 7, 7, 4, 7 };
static const uint8_t s_ssa_mask[4] = { 3, 1, 3, 7 };
/* `Map_SS_Glass` frames 0..3 = none, X, XY, Y flip: the CGB attribute flip bits */
static const uint8_t s_ssa_glass_flip[4] = { 0x00, 0x20, 0x60, 0x40 };
/* `SS_Wall_Palettes_VRAM` (sswallpal): walls 1..8 of each colour, 1 = shown in the previous colour's line */
static const uint8_t s_ssa_blink[16] = { 0, 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1 };

static void ss_animate_blocks(void) {
    uint8_t i, k, f;
    /* rotate the square walls: frame (angle / 4) & 15 of `Map_SSWalls` */
    f = (uint8_t)(((uint8_t)(g_ss_rot_angle >> 8) >> 2) & 15U);
    if (f != s_ssa_wall) {
        uint8_t t = ss_wall_tiles[f];
        s_ssa_wall = f;
        for (i = 1; i <= 0x24U; i++) s_ss_tile_lut[i] = t;
    }
    for (k = 0; k < 4; k++) {
        if (s_ssa_time[k]--) continue;
        s_ssa_time[k] = s_ssa_delay[k];
        if (k == 3) s_ssa_frame[3] = (uint8_t)((s_ssa_frame[3] - 1U) & 7U);   /* the blink runs backwards */
        else s_ssa_frame[k] = (uint8_t)((s_ssa_frame[k] + 1U) & s_ssa_mask[k]);
        f = s_ssa_frame[k];
        if (k == 0) {
            s_ss_tile_lut[0x3A] = ss_ring_tiles[f];
        } else if (k == 1) {
            for (i = 0; i < SS_NALT2; i++) {
                uint8_t id = ss_alt_ids[i];
                s_ss_tile_lut[id] = f ? ss_alt_tiles[i] : ss_tile_of[id];
                s_ss_pal_lut[id] = f ? ss_alt_pals[i] : ss_pal_of[id];
            }
        } else if (k == 2) {
            for (i = 0x2D; i <= 0x30U; i++) s_ss_pal_lut[i] = (uint8_t)(ss_pal_of[i] | s_ssa_glass_flip[f]);
        } else {
            uint8_t c, j, id = 2;
            for (c = 0; c < 4; c++, id++) {           /* wall 0 of each colour never blinks */
                for (j = 0; j < 8; j++, id++)
                    s_ss_pal_lut[id] = s_ssa_blink[f + j] ? (uint8_t)((c - 1U) & 3U) : c;
            }
        }
    }
}

extern const uint8_t *g_ss_dma_ptr;
static uint8_t s_ss_dma_raw[1040];

static uint8_t s_ss_field = 0;

static void ss_render_rotating_viewport_field(uint8_t par) {
    uint8_t rot_b = (uint8_t)((g_ss_rot_angle >> 8) & 0xFCU);       /* `andi.b #$FC` as SS_ShowLayout */
    int16_t cos_a = hw_cos(rot_b);
    int16_t sin_a = hw_sin(rot_b);
    uint16_t step_ru = (uint16_t)(sin_a << 2);
    uint16_t step_rv = (uint16_t)(cos_a << 2);
    /* tile (tx, ty) samples the layout at Sonic + R(-angle) * (tx - 9.5, ty - 7.5) cells: the maze turns
       around Sonic at the screen centre (80, 64), one 24 px block per 8 px tile */
    uint16_t row_u = (uint16_t)(s_ss_px - (cos_a << 3) - (cos_a << 1) - (sin_a << 3) + ((cos_a + sin_a) >> 1) + sin_a * par);
    uint16_t row_v = (uint16_t)(s_ss_py + (sin_a << 3) + (sin_a << 1) - (cos_a << 3) + ((cos_a - sin_a) >> 1) + cos_a * par);
    uint8_t *base_t = (uint8_t *)(((uint16_t)s_ss_dma_raw + 15U) & 0xFFF0U);
    uint8_t *pt = base_t + ((uint16_t)par << 5);
    uint8_t *pa = pt + 512U;
    uint8_t rx, ry;

    for (ry = 4; ry != 0; ry--) {
        uint16_t u = row_u;
        uint16_t v = row_v;
        uint8_t *t = pt;
        uint8_t *a = pa;
        for (rx = 5; rx != 0; rx--) {
            uint8_t c;
            c = s_ss_ram[(((uint16_t)(v >> 2)) & 0x0FC0U) | ((uint8_t)(u >> 8) & 63U)];
            *t++ = s_ss_tile_lut[c]; *a++ = s_ss_pal_lut[c];
            u += (uint16_t)cos_a; v -= (uint16_t)sin_a;
            c = s_ss_ram[(((uint16_t)(v >> 2)) & 0x0FC0U) | ((uint8_t)(u >> 8) & 63U)];
            *t++ = s_ss_tile_lut[c]; *a++ = s_ss_pal_lut[c];
            u += (uint16_t)cos_a; v -= (uint16_t)sin_a;
            c = s_ss_ram[(((uint16_t)(v >> 2)) & 0x0FC0U) | ((uint8_t)(u >> 8) & 63U)];
            *t++ = s_ss_tile_lut[c]; *a++ = s_ss_pal_lut[c];
            u += (uint16_t)cos_a; v -= (uint16_t)sin_a;
            c = s_ss_ram[(((uint16_t)(v >> 2)) & 0x0FC0U) | ((uint8_t)(u >> 8) & 63U)];
            *t++ = s_ss_tile_lut[c]; *a++ = s_ss_pal_lut[c];
            u += (uint16_t)cos_a; v -= (uint16_t)sin_a;
        }
        pt += 128;
        pa += 128;
        row_u += step_ru;
        row_v += step_rv;
    }
    g_ss_dma_ptr = base_t;
}

static void ss_render_rotating_viewport(void) {
    s_ss_field = (s_ss_field + 1U) & 3U;
    ss_render_rotating_viewport_field(s_ss_field);
}

/* ============================================================================================
 * SPECIAL STAGE SONIC (`09 Sonic in Special Stage.asm`), in MD pixels: blocks are 24 px, the layout sits at
 * padded row / column $20 (`v_sslayout_base`), Sonic's box covers the 2x2 blocks around (x + 20, y + 68) / 24.
 * ============================================================================================ */
#define SS_ACCEL    0x0C
#define SS_DECEL    0x40
#define SS_MAXSPD   0x800
#define SS_JUMP     0x680
#define SS_GRAVITY  0x2A
#define SS_TIMEOUT  30

static uint8_t ss_cell_rc(uint8_t r, uint8_t c) {       /* padded row / column -> block id (padding = 0) */
    r -= 0x20U;
    c -= 0x20U;
    if (r > 63U || c > 63U) return 0;
    return s_ss_ram[((uint16_t)r << 6) | c];
}

static void ss_set_rc(uint8_t r, uint8_t c, uint8_t id) {
    r -= 0x20U;
    c -= 0x20U;
    if (r <= 63U && c <= 63U) s_ss_ram[((uint16_t)r << 6) | c] = id;
}

/* `SonicSS_FindWall_CheckType`: solid unless blank, 1-Up, or $3A..$4A (rings, emeralds, ghosts) */
/* v / 24 for 0 <= v < 4096 without a division (the SM83 has none): (v / 8) / 3 from a table */
static const uint8_t s_ss_div3[512] = {
#define D3(n) (n) / 3, (n + 1) / 3, (n + 2) / 3, (n + 3) / 3, (n + 4) / 3, (n + 5) / 3, (n + 6) / 3, (n + 7) / 3
#define D3x8(n) D3(n), D3(n + 8), D3(n + 16), D3(n + 24), D3(n + 32), D3(n + 40), D3(n + 48), D3(n + 56)
    D3x8(0), D3x8(64), D3x8(128), D3x8(192), D3x8(256), D3x8(320), D3x8(384), D3x8(448)
#undef D3x8
#undef D3
};
#define SS_DIV24(v) (s_ss_div3[((uint16_t)(v) >> 3) & 511U])
/* remainder (0..23) of a block -> its 8.8 fraction of a layout cell */
static const uint8_t s_ss_frac24[24] = {
    0, 10, 21, 32, 42, 53, 64, 74, 85, 96, 106, 117, 128, 138, 149, 160, 170, 181, 192, 202, 213, 224, 234, 245
};
/* MD pixel coordinate -> renderer origin in layout cells (8.8); block c spans (c + 32) * 24 - 32 .. + 24 */
static int16_t ss_cells(int16_t px, uint8_t org) {
    uint8_t b;
    if (px < 16) px = 16;
    b = SS_DIV24(px - 16);
    return (int16_t)((((int16_t)b - org) << 8) | s_ss_frac24[(uint8_t)(px - 16 - (int16_t)b * 24)]);
}
#define SS_HI(v) ((int16_t)((v) >> 16))

static uint8_t ss_solid(uint8_t id) {
    return (uint8_t)(id && id != 0x28U && (id < 0x3AU || id >= 0x4BU));
}

/* `SonicSS_FindWall`: any of the 4 blocks around (x, y) solid? Remembers the last one (touched block). */
static uint8_t ss_find_wall(int16_t y, int16_t x) {
    uint8_t r = SS_DIV24(y + 68);
    uint8_t c = SS_DIV24(x + 20);
    uint8_t hit = 0, i, id;
    for (i = 0; i < 4; i++) {
        uint8_t rr = (uint8_t)(r + (i >> 1)), cc = (uint8_t)(c + (i & 1));
        id = ss_cell_rc(rr, cc);
        if (ss_solid(id)) {
            s_ss_touch_id = id;
            s_ss_touch_r = rr;
            s_ss_touch_c = cc;
            hit = 1;
        }
    }
    return hit;
}

/* `CalcAngle` (0 = +x, $40 = +y) from a 33-entry atan table per octant */
static const uint8_t s_ss_atan[33] = {
    0, 1, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18,
    19, 20, 21, 22, 23, 24, 25, 25, 26, 27, 28, 29, 29, 30, 31, 31, 32
};
static uint8_t ss_angle(int16_t dx, int16_t dy) {
    uint16_t ax = (uint16_t)(dx < 0 ? -dx : dx), ay = (uint16_t)(dy < 0 ? -dy : dy);
    uint8_t a;
    if (ax == 0 && ay == 0) return 0x40;
    if (ax >= ay) a = s_ss_atan[(uint8_t)(((uint32_t)ay << 5) / ax)];
    else a = (uint8_t)(0x40 - s_ss_atan[(uint8_t)(((uint32_t)ax << 5) / ay)]);
    if (dx < 0) a = (uint8_t)(0x80 - a);
    if (dy < 0) a = (uint8_t)(0 - a);
    return a;
}

/* `SS_FindFreeAnimationSlot` + script start; with no slot free the block is just cleared / kept */
static void ss_ani_start(uint8_t kind, uint8_t r, uint8_t c, uint8_t keep) {
    uint8_t i;
    for (i = 0; i < SS_NANI; i++) {
        if (s_ss_ani[i].id == 0) {
            s_ss_ani[i].id = kind;
            s_ss_ani[i].delay = 0;
            s_ss_ani[i].frame = 0;
            s_ss_ani[i].keep = keep;
            s_ss_ani[i].idx = ((uint16_t)(uint8_t)(r - 0x20U) << 6) | (uint8_t)(c - 0x20U);
            return;
        }
    }
    if (kind == 1 || kind == 3) ss_set_rc(r, c, 0);
    else if (kind == 5) { ss_set_rc(r, c, 0); s_ss_exit = 1; hw_play_sfx(SFX_GOAL); }
    else if (kind == 6) ss_set_rc(r, c, keep);
}

/* `SS_ExecuteAnimationQueue`: 1 ring sparks, 2 bumper, 3 1-Up, 4 R, 5 emerald sparks, 6 glass */
static const uint8_t s_ss_ani_delay[7] = { 0, 5, 7, 5, 7, 5, 1 };
static const uint8_t s_ss_ani_ring[5] = { 0x42, 0x43, 0x44, 0x45, 0 };
static const uint8_t s_ss_ani_bump[5] = { 0x32, 0x33, 0x32, 0x33, 0 };
static const uint8_t s_ss_ani_spark[5] = { 0x46, 0x47, 0x48, 0x49, 0 };
static const uint8_t s_ss_ani_rev[5] = { 0x2B, 0x31, 0x2B, 0x31, 0 };
static const uint8_t s_ss_ani_glass[9] = { 0x4B, 0x4C, 0x4D, 0x4E, 0x4B, 0x4C, 0x4D, 0x4E, 0 };
static void ss_ani_run(void) {
    uint8_t i, id;
    for (i = 0; i < SS_NANI; i++) {
        SsAni *a = &s_ss_ani[i];
        const uint8_t *scr;
        if (!a->id) continue;
        if (a->delay) { a->delay--; continue; }
        a->delay = s_ss_ani_delay[a->id];
        scr = a->id == 1 ? s_ss_ani_ring : a->id == 2 ? s_ss_ani_bump : a->id == 4 ? s_ss_ani_rev
            : a->id == 6 ? s_ss_ani_glass : s_ss_ani_spark;
        id = scr[a->frame++];
        if (id) { s_ss_ram[a->idx] = id; continue; }
        if (a->id == 2) s_ss_ram[a->idx] = 0x25;
        else if (a->id == 4) s_ss_ram[a->idx] = 0x2B;
        else if (a->id == 6) s_ss_ram[a->idx] = a->keep;
        else s_ss_ram[a->idx] = 0;
        if (a->id == 5) { s_ss_exit = 1; hw_play_sfx(SFX_GOAL); }   /* emerald: leave the stage */
        a->id = 0;
    }
}

/* `SonicSS_Move` (MoveLeft / MoveRight / CheckDpadLetGo / AngleSpeed) */
static void ss_move(void) {
    int16_t v = s_ss_inertia;
    int32_t dx, dy;
    uint8_t a;
    if (g_joy & J_LEFT) {
        g_sonic.facing_left = 1;
        if (v > 0) v -= SS_DECEL;
        else { v -= SS_ACCEL; if (v < -SS_MAXSPD) v = -SS_MAXSPD; }
    }
    if (g_joy & J_RIGHT) {
        g_sonic.facing_left = 0;
        if (v < 0) v += SS_DECEL;
        else { v += SS_ACCEL; if (v > SS_MAXSPD) v = SS_MAXSPD; }
    }
    if (!(g_joy & (J_LEFT | J_RIGHT)) && v) {
        if (v > 0) { v -= SS_ACCEL; if (v < 0) v = 0; }
        else { v += SS_ACCEL; if (v > 0) v = 0; }
    }
    s_ss_inertia = v;
    a = (uint8_t)(0U - (((uint8_t)(g_ss_rot_angle >> 8) + 0x20U) & 0xC0U));   /* snapped to 90 degrees */
    dx = dy = 0;                                         /* cos / sin of it are 0 or +-1: no multiply */
    if (a == 0x00) dx = (int32_t)v << 8;
    else if (a == 0x80) dx = -((int32_t)v << 8);
    else if (a == 0x40) dy = (int32_t)v << 8;
    else dy = -((int32_t)v << 8);
    s_ss_x += dx;
    s_ss_y += dy;
    if (ss_find_wall(SS_HI(s_ss_y), SS_HI(s_ss_x))) {
        s_ss_x -= dx;
        s_ss_y -= dy;
        s_ss_inertia = 0;
    }
}

/* `SonicSS_Jump`: off a wall, away from the current "down" */
static void ss_jump(void) {
    uint8_t a;
    if (!(g_joy_pressed & (J_A | J_B))) return;
    a = (uint8_t)(0U - ((uint8_t)(g_ss_rot_angle >> 8) & 0xFCU) - 0x40U);
    s_ss_vx = (int16_t)(((int32_t)hw_cos(a) * SS_JUMP) >> 8);
    s_ss_vy = (int16_t)(((int32_t)hw_sin(a) * SS_JUMP) >> 8);
    s_ss_air = 1;
    hw_play_sfx(SFX_JUMP);
}

/* `SonicSS_Fall`: gravity towards the screen's bottom, stopped per axis by walls */
static void ss_fall(void) {
    uint8_t a = (uint8_t)((g_ss_rot_angle >> 8) & 0xFCU);
    int32_t d0 = (int32_t)(int16_t)(hw_sin(a) * SS_GRAVITY) + ((int32_t)s_ss_vx << 8);   /* |sin| * $2A < 2^15 */
    int32_t d1 = (int32_t)(int16_t)(hw_cos(a) * SS_GRAVITY) + ((int32_t)s_ss_vy << 8);
    if (ss_find_wall(SS_HI(s_ss_y), SS_HI(s_ss_x + d0))) {
        d0 = 0;
        s_ss_vx = 0;
        s_ss_air = 0;
        if (ss_find_wall(SS_HI(s_ss_y + d1), SS_HI(s_ss_x))) { s_ss_vy = 0; return; }
        s_ss_vy = (int16_t)(d1 >> 8);
        return;
    }
    if (ss_find_wall(SS_HI(s_ss_y + d1), SS_HI(s_ss_x + d0))) {
        s_ss_vy = 0;
        s_ss_air = 0;
        s_ss_vx = (int16_t)(d0 >> 8);
        return;
    }
    s_ss_vx = (int16_t)(d0 >> 8);
    s_ss_vy = (int16_t)(d1 >> 8);
    s_ss_air = 1;
}

/* `SonicSS_ChkItems_NonSolidActionBlock`: the block at (x + 32, y + 80) / 24 */
static void ss_items_nonsolid(void) {
    uint8_t r = SS_DIV24(SS_HI(s_ss_y) + 80);
    uint8_t c = SS_DIV24(SS_HI(s_ss_x) + 32);
    uint8_t id = ss_cell_rc(r, c);
    if (id == 0) {
        if (s_ss_ghost) {                                  /* `SonicSS_MakeGhostSolid` */
            if (s_ss_ghost == 2) {
                uint16_t k;
                for (k = 0; k < 4096U; k++) if (s_ss_ram[k] == 0x41U) s_ss_ram[k] = 0x2CU;
            }
            s_ss_ghost = 0;
        }
        return;
    }
    if (id == 0x3A) {                                      /* ring: CollectRing, a continue at 50 */
        ss_ani_start(1, r, c, 0);
        g_hud_dirty = 1;
        if (g_rings < 999) g_rings++;
        if (g_rings >= 100 && !(g_next_ring_life & 2)) {
            g_next_ring_life |= 2;
            if (g_lives < 99) g_lives++;
            hw_play_bgm(BGM_EXTRALIFE);
        } else if (g_rings >= 200 && !(g_next_ring_life & 4)) {
            g_next_ring_life |= 4;
            if (g_lives < 99) g_lives++;
            hw_play_bgm(BGM_EXTRALIFE);
        } else {
            hw_play_sfx(SFX_RING);
        }
        if (g_rings >= 50 && !(g_next_ring_life & 1)) {
            g_next_ring_life |= 1;
            g_continues++;
            hw_play_sfx(SFX_CONTINUE);
        }
    } else if (id == 0x28) {                               /* 1-Up */
        ss_ani_start(3, r, c, 0);
        if (g_lives < 99) g_lives++;
        g_hud_dirty = 1;
        hw_play_bgm(BGM_EXTRALIFE);
    } else if (id >= 0x3B && id <= 0x40) {                 /* Chaos Emerald (colour = id - $3B) */
        ss_ani_start(5, r, c, 0);
        g_emeralds |= (uint8_t)(1U << (id - 0x3BU));
        g_ss_got_emerald = 1;
        hw_play_bgm(BGM_EMERALD);
    } else if (id == 0x41) {
        s_ss_ghost = 1;                                    /* passed a ghost block */
    } else if (id == 0x4A) {
        if (s_ss_ghost == 1) s_ss_ghost = 2;               /* then its invisible trigger */
    }
}

/* `SonicSS_ChkItems_SolidActionBlock`: the block the wall checks touched this frame */
static void ss_items_solid(void) {
    uint8_t id = s_ss_touch_id, r = s_ss_touch_r, c = s_ss_touch_c;
    if (!id) {
        if (s_ss_to_ud) s_ss_to_ud--;
        if (s_ss_to_r) s_ss_to_r--;
        return;
    }
    if (id == 0x25) {                                      /* bumper: thrown away from its centre at $700 */
        int16_t dx = (int16_t)((int16_t)c * 24 - 20 - (int16_t)(s_ss_x >> 16));
        int16_t dy = (int16_t)((int16_t)r * 24 - 68 - (int16_t)(s_ss_y >> 16));
        uint8_t a = ss_angle(dx, dy);
        s_ss_vx = (int16_t)(((int32_t)hw_cos(a) * -0x700) >> 8);
        s_ss_vy = (int16_t)(((int32_t)hw_sin(a) * -0x700) >> 8);
        s_ss_air = 1;
        ss_ani_start(2, r, c, 0);
        hw_play_sfx(SFX_BUMPER);
    } else if (id == 0x27) {                               /* GOAL */
        s_ss_exit = 1;
        hw_play_sfx(SFX_GOAL);
    } else if (id == 0x29 || id == 0x2A) {                 /* UP doubles / DOWN halves the spin once */
        if (s_ss_to_ud) return;
        s_ss_to_ud = SS_TIMEOUT;
        if (id == 0x29 && (s_ss_rot_spd & 0x40)) { s_ss_rot_spd <<= 1; ss_set_rc(r, c, 0x2A); }
        else if (id == 0x2A && !(s_ss_rot_spd & 0x40)) { s_ss_rot_spd >>= 1; ss_set_rc(r, c, 0x29); }
        hw_play_sfx(SFX_SSITEM);
    } else if (id == 0x2B) {                               /* R reverses the spin */
        if (s_ss_to_r) return;
        s_ss_to_r = SS_TIMEOUT;
        ss_ani_start(4, r, c, 0);
        s_ss_rot_spd = -s_ss_rot_spd;
        hw_play_sfx(SFX_SSITEM);
    } else if (id >= 0x2D && id <= 0x30) {                 /* glass: blue, green, yellow, pink, gone */
        ss_ani_start(6, r, c, (uint8_t)(id == 0x30 ? 0 : id + 1));
        hw_play_sfx(SFX_SSGLASS);
    }
}

/* `WhiteOut_ToWhite`-like fade of BG palettes 0..6, step 0 (the palettes themselves) .. 15 */
static void white_fade(const uint16_t *pals, uint8_t step) {
    uint16_t buf[28];
    uint8_t i;
    if (step > 15) step = 15;
    for (i = 0; i < 28; i++) {
        uint16_t c = pals[i];
        uint8_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        r = (uint8_t)(r + (((31 - r) * step) >> 4));
        g = (uint8_t)(g + (((31 - g) * step) >> 4));
        b = (uint8_t)(b + (((31 - b) * step) >> 4));
        buf[i] = (uint16_t)(r | (g << 5) | ((uint16_t)b << 10));
    }
    set_bkg_palette(0, 7, buf);
}

/* One `SonicSpecial` frame. */
static void ss_sonic_step(void) {
    s_ss_touch_id = 0;
    if (s_ss_exit) {                                       /* `SonicSS_ExitStage`: spin up to $1800 */
        if (s_ss_exit == 1) {
            s_ss_rot_spd += 0x40;
            if (s_ss_rot_spd == 0x1800) s_ss_exit = 2;
        }
    } else {
        if (!s_ss_air) ss_jump();
        ss_move();
        ss_fall();
        ss_items_nonsolid();
        ss_items_solid();
        s_ss_x += (int32_t)s_ss_vx << 8;                   /* SpeedToPos */
        s_ss_y += (int32_t)s_ss_vy << 8;
    }
    g_ss_rot_angle = (uint16_t)(g_ss_rot_angle + (uint16_t)s_ss_rot_spd);
    ss_ani_run();
    /* renderer origin: layout cell of Sonic's centre, 8.8 (block c spans x = (c + 32) * 24 - 32 .. + 24) */
    s_ss_px = ss_cells(SS_HI(s_ss_x), 30);                 /* ((x - 736) << 8) / 24 */
    s_ss_py = ss_cells(SS_HI(s_ss_y) + 48, 30);            /* ((y - 688) << 8) / 24 */
}

/* ============================================================================================
 * MODE INITIALIZER (`screens_init_mode`)
 * ============================================================================================ */
void screens_init_mode(uint8_t mode) BANKED {
    s_mode_timer = 0;
    if (LCDC_REG & LCDCF_OBJ16) title_exit();   /* leaving the animated title screen */
    g_oam_next = 0;
    hw_clear_remaining_oam();

    if (mode != GM_SEGA) {
        hw_stop_sega_chant();
    }

    if (mode == GM_SEGA) {
        if (g_frame_counter > 0) {
            hw_load_fullscreen_screen(0);
        }
        if (!g_sega_pcm_playing) {
            hw_start_sega_chant();
        }
    } else if (mode == GM_TITLE) {
        memset(s_cheat_pos, 0, N_CHEATS);
        title_init();
        hw_play_bgm(BGM_TITLE);
    } else if (mode == GM_LEVEL_SELECT) {
        s_ls_sel = g_cur_act < 19 ? g_cur_act : 0;
        s_ls_top = 0;
        s_ls_dirty = 2; /* Single clean initial paint */
        hw_load_win_font();                       /* the STP card borrowed the font slots */
        set_bkg_palette(6, 2, s_ls_pal);
        hw_fill_win_rect(0, 0, 20, 18, 80);       /* plain black screen, as the original */
        ls_draw(s_ls_sel);                        /* at once: no all-black frame before the first repaint */
        WX_REG = 7;
        WY_REG = 0;
        hw_play_bgm(BGM_TITLE);
    } else if (mode == GM_LEVEL) {
        g_demo_pos = 0;
        g_demo_btn = 0;
        g_demo_btn_timer = 0;
        hw_load_act(g_cur_act);
    } else if (mode == GM_ACT_CLEAR) {
        uint16_t secs = g_level_frames / 60;
        if (secs < 30) g_time_bonus = 50000U;
        else if (secs < 45) g_time_bonus = 10000U;
        else if (secs < 60) g_time_bonus = 5000U;
        else if (secs < 90) g_time_bonus = 4000U;
        else if (secs < 120) g_time_bonus = 3000U;
        else if (secs < 180) g_time_bonus = 2000U;
        else g_time_bonus = 1000U;
        g_ring_bonus = g_rings * 100U;

        /* original "SONIC HAS PASSED" card (object 3A) in a band at the bottom, the act visible above it */
        card_got_show((uint8_t)(g_cur_act % 3), g_score, g_time_bonus, g_ring_bonus);
        hw_play_bgm(BGM_ACTCLEAR);
        s_mode_timer = sys_time + 180U;          /* VBlank time of the first tally step (`Got_Wait`: 3 s) */
        g_act_clear_done = 1;                    /* 1 = waiting / counting, 2 = post-tally wait */
    } else if (mode == GM_SPECIAL_STAGE) {
        uint16_t mi;
        uint8_t k, ss;
        int16_t sx, sy;
        /* `SS_Load`: take the next stage in turn (`v_lastspecial`), skipping those whose emerald is held */
        for (k = 0; k < 6 && (g_emeralds & 0x3F) != 0x3F && (g_emeralds & (1U << g_cur_ss)); k++)
            g_cur_ss = (uint8_t)((g_cur_ss + 1U) % 6U);
        ss = g_cur_ss;
        g_cur_ss = (uint8_t)((ss + 1U) % 6U);
        hw_load_special_stage_vram(ss, &sx, &sy);
        VBK_REG = 0;
        set_bkg_data(0, SS_NTILES, ss_tiles);      /* the blocks, drawn from the original art */
        set_bkg_palette(0, 7, ss_pals);
        memcpy(s_ss_tile_lut, ss_tile_of, 0x4F);
        memcpy(s_ss_pal_lut, ss_pal_of, 0x4F);
        memset(s_ssa_time, 0, 4);
        memset(s_ssa_frame, 0, 4);
        s_ssa_wall = 0xFF;
        hw_copy_ss_maze(ss, s_ss_ram);
        for (mi = 0; mi < 4096U; mi++) {
            if (s_ss_ram[mi] > 0x4EU) s_ss_ram[mi] = 0;
        }
        s_ss_x = (int32_t)sx << 16;
        s_ss_y = (int32_t)sy << 16;
        s_ss_vx = s_ss_vy = s_ss_inertia = 0;
        s_ss_air = 1;                              /* starts falling (`SonicSS_Main` sets in-air) */
        s_ss_exit = 0;
        s_ss_to_ud = s_ss_to_r = s_ss_ghost = 0;
        memset(s_ss_ani, 0, sizeof s_ss_ani);
        g_rings = 0;
        g_next_ring_life = 0;
        g_ss_got_emerald = 0;
        g_ss_rot_angle = 0;
        s_ss_rot_spd = 0x40;                       /* `ss_rotatespeed` */
        g_sonic.facing_left = 0;
        hw_play_bgm(BGM_SS);
        ss_sonic_step();
        ss_animate_blocks();
        ss_render_rotating_viewport_field(0);
        ss_render_rotating_viewport_field(1);
        ss_render_rotating_viewport_field(2);
        ss_render_rotating_viewport_field(3);
    } else if (mode == GM_SS_RESULTS) {
        g_ring_bonus = g_rings * 100U;
        hw_play_bgm(BGM_ACTCLEAR);
        ssr_show();
        s_mode_timer = sys_time + 180U;          /* `SSR_Wait`: 3 s before the tally */
        g_act_clear_done = 1;                    /* 1 waiting / counting, 2 wait before leaving, 3 before the continue,
                                                    4 mini Sonic shown */
    } else if (mode == GM_CONTINUE) {
        set_bkg_palette(7, 1, s_ui_pal);
        hw_show_transition_card("CONTINUE", "PRESS START", 0);
        hw_play_bgm(BGM_CONTINUE);
    } else if (mode == GM_GAME_OVER) {
        sram_save_progress();
        set_bkg_palette(7, 1, s_ui_pal);
        hw_show_transition_card("GAME OVER", "TRY AGAIN", 0);
        hw_play_bgm(BGM_GAMEOVER);
    } else if (mode == GM_ENDING) {
        sram_save_progress();
        g_cur_act = 19; /* Authentic Green Hill Blooming Flowers Ending Zone! */
        hw_load_act(19);
        hw_play_bgm(BGM_ENDING);
        if ((g_emeralds & 0x3F) == 0x3F) {
            emerald_load_sprites(0);
            hw_print_win(0, 0, "GOT ALL 6 EMERALDS  ");
            hw_print_win(0, 1, "THANKS FOR PLAYING  ");
        } else {
            hw_print_win(0, 0, "SONIC THE HEDGEHOG  ");
            hw_print_win(0, 1, "EGGMAN  TRY AGAIN   ");
        }
    } else if (mode == GM_CREDITS) {
        s_cred_idx = 0;
        sram_save_progress();
        hw_load_fullscreen_screen(2); /* Real converted Sonic 1 Ending/Credits Montage! */
        set_bkg_palette(7, 1, s_ui_pal);
        hw_print_win(0, 0, s_cred_en_role[0]);
        hw_print_win(0, 1, g_jp_credits ? s_cred_jp_name[0] : s_cred_en_name[0]);
        WX_REG = 7;
        WY_REG = 128;
        hw_play_bgm(BGM_CREDITS);
    } else if (mode == GM_TRY_AGAIN) {
        /* `TryAgainEnd`: the text on a plain black screen, Eggman and the emeralds are sprites */
        hw_load_win_font();
        set_bkg_palette(6, 2, s_ls_pal);
        hw_fill_win_rect(0, 0, 20, 18, 80);
        WX_REG = 7;
        WY_REG = 0;
        emerald_load_sprites(1);
        if ((g_emeralds & 0x3F) == 0x3F) hw_print_win(8, 4, "END");
        else hw_print_win(5, 4, "TRY AGAIN");
    }
}

/* ============================================================================================
 * PER-FRAME MODE STEP (`screens_update_mode`)
 * ============================================================================================ */
void screens_update_mode(uint8_t mode) BANKED {
    static const uint8_t s_attract_acts[4] = { 0, 3, 6, 12 }; /* GHZ1 -> MZ1 -> SYZ1 -> SLZ1 */

    /* 1. SEGA Boot Screen + Hardware 15 kHz Wave-RAM Choir Voice (`sega.wav`) -> Title Screen */
    if (mode == GM_SEGA) {
        s_mode_timer++;
        if ((g_joy_pressed & (J_START | J_A | J_SELECT)) || (!g_sega_pcm_playing && s_mode_timer >= 98)) {
            hw_stop_sega_chant();
            g_cur_act = 0;
            g_next_mode = GM_TITLE;
        }
        return;
    }

    /* 2. Title Screen: START begins a new game at Green Hill 1 (or opens the Level Select once its code was entered);
          cheat codes are typed on the D-pad / A / B while the title is up; 4-zone attract demo after 7 s. */
    if (mode == GM_TITLE) {
        title_update();
        s_mode_timer++;
        if (g_joy_pressed) {
            uint8_t c;
            s_mode_timer = 0;                       /* any input restarts the attract-mode countdown */
            for (c = 0; c < N_CHEATS; c++) {
                const CheatCode *k = &s_cheat_codes[c];
                uint8_t pos = s_cheat_pos[c];
                if (g_joy_pressed == k->seq[pos]) {
                    if (++pos == k->len) {
                        pos = 0;
                        if (k->flag == 0xFF) {                      /* Japanese credits names */
                            g_jp_credits = !g_jp_credits;
                            set_interrupts(VBL_IFLAG | TIM_IFLAG);   /* the title LYC handler reads SRAM bank 1 */
                            sram_save_progress();
                            set_interrupts(VBL_IFLAG | TIM_IFLAG | LCD_IFLAG);
                            hw_play_sfx(SFX_ENTERSPEC);
                        } else if (k->flag == 0xFE) {               /* debug mode */
                            g_debug_unlocked = 1;
                            hw_play_sfx(SFX_GIANTRING);
                        } else {
                            g_cheats ^= k->flag;
                            hw_play_sfx((g_cheats & k->flag) ? SFX_RING : SFX_SWITCH);
                        }
                    }
                } else {
                    pos = (uint8_t)(g_joy_pressed == k->seq[0]);
                }
                s_cheat_pos[c] = pos;
            }
        }
        if (g_joy_pressed & J_START) {
            if ((g_joy & J_B) && (g_joy & J_A)) g_debug_unlocked = 1;
            if (g_cheats & CHEAT_LEVELSEL) {
                hw_play_sfx(SFX_RING);
                g_next_mode = GM_LEVEL_SELECT;
            } else {
                g_demo_mode = 0;
                g_checkpoint_active = 0;
                g_score = 0;
                g_rings = 0;
                g_lives = 3;
                g_emeralds = 0;                 /* `PlayLevel`: a new game starts with no emeralds */
                g_cur_ss = 0;
                g_cur_act = 0;
                g_next_mode = GM_LEVEL;
            }
            return;
        }
        if (s_mode_timer >= 480) {   /* ~6.3 s of title after the SONIC TEAM card and fade-in (GM_Title: 376 frames) */
            g_demo_mode = 1;
            g_demo_timer = 540;
            g_cur_act = s_attract_acts[s_attract_idx & 3];
            s_attract_idx = (s_attract_idx + 1) & 3;
            g_checkpoint_active = 0;
            g_next_mode = GM_LEVEL;
        }
        return;
    }

    /* 3. Start-of-Game Interactive Level Select + Special Stage Picker + 68-Track Sound Test + Debug Toggle */
    if (mode == GM_LEVEL_SELECT) {
        uint8_t prev_sel = s_ls_sel;
        if (g_joy_pressed & J_UP) {
            s_ls_sel = (s_ls_sel == 0) ? 22 : (s_ls_sel - 1);
            hw_play_sfx(SFX_SWITCH);
            if (!s_ls_dirty) s_ls_dirty = 1;
        } else if (g_joy_pressed & J_DOWN) {
            s_ls_sel = (s_ls_sel + 1) % 23;
            hw_play_sfx(SFX_SWITCH);
            if (!s_ls_dirty) s_ls_dirty = 1;
        } else if (s_ls_sel < 19 && (g_joy_pressed & (J_LEFT | J_RIGHT))) {
            if (g_joy_pressed & J_RIGHT) {
                s_ls_sel = (uint8_t)((s_ls_sel + 3 <= 18) ? (s_ls_sel + 3) : 0);
            } else {
                s_ls_sel = (uint8_t)((s_ls_sel >= 3) ? (s_ls_sel - 3) : 18);
            }
            hw_play_sfx(SFX_SWITCH);
            if (!s_ls_dirty) s_ls_dirty = 1;
        } else if (s_ls_sel == 19 && (g_joy_pressed & (J_LEFT | J_RIGHT))) {
            if (g_joy_pressed & J_RIGHT) g_cur_ss = (g_cur_ss + 1) % 6;
            else g_cur_ss = (g_cur_ss == 0) ? 5 : (g_cur_ss - 1);
            hw_play_sfx(SFX_SWITCH);
            s_ls_dirty = 2;
        } else if (g_joy_pressed & J_SELECT) {
            g_debug_unlocked = !g_debug_unlocked;
            hw_play_sfx(SFX_GIANTRING);
            s_ls_dirty = 2;
        } else if (s_ls_sel != 20 && (g_joy_pressed & J_B)) {
            g_rev_mode = !g_rev_mode;
            sram_save_progress();
            hw_play_sfx(SFX_SWITCH);
            s_ls_dirty = 2;
        } else if (s_ls_sel == 20 && (g_joy_pressed & (J_LEFT | J_RIGHT | J_A | J_B))) {
            if (g_joy_pressed & J_LEFT) s_ls_sound = (s_ls_sound <= 0x81) ? 0xD0 : (s_ls_sound - 1);
            if (g_joy_pressed & J_RIGHT) s_ls_sound = (s_ls_sound >= 0xD0) ? 0x81 : (s_ls_sound + 1);
            if (g_joy_pressed & (J_A | J_B)) {
                if (s_ls_sound <= 0x93) hw_play_bgm(s_ls_sound);
                else hw_play_sfx(s_ls_sound);
            }
            s_ls_dirty = 2;
        } else if (g_joy_pressed & (J_START | J_A)) {
            g_demo_mode = 0;
            g_checkpoint_active = 0;
            g_score = 0;
            g_rings = 0;
            g_lives = 3;
            hw_play_sfx(SFX_RING);
            if (s_ls_sel < 19) {
                g_emeralds = 0;                 /* `PlayLevel` */
                g_cur_ss = 0;
                g_cur_act = s_ls_sel;
                g_next_mode = GM_LEVEL;
                return;
            } else if (s_ls_sel == 19) {
                g_next_mode = GM_SPECIAL_STAGE;
                return;
            } else if (s_ls_sel == 21) {
                g_next_mode = GM_ENDING;
                return;
            } else if (s_ls_sel == 22) {
                g_next_mode = GM_TITLE;
                return;
            }
        }

        ls_draw(prev_sel);
        return;
    }

    /* 4. Live Half-Scale Level Gameplay (`GM_LEVEL`) */
    if (mode == GM_LEVEL) {
        g_oam_next = 0;
        /* Consume elapsed 60 Hz VBlank ticks; gameplay can miss frames while VBlank time still advances. */
        {
            uint8_t elapsed_vblanks;
            __critical {
                elapsed_vblanks = g_invinc_vblanks_pending;
                g_invinc_vblanks_pending = 0;
            }
            if (elapsed_vblanks && g_sonic.invinc > 0) {
                if (elapsed_vblanks >= g_sonic.invinc) {
                    g_sonic.invinc = 0;
                    hw_play_bgm(g_ram_act.music_id);
                } else {
                    g_sonic.invinc -= elapsed_vblanks;
                }
            }
        }
        physics_update_level();
        if (g_next_mode != GM_LEVEL) {
            hw_clear_remaining_oam();
            return;
        }
        if (g_win_font && !g_paused && !g_debug_active) {    /* pause / debug text used the font: HUD back */
            hw_load_hud_tiles();
            g_hud_dirty = 1;
        }
        SCX_REG = (uint8_t)(g_cam_x >> 1);
        SCY_REG = (uint8_t)(g_cam_y >> 1);
        /* Paused: no object runs (badniks, platforms, boss, lost rings all freeze, as `PauseGame` stops every
           object) and the sprite table keeps the last frame's picture. */
        if (!g_paused) {
            objects_update_and_draw();
            hw_clear_remaining_oam();
        }

        if (g_debug_active) {
            char dbg_row[21];
            memcpy(dbg_row, "DBG X0000 Y0000 ITM0", 20);
            dbg_row[20] = '\0';
            write_hex16(&dbg_row[5], (uint16_t)g_sonic.x);
            write_hex16(&dbg_row[11], (uint16_t)g_sonic.y);
            dbg_row[19] = (char)('0' + (g_debug_item & 7));
            hw_print_win(0, 0, dbg_row);
        } else if (g_hud_dirty && !g_paused) {
            g_hud_dirty = 0;
            hw_update_hud_deferred();
        }
        return;
    }

    /* 5. Act Clear Bonus Tally (`GM_ACT_CLEAR`), timed as object 3A (`Got_Wait` / `Got_Bonus`): 3 s with the card
       up, then each remaining bonus ticks down by 100 a frame into the score with a "blip" every 4th frame, a
       "ka-ching" when both are empty, and 3 s more before the next act. That leaves the act clear jingle room to
       play to its end (the old 500-a-frame count and 72-frame exit cut it off). */
    if (mode == GM_ACT_CLEAR) {
        /* Timed in VBlanks (`sys_time`), not in passes of this loop: redrawing the numbers makes a pass take two
           frames, which doubled every wait and the count. `s_mode_timer` = VBlank time of the next step. */
        if (g_act_clear_done != 2) {
            uint8_t changed = 0;
            while ((int16_t)(sys_time - s_mode_timer) >= 0) {
                if (g_time_bonus || g_ring_bonus) {
                    if (g_time_bonus) { g_time_bonus -= 100; add_score_points(100); }
                    if (g_ring_bonus) { g_ring_bonus -= 100; add_score_points(100); }
                    changed = 1;
                    if ((s_mode_timer & 3) == 0 && (g_time_bonus || g_ring_bonus)) hw_play_sfx(SFX_SWITCH);
                    s_mode_timer++;
                }
                if (!g_time_bonus && !g_ring_bonus) {
                    hw_play_sfx(SFX_CASH);
                    sram_save_progress();
                    g_act_clear_done = 2;
                    s_mode_timer = sys_time + 180U;              /* Got_Wait (3 s) after the tally */
                    break;
                }
            }
            if (changed) card_got_numbers(g_score, g_time_bonus, g_ring_bonus);
            return;
        }
        if ((int16_t)(sys_time - s_mode_timer) >= 0) {
            g_checkpoint_active = 0;
            if (g_signpost_passed == 3) {                    /* `Got_ChkSS` (`f_bigring`): special stage first; its */
                hw_play_sfx(SFX_ENTERSPEC);                  /* results screen moves on to the next act */
                g_next_mode = GM_SPECIAL_STAGE;
            } else if (g_cur_act < 18) {
                g_cur_act++;
                g_next_mode = GM_LEVEL;
            } else {
                g_next_mode = GM_ENDING;
            }
        }
        return;
    }

    /* 6. Special Stage (`GM_Special` + object 09): Sonic in MD pixels, the maze drawn turning around him */
    if (mode == GM_SPECIAL_STAGE) {
        if (g_joy_pressed & J_SELECT) {
            g_next_mode = GM_LEVEL_SELECT;
            return;
        }
        ss_sonic_step();
        ss_animate_blocks();
        if (s_ss_exit == 2) {                       /* `SS_Finish`: one second fading to white, then results */
            if (!(s_mode_timer & 3U)) white_fade(ss_pals, (uint8_t)(s_mode_timer >> 2));   /* only when it steps */
            if (++s_mode_timer >= 60U) {
                g_next_mode = GM_SS_RESULTS;
                return;
            }
        }
        ss_render_rotating_viewport();

        /* Render Spinning Half-Scale Sonic at Playfield Center `(80, 64)`! */
        g_oam_next = 0;
        g_sonic.x = 160;
        g_sonic.y = 128;
        g_cam_x = 0;
        g_cam_y = 0;
        g_sonic.anim = ANI_ROLL;
        hw_step_sonic_anim();
        hw_draw_sonic_sprite();
        hw_clear_remaining_oam();

        if (g_hud_dirty) {
            g_hud_dirty = 0;
            hw_update_hud();
        }
        return;
    }

    /* 7. Special Stage Results Screen (`GM_SS_RESULTS` — `7E Special Stage Results.asm`) */
    if (mode == GM_SS_RESULTS) {
        /* timed in VBlanks (`sys_time`), like the end-of-act card */
        uint8_t skip = (uint8_t)(g_joy_pressed & (J_START | J_A));
        if (g_act_clear_done == 4) ssr_mini_sonic();
        if (g_act_clear_done == 1) {
            uint8_t changed = 0;
            if (skip) {
                add_score_points(g_ring_bonus);
                g_ring_bonus = 0;
                changed = 1;
                s_mode_timer = sys_time;
            }
            while ((int16_t)(sys_time - s_mode_timer) >= 0) {
                if (g_ring_bonus) {                          /* `SSR_RingBonus`: 100 points a frame */
                    g_ring_bonus -= 100;
                    add_score_points(100);
                    changed = 1;
                    if ((s_mode_timer & 3) == 0) hw_play_sfx(SFX_SWITCH);
                    s_mode_timer++;
                } else {
                    hw_play_sfx(SFX_CASH);
                    sram_save_progress();
                    g_act_clear_done = g_rings >= 50 ? 3 : 2;
                    s_mode_timer = sys_time + (g_rings >= 50 ? 60U : 180U);
                    break;
                }
            }
            if (changed) ssr_numbers();
        } else if (skip || (int16_t)(sys_time - s_mode_timer) >= 0) {
            if (g_act_clear_done == 3) {                     /* `SSR_Continue` */
                hw_play_sfx(SFX_CONTINUE);
                g_act_clear_done = 4;
                s_mode_timer = sys_time + 360U;
            } else {
                hw_play_sfx(SFX_ENTERSPEC);
                ssr_white_out();
                g_checkpoint_active = 0;
                if (g_cur_act < 18) g_cur_act++;
                g_next_mode = GM_LEVEL;
            }
        }
        return;
    }

    /* 8. Continue / Game Over / Ending Sequence / Staff Credits */
    if (mode == GM_CONTINUE) {
        char cbuf[2];
        s_mode_timer++;
        cbuf[0] = (char)('9' - ((s_mode_timer / 60) % 10));
        cbuf[1] = '\0';
        hw_print_win(9, 13, cbuf);
        if (g_joy_pressed & (J_START | J_A)) g_next_mode = GM_LEVEL;
        else if (s_mode_timer >= 600) g_next_mode = GM_GAME_OVER;
        return;
    }

    if (mode == GM_GAME_OVER) {
        s_mode_timer++;
        if (s_mode_timer >= 180 || (g_joy_pressed & (J_START | J_A))) {
            g_next_mode = GM_TITLE;
        }
        return;
    }

    if (mode == GM_ENDING) {
        int16_t old_cx = g_cam_x;
        s_mode_timer++;
        g_oam_next = 0;
        if (s_mode_timer < 180) {
            g_sonic.x += 2;
            g_cam_x += 2;
            hw_stream_viewport_delta(old_cx, g_cam_y);
            SCX_REG = (uint8_t)(g_cam_x >> 1);
            g_sonic.anim = ANI_RUN;
        } else {
            g_sonic.anim = ANI_WAIT;
            if ((g_emeralds & 0x3F) == 0x3F) {
                /* Good ending (`EndSonic` / `EndChaos`): the emeralds leave Sonic's hands and circle ever faster above
                   him, the screen flashes white and they are gone */
                uint16_t t = s_mode_timer - 180U;
                if (t < 346U) {
                    uint8_t up = t > 48U ? 24 : (uint8_t)(t >> 1);
                    g_sonic.anim = ANI_LOOKUP;
                    emerald_circle((g_sonic.x - g_cam_x) >> 1, ((g_sonic.y - g_cam_y) >> 1) - up, t, 0);
                }
                if (t == 270U) {                         /* palette 7 (text, bottom cells) goes white with the rest */
                    uint16_t w[4];
                    w[0] = w[1] = w[2] = w[3] = 0x7FFF;
                    set_bkg_palette(7, 1, w);
                } else if (t == 380U) hw_set_hud_palette(g_ram_vset.bg_pal[0]);
                if (t >= 256U && t <= 286U) {
                    if (!(t & 1U)) white_fade(g_ram_vset.bg_pal, (uint8_t)((t - 256U) >> 1));
                } else if (t >= 346U && t <= 406U) {
                    if (!(t & 3U)) white_fade(g_ram_vset.bg_pal, (uint8_t)((406U - t) >> 2));
                }
            } else {
                /* Eggman juggling uncollected Chaos Emeralds (`8B Try Again & End Eggman.asm`)! */
                eggman_draw(126, 68 - ((s_mode_timer >> 2) & 3), 0);
            }
        }
        if (s_mode_timer < 436U || s_mode_timer > 586U) hw_step_palette_cycle();    /* not over the white flash */
        hw_step_sonic_anim();
        hw_draw_sonic_sprite();
        hw_clear_remaining_oam();
        if (s_mode_timer >= ((g_emeralds & 0x3F) == 0x3F ? 660U : 260U) || (g_joy_pressed & (J_START | J_A))) {
            g_next_mode = GM_CREDITS;
        }
        return;
    }

    if (mode == GM_CREDITS) {
        s_mode_timer++;
        if (s_mode_timer >= 44 || (g_joy_pressed & J_B)) {
            s_mode_timer = 0;
            s_cred_idx++;
            if (s_cred_idx >= 9) {
                g_next_mode = GM_TRY_AGAIN;
                return;
            }
            hw_print_win(0, 0, s_cred_en_role[s_cred_idx]);
            hw_print_win(0, 1, g_jp_credits ? s_cred_jp_name[s_cred_idx] : s_cred_en_name[s_cred_idx]);
        }
        if (g_joy_pressed & (J_START | J_A)) {
            g_next_mode = GM_TRY_AGAIN;
        }
        return;
    }

    /* 9. Authentic Post-Credits `"END"` vs `"TRY AGAIN"` Screen (`8B Try Again & End Eggman.asm`) */
    if (mode == GM_TRY_AGAIN) {
        s_mode_timer++;
        g_oam_next = 0;
        if ((g_emeralds & 0x3F) != 0x3F) {
            /* Dr. Eggman juggling the emeralds you missed (`8C`) */
            eggman_draw(80, 96, 0);
            emerald_juggle(80, 90, s_mode_timer);
        } else {
            emerald_circle(80, 88, s_mode_timer << 1, 1);
        }
        hw_clear_remaining_oam();
        if (s_mode_timer >= 900 || (g_joy_pressed & (J_START | J_A))) {
            g_next_mode = GM_TITLE;
        }
    }
}
