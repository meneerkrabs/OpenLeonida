/* VISE-runtime op de menu-tick: ps5_vise_host + ps5_vise_backend_openleonida + plugin, statisch gelinkt. */
#include "vise/vise_glue.h"
#include "globals.h"
#include "types.h"
#include "natives.h"
#include "fx.h"
#include "ps5_vise_host.h"
#include "ps5_vise_backend_openleonida.h"
#include "vise/vise_script_manager.h"
#include "fs_client.h"
extern void *malloc(unsigned long);
extern void free(void *);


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
extern int ol_libc_set_arena(void *, size_t);
static uint64_t libc_clock_ms(void *ud) { (void)ud; return tick_clock_ms(); }

/* Scriptbron op de console: alleen voorgecompileerde bytecode (.luauc, eerste byte 14),
 * gemaakt met de offline luau-compile. Twee bronnen:
 * 1. Vaste map /data/leonida/scripts/ via de asynchrone file-service (fs_client.h):
 *    ol_fs_list, daarna per *.luauc-bestand ol_fs_read in brokken van 8 KiB, tot 64 KiB.
 *    De levering loopt via de menutick (ol_rpc_tick) en installeert met
 *    vise_script_manager_load_bytecode; grootte- en foutcontrole doet de manager.
 * 2. Fallback: een gepubliceerde tabel in het CTRL-page (CTRL = g_args):
 *      CTRL+0x1000: uint32 magic 0x3143534c ("LSC1"), uint32 version=1,
 *                   uint32 count (<=8), uint32 reserved;
 *                   8 x { char name[32] (NUL-terminated); uint32 offset, size; }
 *      CTRL+0x1200: bytecode-bytes, offset vanaf 0x1200, samen max 0x2e00 bytes.
 *    Eerst entries en data schrijven, dan pas magic/version/count publiceren.
 * Deze fallback wordt bij de start eenmaal gelezen; de vaste map is de primaire bron. */
#define SCRIPT_DIR "/data/leonida/scripts/"
#define SCRIPT_PUBLISH_OFF 0x1000u
#define SCRIPT_PUBLISH_DATA_OFF 0x1200u
#define SCRIPT_PUBLISH_MAX 0x2e00u
#define SCRIPT_PUBLISH_MAGIC 0x3143534cu
#define SCRIPT_PUBLISH_SLOTS 8
#define SCRIPT_FS_SLOTS 4
#define SCRIPT_NAME_MAX 32
#define SCRIPT_READ_CHUNK 8192u
#define SCRIPT_BYTES_MAX (64u * 1024u)
struct script_publish_entry { char name[32]; uint32_t offset, size; };
struct script_publish { uint32_t magic, version, count, reserved; struct script_publish_entry entries[SCRIPT_PUBLISH_SLOTS]; };
static const unsigned char *ctrl_base(void) { return (const unsigned char *)(const void *)g_args; }
static size_t text_len(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int text_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void glue_log(vise_log_level_t level, const char *msg)
{
	const vise_host_api_v1 *api = ps5_vise_host_api(&s_host);
	if (api && api->log)
		api->log(api->ctx, level, (vise_str_view_t){msg, text_len(msg)});
}
static int script_provider(void *ud, const char *dir, size_t idx, vise_script_file *out)
{
	(void)ud; (void)dir;
	const unsigned char *base = ctrl_base();
	if (!base || idx >= SCRIPT_PUBLISH_SLOTS)
		return 0;
	const struct script_publish *p = (const struct script_publish *)(base + SCRIPT_PUBLISH_OFF);
	if (p->magic != SCRIPT_PUBLISH_MAGIC || p->version != 1u)
		return 0;
	if (idx >= p->count)
		return 0;
	const struct script_publish_entry *e = &p->entries[idx];
	size_t n = 0;
	while (n < sizeof e->name && e->name[n]) n++;
	if (!n || n == sizeof e->name)
		return -1;
	if (e->offset > SCRIPT_PUBLISH_MAX || e->size > SCRIPT_PUBLISH_MAX - e->offset)
		return -1;
	static char name[sizeof e->name];
	__builtin_memcpy(name, e->name, n);
	name[n] = 0;
	out->name = name;
	out->data = base + SCRIPT_PUBLISH_DATA_OFF + e->offset;
	out->size = e->size;
	return 1;
}
static unsigned s_dbg_code;
/* Zet de debugcode en publiceer hem direct in het CTRL-page (CTRL+0x1a4), zodat de loader hem
 * ook leest als het spel kort daarna valt en ol_vise_tick niet meer aan zijn schrijfactie toe komt.
 * vise_script_manager.c schrijft via de functiepointer ol_vise_dbg_hook (in vise_start gezet), zodat
 * de hostfixture zonder glue blijft linken. */
void ol_vise_dbg_store(unsigned code)
{
	extern size_t ol_libc_arena_stats(size_t *cur, size_t *peak);
	s_dbg_code = code;
	unsigned char *c = (unsigned char *)(uintptr_t)ctrl_base();
	if (c) {
		uint32_t d = code;
		size_t cur = 0, peak = 0, size = ol_libc_arena_stats(&cur, &peak);
		__builtin_memcpy(c + 0x1a4, &d, 4);
		uint32_t cv = (uint32_t)cur, pv = (uint32_t)peak, sv = (uint32_t)size;
		__builtin_memcpy(c + 0x1a8, &cv, 4);
		__builtin_memcpy(c + 0x1ac, &pv, 4);
		__builtin_memcpy(c + 0x1b0, &sv, 4);
	}
	/* Laadpadcodes (0x30-0x5f) en size-class-controle (0xE0-0xE2): korte wachttijd, zodat de
	 * loader met zijn snelle poll (elke bridgeronde, ~50 ms) elke tussenstap in de log ziet vóór
	 * een crash het spel wegneemt. */
	if ((code >= 0x30 && code <= 0x5f) || (code >= 0xE0 && code <= 0xE2)) {
		volatile unsigned long spin = 180000000ul;
		while (spin) spin--;
	}
}
static void dbg_store(unsigned code) { ol_vise_dbg_store(code); }
static int s_loaded_once;
static struct {
	int state; /* 0 idle, 1 list posted, 2 reading, 3 done, 4 read retry */
	unsigned attempts, count, next, used, total;
	char names[SCRIPT_FS_SLOTS][SCRIPT_NAME_MAX];
	char path[sizeof(SCRIPT_DIR) + SCRIPT_NAME_MAX];
	char current[SCRIPT_NAME_MAX];
	unsigned char *bytes;
} s_fs;
static void fs_read_next(void);
static void fs_read_done(const OlFsResult *r, void *user)
{
	(void)user;
	if (!r->ok) {
		dbg_store(0x11); glue_log(VISE_LOG_ERROR, "scripts: read failed");
		s_fs.next++;
		fs_read_next();
		return;
	}
	if (!r->len || r->total > SCRIPT_BYTES_MAX || r->len > SCRIPT_BYTES_MAX - s_fs.used ||
	    (!s_fs.bytes && !(s_fs.bytes = (unsigned char *)malloc(SCRIPT_BYTES_MAX)))) {
		dbg_store(0x12); glue_log(VISE_LOG_ERROR, "scripts: bytecode limit");
		s_fs.next++;
		fs_read_next();
		return;
	}
	__builtin_memcpy(s_fs.bytes + s_fs.used, r->data, r->len);
	s_fs.used += r->len;
	if (s_fs.used < r->total) {
		if (!ol_fs_read(s_fs.path, s_fs.used, SCRIPT_READ_CHUNK, fs_read_done, NULL))
			s_fs.state = 4;
		return;
	}
	/* Bytecode eerst naar een exact passend blok kopiëren en de 64 KiB leesbuffer teruggeven
	 * aan de arena; Luau heeft de ruimte tijdens openlibs/bindings/sandbox hard nodig. */
	unsigned char *code = (unsigned char *)malloc(s_fs.used);
	if (!code)
		{ dbg_store(0x12); glue_log(VISE_LOG_ERROR, "scripts: bytecode allocation failed"); }
	else {
		__builtin_memcpy(code, s_fs.bytes, s_fs.used);
		free(s_fs.bytes); s_fs.bytes = NULL;
		if (!vise_script_manager_load_bytecode(s_mgr, s_fs.current, code, s_fs.used))
			{ dbg_store(0x13); glue_log(VISE_LOG_ERROR, "scripts: load failed"); }
		else if (!s_loaded_once)
			{ s_loaded_once = 1; dbg_store(0x24); }
		else
			dbg_store(0x01);
		free(code);
	}
	s_fs.next++;
	fs_read_next();
}
static void fs_read_next(void)
{
	if (s_fs.next >= s_fs.count) { s_fs.state = 3; return; }
	const char *n = s_fs.names[s_fs.next];
	size_t d = text_len(SCRIPT_DIR), k = 0;
	__builtin_memcpy(s_fs.path, SCRIPT_DIR, d);
	while (n[k] && k < SCRIPT_NAME_MAX - 1) {
		s_fs.current[k] = n[k];
		s_fs.path[d + k] = n[k];
		k++;
	}
	s_fs.current[k] = 0;
	s_fs.path[d + k] = 0;
	s_fs.used = s_fs.total = 0;
	if (!ol_fs_read(s_fs.path, 0, SCRIPT_READ_CHUNK, fs_read_done, NULL)) {
		s_fs.state = 4;
		return;
	}
	s_fs.state = 2;
}
static void fs_list_done(const OlFsResult *r, void *user)
{
	(void)user;
	s_fs.count = 0;
	s_fs.next = 0;
	if (!r->ok) {
		if ((r->error && text_eq(r->error, "open")) || ++s_fs.attempts >= 40) {
			{ dbg_store(0x10); glue_log(VISE_LOG_ERROR, "scripts: file service unavailable, CTRL buffer only"); }
			s_fs.state = 3;
		} else
			s_fs.state = 0;
		return;
	}
	unsigned off = 0;
	while (off < r->len && s_fs.count < SCRIPT_FS_SLOTS) {
		const char *nm = (const char *)r->data + off;
		unsigned n = 0;
		while (off + n < r->len && nm[n]) n++;
		if (n > 6 && n < SCRIPT_NAME_MAX) {
			const char *ext = nm + n - 6;
			if (ext[0] == '.' && ext[1] == 'l' && ext[2] == 'u' && ext[3] == 'a' && ext[4] == 'u' && ext[5] == 'c') {
				__builtin_memcpy(s_fs.names[s_fs.count], nm, n);
				s_fs.names[s_fs.count][n] = 0;
				s_fs.count++;
			}
		}
		off += n + 1;
	}
	if (!s_fs.count) { s_fs.state = 3; return; }
	s_fs.state = 2;
	fs_read_next();
}
static void scripts_fs_tick(void)
{
	if (s_fs.state == 4) {
		if (!ol_fs_busy())
			fs_read_next();
	} else if (s_fs.state == 0 && s_fs.attempts < 40) {
		if (ol_fs_busy())
			return;
		s_fs.attempts++;
		if (ol_fs_list(SCRIPT_DIR, fs_list_done, NULL))
			s_fs.state = 1;
		else if (s_fs.attempts >= 40)
			glue_log(VISE_LOG_ERROR, "scripts: file service unavailable, CTRL buffer only");
	}
}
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
	extern void (*ol_vise_dbg_hook)(unsigned code);
	ol_vise_dbg_hook = ol_vise_dbg_store;
	dbg_store(0x00); /* start van de keten: geen eerdere code meer van toepassing */
	ps5_ol_backend_config_t backend = {.ud = (void*)&kTable, .lookup = ps5_ol_table_lookup, .send = vise_send, .is_menu_open = vise_menu_open, .has_capability = capability};
	vise_plugin_info_v1 info = {0};
	ps5_ol_backend_init(&s_be, &backend);
	ps5_vise_host_init(&s_host, ps5_ol_backend_base(&s_be));
	ps5_ol_backend_install_host_hooks(&s_host);
	/* Eerst de libc-klok en de loader-arena zetten: vise_plugin_init of een latere alloc mag nooit
	 * de statische 16 KiB-noodpoot vastzetten voordat de 512 KiB heap bekend is (ol_libc_set_arena
	 * weigert namelijk zodra er al een alloc geweest is). */
	ol_libc_set_clock_ms(libc_clock_ms, NULL);
	{
		int arena_ok = 0;
		/* Luau/libc-heap: door de loader als eigen dbg_alloc gealloceerd en in het CTRL-page gepubliceerd (types.h OL_CTRL_HEAP). */
		const unsigned char *ctl = ctrl_base();
		if (ctl) {
			uint64_t hp = 0, hs = 0;
			__builtin_memcpy(&hp, ctl + OL_CTRL_HEAP, sizeof hp);
			__builtin_memcpy(&hs, ctl + OL_CTRL_HEAP_SIZE, sizeof hs);
			arena_ok = ol_libc_set_arena((void *)(uintptr_t)hp, (size_t)hs);
		}
		dbg_store(arena_ok ? 0x20 : 0x21);
	}
	s_init = vise_plugin_init(ps5_vise_host_api(&s_host), &info);
	if (s_init != VISE_OK) return 0;
	dbg_store(0x22);
	deck_plugin_config_t cfg = {.clock = tick_clock, .place = place};
	deck_plugin_configure(&cfg);
	vise_script_config sc = vise_script_manager_defaults();
	sc.host = ps5_vise_host_api(&s_host); sc.file = script_provider; sc.now_us = script_now_us; sc.memory_limit = 1024 * 1024; sc.max_scripts = 4;
	if (vise_script_manager_init(&s_mgr, &sc)) {
		dbg_store(0x23);
		vise_script_manager_load_all(s_mgr); /* CTRL-buffer, indien gepubliceerd */
		s_fs.state = 0;
		s_fs.attempts = 0;
		scripts_fs_tick(); /* start de asynchrone vaste map */
	}
	s_ready = 1;
	return 1;
}

/* De loader zet OL_CTRL_VISE_GO pas nadat de mailbox-magic bij bridge_start klopte. Zo begint de VISE-VM
 * niet in de eerste script_ticks (vóór de bridge), en blijft een menu met een kapotte mailbox/idle veilig. */
static int vise_go(void)
{
	const unsigned char *ctl = ctrl_base();
	uint32_t v = 0;
	if (!ctl) return 0;
	__builtin_memcpy(&v, ctl + OL_CTRL_VISE_GO, sizeof v);
	return v == OL_CTRL_VISE_GO_MAGIC;
}

void ol_vise_tick(void)
{
	if (!g_viseOn) { s_clock_ok = 0; return; } /* idle: geen run_ticks, nul natives */
	if (!s_ready && !vise_go()) return; /* wacht op bevestigde loader-bridge: geen VM-init in de eerste script_ticks */
	const uint32_t now = tick_clock(NULL); /* u32 ms, zie particles_effects.c:20-26 */
	if (!s_ready && !vise_start()) { g_viseOn = 0; return; }
	if (!s_clock_ok) { s_clock_ok = 1; s_last_ms = now; return; } /* eerste tick na aanzetten: alleen de klok zetten */
	double dt = (double)(uint32_t)(now - s_last_ms) * 0.001;
	s_last_ms = now;
	if (dt > 1.0) dt = 1.0; /* na laadscherm of pauze geen sprong */
	{
		static int first_script_tick;
		if (!first_script_tick && s_mgr) {
			vise_script_status st;
			if (vise_script_manager_status(s_mgr, NULL, &st) && st.enabled) {
				first_script_tick = 1;
				dbg_store(0x25); /* vóór de eerste run_ticks met een geladen (enabled) script */
			}
		}
	}
	ps5_vise_host_run_ticks(&s_host, dt);
	{ unsigned st = 0; unsigned char *c = (unsigned char *)(uintptr_t)ctrl_base();
	  if (c) { uint32_t v = 0, d = s_dbg_code; if (ol_vise_manager_status(&st) == VISE_OK) v = (uint32_t)st; __builtin_memcpy(c + 0x1a0, &v, 4); __builtin_memcpy(c + 0x1a4, &d, 4); } }
	scripts_fs_tick();
}
