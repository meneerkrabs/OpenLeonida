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
full: $(OUT)/$(ELF)
$(OUT)/$(ELF): $(OBJ) $(SDKOBJ) menu.ld Makefile ../../tools/menu.mk
	$(LD) $(LDFLAGS) -o $@ $(OBJ) $(SDKOBJ)
QUICK := $(OUT)/quick
$(QUICK)/%.o: src/%.c Makefile ../../tools/menu.mk
	@mkdir -p $(QUICK)
	@$(CLANG) $(filter-out -flto,$(CFLAGS)) $(EXTRA) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
-include $(QUICK)/runtime.d $(QUICK)/native_call.d
quick: $(QUICK)/runtime.o $(QUICK)/native_call.o $(SDKOBJ)
	$(CLANG) $(filter-out -flto,$(CFLAGS)) $(EXTRA) -c ../../tests/linkcheck.c -o $(QUICK)/entry.o
	$(LD) -shared -Bsymbolic --no-undefined --gc-sections -e linkcheck -T menu.ld -o $(QUICK)/check.elf $(QUICK)/entry.o $^
