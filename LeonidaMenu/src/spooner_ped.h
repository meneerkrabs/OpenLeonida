#ifndef LEONIDA_SPOONER_PED_H
#define LEONIDA_SPOONER_PED_H
#include <stdint.h>
#include "fx.h"
#include "types.h"

/* Object Spooner > Spawn Entity Into World > "Peds & animals" (p74 categories, p75 rows) and "Type ped / animal name"
 * (action 55 arg 33), Leonida v0.6. Source of truth: leonida06-menu.elf, .text addresses are quoted per constant.
 *
 * What v0.6 does, in one picture:
 *   typed name (.text 0x7f62..0x8455, 0x8f8f..0x91c7) or a p75 row (.text 0x8f35: arg 0x200000 + row) -> begin(model, row)
 *   (.text 0x65d1c) -> per tick state machine (.text 0x658f7): 1 wait for the model, 2 wait for the appearance request,
 *   3 ready -> create (.text 0x8957 -> 0x65d88 -> 0x5d11c) 4 m in front of the player, z - 0.9 -> push the handle into
 *   the 32-slot ped ring (.text 0x66527) -> sound 3 (made) or 6 (refused).
 *
 * Game access: fx.h for natives, plain calls and memory reads, plus the four raw call shapes of spooner_ped_game.c (a
 * 16-byte struct return, a 64-byte zero stack tail, the 0x400-byte ped block). Host tests replace those four.
 *
 * Wiring (the central files belong to the integrator, nothing of this is done in items.c/pad.c/teleport.c):
 *   items.c  get_item():  if (spooner_ped_page(page)) return spooner_ped_item(page, index, item, label);
 *   items.c/pad.c count:  if (spooner_ped_page(page)) return spooner_ped_count(page);
 *   gfx_tick.c title:     if (spooner_ped_page(page)) return spooner_ped_title(page);
 *   pad.c pad_enter():    if (spooner_ped_page(page) && !spooner_ped_enter(page, arg)) refuse;
 *   pad.c run_action():   before the TYPE_NAME case falls through to spooner_menu_action(): if (spooner_ped_page(g_page) ||
 *                         (g_page == SPOONER_MENU_PAGE_SPAWN && item->action == SPOONER_MENU_ACTION_TYPE_NAME &&
 *                          item->arg == SPOONER_PED_ARG_TYPE_NAME)) { if (!spooner_ped_action(g_page, item->action,
 *                          item->arg)) sound_hash(0x45021b6f); return; }
 *   row routing:          spooner_ped_route(parent, item) turns the kSpoonerSpawn row "Peds & animals" into a link
 *   mcp_menu.c mm_page_ok: spooner_ped_page(page)
 *   teleport.c script tick: spooner_ped_keyboard_tick(...) and spooner_ped_tick(g_frame), after spooner_browser_tick();
 *                         spooner_ped_keyboard_busy() joins the other *_keyboard_busy() terms that gate the menu input
 *   LeonidaMenu/Makefile:  spooner_ped.c, spooner_ped_game.c
 * Nothing here has been run on the console. */

/* ---- pages (this tree: 178/179 are free; v0.6 numbers them 74 and 75) ---- */
#define SPOONER_PED_PAGE_CATEGORIES 178
#define SPOONER_PED_PAGE_LIST 179
#define SPOONER_PED_TITLE "Peds & animals" /* .rodata 0xe0abe, title of p74 (.text 0xb755b) */

/* ---- plain game functions: absolute runtime addresses, `movl $imm,%reg; callq *%reg`, NOT shifted ---- */
#define A_PED_PREPARE UINT64_C(0x02ec0430)        /* v0.6 .text 0x65938: (rdi = model, esi = 0) -> rax:edx = request token */
#define A_PED_START UINT64_C(0x01d07e80)          /* v0.6 .text 0x65968: (rdi = &token, esi = 0, rdx = zero buffer) + 0x40 zero stack bytes */
#define A_PED_BUILD UINT64_C(0x057a8970)          /* v0.6 .text 0x5d1bc: (rdi = 0x400-byte block) -> ped object */
#define A_PED_INIT UINT64_C(0x023cd9a0)           /* v0.6 .text 0x5d223: (rdi = ped, esi = 0, edx = 0) */
#define A_PED_AUX_RELEASE UINT64_C(0x01c32910)    /* v0.6 .text 0x5d244: (rdi = block[0x130], rsi = &block[0x130]) */
#define A_APPEARANCE_RELEASE UINT64_C(0x02eee7d0) /* v0.6 .text 0x65ef4: (rdi = &token) */
#define A_ENTITY_FROM_HANDLE UINT64_C(0x00accc70) /* v0.6 .text 0x5baf5: (rdi = ADDRESS of the 2 handle slots) -> object */
#define A_HANDLE_FROM_ENTITY UINT64_C(0x00c962f0) /* v0.6 .text 0x5ce39 (mode 0) and 0x5ce66 (mode 2): (object, &out[2], mode) */

/* ---- game memory (absolute) ---- */
#define A_LOCAL_PED UINT64_C(0x0e0dbcb0)       /* v0.6 .text 0x5c6b9: FUN_0015b09c(0xe0dbcb0) = pointer to the local ped object */
#define A_REGISTRY_COUNT UINT64_C(0x0e961804)  /* v0.6 .text 0x5d082: u32 bucket count */
#define A_REGISTRY_BASE UINT64_C(0x0e961808)   /* + slot * 0x58: +4 n, +8 keys u64*, +0x18 values u32*, +0x24 excluded n, +0x28 excluded u32* (.text 0x5d09a..0x5d0cb; teleport_model.inc model_registry_index reads the same fields) */
#define A_POOL_ROOM_A UINT64_C(0x0eb58108)     /* v0.6 .text 0x5c1de: pool header, +0xc count, +0x10 used */
#define A_POOL_ROOM_B UINT64_C(0x0ea3a6c0)     /* v0.6 .text 0x5c1e8 */
#define SPOONER_PED_REGISTRY_STRIDE 0x58
#define SPOONER_PED_ID_MASK 0x3fffffu          /* .text 0x5d102 / 0x5d10d */
#define SPOONER_PED_LOCAL_FORWARD 0x50         /* float[2] at local ped + 0x50 (FUN_0015c6b0 .text 0x5c6cd) */
#define SPOONER_PED_LOCAL_COPY 0x40            /* local ped + 0x40..0x70 -> block + 0x10 (.text 0x5d13d..0x5d156) */
#define SPOONER_PED_OBJECT_HANDLE_FIELD 0x20   /* object + 0x20 must be set before a handle is asked (.text 0x5ce2f) */
#define SPOONER_PED_BLOCK_BYTES 0x400          /* .text 0x5d125: cmpq $0x400 zero loop */

/* ---- geometry and timing ---- */
#define SPOONER_PED_DISTANCE_M 4.0f      /* rodata 0xd3824 = 0x40800000 (.text 0x7a2c) */
#define SPOONER_PED_Z_OFFSET_M (-0.9f)   /* rodata 0xd39e4 = 0xbf666666 (.text 0x7a58) */
#define SPOONER_PED_FORWARD_MIN 0.01f    /* rodata 0xd3858 = 0x3c23d70a (.text 0x5c6d2) */
#define SPOONER_PED_POLL_MAX 0x12d       /* .text 0x659e1 / 0x65a0e: cmpl $0x12d, jb */
#define SPOONER_PED_REREQUEST_EVERY 30   /* .text 0x65a20: movw $0x1e, divw */
#define SPOONER_PED_RING 32              /* .text 0x66545: andl $0x1f */
#define SPOONER_PED_SWEEP_EVERY 30       /* .text 0x79d9: pushq $0x1e, divl */
#define SPOONER_PED_ROW_ARG_BASE 0x200000 /* .text 0x8f35: leal -0x200000(%rdx), cmpl $0x67f */
#define SPOONER_PED_ROWS 0x680           /* .text 0x8fb3: cmpq $0x680 */
#define SPOONER_PED_CATEGORY_COUNT 17    /* .text 0xa6a04: cmpq $0xcc = 17 * 12 */
#define SPOONER_PED_TEXT_MAX 0x9f        /* .text 0x7fec: cmpq $0x9e, ja = at most 0x9f bytes of the keyboard text */
#define SPOONER_PED_KEYBOARD_TITLE "Ped / animal model name" /* rodata 0xd99e2 */
#define SPOONER_PED_ARG_TYPE_NAME 33     /* action 55 arg 33 (arg 32 is the object name, spooner_browser.c) */

typedef struct SpoonerPedRow { uint64_t model; uint32_t name_hash; } SpoonerPedRow;
typedef struct SpoonerPedCategory { uint16_t first, count; const char* name; } SpoonerPedCategory;
typedef struct SpoonerPedToken { uint64_t lo; uint32_t hi; } SpoonerPedToken; /* 12 bytes + padding, returned in rax:rdx */

/* State of the machine (.text 0x147b40 in v0.6). */
enum { SPOONER_PED_IDLE = 0, SPOONER_PED_MODEL_WAIT = 1, SPOONER_PED_TOKEN_WAIT = 2, SPOONER_PED_READY = 3 };

/* ---- raw call shapes, implemented by spooner_ped_game.c on the PS5 and by the host worker in tests ---- */
SpoonerPedToken spooner_ped_game_prepare(uint64_t model);
void spooner_ped_game_start(SpoonerPedToken* token);
void spooner_ped_game_release(SpoonerPedToken* token);
uintptr_t spooner_ped_game_build(uint8_t* block); /* A_PED_BUILD + A_PED_INIT + aux release + ref release (.text 0x5d1bc..0x5d26d) */

/* v0.6 FUN_00164b40(slot, 3) (.text 0x64b40) + FUN_0015e85c (.text 0x5e85c): remove a ped of the ring. Only through fx.h. 1 = issued. */
int spooner_ped_remove(const uint64_t handle[2]);

/* ---- pure pieces ---- */
const SpoonerPedRow* spooner_ped_rows(void);             /* .rodata 0xea750, 0x680 records */
const SpoonerPedCategory* spooner_ped_categories(void);  /* record i of 0xfb5e0, name from 0x1035c0 + u16[0x1040c0 + 2 i] */
uint32_t spooner_ped_hash(const char* text);             /* .text 0x669bf (seed 0, lower-cased) + 0x8f9c..0x8fad */
int spooner_ped_find_row(const char* text);              /* .text 0x8fb3..0x8fd0: row or -1 */
uint64_t spooner_ped_name_key(const char* text);         /* .text 0x667a6 with the empty prefix of 0x90f8/0x912f (the ped path tries no prop_ prefix) */
uint32_t spooner_ped_registry_id(uint64_t model);        /* .text 0x5d082, reads the game registry; 0 = unknown */
int spooner_ped_model_is_ped(uint64_t model);            /* native H_PED_IS_MODEL_A_PED */
void spooner_ped_target(const float pos[3], const float dir[2], float out[3]); /* .text 0x7a1a..0x7a60 */
/* The 0x400-byte block of .text 0x5d137..0x5d216; local = the local ped object, read through fx_read32. */
void spooner_ped_fill_block(uint8_t* p, uint32_t id, const float pos[3], uintptr_t local, const SpoonerPedToken* token);

/* Typed name decision (.text 0x8f8f..0x91c7). */
enum { SPOONER_PED_NAME_ROW = 1, SPOONER_PED_NAME_REGISTRY = 2, SPOONER_PED_NAME_NOT_PED = 0 };
int spooner_ped_resolve(const char* text, uint64_t* model, int* row); /* row = -1 for a registry hit */

/* ---- the machine ---- */
int spooner_ped_begin(uint64_t model, int row);   /* .text 0x65d1c */
void spooner_ped_cancel(void);                    /* .text 0x65eb4 */
int spooner_ped_request_row(int arg);             /* .text 0x8f35: arg = 0x200000 + row; 1 = queued, 0 = refused */
int spooner_ped_request_name(const char* text);   /* .text 0x8f8f: 1 = queued, 0 = refused (sound 6) */
void spooner_ped_tick(uint32_t frame);            /* script tick: machine, create, ring sweep */
int spooner_ped_state(void);
int spooner_ped_pending(void);                    /* v0.6 0x146e38 */
int spooner_ped_made(void);                       /* peds created since start-up (0x147b50) */
int spooner_ped_poll_count(void);                 /* 0x147b4c */
uint64_t spooner_ped_model(void);
void spooner_ped_reset(void);                     /* host tests / new game session, no game call */

/* ---- ring (v0.6 0x120d30 ring, 0x14cfd0 rows, 0x146f20 animal mask) ---- */
int spooner_ped_ring_push(const uint64_t handle[2], int row, int animal); /* .text 0x66527: returns the slot */
int spooner_ped_ring_live(void);
int spooner_ped_ring_slot(int slot, uint64_t handle[2], int* row, int* animal); /* 1 = occupied */
uint32_t spooner_ped_ring_animal_mask(void);

/* ---- keyboard: "Type ped / animal name" ---- */
int spooner_ped_type_action(void);     /* pad hook for action 55 arg 33; 1 = queued */
int spooner_ped_keyboard_busy(void);
void spooner_ped_keyboard_tick(int available, int (*open)(const char*, const char*), int (*poll)(char*, unsigned));

/* ---- pages ---- */
int spooner_ped_page(int page);
const char* spooner_ped_title(int page);
int spooner_ped_enter(int page, int arg);
int spooner_ped_count(int page);
int spooner_ped_item(int page, int row, MenuItem* item, char* label);
int spooner_ped_action(int page, uint8_t action, int arg);
void spooner_ped_route(int parent, MenuItem* item);
#endif
