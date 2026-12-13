/* Mission Replay transcription from the v0.6 menu-ELF. See mission_extra.h for the address map.
 * Nothing here starts a replay: mx_replay_request()/mx_restore_request() return a named blocker. */
#include "mission_extra.h"

/* Menu .rodata 0xf9090: per slot, 1 = skipped by 0x62d07 (not a story slot). 145 bytes. */
static const uint8_t kSlotFlag[MX_SLOTS] = {
	1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 1,
	0,
};
/* Menu .rodata 0xf9130: per slot stat key (hash1 of record r is entry [start]). 145 words. */
static const uint32_t kSlotHash[MX_SLOTS] = {
	0x62131f35u, 0x03da4607u, 0xcc31ef42u, 0x5cb7db5cu, 0xab5b5242u, 0x349c946fu,
	0xd244cb70u, 0xe48c934au, 0x2d7d2164u, 0x5ae70594u, 0x21d03e4fu, 0xc8513199u,
	0x2f494854u, 0x97628e9fu, 0xe5a812feu, 0x7e930962u, 0x07560abeu, 0x063d968fu,
	0x4cb8cc47u, 0x3aa96629u, 0xfe5bfe97u, 0xa4f1724du, 0x30f17e42u, 0x10be4c94u,
	0x420623afu, 0x8b35b6ccu, 0xbbbbebf6u, 0xc943252bu, 0x1a05c1abu, 0xf59bc26au,
	0x3c9b93b4u, 0x6a131547u, 0x2be94893u, 0x145c5b23u, 0x80c53aadu, 0x6b92d0bau,
	0xbcb712d0u, 0x91e56eadu, 0x9b42c930u, 0x2c9251adu, 0xf7fabd00u, 0x03cdad54u,
	0x94e786dfu, 0x0a2f20f8u, 0x23bf8778u, 0xe0f59574u, 0x44457a80u, 0xd1e3e73eu,
	0xb68ccbecu, 0xf17f1279u, 0xae78970fu, 0xde5b4ebfu, 0x07134551u, 0x02a29f45u,
	0x4f235ee9u, 0x04914e8du, 0x4fcfbeedu, 0x11609837u, 0xff79e6ecu, 0xce6ef82cu,
	0xe0b68a56u, 0x5c5386ebu, 0x8c6fadd2u, 0xd30cf4aeu, 0x8d56c37du, 0x75c603d9u,
	0xdcf9647du, 0x17a0e182u, 0x69804b7du, 0x1fb50a82u, 0x5288aa0fu, 0x73bfc775u,
	0xee41dcf6u, 0xb9f57af0u, 0x2b2ca2c9u, 0xb5c5cbeau, 0xef2899eau, 0x373641d7u,
	0xe9816d77u, 0x2625203au, 0x32367abdu, 0x0044803fu, 0x641c4974u, 0x41183694u,
	0xf8869e20u, 0xc78679a8u, 0xb8033a30u, 0x5184743fu, 0xd39f75a7u, 0x1b5b1c56u,
	0x6fb30a0fu, 0x6f300b0fu, 0xc9bb6db9u, 0x87ea06e1u, 0x71431e6fu, 0x404ec96fu,
	0x766ee092u, 0x125aa80eu, 0x0a980553u, 0x3d819159u, 0xe3b184f3u, 0x58fb9d4bu,
	0x36e707dcu, 0xa28a5f4du, 0xaf46f8c6u, 0x37108ffcu, 0x6c107a05u, 0x360a9f27u,
	0x10a6af1bu, 0x34a82283u, 0x5f04e6e1u, 0x74367573u, 0xdd0de1f0u, 0x58ca4532u,
	0x050f6e37u, 0x7acf21d1u, 0x070c0c9bu, 0x14108683u, 0x9fd04b65u, 0xc90e04b5u,
	0x5c00d590u, 0x3ad0562cu, 0xd3fdd3beu, 0xb55619a6u, 0x617a1865u, 0xea21629bu,
	0x030b538du, 0x0094c57au, 0xeab842acu, 0x98c85f2au, 0x2fad3b86u, 0x69342474u,
	0x489055b6u, 0xe5de4b4du, 0x9d45afc5u, 0x9530ab91u, 0xf8fb7accu, 0x96f9a142u,
	0x490f4e0du, 0x0bda9996u, 0xcc9c15c2u, 0x7d0390a1u, 0xd87e30f8u, 0x5c0b9ce8u,
	0x6bf5fc36u,
};

/* Menu .rodata 0xd1e10 (7 pointers; entry 6 is "Off", unused by p215). */
static const char* const kChapter[7] = {
	"Other missions", "Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4", "Chapter 5", "Off",
};
/* Menu .rodata 0xd1dd0, indexed by status code. */
static const char* const kStatus[7] = {
	"...", "Not replayable", "Not done", "Done", "Several endings", "Replay on", "Locked",
};
/* Strings stored into [0x118ed8]; VMAs in the comments. */
static const char* const kMessage[] = {
	"Finish or quit the mission first",        /* 0xe9ae5 (0x3bd8, status 6 path of 0x3bc8) */
	"Restore the replayed mission first",      /* 0xe7b42 (0x3c48) */
	"Not done on this save",                   /* 0xd67a0 (0x3c7d) */
	"Not replayable (story setup)",            /* 0xe2c69 (0x3c84) */
	"Not in this game's story table",          /* 0xe9b06 (0x3c69) */
	"Restored",                                /* 0xdc85d (0x3bec) */
	"Not now: pause, loading or a cutscene",   /* 0xe9abf (0x3b82) */
	"Held back by the story now",              /* 0xe36b8 (0x403d) */
	"Restored (menu reload)",                  /* 0xe4c9f (0x3b60) */
};

int mx_chapter_arg(int row) { return (row >= 0 && row <= 5) ? (row + 1) % 6 : -1; }
const char* mx_chapter_label(int arg) { return (arg >= 0 && arg <= 6) ? kChapter[arg] : "?"; }

int mx_menu_row(int row, MxRow* out)
{
	int arg = mx_chapter_arg(row);
	if (!out || row < 0 || row >= MX_MENU_ROWS) return 0;
	out->type = 0; out->page = 0; out->arg = 0; out->text = 0; out->hash = 0; out->row_hash = 0;
	if (arg >= 0) { /* 0xa0737..0xa0777: dword 0xd801 = type 1, page 0xd8 */
		out->type = 1; out->page = MX_PAGE_LIST; out->arg = arg;
		out->text = kChapter[arg]; out->row_hash = MX_ROW_HASH;
	} else if (row == 6) { out->type = 5; out->text = "none"; /* 0xe2bfb; name of record [0x118e34] when replaying */ }
	else if (row == 7) { out->type = 5; out->text = "Status"; }
	else if (row == 8) { out->type = 0; out->arg = MX_RESTORE_ARG; out->text = "Restore"; out->row_hash = MX_RESTORE_HASH; }
	else { out->type = 5; out->text = "Back up your save first"; }
	return 1;
}

int mx_list_record(int chapter, int row)
{
	/* 0xa02d5..0xa0312: scan all 0x6f records, match byte +0x12 against [0x118e40] */
	if (chapter < 0 || chapter >= MR_CHAPTERS || row < 0) return -1;
	for (int i = 0; i < MR_COUNT; ++i)
		if ((int)mr_records[i].chapter == chapter && row-- == 0) return i;
	return -1;
}

int mx_list_count(int chapter)
{
	int n = 0; /* 0xa55d8..0xa5605, push 0x12 stepping 0x18 up to 0xa7a (= 0x6f records) */
	if (chapter < 0 || chapter >= MR_CHAPTERS) return 0;
	for (int i = 0; i < MR_COUNT; ++i) n += (int)mr_records[i].chapter == chapter;
	return n;
}

uint32_t mx_list_label_hash(int rec) { return (rec >= 0 && rec < MR_COUNT) ? mr_records[rec].hash[1] : 0u; }

int mx_list_row(int chapter, int row, int status_code, MxRow* out)
{
	int rec = mx_list_record(chapter, row);
	if (!out || rec < 0) return 0;
	if (status_code < 0 || status_code > 6) status_code = 0;
	out->type = 1; out->page = MX_PAGE_DETAIL; /* dword 0xd901 at 0xa0c94 */
	out->arg = rec;                            /* record index, 0xa0c9b */
	out->text = kStatus[status_code];          /* +0x30, 0xa0cb6 */
	out->hash = mx_list_label_hash(rec);       /* 0x5e695 label lookup */
	out->row_hash = MX_ROW_HASH;               /* 0xa0cba */
	return 1;
}

uintptr_t mx_table_find(uintptr_t table, uint32_t key, uint32_t elem, int key64)
{
	/* 0x631de: [table] = u32 groups (power of two, <= 0x10001), [table+8] = base (8-aligned).
	 * Group = 16 ctrl bytes + 16 elements; stride 16 + 16*elem. h2 = key & 0x7f, h1 = key >> 7. */
	uint32_t groups = fx_read32(table);
	uint64_t base = fx_read64(table + 8);
	if (groups == 0 || groups > 0x10001u || (groups & (groups - 1u)) || (base & 7u)
	    || base < 0x10000u || base >= 0x800000000000ull) return 0;
	uint64_t stride = 16u + 16u * (uint64_t)elem;
	uint32_t g = (key >> 7) & (groups - 1u);
	for (uint32_t n = 0; n < groups; ++n, ++g) {
		uint64_t grp = base + (uint64_t)(g & (groups - 1u)) * stride;
		int empty = 0;
		for (uint32_t i = 0; i < 16; ++i) {
			uint32_t ctrl = fx_read32(grp + i) & 0xffu; /* byte read through the aligned-agnostic fx_read32 */
			empty |= ctrl == 0x80u;
			if (ctrl != (key & 0x7fu)) continue;
			uint64_t e = grp + 16u + (uint64_t)i * elem;
			if (key64 ? fx_read64(e) == key : fx_read32(e) == key) return (uintptr_t)e;
		}
		if (empty) return 0;
	}
	return 0;
}

int32_t mx_stat_word(uint32_t key)
{
	uintptr_t e = mx_table_find(MX_STATS_TABLE, key, MX_STATS_ELEM, 0); /* 0x631b0 */
	return e ? (int32_t)(fx_read32(e + MX_STATS_WORD) & 0x7fffffffu) : -1;
}

int mx_slot_flag(int slot) { return (slot >= 0 && slot < MX_SLOTS) ? kSlotFlag[slot] : 1; }
uint32_t mx_slot_hash(int slot) { return (slot >= 0 && slot < MX_SLOTS) ? kSlotHash[slot] : 0u; }

int mx_status(int rec, int replay_state, int replay_row, uint32_t* done_hash)
{
	/* 0x62d07 */
	if (rec < 0 || rec >= MR_COUNT) return MX_ST_UNKNOWN;
	if (mr_records[rec].locked) return MX_ST_LOCKED;
	if (replay_state && replay_row == rec) return MX_ST_REPLAY_ON;
	int valid = 0, done = 0;
	for (int s = mr_records[rec].start; s < mr_records[rec].start + mr_records[rec].slots; ++s) {
		int32_t w = -1;
		if (!kSlotFlag[s]) w = mx_stat_word(kSlotHash[s]);
		if ((w & (int32_t)0x80000080) == 0x80) { /* bit 7 set, sign clear = done */
			if (done_hash && !done) *done_hash = kSlotHash[s];
			++done;
		}
		valid |= w >= 0;
	}
	if (!valid) return MX_ST_NOT_REPLAYABLE;
	return done > 1 ? MX_ST_SEVERAL : (done == 1 ? MX_ST_DONE : MX_ST_NOT_DONE);
}

const char* mx_status_text(int code) { return (code >= 0 && code <= 6) ? kStatus[code] : kStatus[0]; }
int mx_message_count(void) { return (int)(sizeof kMessage / sizeof kMessage[0]); }
const char* mx_message(int i) { return (i >= 0 && i < mx_message_count()) ? kMessage[i] : ""; }

int mx_replay_call(int kind, int flag, uint32_t key, uint64_t key0, uint64_t key1, MxCall* out)
{
	/* 0x63030 */
	if (!out) return 0;
	out->args[0] = out->args[1] = out->args[2] = 0;
	if (kind == MX_KIND_STORY) { out->handler = 0; out->slots = 0; return 0; } /* 0x63091: byte +0x12 of the story object */
	if (kind == MX_KIND_1) {
		out->handler = MX_NATIVE_KIND1; out->slots = 3;
		out->args[0] = key0; out->args[1] = key1; out->args[2] = (uint64_t)(uint32_t)flag;
	} else if (kind == MX_KIND_2) {
		out->handler = MX_NATIVE_KIND2; out->slots = 2;
		out->args[0] = key; out->args[1] = (uint64_t)(uint32_t)flag;
	} else {
		out->handler = flag ? MX_NATIVE_ON : MX_NATIVE_OFF; out->slots = 2;
		out->args[0] = key; out->args[1] = kind == MX_KIND_5 ? 10u : 7u;
	}
	return 1;
}

int mx_replay_request(int rec)
{
	(void)rec;
	/* v0.6 0x3bc8 -> 0x62fda needs the queue state machine, a backed-up save, and the
	 * 128-bit key globals; none are in this port, so the row stays inert. */
	return MX_BLOCK_BACKUP;
}

int mx_restore_request(void) { return MX_BLOCK_STATE; }
