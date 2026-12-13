# Homebrew clang/LLD 22.1.8 = the toolchain recorded in the original's .comment (brew install llvm@22 lld@22).
CLANG := /opt/homebrew/opt/llvm@22/bin/clang
LD := /opt/homebrew/opt/lld@22/bin/ld.lld
# The original is one translation unit (every function local, cross-module inlining, definition-order layout).
# ThinLTO-free full LTO plus the version script (local: *) reproduces that: everything is internalised and inlined
# across modules. Entry points reached only by the loader (by symbol offset) are kept alive with -u; the loader-
# written globals are listed too so LTO cannot constant-fold their zero initialisers. teleport_tick/gfx_tick are
# out of line in the original (single callers: script_hook 0x467, acq_hook 0xc5f5); -u keeps them that way.
CFLAGS := -Isrc -target x86_64-pc-freebsd12-elf -ffreestanding -fno-builtin -nostdlib -fPIC -O2 -std=gnu17 -mavx2 -mfma -mbmi -mbmi2 -momit-leaf-frame-pointer -flto -Wall -Wextra
KEEP := script_hook pad_hook acq_hook teleport_tick gfx_tick g_orig g_args g_fnGettimeofday g_fnUtcToLocal g_acq_orig
# Globals the code only writes (debug event ring, hook log, …): the original is a non-LTO TU where external-linkage
# globals cannot be dropped, so their stores stay. Under LTO they would be internalised and the stores deleted.
CFLAGS += -DOL_TICK_RPC -DOL_VO_RELAY
KEEP += ol_vo_box
KEEP += ol_rpc_box ol_rpc_enqueue ol_rpc_take ol_mcp_dispatch ol_menu_ready ol_menu_status_reply ol_status_submit ol_status_take ol_fs_read ol_fs_write ol_fs_list maploc_count maploc_tick maploc_label maploc_placeholder maploc_get maploc_pretty maploc_select ol_fs_tick ol_fs_busy ol_mcp_extra ol_mcp_menu savedloc_reload savedloc_tick savedloc_save_begin ol_osk_open ol_osk_poll savedloc_count savedloc_get savedloc_status savedloc_parse
KEEP += g_patchesMask g_patchesReplayRequest
KEEP += g_spoonerReq g_spoonerArg g_spoonerCash g_spoonerAnimal g_spoonerRain g_spoonerRainMax g_spoonerFreeze g_spoonerMapIcons
KEEP += g_evt g_hookLog g_dbgOn g_padTsc g_dbgSig g_dbgX g_dbgW g_dbgY g_dbgThrW g_dbgThrR g_animOn g_iconsOn \
	g_vsDist g_fakeFrames g_fakePad
LDFLAGS := -shared -Bsymbolic --no-undefined -z max-page-size=0x4000 --build-id=none -e menu_entry -T menu.ld $(addprefix -u ,$(KEEP))
SOURCES := $(filter-out src/vo_net_none.c,$(wildcard src/*.c src/tables/*.c))
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))

.PHONY: all clean
all: LeonidaMenu.elf
LeonidaMenu.elf: $(OBJECTS) menu.ld Makefile
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
build/%.o: src/%.c Makefile
	@mkdir -p $(dir $@)
	$(CLANG) $(CFLAGS) -MMD -MP -c $< -o $@
clean:
	rm -rf build LeonidaMenu.elf
-include $(OBJECTS:.o=.d)
