#ifndef LEONIDA_SPOONER_SPAWN_H
#define LEONIDA_SPOONER_SPAWN_H

#include <stdint.h>
#include "fx.h"

/* Object Spooner: spawn one object from a model hash (Leonida v0.6 spoon tick FUN_00164d83).
 *
 * Every constant below is quoted from the v0.6 menu (Ghidra address = vaddr + 0x100000, file
 * v06-decomp/functions/0x164d83.c, disassembly of leonida06-menu.elf at the cited .text address).
 * v0.6 writes these constants as absolute runtime addresses (`movl $0x1fd8210, %eax; callq *%rax`),
 * so unlike the natives that go through FUN_0015b9cf (image offset + 0x400000) they are NOT shifted.
 * The game function is a plain function with 5 register arguments: it must never go through
 * fx_native/native_call (that hangs the menu tick, see COORDINATION.md "call_fn"). */

#define SPOONER_SPAWN_FN_CREATE        UINT64_C(0x01fd8210) /* .text 0x65841: movl $0x1fd8210,%eax ; callq *%rax */
#define SPOONER_SPAWN_FN_OWNER_ID      UINT64_C(0x00561a70) /* .text 0x657b5: writes *arg0 = script owner id (u32) */
#define SPOONER_SPAWN_MANAGER_GLOBAL   UINT64_C(0x0db000c0) /* FUN_0015b09c(0xdb000c0) before the request build */
#define SPOONER_SPAWN_POOL_TABLE       UINT64_C(0x0eb99500) /* .text 0x64e50: movq 0xeb99500(,%rcx,8),%rcx */
#define SPOONER_SPAWN_PED_FORWARD      0x50                 /* float[2] at local ped + 0x50 (FUN_0015c6b0, .text 0x5c6cd) */
#define SPOONER_SPAWN_FORWARD_MIN      0.01f                /* DAT_001d3858 = 0x3c23d70a: shorter vectors fall back to (0,1) */
#define SPOONER_SPAWN_DISTANCE_M       3.0f                 /* task: 3 m in front (v0.6 duplicate path used DAT_001d3824 = 4.0) */
#define SPOONER_SPAWN_Z_OFFSET_M       (-0.9f)              /* v0.6 duplicate path: z = player.z + DAT_001d39e4 (-0.9) */
#define SPOONER_SPAWN_MODEL_POLLS      181                  /* v0.6 .text 0x652ca: cmpl $0xb5 -> "spo model %x never loaded" */
#define SPOONER_SPAWN_REREQUEST_EVERY  30                   /* v0.6 .text 0x652a8: poll % 0x1e == 0 -> REQUEST_MODEL again */
#define SPOONER_SPAWN_RETRY_MAX        301                  /* v0.6 LAB_001653a9: retry counter < 0x12d */
#define SPOONER_SPAWN_APPEAR_TICKS     600                  /* v0.6 state 2: 600 < polls -> "never appeared" */
#define SPOONER_SPAWN_STATUS_REJECTED  (-1)                 /* rax 0xffffffff: game refused the request, no retry */
#define SPOONER_SPAWN_STATUS_QUEUE_FULL (-2)                /* v0.6's own 0xfffffffe: manager queue full, retry */

/* Native handlers consume one model slot per shapes.json. v0.6 supplies an unused second zero slot. */
#define SPOONER_SPAWN_NAT_MODEL_VALID  UINT64_C(0x70d1c90) /* .text 0x650b9, tsv 0xF848F103C6D37271 (Hash model) */
#define SPOONER_SPAWN_NAT_MODEL_LOADED UINT64_C(0x70d0cd0) /* .text 0x65034, tsv 0x622A2E49ED7C4747 */
#define SPOONER_SPAWN_NAT_REQUEST_MODEL UINT64_C(0x70d1e10) /* .text 0x650d4, tsv REQUEST_MODEL 0x9DB903CF05D701C5 */
#define SPOONER_SPAWN_NAT_RELEASE_MODEL UINT64_C(0x70d6590) /* FUN_0016634a .text 0x66362, tsv 0xD742B065B5269106 */

/* Request struct: 0xc0 bytes, built exactly like .text 0x65718..0x65858 of the v0.6 spoon tick. */
#define SPOONER_SPAWN_REQUEST_BYTES 0xc0
typedef struct SpoonerSpawnRequest { uint8_t b[SPOONER_SPAWN_REQUEST_BYTES]; } SpoonerSpawnRequest;

/* Output block at v0.6 slot+0x58. The game retains this address. */
typedef struct SpoonerSpawnResult {
	uint32_t object_id;  /* packed pool id, not a script handle */
	uint32_t ticket;     /* v0.6 caller writes UINT32_MAX before and EAX after the call */
	uint8_t built;       /* v0.6 polls this byte before attempting object-id resolution */
	uint8_t reserved[7];
} SpoonerSpawnResult;

/* Input block passed as argument 4: 16 bytes, all zero in v0.6 (.text 0x65753). */
typedef struct SpoonerSpawnAttach { uint64_t w[2]; } SpoonerSpawnAttach;

/* States of the one-request-at-a-time machine (v0.6 queue slot states 1 -> 3 -> 2). */
enum {
	SPOONER_SPAWN_IDLE = 0,
	SPOONER_SPAWN_MODEL_REQUEST,   /* v0.6 state 1: validate the model, then REQUEST_MODEL */
	SPOONER_SPAWN_MODEL_WAIT,      /* v0.6 state 3: poll "loaded", re-request every 30 ticks, give up at 181 */
	SPOONER_SPAWN_SEND,            /* v0.6 state 3 with model loaded: build + send, retry on queue full */
	SPOONER_SPAWN_WAIT_OBJECT,     /* v0.6 state 2: wait for the object id, resolve it, hand over the handle */
	SPOONER_SPAWN_LAST,
};

/* Fill *req byte for byte like v0.6 does: dir = normalised 2D forward of the player, pos = spawn
 * position, owner_id = the value 0x561a70 wrote. Pure, no game access (host test checks the bytes). */
void spooner_spawn_build_request(SpoonerSpawnRequest* req, uint64_t model, const float dir[2], const float pos[3],
                                 uint32_t owner_id);

/* v0.6 .text 0x64e3a..0x64ee2: object id -> entity object pointer through the pool table. 0 when the
 * id is not live. Game access through fx_read64/fx_read32 only. */
uintptr_t spooner_spawn_resolve(uint32_t object_id);

/* Queue one spawn. 1 = accepted, 0 = busy (one request at a time, like the v0.6 slot per entry) or
 * no model. Nothing is sent until spooner_spawn_tick() runs. */
int spooner_spawn_request(uint64_t model_hash);
/* Same queue, explicit world xyz and Pitch/Roll/Yaw in degrees. Arrays copied on acceptance.
 * Position is sent in the create request; Euler rotation goes to the resolved entity, not the request block. */
int spooner_spawn_request_at(uint64_t model_hash, const float pos[3], const float rot[3]);
/* Exact starting position, with manual physics/freeze finish and no map transform. */
int spooner_spawn_request_loose_at(uint64_t model_hash, const float pos[3]);

/* Once per script tick. Owns the whole life cycle: model request, bounded poll, the create call,
 * bounded wait for the object, handle conversion, spooner_effects_adopt(handle, 0), model release. */
void spooner_spawn_tick(void);

uint32_t spooner_spawn_object_id(void);
void spooner_spawn_handle(uint64_t out[2]); /* entity handle of the last adopted object */
int spooner_spawn_state(void);      /* SPOONER_SPAWN_* above */
int spooner_spawn_last_status(void); /* rax of the create call (int), or 0xfffffffe when the queue was full */

#endif
