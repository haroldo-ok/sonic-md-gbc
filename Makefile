# Sonic the Hedgehog — Complete Half-Scale (0.5x) Game Boy Color (MBC5 CGB) Port Makefile
# Source Assets: vendor/s1disasm (https://github.com/sonicretro/s1disasm)

LCC ?= $(if $(wildcard $(CURDIR)/tools/gbdk/bin/lcc),$(CURDIR)/tools/gbdk/bin/lcc,$(if $(GBDK_HOME),$(GBDK_HOME)/bin/lcc,$(if $(wildcard /opt/gbdk/bin/lcc),/opt/gbdk/bin/lcc,lcc)))
PYTHON   ?= python3
OBJ_DIR  := obj
ROM_DIR  := rom
ROM_OUT  := sonic.gbc

CFLAGS   := -msm83:gb -Wf--max-allocs-per-node -Wf1500 -Iinclude -Isrc -Igenerated
LDFLAGS  := -msm83:gb -Wm-yC -Wm-ynSONIC1GBC -Wl-yt0x1B -Wl-yo128 -Wl-ya4 -Wl-j -Wl-m

ENGINE_SRCS := src/main.c src/physics.c src/objects.c src/screens_and_ss.c src/bosses_and_gimmicks.c src/dle_osc_sram.c src/ghz_objects.c src/zp_mz.c src/zp_syz_slz.c src/zp_lz_sbz.c src/zp_mz2.c src/zp_sbz.c src/decor_apply.c src/title.c src/title_isr.c src/sfx_player.c src/spikes.c src/zp_swing.c src/badniks.c src/prison.c src/eggman.c src/cards.c src/syz_pillar.c src/fz_boss.c src/fz_boss_art.c src/giant_ring.c src/ssr_card.c src/monitor.c src/sega_screen.c src/credits.c src/ending.c src/ending_art.c src/lz_zone.c src/sbz_zone.c src/lz_boss.c src/lz_conveyor.c src/debug_mode.c
GEN_SRCS    := $(sort $(wildcard generated/*.c))

ENGINE_OBJS := $(patsubst src/%.c,$(OBJ_DIR)/src_%.o,$(ENGINE_SRCS))
GEN_OBJS    := $(patsubst generated/%.c,$(OBJ_DIR)/gen_%.o,$(GEN_SRCS))
ALL_OBJS    := $(ENGINE_OBJS) $(GEN_OBJS)

.PHONY: all assets rom test clean

all: rom

assets:
	rm -rf $(OBJ_DIR)
	$(PYTHON) tools/convert_all.py
	$(PYTHON) tools/build_complete_supplement.py
	$(PYTHON) tools/title_screen.py
	$(PYTHON) tools/sfx_gbc.py
	$(PYTHON) tools/music_gbc.py
	$(PYTHON) tools/ssr_card.py
	$(PYTHON) tools/zone_extra.py
	$(PYTHON) tools/debug_lists.py

$(OBJ_DIR)/src_%.o: src/%.c src/engine.h src/props_common.h src/zp_common.h generated/assets.h generated/supplement.h generated/ghz_props.h generated/ghz_pals.h generated/zp_mz.h generated/zp_syz.h generated/zp_slz.h generated/zp_lz.h generated/zp_sbz.h generated/zp_pals.h generated/decor.h generated/title_data.h src/title_isr.h src/sfx_player.h generated/sfx_gb.h generated/zp_mz_swing.h src/badniks.h src/solid_s1.h generated/eggman_cells.h generated/cards_data.h generated/see_bake.h generated/stp_card.h generated/ss_tiles.h generated/hud_tiles.h generated/syz_pillar.h generated/fz_boss.h generated/giant_ring.h generated/ssr_card.h src/zone_extra.h generated/zone_extra_lz.h generated/zone_extra_conv.h generated/zone_extra_sbz.h generated/debug_lists.h
	@mkdir -p $(OBJ_DIR)
	@if [ -d "$(CURDIR)/tools/gbdk" ]; then chmod -R +x "$(CURDIR)/tools/gbdk"; fi
	$(LCC) $(CFLAGS) -c -o $@ $<

$(OBJ_DIR)/gen_%.o: generated/%.c generated/assets.h
	@mkdir -p $(OBJ_DIR)
	$(LCC) $(CFLAGS) -c -o $@ $<

$(OBJ_DIR)/gen_title_%.o: generated/title_%.c generated/title_data.h
	@mkdir -p $(OBJ_DIR)
	$(LCC) $(CFLAGS) -c -o $@ $<

rom: $(ALL_OBJS)
	@mkdir -p $(ROM_DIR)
	$(LCC) $(LDFLAGS) -o $(ROM_OUT) $(ALL_OBJS)
	@# bank 0 overflow is not a link error: _GSINIT / _GSFINAL just spill past 0x4000 and the ROM crashes at boot
	@python3 -c "import re,sys; e=max(int(a,16)+int(l,16) for a,l in re.findall(r'^_(?:CODE|HOME|INITIALIZER|GSINIT|GSFINAL) +([0-9A-F]+) +([0-9A-F]+)', open('sonic.map').read(), re.M)); sys.exit('ERROR: bank 0 overflows by %d bytes (ends at 0x%X)' % (e-0x4000, e)) if e > 0x4000 else print('bank 0: %d bytes free' % (0x4000-e))"
	@# nor is an overfull ROM bank
	@python3 -c "import re,sys; b=[(k,int(v)) for k,v in re.findall(r'^_CODE_(\d+) .*?= +(\d+)\. bytes', open('sonic.map').read(), re.M) if int(v) > 16384]; sys.exit('ERROR: overfull banks %s' % b) if b else None"
	@cp -f sonic.gbc $(ROM_DIR)/sonic.gbc 2>/dev/null || true
	@cp -f sonic.map $(ROM_DIR)/sonic.map 2>/dev/null || true
	@cp -f sonic.noi $(ROM_DIR)/sonic.noi 2>/dev/null || true
	@rm -f $(OBJ_DIR)/*.lst $(OBJ_DIR)/*.asm $(OBJ_DIR)/*.sym sonic.ihx
	@ls -lh $(ROM_OUT)

test: rom
	pytest -v tests/test_e2e_emulator.py

clean:
	rm -rf $(OBJ_DIR) $(ROM_OUT) sonic.map sonic.noi sonic.ihx $(ROM_DIR)
