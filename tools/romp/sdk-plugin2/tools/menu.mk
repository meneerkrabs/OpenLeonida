# De originele Makefile bepaalt de bronlijst, KEEP, CFLAGS en LDFLAGS.
include Makefile
OUT := ../ps5
OBJ := $(patsubst src/%.c,$(OUT)/menu-obj/%.o,$(SOURCES))
SDKOBJ := $(addprefix $(OUT)/$(OBJDIR)/,$(SDKFILES))
EXTRA := -DOL_VISE_RUNTIME -I../../include -I../../vendor/VISE/sdk/include
$(OUT)/menu-obj/%.o: src/%.c Makefile ../../tools/menu.mk
	@mkdir -p $(dir $@)
	@$(CLANG) $(CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
-include $(OBJ:.o=.d)
.PHONY: full quick
# Alleen de integratielinks gebruiken de uitgebreidere exportlijst.
VISELD := $(OUT)/$(OBJDIR)/menu-vise.ld
$(VISELD): menu.ld ../../tools/menu.mk
	@test "$$(grep -Fc 'global: memset; memcpy; local: *;' $<)" = 1
	@sed 's/global: memset; memcpy;/global: memset; memcpy; vise_plugin_init; vise_plugin_shutdown; vise_halfhp_init; vise_halfhp_shutdown;/' $< > $@
	@grep -q vise_halfhp_shutdown $@
full: $(OUT)/$(ELF)
$(OUT)/$(ELF): $(OBJ) $(SDKOBJ) $(VISELD) Makefile ../../tools/menu.mk
	@rc=0; $(LD) $(subst menu.ld,$(VISELD),$(LDFLAGS)) -o $@ $(OBJ) $(SDKOBJ) || rc=$$?; \
	  echo $$rc > $(OUT)/$(OBJDIR)/link.rc; exit $$rc
QUICK := $(OUT)/quick
$(QUICK)/%.o: src/%.c Makefile ../../tools/menu.mk
	@mkdir -p $(QUICK)
	@$(CLANG) $(filter-out -flto,$(CFLAGS)) $(EXTRA) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
-include $(QUICK)/runtime.d $(QUICK)/native_call.d
quick: $(QUICK)/runtime.o $(QUICK)/native_call.o $(SDKOBJ) $(VISELD)
	$(CLANG) $(filter-out -flto,$(CFLAGS)) $(EXTRA) -c ../../tests/linkcheck.c -o $(QUICK)/entry.o
	$(LD) -shared -Bsymbolic --no-undefined --gc-sections -e linkcheck -T $(VISELD) -o $(QUICK)/check.elf $(QUICK)/entry.o $(filter %.o,$^)
