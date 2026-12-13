/* kWeaponBullets (4 rows) and Paint (4 rows), game side. See bullets_paint.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF (leonida06-menu.elf): explosion table .text 0x20a55..0x20f24,
 * per-frame weapon block 0x97c57..0x97cfb (Fire ammo) and 0x984b9..0x98916 (Bullet type), helpers 0x9d113,
 * 0x9d17a, 0x9cf1d, 0x65cc8, 0x5c049, 0x6b1a8, 0x5bfc3, and the page-41 replace step 0x14141..0x141a8.
 * Dispatcher wrappers = menu 0x5b9cf / 0x5c160 / 0x9cbe9 (edi = image offset, rsi = args, edx = slots);
 * runtime handler = image offset + 0x400000. Plain game calls and raw reads carry no bias.
 *
 * v0.6 menu words: 0x184a20 No explosion effects, 0x184a24 No explosion camera shake, 0x182550 Fire ammo,
 * 0x182554 Bullet type. State words 0x184a28..0x184a35 live in BpExpl. */
#include "bullets_paint.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_IGNITE 0x6f54400u      /* v0.6 0x97ca2: 0x6b54400, 5 slots {entity(2), 1.0f, 0, 0} */
#define H_EXPLOSION 0x6f54b00u   /* v0.6 0x9d1bb: 0x6b54b00 ADD_OWNED_EXPLOSION, 9 slots via 0x9d17a */
#define H_PROJECTILE 0x6fc89d0u  /* v0.6 0x9cf88: 0x6bc89d0, 12 slots via 0x9cf1d */
#define H_ITEM_REMOVE 0x71a0790u /* v0.6 0x14182: 0x6da0790, 3 slots {veh(2), token} */
#define H_ITEM_ADD 0x7193a60u    /* v0.6 0x141a3: 0x6d93a60, 3 slots {veh(2), token} */
#define H_SPECIAL_ENT 0x707c390u /* v0.6 0x6b253: 0x6c7c390, 0 slots, out = entity handle */
/* ---- plain game functions / memory (no bias) ---- */
#define G_ENTITY_TO_OBJ 0xaccc70u /* v0.6 site 0x5baf5: Entity -> object (FUN_0015bae8) */
#define G_ASSET_LOOKUP 0x1ed7be0u /* v0.6 0x9851f: edi = asset hash, rax = entry or 0 */
#define G_VEH_DATA 0xa9cb50u      /* v0.6 0x13cb2/0x14733: edi = [obj+0x9c], rax = vehicle data */
#define G_TYPE2_OK 0x422430u      /* v0.6 0x65d08 */
#define G_TYPE3_OK_A 0x4226d0u    /* v0.6 0x5c065 */
#define G_TYPE3_OK_B 0x897140u    /* v0.6 0x5c09c */
#define G_PED_FLAGS 0x73a3c0u     /* v0.6 0x5bfd6 */
#define G_TBL_PTR 0xdb455f0ull    /* v0.6 0x20a55: explosion table pointer */
#define G_TBL_CNT 0xdb455f8ull    /* v0.6 0x20a5d: u16 entry count */
#define G_TBL_DUMMY 0xdb45650u    /* v0.6 0x20add: the dummy entry used past the last one */

#define K_ENT_STRIDE 0xc0u        /* 0x20ee8 addl $0xc0 */
#define K_TBL_MAX 127u            /* 0x20b56: count - 0x80 as u16 >= 0xff81 */
#define K_IGNITE_SCALE 0x3f800000u /* 0x97c92 movq $0x3f800000 */
#define K_FIRE_DIST2 25.0f        /* 0xd36f4: more than 5 m */
#define K_BULLET_DIST2 100.0f     /* 0xd3a7c: more than 10 m (types 1, 2) */
#define K_BULLET_DAMAGE 30u       /* 0x98545 pushq $0x1e */
#define K_FLAGS_FIELD 0x15c8u /* 0x5c030 */

const uint8_t kBpExplField[2] = {0xac, 0x70};  /* .rodata 0x1024d9 */
const uint32_t kBpBulletAsset[6] = {0x0u, 0x1fef3cbdu, 0x7115d13au, 0xcecd88abu, 0xf591e1d5u, 0x9c7767feu}; /* .rodata 0x102330 */
const uint8_t kBpPedFlagBits[3] = {0x8a, 0x8f, 0x9a};   /* .rodata 0xfce40 */
const uint64_t kBpProtectedModel[2] = {0xfbf1dae41545b75dull, 0x6b13b6b43f959856ull}; /* 0x6b231 / 0x6b240 */
const uint32_t kBpNoRemove[10] = {0xd418625eu, 0x9bbfb64cu, 0x7570e9f7u, 0x0ab3d718u, 0x87c4912bu,
                                  0x00137dc6u, 0xd318b641u, 0xbf7dcc43u, 0x278dd8a3u, 0x075ae741u}; /* .rodata 0xfc130 */

/* v0.6 category table rows .rodata 0xfa250 + 8 * arg; names at 0x105830 + name_off. */
static const BpCat kCat[4] = {
	{0x805d8f10u, 0x3f3, 3, 8, "Livery"},      /* arg 84: kind 8 here, the open kVehCat[84] has 0 */
	{0x1b060a0cu, 0x576, 3, 10, "Paint type"}, /* arg 114 */
	{0x45080836u, 0x581, 3, 10, "Respray"},    /* arg 115 */
	{0xd2d6addcu, 0x589, 3, 10, "Body trim"},  /* arg 116 */
};
static const int kCatArg[4] = {84, 114, 115, 116};

static const char* const kBlocker[BP_ROWS] = {
	"",                                                                            /* No explosion effects */
	"",                                                                            /* No explosion camera shake */
	"",                                                                            /* Fire ammo: needs a GmFrame (gm_frame_build) and the shot window */
	"",                                                                            /* Bullet type */
	"page-41 list/select UI and undo list 0x6d40c (pad.c, scan.c) not ported",     /* Paint types */
	"page-41 list/select UI and undo list 0x6d40c (pad.c, scan.c) not ported",     /* Respray */
	"page-41 list/select UI and undo list 0x6d40c (pad.c, scan.c) not ported",     /* Wraps & liveries */
	"page-41 list/select UI and undo list 0x6d40c (pad.c, scan.c) not ported",     /* Body trim */
};
const char* bp_blocker(int row) { return row >= 0 && row < BP_ROWS ? kBlocker[row] : ""; }
int bp_row_count(void) { return BP_ROWS; }

static int ptr_ok(uint64_t p) { return p >= 0x10000u && p < 0x800000000000ull && !(p & 7u); } /* 0x641b4 shape */

static uintptr_t obj_of(FxEntity e) /* FUN_0015bae8 */
{
	if (!fx_valid(e)) return 0;
	const uint64_t arg[1] = {(uint64_t)(uintptr_t)&e};
	return (uintptr_t)fx_call(G_ENTITY_TO_OBJ, arg, 1);
}

/* ---- rows 0, 1 ---- */
int bp_expl_tick(BpExpl* s, int fx_word, int shake_word)
{
	const int want[2] = {fx_word != 0, shake_word != 0};
	const uint64_t tbl = fx_read64(G_TBL_PTR);
	const uint32_t cnt = fx_read32(G_TBL_CNT) & 0xffffu;
	if (!(want[0] | want[1] | s->prev[0] | s->prev[1])) return 0;          /* 0x20aad */
	int run = 0;
	if (s->prev[0] | s->prev[1]) {                                          /* 0x20ab7 */
		int reset = 0;
		if (tbl != s->base || cnt != s->count) reset = 1;                   /* 0x20ac8..0x20ad4: table reloaded */
		else if (s->prev[0]) {                                              /* 0x20ad6: field still zero? */
			const uintptr_t e = cnt ? (uintptr_t)tbl : G_TBL_DUMMY;
			if (fx_read32(e + kBpExplField[0]) != 0) reset = 1; else run = 1;
		} else run = want[0] | want[1];                                     /* 0x20b1c */
		if (reset) s->prev[0] = s->prev[1] = 0;                             /* 0x20af3: andw $0 */
	}
	if (!run) {                                                             /* 0x20b31..0x20b61 */
		if (!ptr_ok(tbl) || cnt < 1 || cnt > K_TBL_MAX) return 0;
		s->base = tbl; s->count = cnt;                                      /* 0x20e45 */
	}
	int n = 0;
	for (int flag = 0; flag < 2; ++flag) {                                  /* 0x20e71 */
		if (want[flag] == s->prev[flag]) continue;                          /* 0x20e8b */
		for (uint32_t i = 0; i <= s->count; ++i) {                          /* 0x20eb5: ja exit, i == count is the dummy */
			const uintptr_t a = (i < s->count ? (uintptr_t)s->base + i * K_ENT_STRIDE : G_TBL_DUMMY) + kBpExplField[flag];
			if (want[flag]) { s->bk[flag][i] = fx_read32(a); fx_write32(a, 0); }
			else fx_write32(a, s->bk[flag][i]);
			++n;
		}
		s->prev[flag] = (uint8_t)want[flag];                                /* 0x20f01 */
	}
	return n;
}

/* ---- row 2 ---- */
static int ped_flags(uintptr_t obj) /* .text 0x5bfc3: three bits in the data block, result 1 or 2 */
{
	uint64_t p = 0;
	if (obj) { const uint64_t a[1] = {fx_read32(obj + 0x9c)}; p = fx_call(G_PED_FLAGS, a, 1); }
	if (!ptr_ok(p)) return 0;
	for (int i = 0; i < 3; ++i) {
		const uint32_t b = kBpPedFlagBits[i];
		if (!((fx_read32((uintptr_t)p + K_FLAGS_FIELD + (b >> 5) * 4u) >> (b & 31u)) & 1u)) return 0;
	}
	return (fx_read32((uintptr_t)p + K_FLAGS_FIELD) & 0x80u) ? 2 : 1;
}

int bp_obj_ok(uintptr_t obj) /* 0x65cc8 (type 2) / 0x5c049 (type 3); other types: no test */
{
	if (!obj) return 0;
	const uint8_t type = (uint8_t)fx_read32(obj + 0x30);
	const uint64_t id[1] = {fx_read32(obj + 0x9c)};
	if (type == 2) return ptr_ok(fx_read64(obj + 0x38)) && fx_call(G_TYPE2_OK, id, 1) != 0;
	if (type == 3) return fx_call(G_TYPE3_OK_A, id, 1) != 0 && ptr_ok(fx_read64(obj + 0x38)) && fx_call(G_TYPE3_OK_B, id, 1) != 0;
	return 0;
}

int bp_obj_excluded(uintptr_t obj, FxEntity ped) /* .text 0x6b1a8: 1 = protected */
{
	if (!obj) return 1;
	const uint64_t model = fx_read64(obj + 0x20);
	const uint64_t hash = ptr_ok(model) ? fx_read64((uintptr_t)model + 0x60) : 0;
	if (obj == obj_of(ped)) return 1;
	if (ped_flags(obj)) return 1;
	if (hash == kBpProtectedModel[0] || hash == kBpProtectedModel[1]) return 1;
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_SPECIAL_ENT, 0, 0, out);
	return obj == obj_of((FxEntity){{out[0], out[1]}});
}

int bp_target_valid(uintptr_t obj, FxEntity ped) /* FUN_0019d113 */
{
	const uint8_t type = (uint8_t)fx_read32(obj + 0x30);
	if ((type == 2 || type == 3) && !bp_obj_ok(obj)) return 0;
	if ((fx_read32(obj + 0xe8) & 0x380000u) == 0x180000u) return 0;
	if (type == 3) return !bp_obj_excluded(obj, ped);
	return 1;
}

uintptr_t bp_hit_object(const GmFrame* f, FxEntity hit, uintptr_t* raw) /* 0x96d14..0x96d68 */
{
	const uintptr_t o = f->have_hit ? obj_of(hit) : 0;
	if (raw) *raw = o;
	return (o == f->veh_obj || o == f->ped_obj) ? 0 : o;
}

int bp_fire_ammo_entity(const GmFrame* f, FxEntity hit, int window, int word)
{
	uintptr_t raw;
	if (!window || !word || !bp_hit_object(f, hit, &raw) || !bp_target_valid(raw, f->ped)) return 0; /* 0x97c57..0x97c79 */
	const uint64_t a[5] = {hit.slot[0], hit.slot[1], K_IGNITE_SCALE, 0, 0};
	fx_native(H_IGNITE, a, 5, 0);
	return 1;
}

int bp_fire_ammo_ground(const GmFrame* f, FxEntity hit, int window, int word)
{
	uintptr_t raw;
	const uintptr_t o = bp_hit_object(f, hit, &raw);
	if (!window || !word || !f->have_hit || !(f->dist2 > K_FIRE_DIST2)) return 0;   /* 0x97cac..0x97ccf */
	if (o && !bp_target_valid(raw, f->ped)) return 0;                               /* 0x97cd1..0x97ce6 */
	const uint64_t a[9] = {f->ped.slot[0], f->ped.slot[1], fx_xy(f->hit.x, f->hit.y), fx_float(f->hit.z),
	                       2u, K_IGNITE_SCALE, 1u, 0u, 0u};                          /* 0x9d17a: type 2, damage 1.0, audible */
	fx_native(H_EXPLOSION, a, 9, 0);
	return 1;
}

/* ---- row 3 ---- */
int bp_bullet_type(const GmFrame* f, int window, int type)
{
	if (!window || type <= 0 || type > 5) return 0;                              /* 0x984b9..0x984e2 */
	if (type <= 2 && (f->veh_obj || !(f->dist2 > K_BULLET_DIST2))) return 0;     /* 0x984f2..0x9850f */
	const uint32_t asset = kBpBulletAsset[type];
	const uint64_t l[1] = {asset};
	if (!fx_call(G_ASSET_LOOKUP, l, 1)) { fx_sound_fail(); return -1; }          /* 0x98528 -> 0x988cb: tone 6 */
	const uint64_t a[12] = {fx_xy(f->muzzle.x, f->muzzle.y), fx_float(f->muzzle.z), fx_xy(f->end.x, f->end.y),
	                        fx_float(f->end.z), K_BULLET_DAMAGE, 1, asset, f->ped.slot[0], f->ped.slot[1], 1,
	                        0xbf800000u, 1};                                      /* 0x9cf1d */
	fx_native(H_PROJECTILE, a, 12, 0);
	return 1;
}

/* ---- rows 4..7 ---- */
const BpCat* bp_paint_cat(int arg)
{
	for (int i = 0; i < 4; ++i) if (kCatArg[i] == arg) return &kCat[i];
	return 0;
}

int bp_paint_row_arg(int row)
{
	static const int arg[4] = {114, 115, 84, 116}; /* BP_ROW_PAINT_TYPES, RESPRAY, WRAPS, BODY_TRIM */
	return row >= BP_ROW_PAINT_TYPES && row <= BP_ROW_BODY_TRIM ? arg[row - BP_ROW_PAINT_TYPES] : -1;
}

int bp_paint_removable(int arg)
{
	const BpCat* c = bp_paint_cat(arg);
	if (!c || c->group == 0 || (c->kind & 7u)) return 0;                         /* 0x14378..0x14384 */
	for (int i = 0; i < 10; ++i) if (kBpNoRemove[i] == c->hash) return 0;       /* 0x1438f..0x14399 */
	return 1;
}

int bp_paint_undo_recorded(int arg) { return arg >= 0 && arg <= 0x6e; }          /* 0x1414a: cmpl $0x6e; ja */

uint32_t bp_paint_token(uintptr_t data, uint32_t hash) /* 0x13fb5..0x14008: the last matching entry wins */
{
	const uint64_t list = fx_read64(data + 0x308);
	const uint32_t n = fx_read32(data + 0x304);
	uint32_t token = 0;
	if (!list || n > 0x3ff) return 0;
	for (uint32_t i = 0; i < n; ++i) {
		const uint64_t ent = fx_read64((uintptr_t)list + i * 8u);
		if (!ent) continue;
		const uint64_t cat = fx_read64((uintptr_t)ent + 0x10);
		if ((cat ? fx_read32((uintptr_t)cat + 0xc) : 0u) == hash) token = fx_read32((uintptr_t)ent + 0x1c);
	}
	return token;
}

int bp_paint_apply(FxEntity veh, int arg, uint32_t want)
{
	const BpCat* c = bp_paint_cat(arg);
	const uintptr_t obj = obj_of(veh);
	if (!c || !obj) return -1;
	const uint64_t id[1] = {fx_read32(obj + 0x9c)};
	const uintptr_t data = (uintptr_t)fx_call(G_VEH_DATA, id, 1);
	if (!data) return -1;                                                        /* 0x13cc5 */
	const uint32_t cur = bp_paint_token(data, c->hash);
	if (cur == want) return 0;                                                   /* 0x14141 */
	int n = 0;
	if (cur) {
		const uint64_t r[3] = {veh.slot[0], veh.slot[1], cur};
		fx_native(H_ITEM_REMOVE, r, 3, 0); ++n;                                  /* 0x14182 */
	}
	const uint64_t a[3] = {veh.slot[0], veh.slot[1], want};
	fx_native(H_ITEM_ADD, a, 3, 0); ++n;                                         /* 0x141a3 */
	return n;
}
