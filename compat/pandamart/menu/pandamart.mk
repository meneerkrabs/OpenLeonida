# Loaded after the private VISE Makefile only for PANDAMART=1.
CFLAGS += -DOL_PANDAMART -Isrc/vise
build/vise/shop.o: CFLAGS += -isystem $(PS5SDK)/target/include
VISE_OBJS += $(VISE_DIR)/lib/libmenu_core.a
# Keep the offline shop image below its existing PT_LOAD ceiling.
build/xhair_style.o build/fun_pinball.o build/fun_bloodgore.o build/fun_ufo.o build/self_powers.o \
build/items.o build/gfx_tick.o build/pad.o build/settings.o build/mdsl_actions.o build/mdsl_runtime.o \
build/mcp_menu.o build/patches_menu.o build/weapon_loadout.o build/weapon_aimbot2.o build/fun_extra2.o \
build/paint_preview.o build/scan.o build/community_presets_menu.o build/spooner_browser.o: CFLAGS += -Oz
