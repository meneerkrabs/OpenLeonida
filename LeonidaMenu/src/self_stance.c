/* Self > Body, look, sound > "Stance", choice 1 "Crouch" (Open page 111 row 1, v0.6 p111 row 1). See self_stance.h.
 *
 * THE READER. The choice word is v0.6 0x182364 (Off, Crouch, Action mode). The big per-frame function asks
 * GET_VEHICLE_PED_IS_IN {ped, 0} once per tick (.text 0x3f9f9..0x3fa0e) and stores "on foot" in the byte at
 * rbp-0x1b0. Two latches (FUN_0019c0a1) hang on the word, each with r8d = frame % 30:
 *   .text 0x3fcb4..0x3fce1  want = (word == 1) && on foot, state 0x184340, callback FUN_0019c202: Crouch
 *   .text 0x3fce6..0x3fd0c  want = (word == 2) && on foot, state 0x184358, callback FUN_0019c270: Action mode
 * So the callback runs on the rising edge, again every 30th frame while on, and once with 0 when the row goes off
 * or the player ped changes. self_effects.c owns both latches; this file is the Crouch callback.
 *
 * THE CALLBACK, FUN_0019c202 (.text 0x9c202..0x9c26b):
 *   0x9c20a  FUN_0015bae8: a zero handle answers 0 without a call, otherwise game 0xaccc70 turns the Entity
 *            into the ped object (the resolve of self_powers.c and teleport.c warp_tick).
 *   0x9c214  the 32-bit typed handle at ped object +0x9c goes to game 0x411500 (0x9c21a: movl $0x411500, %eax;
 *            0x9c21f: callq *%rax). In the eboot 0x411500 is a function entry (a ret and int3 padding before it)
 *            that answers 0 unless bits 17..21 of the handle are 0x6 and the slot is taken, and otherwise
 *            manager[0x2c0] + slot * manager[0x2c8].
 *   0x9c225  the answer must be a usable pointer (8-aligned, 0x10000 <= p < 0x800000000000): else return.
 *   0x9c249  with mode != 0 the dword at controller +0x18 must be 0: a controller that is already in the state
 *            is left alone. With mode == 0 every state goes on.
 *   0x9c26b  tail call FUN_0008ce49(controller, mode != 0).
 *
 * THE SETTER, FUN_0008ce49 (.text 0x8ce49..0x8cee6):
 *   0x8ce5a  the byte `on` = mode != 0 goes to rbp-0x11; its address is the third argument below.
 *   0x8ce5e  entry = dword +0x6628; 0 -> return.       0x8ce68  table = qword +0x6630; unusable -> return.
 *   0x8ce95  when dword +0x18 != on: link = qword +0x1eb0; a usable link gets byte link+0x48a = 1 (0x8cebc)
 *            and the entry is read again (0x8cec3).
 *   0x8cecd  game 0x2b2b600(entry, table, &on) (movl $0x2b2b600, %eax; callq *%rax). In the eboot this is a
 *            function entry (int3 padding before it) that walks the table from entry - 1 in strides of 0x110 to
 *            the record whose +0x10 is 0x4dce2f16 and hands the byte pointer to 0xe3f230 with mask 0x8000.
 *   0x8ced4  when dword +0x18 still differs from on: dword +0x54 = 0.
 *
 * NO BIAS FOR THESE TWO CALLS. v0.6 natives go through the dispatcher (mov imm, %edi; call 0x5b9cf / 0x5c160),
 * which adds 0x400000 itself. The two calls here are naked (mov imm, %eax; callq *%rax): the immediate is the
 * runtime address. parity/v06/actions/shapes.json reads every constant as an image offset and adds 0x400000,
 * which lands mid-function for 0x411500 and 0x2b2b600 and is why it calls them fragments. Read as runtime
 * addresses both are `function` (resolve_shape.py 0x411500: 1 argument; 0x2b2b600: 3 arguments), and the eboot
 * bytes agree (see test_self_stance.py).
 *
 * What the words +0x18, +0x54, +0x48a and the record with key 0x4dce2f16 mean is not known. They are
 * transcribed as v0.6 uses them; nothing here rests on a GTA V meaning of "crouch".
 */
#include "self_stance.h"

/* ---- game functions of naked calls: the v0.6 immediate is the runtime address, no 0x400000 bias ---- */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* v0.6 0x5baf5: movl $0xaccc70, %eax; jmpq *%rax, the tail call of FUN_0015bae8 (offsets.h GAME_ENTITY_FROM_HANDLE): Entity -> ped object */
#define A_CONTROLLER 0x411500u /* v0.6 0x9c21a: movl $0x411500, %eax; callq *%rax: typed handle -> controller object, 0 when the handle is not of kind 0x6 */
#define A_CROUCH_SET 0x2b2b600u /* v0.6 0x8cecd: movl $0x2b2b600, %eax; callq *%rax: (entry, table, byte* on), the flag setter of FUN_0008ce49 */

/* ---- field offsets: the displacement of the v0.6 load or store ---- */
#define K_PED_HANDLE 0x9cu /* .text 0x9c214: movl 0x9c(%rax), %edi: the typed handle in the ped object */
#define K_CTL_STATE 0x18u /* .text 0x9c24d, 0x8ce95 and 0x8ced4: the state word compared with `on` */
#define K_CTL_LINK 0x1eb0u /* .text 0x8ce9b: movq 0x1eb0(%rbx), %rcx: the link object read when the state changes */
#define K_LINK_DIRTY 0x48au /* .text 0x8cebc: movb $1, 0x48a(%rcx): the byte set on that link object */
#define K_CTL_FLAGS 0x54u /* .text 0x8ceda: andl $0, 0x54(%rbx): cleared when the state word differs from `on` */
#define K_CTL_ENTRY 0x6628u /* .text 0x8ce5e and 0x8cec3: movl 0x6628(%rbx), %edi: the entry handed to the setter */
#define K_CTL_TABLE 0x6630u /* .text 0x8ce68: movq 0x6630(%rbx), %rsi: the table handed to the setter */

/* The pointer test before every dereference (.text 0x9c225..0x9c247, 0x8ce6f..0x8ce93, 0x8cea2..0x8ceba):
 * 8-aligned and 0x10000 <= p < 0x800000000000. */
static int usable(uintptr_t p)
{
	return !(p & 7u) && p >= UINT64_C(0x10000) && p < UINT64_C(0x800000000000);
}

void self_stance_crouch(FxEntity ped, int mode, SelfCrouchOwner* owner)
{
	const uint32_t on = mode != 0; /* .text 0x9c25a..0x9c261: testl %ebx, %ebx; setne %sil */
	_Alignas(16) const FxEntity handle = ped; /* FUN_0015bae8 takes rdi = the ADDRESS of the two handle slots (.text 0x5bae8) */
	const uint64_t handle_ptr[1] = {(uintptr_t)&handle};
	uintptr_t object, controller;
	uint64_t lookup[1], call[3];
	uint8_t flag;
	uint32_t entry;

	/* latch_run records intent even when the lookup fails. A release must
	 * not uncrouch a foreign controller or a ped that was already crouching. */
	SelfCrouchOwner previous = *owner;
	if (mode != 2) *owner = (SelfCrouchOwner){0};
	if (!on && !previous.controller) return;

	/* FUN_0019c202, .text 0x9c20a..0x9c21f */
	object = fx_valid(ped) ? (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, handle_ptr, 1) : 0;
	controller = 0;
	if (object) {
		lookup[0] = fx_read32(object + K_PED_HANDLE); /* movl 0x9c(%rax), %edi zero-extends */
		controller = (uintptr_t)fx_call(A_CONTROLLER, lookup, 1);
	}
	if (!usable(controller)) return; /* 0x9c225..0x9c253 */
	if (controller != previous.controller || lookup[0] != previous.handle) {
		if (!on) return;
		*owner = (SelfCrouchOwner){0};
	}
	if (on && fx_read32(controller + K_CTL_STATE) != 0) return; /* 0x9c249..0x9c253 */

	/* FUN_0008ce49 (.text 0x8ce49..0x8cee6), the tail call of 0x9c26b */
	entry = fx_read32(controller + K_CTL_ENTRY); /* 0x8ce5e */
	if (entry == 0) return; /* 0x8ce64..0x8ce66 */
	call[1] = fx_read64(controller + K_CTL_TABLE); /* 0x8ce68 */
	if (!usable((uintptr_t)call[1])) return; /* 0x8ce6f..0x8ce93 */
	if (fx_read32(controller + K_CTL_STATE) != on) { /* 0x8ce95 */
		const uintptr_t link = (uintptr_t)fx_read64(controller + K_CTL_LINK); /* 0x8ce9b */
		if (usable(link)) { /* 0x8cea2..0x8ceba */
			fx_write8(link + K_LINK_DIRTY, 1); /* 0x8cebc */
			entry = fx_read32(controller + K_CTL_ENTRY); /* 0x8cec3: read again after the byte */
		}
	}
	flag = (uint8_t)on; /* 0x8ce5a: movb %r14b, -0x11(%rbp) */
	call[0] = entry; /* edi: the 32-bit entry index */
	call[2] = (uintptr_t)&flag; /* rdx: the address of the byte */
	fx_call(A_CROUCH_SET, call, 3); /* 0x8cecd..0x8ced2 */
	if (on) *owner = (SelfCrouchOwner){controller, (uint32_t)lookup[0]};
	if (fx_read32(controller + K_CTL_STATE) != on) fx_write32(controller + K_CTL_FLAGS, 0); /* 0x8ced4..0x8ceda */
}
