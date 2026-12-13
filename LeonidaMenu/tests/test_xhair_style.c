/* Host test of src/xhair_style.c: the v0.6 crosshair-style transaction (.text 0x20b67..0x20d11) against a small
 * fake of the three game objects it walks (asset record -> owner -> HUD entry). tests/fx_host_stub.c is compiled
 * with -Dfx_native=fx_record_native -Dfx_player=xhair_stub_player (see test_xhair_style.py); this file supplies
 * the memory and call stubs the shared stub does not have and records every game access in order. Each scenario
 * compares the whole trace with the instruction order of the v0.6 block. */
#include "fx.h"
#include "xhair_style.h"
#include "weapon_effects.h"
#include "weapon_menu.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define N_HELD 0x717d7e0u   /* v0.6 0x6d7d7e0, FUN_0015c18a (.text 0x5c18a), 5 slots */
#define A_LOOKUP 0x1ed7be0u /* v0.6 .text 0x6852e */

typedef struct FxHostCall {
	uint64_t handler;
	int slots;
	uint64_t args[12];
} FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern FxEntity fx_host_player;
int xhair_stub_player(FxEntity* out);
void fx_host_reset(void);

WeaponMenuState g_weapon;

static int failures;
#define CHECK(cond)                                                                                                    \
	do {                                                                                                               \
		if (!(cond)) {                                                                                                 \
			printf("FAIL\t%d\t%s\n", __LINE__, #cond);                                                                 \
			++failures;                                                                                                \
		}                                                                                                              \
	} while (0)

/* ---- the ordered trace of game accesses, and the expected one ---- */
static char traceBuf[1 << 15], expectBuf[1 << 15];

static void add(char* buf, const char* fmt, ...)
{
	va_list ap;
	size_t used = strlen(buf);
	va_start(ap, fmt);
	vsnprintf(buf + used, sizeof(traceBuf) - used, fmt, ap);
	va_end(ap);
	strcat(buf, "\n");
}

/* ---- fake game memory: host objects mapped at a game address ---- */
typedef struct {
	uint32_t w0, w1;
	uint32_t key; /* +0x08, compared with the list key (.text 0x685a7) */
	uint8_t gap[0x254 - 12];
	uint32_t a; /* +0x254 */
	uint32_t b; /* +0x258 */
} Entry;
typedef struct {
	uint8_t rec[0x80]; /* asset record, read at +0x28 (.text 0x68563) */
	uint8_t own[0x80]; /* owner, read at +0x10 (.text 0x68589) */
	Entry ent;         /* the HUD entry (.text 0x9f093) */
} Blob;
_Static_assert(offsetof(Entry, key) == 0x08, "entry key offset");
_Static_assert(offsetof(Entry, a) == 0x254 && offsetof(Entry, b) == 0x258, "entry field offsets");
_Static_assert(offsetof(Blob, own) == 0x80 && offsetof(Blob, ent) == 0x100, "blob layout");

enum { BLOBS = 2, REGIONS = 4 };
#define BASE(i) (UINT64_C(0x100000) + (uintptr_t)(i) * 0x1000)
#define REC(i) BASE(i)
#define OWN(i) (BASE(i) + 0x80u)
#define ENT(i) (BASE(i) + 0x100u)
#define LINK(i) (REC(i) + 0x28u)
#define ENTRY_PTR(i) (OWN(i) + 0x10u)
#define FIELD(i, off) (ENT(i) + (uintptr_t)(off))

typedef struct {
	uintptr_t base;
	size_t size;
	void* host;
} Region;
static Blob blob[BLOBS], lowBlob, highBlob;
static Region region[REGIONS];
static int regionCount;
/* the lowest address pointer_ok accepts, and one page below the first it refuses */
#define LOW_BASE UINT64_C(0x10000)
#define HIGH_BASE (UINT64_C(0x800000000000) - 0x1000)
#define LOW_REC LOW_BASE
#define LOW_LINK (LOW_BASE + 0x28u)
#define LOW_ENTRY_PTR (LOW_BASE + 0x80u + 0x10u)
#define HIGH_REC HIGH_BASE
#define HIGH_LINK (HIGH_BASE + 0x28u)
#define HIGH_ENTRY_PTR (HIGH_BASE + 0x80u + 0x10u)
#define HIGH_KEY (HIGH_BASE + 0x100u + 0x08u)

static void* fakeHost(uintptr_t addr, size_t n)
{
	for (int i = 0; i < regionCount; ++i) {
		const Region* r = &region[i];
		if (addr >= r->base && addr - r->base <= r->size && n <= r->size - (addr - r->base))
			return (uint8_t*)r->host + (addr - r->base);
	}
	return 0;
}
static uint64_t memRead64(uintptr_t addr)
{
	uint64_t v = 0;
	const void* p = fakeHost(addr, 8);
	if (!p) add(traceBuf, "BAD r64 %llx", (unsigned long long)addr);
	else memcpy(&v, p, 8);
	return v;
}
static uint32_t memRead32(uintptr_t addr)
{
	uint32_t v = 0;
	const void* p = fakeHost(addr, 4);
	if (!p) add(traceBuf, "BAD r32 %llx", (unsigned long long)addr);
	else memcpy(&v, p, 4);
	return v;
}
static void memWrite32(uintptr_t addr, uint32_t v)
{
	void* p = fakeHost(addr, 4);
	if (!p) add(traceBuf, "BAD w32 %llx", (unsigned long long)addr);
	else memcpy(p, &v, 4);
}
static void put64(uintptr_t addr, uint64_t v)
{
	void* p = fakeHost(addr, 8);
	if (p) memcpy(p, &v, 8);
}

/* ---- script ---- */
static uint32_t t_held;             /* the answer of the held-weapon native */
static uint32_t t_hashOf[BLOBS];    /* the weapon hash the lookup answers with record i */
static uintptr_t lastRecord, lastOwner;
typedef struct {
	int zero;        /* the hop answers 0 */
	uintptr_t value; /* the hop answers this address instead of the fake memory */
} Override;
static Override o_record, o_link, o_entry;

void fx_native(uintptr_t handler, const uint64_t* a, int n, uint64_t out[4])
{
	const uint64_t slot[5] = {n > 0 ? a[0] : 0, n > 1 ? a[1] : 0, n > 2 ? a[2] : 0, n > 3 ? a[3] : 0, n > 4 ? a[4] : 0};
	add(traceBuf, "n %llx %d %llx %llx %d %llx %llx h %x", (unsigned long long)handler, n,
	    (unsigned long long)slot[0], (unsigned long long)slot[1], slot[2] != 0, (unsigned long long)slot[3],
	    (unsigned long long)slot[4], handler == N_HELD ? t_held : 0u);
	for (int i = 0; i < 4; ++i) out[i] = 0;
	/* FUN_0015c18a: the hash goes through slot 2 and comes back in eax */
	if (handler == N_HELD && n == 5 && a[2]) {
		*(uint32_t*)(uintptr_t)a[2] = t_held;
		out[0] = t_held;
	}
}

int fx_player(FxEntity* out)
{
	const int ok = xhair_stub_player(out);
	add(traceBuf, "p %d", ok);
	return ok;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	add(traceBuf, "c %llx %llx %d", (unsigned long long)fn, n > 0 ? (unsigned long long)args[0] : 0, n);
	if (fn != A_LOOKUP || n != 1) return 0;
	if (o_record.zero) return lastRecord = 0;
	if (o_record.value) return lastRecord = o_record.value;
	for (int i = 0; i < BLOBS; ++i)
		if (t_hashOf[i] == (uint32_t)args[0]) return lastRecord = REC(i);
	return lastRecord = 0;
}

uint64_t fx_read64(uintptr_t addr)
{
	uint64_t v;
	add(traceBuf, "r64 %llx", (unsigned long long)addr);
	if (lastRecord && addr == lastRecord + 0x28u) {
		if (o_link.zero) return 0;
		if (o_link.value) return lastOwner = o_link.value;
		v = memRead64(addr);
		lastOwner = (uintptr_t)v;
		return v;
	}
	if (lastOwner && addr == lastOwner + 0x10u) {
		if (o_entry.zero) return 0;
		if (o_entry.value) return o_entry.value;
	}
	return memRead64(addr);
}

uint32_t fx_read32(uintptr_t addr)
{
	add(traceBuf, "r32 %llx", (unsigned long long)addr);
	return memRead32(addr);
}

void fx_write32(uintptr_t addr, uint32_t value)
{
	add(traceBuf, "w32 %llx %x", (unsigned long long)addr, value);
	memWrite32(addr, value);
}

void fx_write16(uintptr_t addr, uint16_t value)
{
	add(traceBuf, "w16 %llx %x", (unsigned long long)addr, value);
	(void)addr;
	(void)value;
}

/* ---- expected traces ---- */
#define PED0 0x1111ull
#define PED1 0x2222ull
static void e_player(int ok) { add(expectBuf, "p %d", ok); }
static void e_held(uint32_t weapon)
{
	/* 5 slots {ped0, ped1, &hash_out, 0, 0}; the second slot pair proves slot 2 is a pointer, the tail
	 * what the stub wrote through it */
	add(expectBuf, "n %llx 5 %llx %llx 1 0 0 h %x", (unsigned long long)N_HELD, PED0, PED1, weapon);
}
static void e_lookup(uint32_t weapon) { add(expectBuf, "c %llx %llx 1", (unsigned long long)A_LOOKUP, weapon); }
static void e_line(const char* kind, uintptr_t addr) { add(expectBuf, "%s %llx", kind, (unsigned long long)addr); }
static void e_keyFail(uint32_t weapon)
{
	e_lookup(weapon);
	e_line("r64", LINK(0));
	e_line("r64", ENTRY_PTR(0));
	e_line("r32", FIELD(0, 0x08));
}
static void e_walk(int i, uint32_t weapon)
{
	e_lookup(weapon);
	e_line("r64", LINK(i));
	e_line("r64", ENTRY_PTR(i));
	e_line("r32", FIELD(i, 0x08));
}
static void e_claim(int i, uint32_t weapon, uint32_t value)
{
	e_walk(i, weapon);
	e_line("r64", ENTRY_PTR(i)); /* FUN_0019f081 reads +0x10 again (.text 0x9f093) */
	e_line("r32", FIELD(i, 0x254));
	e_line("r32", FIELD(i, 0x258));
	add(expectBuf, "w32 %llx %x", (unsigned long long)FIELD(i, 0x258), value); /* .text 0x20d01 first */
	add(expectBuf, "w32 %llx %x", (unsigned long long)FIELD(i, 0x254), value); /* .text 0x20d08 */
}
static void e_release(int i, uint32_t weapon, uint32_t a, uint32_t b)
{
	e_walk(i, weapon);
	e_line("r64", ENTRY_PTR(i));
	e_line("r32", FIELD(i, 0x254)); /* .text 0x20c78: still our value? */
	add(expectBuf, "w32 %llx %x", (unsigned long long)FIELD(i, 0x254), a);
	add(expectBuf, "w32 %llx %x", (unsigned long long)FIELD(i, 0x258), b);
}

#define W0 kWeaponList[0].hash
#define K0 kWeaponList[0].w08
#define W1 kWeaponList[1].hash
#define K1 kWeaponList[1].w08
#define NONE kXhairStyleHash[1]
#define DOT kXhairStyleHash[2]
#define PISTOL kXhairStyleHash[4]
#define A0 0x11111111u
#define B0 0x22222222u
#define A1 0x33333333u
#define B1 0x44444444u

static const FxEntity kPlayer = {{0x1111, 0x2222}};
static const FxEntity kNobody = {{0, 0}};

static void fresh(void)
{
	xhair_style_test_reset();
	memset(&g_weapon, 0, sizeof g_weapon);
	memset(blob, 0, sizeof blob);
	memset(&lowBlob, 0, sizeof lowBlob);
	memset(&highBlob, 0, sizeof highBlob);
	memset(&o_record, 0, sizeof o_record);
	memset(&o_link, 0, sizeof o_link);
	memset(&o_entry, 0, sizeof o_entry);
	lastRecord = lastOwner = 0;
	t_held = W0;
	regionCount = 0;
	for (int i = 0; i < BLOBS; ++i) region[regionCount++] = (Region){BASE(i), sizeof(Blob), &blob[i]};
	region[regionCount++] = (Region){LOW_BASE, sizeof(Blob), &lowBlob};
	region[regionCount++] = (Region){HIGH_BASE, sizeof(Blob), &highBlob};
	for (int i = 0; i < BLOBS; ++i) {
		t_hashOf[i] = kWeaponList[i].hash;
		put64(LINK(i), OWN(i));
		put64(ENTRY_PTR(i), ENT(i));
		blob[i].ent.key = kWeaponList[i].w08;
		blob[i].ent.a = i ? A1 : A0;
		blob[i].ent.b = i ? B1 : B0;
	}
	fx_host_reset();
	fx_host_player = kPlayer;
	traceBuf[0] = expectBuf[0] = 0;
}
static void arms(void)
{
	traceBuf[0] = 0;
	expectBuf[0] = 0;
}
static void same(const char* what)
{
	if (strcmp(traceBuf, expectBuf) != 0) {
		printf("FAIL\ttrace\t%s\n--- got:\n%s--- expected:\n%s", what, traceBuf, expectBuf);
		++failures;
	}
}

static void test_game_without_an_entry_is_silent(void)
{
	fresh();
	g_weapon.crosshairStyle = 0; /* Game */
	for (uint32_t f = 0; f < 25; ++f) xhair_style_tick(f);
	same("Game, nothing owned: .text 0x20b67..0x20b80 touches no game object");
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
}

static void test_none_claims_once_and_holds(void)
{
	fresh();
	g_weapon.crosshairStyle = 1; /* None */
	xhair_style_tick(3);
	e_player(1);
	e_held(W0);
	e_claim(0, W0, NONE);
	same("None: first pass claims entry 0");
	CHECK(blob[0].ent.a == NONE && blob[0].ent.b == NONE);
	/* .text 0x20c18: the other nine frames of ten stop after the player lookup, which v0.6 makes at 0x20b9e,
	 * before the tests at 0x20bc0 and 0x20c0b */
	for (uint32_t f = 4; f < 40; ++f) {
		if (f % 10 == 0) continue;
		arms();
		xhair_style_tick(f);
		e_player(1);
		same("held: only the player lookup between the tenth frames");
	}
	/* .text 0x20c5d/0x20c64: same weapon and same value on the tenth frame: the entry is not read again */
	arms();
	xhair_style_tick(10);
	e_player(1);
	e_held(W0);
	same("held: the tenth frame only asks the held weapon");
	CHECK(blob[0].ent.a == NONE && blob[0].ent.b == NONE);
}

static void test_style_change_releases_then_claims(void)
{
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	CHECK(blob[0].ent.a == NONE);
	/* any frame: the value differs from word 0x184a14 (.text 0x20c1a), so the pass runs at once */
	arms();
	g_weapon.crosshairStyle = 2; /* Dot */
	xhair_style_tick(13);
	e_player(1);
	e_held(W0);
	e_release(0, W0, A0, B0);
	e_claim(0, W0, DOT);
	same("Dot after None: the saved words go back, then the same entry is claimed for Dot");
	CHECK(blob[0].ent.a == DOT && blob[0].ent.b == DOT);
	/* Pistol, on a tenth frame as well as in between: the release path is the same */
	arms();
	g_weapon.crosshairStyle = 4;
	xhair_style_tick(20);
	e_player(1);
	e_held(W0);
	e_release(0, W0, A0, B0);
	e_claim(0, W0, PISTOL);
	same("Pistol after Dot on a tenth frame");
	CHECK(blob[0].ent.a == PISTOL && blob[0].ent.b == PISTOL);
}

static void test_game_only_releases(void)
{
	fresh();
	g_weapon.crosshairStyle = 2;
	xhair_style_tick(3);
	CHECK(blob[0].ent.a == DOT);
	arms();
	g_weapon.crosshairStyle = 0; /* Game */
	xhair_style_tick(14);
	e_player(1);
	e_release(0, W0, A0, B0);
	same("Game: .text 0x20cb3 ends after the release; no held-weapon native, no new claim");
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	/* owned word and style are both zero again: silent from here */
	arms();
	for (uint32_t f = 15; f < 30; ++f) xhair_style_tick(f);
	same("Game after the release: silent");
	/* Game with nothing owned never touches a game object either */
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
}

static void test_no_player_releases(void)
{
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	CHECK(blob[0].ent.a == NONE);
	fx_host_player = kNobody;
	/* .text 0x20c0b: the pass that would notice it only runs on a tenth frame */
	arms();
	xhair_style_tick(4);
	e_player(0);
	same("no player between the tenth frames: only the player lookup");
	CHECK(blob[0].ent.a == NONE);
	/* .text 0x20c27: held stays 0, the held-weapon native is not called, and the release is looked up with
	 * the saved weapon (0x20c52: edi = word 0x184a10) */
	arms();
	xhair_style_tick(10);
	e_player(0);
	e_release(0, W0, A0, B0);
	same("no player on a tenth frame: the fields go back");
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	/* still chosen, nothing owned, no player: FUN_0019f081(0) answers without a game call (.text 0x9f081) */
	arms();
	xhair_style_tick(11);
	e_player(0);
	same("no player, nothing owned: only the player lookup");
	arms();
	xhair_style_tick(20);
	e_player(0);
	same("no player, nothing owned, tenth frame: only the player lookup");
	/* the player is back: claimed again at once, whatever the frame */
	fx_host_player = kPlayer;
	arms();
	xhair_style_tick(23);
	e_player(1);
	e_held(W0);
	e_claim(0, W0, NONE);
	same("player back: claimed again");
	CHECK(blob[0].ent.a == NONE && blob[0].ent.b == NONE);
}

static void test_weapon_switch_on_the_tenth_frame(void)
{
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	CHECK(blob[0].ent.a == NONE);
	/* the player draws the other weapon; the game now answers the lookup of the old hash with an entry
	 * that carries the new key, and record 1 belongs to the new weapon */
	t_held = W1;
	blob[0].ent.key = K1;
	blob[1].ent.a = A1;
	blob[1].ent.b = B1;
	arms();
	xhair_style_tick(4);
	e_player(1);
	same("the weapon change is only noticed on a tenth frame (.text 0x20c18)");
	arms();
	xhair_style_tick(10);
	e_player(1);
	e_held(W1);
	e_keyFail(W0); /* .text 0x685a7: key K1 is not the key of the old weapon: FUN_00168501 answers 0 */
	e_claim(1, W1, NONE);
	same("weapon switch: nothing is given back, ownership ends (.text 0x20ca4), entry 1 is claimed");
	CHECK(blob[0].ent.a == NONE && blob[0].ent.b == NONE); /* the old entry keeps the written value */
	CHECK(blob[1].ent.a == NONE && blob[1].ent.b == NONE);
}

static void test_no_entry_no_claim(void)
{
	fresh();
	g_weapon.crosshairStyle = 1;
	/* a hash outside the v0.6 list: the loop of FUN_00168501 leaves key 0, the game function is not called */
	t_held = 0xdeadbeefu;
	xhair_style_tick(0);
	e_player(1);
	e_held(0xdeadbeefu);
	same("unknown weapon: no lookup");
	/* a list entry whose key is 0 (.rodata 0xef550 entry 71): same */
	t_held = kWeaponList[71].hash;
	CHECK(kWeaponList[71].w08 == 0);
	arms();
	xhair_style_tick(10);
	e_player(1);
	e_held(kWeaponList[71].hash);
	same("key 0: no lookup");
	/* nothing held (hash 0): FUN_0019f081 answers 0 before FUN_00168501 */
	t_held = 0;
	arms();
	xhair_style_tick(20);
	e_player(1);
	e_held(0);
	same("no weapon: no lookup");
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
}

static void test_pointer_tests_on_the_claim(void)
{
	/* FUN_00168501 .text 0x68539: the record has to be a user-space pointer outside the low hole, 8-aligned */
	static const uintptr_t bad[] = {1, 0x8000, 0xfff8, 0x10001, 0x10004, 0x800000000000ull, 0xfffffffffffffff8ull};
	for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
		fresh();
		g_weapon.crosshairStyle = 1;
		o_record.value = bad[i];
		xhair_style_tick(0);
		e_player(1);
		e_held(W0);
		e_lookup(W0);
		same("record refused");
		CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	}
	for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
		fresh();
		g_weapon.crosshairStyle = 1;
		o_link.value = bad[i];
		xhair_style_tick(0);
		e_player(1);
		e_held(W0);
		e_lookup(W0);
		e_line("r64", LINK(0));
		same("owner refused");
		CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	}
	for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
		fresh();
		g_weapon.crosshairStyle = 1;
		o_entry.value = bad[i];
		xhair_style_tick(0);
		e_player(1);
		e_held(W0);
		e_lookup(W0);
		e_line("r64", LINK(0));
		e_line("r64", ENTRY_PTR(0));
		same("entry refused");
		CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	}
	/* zero answers */
	fresh();
	g_weapon.crosshairStyle = 1;
	o_record.zero = 1;
	xhair_style_tick(0);
	e_player(1);
	e_held(W0);
	e_lookup(W0);
	same("record 0");
	fresh();
	g_weapon.crosshairStyle = 1;
	o_link.zero = 1;
	xhair_style_tick(0);
	e_player(1);
	e_held(W0);
	e_lookup(W0);
	e_line("r64", LINK(0));
	same("owner 0");
	fresh();
	g_weapon.crosshairStyle = 1;
	o_entry.zero = 1;
	xhair_style_tick(0);
	e_player(1);
	e_held(W0);
	e_lookup(W0);
	e_line("r64", LINK(0));
	e_line("r64", ENTRY_PTR(0));
	same("entry 0");
	/* the limits themselves: 0x10000 is accepted, one page under 0x800000000000 is accepted */
	fresh();
	g_weapon.crosshairStyle = 1;
	o_record.value = LOW_REC;
	put64(LOW_LINK, OWN(0));
	xhair_style_tick(0);
	e_player(1);
	e_held(W0);
	e_lookup(W0);
	e_line("r64", LOW_LINK);
	e_line("r64", ENTRY_PTR(0));
	e_line("r32", FIELD(0, 0x08));
	e_line("r64", ENTRY_PTR(0));
	e_line("r32", FIELD(0, 0x254));
	e_line("r32", FIELD(0, 0x258));
	add(expectBuf, "w32 %llx %x", (unsigned long long)FIELD(0, 0x258), NONE);
	add(expectBuf, "w32 %llx %x", (unsigned long long)FIELD(0, 0x254), NONE);
	same("record 0x10000 accepted");
	CHECK(blob[0].ent.a == NONE);
	fresh();
	g_weapon.crosshairStyle = 1;
	o_record.value = HIGH_REC;
	o_link.value = HIGH_BASE + 0x80u;
	o_entry.value = HIGH_BASE + 0x100u;
	highBlob.ent.key = K0;
	highBlob.ent.a = A0;
	highBlob.ent.b = B0;
	xhair_style_tick(0);
	e_player(1);
	e_held(W0);
	e_lookup(W0);
	e_line("r64", HIGH_LINK);
	e_line("r64", HIGH_ENTRY_PTR);
	e_line("r32", HIGH_KEY);
	e_line("r64", HIGH_ENTRY_PTR);
	e_line("r32", HIGH_BASE + 0x100u + 0x254u);
	e_line("r32", HIGH_BASE + 0x100u + 0x258u);
	add(expectBuf, "w32 %llx %x", (unsigned long long)(HIGH_BASE + 0x100u + 0x258u), NONE);
	add(expectBuf, "w32 %llx %x", (unsigned long long)(HIGH_BASE + 0x100u + 0x254u), NONE);
	same("record under 0x800000000000 accepted");
	CHECK(highBlob.ent.a == NONE && highBlob.ent.b == NONE);
}

static void test_release_guards(void)
{
	/* .text 0x20c78: +0x254 no longer holds our value: nothing is written back, ownership still ends */
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	blob[0].ent.a = 0x55aa55aau;
	arms();
	g_weapon.crosshairStyle = 2;
	xhair_style_tick(4);
	e_player(1);
	e_held(W0);
	e_walk(0, W0);
	e_line("r64", ENTRY_PTR(0));
	e_line("r32", FIELD(0, 0x254));
	e_claim(0, W0, DOT);
	same("release refused by the field");
	CHECK(blob[0].ent.a == DOT && blob[0].ent.b == DOT);

	/* .text 0x20c6f: the owner now points at another entry: nothing is written to the old one */
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	CHECK(blob[0].ent.a == NONE);
	blob[1].ent.key = K0;
	put64(ENTRY_PTR(0), ENT(1));
	arms();
	g_weapon.crosshairStyle = 0; /* Game */
	xhair_style_tick(4);
	e_player(1);
	e_lookup(W0);
	e_line("r64", LINK(0));
	e_line("r64", ENTRY_PTR(0));
	e_line("r32", FIELD(1, 0x08)); /* the key read follows the redirected entry pointer */
	e_line("r64", ENTRY_PTR(0));
	same("release refused by the entry pointer: no field read");
	CHECK(blob[0].ent.a == NONE && blob[0].ent.b == NONE); /* untouched, exactly as v0.6 leaves it */
	CHECK(blob[1].ent.a == A1 && blob[1].ent.b == B1);
	/* nothing owned any more: silent */
	arms();
	xhair_style_tick(10);
	same("ownership ended with the refused release");

	/* the record of the saved weapon is gone: no field read either */
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	o_record.zero = 1;
	g_weapon.crosshairStyle = 0;
	arms();
	xhair_style_tick(4);
	e_player(1);
	e_lookup(W0);
	same("release refused by the lookup");
	CHECK(blob[0].ent.a == NONE);
}

static void test_choice_outside_the_row_is_game(void)
{
	/* .text 0x20bdb..0x20bfb: only 1..10 is a style, the index becomes 0 for anything else */
	fresh();
	g_weapon.crosshairStyle = 11;
	xhair_style_tick(0);
	e_player(1);
	same("choice 11: index 0, nothing owned");
	g_weapon.crosshairStyle = -1;
	arms();
	xhair_style_tick(1);
	e_player(1);
	same("choice -1: index 0");
	g_weapon.crosshairStyle = 99;
	arms();
	xhair_style_tick(10);
	e_player(1);
	same("choice 99: index 0");
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	/* and with an owned entry it releases like Game */
	fresh();
	g_weapon.crosshairStyle = 1;
	xhair_style_tick(3);
	arms();
	g_weapon.crosshairStyle = 11;
	xhair_style_tick(4);
	e_player(1);
	e_release(0, W0, A0, B0);
	same("choice 11 with an owned entry: release only");
	CHECK(blob[0].ent.a == A0 && blob[0].ent.b == B0);
	/* the last choice of the row (10, Centre dot) is a style */
	fresh();
	g_weapon.crosshairStyle = 10;
	xhair_style_tick(0);
	e_player(1);
	e_held(W0);
	e_claim(0, W0, kXhairStyleHash[10]);
	same("choice 10 claims");
	CHECK(blob[0].ent.a == kXhairStyleHash[10]);
}

static void test_widget_lookup(void)
{
	fresh();
	CHECK(xhair_style_widget(0) == 0);
	same("weapon 0: no game call");
	CHECK(xhair_style_widget(W0) == ENT(0));
	e_walk(0, W0);
	e_line("r64", ENTRY_PTR(0));
	same("FUN_0019f081 of the first list weapon");
	CHECK(xhair_style_widget(W1) == ENT(1));
	CHECK(xhair_style_widget(0xdeadbeefu) == 0);
	CHECK(xhair_style_widget(kWeaponList[71].hash) == 0); /* key 0 */
	CHECK(kWeaponList[0].w08 != 0 && kWeaponList[1].w08 != 0);
	/* the last list entry counts as well (.text 0x68513: the loop stops after entry 0x6e) */
	CHECK(kWeaponList[WEAPON_LIST_COUNT - 1].w08 != 0);
	fresh();
	t_hashOf[1] = kWeaponList[WEAPON_LIST_COUNT - 1].hash;
	blob[1].ent.key = kWeaponList[WEAPON_LIST_COUNT - 1].w08;
	CHECK(xhair_style_widget(kWeaponList[WEAPON_LIST_COUNT - 1].hash) == ENT(1));
}

static void test_style_table(void)
{
	CHECK(XHAIR_STYLE_COUNT == 11);
	CHECK(kXhairStyleHash[XHAIR_STYLE_GAME] == 0);
	for (uint32_t i = 1; i < XHAIR_STYLE_COUNT; ++i) {
		CHECK(kXhairStyleHash[i] != 0);
		for (uint32_t j = 1; j < i; ++j) CHECK(kXhairStyleHash[i] != kXhairStyleHash[j]);
	}
}

int main(int argc, char** argv)
{
	if (argc > 1 && !strcmp(argv[1], "table")) { /* raw words for the byte compare with the v0.6 ELF */
		fwrite(kXhairStyleHash, 1, sizeof kXhairStyleHash, stdout);
		return 0;
	}
	test_game_without_an_entry_is_silent();
	test_none_claims_once_and_holds();
	test_style_change_releases_then_claims();
	test_game_only_releases();
	test_no_player_releases();
	test_weapon_switch_on_the_tenth_frame();
	test_no_entry_no_claim();
	test_pointer_tests_on_the_claim();
	test_release_guards();
	test_choice_outside_the_row_is_game();
	test_widget_lookup();
	test_style_table();
	printf("failures\t%d\n", failures);
	return failures != 0;
}
