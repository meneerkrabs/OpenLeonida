include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
BUILD_ID := status-$(shell sha256sum status.c | cut -c1-16)
OpenLeonida-status.elf: status.c
	$(CC) -O2 -Wall -Werror -DBUILD_ID='"$(BUILD_ID)"' -o $@ $<
