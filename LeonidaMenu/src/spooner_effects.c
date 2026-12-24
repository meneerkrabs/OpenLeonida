/* Object Spooner effects: roster of spawned entities, the delete rows and the freeze toggle.
 * Contract and threading: spooner_effects.h. The game is reached only through fx.h. */
#include "spooner_effects.h"
#include "spooner_menu.h"

/* tsv line 678: 0x6f6ca10  0x18DF83E9A16B15F6  DELETE_ENTITY  (Entity p0) -> void
 * resolve_shape: native, 2 slots, no result ("arg slots 0..1 read; result store none").
 * The handler first looks the running script thread up in a table of registered scripts
 * (0x6f6ca5e..0x6f6ca95) and returns without deleting when it is not there, so a call can be a silent
 * no-op. That is why every delete is followed by a liveness probe before the entry leaves the roster. */
#define SPN_DELETE_ENTITY 0x6f6ca10u
#define SPN_OBJECT_FREEZE 0x6f641e0u /* tsv 1079: _0x294E68AB82610485 */
#define SPN_RESOLVE 0xaccc70u
#define SPN_REMOVE_OBJECT 0x20748c0u
#define SPN_LOCAL_PED 0xe0dbcb0u
/* tsv line 2389: 0x6f5ba70  0x5B994B1F68096953  GET_ENTITY_TYPE  (Entity p0) -> Any
 * resolve_shape: native, 2 slots, result in slot 0. The handler stores 0 when the entity does not resolve
 * and otherwise maps the entity's type byte: 3 -> 1, 2 -> 2, 4 -> 3, anything else -> 0
 * (0x6f5bad9..0x6f5bb08). DELETE_ENTITY acts on exactly those three type bytes (0x6f6cac9..0x6f6caf5), so
 * an entity this probe calls 0 is one DELETE_ENTITY would not remove either. Measured on the console: 1 for
 * the player ped (BRIEF.md). Used as the liveness probe: 0 = gone. */
#define SPN_GET_ENTITY_TYPE 0x6f5ba70u

/* Remove Entities rows (tables/menu_spooner.c kSpoonerRemove): SPOONER_MENU_ACTION_DELETE with the v0.6
 * argument of action 55 kept in .arg. */
#define ARG_LAST_OBJECT 1
#define ARG_ALL_OBJECTS 2
#define ARG_ANIMALS 5
#define ARG_EVERYTHING 13

#define PEND_LAST_OBJECT 1u
#define PEND_ALL_OBJECTS 2u
#define PEND_ANIMALS 4u
#define PEND_EVERYTHING 8u

typedef struct Entry {
	FxEntity e;
	uint8_t kind;   /* SPOONER_KIND_OBJECT / SPOONER_KIND_ANIMAL */
	uint8_t type;   /* GET_ENTITY_TYPE at adoption; a different answer later means the handle is not ours any more */
	uint8_t frozen; /* this module froze it and has not undone that yet */
	int32_t id;     /* unique for this menu instance; never a game handle */
} Entry;

/* Oldest first; s_count entries are in use. Written on the script thread only. */
static Entry s_roster[SPOONER_ROSTER_MAX];
static int s_count;
static int s_sweep; /* next entry the tick probes */
/* Per-kind totals, published after every roster change so count()/action() never walk the roster from
 * another thread. Index = kind, [0] = all. */
static int s_total[3];
/* Deletes queued by the pad hook for the script tick (PEND_* bits). */
static uint32_t s_pending;
static int32_t s_next_id, s_remove_id;
static uint32_t s_db_revision;
static int32_t s_db[SPOONER_ROSTER_MAX];

static uint32_t entity_type(FxEntity e)
{
	uint64_t args[2] = {e.slot[0], e.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(SPN_GET_ENTITY_TYPE, args, 2, out);
	return (uint32_t)out[0];
}

static int entry_alive(const Entry* entry)
{
	return entity_type(entry->e) == entry->type;
}

static void publish(void)
{
	int objects = 0, animals = 0;
	__atomic_add_fetch(&s_db_revision, 1, __ATOMIC_SEQ_CST);
	for (int i = 0; i < s_count; ++i) {
		if (s_roster[i].kind == SPOONER_KIND_OBJECT)
			__atomic_store_n(&s_db[objects++], s_roster[i].id, __ATOMIC_SEQ_CST);
		else ++animals;
	}
	__atomic_store_n(&s_total[SPOONER_KIND_OBJECT], objects, __ATOMIC_SEQ_CST);
	__atomic_store_n(&s_total[SPOONER_KIND_ANIMAL], animals, __ATOMIC_SEQ_CST);
	__atomic_store_n(&s_total[SPOONER_KIND_ANY], objects + animals, __ATOMIC_SEQ_CST);
	__atomic_add_fetch(&s_db_revision, 1, __ATOMIC_SEQ_CST);
}

/* Forget entry `index`, keeping the order of the others. No game call. */
static void drop(int index)
{
	for (int i = index; i + 1 < s_count; ++i) s_roster[i] = s_roster[i + 1];
	--s_count;
	if (s_sweep > index) --s_sweep;
	if (s_sweep >= s_count) s_sweep = 0;
}

static int kind_matches(const Entry* entry, int kind)
{
	return kind == SPOONER_KIND_ANY || entry->kind == kind;
}

void spooner_effects_reset(void)
{
	s_count = 0;
	s_sweep = 0;
	__atomic_store_n(&s_pending, 0u, __ATOMIC_SEQ_CST);
	__atomic_store_n(&s_remove_id, 0, __ATOMIC_SEQ_CST);
	publish();
}

int spooner_effects_count(int kind)
{
	if (kind < SPOONER_KIND_ANY || kind > SPOONER_KIND_ANIMAL) return 0;
	return __atomic_load_n(&s_total[kind], __ATOMIC_SEQ_CST);
}

int spooner_effects_entry(int index, FxEntity *out)
{
	if (index < 0 || index >= s_count) return 0;
	out->slot[0] = s_roster[index].e.slot[0];
	out->slot[1] = s_roster[index].e.slot[1];
	return s_roster[index].kind ? (int)s_roster[index].kind : 0;
}

int spooner_effects_snapshot(int32_t ids[SPOONER_ROSTER_MAX])
{
	/* Bounded retry: pad must never spin waiting for a script tick. */
	for (int tries = 0; tries < 3; ++tries) {
		uint32_t rev = __atomic_load_n(&s_db_revision, __ATOMIC_SEQ_CST);
		if (rev & 1u) continue;
		int n = spooner_effects_count(SPOONER_KIND_OBJECT);
		for (int i = 0; i < n; ++i) ids[i] = __atomic_load_n(&s_db[i], __ATOMIC_SEQ_CST);
		if (rev == __atomic_load_n(&s_db_revision, __ATOMIC_SEQ_CST)) return n;
	}
	return -1;
}

int spooner_effects_remove_id(int32_t id)
{
	int32_t empty = 0;
	return id > 0 && __atomic_compare_exchange_n(&s_remove_id, &empty, id, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}


static int adopt(FxEntity e, int kind, int frozen)
{
	if (!fx_valid(e)) return 0;
	if (kind != SPOONER_KIND_OBJECT && kind != SPOONER_KIND_ANIMAL) return 0;
	uint32_t type = entity_type(e);
	if (!type || type > 0xffu) return 0;
	for (int i = 0; i < s_count; ++i) {
		if (s_roster[i].e.slot[0] == e.slot[0] && s_roster[i].e.slot[1] == e.slot[1]) {
			if (frozen && s_roster[i].kind == SPOONER_KIND_OBJECT) s_roster[i].frozen = 1;
			return 1;
		}
	}
	if (s_count >= SPOONER_ROSTER_MAX) {
		/* Full: make room from entries the game no longer has. A live entry is never pushed out, because
		 * it would stay in the world with no row left that can remove it. */
		for (int i = s_count - 1; i >= 0; --i)
			if (!entry_alive(&s_roster[i])) drop(i);
		publish();
		if (s_count >= SPOONER_ROSTER_MAX) return 0;
	}
	if (s_next_id == INT32_MAX) return 0;
	Entry* entry = &s_roster[s_count++];
	entry->id = ++s_next_id;
	entry->e = e;
	entry->kind = (uint8_t)kind;
	entry->type = (uint8_t)type;
	entry->frozen = frozen != 0;
	publish();
	return 1;
}

int spooner_effects_adopt(FxEntity e, int kind)
{
	return adopt(e, kind, 0);
}

int spooner_effects_adopt_manual(FxEntity e, int frozen)
{
	return adopt(e, SPOONER_KIND_OBJECT, frozen);
}

int spooner_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	uint32_t bit;
	int kind;
	if (page != SPOONER_MENU_PAGE_REMOVE || action != SPOONER_MENU_ACTION_DELETE) return 0;
	switch (arg) {
	case ARG_LAST_OBJECT: bit = PEND_LAST_OBJECT; kind = SPOONER_KIND_OBJECT; break;
	case ARG_ALL_OBJECTS: bit = PEND_ALL_OBJECTS; kind = SPOONER_KIND_OBJECT; break;
	case ARG_ANIMALS: bit = PEND_ANIMALS; kind = SPOONER_KIND_ANIMAL; break;
	case ARG_EVERYTHING: bit = PEND_EVERYTHING; kind = SPOONER_KIND_ANY; break;
	default: return 0;
	}
	if (!spooner_effects_count(kind)) return 0;
	__atomic_fetch_or(&s_pending, bit, __ATOMIC_SEQ_CST);
	return 1;
}

int spooner_effects_remove_object(FxEntity e)
{
	/* v0.6 .text 0x86a4 (last) / 0x8666 (all) -> 0x64b40, type 4.
	 * .text 0x64b7b -> 0x5bafa: plain resolver, 1 argument [&H]. */
	const uint64_t handle[1] = {(uintptr_t)&e};
	uintptr_t object = (uintptr_t)fx_call(SPN_RESOLVE, handle, 1);
	/* .text 0x64b80..0x64b9e: require entity, byte [E+0x30] == 4, not the local ped. */
	if (!object || (fx_read32(object + 0x30) & 0xffu) != 4u || object == fx_read64(SPN_LOCAL_PED)) return 0;
	/* .text 0x64ba3 -> 0x5e890: plain game removal, 1 argument [E], no result. */
	const uint64_t args[1] = {object};
	fx_call(SPN_REMOVE_OBJECT, args, 1);
	return 1;
}

__attribute__((noinline)) 
/* Remove roster members of `kind`, newest first; `only_one` stops after the first live one.
 * Keep the port's liveness confirmation: if removal did not take, do not lose the roster entry. */
static void delete_kind(int kind, int only_one, int* deleted, int* refused)
{
	for (int i = s_count - 1; i >= 0; --i) {
		Entry* entry = &s_roster[i];
		if (!kind_matches(entry, kind)) continue;
		if (!entry_alive(entry)) {
			drop(i);
			continue;
		}
		int attempted = 1;
		if (entry->kind == SPOONER_KIND_OBJECT) {
			attempted = spooner_effects_remove_object(entry->e);
		} else {
			uint64_t args[2] = {entry->e.slot[0], entry->e.slot[1]};
			fx_native(SPN_DELETE_ENTITY, args, 2, 0); /* existing animal path */
		}
		if (!attempted || entry_alive(entry)) {
			++*refused;
		} else {
			drop(i);
			++*deleted;
		}
		if (only_one) break;
	}
}

static void run_deletes(uint32_t pending)
{
	int deleted = 0, refused = 0;
	if (pending & PEND_EVERYTHING) {
		delete_kind(SPOONER_KIND_ANY, 0, &deleted, &refused);
	} else {
		if (pending & PEND_ALL_OBJECTS) delete_kind(SPOONER_KIND_OBJECT, 0, &deleted, &refused);
		else if (pending & PEND_LAST_OBJECT) delete_kind(SPOONER_KIND_OBJECT, 1, &deleted, &refused);
		if (pending & PEND_ANIMALS) delete_kind(SPOONER_KIND_ANIMAL, 0, &deleted, &refused);
	}
	publish();
	if (deleted && !refused) fx_sound_ok();
	else fx_sound_fail();
}

static void set_frozen(Entry* entry, int freeze)
{
	/* v0.6 .text 0x7b14 via 0x64a6c: _0x294E68AB82610485, 3 slots [H0,H1,freeze]. */
	uint64_t args[3] = {entry->e.slot[0], entry->e.slot[1], freeze ? 1u : 0u};
	fx_native(SPN_OBJECT_FREEZE, args, 3, 0);
	entry->frozen = (uint8_t)(freeze ? 1 : 0);
}

/* Settings > Freeze spawned objects (g_spoonerFreeze). The edge is kept per entry: `frozen` says what this
 * module last told the game about that object, so switching on freezes each object once, an object adopted
 * while the toggle is on is frozen on the next tick, and switching off undoes exactly the ones frozen here. */
static void apply_freeze(void)
{
	int on = g_spoonerFreeze != 0;
	for (int i = 0; i < s_count; ++i) {
		Entry* entry = &s_roster[i];
		if (on) {
			if (entry->kind == SPOONER_KIND_OBJECT && !entry->frozen) set_frozen(entry, 1);
		} else if (entry->frozen) {
			set_frozen(entry, 0);
		}
	}
}

static void delete_id(int32_t id)
{
	/* v0.6 p76 selects from a generated entity list (.text 0x6e35..0x6e58).
	 * This port reuses the proven type-4 removal path (0x86a4 -> 0x64b40) for a single
	 * owned object. Use a monotonic menu token instead of an index that can shift before the next tick. */
	for (int i = 0; i < s_count; ++i) {
		Entry* entry = &s_roster[i];
		if (entry->id != id || entry->kind != SPOONER_KIND_OBJECT) continue;
		if (!entry_alive(entry)) {
			drop(i);
			publish();
			break;
		}
		if (spooner_effects_remove_object(entry->e) && !entry_alive(entry)) {
			drop(i);
			publish();
			fx_sound_ok();
			return;
		}
		break;
	}
	fx_sound_fail();
}

void spooner_effects_tick(void)
{
	uint32_t pending = __atomic_exchange_n(&s_pending, 0u, __ATOMIC_SEQ_CST);
	if (pending) run_deletes(pending);
	int32_t id = __atomic_exchange_n(&s_remove_id, 0, __ATOMIC_SEQ_CST);
	if (id) delete_id(id);
	apply_freeze();
	/* One liveness probe per tick, round robin: an entity the game removed leaves within SPOONER_ROSTER_MAX ticks. */
	if (s_count > 0) {
		if (s_sweep >= s_count) s_sweep = 0;
		if (entry_alive(&s_roster[s_sweep])) {
			if (++s_sweep >= s_count) s_sweep = 0;
		} else {
			drop(s_sweep);
			publish();
		}
	}
}
