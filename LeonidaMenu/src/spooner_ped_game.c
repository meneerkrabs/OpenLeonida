#include "spooner_ped.h"

/* The four raw call shapes of the v0.6 ped path. They exist as casts only because fx_call hands over 0..6 register
 * arguments and returns the low half of rax: the token comes back in rax:rdx, the start call reads 0x40 bytes of
 * zeros from the stack, and the ped block is one pointer to 0x400 bytes. teleport_model.inc (the Model Changer) uses
 * the same shapes with the same addresses on the console. Never compiled into a host test. */
typedef struct SpoonerPedZero64 { uint8_t bytes[64]; } SpoonerPedZero64;

SpoonerPedToken spooner_ped_game_prepare(uint64_t model)
{
	/* .text 0x65938: movl $0x2ec0430,%eax; xorl %esi,%esi; callq *%rax */
	return ((SpoonerPedToken (*)(uint64_t, int))(uintptr_t)A_PED_PREPARE)(model, 0);
}

void spooner_ped_game_start(SpoonerPedToken* token)
{
	static uint8_t zero16[16];
	/* .text 0x65968: rdi = &token (0x147b60), esi = 0, rdx = 0x14cd60, two zeroed ymm stores at (%rsp) and 0x20(%rsp) */
	((void (*)(SpoonerPedToken*, int, void*, SpoonerPedZero64))(uintptr_t)A_PED_START)(token, 0, zero16,
	                                                                                    (SpoonerPedZero64){{0}});
}

void spooner_ped_game_release(SpoonerPedToken* token)
{
	/* .text 0x65ef4: leaq 0x147b60,%rdi; movl $0x2eee7d0,%eax; callq *%rax */
	((void (*)(SpoonerPedToken*))(uintptr_t)A_APPEARANCE_RELEASE)(token);
}

uintptr_t spooner_ped_game_build(uint8_t* block)
{
	/* .text 0x5d1bc..0x5d26d */
	uintptr_t ped = ((uintptr_t (*)(void*))(uintptr_t)A_PED_BUILD)(block);
	if (ped) ((void (*)(uintptr_t, int, int))(uintptr_t)A_PED_INIT)(ped, 0, 0);
	uintptr_t aux = *(uintptr_t*)(block + 0x130);
	if (aux) ((void (*)(uintptr_t, void*))(uintptr_t)A_PED_AUX_RELEASE)(aux, block + 0x130);
	uintptr_t ref = *(uintptr_t*)(block + 0x110);
	if (ref > 0x100000 && ref >> 39 == 0) (*(void (***)(uintptr_t))ref)[2](ref);
	return ped;
}
