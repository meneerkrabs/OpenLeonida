#ifndef LEONIDA_VO_WIRE_H
#define LEONIDA_VO_WIRE_H
/* The three menu-level formats of Leonida v0.6 ViceOnline, byte for byte as far as the v0.6 code proves them
 * (parity/v06/viceonline-protocol.md, section 4). Pure code: no game, no transport, little endian like the PS5.
 *
 *   state record  0x178 bytes   one per tick, the whole synchronised player state
 *   event         0x40 bytes    reliable, ordered message (chat, waypoint, summon, ...)
 *   frame         0x0c + 0x178 + n * 0x40 bytes (n <= 6): what travels between the two consoles
 *
 * Only the record fields listed in VoState are filled; every other byte of the record is sent as zero. The v0.6
 * record carries far more (stance, aim, weapon, vehicle, look, scenario): those blocks are documented, not built. */
#include <stdint.h>

#define VO_LAYOUT 0x1a48014cu       /* v0.6 FUN_00188c7a: "_DAT_0026e6f0 = 0x1a48014c" (record +0x00) */
#define VO_REC_SIZE 0x178           /* v0.6 FUN_00188c7a: FUN_00184999(0x811c9dc5,&DAT_0026e6f0,0x178) */
#define VO_EV_SIZE 0x40             /* v0.6 FUN_001843a2: ring slot (uVar4 & 0x1f) << 6 */
#define VO_EV_DATA 0x38             /* v0.6 FUN_001843a2: "param_3 < 0x39" */
#define VO_FRAME_HEAD 0x0c
#define VO_FRAME_EVENTS 6           /* v0.6 loader ol_tick 0x13a4a: at most 5 + 1 events per frame */
#define VO_FRAME_MIN (VO_FRAME_HEAD + VO_REC_SIZE)                       /* 0x184 */
#define VO_FRAME_MAX (VO_FRAME_MIN + VO_FRAME_EVENTS * VO_EV_SIZE)       /* 0x304 */

/* Record flags (+0x16), v0.6 FUN_00188c7a LAB_0018bf53. */
enum { VO_FLAG_VALID = 1, VO_FLAG_WALL_CLOCK = 2, VO_FLAG_NO_PED = 4, VO_FLAG_ECHO = 8 };

/* Event types this port sends and understands (v0.6 FUN_001843a2 call sites; the full list is in the protocol
 * document). */
enum { VO_EV_WAYPOINT = 0x710, VO_EV_WAYPOINT_ASK = 0x711, VO_EV_SUMMON = 0x720, VO_EV_SUMMON_REPLY = 0x721,
       VO_EV_CHAT = 0x730 };

typedef struct VoState {
	uint32_t boot;      /* +0x04 sender's boot id (never 0) */
	uint32_t seq;       /* +0x08 record number, +1 per record */
	uint32_t clock;     /* +0x0c sender clock, microseconds, low 32 bits */
	uint32_t echo;      /* +0x10 clock of the last record received from the peer (VO_FLAG_ECHO) */
	uint16_t hold;      /* +0x14 time that record was held here, in 16 microsecond units */
	uint16_t flags;     /* +0x16 */
	uint32_t ack;       /* +0x18 newest event seq received | (low 16 bits of the peer's boot id << 16) */
	float pos[3];       /* +0x20 x, y; +0x28 z */
	float vel[3];       /* +0x2c GET_ENTITY_SPEED_VECTOR(ped, 0) */
	float heading;      /* +0x38 radians in v0.6 (atan2 of the ped matrix); this port sends 0 */
	uint16_t waypoint;  /* +0x146 waypoint revision, v0.6 0x188c7a.c */
	uint16_t version;   /* +0x142 folded FNV-1a of the version identifier */
	uint8_t fps;        /* +0x144; zero when unavailable */
} VoState;

uint32_t vo_fnv(uint32_t h, const uint8_t* p, uint32_t n);   /* FNV-1a step; start with VO_FNV_SEED */
#define VO_FNV_SEED 0x811c9dc5u

void vo_record_build(uint8_t* rec, const VoState* s);         /* rec[VO_REC_SIZE] */
int vo_record_parse(const uint8_t* rec, VoState* s);          /* 0 = wrong layout or checksum */
int vo_pos_ok(const float* pos);                              /* the v0.6 sanity box for received coordinates */

void vo_event_build(uint8_t* ev, uint32_t boot, uint16_t seq, uint16_t type, const uint8_t* data, uint32_t len);
int vo_event_ok(uint32_t boot, const uint8_t* ev);            /* length and checksum */
static inline uint16_t vo_event_seq(const uint8_t* ev) { return (uint16_t)(ev[0] | ev[1] << 8); }
static inline uint16_t vo_event_type(const uint8_t* ev) { return (uint16_t)(ev[2] | ev[3] << 8); }
static inline uint8_t vo_event_len(const uint8_t* ev) { return ev[4]; }
static inline const uint8_t* vo_event_data(const uint8_t* ev) { return ev + 8; }

/* Frame: boot id of the sender, seq of the first event in it, seq of the sender's newest event, event count. */
uint32_t vo_frame_build(uint8_t* out, uint32_t boot, uint16_t first, uint16_t newest, const uint8_t* rec,
                        const uint8_t* events, uint32_t count);
/* Returns the event count (0..6) or -1 for a frame of the wrong size. rec and events point into in. */
int vo_frame_parse(const uint8_t* in, uint32_t len, uint32_t* boot, uint16_t* first, const uint8_t** rec,
                   const uint8_t** events);

void vo_put_f32(uint8_t* p, float v);
float vo_get_f32(const uint8_t* p);
#endif
