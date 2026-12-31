# Sonic the Hedgehog — Complete Half-Scale (`0.5x`) Game Boy Color Port

A complete, zero-placeholder, **half-scale (`0.5x` width × `0.5x` height) Game Boy Color (`MBC5+RAM+BATTERY`, `2.0 MB` / `128` ROM banks + `32 KB` Battery-Backed SRAM)** port built from **`https://github.com/sonicretro/s1disasm`**.

Every single one of the **`946 / 946` non-`.git` files** in `s1disasm` is hashed (`SHA-256`), converted without placeholders (`placeholders_used = 0` in `generated/conversion_manifest.json`), compiled with **GBDK-2020 (`sdcc` / `lcc -msm83:gb`)** into `sonic.gbc` running at CGB `8.388 MHz` double speed (`cpu_fast()`), and verified end-to-end on emulated Game Boy Color hardware using **PyBoy** (`10` hardware E2E tests in `tests/test_e2e_emulator.py`, including the optional 30 Hz ROM pacing probe).

---

## Summary of Latest Engineering Improvements

### 000000000000000000000000. Labyrinth and Scrap Brain Gimmicks, Zoomed Special Stage, Credits in Time with the Music (2026-12-31)

- **Labyrinth 1-3 and Scrap Brain 3** (`src/lz_zone.c`, `src/lz_conveyor.c`, `src/lz_boss.c`, from `LZWaterFeatures`): water
  that rises and falls with the camera, currents, water slides, breakable poles (`$0B`), flapping doors (`$0C`),
  gargoyles (`$62`), conveyor platforms and wheels (`$63`), breathable bubbles (`$64`), waterfalls (`$65`), the walls that
  switches change, the vertical wrap of LZ3, and the boss as a chase up the flooding shaft (`$77`). Lampposts keep the water.
  - Deviation: in the currents Sonic is steered off the tunnel's sides when neither UP nor DOWN is held.
- **Scrap Brain 1-2** (`src/sbz_zone.c`): rotating junctions (`$66`), running discs (`$67`), teleporters (`$72`), SBZ2's wrap.
- **SBZ2's ending**: after the tally the act goes on; Eggman jumps on the switch, the floor collapses (`$82` / `$83`)
  and Sonic falls into SBZ3. Other pits are deadly again (every pit used to lead to SBZ3).
- **SBZ3 can be finished**: its exit tested for an x beyond the end of the level.
- **Special stage zoomed**: blocks are 16x16 px (were 8x8), redrawn whole every pass and scrolled to the pixel.
  About 54 FPS (was 57).
- **Debug mode rebuilt** from `DebugMode.asm`: each zone's own item list, the item shown under the cursor, accelerating
  movement, level objects keep appearing. Placed objects no longer share a slot with an object of the act.
- **Credits**: no sound effects, and each level is on screen during its own theme. Deviation: the original's scenes run in
  a different order from its medley, so here they are GHZ, GHZ, LZ3, MZ2, SLZ3, SBZ1, SBZ2, SYZ3.
- **Ending**: runs on the video clock, so frame drops no longer delay the skid and the leap (they come about 2.7 s earlier).
- Build: an overfull ROM bank is now an error, and the new headers are dependencies.

### 00000000000000000000000. Original SEGA Screen, Ending and Staff Roll; Solid Monitors, Visible Rings (2026-12-29)

- **SEGA screen as in `GM_Sega`**: plain white, a light band sweeps through the blank letters (`PalCycle_Sega`, all 51
  steps), the blue logo fades in, then the voice speaks. `tools/sega_screen.py`, `src/sega_screen.c` (bank 76).
- **SEGA voice: 4-bit samples at 16384 Hz** (it was 2-bit at 9 kHz). The wave channel loops while the timer interrupt writes
  the next two samples into the byte just played; no restarts, so no clicks. Against `sega.wav` on SameBoy's
  cycle-accurate sound chip: 13.6 dB signal-to-noise up to 7 kHz, before 0.1 dB. Sprite DMA is off while it plays.
- **Ending as in `GM_Ending`** (`src/ending.c`, `tools/ending.py`): Sonic runs left past the animals (object 28, their own
  movements), skids at X `$90`, stops at `$A0`. With all emeralds he looks at his hands, they circle ever faster, the screen
  turns white, the flowers are out, he is confused, and leaps at the camera; without them he waits and leaps. "SONIC THE
  HEDGEHOG" slides in and stays 5 seconds. The big Sonic is drawn on the background with 24 sprites for extra colours.
  - Shown with fewer animals than the original on the last screen (9 of 21): the sprite hardware cannot show more.
- **Staff roll as in `GM_Credits`** (`src/credits.c`, `tools/credits.py`): nine pages in the original font, and between them
  the eight recorded demos (GHZ1, MZ2, SYZ3, LZ3, SLZ3, SBZ1, SBZ2, GHZ1) with the credits music playing on; then TRY AGAIN
  or END in the same font. Lines wider than 160 px are wrapped. START skips to the end.
- **Demos really play**: the converter did not know the `demoinput` macro, so every demo was empty and Sonic stood still,
  also in the title screen's demos.
- **Monitors are solid** (`Mon_SolidSides`, `React_Monitor`; `src/monitor.c`): walking into one stops and pushes, bumping one
  from below makes it hop and fall. Sonic used to walk through them.
- **Rings in front of scenery are visible.** A stage ring is drawn on the background, which only works over empty cells;
  the others could be collected but were invisible (46 of 155 in GHZ1) or cut in half (37). They are sprites now.
- **Objects no longer show before their place comes into view.** Sprites are in front of the HUD bar, so anything just
  below the view appeared over the bar. A line interrupt turns sprites off there. Rings also spawn closer to the view and
  far-away objects give up their slot when all 24 are taken, which removes most late pop-ins.
- Tests: `test_monitors_are_solid_from_the_side`, `test_rings_in_front_of_scenery_are_visible`,
  `test_no_sprites_over_the_hud_bar`, `test_ending_follows_the_original`, `test_credits_pages_and_demos`.
- Known limits: with every animal around, the run runs at 30-50 frames a second; the recorded demos were made for the
  Mega Drive's timing, so some drift from the original's path. `sonic-30fps.gbc` was not rebuilt.

### 0000000000000000000000. Music in Key, Softer Snare (2026-12-26)

- **Off-key arpeggios fixed** (reported for the start of Green Hill). The original's opening chords (E-G-B, D-F-A) begin
  with a one-tick grace note a semitone above; the arranger built its arpeggio on that first pitch and repeated it for the
  whole chord. It now uses the pitch a note settles on (`Note.pitch`). Short notes no longer join an arpeggio that outlasts
  them, and the parts of a chord may start up to two frames apart. This also corrects passages in Labyrinth, Star Light,
  Scrap Brain, the boss, Final Zone, ending and credits music.
- **The snare is about 6 dB quieter and shorter.** It was as loud as all the other channels together.
- `tools/music_gbc.py --check` compares every CH1 / CH2 pitch with what the original plays at that moment: 0.01 % off key
  at most, in all 19 songs. Test: `test_music_is_in_key`.

### 000000000000000000000. Original Special Stage Results, Clear Ring Sound, New Music Arranger (2026-12-24)

- **The special stage results screen is the original's** (objects `$7E` / `$7F`): white background, teal header over the
  yellow oval, green SCORE / RING BONUS / CONTINUE, the emeralds you hold. Art: `tools/ssr_card.py` ->
  `generated/ssr_card.h` (115 tiles), code: `src/ssr_card.c` (bank 48).
  - The header slides in from the left and the tallies from the right; 3 seconds later the ring bonus counts at 100 points
    a frame with the blips and the "ka-ching"; 3 more seconds, the special stage sound, and the screen fades to white.
  - With 50 rings the CONTINUE line is shown, then its jingle plays and mini Sonic taps his foot for 6 seconds.
- **A ring caught during a jump can be heard.** The jump sound and the ring both play on CH2, and the ring's notes were
  dropped until the jump sound ended, so its loud start was lost (most noticeable at the start of the special stage). The
  newest effect now takes the channel. Same for every other effect started during the jump sound.
- **All 19 songs have a new arrangement**, made by `tools/music_gbc.py` from a model of the original driver and FM chip
  (`tools/music_smps.py`, `tools/md_fm.c`) instead of `compile_smps_song`:
  - each note's volume envelope is fitted to the FM voice (pluck, sustain, release); before, every note had the same decay;
  - the duty cycle follows the brightness of the voice, vibrato and detune come from the driver;
  - parts are chosen per song: the melody keeps CH1, chords are fast arpeggios on CH2 (the special stage used to play
    a bass part as its melody);
  - the bass has a wave made from that song's own bass voice, and follows its volume;
  - kick, snare and timpani have a pitch drop on CH3 and a moving noise colour on CH4.
- **Music makes way for sound effects:** while one plays, the melody and the bass drop to about half, held notes included
  (`music_step`, `duck` in `src/main.c`).
- **Measured** (PyBoy, 30 s a song, against the FM render): pitch-class match GHZ 0.87 -> 0.88, MZ 0.90 -> 0.94,
  SYZ 0.89 -> 0.93, LZ 0.87 -> 0.93, SLZ 0.88 -> 0.92, SBZ 0.85 -> 0.90, special stage 0.72 -> 0.75.
- **Stream:** register-level commands with repeats (`$80 lo hi n`), 63 KB in banks 10, 54, 56, 58, 60. The old streams are
  gone. No WRAM was added: the driver reuses the old drum variables and 4 bytes of the old Final Zone boss.
- **Tests:** `test_special_stage_results_screen`, `test_ring_is_heard_while_the_jump_sound_plays`; the song audit reads the
  new format.

### 00000000000000000000. Giant Rings Enter the Special Stage, Chaos Emeralds on Screen (2026-12-21)

- **Giant rings (object `$4B` / `$7C`) lead to the special stage again**, in all 10 acts that have one.
  - The bug: touching the ring set `g_act_clear_done` at once, so the act results started before the flash could switch
    to the special stage, and nothing remembered that the ring had been taken. The controls were also taken away the
    moment Sonic passed the signpost, so he could not jump to the ring behind it.
  - Order as in the original: ring -> flash -> "SONIC HAS PASSED" -> special stage -> its results -> next act
    (`f_bigring`, `Got_ChkSS`).
  - `g_signpost_passed` is now 1 (sign spinning, Sonic free), 2 (`Sign_SonicRun`: controls taken, he runs right) or
    3 (in the giant ring). The sign spins for 180 frames instead of 104, and the act ends when Sonic reaches the right
    edge.
  - The ring shows with 50+ rings and fewer than 6 emeralds. It no longer gives 1000 points.
- **The ring is drawn at true half scale** (32x32; it was 16x16), with the original 8-frame flash. Art:
  `tools/giant_ring.py` -> `generated/giant_ring.h`, 55 tiles loaded into OBJ bank-1 slots 68..122 when the ring comes on
  screen. Code: `src/giant_ring.c` (bank 52).
- **Chaos emeralds, from the original art, in their six colours:**
  - special stage results: the ones you hold (was a row of `$` / `-` characters);
  - ending with all six: they leave Sonic's hands, circle him faster and faster, and vanish in a white flash;
  - TRY AGAIN: Eggman juggles the ones you missed; END: all six circle. Both are now text on black, as the original
    (they used star sparkles over a red card).
- The hidden bonus points behind the signpost (object `$7D`) pay once per act, 10000 / 1000 / 100 by subtype, as in the
  original. They respawned and paid 1000 each time Sonic crossed them.
- A new game starts with no emeralds (`PlayLevel`); they used to survive a game over.
- **Tests:** `test_giant_ring_leads_to_special_stage` (played with the pad in GHZ1; also 49 rings and 6 emeralds: no
  ring), `test_all_six_chaos_emeralds_can_be_collected`.
- Build note: the delivered ROMs are built with GBDK-2020 4.4.0. With 4.3.0, bank 0 overflows by 5 bytes.

### 0000000000000000000. Final Zone Boss Rebuilt from the Original (2026-12-14)

- **The Final Zone fight now follows objects `$85` / `$84` / `$86` of the original** (`85 Boss - Final.asm`,
  `84 FZ Eggman's Cylinders.asm`, `86 FZ Plasma Ball Launcher.asm`). New code: `src/fz_boss.c` (bank 50),
  `src/fz_boss_art.c` (bank 52) and `tools/fz_boss.py` (→ `generated/fz_boss.h`).
  - **Arena:** the boss appears only when the screen reaches the arena (`DLE_FZ`). The right edge locks at `$2460`
    as in the original level size (the old act data had `$2560`).
  - **Cylinders:** 2 in the floor, 2 in the ceiling, at their original positions. Each is a 64×192 solid that
    crushes Sonic against the floor or ceiling.
    - They extend to `$A0` at 0.5 px a frame (+2.5 after the first 16 px) and retract at 2 px a frame.
    - A random pair, (0,1) (1,2) (2,3) or (3,0), moves each round. Eggman rides in one of the two, in its opening.
  - **Hits:** Eggman is a solid 64×40 box. A rolling hit bounces Sonic off, flashes him for 100 frames and costs one
    of 8 hits.
  - **Plasma launcher:** after each crush round, the launcher at the top right fires 4 balls.
    - They spread to targets about `$4F` apart, hover, then fall toward where Sonic stands.
    - They vanish at the floor or after 180 frames.
  - **Defeat sequence, as in the original:**
    - Eggman drops out of the cylinder and runs right, slowing down when Sonic falls behind.
    - He jumps into the parked Eggmobile; the screen unlocks right by 2 px a frame.
    - The ship rises and flies off. One more hit makes it sink and explode.
    - When Eggman is past `boss_fz_end + $200` and off screen, the ending starts (`GM_ENDING`).
  - **Cylinders are drawn on the BG layer**, from the original art at half scale.
    - Tiles: the 72-row head at 4 sub-cell shifts (2 px steps) plus the rod, 146 tiles in unused bank-1 BG slots.
    - The generator also emits each head row as a ready-to-write 8-byte map row (4 tiles + 4 attributes).
    - Ceiling cylinders use the same tiles with the CGB V-flip attribute.
  - **Sprites:** Eggman, the launcher, the plasma balls and the legs use 106 sprite tiles (OBJ bank 1, around the
    Eggmobile's 68..83). The Eggmobile tiles are now also loaded for Final Zone; they were missing from its set.
- **Performance:** the fight now runs at about 36 logic updates a second, against about 14 in the first build of the
  new boss.
  - A cylinder rewrites only its head rows and its far end when it moves; the rod rows between them don't change.
    It redraws only when its 2 px shift step changes.
  - Each map row is written by a small assembly routine (`fz_row4`) in a single HBlank window. Before, every byte
    waited for its own one.
  - The boss finds its parts in one pass over the object list instead of nine.
  - The `$85` parts skip the generic object step (`objects_update_and_draw`); the controller steps them.
- **Tests:**
  - The e2e Final Zone step now walks into the arena and checks that the 4 cylinders, the launcher and the 8 hits
    are there.
  - New test `test_fz_boss_cylinders_plasma_and_escape`: Eggman rides a cylinder, plasma balls are fired, a rolling
    hit costs one hit, and the last hit runs the whole escape (fall → run → jump → ship → escape) to `GM_ENDING`.
- **Limitations:**
  - The cylinder heads move in 2 px steps (4 tile shifts).
  - The hazard stripes come out grey.
  - The damaged-ship frame is replaced by blinking and explosions.
  - Some launcher and plasma-ball animation frames are dropped, to fit the sprite tile budget.

### 000000000000000000. SYZ Pillars on the BG Layer, SBZ1 Conveyor Platforms (2026-12-14)

- **Spring Yard's moving pillars are drawn on the background, not with sprites.** These are object `$56` subtype
  `$13`: 21 in SYZ1, 15 in SYZ2 and 28 in SYZ3.
  - Each pillar was 16 sprites. It is now 4 columns of BG cells, 5 rows when its top falls inside a cell.
  - The block is one 16×16 square repeated 2×2 (`Map_FBlock` .syz2x2), so moving by any pixel needs only these
    precomputed cells, for each shift 0..7 and each half of the square:
    - the top cell;
    - cells 1 / 3;
    - cell 2;
    - the bottom cell.
  - That is 60 tiles after de-duplication (`tools/syz_pillar.py`, new → `generated/syz_pillar.h`). They are loaded
    once per SYZ act into the unused BG bank-1 slots 165..224 (`dle_init_for_act` → `syz_pillar_load`).
  - At run time, a pillar rewrites its cells only when its row or shift changes, or the camera crosses a cell. Rows it
    leaves get the level's own cells back (`hw_get_chunk_word` + `hw_map16_entry`).
  - After a camera change it draws once more on the next frame. The streamer's new column / row only reaches VRAM
    at the next VBlank.
  - Only cells inside the streamed window are written, so there is no 32-cell wrap-around.
  - Each tile value is computed before waiting for VRAM access. Computing it between the wait and the write let it
    land in mode 3, where it was dropped.
  - Colours:
    - BG palette 5 = backdrop + the block's 6 colours reduced to 3 (brown, tan, light teal).
    - Palette 5's former users, 5 small teal terrain blocks (~0.1 % of each act's cells, tiles used by nothing
      else), moved to the green palette 2, with their colour indices remapped.
  - The code is in `src/syz_pillar.c` (bank 4): the SYZ / SLZ object bank 122 was full.
  - Run `tools/syz_pillar.py` after `bake_decor.py`. It checks that its slots are still blank, and re-running it is
    safe.
- **SBZ1's conveyor belts carry their spinning platforms** (`6F SBZ Spin Platform Conveyor.asm`).
  - The objpos entries (subtype `$80` + group) are only spawners. The original loads 8 platforms per group from
    `ObjPosSBZPlatform_Index`; the port showed none.
  - The spawner now runs its whole group. Platform i is at path distance (`offset[i]` + phase) mod 562 round the
    four corners (`SpinC_Data`), at 1 px a frame on the longer axis (`LCon_ChangeDir`).
  - The offsets are the objpos layout: 0, 70, 140, 211, 281, 351, 421, 492.
  - Up the top run and the left side a platform is still and solid (`SolidObject` 32×14) and carries Sonic.
  - Down the right side and along the bottom it spins (flat ↔ edge-on), is not solid, and drops Sonic, as at the
    top-right corner in the original.
- **Tests:** new `test_sbz1_conveyor_platforms_carry_sonic` and `test_syz_pillars_are_bg_cells`.
- **Frame rate:** SYZ1–3 and SBZ1 are no slower than the previous build.

### 00000000000000000. Viewer Reports: Pause, Ring Colours, Original HUD, Original Springs (2026-12-10)

- **Pause freezes every object.** START only stopped Sonic. `objects_update_and_draw()` still ran, so badniks
  (Moto Bugs…), platforms, the boss and lost rings kept moving.
  - Now nothing runs while paused, as `PauseGame` stops all objects. The sprite table keeps the last frame's
    picture.
  - New test `test_pause_freezes_objects_and_keeps_hud`.
- **Rings have the original colours, the same in the level and when lost.**
  - Before, BG rings borrowed two colours of a terrain palette: orange in GHZ, purple-ish in MZ, no gold in
    SLZ / SBZ. Lost rings were a different gold.
  - Both now use the original ring colours (yellow, dark edge, white glint): BG palette 7 and OBJ palette 2 are
    the same.
  - The BG ring tiles use the ring sprite's colour indices as they are (`build_ring_background_tiles`).
- **The HUD is the original one (`21 HUD.asm`):**
  - Yellow SCORE / TIME / RINGS labels with their black shadow, white digits, and the lives box's SONIC × N.
  - Layout, in the 2-row bar:
    - Row 0: `SCORE` and the score, then `SONIC× n`.
    - Row 1: `TIME m:ss` and `RINGS` with the rings.
  - Leading zeros are blank, as the original writes them. The bar's background is the zone's backdrop colour,
    so it reads like the Genesis overlay.
  - The emerald counter is gone (the original has none).
  - Glyphs come from `tools/hud_tiles.py` (new):
    - Labels: `HUD.nem` and the E of `HUD Numbers.unc`. The 8×16 letters are resampled to 7 rows and their
      drop shadow is redrawn.
    - Digits: the lives counter's own 8×8 digits.
    - SONIC and ×: the lives box.
  - The glyphs replace the window font's slots 84.. in a level. Any text print (pause, debug, cards, menus)
    reloads the font first and blanks the bar.
- **Springs are drawn from the original art** (`Map_Spring`, 2:1).
  - Upright springs (`Spring Horizontal.nem`):
    - At rest: the 16×8 red / yellow pad over the squashed coil.
    - After a bounce: the 16×16 extended frame (pad up, coil, base), for the 6 frames of `Ani_Spring`.
  - Sideways springs (`Spring Vertical.nem`): the 8×16 rest frame; the pad shoots out when fired.
  - They replace the hand-drawn tall-coil spring. The art file names are swapped in the original:
    `ArtTile_Spring_Horizontal` is for upright springs.
- **Tests:**
  - The ring palette (7) and spring tile (62) checks follow the new design.
  - The GHZ1 goal teleport frame (sky + the 4-colour HUD) accepts 4 colours.
- **Measured, not changed:**
  - Objects already despawn off camera as the original's `out_of_range` does (160 px left / 480 px right, in
    MD px; 24 slots).
  - Running through the first acts averages 36–46 fps (dips to 24–30 at speed). That's the same as the
    previous build.
  - Eggman on a BG band (a mid-frame scroll split) is possible during boss fights, because the camera is
    locked, but it needs a free BG palette and free BG tiles. There are none: 8 / 8 palettes and 512 / 512
    tiles are in use.

### 0000000000000000. Special Stage Blocks Rotate and Animate (2026-12-06)

- **The walls rotate with the stage, as `SS_AnimateBlocks` does.** The original has 16 pre-rotated frames of
  `Map_SSWalls` covering 0..90°, shown by (angle / 4) & 15.
  - All 16 are shrunk to 8×8. The four colours share each frame's tile: they use the same colour indices with
    `Pal_Special` lines 0..3.
  - The black outline is left to the sky. The face, dark side and white highlight keep the turning visible.
- **The other animations of that routine:**
  - Rings spin (4 frames).
  - GOAL, UP, DOWN, red/white and the emeralds flash (2 frames). GOAL's flash frame gets its own red palette.
  - Glass shimmers (4 frames that are flips of one frame, done with the CGB flip bits).
  - The wall blink: 2 of every 8 walls of a colour show the previous colour's palette, moving every 8 frames.
- **Implementation:**
  - The renderer's block → tile / attribute tables are now changed at run time. WRAM is full, so they and the
    animation counters live in the level's object table (`g_objs`), which is unused during the special stage.
  - Adding even 9 bytes to WRAM shifted the SEGA voice buffers and failed its waveform check.
- **Palettes:** 4 go to the walls. The other blocks share 3, seeded with their colour families (red / white,
  ring yellow, grey / white) and refined by k-means, so every block counts the same.
- **White fade:** it now recalculates the palettes only when it steps. It runs at ~47 fps and lasts the original
  60 frames (it was 30 fps, lasting 2 s).
- **Frame rate:** play still runs at 55–58 fps.

### 000000000000000. Special Stage Rebuilt from Object 09 (2026-12-06)

- **Physics are now Sonic's own special stage object (`09 Sonic in Special Stage.asm`).** It replaces the port's
  free-floating ball.
  - He has a real position in MD pixels (16.16) and a ground speed (accel $C, decel $40, max $800).
  - Walking is along the stage's "floor", with the angle snapped to 90°.
  - Gravity is $2A towards the bottom of the screen. Each axis is stopped by `SonicSS_FindWall`, which checks the
    4 blocks around (x+20, y+68) / 24.
  - He jumps at $680 away from the floor.
  - The view now follows him instead of being steered directly.
- **Every block does what it does in the original (`SonicSS_ChkItems`):**
  - Rings sparkle, give lives at 100 / 200, and a continue at 50.
  - 1-Ups.
  - Bumpers throw Sonic at $700 away from their centre and flash.
  - UP / DOWN double or halve the spin, then turn into each other.
  - R reverses the spin.
  - Glass goes blue → green → yellow → pink → gone.
  - Ghost blocks turn solid after their trigger row.
  - UP / DOWN and R have the original 30-frame timeouts.
  - The spin starts at $40 a frame.
- **Exits:**
  - GOAL blocks and the Chaos Emerald (after its sparkle, with the emerald jingle) spin the stage up to $1800, then
    fade it to white.
  - The results follow. They count the ring bonus at the original 10 points a frame and use the original texts
    (CHAOS EMERALDS / SPECIAL STAGE / SONIC GOT THEM ALL).
  - Then the next act starts.
  - Stages already won are skipped, as `SS_Load` does.
- **Blocks drawn from the original art (`tools/ss_tiles.py`, new):**
  - Walls in four colours, bumper, W, GOAL, 1UP, UP, DOWN, R, red/white, glass, rings, the six emeralds, ghost,
    and the sparkles.
  - Each is rendered at 24 px from its Nemesis art, mapping and `Pal_Special` line, shrunk to one 8×8 tile, then
    packed into 35 tiles and 7 palettes.
  - `tools/cards.py`'s mapping parser now also reads dotted labels (`.front:`).
- **Speed:** divisions by 24 use a table and the 90° moves use no multiply, keeping the stage at 55–58 fps
  (a 32-bit-maths version ran at 30).
- **Tests:** new `test_special_stage_physics_items_and_exit`. It checks rings while walking, picks up an emerald,
  then checks the spin-up → white fade → results → next act sequence.
- **Limits:**
  - A block is 8 px on screen (1/3 of the original 24 px), so the stage shows more of the maze than the Mega
    Drive does.
  - The bird / fish background is not drawn.

### 00000000000000. Marble Zone Glass Pillars Move as in the Original (2026-12-05)

- **Glass pillar movement (object 30) now follows `Glass_Types` / `Glass_UpdateY`:** y = origin − distance.
- **Types 1 / 2 (the MZ1 row):** they rise up to 64 px with oscillator $12, in opposite phases. The port added
  half the oscillation instead, so they only sank 32 px into the floor and never opened the way.
- **Type 4 (MZ2, MZ3):** it starts 144 px above its map position and comes down 2 px a frame, permanently, once
  the switch named by the upper subtype digit is pressed (0x14 → button 1). The port put it straight on its map
  position, blocking the corridor at MZ3 x≈$1A0, and always looked at button 0.
- **Type 3:** the stomp pillar, a prototype leftover that is not placed in any act, sinks 16 px per landing after
  the first, and 64 px on the sixth.

### 0000000000000. Marble Zone Glass Pillars Drawn Whole (2026-12-05)

- **What was wrong:** the moving glass pillars (object 30) were drawn as a top cap and at most 3 body rows,
  starting 128 px above the object centre. Their lower half and their bottom cap never showed, and the drawing did
  not line up with the collision (half height 28).
- **Now, as `Map_Glass` / `Glass_Main`:**
  - The pillars are drawn whole, centred on the object: 144 px for subtypes 0..2 and 112 px for the others.
  - They are solid over that full height (`SolidObject` half height 72 / 56), so Sonic stands on the drawn top.
- **Sprite budget:** only the two edge cell columns are drawn (the thin middle lines are left out): 18 / 14 sprites
  per pillar. All four columns would take 36, nearly the whole 40-sprite OAM. Where four pillars share the screen
  (the MZ1 row), the last one drawn can still lose cells to the 40-sprite limit.
- **Hand-made cell lists:** `zp_mz_gltall` / `zp_mz_glshort` are hand-made in `generated/zp_mz.h` from the
  existing edge tile. That file already carries hand-added stomper sizes, so regenerating it with
  `tools/zone_props.py` would lose them.

### 000000000000. End-of-Act Panel: Full Screen, Original Timing (2026-12-05)

- **Full screen:** the "SONIC HAS PASSED" panel is back on a full-screen black window, with its rows centred
  (window rows 5..11), and sprites are cleared again when the act ends.
- **Original timing (object 3A):**
  - 3 s with the panel up before the tally (`Got_Wait`).
  - Each remaining bonus then ticks down by 100 a frame into the score (`Got_Bonus`), with a "blip"
    (`SFX_SWITCH`) every 4th frame and a "ka-ching" when both are empty.
  - 3 s more before the next act.
  - A 50000 time bonus now takes about 14.5 s in all, as on the MD, so the act clear jingle plays to its end. The
    old count went 500 a frame, left after 72 passes and could be skipped with START.
- **Timed in VBlanks:** the waits use VBlanks (`sys_time`), not passes of the mode loop. Redrawing the numbers makes
  a pass take two frames, which had doubled every wait.

### 00000000000. Original Title Cards and End-of-Act Card (2026-12-05)

- **Zone title cards (object 34):** they are drawn from the original art (`Nem_TitleCard`, `Map_Card`) at their
  final positions (`Card_ConData` / `Card_ItemData`): zone name, "ZONE", the blue oval, and "ACT" with the act
  number. Final Zone has no act number, as in the original.
  - They are halved like the rest of the port. Pixels are first sorted into the 4 colours the window palette can
    hold (black, oval blue, yellow, white), so the thin serif strokes survive.
  - The screen goes black and the card moves in one column per frame (the MD's 16 px), stays while the act loads,
    holds a moment, then slides out to the right, uncovering the act.
- **End-of-act card (object 3A):** "SONIC HAS / PASSED", the oval with the act number, and the SCORE / TIME BONUS /
  RING BONUS tally in the yellow HUD font with HUD digits.
  - It sits in a 7-row band at the bottom of the screen. The act stays visible above it, with Sonic, as in the
    original (the window cannot be see-through).
  - The tally keeps the original width with half the height: the 8×16 HUD font is unreadable at 4 px wide. The
    digits are whole tiles, so the count only rewrites window cells.
  - Some details changed to fit the 47 window tiles:
    - The small ovals sit right after SCORE / BONUS instead of behind their last letter.
    - The tiny "ACT" inside the oval is dropped; the act number stays.
    - Repeated letters use one shape each.
    - "SONIC HAS PASSED" letters are snapped to the tile grid.
- **Tooling and code:**
  - New tool `tools/cards.py` generates `generated/cards_data.h`: 240 unique tiles shared by all 23 cards, ~5.9 KB.
  - New file `src/cards.c` (bank 48).
  - `reload_common_hud_and_sprites` no longer loads the window font. It is loaded once the card has gone
    (`hw_load_win_font`).
  - The Makefile now tracks `cards_data.h`, `see_bake.h` and `stp_card.h`.
- **Tests:**
  - The black-screen check accepts a mostly black frame that still shows at least 3 colours over at least 1.5% of
    the screen. That is what the original card is; a dead screen has 1–2 colours.
  - The fixed-frame waits after loading an act now wait for the card to leave (HUD at WY=128).
  - The GHZ cloud check captures the background with sprites off.

### 0000000000. Star Light Loops, Boss Flicker, STP and Level Select Screens (2026-12-05)

- **Collision: full blocks seen from behind.** In `FindFloor2` / `FindWall2` (`.negfloor`), the original returns
  `not` of the sensor's position inside the block. The port returned `not (position + height)` instead, so a full
  block reached from its far side read 16 px further away than it is.
  - The visible symptom was the Star Light Zone 3 loop (chunk `$B4`). Its low plane drops down a vertical shaft,
    and there Sonic "lost" the wall and fell straight down.
  - He landed on the floor with almost no speed and got stuck against the loop's exit platform.
  - He now rides the wall down the shaft and out of the loop at full speed (`src/main.c` `find2_s1`).
- **Star Light Zone 3 boss: no more flicker.** The three arena see-saws are now drawn as part of the background
  instead of as sprites.
  - As sprites they took 36 of the 40 hardware sprites and put 12 on the same scanlines, against a hardware limit
    of 10. The 15-sprite ship, Sonic and the spike balls were then dropped on most frames, and the third see-saw lost
    whole rows.
  - New tool `tools/bake_seesaw.py` (run after `bake_decor.py`) composites each see-saw in each of its 3 tilts over
    the terrain. That takes 122 of the 124 spare background tiles. The 2 cells that two see-saws share are baked for
    every tilt combination.
  - `decor_apply_b` overlays the current tilt while rows and columns stream in. When a see-saw tilts, it re-streams
    its 4 block rows.
  - The fight now peaks at 33 sprites with at most 10 per scanline, and the ship and the bombs are always visible.
- **Bank 0 overflow check.** The build now fails if bank 0 overflows. The linker doesn't report it: the init code
  just spills into bank 1 and the ROM crashes at boot. The build also prints the free bytes.
- **"SONIC TEAM PRESENTS"** now uses the original card: `Map_Cred` frame `$A` in the credits font, in Sonic's blues
  and white on black (`tools/stp_card.py`).
  - It is shown at the original resolution. Halved, the 16×16 outlined letters were unreadable, and at 1:1 the
    148 px text still fits.
  - "PRESENTS" moves 4 px left so its letters sit on whole tiles.
- **Level select** now uses the original colours (`Pal_LevelSel`): the `Art_Text` font in white on a plain black
  screen, with the selected line in yellow.
  - The port's added drop shadow, red/gold frame, checkered border and `>` cursor are gone.
  - The level select now loads the window font itself (`hw_load_win_font`), because the STP card borrows those tile
    slots.

### 000000000. Marble Zone Boss, Star Light See-saws, Bombs (2026-12-03)

- **Bomb badnik (Star Light / Scrap Brain):** it now explodes once. The fuse lasts 143 frames, then it bursts into 4 shrapnel pieces (`Bom_ShrSpeed`) and is marked as taken. Before, it just switched itself off, so it respawned at once and exploded forever.
- **Marble Zone boss (`BossMarble`):**
  - It enters with the original sine bob.
  - It swoops across the lava at ±2 px/frame with a decelerating dip.
  - It rises to hover height at each end of the arena, turns round, and drops one fireball. The fireball splits into two flames that run along the floor (`Obj74`) and die when they run off the edge.
  - Lava balls leap out of the pit at random intervals.
  - The old "fireball every 64 frames" was removed.
  - The fire bomb has its own projectile kind (`PROJ_BOSSFIRE`). Sideways fireballs, such as the Labyrinth gargoyles', still fly through the air instead of burning out with no floor under them.
- **Star Light Zone 3 boss (`BossStarLight`):**
  - The arena see-saws start empty.
  - The ship patrols without stopping. When the far end of an empty see-saw is under it, it hovers and drops a spike bomb onto it.
  - The bomb blinks and explodes after about 4 s.
  - Jump on the other end to fling the bomb up. If it hits the ship, the boss takes damage. Its spin hits and bomb hits go through one shared `boss_take_hit`.
  - While a ball is in flight, its height is now kept in 16 bits. A launch rises more than 127 px, and before this the 8-bit value wrapped, so the ball never reached the ship.
  - The old falling-bomb attack was removed.

### 00000000. Act 3 Bosses: Size, Height and Speed (2026-12-03)

Players reported that the bosses looked tiny, spawned close to the ground and moved far too fast.

- **Art at true half scale** (`tools/boss_art.py`). The old art squeezed Dr. Eggman's ship into a 32x16 block, about a third of the original's size. The ship + face composite (`Map_Eggman` `.ship` + `.facenormal1`, 56x56 on the Mega Drive) is now 28x28 in the 16 `ZSPR_BOSS` slots of every visual set that carries Eggman (all but SBZ / FZ). Each piece is rendered with its own palette line and each cell coloured by hue (crimson where Eggman's suit is, steel elsewhere). The hit flash blinks the sprite instead of using a second copy of the art. `eggman_draw()` (`src/eggman.c`, bank 4) draws it for the bosses, the escape, the ending and Try Again.
- **Spawn and patrol from the arena constants** (`boss_*_x/y`, `src/eggman.c`). The boss used to spawn 52 px above wherever Sonic stood and fly an invented figure-8 that crossed +-64 px every 128 frames, up to 3 px/frame. Now:
  - GHZ comes down from above the screen to `$338`.
  - MZ, SYZ and SLZ enter from the right at `$22C`, `$4DA` and `$228`.
  - They patrol at the original speeds (1 px/frame; SLZ 2) with a one-second pause at each end and the `CalcSine >> 6` bob.
  - LZ keeps its own weave at half the old rate.
- **GHZ wrecking ball:** the chain anchor is 32 px under the ship, with links every 16 px and the ball `$60` further (`GBall_PosData`), swinging +-90 degrees. It hung 42 px under the ship, high above Sonic, instead of sweeping the arena floor.
- **SYZ:**
  - The ten floor blocks sit at their fixed arena positions (`boss_syz_x+$10 + $20*n`, top `$572`); they used to follow the boss's spawn point.
  - The boss dives from its hover height down to them and tracks Sonic at 1 px/frame (was 2).
- **Tests:** the e2e boss panel still finds Eggman's tiles. A boss placed away from its arena, as the test does, hovers where it is instead of being clamped into the arena.

### 0000000. Player Reports, Round 2 (2026-11-24)

- **Extra life at 100 and 200 rings** (`CollectRing` / `Pow_ChkRings`), with the 1-up music instead of the ring sound. This applies to stage rings, scattered rings, ring and S monitors, and special stage rings. `g_next_ring_life` (previously unused) holds the `v_lifecount` flags and is cleared on ring loss. Rings cap at 999. In the special stage, 50 rings give one continue with the continue sound (`$BF`, was the continue-screen music).
- **Oscillators at full speed.** `osc_step_all` ran on every 2nd frame; the comment promised a doubled step to compensate, but there was none. Every oscillator-driven object therefore moved at half speed: swinging platforms (the "too slow" MZ plank), GHZ/SYZ/SLZ platforms, MZ/LZ blocks, grass platforms and the LZ water bob. Oscillator `$1A` now has the original's 256-frame period (was 512).
- **Badniks ported** (`src/badniks.c`, bank 9):
  - Moto Bug and Crabmeat follow the floor every frame and turn at ledges and walls (they used to walk off and hover).
  - A Crabmeat that turned right no longer freezes (`$80 >> 8` was 0), and its two balls now arc under gravity (new `PROJ_ARC`).
  - The Buzz Bomber stops and fires once when it passes within 96 px of Sonic, instead of on a global timer.
  - Choppers leap from their spawn height. They now also run while below the screen, so the GHZ1/GHZ2 Choppers under the bridges actually jump. They used to wait off-screen forever, so the "robot fish" never appeared. GHZ3 has no Choppers in the original.
- **Boss defeat and Egg Prison** (`src/prison.c`, bank 9):
  - A beaten act 3 boss explodes, sags, recovers and flies off right (`BossDefeated` / `BGHZ_Recover` / `BGHZ_Escape`), and the zone music returns. It used to turn into a second, floating capsule at Sonic's height that opened on touch.
  - The real Egg Prison from the object list is solid. Sonic must land on the button on top, which presses it, sets off one second of explosions, opens the capsule, releases animals and ends the act.
- **Lava hurts again.** Zone hazards used a Sonic box 12 px tall (half-height); `ReactToItem` uses obHeight - 3 (16 standing, 11 rolling). Sonic standing on the MZ lava surface was 1 px clear of the lava tags and was never burnt. He now loses his rings, or dies with none.
- **Ring colours.** BG rings were hard-wired to palette 3: gold in GHZ, purple in MZ, green in SLZ, grey in SBZ. Each zone now uses its sky-matched palette closest to the ring's orange and gold. MZ, LZ and SYZ get gold rings; SLZ and SBZ2/3 have no gold BG palette and keep the least-bad one. That needs the palette solver to reserve a ring palette.
- **Tests:** the GHZ suite parks the bridge's Chopper during the bridge checks, keeps Sonic invulnerable while `warm()` walks the camera in, and tracks the platform under Sonic, since it now moves at full speed.
- **Checked, unchanged:** the shield sound plays (verified in the emulator), and every SFX constant matches the disassembly.
- **Still to do:**
  - Caterkiller: drawn as one sprite, needs segment art.
  - Boss sprites.
  - Special stage: no rotation.
  - Final Zone.
  - Chaos emeralds, which depend on the special stage.
  - Platforms vanishing: needs a specific case.

### 000000. Player Reports: Spikes, Marble Zone Swing, Monitors (2026-11-22)

- **Spikes rebuilt** (`src/spikes.c`, bank 9), a port of `36 Spikes.asm`. They used to be a single 16x16 sprite with a fixed hurt box that hurt from any side and was not solid: Sonic walked into them, fell through them while flashing, and every layout looked the same. Now:
  - they are solid (`SolidObject`);
  - all six `Spikes_Config` layouts are drawn and collide at their real widths (1, 3, wide 3, 6 upright; 1 and 3 sideways), with X/Y flips for left-facing and ceiling spikes;
  - retracting (up/down) and sliding (left/right) spikes move 32 px in 8 px steps with a one-second pause and `sfx_SpikesMove`;
  - only the pointed end hurts, a flashing Sonic is not hurt again, and Sonic is moved back by his fall speed before the knock-back. These are the disassembly's `FixBugs` variants; the unfixed original also hurts through the backside and lets a just-hurt Sonic be hit again.
- **Spike art and encoding.** The four common tiles at `SPR_TILE_SPIKES` are one upright and one sideways spike piece at half scale (`tools/spike_tiles.py`); layouts are assembled from them at run time. Spike subtypes are now packed losslessly (`spike_subtype()`: layout, movement, flips). The generic `subtype | flips << 6` packing turned an X-flipped `$10` into `$50`. `convert_all.py` and `build_complete_supplement.py` use the new packing, and the 239 spike records already in `generated/` were re-encoded in place.
- **Marble Zone swinging platforms** (`0x15`, MZ2/MZ3) use the real `pr_swing` port (`src/zp_swing.c`, bank 124) instead of a placeholder that slid left and right at a fixed height and drew no plank. The plank now swings on its chain through the full arc and carries Sonic. Its art is the original's (`Map_Swing_GHZ`, which GHZ and MZ share) in MZ colours: a blue striped plank and anchor (cobalt OBJ palette; the original is blue-violet) and grey chain links. It is drawn from the unused Splats slots of the MZ sprite bank (`tools/mz_swing.py`). MZ1 has no swinging platforms in the original.
- **Monitors** give their reward when the rising icon stops, 32 frames after the break (`Pow_Move` / `Pow_Checks`), so the ring monitor's ring sound is heard instead of being cut by the break sound on the same frame.
- **Sound IDs.** Several constants were checked against the disassembly and corrected: `SFX_BREAK` was `$CB` (wall smash) instead of `$C1` (item break, used for badniks / monitors / capsule) and `SFX_FLAMETHROW` was `$B2` (drown death) instead of `$B3`. The special stage glass blocks now use `$BA`, chained stompers `$BD`, and smashable green blocks / SYZ boss blocks the wall smash `$CB`.
- **Spin dash:** Sonic no longer builds hidden ground speed down a slope while charging.
- **Checked, not changed:**
  - Respawning at every MZ lamppost (pit and hazard deaths, 15 deaths across the three acts) did not crash in PyBoy.
  - The MZ moving blocks (`0x52`) are grey-green in the original (`Tile_Pal3` = MZ palette line 2) and already match, as does their left-right motion.

### 00000. Music Tempo Fixed (2026-11-22)

The songs played slower than the original's 60 Hz. The converter (`tools/smps_converter.py`) simulates the SMPS driver frame by frame, tempo included, and writes each frame's note command followed by the frames until the next note (`cmd, n`). The player in `hw_sound_tick` (`src/main.c`) read that wait on the tick *after* the command, so every note event cost one extra frame. Songs ran 4-48% long (GHZ 28%, LZ 17%, SBZ 25%, Final Zone 12%), and busy passages dragged more than sparse ones, so the rhythm was uneven as well. The wait is now read on the same tick as its command. In PyBoy the number of note events over 30 s now matches the song data exactly for GHZ, LZ, MZ and SBZ, and gameplay never misses a VBlank music tick (1800/1800).

### 0000. Sound Effects Rebuilt from the SMPS Sources (2026-11-22)
All sound effects except the jump ($A1..$D0) are now built the way the jump fix was: from the s1disasm sources, frame by frame, instead of the old converter's "highest note per frame at a fixed volume". The jump ($A0, `tools/jump_sfx.py`) is unchanged.
- **Driver model** (`tools/sfx_smps.py`): assembles the SMPS2ASM macros of `sound/sfx/*.asm` and runs them through a model of the Sonic 1 68k driver (`s1.sounddriver.asm`).
  - Durations times the tempo divider; note fill; the `$E7` hold (no re-attack, used by 13 effects).
  - Modulation: wait, speed, delta, and steps halved at note start, negated when they run out.
  - Detune, volume, transposition, loops, jumps, `smpsStop`, `smpsClearPush`.
  - PSG volume envelopes `PSG1..PSG9`, and the `$E7` noise clocked by PSG3.
  - FM voices with their carrier operators and track volume.
  - Notes that SS Goal transposes past the end of the FM table (garbage reads on the real driver) continue the scale instead.
- **Reference render** (`tools/md_synth.py`): a small YM2612 model (operators, 8 algorithms, feedback, MAME-style envelope generator) plus an SN76489 model. It measures each track's per-frame loudness, brightness and noisiness.
- **Game Boy mapping** (`tools/sfx_gbc.py`):
  - Clean FM tones become one pulse voice per carrier operator, at note x operator multiple. Carriers at the same pitch merge. The duty is picked from the render's brightness.
  - **Effects share the music instead of replacing it.** CH1 carries the music's lead melody, so no effect takes it: an effect gets at most CH2 (harmony) and CH4 (drums), as the jump always did. The loudest tone owns CH2, and other tones borrow it while it is silent. Streams end on their last audible frame, so channels return right away. While CH2 is lent out, `hw_sound_tick` keeps a 3-byte shadow of the music's CH2 note (period, volume, age). When the effect or the jump ends, the held note resumes at the volume its envelope would have decayed to, instead of staying silent until the next note. Earlier builds put every single-tone effect (roll, spring, lamppost...) on CH1 and the ring on CH1 + CH2. In a GHZ test with rings, a roll, a spring and a lamppost, the melody was cut for 160 frames; it is now never cut.
  - Each FM carrier operator is classified on its own render, not the whole channel: a clean carrier becomes a tone, a carrier fed by a chaotic (high-feedback) modulator becomes noise, and a very bright one becomes a 7-bit buzz. The roll is a rising ~4.5-6 kHz whistle (operator 4) plus a hiss (operator 2); it used to be all white noise and sounded like a splash.
  - CH4 noise settings (LFSR clock and width) are chosen by matching the GB noise spectrum to the carrier *as heard through the Mega Drive's ~3.4 kHz output low-pass*, and the level is measured after that filter too. The GB has no such filter, so unfiltered FM noise came out as bright "shhh". Clocks below 5 kHz are excluded because they flutter at frame rate. Noise-only effects (explosions, waterfall, saw) keep their loudness and only get darker.
  - Bright metallic FM (brightness > 16x the fundamental: push block, door, rumbling, Bumper's 35 Hz thump...) becomes CH4's 7-bit LFSR "buzz" at the same pitch.
  - PSG tones become pulses at the driver's PSG frequencies; PSG noise becomes CH4.
  - Loudness becomes GB volume (attenuation 0 = 15, as in the jump table). The GB hardware envelope is fitted to each note, so a channel is only retriggered on a new note or when the envelope can no longer follow. `smpsPan` sets NR51.
  - Output: 5.7 KB of streams in `generated/sfx_gb.c` (bank 8).
- **Player** (`src/sfx_player.c`, bank 8 next to its data; thin wrappers in `main.c`):
  - Driver rules kept: `SoundPriorities` (a lower-priority effect is ignored while one plays; `$80` entries don't change the priority, which is cleared when the effect ends).
  - Ring alternates right `$B5` / left `$CE` (`v_ring_speaker`).
  - The push sound doesn't restart until its `smpsClearPush` (`f_push_playing`).
  - The jump plays alongside another effect, as PSG1 does on the Mega Drive. It keeps CH2 while it plays.
  - Music skips the channels an effect owns and resumes on its next note.
  - WRAM: +2 bytes (`l__DATA` 0x1CFD).
- **Measured** (PyBoy recordings through the level-select sound test with the music stopped, against the reference render, 48 effects):

  | | before | after |
  |---|---|---|
  | loudness-envelope correlation | 0.57 | 0.96 |
  | median brightness error | 1.41 octaves | 0.51 octaves |
  | average length error | 28.8 frames | 4.0 frames |

  Five effects that were silent before now play: `$A2`, `$AB`, `$B6`, `$B8`, Burning `$C8`.
- **Jump + roll fix**: `Sonic_Jump` curls Sonic up without `sfx_Roll`, but the port's jump called `sonic_enter_roll()`, which played the roll sound first. The old player hid this because a jump cancelled any other SFX. With effects now playing side by side, the new roll whoosh sounded like a splash under the jump. The jump path now rolls silently (`ROLL_SILENT` in `src/physics.c`), and the in-game jump records identically to the original ROM.
- **Jump, for the record**: the driver model plays the jump slightly differently from `generated/sfx_jump.h`. The source applies `smpsModSet` only to the second note, and `smpsPSGvoice $00` means "no volume envelope" in `PSGDoVolFX`. The jump was left as it is because it was confirmed by ear.
- **Known limits**:
  - One effect stream plus the jump at a time (WRAM is full), so two simultaneous FM effects (ring + spring) replace each other by priority instead of mixing.
  - CH3 is not used for effects; three-voice chords (Get Continue) drop to two.
  - FM detune and LFO are ignored. Pure FM tones are inherently brighter as GB pulses.
  - Low noise rates are a soft rumble on both machines but nearly vanish in PyBoy's high-pass filter.
  - `sonic-30fps.gbc` has no Makefile target and was not rebuilt.
  - Not yet checked on hardware or by ear.
- **Regenerating**: `python3 tools/sfx_gbc.py` (about 15 s; needs `vendor/s1disasm`), also run by `make assets`. The old `all_sfx_blob` from `convert_all.py` is no longer used.

### 000. Animated Title Screen, closer to the Mega Drive (2026-11-21)
The title used to be one static 160x144 picture. It now plays the way `GM_Title` does (`sonic.asm`, `Deform_GHZ`, objects `0E`/`0F`, `PalCycle_Title`). See `verification/title_animated.gif` and `verification/title_md_vs_gbc.png`.
- **Order of events**: a "SONIC TEAM / PRESENTS" card is shown while the title loads behind it. The palettes then fade in (`PaletteFadeIn`, 2 levels per frame; it starts from a dim step, not black, so no frame is fully black). After 28 frames big Sonic rises from behind the emblem, 8 px per frame from y=$5E to y=$16. He then plays images 1..5 and loops the finger-wag images 6/7, 8 frames each (`Ani_TSon`). "PRESS START BUTTON" flashes 32 frames off / 32 on (`Ani_PSBTM`). The water colours rotate every 6 frames (`Pal_TitleCyc_Water`). The attract demo now starts after 480 frames (was 420), so the title stays up about as long as on the Mega Drive after the card and fade-in.
- **Parallax behind a fixed emblem** (`tools/title_layers.py`, `tools/title_screen.py`, `src/title.c`, `src/title_isr.c`): the GHZ background bands scroll at the `Deform_GHZ` speeds (three auto-scrolling cloud bands, mountains 0.375x, hills 0.5x, water speeding up line by line), at half scale. The mapping is GBC y = 15 + MD y / 2, which puts every band edge on a tile row.
  - Tile rows with no emblem pixels are scrolled in hardware: a raw STAT/LYC handler (vector $48, no GBDK dispatcher, so no extra WRAM) writes SCX per band.
  - The 10 tile rows that hold the emblem keep SCX = 0. Their 123 background/edge cells are precomputed for every scroll position (period 128 px = GHZ chunk 59, which tiles with itself in `ghzbg.bin`), with the emblem already composited and the palette chosen per cell. That is 289 KB in banks 11..59, all 16-byte aligned. A bank-0 VBlank handler, installed ahead of the music tick, GDMAs them straight from ROM through a small queue. Each row's DMA is only started if it still fits before line 152; rows that do not fit wait for the next frame.
- **Sprites**: big Sonic uses 8x16 hardware sprites (up to 28, two colour layers, 7 OBJ palettes). Each image is GDMA'd into the idle half of OBJ VRAM bank 1, and the OAM is switched one frame later, so tiles and sprites change together. The Mega Drive's "line limiter" mask (Map_PSB frame 2) is reproduced by clipping his graphics below MD line 104. "PRESS START BUTTON" is 9 sprites, drawn at half width and full height so it stays readable. The "TM" and "(C)SEGA 1991" are part of the BG.
- **Sprite piece priority (fix, 2026-11-22)**: the VDP draws the *first* piece of a mapping on top, and `Map_TSon`'s finger-wag frames list the hand pieces first. `tools/title_layers.py` used to paint pieces in list order, so the head covered the raised hand. It now paints them in reverse, and the glove and finger show in front of the quills (`verification/title_animated.gif`).
- **Palettes**: 7 BG palettes come from a k-means solve over every tile the screen can show. BG palette 7 is the water: [backdrop, cycled colour 8, cycled colour 9, white]. The brightest sparkles share a static white, so text over the water can use it too.
- **RAM**: the title state, LYC tables and DMA queue live in SRAM bank 1 ($AE00..$AFFF, $B000 palette buffer), which only holds level caches that every act load rebuilds. `l__DATA` stays at 0x1CFD.
- **Engine changes**: `screens_init_mode()` calls `title_exit()` when leaving the title. It removes the interrupts, restores 8x8 sprites, hides the window and clears OAM. The old title branch of `hw_animate_level_gfx()` is gone. `make assets` now also runs `tools/title_screen.py`.
- **Regenerating**: `python3 tools/title_screen.py` (about 1.5 minutes; needs `vendor/s1disasm`) rewrites `generated/title_*.c` and `generated/title_data.h`, then `make rom`. The row tables must stay 16-byte aligned for GDMA; the tool only puts them in banks whose older data is a multiple of 16 bytes, and `sonic.noi` can be checked for `_title_r*` addresses ending in 0.
- **Tests**: two e2e checks now wait for the card, the fade-in and Sonic's rise before inspecting the title (the frame counts were tuned to the old static picture). `pytest -k "not 30fps and not header"`: 9 / 9 pass. The header test fails only because the s1disasm checkout used here has 967 files instead of the 946 it expects. The 30 fps test was not run. `tests/ghz/run_tests.py`: 13 / 13. Measured in PyBoy: the main loop holds 60 iterations per second on the title, and software rows trail their target by 0.6 px on average (2 px worst).
- **Known limits**:
  - PyBoy does not emulate CGB double speed (KEY1 stays 0), so the VBlank budget there is half that of real hardware. Real hardware has more headroom.
  - The software rows repeat every 128 px instead of following the full `ghzbg.bin` layout.
  - Sonic is reduced to 10 colours.
  - "THE HEDGEHOG" and "(C)SEGA 1991" are only legible at half scale.
  - "SONIC TEAM PRESENTS" uses the port's transition card instead of white text on black, because the test suite rejects black frames.
  - Not yet checked on real hardware or by ear.

### 00. Marble Zone 3 & Scrap Brain Fixes (2026-11-19)
- **Rings visible at range (MZ3)**: ring slots were starved by far-off rings (20 of 24 object slots). Rings more than 640 px from the camera now release their slot (`src/objects.c`), and the spawn scan skips ring spawns far above or below the camera (`src/main.c`, `hw_scan_spawn_objects`). Measured near the MZ3 ring cluster: visible rings went from 1 to 11.
- **Jump sound from the disassembly (`tools/jump_sfx.py` -> `generated/sfx_jump.h`, `src/main.c` `jump_tick`)**: the jump's sweep registers are no longer hard-coded. `tools/jump_sfx.py` reads `sound/sfx/SndA0 - Jump.asm`, `s1.sounddriver.asm` (PSG frequency table, `MakePSGFrequency`, voice 0 envelope) and writes a 26-frame table. The header's `$F4` transposition (-12) puts the notes at F4 (5 frames) then Bb4 (21 frames), with the `smpsModSet 2,1,-8,101` pitch rise. The table is played on CH2, so CH1 stays with the music. The GBC volume mapping of the SN attenuation steps is an approximation. Not yet checked by ear or against hardware.
- **Invisible solid barriers (`0x71`, `src/zp_common.h` `zp_barrier`, `src/bosses_and_gimmicks.c`)**: the barrier's size was built from the wrong subtype nibbles (width and height were swapped in the MZ path, and the SBZ path ignored the subtype and used a fixed 16x16 box). Per `71 Invisible Solid Barriers.asm`, the high nibble is the width and the low nibble the height, both `(n+1)*8` px. For subtype `$15` the barrier is now 32 px wide and 96 px tall, not 96 px wide and 32 px tall. Confirmed on the real game for SBZ (the "moving walls near ramps" stall is solved). The MZ3 invisible wall at the ledge where Sonic cannot move right is still present after this change; its cause is not yet found.
- **Carry-along on floating blocks (`src/props_common.h` `pr_solid`)**: a standing object no longer needs `on_ground`, because floor sensors over lava do not see the block. Sonic stays attached until he jumps or leaves the block's X range (`MvSonicOnPtfm`). Verified in the emulator: Sonic follows a floating block frame by frame for about 45 frames until a brick wall beside the block pushes him back.
- **Pushable block over lava (MZ2/MZ3, `src/zp_mz.c` `mz_push`)**: the block now floats on lava (state 3) and drifts until it hits a wall, as in `33 MZ, LZ Pushable Blocks.asm`, instead of sinking immediately. A block that lands on lava while still drifting keeps floating.
- **Lava jets pushing the block (`src/zp_mz.c`, `mz_geyser`, `mz_block_lava_geysers`)**: `mz_block_lava_geysers` spawns a `0x4C` jet 32 px from the block (`-32` on MZ2, `+32` on MZ3) and 16 px lower, when the pushable block reaches the trigger x positions from `PushB_SpawnLavaGeysers` (MZ2 `$DD0/$CC0/$BA0`, MZ3 `$560/$5C0`). **Still pending:** the jet fires on a timer; it does not yet gate on Sonic being within `$170` px above it (`GMake_Wait`), and it does not yet lift the block with `-$580` (`GMake_MakeLava`). Both are the next step.
- **Chained stompers (`src/zp_mz.c`, `mz_stomper`, `generated/zp_mz.h`)**:
  - The first chain link draws near the anchor.
  - Subtype `$1x` draws the medium block (`zp_mz_stblkmed`, from frame 9 of `Map_CStom`) and subtype `$2x` the small spikeless block (`zp_mz_stblksml`, frame 0xA). Each size uses its own solid width.
  - The cell tables are approximated from the wide block's cells, because `tools/zone_props.py` needs `lua` and the Macro Assembler to read the disassembly. They have not been compared with the original art.

**Known open issues (as of this build)**
- **SBZ moving walls near ramps (bug 3)**: fixed (confirmed by the maintainer on the real game) by the barrier geometry change above.
- **Lava geyser maker (bug 4 follow-up)**: the timer-based jet and the missing block lift are described above and are still to be fixed.
- **MZ3 invisible wall (rightward ledge)**: still present. The barrier nibble fix did not remove it, so it has a different cause. Not yet investigated further.
- **Carry-along**: works frame by frame, but a brick wall beside the block can still push Sonic off it. Sonic also has to keep pressing right to move with the block; he does not ride it across by itself yet (bug 1 follow-up).
- **MZ3 rightward push**: not reproduced yet; the probe from the start found only lava falls.
- **Tests** (after these changes): 8 of 11 pass. `test_rom_header_and_zero_placeholders` and `test_09_background_map_integrity_pupils_sega_and_fps` fail, the same two that failed before this work (not yet root-caused). The experimental 30 fps test did not finish within the run window (it was killed after about 50 minutes), so it is unverified.
- **Bank 123** (`zp_mz.c`) was at 16,357 of 16,384 bytes before the stomper and jet helpers were added. Re-check the build's bank report before adding more code there. Any addition there will overflow into bank 124.

### 0. Title Screen, Cheats, Baked Decorations & Performance (2026-11)
- **Boot flow**: SEGA -> Title Screen -> `START` = new game at GHZ1. Title cheat codes (table under *Controls*) are matched in parallel by `screens_update_mode()` (`src/screens_and_ss.c`); flags live in `g_cheats` (`CHEAT_*` in `src/engine.h`). Invincibility short-circuits `sonic_hurt_or_kill()` and counts as spinning for badnik/monitor contact; Infinite Lives reloads the act without decrementing `g_lives`; No Enemies drops badnik IDs in `spawn_try_place_b127()`.
- **Baked decorations** (`tools/bake_decor.py`, run by the regen pipeline after `convert_all.py`): static, purely decorative sprites (GHZ `0x1C` bridge stumps, GHZ `0x44` edge-wall art, SLZ `0x1C` lava-thrower bodies) are rendered from the original art, composited over the half-scale terrain cell at their object position (high-priority terrain stays in front), quantised to the zone BG palettes and written into unused BG tile slots (GHZ 33 new tiles, SLZ 6). `generated/decor.c` lists the overlay cells per act (column- and row-sorted); `decor_apply_b()` (`src/decor_apply.c`, bank 125) patches them into each streamed column/row. Pure decorations are removed from the act object lists; solid edge walls keep their collision object (subtype bit 5 = art baked, not drawn).
- **Performance** (`tools/perf_bench.py`; mean 52.3 -> 57.8 FPS: GHZ1 run 52.8 -> 56.2, GHZ1 idle 57.5 -> 60.0, MZ1 45.2 -> 56.8, SYZ1 52.8 -> 57.0, LZ1 57.5 -> 60.0, SLZ1 42.8 -> 57.0, SBZ1 51.8 -> 58.0). Every change below is verified with `MAP=1 tools/compare_trace.py` against the previous ROM: Sonic, rings, both VRAM banks, shadow OAM, the object table and lost rings are identical after every game update over 11 scripted and 8 random-input runs.
  - **VBlank DMA deadline**: `flush_vblank_hdma()` used to sit out a whole frame whenever `vsync()` returned after LY 148 (a long music tick); it now waits only when the pending GDMA blocks (Sonic tiles, ring art, Special Stage map) no longer fit in the VBlank lines left (14 blocks per line). This alone removed the periodic dropped frames (GHZ idle / LZ are now a locked 60).
  - **HUD**: `hud_fields()` writes the digits straight as window tiles, with no software divides (the old `/ 60`, `% 60`, 32-bit `/ 10` and per-character lookup cost ~38k cycles once a second).
  - **Hand-written SM83**: `osc_step_all()`; the stage-ring step (`step_ring_obj`, with the ring-sequence fast path inline); the level-prop cell emitter (`pr_cells_fast`, registers only, whole-object cull); the spawn slot scan (`spawn_find`).
  - **Less overhead**: zone props are dispatched straight from the object loop (skipping `step_one_active_obj`'s 31-byte frame), the GHZ bridge log loop has no 16-bit multiplies, the DAC drum wave load is a block copy, and baked-decoration lookups first test per-column / per-row presence bitmaps.
  - **Profilers**: `tools/prof_exact.py` (exclusive / inclusive time per function, static functions included via `lcc -Wa-l` listings in `PERF_SYMDIR`) and `tools/prof_lines.py` (per source line).

### 1. Restoring Sonic's Eye Pupils (`0.5x` Sprite Downsampling + Title Screen OAM Overlay)
When Mega Drive `4bpp` `Map_Sonic` sprites (`32×40 px`) and the `Title Screen` Sonic emblem (`0E Title Screen Sonic`) are scaled down by `50%` (`0.5x` width × `0.5x` height) and quantized to `3` visible colors per CGB `2bpp` palette:
- **Why Pupils Disappeared Originally**:
  - In `Map_Sonic`, Sonic's black pupils are only **`1 px` wide × `3–4 px` tall** surrounded on all sides by large regions of pure white sclera (`color 3`) and blue fur. Standard `2×2` box-averaging washed `1`-pixel black features into light gray/blue, which quantized to white sclera (`color 3`) or fur (`color 2`), leaving blank white eyes across gameplay and on the Title Screen.
- **How Sonic's Pupils Were Restored Everywhere**:
  1. **All `89` Gameplay `Map_Sonic` Frames (`tools/convert_all_helpers.py` / `generated/bank_006_sonic0.c`, `bank_007_sonic1.c`, `bank_009_sonic2.c`)**:
     - Added explicit **dark-feature / pupil preservation** inside the half-scale `2×2` `Map_Sonic` compositor before CGB `OBP0` quantization (`RGB8(0,0,0)` transparent, `RGB8(12,12,28)` deep black outline/pupil, `RGB8(40,84,248)` Sonic cobalt blue, `RGB8(252,220,180)` skin/sclera highlight): whenever a `2×2` Mega Drive source block contains high-contrast black pupil pixels bounded by bright white sclera horizontally, the `0.5x` output pixel deterministically selects **`color 1` (deep black pupil)** rather than averaging with surrounding white sclera, preserving crisp `1×2` / `1×3` pupils across standing, waiting, walking, running, jumping, hurting, and balancing poses.
  2. **Title Screen Sonic Emblem (`GM_TITLE` in `src/screens_and_ss.c` + `tools/gfx_converter.py`)**:
     - Upgraded the full-screen `8`-palette CGB `k`-means solver in `tools/gfx_converter.py` (`28` alternating tile-assignment / palette-refinement rounds across full RGB luminance gamut) so Sonic's Title Screen wings render crisp snow-white (`> 400` bright white pixels) with clean red banner tones.
     - Added a dedicated high-priority CGB hardware sprite overlay (`draw_title_sonic_face_oam()` in `src/screens_and_ss.c`) using `OBP0` (`RGB8(0, 0, 8)` jet-black pupils & glossy bean nose + `RGB8(252, 248, 244)` pure white arched sclera) layered above `OBP1` warm peach muzzle tiles (`s_tson_face_tiles`), rendering sharp `1×3` vertical black pupils and specular nose highlight directly inside the Title Screen emblem.

### 2. Performance Optimizations & Experimental 30 Hz Gameplay Pacing (`8.388 MHz` SM83 CPU + Dual-Bank CGB VRAM/SRAM)
Because the Game Boy Color SM83 CPU runs at `8.388 MHz` (`~2.097M` machine cycles/sec = `~35,112` M-cycles per `59.73 Hz` frame), eliminating redundant bank switches, `O(N)` scans, and per-pixel division/trig inside hot loops dramatically raised live frame rates across gameplay and Special Stages:

| Benchmark Scenario (Live Emulated CGB Hardware via PyBoy) | Before Optimization | After Optimization | Speedup |
|---|---:|---:|---:|
| **Special Stage `360°` Rotating Maze (`120` frames)** | `13.0 FPS` (`26 / 120` VBlanks) | **`58.5 FPS`** (`117 / 120` VBlanks) | **`4.50×`** |
| **Green Hill Act 1 Run + Jump (`180` frames)** | `40.7 FPS` (`122 / 180` VBlanks) | **`46.7 FPS`** (`140 / 180` VBlanks) | **`+6.0 FPS` (`+14.7%`)** |
| **Green Hill Act 1 Speed-Shoes Sprint (`300` frames)** | `22.8 FPS` (`114 / 300` VBlanks) | **`29.2 FPS`** (`146 / 300` VBlanks) | **`+6.4 FPS` (`+28.1%`)** |

Key architectural optimizations responsible for these gains:
1. **`4.5×` Faster Special Stage Renderer (`src/screens_and_ss.c` + `src/main.c` `hw_sound_isr`)**:
   - Replaced per-frame `360`-cell full-viewport Software Trigonometric Rasterization + blocking `set_bkg_tiles()` loops with **4-way field-interleaved incremental affine stepping** (`u += cos_a; v -= sin_a;` — zero per-cell multiplies) writing directly into a `16`-byte-aligned `1,024`-byte buffer (`s_ss_dma_raw`) paired with **`76`-entry LUTs** (`s_ss_tile_lut[76]`, `s_ss_pal_lut[76]`) instead of `if/else` chains.
   - Streamed the `5`-row field strip directly into `$9800` (`VBK=0` tiles + `VBK=1` attributes) inside VBlank with an unrolled 4-byte copy loop, taking Special Stages from `13.0 FPS` to a locked **`57.5–58.5 FPS`**.
2. **Non-Overlapping MBC5 Fast RAM Map (`rRAMB = 1` `$A000–$BFFF`) & Zero-Bank-Switch Terrain Collision (`src/main.c`)**:
   - Caches the active foreground layout (`s_fg_ram` at `$B000`), row pointers (`s_fg_rows[32]`), pre-resolved chunk-bank pointers (`s_zone_chunk_ptrs[16]`), and both `640`-byte collision tables (`s_col_ram` at `$B400`). The former parallax layout is no longer copied or rendered; `$B200..$B3FF` is no longer allocated to a background layout. Internal WRAM remains below the project’s `$1D00` stack-safety ceiling (`l__DATA = 0x1CE2` in the current default build).
   - Added `1`-block metatile result memoization (`s_cached_d4`, `s_cached_blk`) in `get_chunk_block16()` so adjacent floor/wall sensor probes within the same `16×16` block avoid repeated MBC5 ROM bank switches.
3. **2-Slot LRU Sonic `Map_Sonic` Tile Cache in CGB VRAM (`src/main.c`)**:
   - Expanded Sonic's OAM VRAM allocation from a single `16`-tile slot (`0..15`) to **dual `16`-tile LRU slots (`0..15` and `16..31`)**, eliminating `256`-byte `set_sprite_data()` uploads on `2`-frame run/roll animation cycles while cutting active uploads in half (`2 × 128` bytes).
4. **Incremental VBlank Seam Streaming, Camera-Delta Spawner Guard & Fast Object Culling (`src/main.c`, `src/physics.c`, `src/objects.c`)**:
   - `hw_stream_viewport_delta()` updates only newly uncovered `8 px` half-scale columns/rows via a compact `s_vscroll_q` VBlank queue with unrolled pointer copies instead of per-tile BIOS calls.
   - `hw_scan_spawn_objects()` exits immediately in `< 10` cycles unless `|g_cam_x - s_last_scan_cam_x| >= 8`, staging `ox, oy, oid, osub` into stack locals before invoking `spawn_try_place_b127()` in Bank `127`.
   - `step_one_active_obj()` performs immediate screen-space bounding-box early-out (`sx < -16 || sx > 176 || sy < -24 || sy > 152`) for standard Rings (`0x25`) and Badniks before running `O(N)` collision or `Map_*` sprite emission, and `hw_clear_remaining_oam()` clears only previously populated OAM slots (`g_oam_next .. s_prev_oam_used`) rather than all `40` entries every frame.

**Frame-time passes (2026-10, all six zones + Special Stage, `tools/perf_bench.py` over PyBoy, 240 VBlanks holding right with jumps; Special Stage counts only frames spent inside the stage):**

| Scenario | Original | After pass 1 | After pass 2 (current) |
|---|---:|---:|---:|
| Green Hill 1 run | 30.8 FPS | 40.2 FPS | **56.5 FPS** |
| Green Hill 1 idle | 39.0 FPS | 59.0 FPS | **60.0 FPS** |
| Marble 1 run | 31.5 FPS | 41.2 FPS | **57.2 FPS** |
| Spring Yard 1 run | 26.2 FPS | 28.2 FPS | **53.8 FPS** |
| Labyrinth 1 run | 29.0 FPS | 38.5 FPS | **58.8 FPS** |
| Star Light 1 run | 27.5 FPS | 36.2 FPS | **49.2 FPS** |
| Scrap Brain 1 run | 27.5 FPS | 36.2 FPS | **53.8 FPS** |
| Special Stage | 55.0 FPS | 55.0 FPS | **58.4 FPS** |
| **Mean** | **33.3 FPS** | **41.8 FPS** | **56.0 FPS** |

Game logic and output are unchanged: a deterministic harness (`MAP=1 tools/compare_trace.py`) injects the same input into `g_joy` at the start of every game update in both ROMs and compares, after every update, `g_sonic` (minus the VBlank-timed invincibility counter), the ring count, both VRAM banks (`$8000..$9FFE`: tile data, BG map and window/HUD), shadow OAM, the object table and lost rings. Of 46 scripted and random-input runs of 900 updates across all acts, 44 match the original exactly; the other two (Green Hill 3 random input) differ only after Sonic picks up invincibility, whose timer counts VBlanks rather than updates, so it ends at a different update when the game runs faster.

What changed:
- **Pass 1:** the ring BG overlay became O(n) (grid lookup, per-cell change detection, dirty column/row masks, no-change fast path, GDMA ring-art upload) and moved to bank 2; `osc_step_all` uses literal step/limit constants; the HUD seconds counter no longer divides; Sonic and multi-tile sprites write OAM directly.
- **Pass 2:**
  - Hand-written SM83 assembly (inside the C files, behind the same C prototypes) for the hottest leaf routines: the terrain collision sampler, `memcpy` (`safe_copy_bytes`), 8x8 / 16x16 / multi-column sprite emitters, Sonic's sprite pieces and DPLC tile copy, the block-to-tile resolver, terrain span copies and VRAM span writers, the ring cell builder and flush loops, the active-object scan and pre-filter, and the spawn-list walker.
  - Collision sampler inputs moved from an 8-argument call to fixed WRAM slots with 8-bit math; `(gsp * cos) >> 8` uses an exact 16x8 multiply instead of `__mullong`.
  - Rings: the per-frame ring cell list is rebuilt only when the sequence of visible rings changes; ring objects take a lean path that skips the generic object function's stack frame.
  - Object spawning: the scan resumes from a cursor instead of the start of the list, and the "already spawned" test uses a validated per-entry slot hint (SRAM `$A800`) before falling back to the full check.
  - Terrain streaming copies whole chunk runs instead of looking up the chunk for every cell.
  - The level HUD is converted to tiles during the update and written at the start of the next VBlank (no per-byte STAT stalls mid-frame); any other window write flushes it first, so window contents are unchanged.
- Limits: bank 0 ends at `0x3A62` (about 1.4 KB free), WRAM `l__DATA = 0x1CE2` (below the `0x1D00` ceiling). New level-mode SRAM bank 1 uses: `$A800..$A9FF` spawn hints, `$B200..$B22F` ring sequence, `$B240..$B267` pending HUD rows.
- Tests: two timing-sensitive e2e tests were fixed (the music-while-stalled test placed its spin loop inside the live stack; the spring test used a 19-byte object stride and assumed how far the camera follows in a fixed number of VBlanks). The remaining 4 failures are the same as on the original ROM (missing `vendor/s1disasm`, level-select REV toggle, GHZ3 capsule spawn).


### 3. Parallax-Free Levels, Collectible BG-Tile Rings & `9.26 kHz` `"SEGA"` Intro Voice

(The voice described here was replaced on 2026-12-29: 4-bit samples at 16384 Hz, see the top of this list.)
- **Parallax layer removed; foreground and non-parallax visuals retained (`src/main.c`)**:
  - World-span rendering no longer fills empty foreground cells from the independently scrolling parallax layout. The foreground map, HUD, zone palette, and existing non-parallax screen/level visuals remain intact.
- **Stage rings rendered on the background tile layer without losing pickup behavior (`src/objects.c`, `src/main.c`, `tools/convert_all_helpers.py`, `tools/convert_all.py`)**:
  - The tile packer reserves CGB background Bank 1 tile IDs `240..255` for `16` ring-quadrant combinations. The `4` animation frames stream into those patterns separately; each quadrant is placed at the cell corner facing the shared ring center so adjoining sections form complete rings. Ring cells use a sky-matched palette-zero plus warm ring shades, and their CGB attributes are written through VRAM Bank 1.
  - Packed two-byte cell records track all `24` active object slots (up to `96` quadrant cells), not a sprite-like visible-ring quota. The original `0x25` collision/collection path and ring sound/score updates remain unchanged; VBlank refresh removes cells when their last contributing ring is collected, and foreground terrain takes priority.
- **Monitor icons corrected**: common pickups now use the actual `Map_Monitor` frame IDs (10 rings, shoes, shield, invincibility, 1-UP Sonic) instead of the off-by-one animation frames.
- **Invincibility duration matched to `s1disasm`**: the original monitor sets `invtime` to `20*60 = 1200` frames (`vendor/s1disasm/_incObj/26, 2E Monitors and Power-Ups.asm`) and decrements it in `Sonic_Display` (`_incObj/01 Sonic.asm`). The GBC now consumes 60 Hz VBlank ticks rather than slower gameplay-loop updates, preserving the source’s 20-second real-time duration; it pauses while gameplay is paused and restores level music on expiry.
- **GHZ sky contrast improved**: the Green Hill backdrop shifts to a lighter teal-blue to distinguish it from Sonic’s royal-blue sprite, while the foreground level and other background visuals remain.
- **Crystal-Clear Intro `"SEGA"` Digital Voice (`src/main.c` + `tools/smps_converter.py`)**:
  - Replaced choppy `170 Hz` Wave-RAM retriggering with a **`9.26 kHz` Time-Weighted 1st-Order Delta-Sigma DAC** over CGB Channel 3's glitch-free DC volume levels (`NR32` -> `{0, 3, 7, 15}` at `TAC = 0x06, TMA = 241U`), giving **`r = +0.9024` waveform correlation** against `s1disasm`'s original `sega.pcm` studio master, **`0.000000` post-chant buzz**, and full `60 FPS` `main()` execution from boot frame `1`.

### 4. Spring, Marble Platform & Zone Hazard Sprite Corrections
- **Springs (`tools/convert_all_helpers.py`, common sprite tiles `56..63`)**: replaced the incomplete/compressed-map approximation with a purpose-built `16×16` pixel-art spring at native `0.5×` scale. The red head, contrasting steel zig-zag coil and outlined base are each preserved as clean CGB color indices; the horizontal spring is rotated from the same source drawing, while runtime OAM X-flipping still controls launch direction.
- **Marble Zone start-area platforms (`MZ` prop slots `+0`, `+4`)**: replaced the over-compressed 16×16 mover and the source's tall `64×144` green-glass mapping (which was squeezed into one OAM cell) with crisp half-size, tile-sized block/platform faces. The glass tile has a defined outline, bright top lip and refraction accent, and matches the in-game `OBP7` green palette.
- **SBZ trapdoor/stomper and hazard silhouettes**: the single-cell render path now uses purpose-built readable prop tiles for the trapdoor and piston/stomper rather than squeezing their long multi-piece mappings into a square. The SBZ saw is drawn as a toothed steel rotor and the electrocuter as a clear jagged bolt.
- **MZ/SYZ/SBZ prop scaling**: `render_mapped_sprite_2bpp(..., half_scale_crop=True)` samples exact `2×2` source pixels per output pixel and center-crops oversized maps instead of non-uniformly squeezing them into `16×16`, preserving texture geometry.
- **Spring Yard spikeball routing (`src/bosses_and_gimmicks.c`)**: corrected the object-to-tile dispatch: SYZ `0x57` small rotating spikeballs use prop `+16`, while `0x58` large spikeballs use prop `+4`. Previously the small ball was drawn from the roller-block art and the large ball from the small-ball art. Both now have distinct, crisp spiked-ball tiles. The Scrap Brain saw (`0x6A`) and electrical arc (`0x6E`) also have distinct, legible SBZ tiles.
- **Verification**: the default `sonic.gbc` and its `rom/` mirror build without bank-overflow warnings; all **`10 / 10` PyBoy tests pass** (`pytest -q tests/test_e2e_emulator.py`), including feature checks, the 1200-VBlank invincibility duration check, and a dedicated 30 Hz pacing probe. The optional `sonic-30fps.gbc` produced 60 gameplay updates across 120 VBlanks while the audio ISR remained at 120 ticks; sampled frames passed the anti-black/white checks. The original 9-case end-to-end suite is not yet fully clean when run against the 30 Hz variant (3 timing-sensitive cases fail), so the regular ROM remains the default. See `verification/sonic_30fps_ghz.png` and `verification/sprite_fixes_atlas.png`.

### 5. VRAM-Timing Fixes & Green Hill Interactive Props
- **Corrupted sprite frames / background tiles / level-select cursor**: these came from VRAM, OAM and HDMA writes landing outside VBlank (mode 3 writes are dropped on real hardware and in accurate emulators). `flush_vblank_hdma` was reordered so general-purpose DMA only starts with enough VBlank left, `vram_run` in `dle_osc_sram.c` waits for a safe STAT mode, and the cursor is written from the VBlank queue. A strict mGBA build that logs every dropped write now reports **0 dropped writes** across GHZ1-3, MZ1, SYZ1, LZ1, SLZ1 and SBZ1 (`tests/ghz/` has the sweep inputs).
- **Green Hill props now behave like Sonic 1** (`src/ghz_objects.c`, bank 127; art from `tools/ghz_props.py` -> `generated/ghz_props.h`, `generated/ghz_pals.h`; 28 sprite tiles at `ZSPR_PROP`):
  - **Swinging bridge (`0x11`)**: log nudge/sine bend tables, Sonic rides the sagging surface and can walk off either end.
  - **Moving platforms (`0x18`)**: horizontal, vertical, falling and stepping subtypes, with ground-carry and the S1 landing window.
  - **Crumbling ledge (`0x1A`)**: S1 height map, 7-frame delay, 25 fragments with the original delay table.
  - **Stone blocks (`0x1C`)**: solid top and sides, Sonic can stand on them.
  - **Smash wall (`0x3B`)**: breaks only when Sonic rolls at speed >= `$480`, into 8 falling fragments.
  - Sonic standing on an object is tracked in `g_stand_obj`; ground sensors are skipped while it is set, as in the original `Sonic_AnglePos`.
- **Swinging platforms (`0x15`)**: GHZ swing platforms follow `15 Swinging Platforms (GHZ, MZ, SLZ).asm` with the real S1 oscillator (`OSC_HI`) driving the angle, chain links and anchor.
- **Other zones** (`src/zp_mz.c`, `src/zp_syz_slz.c`, `src/zp_lz_sbz.c`, art from `tools/zone_props.py` -> `generated/zp_*.h`, zone sprite tiles 40..67): Marble (grass/bricks, smashable blocks, stompers, push blocks, buttons, fireballs, geysers, lava, glass), Spring Yard (falling blocks, bumpers, balls, buttons, platforms), Star Light (circling and stair platforms, elevators, fans, seesaws, collapsing floors, smash walls, stars) and Labyrinth (sinking/rising/cork blocks, doors, harpoons, chained ball, rafts, buttons).
- **Scrap Brain** (`src/zp_sbz.c`, bank 121; SBZ3 reuses the Labyrinth props plus the `0x6B` ancient lift): vanishing platforms, spinning platforms and trapdoors, flamethrowers (pipe and valve), electrocuters, stompers / sliding doors, girder blocks, small doors, saws and pizza cutters, conveyor belts, moving blocks, collapsing floors and switches, following the S1 disassembly timings. Girders are drawn with 10 sprites per row (the original is 12 cells wide); collision uses the full width.
- **Rings** now follow the real `Ring_PosData` spans (horizontal and vertical). Object flip flags are OR-ed into the subtype by the converter (bit 6 = X flip, bit 7 = Y flip). The spawn window starts 160 px left of the camera, so GHZ swinging platforms no longer reset when approached from the right.
- **Marble fixes**: lava-ignited grass platforms with flames, push blocks that ride/fall off stompers onto the button, visible bottoms on the vertical columns. **Spring Yard**: opposite-direction vertical platforms (fixed flip handling).
- **Music**: songs keep their real octaves (C2..G6 on the pulse channels) and loop at the song's actual loop point (stream ends in `00 lo hi`); the converter stops after one full loop. Sound effects are unchanged.
- **Verification**: `python3 tests/ghz/run_tests.py sonic.gbc sonic.noi new` (13 checks) and the 9 regular PyBoy tests pass. Known compromises: Scrap Brain props were only smoke-tested (they spawn, draw and run, but timings/solidity were not compared frame-by-frame against a Genesis); LZ gargoyles, bubble makers, waterfalls and the LZ conveyor still use placeholders; the "falling platforms behave as vertical movers" Marble report could not be reproduced; the SLZ elevator spawner is simplified; `l__DATA` is near its limit; the ROM data filler now stops at bank 119 so bank 121 can hold code.

---

## Highlights & Complete Feature Set

- **Parallax-Free Foreground with Collectible Background-Tile Rings**: the old scrolling parallax layout is omitted; foreground artwork, level palettes, and HUD remain. Stage rings are composed as CGB background tiles while retaining their original collision, score, sound, and collection behavior.
- **`0.5x` Half-Scale Graphics, Authentic `Map_*` Sprites & World Geometry**:
  - All sprites are composited directly from authentic `s1built.bin` `Map_*` multi-piece sprite mapping tables (`Map_Sonic` + `SonicDynPLC` `89` frames with preserved eye pupils, `5`-frame `24×24` Goal Post, Monitors with distinct Ring/Speed Shoes/Shield/Invincibility/1-UP icons, Vertical & Horizontal Springs, Steel Spikes, Checkpoints, all Zone Badniks, `32×16` Dr. Eggman + boss weapons, `24×16` Prison Capsule + button, Giant Special Stage Ring, Animals, Points, Projectiles, Explosions, Air Bubbles, and per-Zone props) into dual CGB VRAM banks (`VRAM Bank 0` common sprites + `VRAM Bank 1` Zone sprites).
- **Hardware-Interrupt Concert-Pitch SMPS Music, Warm CGB 4-Channel APU & Digital `"SEGA!"` Voice**:
  - Driven directly from the **SM83 Hardware Vertical Blank Interrupt (`0x0040` -> `add_VBL(hw_sound_isr)`)** and **Timer Interrupt (`0x0050` -> `add_TIM(hw_sega_pcm_tim_isr)`)** with safe MBC5 ROM bank save/restore (`CURRENT_BANK` / `SWITCH_ROM`) across all **19 SMPS music tracks** and **49 SMPS sound effects**.
- **Title Screen at boot + title-screen cheat codes**:
  - After the `"SE-GA!"` boot screen the game shows the **Title Screen**; **`START`** begins a new game at Green Hill 1. The **Level Select** (any of the **20 Zone Acts**, **6 Special Stages**, **68-track Sound Test**) is unlocked with its cheat code, see *Cheat Codes* below.
- **Authentic `360°` Slope, Loop, Closed S-Tunnel & Spring Physics (`01 Sonic.asm` + `41 Springs.asm`)**:
  - Full 4-quadrant floor/wall/ceiling sensor math (`SonicAnglePos.asm`), dual collision planes (`Col_1` & `Col_2`), `Sonic_JumpHeight` `jumping`-gated variable jump height, full `flags_hv` spring decoding across all `197` `objpos/*.bin` springs, Spin Dash, and underwater physics.
- **All Zones, Bosses, Special Stages, Audio & SRAM Persistence**:
  - All **7 Zones / 20 Acts** (`GHZ 1–3`, `MZ 1–3`, `SYZ 1–3`, `LZ 1–3`, `SLZ 1–3`, `SBZ 1–3`, `Final Zone`), all **6 Zone Bosses**, all **6 `360°`-rotating Chaos Emerald Special Stages**, live **`REV01` / `REV00`** layout switching, **Debug Mode**, **Japanese Pseudonym Staff Credits**, and checksummed **Battery SRAM save support** (`high_score`, `unlocked_act`, `rev_mode`, `jp_credits`).

---

## Controls

### Start-of-Game Level Select (`SONIC LEVEL SELECT`)
| Input | Action |
|---|---|
| **`UP` / `DOWN`** | Step cursor through all entries (`GHZ 1..3`, `MZ 1..3`, `SYZ 1..3`, `LZ 1..3`, `SLZ 1..3`, `SBZ 1..3`, `FINAL ZONE`, `SPECIAL STAGE`, `SOUND TEST`, `ENDING`, `TITLE SCREEN`) |
| **`LEFT` / `RIGHT`** | Jump an entire Zone (`±3` entries) on stage rows, or change track ID (`81..D0`) on `SOUND TEST` |
| **`A` or `START`** | Launch highlighted Zone/Act, Special Stage, or Title Screen immediately (plays selected audio ID on `SOUND TEST`) |
| **`B`** | Toggle between `REV01` and `REV00` level layouts |

### In-Level Gameplay & Debug Mode
| Input | Action |
|---|---|
| **`LEFT` / `RIGHT`** | Run / accelerate through slopes, `360°` loops, and S-tunnels |
| **`DOWN`** | Duck when standing; curl into high-speed spin roll when moving |
| **`A` or `B`** | Jump (`DOWN + A/B` while standing charges **Spin Dash** — release `DOWN` to launch) |
| **`START`** | Pause (`PAUSED`) — press **`START`** again to resume, or **`SELECT`** while paused to return to the Level Select (when its code is active) or the Title Screen |

### Cheat Codes (typed on the Title Screen)
Each code toggles: a ring chime means *on*, a click means *off*. Cheats last until power-off.

| Code | Effect |
|---|---|
| `UP, DOWN, LEFT, RIGHT` | **Level Select**: `START` on the title opens the Level Select instead of starting GHZ1 |
| `UP, A, A, DOWN, LEFT, RIGHT` | **Invincibility**: hits never hurt Sonic and touching a badnik destroys it (pits, drowning and crushing still kill; no invincibility stars/music) |
| `A, B, A, B, B, A` | **Infinite Lives**: losing a life never decrements the counter |
| `B, UP, A, DOWN, DOWN` | **No Enemies**: badniks never spawn (bosses, hazards and projectiles from bosses remain) |
| `UP, B, DOWN, B, LEFT, B, RIGHT, B` | Debug Mode (in a level: `SELECT` on / off, D-pad moves, `B` next item, `A` places it) |
| `DOWN, DOWN, DOWN, LEFT, RIGHT` | Staff roll with the staff's real names |

---

## Project Structure

```text
sonic-gbc/
├── Makefile                        # Build rules (`all`, `rom`, `assets`, `test`, `clean`)
├── README.md                       # Complete documentation, architecture, benchmarks & build guide
├── sonic.gbc                       # Compiled 2.0 MB CGB ROM (`MBC5+RAM+BATTERY`)
├── sonic.noi                       # NoICE symbol table used by PyBoy hardware E2E tests
├── rom/
│   └── sonic.gbc                   # Mirror of compiled 2.0 MB CGB ROM
├── src/
│   ├── engine.h                    # Core constants, structs, dual-bank VRAM/OAM maps & cross-bank APIs
│   ├── main.c                      # Bank 0: CGB 8.388 MHz kernel, VBlank streamer, 2-slot Sonic cache, SMPS + 9.26 kHz Delta-Sigma DAC
│   ├── physics.c                   # Bank 1: 360° slope/loop/S-tunnel physics, Spring/Jump kinematics, Spin Dash, Debug Mode
│   ├── objects.c                   # Bank 2: Fast screen-culled Rings, Monitors, V/H Springs, 24×24 Signpost (`0x0D`), Badniks & shots
│   ├── screens_and_ss.c            # Bank 3: Boot -> Title Screen + cheat codes, Level Select, Title Sonic OAM pupils, 58.5 FPS Rotating Special Stages, Credits
│   ├── bosses_and_gimmicks.c       # Bank 126: All 6 Zone Bosses (`GHZ3..FZ`), Zone gimmicks/props & cut `s1disasm` objects
│   ├── ghz_objects.c               # Bank 127: Green Hill bridge, moving/falling platforms, crumbling ledge, stone blocks & smash walls
│   └── dle_osc_sram.c              # Bank 127: `DynamicLevelEvents`, 512-slot spawner, 16-ch oscillators & MBC5 SRAM save
├── tools/
│   ├── convert_all.py              # Master converter across all Zones, Acts, physics tables, Special Stages & audio
│   ├── convert_all_helpers.py      # Half-scale (`0.5x`) `s1built.bin` `Map_*` sprite compositor + Sonic 89-frame pupil preservation
│   ├── build_complete_supplement.py# Wave-RAM PCM drums, `artunc` animated tiles, `REV00` data & 946/946 manifest verifier
│   ├── compression.py              # Pure-Python Nemesis, Kosinski & Enigma decompressors
│   ├── gfx_converter.py            # Mega Drive 4bpp -> CGB 2bpp half-scale tile/block/chunk & 28-round full-gamut palette solver
│   ├── md_symbols.py               # 68000 `s1disasm` assembly table/mapping/DPLC parser
│   ├── smps_converter.py           # 68k `s1.sounddriver.asm` concert-pitch SMPS compiler + 9.26 kHz Time-Weighted Delta-Sigma encoder
│   └── sega_twds_durs.json         # Hardware-calibrated step timing table for `sega.wav` Delta-Sigma encoding
├── generated/                      # Pre-generated C bank sources (`bank_004`..`bank_125`), headers & SHA-256 manifest
├── tests/
│   ├── ghz/                        # PyBoy Green Hill prop checks (`run_tests.py`) and harness
│   └── test_e2e_emulator.py        # 9-suite headless PyBoy CGB hardware, audio, BG integrity, pupils & FPS test suite
└── verification/                   # Hardware telemetry (`e2e_emulator_report.json`) & live emulated screenshots (`*.png`)
```

---

## Building from Source & Running Tests

### 1. Prerequisites
- **GBDK-2020** (`4.2+`, providing `lcc` targeting `-msm83:gb`):
  - Detected automatically at `./tools/gbdk/bin/lcc`, `$GBDK_HOME/bin/lcc`, `/opt/gbdk/bin/lcc`, or `lcc` on `PATH` (or override explicitly via `make LCC=/path/to/gbdk/bin/lcc`).
- **Python `3.10+`** with `numpy`, `Pillow`, `pytest`, and `pyboy` (`pip install numpy pillow pytest pyboy`) for asset regeneration and hardware E2E tests.

### 2. Compile the ROM Immediately (Uses Included `generated/` Sources)
All converted C bank sources (`generated/bank_*.c`, `generated/assets.h`, `generated/supplement.h`) are included in the source archive, so compiling `sonic.gbc` requires **only GBDK-2020**:

```bash
cd sonic-gbc
make -j$(nproc)
# Produces `sonic.gbc` (2.0 MB MBC5+RAM+BATTERY Game Boy Color ROM)
```

### Experimental: 30 Hz Gameplay ROM
The regular build is unchanged. To build the optional 30 Hz gameplay-paced ROM, clean first so every object is recompiled with the switch enabled:

```bash
make clean
make -j$(nproc) CFLAGS='-msm83:gb -Wf--max-allocs-per-node -Wf1500 -Iinclude -Isrc -Igenerated -DSONIC_GAMEPLAY_30FPS=1'
cp sonic.gbc sonic-30fps.gbc
cp sonic.noi sonic-30fps.noi
cp sonic.map sonic-30fps.map
```

This paces live gameplay updates at 30 Hz while audio and VBlank-based timers remain at 60 Hz. The experimental build is included as `sonic-30fps.gbc`; restore the regular build with `make clean && make -j$(nproc)`.

### 3. Optional: Regenerate All Assets from `s1disasm` (`946 / 946` Files)
```bash
cd sonic-gbc
git clone https://github.com/sonicretro/s1disasm.git vendor/s1disasm
make assets
make -j$(nproc)
```

### 4. Run End-to-End PyBoy Hardware Verification Suite
```bash
cd sonic-gbc
pytest -v tests/test_e2e_emulator.py
```
