#include "rows_misc.h"

int rows_misc_forcefield_destroy(int c) { return c >= 2; }
int rows_misc_forcefield_push(int c) { return c == 1 || c == 3; }
int rows_misc_target_is_row(uint32_t target, uint32_t row_hash) { return target != 0 && target == row_hash; } /* .text 0xac907..0xac92d */
int rows_misc_self_arg_valid(int32_t arg) { return arg >= ROWS_MISC_ARG_POSSESS && arg <= ROWS_MISC_ARG_DELETE_CLONES; }

const char* rows_misc_blocker(RowsMiscRow r)
{
	switch (r) {
	case ROWS_MISC_ROW_FORCEFIELD: return "menu ray helper 0x5c598 and entity pool walk 0xf48e: no port helper";
	case ROWS_MISC_ROW_CLONE:
	case ROWS_MISC_ROW_DELETE_CLONES: return "action 50 arg 3/4 consumer not in the menu ELF (0xabd47 only stores the arg): loader side, ABI unknown";
	case ROWS_MISC_ROW_HOLD_SQUARE: return "square hold threshold lives in the game-side pad hook";
	case ROWS_MISC_ROW_FOCUS_ANY: return "model eligibility check at 0x9b7b needs a reversible override of a game field";
	case ROWS_MISC_ROW_MAGIC_CARPET: return "board model/attach/detach lifecycle";
	case ROWS_MISC_ROW_SMASH: return "lift/slam constants and filters in 0x13e60e/0x19c479 (160 KB function)";
	case ROWS_MISC_ROW_JASON:
	case ROWS_MISC_ROW_LUCIA: return "slot load state machine 0x1a21/0x2aa31/0x99f76 (word 0x139630) and target-ped selection";
	case ROWS_MISC_ROW_CONSOLE_NAME: return "loader console user name; v0.6 reads it through plane 0x478880 (+0x14c)";
	case ROWS_MISC_ROW_STANCE: return "crouch controller resolver and setter are fragments (0x411500, 0x2b2b600)";
	default: return 0;
	}
}

int rows_misc_run(RowsMiscRow r)
{
	return (unsigned)r < ROWS_MISC_ROW_COUNT ? ROWS_MISC_BLOCKED : ROWS_MISC_BAD_ARG;
}
