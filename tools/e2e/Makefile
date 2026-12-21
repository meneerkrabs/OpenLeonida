# Invoked from tests/e2e/menu_e2e.py in tools/romp/vise-luau.
root := ../../..
menu := $(root)/LeonidaMenu
loader := $(root)/LeonidaLoader/source
out := build/e2e
sdk := ../sdk-integratie
deck := ../sdk-deck-plugin

# Use the bytecode-only VM object list and flags without building the CLI or SDK.
override B := $(out)/vm
include VM.mk

vpath %.c $(root)/tests/e2e $(loader) $(menu)/src $(menu)/tests menu-link/src-vise $(sdk)/src $(deck)/src
modules := menu_host script_host bridge mcp_host_stub mcp_menu_stub menu_lifecycle tick_rpc \
           mcp_protocol mcp_menu fs_client savedloc mcp_savedloc vise_script_manager \
           vise_lua_bindings ps5_vise_host ps5_vise_backend_openleonida deck_plugin
c_objects := $(addprefix $(out)/,$(addsuffix .o,$(modules)))
opts := -std=gnu17 -O1 -Wall -Wextra -Werror -Wno-unused-function -ffp-contract=off \
        -DOL_TICK_RPC -DMCP_MENU_STUB_NO_PAGE -DOL_VISE_ON=1 -I$(menu)/src -I$(loader) \
        -I. -I$(out)/include -I$(deck)/include -I$(sdk)/include -I$(sdk)/vendor/VISE/sdk/include \
        -isystem luau/VM/include

.PHONY: host
host: $(out)/menu_host

$(out)/menu_host: $(c_objects) $(B)/embed.o $(objects)
	@clang++ $^ -lm -o $@

# Supply the include layout used by the menu build without touching menu sources.
$(out)/include/vise:
	@mkdir -p $(out)/include
	@ln -s ../../../menu-link/src-vise $@

$(out)/%.o: %.c $(root)/tools/e2e/Makefile | $(out)/include/vise
	@clang $(opts) -MMD -MP -c $< -o $@

-include $(c_objects:.o=.d)
