#pragma bank 127
#include "engine.h"
#include <stddef.h>
#include <string.h>

/* ============================================================================================
 * Bank 123: Complete Engine Subsystems from `vendor/s1disasm/_inc/`:
 *   1. `_inc/DynamicLevelEvents.asm` (`DLE_GHZ1..DLE_FZ` dynamic arena locks & water events)
 *   2. `_inc/Oscillatory Routines.asm` (`OscillateNumInit` & `OscillateNumDo` 16-channel bank)
 *   3. `_incObj/sub AddPoints.asm` (`50,000`-point Extra Life + Live Top Score `v_topscore`)
 *   4. Battery-Backed MBC5 `32 KB` SRAM Save Persistence (`$A000..$A01F`)
 * ============================================================================================ */

typedef struct {
    uint32_t magic;         /* 'S1GB' = 0x42473153UL */
    uint32_t high_score;
    uint8_t best_emeralds;
    uint8_t unlocked_act;
    uint8_t rev_mode;
    uint8_t jp_credits;
    uint32_t checksum;
} SramSaveBlock;

static uint32_t calc_sram_checksum(const SramSaveBlock *b) {
    return b->magic ^ b->high_score ^
           ((uint32_t)b->best_emeralds << 24) ^
           ((uint32_t)b->unlocked_act << 16) ^
           ((uint32_t)b->rev_mode << 8) ^
           (uint32_t)b->jp_credits ^ 0xA55A5AA5UL;
}

void sram_load_or_init(void) BANKED {
    SramSaveBlock *sram = (SramSaveBlock *)0xA000;
    ENABLE_RAM;
    rRAMB = 0;
    if (sram->magic == 0x42473153UL && sram->checksum == calc_sram_checksum(sram)) {
        g_high_score = sram->high_score;
        g_unlocked_act = sram->unlocked_act;
        g_rev_mode = sram->rev_mode & 1;
        g_jp_credits = sram->jp_credits & 1;
    } else {
        /* Authentic Sonic 1 initial top score (`v_topscore = 50000` -> `500000` pts display) */
        g_high_score = 50000UL;
        g_unlocked_act = 0;
        g_rev_mode = 0;
        g_jp_credits = 0;
        sram->magic = 0x42473153UL;
        sram->high_score = g_high_score;
        sram->best_emeralds = 0;
        sram->unlocked_act = 0;
        sram->rev_mode = 0;
        sram->jp_credits = 0;
        sram->checksum = calc_sram_checksum(sram);
    }
    rRAMB = 1;
}

void sram_save_progress(void) BANKED {
    SramSaveBlock *sram = (SramSaveBlock *)0xA000;
    if (g_score > g_high_score) g_high_score = g_score;
    if (g_cur_act > g_unlocked_act && g_cur_act < NUM_PLAYABLE_ACTS) {
        g_unlocked_act = g_cur_act;
    }
    ENABLE_RAM;
    rRAMB = 0;
    sram->magic = 0x42473153UL;
    sram->high_score = g_high_score;
    if ((g_emeralds & 0x3F) > sram->best_emeralds) {
        sram->best_emeralds = g_emeralds & 0x3F;
    }
    if (g_unlocked_act > sram->unlocked_act) {
        sram->unlocked_act = g_unlocked_act;
    }
    sram->rev_mode = g_rev_mode & 1;
    sram->jp_credits = g_jp_credits & 1;
    sram->checksum = calc_sram_checksum(sram);
    rRAMB = 1;
}

/* Authentic `_incObj/sub AddPoints.asm`: Updates Score, High Score (`v_topscore`), & 50,000-pt 1UP! */
void add_score_points(uint16_t pts) BANKED {
    g_score += pts;
    if (g_score > 9999990UL) g_score = 9999990UL;
    if (g_score > g_high_score) {
        g_high_score = g_score;
    }
    if (!g_score_life_awarded && g_score >= 50000UL) {
        g_score_life_awarded = 1;
        g_lives++;
        hw_play_bgm(BGM_EXTRALIFE);
    }
    g_hud_dirty = 1;
}

/* `_inc/Oscillatory Routines.asm` (`OscillateNumInit` & `OscillateNumDo`, stepped every frame from physics.c) */

void osc_reset(void) BANKED {
    uint8_t i;
    for (i = 0; i < 14; i++) {
        g_osc_val[i] = 0x0080;
        g_osc_rate[i] = 0;
    }
    g_osc_val[9] = 0x50F0;  g_osc_rate[9] = 0x011E;
    g_osc_val[10] = 0x2080; g_osc_rate[10] = 0x00B4;
    g_osc_val[11] = 0x3080; g_osc_rate[11] = 0x010E;
    g_osc_val[12] = 0x5080; g_osc_rate[12] = 0x01C2;
    g_osc_val[13] = 0x7080; g_osc_rate[13] = 0x0276;
    g_osc_dir = 0x007C;
}

/* Live VBlank Zone Color Cycling matching `_inc/PaletteCycle.asm` — cycles ONLY true water/lava/light sub-palettes,
   NEVER modifying brown/stone/steel foreground wall sub-palettes! */
void hw_step_palette_cycle(void) BANKED {
    static const uint8_t vset_slot[9] = { 1, 5, 1, 5, 4, 5, 5, 5, 1 };
    static const uint16_t vset_shimmer[9][4] = {
        { RGB8(168,224,252), RGB8(216,244,252), RGB8(248,252,252), RGB8(140,200,248) },
        { RGB8( 96,220,240), RGB8(156,240,252), RGB8(236,252,252), RGB8( 64,188,220) },
        { RGB8(252,136,  0), RGB8(252,192, 24), RGB8(252,236, 88), RGB8(244, 88,  0) },
        { RGB8(196,224,252), RGB8(252,244,196), RGB8(252,252,252), RGB8(164,204,248) },
        { RGB8(252,228, 64), RGB8(252,112,188), RGB8(112,244,220), RGB8(252,172, 56) },
        { RGB8(252,220, 64), RGB8(252,132, 56), RGB8(180,236,252), RGB8(224,188, 48) },
        { RGB8(252,220, 64), RGB8(252,132, 56), RGB8(180,236,252), RGB8(224,188, 48) },
        { RGB8( 96,220,240), RGB8(156,240,252), RGB8(236,252,252), RGB8( 64,188,220) },
        { RGB8(168,224,252), RGB8(216,244,252), RGB8(248,252,252), RGB8(140,200,248) }
    };
    uint16_t cyc_pal[4];
    const uint16_t *src_pal = g_sonic.underwater ? g_ram_vset.uw_pal : g_ram_vset.bg_pal;
    uint8_t vset = g_ram_act.vset_idx < 9 ? g_ram_act.vset_idx : 0;
    uint8_t slot;

    if ((g_frame_counter & 7) != 0) return;
    slot = vset_slot[vset];
    cyc_pal[0] = src_pal[(slot << 2) + 0];
    cyc_pal[1] = src_pal[(slot << 2) + 1];
    cyc_pal[2] = src_pal[(slot << 2) + 2];
    cyc_pal[3] = vset_shimmer[vset][(g_frame_counter >> 3) & 3];
    set_bkg_palette(slot, 1, cyc_pal);
    g_pal_cycles++;
}

/* `OscillateNumDo` (`_inc/Oscillatory Routines.asm`): acceleration based. Entry e <-> `v_oscillate + 2 + 4e`, direction bit 15-e.
   rate +/-= frequency, value += rate; direction flips when the value's high byte crosses the middle value. */
/* (frequency, middle value) pairs per oscillator entry. */
const uint8_t k_osc_fm[28] = {
    2, 0x10, 2, 0x18, 2, 0x20, 2, 0x30, 4, 0x20, 8, 8, 8, 0x40,
    4, 0x40, 2, 0x50, 2, 0x50, 2, 0x20, 3, 0x30, 5, 0x50, 7, 0x70,
};

/* Hand-written SM83 (the C version cost ~20k cycles per call). Direction bits are consumed by rotating each
   `g_osc_dir` byte left once per entry (bit 7 = current entry); the updated bit lands in bit 0, so after 8 rotations
   the byte is back in place. Scratch: `c2_cx` = direction byte, `c2_ncols` = entry counter (src/main.c). */
void osc_step_all(void) BANKED {
    if (g_paused || g_sonic.dead) return;
    __asm
    ld   bc, #_g_osc_val
    ld   de, #_g_osc_rate
    ld   hl, #_k_osc_fm
    ld   a, (_g_osc_dir + 1)
    ld   (_c2_cx), a
    ld   a, #8
    ld   (_c2_ncols), a
    call 700$
    ld   a, (_c2_cx)
    ld   (_g_osc_dir + 1), a
    ld   a, (_g_osc_dir)
    ld   (_c2_cx), a
    ld   a, #6
    ld   (_c2_ncols), a
    call 700$
    ld   a, (_c2_cx)
    rlca
    rlca
    ld   (_g_osc_dir), a
    jr   799$
700$:
    ld   a, (_c2_cx)
    rlca
    ld   (_c2_cx), a
    jr   c, 720$
    ld   a, (de)
    add  a, (hl)
    ld   (de), a
    inc  de
    ld   a, (de)
    adc  a, #0
    ld   (de), a
    dec  de
    ld   a, (de)
    push hl
    ld   h, a
    ld   a, (bc)
    add  a, h
    ld   (bc), a
    inc  bc
    inc  de
    ld   a, (de)
    ld   h, a
    ld   a, (bc)
    adc  a, h
    ld   (bc), a
    pop  hl
    inc  hl
    cp   a, (hl)
    jr   c, 730$
    ld   a, (_c2_cx)
    or   a, #1
    ld   (_c2_cx), a
    jr   730$
720$:
    ld   a, (de)
    sub  a, (hl)
    ld   (de), a
    inc  de
    ld   a, (de)
    sbc  a, #0
    ld   (de), a
    dec  de
    ld   a, (de)
    push hl
    ld   h, a
    ld   a, (bc)
    add  a, h
    ld   (bc), a
    inc  bc
    inc  de
    ld   a, (de)
    ld   h, a
    ld   a, (bc)
    adc  a, h
    ld   (bc), a
    pop  hl
    inc  hl
    cp   a, (hl)
    jr   nc, 730$
    ld   a, (_c2_cx)
    and  a, #0xFE
    ld   (_c2_cx), a
730$:
    inc  hl
    inc  bc
    inc  de
    ld   a, (_c2_ncols)
    dec  a
    ld   (_c2_ncols), a
    jr   nz, 700$
    ret
799$:
    __endasm;
}

/* Authentic `_inc/DynamicLevelEvents.asm`: Dynamic Camera Boundary Locks & Zone Events */
extern void syz_pillar_load(void) BANKED;
void dle_init_for_act(void) BANKED {
    if (g_ram_act.vset_idx == 4) syz_pillar_load();     /* SYZ: the BG-drawn pillars' tiles and palette 5 */
    g_dyn_left_bound = (int16_t)g_ram_act.left_bound;
    g_dyn_right_bound = (int16_t)g_ram_act.right_bound;
    if (g_cur_act == 18) fz_boss_load();                 /* FZ: cylinder BG tiles, boss sprites, right limit $2460 */
    g_dyn_top_bound = g_ram_act.top_bound;
    g_dyn_bottom_bound = g_ram_act.bottom_bound;
}

void dle_update_act_boundaries(void) BANKED {
    /* 1. Lock camera left boundary inside Boss Arena (`DLE_GHZ3`, `MZ3`, `SYZ3`, `LZ3`, `SLZ3`, `FZ`) */
    if (g_boss_active && !g_boss_defeated) {
        if (g_cam_x > g_dyn_left_bound) {
            g_dyn_left_bound = g_cam_x;
        }
    }

    /* 2. Smooth `+4 px/frame` Right Boundary Expansion after Boss Defeat so Sonic reaches the Prison Capsule! */
    if (g_boss_defeated) {
        int16_t max_r = (int16_t)g_ram_act.fg_w * 256 - 320;
        int16_t target_r = (int16_t)g_ram_act.right_bound + 384;
        if (target_r > max_r) target_r = max_r;
        if (g_dyn_right_bound < target_r) {
            g_dyn_right_bound += 4;
            if (g_dyn_right_bound > target_r) g_dyn_right_bound = target_r;
        }
    }

    /* 3. `DLE_LZ3` & `DLE_SBZ3`: Dynamic Water Level Rise + SBZ3 Top-of-Shaft Transition to Final Zone! */
    if (g_cur_act == 11 && g_sonic.x > 0x1CA0 && g_water_y > 0x0200) {
        g_water_y -= 1;
    } else if (g_cur_act == 17 && g_sonic.x >= 0x2080 && g_sonic.y < 0x0180) {
        g_checkpoint_active = 0;
        g_cur_act = 18; /* Authentic `DLE_SBZ3`: Direct seamless entry into Final Zone! */
        g_mode_init_done = 0;
        g_next_mode = GM_LEVEL;
        return;
    }

    /* 4. Complete Authentic `DynamicLevelEvents.asm` Dynamic Bottom Camera Boundaries across ALL 20 Acts! */
    if (g_cur_act == 0) {
        /* `DLE_GHZ1`: Lower S-tunnels (`X >= 0x1400`, `Y >= 1050`) + Goal Post valley (`Y = 1196`)! */
        g_dyn_bottom_bound = (g_cam_x >= 0x1400 || g_sonic.x >= 0x1400) ? 0x0500 : 0x0300;
    } else if (g_cur_act == 1) {
        /* `DLE_GHZ2` */
        if (g_cam_x < 0x0ED0) g_dyn_bottom_bound = 0x0300;
        else if (g_cam_x < 0x1600) g_dyn_bottom_bound = 0x0200;
        else if (g_cam_x < 0x1D60) g_dyn_bottom_bound = 0x0400;
        else g_dyn_bottom_bound = 0x0300;
    } else if (g_cur_act == 2 && !g_boss_active) {
        /* `DLE_GHZ3` */
        if (g_cam_x < 0x0380) g_dyn_bottom_bound = 0x0300;
        else if (g_cam_x < 0x0960) g_dyn_bottom_bound = 0x0310;
        else if (g_cam_x < 0x1380) g_dyn_bottom_bound = 0x04C0;
        else if (g_cam_x < 0x1700) g_dyn_bottom_bound = 0x0400;
        else g_dyn_bottom_bound = 0x0300;
    } else if (g_cur_act == 3) {
        /* `DLE_MZ1`: Surface -> Underground Lava Dungeons (`$500`) -> Final Signpost (`$210`) */
        if (g_cam_x < 0x0700) g_dyn_bottom_bound = 0x01D0;
        else if (g_cam_x >= 0x1430 && g_sonic.y < 0x0340) g_dyn_bottom_bound = 0x0210;
        else g_dyn_bottom_bound = 0x0500;
    } else if (g_cur_act == 4) {
        /* `DLE_MZ2` */
        g_dyn_bottom_bound = (g_cam_x < 0x1700) ? 0x0520 : 0x0200;
    } else if (g_cur_act == 5) {
        /* `DLE_MZ3` */
        g_dyn_bottom_bound = (g_cam_x < 0x1560) ? 0x0720 : 0x0210;
    } else if (g_cur_act == 7) {
        /* `DLE_SYZ2` */
        g_dyn_bottom_bound = (g_cam_x >= 0x25A0 && g_sonic.y < 0x04D0) ? 0x0420 : 0x0520;
    } else if (g_cur_act == 8) {
        /* `DLE_SYZ3` */
        g_dyn_bottom_bound = (g_cam_x < 0x2AC0) ? 0x0620 : 0x04C0;
    } else if (g_cur_act == 14) {
        /* `DLE_SLZ3` */
        g_dyn_bottom_bound = (g_cam_x < 0x1E70) ? 0x06C0 : 0x0210;
    } else if (g_cur_act == 15) {
        /* `DLE_SBZ1` */
        if (g_cam_x < 0x1880) g_dyn_bottom_bound = 0x0720;
        else if (g_cam_x < 0x2000) g_dyn_bottom_bound = 0x0620;
        else g_dyn_bottom_bound = 0x02A0;
    } else if (g_cur_act == 16) {
        /* `DLE_SBZ2` */
        g_dyn_bottom_bound = (g_cam_x < 0x1800) ? 0x0800 : 0x0510;
    }
}

void hw_fill_win_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t fill_tile) BANKED {
    uint8_t row_t[20];
    uint8_t row_a[20];
    uint8_t i, ry;
    if (g_hud_pend) hud_flush_pending();
    if (w > 20) w = 20;
    for (i = 0; i < w; i++) {
        row_t[i] = fill_tile;
        row_a[i] = 0x08 | 7;
    }
    for (ry = 0; ry < h; ry++) {
        VBK_REG = 1;
        set_win_tiles(x, y + ry, w, 1, row_a);
        VBK_REG = 0;
        set_win_tiles(x, y + ry, w, 1, row_t);
    }
}

static uint8_t s_underwater_pal_banked = 0xFF;

void hw_set_underwater_palette(uint8_t underwater) BANKED {
    if (underwater == 0xFF) {
        s_underwater_pal_banked = 0;
        return;
    }
    if (underwater != s_underwater_pal_banked) {
        uint16_t pal_ram[28];
        s_underwater_pal_banked = underwater;
        memcpy(pal_ram, underwater ? g_ram_vset.uw_pal : g_ram_vset.bg_pal, sizeof(pal_ram));
        set_bkg_palette(0, 7, pal_ram);
    }
}

void hw_fade_step(uint8_t step_idx) BANKED {
    uint16_t faded[4];
    uint8_t s = step_idx & 3;
    faded[0] = RGB8(20 + (s << 2), 36 + (s << 3), 112 + (s << 4));
    faded[1] = RGB8(28 + (s << 3), 56 + (s << 3), 140 + (s << 3));
    faded[2] = RGB8(80 + (s << 4), 120 + (s << 4), 196 + (s << 2));
    faded[3] = RGB8(180 + (s << 4), 196 + (s << 3), 220 + (s << 2));
    set_bkg_palette(7, 1, faded);
}

static uint8_t b127_ascii_tile(char c);

/* The level HUD is the original one (`21 HUD.asm`): SCORE, TIME, RINGS labels and the lives box's SONIC x N, drawn
   with glyphs from the original art (tools/hud_tiles.py) that replace the window font's slots 84.. during play.
   Row 0: "SCORE" + 7-digit score, "SONIC x" + lives; row 1: "TIME m:ss", "RINGS" + 3-digit rings. Leading zeros
   are blank, as `Hud_Score` / `Hud_Rings` / `Hud_Lives` write them. Palette 7 = [backdrop, black, yellow, white]. */
#include "hud_tiles.h"

uint8_t g_win_font = 1;                 /* 1: the window font is in VRAM, 0: the HUD glyphs are */

void hw_load_hud_tiles(void) BANKED {
    VBK_REG = 1;
    set_bkg_data(HUD_TILE_BASE, HUD_NTILES, hud_glyph_tiles);
    VBK_REG = 0;
    g_win_font = 0;
}

/* Palette 7 for the HUD and the BG rings: colour 0 = the level's backdrop (palette 0 colour 0, also behind the
   rings), then the original ring / HUD colours. */
void hw_set_hud_palette(uint16_t backdrop) BANKED {
    uint16_t p[4];
    p[0] = backdrop;
    p[1] = RGB8(80, 80, 0);
    p[2] = RGB8(248, 248, 0);
    p[3] = RGB8(248, 248, 248);
    set_bkg_palette(7, 1, p);
}

/* Digits of `v` into `dst[0..n-1]`, right aligned, leading zeros blank (the last digit always shown). No divide. */
static void hud_digits(uint8_t *dst, uint16_t v, uint8_t n) {
    static const uint16_t pow10[5] = { 10000U, 1000U, 100U, 10U, 1U };
    uint8_t i, lead = 1;
    for (i = (uint8_t)(5U - n); i < 5U; i++) {
        uint16_t p = pow10[i];
        uint8_t c = 0;
        while (v >= p) { v -= p; c++; }
        if (c || i == 4U) lead = 0;
        *dst++ = lead ? HUD_BLANK : (uint8_t)(HUD_DIGIT0 + c);
    }
}

/* HUD fields without any software divide (repeated subtraction; a HUD refresh with divides cost ~38k cycles). */
static void hud_fields(uint8_t *r0, uint8_t *r1) {
    static const uint32_t pow10_hi[3] = { 1000000UL, 100000UL, 10000UL };
    uint16_t f = g_level_frames;
    uint8_t mins = 0, st = 0, so = 0, i, lead = 1;
    uint32_t sc = g_score;

    while (f >= 3600U) { f -= 3600U; mins++; }
    while (f >= 600U) { f -= 600U; st++; }
    while (f >= 60U) { f -= 60U; so++; }
    while (mins >= 10U) mins -= 10U;
    r1[5] = (uint8_t)(HUD_DIGIT0 + mins);
    r1[7] = (uint8_t)(HUD_DIGIT0 + st);
    r1[8] = (uint8_t)(HUD_DIGIT0 + so);

    if (sc > 9999999UL) sc = 9999999UL;
    for (i = 0; i < 3U; i++) {                       /* the top 3 digits (32-bit), then 4 with 16-bit maths */
        uint32_t p = pow10_hi[i];
        uint8_t c = 0;
        while (sc >= p) { sc -= p; c++; }
        if (c) lead = 0;
        r0[5U + i] = lead ? HUD_BLANK : (uint8_t)(HUD_DIGIT0 + c);
    }
    hud_digits(r0 + 8, (uint16_t)sc, 4);
    if (!lead) {                                     /* a non-zero top part: the low 4 digits keep their zeros */
        for (i = 8; i < 12U; i++) if (r0[i] == HUD_BLANK) r0[i] = HUD_DIGIT0;
    }
    hud_digits(r1 + 16, g_rings > 999 ? 999 : g_rings, 3);
    hud_digits(r0 + 18, g_lives > 99 ? 99 : g_lives, 2);
}

/* Immediate HUD redraw (after a card / on entering a stage): build the rows and write them now. */
void hw_update_hud(void) BANKED {
    hw_update_hud_deferred();
    hud_flush_pending();
}

/* Level-mode HUD refresh: two 20-cell window rows written as tiles, copied to VRAM at the start of the next VBlank
   by `flush_vblank_hdma()` (no per-byte STAT stalls mid-frame). Any other window write flushes a pending HUD
   first, so the order of window writes is unchanged. */
void hw_update_hud_deferred(void) BANKED {
    memcpy(g_hud_pend_t, hud_rows_tmpl, 40);
    hud_fields(g_hud_pend_t, g_hud_pend_t + 20);
    g_hud_pend = 1;
}

BANKREF(draw_transition_card_win_b127)
void draw_transition_card_win_b127(const char *line1, const char *line2, uint8_t act_num) BANKED {
    char act_buf[8];
    hw_fill_win_rect(0, 0, 20, 1, 126);
    hw_fill_win_rect(0, 1, 20, 16, 80);
    hw_fill_win_rect(0, 17, 20, 1, 126);
    hw_fill_win_rect(1, 5, 18, 6, 81);
    hw_fill_win_rect(1, 11, 18, 1, 82);

    hw_print_win(1, 2, "SONIC THE HEDGEHOG");
    if (line1[0]) hw_print_win(2, 6, line1);
    if (line2[0]) hw_print_win(2, 8, line2);
    if (act_num > 0) {
        act_buf[0] = 'A'; act_buf[1] = 'C'; act_buf[2] = 'T'; act_buf[3] = ' ';
        act_buf[4] = (char)('0' + act_num); act_buf[5] = '\0';
        hw_print_win(12, 9, act_buf);
    }
    WX_REG = 7;
    WY_REG = 0;
}

/* `spawn_try_place_b127` slot scan, hand-written: returns (BC) 0xFFFF when an active object already has
   spawn_slot == idx and base_x == ox, else the first inactive slot (or 0). Inputs: c2_ok0/ok1 = idx,
   c2_oy0/oy1 = ox (src/main.c scratch). Same order and result as the C loop it replaces. */
extern uint8_t c2_ok0, c2_ok1, c2_oy0, c2_oy1;
typedef char spawn_layout_check[(offsetof(ActiveObj, spawn_slot) == 3 && offsetof(ActiveObj, base_x) == 9 &&
                                 sizeof(ActiveObj) == 20U && MAX_ACTIVE_OBJS == 24) ? 1 : -1];
static ActiveObj *spawn_find(void) __naked {
    __asm
    ld   hl, #_g_objs
    ld   bc, #0
    ld   e, #24
1$:
    ld   a, (hl)
    or   a, a
    jr   z, 5$
    push hl
    inc  hl
    inc  hl
    inc  hl
    ld   a, (_c2_ok0)
    cp   a, (hl)
    jr   nz, 4$
    inc  hl
    ld   a, (_c2_ok1)
    cp   a, (hl)
    jr   nz, 4$
    ld   a, l
    add  a, #5
    ld   l, a
    ld   a, h
    adc  a, #0
    ld   h, a
    ld   a, (_c2_oy0)
    cp   a, (hl)
    jr   nz, 4$
    inc  hl
    ld   a, (_c2_oy1)
    cp   a, (hl)
    jr   nz, 4$
    pop  hl
    ld   bc, #0xFFFF
    ret
4$:
    pop  hl
    jr   6$
5$:
    ld   a, b
    or   a, c
    jr   nz, 6$
    ld   b, h
    ld   c, l
6$:
    ld   a, l
    add  a, #20
    ld   l, a
    ld   a, h
    adc  a, #0
    ld   h, a
    dec  e
    jr   nz, 1$
    ret
    __endasm;
}

BANKREF(spawn_try_place_b127)
void spawn_try_place_b127(uint16_t idx, int16_t ox, int16_t oy, uint8_t oid, uint8_t osub) BANKED {
    uint8_t s;
    ActiveObj *o, *slot = 0;
    uint8_t keep = (oid == 0x0D || oid == 0x3E || oid == 0x4B);
    if (g_cheats & CHEAT_NOENEMY) {
        /* badniks: 1E 1F 22 2B 2C 2D 40 42 43 4F 50 55 5F 60 78 */
        static const uint8_t k_badnik[16] = { 0x00, 0x00, 0x00, 0xC0, 0x04, 0x38, 0x00, 0x00,
                                              0x0D, 0x80, 0x21, 0x80, 0x01, 0x00, 0x00, 0x01 };
        if (k_badnik[oid >> 3] & (uint8_t)(1U << (oid & 7U))) return;
    }
    if (idx < 512U && !keep &&
        (g_obj_taken[idx >> 3] & (uint8_t)(1U << (idx & 7)))) return;
    c2_ok0 = (uint8_t)idx; c2_ok1 = (uint8_t)(idx >> 8);
    c2_oy0 = (uint8_t)ox;  c2_oy1 = (uint8_t)((uint16_t)ox >> 8);
    slot = spawn_find();
    if (slot == (ActiveObj *)0xFFFFU) return;                      /* already spawned */
    if (!slot && keep) {
        for (s = MAX_ACTIVE_OBJS, o = g_objs; s != 0U; s--, o++) {
            uint8_t eid = o->id;
            if (eid != 0x0D && eid != 0x3E && eid != 0x4B && eid != 0x3D) {
                slot = o;
                break;
            }
        }
    }
    if (!slot && (uint16_t)(oy - g_cam_y + 96) < 448U) {
        /* All 24 slots are taken (the Mega Drive has 96 for level objects) and this one is about to be seen: give it
           the slot of an object far above or below the view, or of an off-screen ring if it is not a ring itself.
           The evicted entry spawns again when the view gets near it. */
        for (s = MAX_ACTIVE_OBJS, o = g_objs; s != 0U; s--, o++) {
            uint8_t eid = o->id;
            uint16_t ey = (uint16_t)(o->y - g_cam_y + 336);
            if (o->spawn_slot >= 512U || o == g_stand_obj || eid == 0x0D || eid == 0x3E || eid == 0x4B || eid == 0x3D) continue;
            if (ey > 928U) { slot = o; break; }
            if (eid == 0x25 && oid != 0x25 && ((uint16_t)(o->x - g_cam_x + 8) > 336U || ey < 328U || ey > 600U)) slot = o;
        }
    }
    if (slot) {
        uint8_t si = 0;
        const ActiveObj *q = g_objs;
        while (q != slot) { q++; si++; }
        SPAWN_HINT[idx & 511U] = si;
        slot->active = 1;
        slot->id = oid;
        slot->subtype = osub;
        slot->spawn_slot = idx;
        slot->x = ox;
        slot->y = oy;
        slot->base_x = ox;
        slot->base_y = oy;
        slot->vx = -0x80;
        slot->vy = 0;
        slot->state = 0;
        slot->timer = 0;
        slot->hp = 1;
    }
}

BANKREF(sonic_anim_oct_b127)
uint8_t sonic_anim_oct_b127(uint8_t *out_fx, uint8_t *out_fy, uint8_t cmd, uint8_t do_oct) BANKED {
    if (!g_sonic.rolling && g_sonic.on_ground && (g_sonic.anim == ANI_WALK || g_sonic.anim == ANI_RUN)) {
        uint8_t d0 = g_sonic.angle;
        uint8_t fx = g_sonic.facing_left ? 1 : 0;
        uint8_t fy = 0;
        if (!fx) d0 = (uint8_t)(~d0);
        d0 = (uint8_t)(d0 + 0x10);
        if (d0 & 0x80) {
            fx ^= 1;
            fy ^= 1;
        }
        *out_fx = fx;
        *out_fy = fy;
        if (do_oct) {
            uint8_t rd0 = g_sonic.facing_left ? g_sonic.angle : (uint8_t)(~g_sonic.angle);
            uint8_t oct = (uint8_t)(((uint8_t)(rd0 + 0x10) >> 5) & 3);
            cmd = (uint8_t)(cmd + oct * (g_sonic.anim == ANI_WALK ? 6 : 4));
        }
    } else {
        *out_fx = g_sonic.facing_left ? 1 : 0;
        *out_fy = 0;
    }
    return cmd;
}

static uint8_t b127_ascii_tile(char c) {
    if (c >= '0' && c <= '9') return (uint8_t)(84 + (c - '0'));
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c >= 'A' && c <= 'X') return (uint8_t)(96 + (c - 'A'));
    if (c == 'Y') return 94;
    if (c == 'Z') return 95;
    if (c == ':' || c == '-' || c == '/') return 120;
    if (c == '*') return 121;
    if (c == '@') return 122;
    if (c == '#') return 123;
    if (c == '$') return 124;
    if (c == '>') return 125;
    if (c == '%') return 126;
    if (c == '!') return 127;
    return 80;
}

/* Gated VRAM byte run: copy s_vcnt bytes from `ps` to `vd`, waiting for STAT mode 0/1 (or VBlank lines
   144..152) immediately before EACH write. The check and the store are only a few instructions apart, so the
   store always lands inside the same HBlank/OAM-scan window; a C `while (STAT & BUSY) {}; vdst[i] = ...` loop has
   a much longer gap, and writes that land in mode 3 are dropped on real hardware (and in accurate emulators), which
   showed up as a flickering / stale level-select cursor. sdcccall(1): vd in DE, ps in BC. */
static uint8_t s_vcnt;
static void vram_run(volatile uint8_t *vd, const uint8_t *ps) __naked {
    (void)vd; (void)ps;
    __asm
    ld   h, d
    ld   l, e
    ld   d, b
    ld   e, c
    ld   a, (_s_vcnt)
    ld   b, a
321$:
    ldh  a, (0x44)
    cp   a, #144
    jr   c, 322$
    cp   a, #153
    jr   c, 323$
322$:
    ldh  a, (0x41)
    and  a, #0x02
    jr   nz, 322$
323$:
    ld   a, (de)
    inc  de
    ld   (hl+), a
    dec  b
    jr   nz, 321$
    ret
    __endasm;
}

BANKREF(print_win_ram_b127)
void print_win_ram_b127(uint8_t x, uint8_t y, const char *ram_str) BANKED {
    uint8_t row_t[20], row_a[20];
    uint8_t n = 0;
    if (g_hud_pend) hud_flush_pending();
    if (!g_win_font) {                          /* text (pause, debug, cards, menus) needs the font, not the HUD glyphs */
        hw_load_win_font();
        hw_fill_win_rect(0, 0, 20, 2, 80);      /* the HUD rows' codes mean nothing in the font: blank them */
    }
    while (ram_str[n] != '\0' && (uint8_t)(x + n) < 20U) {
        row_t[n] = b127_ascii_tile(ram_str[n]);
        row_a[n] = 0x08U | 7U;
        n++;
    }
    if (n > 0U) {
        volatile uint8_t *vdst = (volatile uint8_t *)(0x9C00U + ((uint16_t)y << 5) + x);
        s_vcnt = n;
        VBK_REG = 1;
        vram_run(vdst, row_a);
        VBK_REG = 0;
        vram_run(vdst, row_t);
    }
}

typedef struct {
    uint8_t is_col;
    uint8_t vx;
    uint8_t vy;
    uint8_t t[23];
    uint8_t a[23];
} VScrollSpanB127;

/* Hand-written span writers (same per-byte rule as before: outside VBlank (LY < 144 or LY == 153) wait for
   STAT mode 0/1 before each VRAM write; column steps +32 with wrap inside the 32x32 map, row steps +1 with wrap
   inside the 32-cell line). sdcccall(1): vd in DE, ps in BC. */
static void vram_col20(volatile uint8_t *vd, const uint8_t *ps) __naked {
    (void)vd; (void)ps;
    __asm
    ld   h, d
    ld   l, e
    ld   d, b
    ld   e, c
    ld   b, #20
301$:
    ldh  a, (0x44)
    cp   a, #144
    jr   c, 302$
    cp   a, #153
    jr   c, 303$
302$:
    ldh  a, (0x41)
    and  a, #0x02
    jr   nz, 302$
303$:
    ld   a, (de)
    inc  de
    ld   (hl), a
    ld   a, l
    add  a, #32
    ld   l, a
    jr   nc, 304$
    inc  h
    ld   a, h
    cp   a, #0x9C
    jr   c, 304$
    sub  a, #4
    ld   h, a
304$:
    dec  b
    jr   nz, 301$
    ret
    __endasm;
}

static void vram_row23(volatile uint8_t *vd, const uint8_t *ps) __naked {
    (void)vd; (void)ps;
    __asm
    ld   h, d
    ld   l, e
    ld   d, b
    ld   e, c
    ld   b, #23
311$:
    ldh  a, (0x44)
    cp   a, #144
    jr   c, 312$
    cp   a, #153
    jr   c, 313$
312$:
    ldh  a, (0x41)
    and  a, #0x02
    jr   nz, 312$
313$:
    ld   a, (de)
    inc  de
    ld   (hl), a
    ld   a, l
    and  a, #31
    cp   a, #31
    ld   a, l
    jr   z, 314$
    inc  a
    ld   l, a
    jr   315$
314$:
    sub  a, #31
    ld   l, a
315$:
    dec  b
    jr   nz, 311$
    ret
    __endasm;
}

static void write_vram_span_b127(uint8_t vx, uint8_t vy, uint8_t is_col, const uint8_t *ps) {
    volatile uint8_t *vd = (volatile uint8_t *)(0x9800U + ((uint16_t)vy << 5) + vx);
    if (is_col) vram_col20(vd, ps);
    else        vram_row23(vd, ps);
}

BANKREF(flush_vscroll_b127)
void flush_vscroll_b127(uint8_t cnt) BANKED {
    const VScrollSpanB127 *q = (const VScrollSpanB127 *)0xBC00U;
    uint8_t i;
    rRAMB = 1;
    for (i = 0; i < cnt; i++) {
        VBK_REG = 1;
        write_vram_span_b127(q[i].vx, q[i].vy, q[i].is_col, q[i].a);
        VBK_REG = 0;
        write_vram_span_b127(q[i].vx, q[i].vy, q[i].is_col, q[i].t);
    }
}



