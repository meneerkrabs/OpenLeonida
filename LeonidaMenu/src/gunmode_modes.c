/* Coordinator of the Gun modes page, batch 7. See gunmode_modes.h.
 *
 * EVIDENCE. leonida06-menu.elf, FUN_00195f54 .text 0x95f54..0x98a1e (decompile: functions/0x195f54.c).
 *
 * The dispatcher of the choice word 0x18255c ("Gun mode"):
 *   0x960b1  eax = [0x18255c], kept in [rbp-0x1e0] (r14d later): the raw choice
 *   0x966d3..0x9670a  the fire gate dl, evaluated for every tick the block runs:
 *            shotFlag (IS_SHOOTING and 8 frames since the last recorded shot, 0x1825f0) OR choice != 0 and
 *            fire = trigger edge, or (choice not 9 Duplicate and not 12 Tether) trigger held and (frame - 0x182628) >= 8
 *   0x97c0e..0x97c45  r12d (the effective choice) = choice when the gate fired, else 0; 0x182628 = frame when it
 *            fired, else unchanged
 *   0x97ebd..0x98b57  the switch on r12d: 1 Delete, 2 Force, 3 Revive, 4 Repair, 5 Info, 7 Paint, 8 Open doors,
 *            9 Duplicate (the compare chain jumps; 6 Grapple and 12 Tether sit at 0x98443 and 0x98b87 behind it)
 *   0x98b58  10 Objects -> gunmode_props.c
 *   0x984b9  the tail shared by every choice: Bullet type (0x182554) and Airstrike (0x182558) run behind the switch
 *   cleanup when switched off: the effective choice is 0 on every tick without a fire, so a choice only acts on
 *   the tick of the trigger; its state words (0x1825a4 grapple counter, 0x1825ac tether state, 0x1825bc pending
 *   prop, 0x182690..0x18270f magnet ring) are cleared at 0x965df..0x96620 and 0x96634..0x96669 as soon as the
 *   choice is not theirs. Only the pending prop word is ported (gunmode_props.c).
 *
 * What the port has: the fire gate (gunmode_aim.c), Objects with its prop table and the thrown prop's velocity,
 * Tenfold, Guided rocket and Triggerbot (gunmode_bullets.c). What it does not have, per choice:
 *   1 Delete       the delete of a live entity (game 0x20748c0 for objects is in spooner_effects.c, but the ped and
 *                  vehicle branches use natives 0x6dab1d0 / 0x6d97c60 through FUN_00169ff0 whose slot shapes
 *                  were not read yet)
 *   2 Force        FUN_0016b112 (6b112: an 8-slot native 0x6b55d00) plus FUN_0016c56f: the impulse and the target
 *                  guards of FUN_0016e7a5 need the vehicle-door table at .rodata 0xf1e30
 *   3 Revive       the 7-slot native 0x6b5e690 and 4-slot 0x6d35e20 are in bodyguard_effects.c; the filter-1 target
 *                  search is in gunmode_aim.c, what is missing is the proof that state byte > 4 means downed
 *   4 Repair       native 0x6d95430 (2 slots) on a living vehicle: simple, but untested on the console
 *   5 Info         the text overlay FUN_0015c22d / FUN_0014c039: no text sink in this port
 *   6 Grapple      native 0x6c374d0 / 0x6b5d3f0 plus the 8-entry ring at 0x182690
 *   7 Paint        FUN_0015ba9e / 0x6da3c20 and the paint tables .rodata 0xf1e30..0xf32a0
 *   8 Open doors   native 0x6da3c20 {entity, 1}
 *   9 Duplicate    FUN_0016a033 (the vehicle creator) is missing in this port
 *  11 Magnet       the ring at 0x182690 and FUN_0016c56f; 40 m (1600) radius
 *  12 Tether       the anchor at 0x182670 and the rope ring 0x182680
 *  13 Speed (aim)  the vehicle speed text through FUN_0015c22d: no text sink
 *
 * Deviations from v0.6, all listed:
 *   - one hook per place of the block instead of one function: gunmode_aim.c calls them in the v0.6 order
 *   - the frame counter is the caller's (g_frame on the console); v0.6 reads 0x11a348 */
#include "gunmode_modes.h"
#include "gunmode_bullets.h"
#include "gunmode_props.h"
#include "patches_menu.h"
#include "spooner_spawn.h"
#include "weapon_menu.h"

int gunmode_modes_supported(int32_t mode)
{
	return mode == GUNMODE_MODE_OFF || mode == GUNMODE_MODE_OBJECTS;
}

/* The OR gate at .text 0x95f54..0x95fbe covers the rows and state words 0x182550..0x18258f (Gun mode included, any
 * choice), 0x182598..0x1825ac, 0x1825c4 and 0x1825f8. gunmode_aim.c ORs the Gun mode choice itself; the words of
 * this port's other effects are the three bullet rows and the rocket counter. */
static int active(void)
{
	return gunmode_bullets_active();
}

static void early(const GunmodeAimFrame* f)
{
	gunmode_props_tick(f->frame, f->gunMode, f->pos, f->dir, g_patchesFps != 0);
	gunmode_bullets_early(f);
}

static void run(const GunmodeAimFrame* f)
{
	if (f->fire && f->mode == GUNMODE_MODE_OBJECTS) {
		if (!gunmode_props_throw(f->frame, f->aimStart, f->dir)) fx_sound_fail(); /* 0x98d31: FUN_0015c645(6) */
	}
	gunmode_bullets_launch(f); /* 0x988d3: behind the switch, shots only */
}

void gunmode_modes_install(void)
{
	static const GunmodeAimExtra hooks = {active, early, gunmode_bullets_mid, gunmode_bullets_shot, run};
	gunmode_aim_set_extra(&hooks);
}

void gunmode_modes_uninstall(void)
{
	gunmode_aim_set_extra(0);
}
