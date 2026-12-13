#ifndef LEONIDA_SELF_CAMERA_H
#define LEONIDA_SELF_CAMERA_H

/* Self Menu > "First person (on foot)" (v0.6 p49 row 3, the toggle word 0x153634 that the
 * port publishes as g_selfFirstPerson). Transcribed from the v0.6 menu-ELF: the applier at
 * .text 0x12b91..0x12c2b (runs on fun_frame % 10 == 3, vehicle probe on % 3 == 0) plus the
 * saved-mode word 0x119344. See self_camera.c for the call list and the exit-path note. */

/* Once per script tick, after self_effects_tick(). Safe without a player ped. */
void self_camera_tick(void);

#ifdef SELF_CAMERA_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_camera_reset(void);
#endif
#endif
