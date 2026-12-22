# Loaded after the private VISE Makefile only for PANDAMART=1.
CFLAGS += -DOL_PANDAMART -Isrc/vise
build/vise/shop.o: CFLAGS += -isystem $(PS5SDK)/target/include
VISE_OBJS += $(VISE_DIR)/lib/libmenu_core.a
