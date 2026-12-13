#ifndef LEONIDA_SELF_MOVE_H
#define LEONIDA_SELF_MOVE_H

/* Movement > Super run and Movement > Run speed, transcribed from the v0.6 menu
 * (leonida06-menu.elf @ 0xa2bc..0xa75b). The block is stateless: every decision is
 * re-taken per tick from the toggles (g_selfSuperRun, v0.6 0x14ea24) and the choice
 * row (g_selfRunSpeed, v0.6 0x119060). See self_move.c for the call list. */

/* Once per script tick, after self_focus_tick() and in the v0.6 order (focus block
 * 0x9fbe..0xa654 comes before Super run 0xa2bc..0xa75b in the v0.6 tick). */
void self_move_tick(void);

#endif
