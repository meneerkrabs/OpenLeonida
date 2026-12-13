# openleonida-watch: dezelfde bewaker, maar voor de OpenLeonida-loader.
#
# Bron is ../leonida-watch/leonida-watch.c uit dit project. De paden, het log en de
# pauzevlag zijn OpenLeonida-specifiek; de logica is ongewijzigd.
#
# Bouwen: make PS5_PAYLOAD_SDK=/path/to/home/ps5-payload-sdk-install

PS5_PAYLOAD_SDK ?= /path/to/home/ps5-payload-sdk-install
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk

CFLAGS ?= -Wall -Wextra -Werror -O2 -g

AUTO  = /data/ps5_autoloader
LOADER = $(AUTO)/openleonida-loader.elf

DEFS = -DWATCH_VERSION='"1.1"' \
       -DSEND_PATH='"$(LOADER)"' \
       -DOWN_LOCK='"$(AUTO)/openleonida-watch.lock"' \
       -DLOG_PATH='"$(AUTO)/openleonida-watch.log"' \
       -DOFF_FLAG='"$(AUTO)/openleonida-watch.off"'

ALL = openleonida-watch.elf openleonida-probe.elf

all: $(ALL)

openleonida-watch.elf: leonida-watch.c
	$(CC) $(CFLAGS) $(DEFS) -o $@ $<
	$(STRIP) $@

# Rapporteert eenmalig of het loaderslot bezet is; verandert niets.
openleonida-probe.elf: leonida-watch.c
	$(CC) $(CFLAGS) $(DEFS) -DWATCH_PROBE -o $@ $<
	$(STRIP) $@

clean:
	rm -f $(ALL)

.PHONY: all clean
