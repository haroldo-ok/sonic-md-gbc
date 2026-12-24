#pragma bank 52
/* Final Zone boss art (tools/fz_boss.py), loaded with the act by `dle_init_for_act`: the cylinders' BG tiles into
   the bank-1 slots the FZ arena leaves free, the boss sprites into OBJ bank 1 slots 0..67 and 84..127 (68..83 keep
   the Eggmobile), and the original right limit $2460 (the boss code is src/fz_boss.c). */
#include "engine.h"
#define FZ_WANT_TILES
#include "fz_boss.h"

void fz_boss_load(void) BANKED {
    uint8_t i;
    VBK_REG = 1;
    for (i = 0; i < FZC_NTILES; i++) set_bkg_data(fzc_slots[i], 1, fzc_tiles + ((uint16_t)i << 4));
    set_sprite_data(0, FZS_NTILES, fzs_tiles);          /* boss sprites + the Eggmobile at 68..83 */
    VBK_REG = 0;
    g_dyn_right_bound = 0x2460;                 /* the FZ level size (`LevelSizeArray`) */
}
