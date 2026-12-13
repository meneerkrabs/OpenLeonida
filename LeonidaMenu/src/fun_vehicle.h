#ifndef LEONIDA_FUN_VEHICLE_H
#define LEONIDA_FUN_VEHICLE_H
/* Vehicle > Extras page (v0.6 p81), ten rows transcribed from the v0.6 menu ELF
 * (leonida06-menu.elf). Shared building block: FUN_0019b4ad (elf 0x9b4ad), the
 * vehicle-matrix helper that reads the right/forward/up columns at object
 * +0x40/+0x50/+0x60, and FUN_0019ca05 (elf 0x9ca05), the rotation helper.
 *
 * All game access goes through fx.h. Native handler constants are runtime
 * addresses (v0.6 dispatcher constant + 0x400000); tools/v06_port.py --verify
 * checks every annotated define against the ELF. Rows and their v0.6 gates:
 *   Drift mode              menu toggle 0x182494, grip cells 0x11938c/0x119390
 *   Car weapons (hold R3)   choice 0x1824c8, R3 pad bit 0x4, cadence 0x422a4
 *   Hydraulics (L1 + stick) toggle 0x1824c4, L1 bit 0x400, stick bytes
 *                           0x1180a8/0x1180a9 (site 0x423bf)
 *   Collision bomb          toggle 0x1824c0, sites 0x43a0f/0x43c0c
 *   Trick (X runs it)       choice 0x184188 0..6 + action 58/513, impulse table
 *                           0x101ee0 (7 x 20 bytes), site 0x3ee63
 *   Auto-drive (driver)     toggle 0x1824dc, state 0x184450, site 0x426e3
 *   R1 stunt (hold R1)      choice 0x1824d8 0..4, R1 bit 0x800, site 0x4246e
 *   Spin                    toggle 0x1824d4, site 0x42574
 *   Carry nearest car       choice 0x1824d0 0..3, state 0x184480, candidate
 *                           0x184488, detach 0x4297d / attach 0x44c29
 *   Last car: come to me    action 58/534, driver check 0x4574d, task 0x453fd
 */
#include <stdint.h>

/* Once per script tick. buttons = g_padButtons of the pad hook (same bit
 * layout as the v0.6 pad word: R3 0x4, L1 0x400, R1 0x800). stick_x/stick_y
 * are the raw 0..255 axis bytes the v0.6 pad hook keeps at 0x1180a8/0x1180a9;
 * the port has no axis plumbing yet, so the caller passes 128, 128 (centre). */
void fun_vehicle_tick(uint32_t buttons, uint8_t stick_x, uint8_t stick_y);

/* Claims action 58 arg 513 (Trick) and action 58 arg 534 (Last car: come to
 * me) on the Extras page. Returns 1 when claimed, 0 otherwise. */
int fun_vehicle_action(int32_t page, uint8_t action, int32_t arg);

/* Waypoint seam for Auto-drive: the v0.6 menu copies the map waypoint into
 * 0x184470..0x18447f. The port has no map readout yet, so the host (or a test)
 * feeds the target here. */
void fun_vehicle_set_waypoint(float x, float y, float z);

/* Initialization/test reset. */
void fun_vehicle_reset(void);

/* 1 when the car-weapons cadence (v0.6 site 0x422a4) says "fire on this tick".
 * Always compiled: it is the honest status of the cadence-only row. */
int fun_vehicle_car_weapons_due(void);

#ifdef FUN_VEHICLE_TEST
/* Host-test inspection of the v0.6 menu cells this module owns:
 * grip 0/1 are 0x11938c/0x119390 (the stored 60/40 override), 2/3 the saved
 * originals 0x184444/0x184448, 4 the dirty byte 0x184440. */
int fun_vehicle_grip(int which);
#endif
#endif
