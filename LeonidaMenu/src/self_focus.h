#ifndef LEONIDA_SELF_FOCUS_H
#define LEONIDA_SELF_FOCUS_H

/* Health & body > Infinite focus, transcribed from the v0.6 menu
 * (leonida06-menu.elf @ 0x9fbe..0xa654; the toggle v0.6 0x14ea18 is
 * g_selfInfFocus). See self_focus.c for the call list.
 *
 * Health & body > Focus on any model (v0.6 0x9b7b..0x9fb9, toggle 0x14ea94 is
 * g_selfFocusAny) is NOT executable here yet. Two operations of that block have
 * no port facility, and nothing unproven runs:
 *   1. the object lookup: the v0.6 menu resolves a ped or a 16-byte model
 *      selector through its OWN code at menu 0x67a0e (an entity-list walk over
 *      menu 0x5f096 with the tag check 0xF6A70676 at +0x264 and a map lookup at
 *      menu 0x5bae8). The port cannot call menu-internal v0.6 code.
 *   2. the game-memory writes: the block sets and clears bits in the component
 *      objects it finds (byte at component +0xb9: |= 1 for lists 14 and 15, skip
 *      16, at 0x9e1c..0x9e26; &= ~2 after the apply call at 0x9c71..0x9c7a).
 *      fx.h only offers reads (fx_read32/fx_read64), no writes.
 * The proven natives of that block are pinned as OL_FOCUS_ANY_* below and
 * checked by tests/test_self_focus.py; the row stays "effect: needs ..." in
 * tables/menu_self.c with exactly these two gaps. */

/* Once per script tick, before self_move_tick() (the v0.6 tick order). */
void self_focus_tick(void);

#ifdef SELF_FOCUS_TEST
/* Host-test isolation, not a runtime shutdown handler. */
void self_focus_reset(void);
#endif
#endif
