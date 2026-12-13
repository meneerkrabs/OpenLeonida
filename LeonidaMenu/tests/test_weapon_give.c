/* Host test of src/weapon_give.c: OSK text -> weapon hash -> give-weapon native pair. The real osk.c runs
 * against a fake game keyboard (the test_osk.c harness), the real weapon_effects.c tick drives the module,
 * so the 53/2 wiring is exercised end to end. Every expected slot is the v0.6 call site. */
#include "fx.h"
#include "osk.h"
#include "weapon_effects.h"
#include "weapon_give.h"
#include "weapon_menu.h"
#include <stdio.h>
#include <string.h>

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern uint64_t fx_host_result[4];
extern FxEntity fx_host_player;
extern int fx_host_ok, fx_host_fail;
void fx_host_reset(void);

/* consumables_effects.h externs, required by weapon_effects.c; none of these tests reach them */
uintptr_t cons_game_inventory(void) { return 0; }
uint32_t cons_game_have(uintptr_t inv, uint32_t item) { (void)inv; (void)item; return 1; }
uint32_t cons_game_give(uintptr_t inv, uint32_t item, int32_t amount, uint32_t* invalid)
{
	(void)inv; (void)item; (void)amount;
	*invalid = 0;
	return 0;
}

#define N_WEAPON_READY 0x71791b0u /* v0.6 0x6d791b0, tsv:3092, 5 slots */
#define N_WEAPON_GIVE 0x717ebc0u  /* v0.6 0x6d7ebc0, tsv:4396, 8 slots */
enum { WG_PHASE_TICKS = 15 };     /* the readiness phase of weapon_give.c (0x2fe12..0x2feba) */

static int failures;
#define CHECK(cond)                                                                                                    \
	do {                                                                                                               \
		if (!(cond)) {                                                                                                 \
			printf("FAIL\t%d\t%s\n", __LINE__, #cond);                                                                 \
			++failures;                                                                                                \
		}                                                                                                              \
	} while (0)

/* Fake game keyboard: the state dword, the byte and UTF-16 text buffers, the ready flag. */
static OlOskParam last_open;
static int open_calls, open_refuse;
static int32_t osk_state = 3; /* closed */
static char osk_text[200];
static uint16_t osk_text16[160];
static uint8_t osk_ready;
static int fake_open(const OlOskParam* p)
{
	last_open = *p;
	++open_calls;
	osk_state = open_refuse ? 5 : 0;
	return 0;
}
static void feed(int state, const char* s)
{
	osk_state = state;
	snprintf(osk_text, sizeof osk_text, "%s", s);
	memset(osk_text16, 0, sizeof osk_text16);
}

static const FxEntity kPlayer = {{0x1111, 0x2222}};

static void fresh(void)
{
	weapon_give_reset();
	fx_host_reset();
	fx_host_player = kPlayer;
	fx_host_result[0] = fx_host_result[1] = fx_host_result[2] = fx_host_result[3] = 0;
	g_weapon.request = WEAPON_REQ_NONE;
	osk_state = 3;
	osk_ready = 0;
	open_refuse = 0;
	open_calls = 0;
	memset(&last_open, 0, sizeof last_open);
}

static int is_call(int i, uint32_t handler, int slots)
{
	return i < fx_host_count && fx_host_calls[i].handler == handler && fx_host_calls[i].slots == slots &&
	       fx_host_calls[i].args[0] == kPlayer.slot[0] && fx_host_calls[i].args[1] == kPlayer.slot[1];
}

/* Row 53/2 pressed: the request word opens the dialog as soon as the game's keyboard is free. */
static void press_type(void)
{
	weapon_menu_action(53, 2);
	CHECK(g_weapon.request == WEAPON_REQ_TYPE_NAME);
	weapon_effects_tick();
}

/* Ticks until the give phase advances one 15-tick readiness poll. */
static void tick_phase(void)
{
	for (int i = 0; i < WG_PHASE_TICKS; ++i) weapon_effects_tick();
}

static void test_name_hash(void)
{
	CHECK(weapon_give_name_hash("cs_tal_kb") == 0xbfb47f6eu); /* v0.6 reference: kModels[350].u_08 */
	CHECK(weapon_give_name_hash("") == 0 && weapon_give_name_hash(0) == 0);
	CHECK(weapon_give_name_hash("ABKOGINW") == 0x63701876u); /* case fold: kWeaponList[0].hash */
}

static void test_by_name(void)
{
	CHECK(weapon_give_by_name("63701876") == 0);   /* hex lane: list entry 0 */
	CHECK(weapon_give_by_name("0x63701876") == 0);
	CHECK(weapon_give_by_name("D17E2826") == 110); /* hex is case-insensitive: last entry */
	CHECK(weapon_give_by_name("12345678") == -1);  /* hex, but no such weapon */
	CHECK(weapon_give_by_name("abkoginw") == 0);   /* joaat lane into the list */
	CHECK(weapon_give_by_name("cs_tal_kb") == -1); /* a name is refused when it is no weapon */
	CHECK(weapon_give_by_name("") == -1 && weapon_give_by_name(0) == -1);
	CHECK(weapon_give_by_name("12zz") == -1);      /* not hex -> hashed -> not in the list */
}

static void test_open_and_resolve(void)
{
	fresh();
	CHECK(weapon_give_keyboard_busy() == 0);
	press_type();
	CHECK(g_weapon.request == WEAPON_REQ_NONE); /* dispatcher .text 0x1cc27 clears the prompt id */
	CHECK(open_calls == 1 && weapon_give_keyboard_busy() == 1);
	CHECK(last_open.max_len == 159 && last_open.a == 0 && last_open.b == -1 && last_open.g == 2);
	const uint16_t* t = last_open.title;
	CHECK(t && t[0] == 'W' && t[6] == ' ' && t[11] == 0); /* "Weapon name", prompt-title index 2 */
	CHECK(fx_host_count == 0); /* no game call before the text is accepted */

	weapon_effects_tick(); /* dialog still up: keep polling, keep the keyboard */
	CHECK(open_calls == 1 && weapon_give_keyboard_busy() == 1);

	/* accepted text with surrounding spaces, hex lane */
	feed(1, " 63701876 ");
	weapon_effects_tick(); /* resolve + first readiness poll */
	CHECK(weapon_give_keyboard_busy() == 0 && fx_host_count == 1);
	CHECK(is_call(0, N_WEAPON_READY, 5) && fx_host_calls[0].args[2] == 0x63701876 &&
	      fx_host_calls[0].args[3] == 0 && fx_host_calls[0].args[4] == 0);
	/* not ready yet: no give. Ready on the 15-tick phase: exactly one give with the v0.6 slots. */
	fx_host_result[0] = 1;
	tick_phase();
	CHECK(fx_host_count == 3);
	CHECK(is_call(1, N_WEAPON_READY, 5) && fx_host_calls[1].args[2] == 0x63701876);
	CHECK(is_call(2, N_WEAPON_GIVE, 8) && fx_host_calls[2].args[2] == 0x63701876 &&
	      fx_host_calls[2].args[3] == 1 && fx_host_calls[2].args[4] == 0 && fx_host_calls[2].args[5] == 0 &&
	      fx_host_calls[2].args[6] == 1 && fx_host_calls[2].args[7] == 0);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);
	weapon_effects_tick();
	CHECK(fx_host_count == 3); /* the give ran once */
}

static void test_busy_keyboard_and_refusals(void)
{
	/* another module's dialog owns the game keyboard: the request stays pending */
	fresh();
	osk_state = 0;
	press_type();
	CHECK(g_weapon.request == WEAPON_REQ_TYPE_NAME && open_calls == 0 && fx_host_count == 0);
	osk_state = 3;

	/* the game's blocked flag is set: refused before any call, the request stays */
	fresh();
	osk_ready = 1;
	press_type();
	CHECK(g_weapon.request == WEAPON_REQ_TYPE_NAME && open_calls == 0);
	osk_ready = 0;

	/* the game refuses the open (state not 0 afterwards): retried on the next tick */
	fresh();
	open_refuse = 1;
	press_type();
	CHECK(open_calls == 1 && g_weapon.request == WEAPON_REQ_TYPE_NAME && weapon_give_keyboard_busy() == 0);
	open_refuse = 0;
	weapon_effects_tick();
	CHECK(open_calls == 2 && g_weapon.request == WEAPON_REQ_NONE && weapon_give_keyboard_busy() == 1);
}

static void test_text_outcomes(void)
{
	/* unknown name: refused, no native */
	fresh();
	press_type();
	feed(1, "not_a_weapon");
	weapon_effects_tick();
	CHECK(fx_host_count == 0 && fx_host_fail == 1 && weapon_give_keyboard_busy() == 0);

	/* closed without text: quiet */
	fresh();
	press_type();
	feed(2, "");
	weapon_effects_tick();
	CHECK(fx_host_count == 0 && fx_host_ok == 0 && fx_host_fail == 0 && weapon_give_keyboard_busy() == 0);

	/* cancelled: quiet */
	fresh();
	press_type();
	feed(4, "ignored");
	weapon_effects_tick();
	CHECK(fx_host_count == 0 && fx_host_fail == 0);

	/* no player ped at accept time: refused, nothing pending */
	fresh();
	press_type();
	fx_host_player = (FxEntity){{0, 0}};
	feed(1, "63701876");
	weapon_effects_tick();
	CHECK(fx_host_count == 0 && fx_host_fail == 1);
	fx_host_player = kPlayer;
}

static void test_readiness_stall_is_bounded(void)
{
	fresh();
	press_type();
	feed(1, "0xd17e2826");
	weapon_effects_tick();
	CHECK(fx_host_count == 1); /* first readiness poll, result 0 */
	for (int i = 0; i < 1000; ++i) weapon_effects_tick();
	/* one poll every 15 ticks up to the bound: 600/15 = 40 polls, then the fail sound and free */
	CHECK(fx_host_count == 40);
	CHECK(fx_host_fail == 1 && fx_host_ok == 0 && weapon_give_keyboard_busy() == 0);
	weapon_effects_tick();
	CHECK(fx_host_count == 40); /* the give lane is finished */
}

/* a second request while the give is in flight must not open a second dialog */
static void test_no_second_dialog(void)
{
	fresh();
	press_type();
	feed(1, "abkoginw");
	weapon_effects_tick(); /* resolved by name, readiness polled, not ready */
	CHECK(fx_host_count == 1);
	weapon_menu_action(53, 2);
	weapon_effects_tick();
	CHECK(open_calls == 1 && g_weapon.request == WEAPON_REQ_TYPE_NAME); /* waits for the give to finish */
	fx_host_result[0] = 1;
	tick_phase();
	CHECK(fx_host_count == 3 && fx_host_ok == 1);
	weapon_effects_tick();
	CHECK(open_calls == 2 && g_weapon.request == WEAPON_REQ_NONE); /* now the new request goes out */
	CHECK(weapon_give_keyboard_busy() == 1);
}

int main(void)
{
	/* the fake game keyboard, wired where the real game addresses would sit (osk.c's replaced globals) */
	g_osk_open_fn = fake_open;
	g_osk_state = &osk_state;
	g_osk_text = osk_text;
	g_osk_text16 = osk_text16;
	g_osk_ready = &osk_ready;
	test_name_hash();
	test_by_name();
	test_open_and_resolve();
	test_busy_keyboard_and_refusals();
	test_text_outcomes();
	test_readiness_stall_is_bounded();
	test_no_second_dialog();
	printf("failures\t%d\n", failures);
	return failures != 0;
}
