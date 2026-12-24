#pragma bank 4
/* SYZ moving pillars on the BG layer (object $56 subtype $13; called from src/zp_syz_slz.c, loaded by
   `dle_init_for_act`). Kept out of the SYZ / SLZ object bank (122), which is full. */
#include "engine.h"

/* ---- the moving 2x2 pillars ($13) on the BG layer (tools/syz_pillar.py) ------------------------------------------
   The 64x64 block covers 4 BG columns (x is a multiple of 16) and 4 cells of rows, 5 when its top is s = 1..7 px
   into a cell; each cell is one of the precomputed shifted tiles in bank 1 (palette 5). Drawn again when its row /
   shift or the camera's cell changes (the streamer repaints cells entering the view); rows it left get the level's
   own cells back (`hw_bg_restore_cell`). Only cells in the streamed window are written (no 32-cell wrap-around).
   vx = last top (CGB px, 0x7FFF = not drawn), vy = last camera cell key (^ $5A5A: draw once more next frame). */
#include "syz_pillar.h"

void syz_pillar_load(void) BANKED {
    VBK_REG = 1;
    set_bkg_data(SYZP_SLOT0, SYZP_NTILES, syzp_tiles);
    VBK_REG = 0;
    g_ram_vset.bg_pal[20] = g_ram_vset.bg_pal[0];          /* palette 5: backdrop + the pillar's 3 colours */
    g_ram_vset.bg_pal[21] = syzp_pal[0];
    g_ram_vset.bg_pal[22] = syzp_pal[1];
    g_ram_vset.bg_pal[23] = syzp_pal[2];
}

/* the level's own (tile, attr) for the 16x16 MD block at (wx, wy), back into the BG map (decode as `bt_core`) */
static void syzp_restore(int16_t wx, int16_t wy) {
    uint16_t bw = hw_get_chunk_word(wx, wy, 0), bidx = bw & 0x3FFU, e;
    uint8_t t = 0, a = 0;
    volatile uint8_t *p = (volatile uint8_t *)(0x9800U + ((((uint16_t)wy >> 4) & 31U) << 5) + (((uint16_t)wx >> 4) & 31U));
    if (bidx && bidx < g_ram_vset.num_m16) {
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

static uint8_t syzp_in_window(int16_t wx, int16_t wy) {
    return (uint16_t)(wx - g_cam_x + 16) <= 352U && (uint16_t)(wy - g_cam_y + 16) <= 304U;
}

void syzp_draw(ActiveObj *o) BANKED {
    static const uint8_t k_kind[5] = { 0, 1, 2, 1, 3 };
    int16_t top = (int16_t)((o->y - 32) >> 1);                /* CGB px */
    int16_t camkey = (int16_t)(((uint16_t)g_cam_x >> 4) ^ (((uint16_t)g_cam_y >> 4) << 8));
    int16_t wx0 = o->x - 32, wy, r0, r1, or0, or1, r;
    uint8_t s, c, n;

    uint8_t again;

    /* the streamer's new columns / rows reach VRAM at the next VBlank, after this frame's objects: when the camera
       changed cell, draw now and once more next frame (vy = camkey ^ $5A5A marks that second pass) */
    again = (uint8_t)(o->vy == (int16_t)(camkey ^ 0x5A5A));
    if (top == o->vx && camkey == o->vy) return;
    s = (uint8_t)(top & 7);
    r0 = top >> 3;
    r1 = r0 + (s ? 5 : 4);                                   /* rows [r0, r1) */
    if (o->vx != 0x7FFF) {                                   /* give back the rows it left */
        or0 = o->vx >> 3;
        or1 = or0 + ((o->vx & 7) ? 5 : 4);
        for (r = or0; r < or1; r++) {
            if (r >= r0 && r < r1) continue;
            wy = (int16_t)(r << 4);
            for (c = 0; c < 4U; c++) {
                int16_t wx = wx0 + (int16_t)(c << 4);
                if (syzp_in_window(wx, wy)) syzp_restore(wx, wy);
            }
        }
    }
    for (r = r0, n = 0; r < r1; r++, n++) {
        const uint8_t *cells = syzp_cell[s][0];
        uint8_t kd = k_kind[n];
        wy = (int16_t)(r << 4);
        for (c = 0; c < 4U; c++) {
            int16_t wx = wx0 + (int16_t)(c << 4);
            volatile uint8_t *p;
            uint8_t v;
            if (!syzp_in_window(wx, wy)) continue;
            p = (volatile uint8_t *)(0x9800U + ((((uint16_t)wy >> 4) & 31U) << 5) + (((uint16_t)wx >> 4) & 31U));
            v = cells[((c & 1U) << 2) + kd];           /* computed before waiting: the write must follow the wait */
            VBK_REG = 0;
            while (STAT_REG & STATF_BUSY) {}
            *p = v;
            VBK_REG = 1;
            while (STAT_REG & STATF_BUSY) {}
            *p = 0x08U | 5U;                                  /* bank 1, palette 5, behind sprites */
            VBK_REG = 0;
        }
    }
    o->vx = top;
    o->vy = (again || camkey == o->vy) ? camkey : (int16_t)(camkey ^ 0x5A5A);
}

