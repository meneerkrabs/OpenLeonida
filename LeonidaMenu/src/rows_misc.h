#ifndef LEONIDA_ROWS_MISC_H
#define LEONIDA_ROWS_MISC_H
/* Blocked rows of Possess/clone/forcefield, Jason, Lucia, ViceOnline (console name), Health & body (Focus on any model),
 * Walk on water / air. Only what the v0.6 menu ELF proves is transcribed (pure decode + the ped model compare);
 * every game-side consumer that is still missing returns ROWS_MISC_BLOCKED and touches nothing.
 * "v0.6 0x.." = .text offset for tools/v06_port.py --verify. */
#include <stdint.h>
#include "fx.h"

#define ROWS_MISC_ACTION_SELF      50  /* v0.6 case block .text 0xabd47 (pending word 0x1510c4) */
#define ROWS_MISC_ARG_POSSESS      1
#define ROWS_MISC_ARG_RETURN       2
#define ROWS_MISC_ARG_CLONE        3
#define ROWS_MISC_ARG_DELETE_CLONES 4
#define ROWS_MISC_G_TARGET_MODEL   0x1289c4 /* menu word: model name hash of the target ped, set at .text 0x26178 from [ped+0x68] */
#define ROWS_MISC_G_FORCEFIELD     0x14f0d0 /* choice Off/Push/Destroy/Push + Destroy, read at .text 0xed0b, 0x3e7a1 */
#define ROWS_MISC_G_FOCUS_ANY      0x14ea94 /* "Focus on any model" flag, read at .text 0x9b7b */
#define ROWS_MISC_G_POSSESS_RADIUS 0x1192f0 /* slider 10..500 step 10, read at .text 0x6a46f */
#define ROWS_MISC_MODEL_TABLE      0xea750  /* stride 12, name hash at +8 (same table as spooner_more) */
#define ROWS_MISC_MODEL_ROWS       0x680
#define ROWS_MISC_JASON_LUCIA_REQ  12      /* slot load requests 12 / 2 at 0xac907 per the worklist; state machine 0x1a21 not ported */
#define ROWS_MISC_NAT_CLONE_PED    0x7056230 /* tsv CLONE_PED; v0.6 menu ELF never calls 0x6c56230: clone is not a menu-side native */
#define ROWS_MISC_NAT_CHANGE_PLAYER_PED 0x707c7a0 /* v0.6 0x3f2ec: used by the possess path */

typedef enum { ROWS_MISC_OK = 0, ROWS_MISC_BLOCKED = -1, ROWS_MISC_BAD_ARG = -2 } RowsMiscResult;
typedef enum { ROWS_MISC_ROW_FORCEFIELD, ROWS_MISC_ROW_CLONE, ROWS_MISC_ROW_DELETE_CLONES, ROWS_MISC_ROW_HOLD_SQUARE,
	ROWS_MISC_ROW_FOCUS_ANY, ROWS_MISC_ROW_MAGIC_CARPET, ROWS_MISC_ROW_SMASH, ROWS_MISC_ROW_JASON, ROWS_MISC_ROW_LUCIA,
	ROWS_MISC_ROW_CONSOLE_NAME, ROWS_MISC_ROW_STANCE, ROWS_MISC_ROW_COUNT } RowsMiscRow;

/* Forcefield choice -> branches. destroy: choice >= 2 (setge at .text 0xed6b); push: choice 1 or 3 (inferred from the labels). */
int rows_misc_forcefield_push(int choice);
int rows_misc_forcefield_destroy(int choice);
/* .text 0xac907: 1 when the target ped's model hash (word 0x1289c4) equals the name hash of model-table row `row`. */
int rows_misc_target_is_row(uint32_t target_hash, uint32_t row_hash);
/* Action 50 decode: 1 consumed-by-port candidate (arg 1..4), 0 otherwise. */
int rows_misc_self_arg_valid(int32_t arg);
const char* rows_misc_blocker(RowsMiscRow row); /* 0 when none */
int rows_misc_run(RowsMiscRow row);             /* every row here: BLOCKED, no game call */
#endif
