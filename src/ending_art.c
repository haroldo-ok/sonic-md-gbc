#pragma bank 65
/* Tiles of the ending (tools/ending.py), copied to VRAM on request of src/ending.c. */
#include "engine.h"
#include "ending_art.h"

/* The art of picture 0 (bad ending) / 1 (good): background tile i goes to the free tile slot[i] of VRAM bank vbk[i].
   Copies `n` tiles from `first` on; returns the number of tiles still to copy. */
uint8_t ending_art_tiles(uint8_t good, uint8_t first, uint8_t n, const uint8_t *slot, const uint8_t *vbk) BANKED {
    uint8_t total = good ? END_GOOD_TILES : END_BAD_TILES;
    const uint8_t *src = (good ? end_good_tiles : end_bad_tiles) + ((uint16_t)first << 4);
    while (n && first < total) {
        VBK_REG = vbk[first];
        set_bkg_data(slot[first], 1, src);
        src += 16;
        first++;
        n--;
    }
    VBK_REG = 0;
    return total - first;
}

/* Sprite tiles: animals, Sonic's poses, emeralds and the leap's overlay in VRAM bank 1, the logo in bank 0. */
void ending_art_sprites(uint8_t good) BANKED {
    VBK_REG = 1;
    set_sprite_data(END_ANIMAL_T0, END_ANIMAL_TILES, end_animal_tiles);
    set_sprite_data(END_POSE_T0, END_POSE_TILES, end_pose_tiles);
    set_sprite_data(END_EM_T0, END_EM_TILES, end_em_tiles);
    set_sprite_data(END_OV_T0, good ? END_GOOD_OVS : END_BAD_OVS, good ? end_good_ovtiles : end_bad_ovtiles);
    VBK_REG = 0;
    set_sprite_data(END_LOGO_T0, END_LOGO_TILES, end_logo_tiles);
}
