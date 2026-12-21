/* Self > "First person (on foot)", game side. See self_camera.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF disassembly (leonida06-menu.elf). The row's
 * toggle word is 0x153634 (row-metadata p49 row 3; the status bitmask reads it at 0x47837,
 * the worklist hint). Two v0.6 sites implement the effect:
 *   - the applier at .text 0x12b91..0x12c2b, gated on frame % 10 == 3 (0x12b76..0x12b7e),
 *     with the in-vehicle probe on frame % 3 == 0 (0x12ae0..0x12b67, result word 0x153630);
 *   - the exit path at .text 0x20702..0x20740, part of v0.6's config-sync reset (0x1627f4),
 *     which forces the camera back while that reset runs. The port has no config sync, so
 *     this file implements the applier only; a ped change re-converges through it (the mode
 *     is re-read every applier tick, and the off path restores without a sync).
 *
 * The v0.6 dispatcher is menu 0x5b9cf (edi = game image offset, rsi = args, edx = slots,
 * rcx = out); runtime addresses = image offset + 0x400000, the convention of
 * tools/game/native_handlers.tsv. Slots are the v0.6 ones.
 *
 * Per tick:
 *   0x12ae0  frame % 3 == 0: 0x6eeeb50 (tsv: GET_VEHICLE_PED_IS_IN) {ped, 0} 3 slots;
 *            nonzero result -> 0x153630 "in vehicle"
 *   0x12b76  frame % 10 == 3, else return
 *   0x12b91  toggle off: if the saved mode (0x119344) == 0 -> setter(0) (0x12c21); the
 *            saved word becomes -1 either way (0x12c2b). v0.6 only restores 0: when the
 *            player was already in first person when the row went on, the row leaves it on.
 *   0x12b9a  0x6f1d160 (hash 0x6BA55EF6A2A154F5) {} 0 slots, out 3 lanes; lane 0 & 1 is
 *            the first-person bit
 *   0x12bbb  saved word < 0 -> save the mode bit (0x119344 is -1 in .data).
 *            The port also tracks whether we actually issued the mode change.
 *   0x12bda  mode bit set -> nothing to do
 *   0x12bee  in vehicle -> nothing to do ("on foot" only)
 *   0x12bf0  0x6f1c8b0 (tsv: IS_GAMEPLAY_CAM_RENDERING) {} 0 slots, out; bit 0 must be set
 *   0x12c0e  0x6f189b0 (hash 0xF800DCFF50A3EC2B, "(BOOL p0)" in data/gta6_natives.json)
 *            {mode} 1 slot: the camera mode setter (v0.6 wrapper FUN_0016c219 @ 0x6c219)
 */
#include "self_camera.h"
#include "fx.h"
#include "self_menu.h"

/* ---- handlers (runtime = v0.6 image offset + 0x400000) ---- */
#define H_CAM_MODE_SET 0x6f189b0u  /* hash 0xF800DCFF50A3EC2B; v0.6 0x6c239; 1 slot {mode} */
#define H_CAM_MODE_GET 0x6f1d160u  /* hash 0x6BA55EF6A2A154F5; v0.6 0x12ba2; 0 slots, out */
#define H_CAM_RENDERING 0x6f1c8b0u /* tsv: IS_GAMEPLAY_CAM_RENDERING; v0.6 0x12bf0; 0 slots, out */
#define H_VEHICLE_PED_IS_IN 0x6eeeb50u /* tsv: GET_VEHICLE_PED_IS_IN(Entity, BOOL); v0.6 0x12b3a */

static uint32_t s_frame;
static int s_applied;
static int s_saved = -1;        /* v0.6 0x119344: the mode bit as found; -1 = restore already done */
static int s_inVehicle;    /* v0.6 0x153630: 1 = the player ped sits in a vehicle */

/* 0-slot read through the dispatcher; args stays a real buffer (fx_native may deref it). */
static uint64_t read0(uintptr_t handler)
{
	uint64_t args[1] = {0}, out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 0, out);
	return out[0];
}

static void cam_mode(uint64_t mode)
{
	uint64_t args[1] = {mode}, out[4] = {0, 0, 0, 0};
	fx_native(H_CAM_MODE_SET, args, 1, out);
}

/* {ped, a2} with n == 3, the FUN_0019a0df shape of the v0.6 wrappers. */
static uint64_t ped3(uintptr_t handler, FxEntity ped, uint64_t a2)
{
	uint64_t args[3] = {ped.slot[0], ped.slot[1], a2}, out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 3, out);
	return out[0];
}

void self_camera_tick(void)
{
	++s_frame;
	if (!g_selfFirstPerson && s_saved < 0) return;
	FxEntity ped;
	if (!fx_player(&ped)) return;

	/* Refresh on the first apply too: idle frames intentionally skip the vehicle probe. */
	if (s_frame % 3 == 0 || (s_saved < 0 && s_frame % 10 == 3))
		s_inVehicle = ped3(H_VEHICLE_PED_IS_IN, ped, 0) != 0;

	/* 0x12b76..0x12b7e: the applier phase. */
	if (s_frame % 10 != 3) return;

	if (!g_selfFirstPerson) {
		/* 0x12c18..0x12c2b: restore only a mode the row itself took over. */
		if (s_applied && s_saved == 0) cam_mode(0);
		s_applied = 0;
		s_saved = -1;
		return;
	}

	/* 0x12b9a..0x12bda: the mode bit, saved on the first observation. */
	int mode = (int)(read0(H_CAM_MODE_GET) & 1u);
	if (s_saved < 0) s_saved = mode;
	if (mode) return;

	/* 0x12bee..0x12c11: on foot, gameplay camera rendering -> engage first person. */
	if (s_inVehicle) return;
	if (!(read0(H_CAM_RENDERING) & 1u)) return;
	cam_mode(1);
	s_applied = 1;
}

#ifdef SELF_CAMERA_TEST
void self_camera_reset(void)
{
	s_frame = 0;
	s_saved = -1;
	s_applied = 0;
	s_inVehicle = 0;
}
#endif
