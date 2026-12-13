/* Weapon > Fun guns, tweede laag. Zie weapon_funguns2.h.
 *
 * EVIDENCE: leonida06-menu.elf .text 0x39432..0x3b54d, 0x1974e, 0x4952b, 0x96341; rodata gelezen
 * uit de ELF. Handler-runtime = v0.6-adres + 0x400000 (tools/v06_port.py BIAS). */
#include "weapon_funguns2.h"

#define H_AIM_ROW 0x703ee80u   /* v0.6 0x3a9eb; 4 slots {h0,h1,u16 0xfc440[i],(s8)0x158a34[i]}, via 0x5b9cf */
#define H_AIM_DEFAULT 0x707df70u /* v0.6 0x9635e; 2 slots {0,0}, via 0x9cbe9 */
#define H_AIM_ROW_B 0x71902f0u /* v0.6 0x3aa9f; zelfde lus als H_AIM_ROW, gekozen door r13==0 */
#define H_AIM_STATE 0x70374d0u /* v0.6 0x3962b; via 0x689ee, 2 slots (zelfde als weapon_funguns.c) */
#define H_VEHICLE 0x6eeeb50u   /* v0.6 0x197a5; 3 slots */
#define H_SPAWN_DONE2 0x6fadd30u /* v0.6 0x3a54f; 2 slots */
#define H_KILL 0x6f5e690u      /* v0.6 0x3b498; 7 slots */

#define FN_PED_PREPARE 0x2ec0430u /* v0.6 0x3a033 direct (rdi=model,esi=0) -> rax+edx */
#define FN_PED_START 0x1d07e80u   /* v0.6 0x3a076 direct (rdi=&handle,esi=0,rdx=0x159210) + stapelstaart */
#define FN_PED_RELEASE 0x2eee7d0u /* v0.6 0x3a0ac direct (rdi=&handle) */

#define K_RANGE2 3600.0f  /* 0xd3a78 */
#define K_RAD 32.0f       /* 0xd3a74 */
#define K_EIGHT_F 8.0f    /* 0xd369c */
#define K_RELEASE_LEN 300.0f /* 0xd39c8 */
#define K_MAXSPEED 45.0f  /* 0xd3818 */
#define K_EPS 0.01f       /* 0xd3858 */

static const uint32_t kFieldPick[5] = {133581651u, 58708102u, 67372976u, 132931842u, 66594430u}; /* 0xfc3d0 */
static const uint16_t kAimTab[2] = {0xd6, 0x21}; /* 0xfc440 */

static const char* const kBlock2[13] = {
	"hit-tak: handle-nul-test 0x5bae8 (aangenomen out[0]|out[1]); opslag 0x141204.. en 0x1410e0 is menu-state",
	"opzoeken 0x6af25 (entity-record) en aim-origin 0x67d8f niet getranscribeerd; voorwaarde/gating wel",
	"pool-walker 0x5b322/0x6c24c niet getranscribeerd; bereik-/duplicaat-/kiesregel wel",
	"",
	"0x1d07e80 leest 0x40 byte nulstaart; fx_call_tail60 geeft 0x60 (superset, niet bewezen gelijk); tick-koppeling ontbreekt",
	"0x5ebd4 ray en 0x5c6b0 niet gelezen; tweede rij-lus 0x3aa72 (0x6d902f0/0x6c3ee80, tijdvenster 30) deels",
	"",
	"",
	"alleen 0x4952b/0x49534-masker; padblok-adres r12 niet gemapt",
	"gate-woorden 0x158920/24 zetten door niet-geporte event-hook",
	"",
	"0x6e906/0x6e954 positie/explosie-helpers niet getranscribeerd",
	"",
};

const char* funguns2_blocker(int row) { return row >= 0 && row < 13 ? kBlock2[row] : ""; }

int funguns2_hit_gate(uint32_t now, uint32_t last) { return (uint32_t)(now - last) >= 13u; }

int funguns2_ped_on_foot(FxEntity ped)
{
	uint64_t a[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_VEHICLE, a, 3, out);
	return (out[0] | out[1]) == 0;
}

int funguns2_held(int feature_on, int menu_open, uint32_t buttons, uint32_t menu_word)
{
	if (!feature_on) return 0;
	if (menu_open || menu_word) return 0;
	return (int)((buttons >> 9) & 1u);
}
int funguns2_pressed(int prev_held, int held) { return !prev_held && held; }
uint64_t funguns2_keep_target(uint64_t stored, uint64_t resolved) { return stored && resolved == stored ? stored : 0; }

int funguns2_hold_velocity(FunGunsVec o, FunGunsVec d, float dist, FunGunsVec e, FunGunsVec* out)
{
	float px = __builtin_fmaf(dist, d.x, o.x), py = __builtin_fmaf(dist, d.y, o.y), pz = __builtin_fmaf(dist, d.z, o.z);
	float vx = (px - e.x) * K_EIGHT_F, vy = (py - e.y) * K_EIGHT_F, vz = (pz - e.z) * K_EIGHT_F;
	float s = __builtin_fmaf(vz, vz, __builtin_fmaf(vy, vy, vx * vx));
	float len = __builtin_sqrtf(s);
	if (len > K_RELEASE_LEN) return 0;
	if (len > K_MAXSPEED) {
		float k = K_MAXSPEED / len;
		vx *= k; vy *= k; vz *= k;
	}
	out->x = vx; out->y = vy; out->z = vz;
	return 1;
}

int funguns2_hold_skip(uint32_t buttons, uint32_t menu_word, int w)
{
	if (!((buttons >> 8) & 1u) && menu_word == 0) return 1;
	if (w && menu_word == 0) return 1;
	return 0;
}

int funguns2_field_in_range(int16_t gx, float fx, int16_t gy, float fy, float cx, float cy)
{
	float x = __builtin_fmaf(K_RAD, (float)gx, fx) - cx, y = __builtin_fmaf(K_RAD, (float)gy, fy) - cy;
	float d2 = __builtin_fmaf(x, x, y * y);
	return !(d2 > K_RANGE2);
}

int funguns2_field_add(uint32_t* list, uint32_t* count, uint32_t id)
{
	uint32_t n = *count;
	for (uint32_t i = 0; i < n; ++i)
		if (list[i] == id) return 0;
	if (n >= 48u) return 0;
	list[n] = id;
	*count = n + 1;
	return 1;
}

uint32_t funguns2_field_pick(uint32_t counter) { return kFieldPick[counter % 5u]; }

int funguns2_choice(int w) { return w > 0 && w <= 9 ? w : 0; }

int funguns2_spawn_wait(uint32_t* counter, int done)
{
	if (done) return 1;
	*counter += 1;
	return *counter >= 0x12du ? -1 : 0;
}

int funguns2_spawn_create(uint64_t model, uint64_t handle[2], void* scratch)
{
	uint64_t a[2] = {model, 0};
	FxPair r = fx_call_pair(FN_PED_PREPARE, a, 2);
	handle[0] = r.rax;
	handle[1] = r.rdx & 0xffffffffu;
	if ((uint32_t)r.rax == 0) return 0;
	uint64_t b[3] = {(uint64_t)(uintptr_t)handle, 0, (uint64_t)(uintptr_t)scratch};
	(void)fx_call_tail60(FN_PED_START, b, 3);
	return 1;
}

void funguns2_spawn_release(uint64_t handle[2])
{
	uint64_t a[1] = {(uint64_t)(uintptr_t)handle};
	(void)fx_call(FN_PED_RELEASE, a, 1);
}

int funguns2_aim_changed(int have, int state, uint64_t stored[2], const uint64_t cur[2])
{
	if (have) {
		if (state == 0) { stored[0] = cur[0]; stored[1] = cur[1]; return 1; }
		if (stored[0] == cur[0] && stored[1] == cur[1]) return 0;
		return 2; /* 0x3a993: oude stored toepassen, daarna nieuw (0x3aba4 pad niet gelezen) */
	}
	return state ? 2 : 3;
}

void funguns2_aim_apply(const uint64_t h[2], const int8_t sb[2])
{
	for (int i = 0; i < 2; ++i) {
		uint64_t a[4] = {h[0], h[1], kAimTab[i], (uint64_t)(int64_t)sb[i]}, out[4] = {0, 0, 0, 0};
		fx_native(H_AIM_ROW, a, 4, out);
	}
}

void funguns2_aim_default(void)
{
	uint64_t a[2] = {0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_AIM_DEFAULT, a, 2, out);
}

int funguns2_aim_rows(uint32_t flags) { return (flags & 0x3cu) == 0 ? 3 : 2; }

float funguns2_hold_update(float dist, uint32_t b, int type, int on)
{
	return on ? funguns_hold_distance(dist, b, type) : dist;
}

uint32_t funguns2_pad_suppress(uint32_t mask, int target_set, int w1591a4, uint32_t flags40, uint32_t menu_word, uint32_t esi)
{
	if (target_set && w1591a4 && (flags40 & 0x200u) && (menu_word | esi) == 0) mask &= 0xfffff3ffu;
	return mask;
}

int funguns2_melee_gate(int a, int b) { return a != 0 || b != 0; }

int funguns2_melee_button(uint32_t buttons, uint32_t menu_word)
{
	if ((buttons & 0x8000u) && !(buttons & 2u)) return menu_word == 0;
	return 0;
}
int funguns2_melee_rising(int prev, int now) { return prev == 0 && now; }
void funguns2_melee_dir(FunGunsVec* d) { d->x = 0.0f; d->y = 1.0f; d->z = 0.0f; }

void funguns2_damage_dir(float ax, float ay, float bx, float by, float out[2])
{
	float dx = ax - bx, dy = ay - by;
	float len = __builtin_sqrtf(__builtin_fmaf(dx, dx, dy * dy)) + K_EPS;
	out[0] = dx / len;
	out[1] = dy / len;
}

int funguns2_kill_gate(int w, int menu_set) { return w != 0 && !menu_set; }

void funguns2_kill(FxEntity t, FxEntity o) { funguns_kill_call(t, o); }
