/* VISE-runtime op de menu-tick: ps5_vise_host + ps5_vise_backend_openleonida + plugin, statisch gelinkt. */
#include "vise/vise_glue.h"
#include "globals.h"
#include "natives.h"
#include "fx.h"
#include "ps5_vise_host.h"
#include "ps5_vise_backend_openleonida.h"
#include "vise/vise_script_manager.h"


#ifndef OL_VISE_ON
#define OL_VISE_ON 0
#endif
volatile int32_t g_viseOn = OL_VISE_ON;

/* hash -> handler, oplopend op hash (uit native_table.tsv) */
static const ps5_ol_native_entry_t kEntries[] = {
	{0x18AFB44582A4E077ull, 0x6f5b5b0ull}, /* IS_ENTITY_DEAD (kandidaat) */
	{0x53E25C7ADC65CCAEull, 0x6f69ae0ull}, /* SET_ENTITY_COORDS_NO_OFFSET */
	{0x6471F11FF69D8A77ull, 0x707c1d0ull}, /* PLAYER_PED_ID (console-bewezen) */
};
static const ps5_ol_table_t kTable = {kEntries, sizeof kEntries / sizeof kEntries[0]};
static ps5_ol_backend_t s_be;
static ps5_vise_host_t s_host;
static uint32_t s_last_ms;
static int s_ready, s_clock_ok;
static vise_script_manager *s_mgr;
static uint32_t tick_clock_ms(void);
extern void ol_libc_set_clock_ms(uint64_t (*)(void *), void *);
static uint64_t libc_clock_ms(void *ud) { (void)ud; return tick_clock_ms(); }

/* VM-only: geen Luau-compiler in het menu en nog geen scriptbron. Provider = leeg (EOF), vise_compile = niet beschikbaar. */
char *vise_compile(const char *src, size_t len, size_t *size) { (void)src; (void)len; (void)size; return NULL; }
static int script_provider(void *ud, const char *dir, size_t idx, vise_script_file *out) { (void)ud; (void)dir; (void)idx; (void)out; return 0; }
static uint64_t script_now_us(void *ud) { (void)ud; return (uint64_t)tick_clock_ms() * 1000u; }
vise_status_t ol_vise_manager_status(unsigned *ticks) { vise_script_status st; if (!s_mgr) return VISE_ERR_UNAVAILABLE; if (!vise_script_manager_status(s_mgr, NULL, &st)) return VISE_ERR_UNAVAILABLE; if (ticks) *ticks = (unsigned)st.ticks; return VISE_OK; }

static deck_place_target_t s_target;
static vise_status_t s_init = VISE_ERR_UNAVAILABLE, s_place = VISE_ERR_UNAVAILABLE;

static int32_t capability(void *ud, const char *name, size_t n)
{
	(void)ud;
	return name && ((n == 7 && !__builtin_memcmp(name, "natives", 7)) ||
	                (n == 11 && !__builtin_memcmp(name, "script_tick", 11)));
}

static uint32_t tick_clock(void *ud)
{
	(void)ud;
	return fx_read32(0xeb99610);
}

static uint32_t tick_clock_ms(void) { return fx_read32(0xeb99610); }

static uint64_t bits(float v)
{
	uint32_t u;
	__builtin_memcpy(&u, &v, sizeof u);
	return u;
}

static void place(void *ud, float x, float y)
{
	(void)ud;
	deck_entity_t e = s_target.entity;
	if (!(e.lo | e.hi)) {
		s_place = VISE_ERR_INVALID_ARG;
		return;
	}
	vise_native_ctx_v1 call = {.size = sizeof call, .arg_count = 5,
		.args = {e.lo, e.hi, bits(x), bits(y), bits(s_target.z)}};
	const vise_host_api_v1 *api = ps5_vise_host_api(&s_host);
	s_place = api->invoke_native(api->ctx, DECK_PLACE_HASH, &call);
}

vise_status_t ol_vise_init_status(void) { return s_init; }
vise_status_t ol_vise_last_placement(void) { return s_place; }

vise_status_t ol_vise_set_entity(uint64_t lo, uint64_t hi, float z)
{
	if (!s_ready || deck_plugin_stats().active) return VISE_ERR_UNAVAILABLE;
	s_target = (deck_place_target_t){{lo, hi}, z};
	return VISE_OK;
}

int ol_vise_start_motion(const deck_motion_params_t *p)
{
	return g_viseOn && s_ready && deck_plugin_start_motion(p);
}

static int vise_send(void* ud, uint64_t handler, const uint64_t slots[PS5_OL_MAX_SLOTS], uint32_t n, uint64_t lanes[PS5_OL_LANES])
{
	/* Alleen het vijfslotbericht omzetten. deck_place levert zelf al acht slots. */
	uint64_t address, packed[PS5_OL_MAX_SLOTS] = {0};
	if (n == 5 && ps5_ol_table_lookup(ud, DECK_PLACE_HASH, &address) && handler == address) {
		packed[0] = slots[0];
		packed[1] = slots[1];
		packed[2] = slots[2] | (slots[3] << 32);
		packed[3] = slots[4];
		packed[4] = 1;
		slots = packed;
		n = PS5_OL_MAX_SLOTS;
	}
	NativeResult r = nat_result((uintptr_t)handler, slots, (int)n);
	for (int i = 0; i < 4; ++i) lanes[i] = r.slot[i];
	return 1;
}

static int32_t vise_menu_open(void* ud)
{
	(void)ud;
	return g_open != 0;
}

static int vise_start(void)
{
	ps5_ol_backend_config_t backend = {.ud = (void*)&kTable, .lookup = ps5_ol_table_lookup, .send = vise_send, .is_menu_open = vise_menu_open, .has_capability = capability};
	vise_plugin_info_v1 info = {0};
	ps5_ol_backend_init(&s_be, &backend);
	ps5_vise_host_init(&s_host, ps5_ol_backend_base(&s_be));
	ps5_ol_backend_install_host_hooks(&s_host);
	s_init = vise_plugin_init(ps5_vise_host_api(&s_host), &info);
	if (s_init != VISE_OK) return 0;
	deck_plugin_config_t cfg = {.clock = tick_clock, .place = place};
	deck_plugin_configure(&cfg);
	s_ready = 1;
	ol_libc_set_clock_ms(libc_clock_ms, NULL);
	vise_script_config sc = vise_script_manager_defaults();
	sc.host = ps5_vise_host_api(&s_host); sc.file = script_provider; sc.now_us = script_now_us; sc.memory_limit = 1024 * 1024; sc.max_scripts = 4;
	if (vise_script_manager_init(&s_mgr, &sc)) vise_script_manager_load_all(s_mgr);
	return 1;
}

void ol_vise_tick(void)
{
	if (!g_viseOn) { s_clock_ok = 0; return; } /* idle: geen run_ticks, nul natives */
	const uint32_t now = tick_clock(NULL); /* u32 ms, zie particles_effects.c:20-26 */
	if (!s_ready && !vise_start()) { g_viseOn = 0; return; }
	if (!s_clock_ok) { s_clock_ok = 1; s_last_ms = now; return; } /* eerste tick na aanzetten: alleen de klok zetten */
	double dt = (double)(uint32_t)(now - s_last_ms) * 0.001;
	s_last_ms = now;
	if (dt > 1.0) dt = 1.0; /* na laadscherm of pauze geen sprong */
	ps5_vise_host_run_ticks(&s_host, dt);
}
