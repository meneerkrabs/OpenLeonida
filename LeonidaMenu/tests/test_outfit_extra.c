#include <stdio.h>
#include <string.h>
#include "outfit_extra.h"
void fx_stub_map(uintptr_t base);
extern int fx_host_count; void fx_host_reset(void);
typedef struct { uint64_t handler; int slots; uint64_t args[12]; } Call;
extern Call fx_host_calls[256]; extern uint64_t fx_host_result[4];
#define BASE 0x30000000ull
static void last(const char* n) { Call* c = &fx_host_calls[fx_host_count - 1];
	printf("%s %llx %d %llx %llx\n", n, (unsigned long long)c->handler, c->slots, (unsigned long long)c->args[0], (unsigned long long)c->args[1]); }
int main(void)
{
	fx_host_reset();
	fx_host_result[0] = 1;
	printf("r %d\n", oe_item_apply(0x55, 0x11, 0x22)); last("apply");
	oe_item_remove(0x55, 0x44e21c90u); last("remove");
	oe_snapshot_sync(0xaaaa, 0xbbbb); last("sync");
	oe_snapshot_release(7); last("release");
	oe_request_model(0x1234567890abcdefull); last("reqmodel");
	oe_model_done(9); last("done");
	oe_swap_active(0x77); last("swap");
	printf("calls %d\n", fx_host_count);
	/* inert rows: no native may be called */
	fx_host_count = 0;
	int blk = 0;
	for (int r = 0; r < OE_ROW_COUNT; r++) blk += oe_row_run(r) != OE_BLOCK_NONE;
	printf("inert %d calls %d\n", blk, fx_host_count);
	printf("req"); for (int r = 0; r < OE_ROW_COUNT; r++) printf(" %d", (int)oe_row_request(r)); printf("\n");
	/* 0x61017 copy: record 0 with a u32 field at +0x10 and a u64 field at +0x20 */
	OeWalkVoiceRec t[2]; memset(t, 0, sizeof t);
	t[0].count = 2; t[0].off[0] = 0x10; t[0].type[0] = 4; t[0].off[1] = 0x20; t[0].type[1] = 8;
	t[0].val[0][0] = 0x11; t[0].val[0][1] = 0x2222333344445555ull;
	t[0].val[1][0] = 0x99; t[0].val[1][1] = 0x7777888899990000ull;
	t[1].count = 1; t[1].off[0] = 0x10; t[1].type[0] = 4; t[1].val[0][0] = 5; t[1].val[1][0] = 6;
	fx_stub_map(BASE);
	printf("w1 %d\n", oe_walkvoice_copy(t, 0, 1, BASE));
	printf("v %x %llx\n", fx_read32(BASE + 0x10), (unsigned long long)fx_read64(BASE + 0x20));
	printf("w2 %d\n", oe_walkvoice_copy(t, 0, 1, BASE));   /* unchanged: nothing written */
	printf("w3 %d\n", oe_walkvoice_copy(t, 0, 0, BASE));   /* flag clear: second set */
	printf("v %x %llx\n", fx_read32(BASE + 0x10), (unsigned long long)fx_read64(BASE + 0x20));
	printf("w4 %d %x\n", oe_walkvoice_copy(t, 1, 1, BASE), fx_read32(BASE + 0x10));
	return 0;
}
