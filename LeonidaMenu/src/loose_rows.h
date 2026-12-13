#ifndef LEONIDA_LOOSE_ROWS_H
#define LEONIDA_LOOSE_ROWS_H
/* Twelve loose v0.6 rows, transcribed from the v0.6 menu-ELF (leonida06-menu.elf). Nothing here is wired
 * into a tick or a table: the module only holds addresses, lanes, constants and the small state machines
 * that the ELF proves. Every handler is a runtime address = v0.6 dispatcher address + 0x400000. Rows whose
 * game-side building block is missing stay inert and name the blocker (lr_row_info). See loose_rows.c.
 *
 * Rows (page / row -> v0.6 choice word or request):
 *   Abilities / Superman      0x182340    Abilities / Fast swim  0x182328    Abilities / Ghost rider 0x182c54
 *   Abilities / Hulk          0x182c40    Body, look, sound / Stance 0x182364 (1 = Crouch)
 *   kFunInsanity / Pinball    0x14f0d4    kFunInsanity / Blood & gore 0x155cb4    kFunAlien / Fly UFO 0x1465d4
 *   kWeaponMenu / Crosshair style 0x184a04    Jason / Lucia "Load this slot": action 52 arg 20 / 21
 *   ViceOnline Menu / Use console name: action 57 arg 4 */
#include <stdint.h>
#include "fx.h"

/* ---- game handlers (dispatcher 0x5b9cf / 0x5c160; address + 0x400000). The comment names the .text offset of
 * the "movl $imm,%edi" that loads it; tools/v06_port.py --verify checks every one of them. ---- */
#define LR_H_SET_POS 0x6f753e0u        /* v0.6 0x5e849 */
#define LR_H_COLLISION 0x6f76c60u      /* v0.6 0x6accc */
#define LR_H_IS_SWIMMING 0x70393b0u    /* v0.6 0x404ca */
#define LR_H_SPEED_VECTOR 0x6f64340u   /* v0.6 0x40514 */
#define LR_H_GET_COORDS 0x6f5d2e0u     /* v0.6 0x405bf */
#define LR_H_PLACE 0x6f69ae0u          /* v0.6 0x406b1 */
#define LR_H_RAY_START 0x70d06f0u      /* v0.6 0x5ec4d */
#define LR_H_RAY_RESULT 0x70cf0a0u     /* v0.6 0x5ecbb */
#define LR_H_PROOF_GET 0x6f5df30u      /* v0.6 0x6e9c1 */
#define LR_H_PROOF_GET2 0x6f64fb0u     /* v0.6 0x6e9d4 */
#define LR_H_PROOF_SET 0x6f5ea90u      /* v0.6 0x6eaae */
#define LR_H_CAN_BE_DAMAGED 0x6f65820u /* v0.6 0x6ead3 */
#define LR_H_PIN_FLAG 0x703b800u       /* v0.6 0x6eb06 */
#define LR_H_EXPLOSION 0x6f54b00u      /* v0.6 0x6ea58 */
#define LR_H_BONE_INDEX 0x6f69dd0u     /* v0.6 0x9b882 */
#define LR_H_FX_START 0x6f50510u       /* v0.6 0x9b8ce */
#define LR_H_FX_STOP 0x6f4e940u        /* v0.6 0x9b977 */
#define LR_H_FX_ALIVE 0x6f4eaa0u       /* v0.6 0x9deb1 */
#define LR_H_ASSET_READY 0x70d25f0u    /* v0.6 0x9b99a */
#define LR_H_ASSET_SELECT 0x6f4f880u   /* v0.6 0x9b9b1 */
#define LR_H_DETACH 0x6f5b310u         /* v0.6 0x6486e */
#define LR_H_UFO_ATTACH 0x6f63bb0u     /* v0.6 0x5f08 */
#define LR_H_UFO_PROP 0x6f641e0u       /* v0.6 0x5ef0 */
#define LR_H_UFO_BANK 0x70d1e10u       /* v0.6 0x5972 */
#define LR_H_HUD_WEAPON_ID 0x717d7e0u  /* v0.6 0x5c1c2 */
#define LR_H_DECAL_A 0x7043c40u        /* v0.6 0x34b87 */
#define LR_H_DECAL_B 0x7055e90u        /* v0.6 0x34bbc */
/* Loaded into eax, not edi (the verifier does not test these): menu-ELF .text 0x9b8c9 / 0x9b9ac / 0x2cd14d0 etc. */
#define LR_H_FX_START_NOVEH 0x6f50fe0u /* eax at menu-ELF .text 0x9b8c9, used when the entity flag is 0 */
#define LR_H_ASSET_REQUEST 0x70d2140u  /* eax at menu-ELF .text 0x9b9ac, used when the bank is not ready */
#define LR_F_CONTEXT_GATE 0x2cd14d0u   /* plain function, menu-ELF .text 0x9b836: nonzero = script context ready */
#define LR_F_CROUCH_RESOLVE 0x411500u  /* plain function, menu-ELF .text 0x9c21a: ped object field +0x9c -> controller */
#define LR_F_CROUCH_SET 0x2b2b600u     /* plain function, menu-ELF .text 0x8cecd: (id, ptr, &byte) */

/* ---- constants from menu rodata / code (comment = menu-ELF address) ---- */
#define LR_K_SWIM_MIN_SPEED 0.5f            /* rodata 0xd3790 */
#define LR_K_SWIM_CAP 1.0f                  /* rodata 0xd3650 */
#define LR_K_SWIM_REACH 1.5f                /* rodata 0xd36e4 */
#define LR_K_SWIM_STEP 0.033333335f         /* rodata 0xd4ab8[1] (1/30; index is the 60 fps word 0x14ea28 == 0) */
#define LR_K_SWIM_RAY_FLAGS 19u             /* pushq 0x13 at .text 0x40631 */
#define LR_K_PLACE_FLAGS 1u                 /* rodata 0xd38b4 loaded with vmovss: slot 4 = 1, slots 5..7 = 0 */
#define LR_K_FLIGHT_SPEED_NOTE 0            /* v0.6 Superman has no speed word; speed comes from the shared flight block */
#define LR_K_EXPLOSION_TYPE 0u              /* rodata 0xd3bc0 qword 0 */
#define LR_K_EXPLOSION_DAMAGE 0x3f800000u   /* rodata 0xd3bc0 qword 1 = 1.0f */
#define LR_K_EXPLOSION_AUDIBLE 1u           /* rodata 0xd3bc0 qword 2 */
#define LR_K_EXPLOSION_INVISIBLE 0u         /* rodata 0xd3bc0 qword 3 */
#define LR_K_EXPLOSION_SHAKE 0x3ecccccdu    /* movq at .text 0x6ea32 = 0.4f */
#define LR_K_PROOF_ON_VALUE 0xffu           /* mov eax,0xff at .text 0x6ea87 */
#define LR_K_FX_BANK 0xb7b61ed2u            /* asset bank, .text 0x9b8a6 and 0x993c4 */
#define LR_K_FX_FIRE 0x64c8155au            /* rodata 0x101fdc[1], effect index 1 (fire loop) */
#define LR_K_FX_SCALE_MUL 0.1f              /* rodata 0xd39a0 */
#define LR_K_GROUP_PERIOD 30u               /* divl 0x1e at .text 0x9de8e */
#define LR_K_GROUP_HANDLES 4u               /* cmp 4 at .text 0x9dea1 */
#define LR_K_BLOOD_NONE 0.01f               /* rodata 0xd47d8[1] */
#define LR_K_BLOOD_EXTRA 2.0f               /* rodata 0xd47d8[0] */
#define LR_BLOOD_ADDR_F1 0xdb733f4u         /* absolute game word, .text 0x34959 */
#define LR_BLOOD_ADDR_F2 0xd1c6644u         /* absolute game word, .text 0x3496a */
#define LR_BLOOD_ADDR_B1 0xdb733f8u         /* absolute game byte, .text 0x34979 */
#define LR_BLOOD_ADDR_B2 0xdb733f9u         /* absolute game byte, .text 0x34986 */
#define LR_K_HUD_PERIOD 10u                 /* divl 0xa at .text 0x20c14 */
#define LR_K_HUD_FIELD_A 0x254u             /* widget field, .text 0x20d08 */
#define LR_K_HUD_FIELD_B 0x258u             /* widget field, .text 0x20d01 */
#define LR_K_CROUCH_CTRL_ID 0x6628u         /* controller +0x6628, .text 0x8ce5e */
#define LR_K_CROUCH_CTRL_PTR 0x6630u        /* controller +0x6630, .text 0x8ce68 */
#define LR_K_CROUCH_CTRL_MODE 0x18u         /* controller +0x18, .text 0x8ce95 */
#define LR_K_CROUCH_CTRL_OBJ 0x1eb0u        /* controller +0x1eb0 -> object, .text 0x8ce9b */
#define LR_K_CROUCH_OBJ_FLAG 0x48au         /* object byte +0x48a = 1, .text 0x8cebc */
#define LR_K_CROUCH_CTRL_TIMER 0x54u        /* controller +0x54 = 0, .text 0x8ceda */
#define LR_K_PED_MODEL_FIELD 0x9cu          /* entity object +0x9c */
#define LR_K_PM_REQ_LOADED 12u              /* request when the player already is the character, .text 0xab941 */
#define LR_K_PM_REQ_OTHER 2u                /* request otherwise, .text 0xab93e */
#define LR_K_PM_ACTION 52u                  /* menu action of the "Load this slot on ..." rows */
#define LR_K_PM_ARG_JASON 20u               /* v0.6 dispatcher subtracts 0x14 at .text 0xab929 */
#define LR_K_PM_ARG_LUCIA 21u
#define LR_K_PM_HASH_JASON 0xe472b687u      /* rodata 0xea750 + 8 */
#define LR_K_PM_HASH_LUCIA 0xae2449efu      /* rodata 0xea750 + 20 */
#define LR_K_CONSOLE_ACTION 57u             /* dispatcher case 57 stores arg in the pending word 0x162b78 */
#define LR_K_CONSOLE_ARG 4u                 /* command 4 = use the console name */
#define LR_K_CONSOLE_PERIOD 300u            /* .text 0x8ac2f: gate runs once per >= 300 ticks */
#define LR_K_CONSOLE_NAME_MAX 0x20          /* sanitizer limit at .text 0x8ace5 */
#define LR_K_SUPERMAN_DICT 0x7acdb4fau     /* pose dictionary hash, .text 0x9a1dd / 0x9a211 */
#define LR_CONSOLE_FLAGS 0xaf21100u         /* absolute game words read by the console gate, .text 0x8ac46 */
#define LR_CONSOLE_LOGIN 0xe827340u         /* byte, .text 0x8ac4e */
#define LR_CONSOLE_SLOTS 0xe826d80u         /* byte at slots + (flags & 3) * 0x128, .text 0x8ac5c */
#define LR_F_USER_OBJECT 0x478880u          /* plain function, menu-ELF .text 0x8ac7a: ped object +0x9c -> user object */
#define LR_K_USER_NAME 0x14cu               /* user object name bytes, .text 0x8acc6 */
#define LR_K_UFO_TABLE 16u                  /* handle table 0x146848, 16 entries of 0x10 bytes, .text 0x64b20 */

/* ---- row bookkeeping ---- */
typedef enum LrRow {
	LR_SUPERMAN, LR_FASTSWIM, LR_GHOSTRIDER, LR_HULK, LR_STANCE, LR_PINBALL, LR_BLOOD, LR_UFO,
	LR_HUD, LR_JASON, LR_LUCIA, LR_CONSOLE, LR_ROW_COUNT
} LrRow;
typedef enum LrState { LR_INERT = 0, LR_PARTIAL = 1, LR_BUILT = 2 } LrState;
typedef struct LrRowInfo { uint8_t row, state; const char *page, *name, *blocker; } LrRowInfo;
const LrRowInfo *lr_row_info(LrRow row); /* NULL outside 0..LR_ROW_COUNT-1; blocker is "" when none is left */

/* One native call as the v0.6 code makes it. site = .text address of the dispatcher call (or of the wrapper call). */
typedef struct LrCall { uint8_t row, slots; uint32_t site; uint32_t handler; } LrCall;
extern const LrCall lr_calls[];
extern const unsigned lr_call_count;

/* ---- Superman / Fast swim ---- */
/* 0x5e809: placement wrapper -> 0x6f753e0, 8 slots {ped0, ped1, x|y, z, heading, 0, 0, 0}. */
void lr_superman_place_args(FxEntity ped, float x, float y, float z, float heading, uint64_t a[8]);
/* 0x69ff0: collision wrapper -> 0x6f76c60, 4 slots {e0, e1, toggle, 0}. */
void lr_collision_args(FxEntity e, int toggle, uint64_t a[4]);
void lr_superman_anim_check_args(FxEntity ped, uint32_t anim, uint64_t a[5]); /* 0x9a20d..0x9a234 */
/* 0x3feb3/0x3fec2: the flight gate Superman shares with Jetpack. */
int lr_flight_gate(int superman, int jetpack, int on_foot);
/* 0x406b1: 8 slots {ped0, ped1, x|y, z, 1, 0, 0, 0}. NOTE: slots 5..7 are 0 here; self_swim.c and self_air.c send 1. */
void lr_place_args(FxEntity ped, float x, float y, float z, uint64_t a[8]);
typedef struct LrSwimPlan { float end[3], target[3]; } LrSwimPlan;
int lr_fastswim_plan(int32_t level, const float v[3], const float pos[3], LrSwimPlan *plan); /* 0 = skip this tick */
void lr_fastswim_tick(int32_t level);

/* ---- Ghost rider / Hulk ---- */
typedef struct LrFxGroup { uint64_t key; int32_t h[4]; } LrFxGroup; /* v0.6 table 0x182c70, stride 0x18 */
extern const uint32_t lr_fx_loop[16];                                              /* rodata 0x101fdc */
void lr_fx_stop(int32_t *handle);                                                  /* 0x9b946 */
int lr_fx_group_acquire(LrFxGroup *g, uint64_t key, uint32_t tick);               /* 0x9de55: 1 = respawn now */
int32_t lr_fx_start(int looped, uint32_t effect, FxEntity e, uint32_t bone_hash, float scale); /* 0x9b7db */
void lr_fx_start_args(uint32_t effect, FxEntity e, int64_t bone, float scale, uint64_t a[14]); /* 0x9b7db */
typedef struct LrProof { uint64_t h[2]; int32_t active, bit; } LrProof;            /* 0x182ce8 / 0x182cf8 / 0x182cfc */
void lr_fireproof(LrProof *st, const uint64_t handle[2], int on);                  /* 0x9df37 */
typedef struct LrGhost { LrProof proof; LrFxGroup ped, wheels; } LrGhost;
/* 0x996a6..0x995b0. The colour tint (0x9b9ca) and the aimed / vehicle groups are not built. */
void lr_ghost_tick(LrGhost *st, FxEntity ped, FxEntity veh, int ghost, int body_choice, int wheel_choice,
                   int scale_word, uint32_t colour_word, uint32_t tick);
typedef struct LrHulk { uint32_t owned, shadow; } LrHulk;                          /* 0x182d24 / 0x182d28 */
void lr_hulk_tick(LrHulk *st, int hulk, int32_t *const flag[5]);                   /* 0x99702..0x9979c */
#define LR_HULK_FLAGS 5u /* god, no ragdoll, super jump, super punch, explosive punch (menu words 0x14e9e0/e4, 0x14ea2c, 0x158920/24) */

/* ---- Stance (Crouch) ---- */
#define LR_BLOCKED (-2)
/* 0x9c202 -> 0x8ce49. Returns LR_BLOCKED unless built with -DLR_HAVE_FX_WRITE8 (byte store at controller object +0x48a). */
int lr_crouch_set(const uint64_t handle[2], int on);

/* ---- Pinball / explosive-punch helper (0x16e954 + 0x16ea70) ---- */
void lr_explosion_args(const uint64_t owner[2], const float pos[3], uint64_t a[9]); /* 0x6e9f3..0x6ea60 */
typedef struct LrSwap { uint64_t h[2]; int32_t active, proof, can_dmg, pin_flag, veh_flag; uint32_t until; } LrSwap;
void lr_swap_apply(const LrSwap *s, int on);                                        /* 0x16ea70 */
void lr_swap_begin(LrSwap *s, const uint64_t handle[2], const float pos[3], int forcefield, int pinball,
                   uint32_t tick, int have_ped, int veh_flag);                      /* 0x16e954 */
void lr_swap_tick(LrSwap *s, const uint64_t player[2], uint32_t tick);              /* 0x39f08..0x39f6c */

/* ---- Blood & gore ---- */
typedef struct LrBlood { int32_t applied; uint32_t f1, f2; uint8_t b1, b2; } LrBlood; /* 0x155cb8, 0x155cbc.. */
void lr_blood_tick(LrBlood *st, int32_t choice);                                    /* 0x34924..0x34a89 */

/* ---- Fly UFO ---- */
void lr_ufo_detach_args(const uint64_t h[2], uint64_t a[4]);                       /* 0x64873 */
void lr_ufo_forget(uint64_t tab[LR_K_UFO_TABLE][2], const uint64_t h[2]);          /* 0x64b04 */

/* ---- Crosshair style / HUD ---- */
extern const uint32_t lr_hud_hash[11];                                             /* rodata 0x1024e0 */
void lr_hud_id_args(FxEntity ped, int32_t *out, uint64_t a[5]);                    /* 0x5c18a */
struct WiHud;
/* 0x20c4d..0x20d16. lookup(id) = v0.6 0x9f081 (not ported); returns the widget field array or NULL. */
typedef uint32_t *(*LrHudLookup)(uint32_t id);
int lr_hud_step(struct WiHud *h, int32_t choice, uint32_t tick, int have_ped, uint32_t id, LrHudLookup lookup);

/* ---- Jason / Lucia ---- */
uint32_t lr_pm_slot_request(int arg, uint32_t model_hash); /* 12 or 2; 0 for an arg that is not 20/21 */

/* ---- ViceOnline: use console name ---- */
typedef struct LrConsole { char typed[0x20]; char console[0x20]; uint32_t last_probe, last_aux; } LrConsole;
void lr_console_command4(LrConsole *c, uint32_t tick); /* .text 0x13de92: clear both names, force a probe */
int lr_console_gate_due(const LrConsole *c, uint32_t tick);
int lr_console_name_accept(const char *sanitized);
int lr_console_sanitize(char *dst, const char *src, int cap);                       /* 0x84203 */
int lr_console_probe(LrConsole *c, uint32_t tick, uintptr_t ped_obj);               /* 0x8ac1d..0x8ad5a */
const char *lr_console_name_effective(const LrConsole *c); /* typed > console > "Player" */

#endif
