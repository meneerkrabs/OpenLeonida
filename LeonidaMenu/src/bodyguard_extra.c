/* Additional Bodyguard rows. Native addresses are game runtime; v0.6 call sites below are menu VMAs. */
#include "bodyguard_extra.h"
#include "bodyguard_effects.h"
#include "bodyguard_menu.h"
#include "anim_effects.h"
#include "bodyguard_more.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"

#define BGX_SCENARIO_START 0x7142870u /* native_handlers.tsv:6176; FUN_001959e2 VMA 0x95cf1 */
#define BGX_SCENARIO_STOP  0x71293e0u /* native_handlers.tsv:3006; FUN_001959e2 VMA 0x95d4d */
#define BGX_PAIN           0x6edeeb0u /* native_handlers.tsv:6564; FUN_001959e2 VMA 0x95eea */
#define BGX_FACE           0x703b2f0u /* native_handlers.tsv:2157; v0.6 VMA 0x1e322..0x1e34e -> 0x1e88e */

/* v0.6 ELF VMA 0x102220, indexed at VMA 0x95cd1 in FUN_001959e2. */
static const uint32_t kScenario[] = {
	0x9c6dd335u, 0x03f4c5c7u, 0x27800188u, 0x0681068au, 0xe6b77638u, 0xa1d77bbfu,
	0x14b8208eu, 0x21e44859u, 0xf0bc5e67u, 0x889397d6u, 0x3a3debc6u,
};
/* FUN_001959e2 arg 2: v0.6 VMA 0x10201c (boundaries), 0x102030 (dicts), 0x102050 (clips). */
static const uint8_t kFaceBounds[] = {0, 26, 55, 90, 103, 115};
static const uint32_t kFaceDict[] = {0xe9c742bdu, 0x72a81d99u, 0xc182d00bu, 0x95b11155u, 0xba93031au};
static const uint32_t kFaceClip[] = {
	0x024bf420u, 0x0f982050u, 0x1b113b02u, 0x31d4f2e7u, 0x425738c4u, 0x44deaa9fu,
	0x49e7b93fu, 0x565674deu, 0x61d21e94u, 0x673b5939u, 0x68556985u, 0x754584b9u,
	0x7f9c953du, 0x8505fc38u, 0x89201be0u, 0x8ea511b4u, 0x977de310u, 0x9f23fac2u,
	0xa2ca1f1du, 0xaa892ad5u, 0xb668b6bfu, 0xba173dd2u, 0xc1f2002au, 0xd2125b0cu,
	0xdd224f94u, 0xf74b725cu, 0x0ba5b1a8u, 0x10ae4cd7u, 0x1a1dd87fu, 0x1a65c308u,
	0x1e52b99au, 0x238010bcu, 0x2854ee95u, 0x3758a3afu, 0x3e551e35u, 0x45907b84u,
	0x681e59f7u, 0x69e5e8c7u, 0x6d7d1bbbu, 0x6eea45e0u, 0x6f9a39f1u, 0x71c48fc9u,
	0x82bd63e0u, 0x94749ba0u, 0x96878773u, 0x96daae35u, 0x9ac53a9eu, 0xa1759896u,
	0xafb2c30bu, 0xb12bb658u, 0xb4380a75u, 0xcbee45dcu, 0xec14551eu, 0xefa6c738u,
	0xf4a2eb17u, 0x1055153cu, 0x1b6e52a1u, 0x229d9b11u, 0x35f2a248u, 0x39d54235u,
	0x03d8f674u, 0x426b489cu, 0x43cb4f49u, 0x46a94647u, 0x5a7413c7u, 0x7347505eu,
	0x76f22b3du, 0x7d73068fu, 0x7f80056bu, 0x7f99f796u, 0x7ff36f2fu, 0x080c9091u,
	0x0a45b403u, 0xa4a4b0b6u, 0x0a8fd9deu, 0xaa3095c4u, 0x0b186695u, 0xb1918e1fu,
	0xbb94d498u, 0xbb9f981fu, 0xc32637edu, 0xd5f50958u, 0xd963bd2du, 0xdc720040u,
	0xdd0b5987u, 0xddae1234u, 0xf0545cafu, 0xf4847aa7u, 0xf60f791fu, 0xf8a410c0u,
	0x18dcb1f4u, 0x2e8e6f64u, 0x36645bd6u, 0x9af64832u, 0xbfb911b7u, 0xc39593d8u,
	0xc45cf7cdu, 0xd120b486u, 0xe7974f52u, 0xf5ac7d9du, 0xf8d0fe4eu, 0xf90d723eu,
	0xfa730196u, 0x1b8ca915u, 0x2921c43fu, 0x36d55faeu, 0x56e37c74u, 0x79a9916bu,
	0x885faed7u, 0x92c87667u, 0x952d4872u, 0x9dc292e6u, 0xd529f8ffu, 0xe9c9a464u,
	0xf7f340b7u,
};

static uint64_t s_posted;
static FxEntity s_scenario, s_face_ped;
static uint32_t s_face_dict, s_face_clip;
static unsigned s_face_ticks;
static int s_face_loading, s_keyboard_available, s_model_typing;
static int (*s_open)(const char*, const char*);
static int (*s_poll)(char*, unsigned);

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static int stop_face(void)
{
	if (!s_face_dict) return 0;
	/* FUN_001959e2 arg 7 -> FUN_0016ba65: facial path skips body task clearing;
	 * releases the dictionary via REMOVE_ANIM_DICT (tsv:4421) and resets animation state. */
	uint64_t args[] = {s_face_dict};
	fx_native(ANIM_NATIVE_REMOVE_DICT, args, 1, 0);
	s_face_dict = 0;
	s_face_loading = 0;
	return 1;
}

static int play_face(void)
{
	/* v0.6 FUN_001959e2 arg 2 refuses non-player Play on. Do not tear down a body animation
	 * implicitly; v0.6 warns about the conflict before allowing that. */
	int dict = g_bodyguard.face_dict, clip = g_bodyguard.face_clip;
	FxEntity ped;
	if (g_bodyguard.play_on != 0 || dict < 0 || dict >= 5 || clip < 1 ||
	    clip > kFaceBounds[dict + 1] - kFaceBounds[dict] || anim_effects_active() || !fx_player(&ped)) return 0;
	/* FUN_00171949: _DOES_ANIM_DICT_EXIST (tsv:6300), then REQUEST_ANIM_DICT (tsv:5334). */
	uint64_t args[] = {kFaceDict[dict]}, out[4] = {0};
	if (s_face_dict != args[0]) {
		fx_native(ANIM_NATIVE_DICT_EXISTS, args, 1, out);
		if (!(out[0] & 1)) return 0;
		stop_face();
		fx_native(ANIM_NATIVE_REQUEST_DICT, args, 1, 0);
	}
	s_face_ped = ped;
	s_face_dict = kFaceDict[dict];
	s_face_clip = kFaceClip[kFaceBounds[dict] + clip - 1];
	s_face_ticks = 0;
	s_face_loading = 1;
	return 1;
}

static void face_tick(void)
{
	if (!s_face_loading) return;
	FxEntity ped;
	if (!fx_player(&ped) || !same(ped, s_face_ped) || anim_effects_active() || s_face_ticks++ >= ANIM_LOAD_TICKS) {
		stop_face();
		fx_sound_fail();
		return;
	}
	/* v0.6 animation streaming tick VMA 0x1e1d7..0x1f055; HAS_ANIM_DICT_LOADED (tsv:6637). */
	uint64_t query[] = {s_face_dict}, out[4] = {0};
	fx_native(ANIM_NATIVE_DICT_LOADED, query, 1, out);
	/* The facial branch checks the task pool at v0.6 VMA 0x1e2db before issuing the native.
	 * 0x1e2f1..0x1e341: clip first (rdi from 0x151b5c), then dictionary (rsi from 0x151b58). */
	if (!(out[0] & 1) || !ol_bodyguard_task_room()) return;
	uint64_t args[] = {ped.slot[0], ped.slot[1], s_face_clip, s_face_dict};
	fx_native(BGX_FACE, args, 4, 0); /* v0.6 VMA 0x1e322..0x1e34e -> 0x1e88e */
	s_face_loading = 0;
}

static int face_action(int arg)
{
	if (arg == BODYGUARD_FACE_PLAY) return play_face();
	if (arg == BODYGUARD_FACE_STOP) return stop_face();
	/* Unlike facial clips, FUN_001959e2 args 3, 4 and 6 use the player directly (FUN_0019adad). */
	FxEntity ped;
	if (!fx_player(&ped)) return 0;
	if (arg == BODYGUARD_FACE_SCENARIO) {
		int index = g_bodyguard.scenario;
		if (index < 0 || index >= (int)(sizeof kScenario / sizeof *kScenario) ||
		    same(s_scenario, ped) || !ol_bodyguard_task_room()) return 0;
		/* FUN_001959e2 VMA 0x95cf1: slots 3..6 from v0.6 VMA 0xd3d80. */
		uint64_t args[] = {ped.slot[0], ped.slot[1], kScenario[index], UINT64_MAX, 1, 0, fx_float(-1.0f), 0};
		fx_native(BGX_SCENARIO_START, args, 8, 0);
		s_scenario = ped;
	} else if (arg == BODYGUARD_FACE_SCENARIO_STOP) {
		if (!same(s_scenario, ped)) return 0;
		/* FUN_001959e2 VMA 0x95d4d: slots 2..5 from v0.6 VMA 0xd3b40. */
		uint64_t args[] = {ped.slot[0], ped.slot[1], 0, 0, 1, 1, 0};
		fx_native(BGX_SCENARIO_STOP, args, 7, 0);
		s_scenario = (FxEntity){{0, 0}};
	} else {
		int type = g_bodyguard.pain_sound;
		if (type < 0 || type > 13) return 0;
		/* FUN_001959e2 VMA 0x95eea: signed int from DAT_0021a054, then two zero slots. */
		uint64_t args[] = {ped.slot[0], ped.slot[1], (uint64_t)type, 0, 0};
		fx_native(BGX_PAIN, args, 5, 0);
	}
	return 1;
}

void bodyguard_extra_keyboard(int available, int (*open)(const char*, const char*), int (*poll)(char*, unsigned))
{
	s_keyboard_available = available;
	s_open = open;
	s_poll = poll;
}

int bodyguard_extra_keyboard_busy(void)
{
	return __atomic_load_n(&s_model_typing, __ATOMIC_ACQUIRE);
}

static int type_model(void)
{
	/* FUN_0012c0fe arg 0xc -> FUN_0016662a (OSK), via the existing shared keyboard adapter. */
	if (!s_keyboard_available || bodyguard_extra_keyboard_busy() || !s_open || !s_poll ||
	    !s_open("Bodyguard model (e.g. cs_tal_kb)", 0)) return 0;
	__atomic_store_n(&s_model_typing, 1, __ATOMIC_RELEASE);
	return 1;
}

static void model_tick(void)
{
	if (!bodyguard_extra_keyboard_busy()) return;
	char text[160];
	int result = s_poll(text, sizeof text);
	if (!result) return;
	__atomic_store_n(&s_model_typing, 0, __ATOMIC_RELEASE);
	if (result != 1) return;
	/* FUN_0012c0fe then trims (limit 39), hashes and selects the index via FUN_0016adcf.
	 * This selects a model for the next spawn, it does not morph an existing guard or the player. */
	char* name = text;
	while (*name == ' ') ++name;
	unsigned end = 0;
	while (end < 39 && name[end]) ++end;
	while (end && name[end - 1] == ' ') --end;
	name[end] = 0;
	int model = end ? pm_model_by_hash(pm_name_hash(name)) : -1;
	if (model < 0) fx_sound_fail();
	else {
		g_bodyguardModel = model;
		fx_sound_ok();
	}
}

static int supported(int32_t page, uint8_t action, int32_t arg)
{
	if (page == BODYGUARD_MENU_PAGE && action == BODYGUARD_ACTION_PEDS && arg == BODYGUARD_PEDS_TYPE_MODEL) return 1;
	if (page == BODYGUARD_PLAYER_ACTIONS_PAGE && action == BODYGUARD_ACTION_EXTRA && arg == BODYGUARD_PED_RETURN_BODY) return 1;
	if ((page == BODYGUARD_MENU_PAGE || page == BODYGUARD_ANIMATIONS_PAGE) &&
	    action == BODYGUARD_ACTION_ANIM && arg == BODYGUARD_ANIM_STOP) return 1;
	return page == BODYGUARD_FACE_PAGE && action == BODYGUARD_ACTION_EXTRA &&
	       (arg == BODYGUARD_FACE_PLAY || arg == BODYGUARD_FACE_STOP || arg == BODYGUARD_FACE_SCENARIO ||
	        arg == BODYGUARD_FACE_SCENARIO_STOP || arg == BODYGUARD_FACE_OUCH);
}

int bodyguard_extra_action(int32_t page, uint8_t action, int32_t arg)
{
	if (!supported(page, action, arg)) return 0;
	/* v0.6 0x13e60e.c VMA 0x3e60e, group 8 case 0x12 calls FUN_0016a328(…, 2).
	 * The Player Model module already validates the saved/current pair and handles feedback. */
	if (page == BODYGUARD_PLAYER_ACTIONS_PAGE)
		return playermodel_effects_action(OL_PM_OPTIONS_PAGE, 50, 2);
	if (action == BODYGUARD_ACTION_PEDS) return type_model();
	if (action == BODYGUARD_ACTION_ANIM) {
		/* v0.6 VMA 0x1ccc4..0x1cd7b -> FUN_0016ba65: stop the active set, not unrelated AI tasks.
		 * Existing anim_effects_stop_all uses STOP_ANIM_TASK (tsv:1155; FUN_0018d711) and releases dicts. */
		int stopped = stop_face();
		bodyguard_more_anim_stop(); /* the typed facial dictionary and swing dict of bodyguard_more.c */
		return anim_effects_stop_all() != 0 || stopped;
	}
	return face_action(arg);
}

int bodyguard_extra_post(int32_t page, uint8_t action, int32_t arg)
{
	if (!supported(page, action, arg)) return 0;
	uint64_t word = ((uint64_t)page << 40) | ((uint64_t)action << 32) | (uint32_t)arg;
	__atomic_store_n(&s_posted, word, __ATOMIC_RELEASE);
	return 1;
}

void bodyguard_extra_tick(void)
{
	model_tick();
	uint64_t word = __atomic_exchange_n(&s_posted, 0, __ATOMIC_ACQ_REL);
	if (word && !bodyguard_extra_action((int32_t)(word >> 40), (uint8_t)(word >> 32), (int32_t)word)) fx_sound_fail();
	face_tick();
}

#ifdef BODYGUARD_EXTRA_TEST
void bodyguard_extra_reset(void)
{
	__atomic_store_n(&s_posted, 0, __ATOMIC_RELAXED);
	__atomic_store_n(&s_model_typing, 0, __ATOMIC_RELAXED);
	s_keyboard_available = s_face_loading = 0;
	s_face_dict = 0;
	s_scenario = (FxEntity){{0, 0}};
}
#endif
