/* Consumables Menu: the plain game functions and game globals v0.6 touches in the give/use blocks.
 * Every address is a RUNTIME address that v0.6 uses literally (it calls `mov $addr,%eax ; call *%rax` or reads
 * the absolute address); none of them goes through the +0x400000 native wrapper. Host tests stub this file. */
#include "consumables_effects.h"
#include "offsets.h"

/* v0.6 FUN_00165f22 @ 0x65f3b: object for the handle at local-ped-context + 0x9c */
#define CONS_GAME_OBJECT_FROM_ID UINT64_C(0x01edff60)
/* v0.6 .text 0xc29e: (out, inventory, item, (int64)amount, 0xbc9403c8, 0) */
#define CONS_GAME_GIVE UINT64_C(0x03afc1e0)
#define CONS_GAME_GIVE_ARG5 0xbc9403c8u /* r8d at .text 0xc2a9; meaning not recovered */
/* v0.6 .text 0xc2d4 / FUN_0016e52f: dword the game uses as "no transaction" */
#define CONS_GAME_INVALID_TXN UINT64_C(0x0db96260)
/* v0.6 .text 0xbe0a: (entity object, item) -> use info */
#define CONS_GAME_USE_INFO UINT64_C(0x0619c9d0)
/* v0.6 .text 0xbf48: (inventory + 0x190, item) -> count held */
#define CONS_GAME_HAVE UINT64_C(0x00834a90)
/* v0.6 FUN_00168c38 / FUN_00168dbf read the item registry through 0xe0edb10 (GAME_VEHICLE_LABEL_REGISTRY in
 * offsets.h is the same global): rows pointer at +0x58, u16 count at +0x60, 0x68-byte rows. */
#define CONS_ITEM_ROW 0x68
#define CONS_TYPE_A 0x7c503d13u
#define CONS_TYPE_B 0x019332a3u
#define CONS_USE_TAG 0xc76bc07du

/* The pointer test v0.6 applies before every dereference: 8-aligned, 0x10000 <= p < 0x800000000000. */
static int cons_ptr(uintptr_t p)
{
	return (p & 7) == 0 && p >= UINT64_C(0x10000) && p < UINT64_C(0x800000000000);
}

/* FUN_0015b09c: read a game global pointer, 0 when it does not look like one. */
static uintptr_t cons_global(uintptr_t address)
{
	uintptr_t value = *(const uintptr_t*)address;
	return cons_ptr(value) ? value : 0;
}

uintptr_t cons_game_inventory(void)
{
	uintptr_t context = cons_global((uintptr_t)GAME_LOCAL_PED_POINTER);
	if (!context) return 0;
	uintptr_t object = ((uintptr_t (*)(uint32_t))(uintptr_t)CONS_GAME_OBJECT_FROM_ID)(*(const uint32_t*)(context + 0x9c));
	if (!cons_ptr(object)) return 0;
	uintptr_t inventory = *(const uintptr_t*)(object + 0x18);
	return cons_ptr(inventory) ? inventory : 0;
}

/* Binary search shared by FUN_00168c38 (key at row + 0x10) and FUN_00168dbf (key at row + 0x00). */
static const uint8_t* cons_row(uint32_t item, unsigned key_offset)
{
	uintptr_t registry = cons_global((uintptr_t)GAME_VEHICLE_LABEL_REGISTRY);
	uintptr_t rows = registry ? *(const uintptr_t*)(registry + 0x58) : 0;
	int lo = 0, hi = -1;
	if (cons_ptr(rows)) hi = (int)*(const uint16_t*)(registry + 0x60) - 1;
	while (lo <= hi) {
		int mid = (lo + hi) >> 1;
		const uint8_t* row = (const uint8_t*)rows + (uintptr_t)mid * CONS_ITEM_ROW;
		uint32_t key = *(const uint32_t*)(row + key_offset);
		if (key == item) return row;
		if (item < key) hi = mid - 1; else lo = mid + 1;
	}
	return 0;
}

int cons_game_registry(uint32_t item)
{
	const uint8_t* row = cons_row(item, 0x10);
	if (!row) return 0;
	uint32_t type = *(const uint32_t*)(row + 0x18);
	return (type == CONS_TYPE_A || type == CONS_TYPE_B) ? 1 : -1;
}

uint32_t cons_game_give(uintptr_t inventory, uint32_t item, int32_t amount, uint32_t* invalid)
{
	static _Alignas(32) uint64_t out[8]; /* v0.6 zeroes 0x14ecc0..0x14ed00 before the call */
	for (int i = 0; i < 8; ++i) out[i] = 0;
	((void (*)(void*, uintptr_t, uint32_t, int64_t, uint32_t, uint32_t))(uintptr_t)CONS_GAME_GIVE)(
	    out, inventory, item, (int64_t)amount, CONS_GAME_GIVE_ARG5, 0);
	*invalid = *(const uint32_t*)(uintptr_t)CONS_GAME_INVALID_TXN;
	return (uint32_t)out[0];
}

uint32_t cons_game_use_info(FxEntity ped, uint32_t item)
{
	if (!(ped.slot[0] | ped.slot[1])) return 0; /* FUN_0015bae8 */
	uintptr_t object = ((uintptr_t (*)(const uint64_t*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(ped.slot);
	if (!object) return 0;
	return ((uint32_t (*)(uintptr_t, uint32_t))(uintptr_t)CONS_GAME_USE_INFO)(object, item);
}

uint32_t cons_game_use_tree(uint32_t item)
{
	if (item == 0xeb2f2d22u) return 0xee7a5967u; /* .text 0xbe27: Coffee (Mug) */
	if (item == 0x9323dac4u) return 0x208050a0u; /* .text 0xbe30: Hors d'Oeuvres */
	const uint8_t* row = cons_row(item, 0);
	uintptr_t pairs = row ? *(const uintptr_t*)(row + 0x38) : 0;
	if (!cons_ptr(pairs)) return 0;
	unsigned count = *(const uint16_t*)(row + 0x40);
	if (count > 0x40) count = 0x40;
	for (unsigned i = 0; i < count; ++i) {
		const uint32_t* pair = (const uint32_t*)(pairs + (uintptr_t)i * 8);
		if (pair[1] == CONS_USE_TAG) return pair[0];
	}
	return 0;
}

uint32_t cons_game_have(uintptr_t inventory, uint32_t item)
{
	if (!inventory) return 0;
	return ((uint32_t (*)(uintptr_t, uint32_t))(uintptr_t)CONS_GAME_HAVE)(inventory + 0x190, item);
}
