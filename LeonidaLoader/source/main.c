/*
 * LeonidaLoader — reconstructed from LeonidaLoader.elf (ps5-payload-sdk payload, Homebrew clang/LLD 22.1.8).
 *
 * Injects the embedded freestanding menu image (menu_elf_start..menu_elf_end, see menu_blob.S) into the running
 * GTA VI process (PPSA38500 01.002.001, eboot mapped at 0x400000, no ASLR) through the ps5debug-NG server on
 * 127.0.0.1:744, then installs three hooks:
 *   - game fn-ptr slot 0xa7ea780 (pad/input callback)  -> menu pad_hook
 *   - game fn-ptr slot 0xa6caff0 (OnAcquire, 0x1b53b30) -> menu acq_hook
 *   - the `call 0x401050` (native lock) inside the PLAYER_PED_ID handler (0x707c1d0) -> trampoline -> script_hook
 * Every address below is a game runtime address.
 *
 * Function addresses in comments are offsets in the original LeonidaLoader.elf.
 */
#include <ps5/kernel.h>

#include <elf.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/time.h>
#include <time.h>
#include <signal.h>
#include <netinet/in.h>
#include <unistd.h>

#include "menu_syms.h" /* MENU_SYM_* offsets of the embedded menu image (generated from its symtab) */
#include "rpc_box.h"     /* OL_RPC_MAGIC: readback van de mailbox na het schrijven van de image */
#include "bridge.h"
#include "tick_watch.h"
#include "lock_owner.h"
#ifdef OL_BRIDGE
#include "vo_relay.h"
#endif
#include "visual_sites.h" /* LeonidaMenu/src: eboot pages the menu writes for its post-effect toggles */

#define LOG_PATH "/data/leonida_loader.log"

/* ps5debug-NG wire protocol (ps5debug-NG/common/include/protocol.h) */
#define PS5DEBUG_PORT 744
#define PACKET_MAGIC 0xFFAABBCCu
#define CMD_PROC_READ 0xBDAA0002u
#define CMD_PROC_WRITE 0xBDAA0003u
#define CMD_PROC_PROTECT 0xBDAA0008u
#define CMD_PROC_ALLOC 0xBDAA000Bu
#define CMD_PROC_ALLOC_HINTED 0xBDAA000Eu
#define CMD_SUCCESS 0x80000000u

struct cmd_packet {
	uint32_t magic;
	uint32_t cmd;
	uint32_t datalen;
} __attribute__((packed));

struct cmd_proc_rw_packet {
	uint32_t pid;
	uint64_t address;
	uint32_t length;
} __attribute__((packed));

struct cmd_proc_protect_packet {
	uint32_t pid;
	uint64_t address;
	uint32_t length;
	uint32_t prot;
} __attribute__((packed));

struct cmd_proc_alloc_packet {
	uint32_t pid;
	uint32_t length;
} __attribute__((packed));

struct cmd_proc_alloc_hinted_packet {
	uint32_t pid;
	uint64_t hint;
	uint32_t length;
} __attribute__((packed));

/* Game (PPSA38500 01.002.001) runtime addresses */
#define GAME_IMAGE_BASE 0x400000ul
#define GAME_PAD_CALLBACK_SLOT 0xa7ea780ul  /* fn ptr called with the pad state; replaced by pad_hook */
#define GAME_ONACQUIRE_SLOT 0xa6caff0ul     /* fn ptr; replaced by acq_hook */
#define GAME_ONACQUIRE_ORIG 0x1b53b30ul     /* expected original value of GAME_ONACQUIRE_SLOT */
#define GAME_EXTRA_SLOT 0xa7df5a0ul        /* third callback the v0.6 loader also replaces */
#define GAME_EXTRA_ORIG 0x90f0c10ul        /* expected original value (ordinary function prologue) */
#define GAME_PLAYER_PED_ID 0x707c1d0ul      /* native handler PLAYER_PED_ID (0x6471F11FF69D8A77) */
#define GAME_NATIVE_LOCK 0x401050ul         /* called at the start of every native handler */
#define GAME_HUD_LIST 0xeb6f4d0ul           /* pointer to {.., +0x1c u32 count, +0x20 entries[]} */

/* Control page: the menu finds everything it needs here (see LeonidaMenu/src/types.h ControlBlock). */
#define CTRL_ADDR 0x9200000000ul
#define CTRL_PAGE_SIZE 0x4000
#define CTRL_MAGIC 0x324c4e454d534242ul /* "BBSMENL2" */
#define EXT_SIZE 0x10000
/* Luau/libc-heap: 1 MiB achter de menu-image in EEN gewone dbg_alloc(image_size + LIBC_HEAP_SIZE):
 * image = basis, heap = basis + image_size (image_size is een 16 KiB-veelvoud). De ctrl-page gaat
 * daarna via dbg_alloc_hinted naar CTRL_ADDR (4 allocaties totaal). Pointer+grootte in het CTRL-page
 * (OL_CTRL_HEAP/OL_CTRL_HEAP_SIZE; zie LeonidaMenu/src/types.h). 512 KiB bleek te krap: Luau met
 * openlibs+bindings gebruikt ~430 KiB, plus de 64 KiB fs-leesbuffer en menu-buffers liep de arena
 * tijdens luaL_sandboxthread vol (OOM-terugval in prepare). 2 MiB liet dbg_alloc zelf falen
 * (image+heap ~4,8 MiB); 1 MiB past wel en geeft ruime marge. */
#define LIBC_HEAP_SIZE (1u * 1024u * 1024u) /* 0x100000 */

/* Tick watchdog block of the control page, written by the menu (LeonidaMenu/src/types.h, OL_CTRL_*). Eight u32 words from
 * CTRL_ADDR + 0x140; force and relreq are the two words the loader writes back. */
#define CTRL_WATCH_OFF 0x140
struct ctrl_watch {
	uint32_t ticks;   /* +0x140 completed script ticks */
	uint32_t passed;  /* +0x144 pad_hook calls that passed the gate */
	uint32_t force;   /* +0x148 loader -> menu: run one tick on the next pad call */
	uint32_t calls;   /* +0x14c every pad_hook call */
	uint32_t handle;  /* +0x150 latched pad handle */
	uint32_t relatch; /* +0x154 how often the menu re-latched by itself */
	uint32_t lasth;   /* +0x158 handle of the latest pad_hook call */
	uint32_t relreq;  /* +0x15c loader -> menu: drop the latched handle */
};
_Static_assert(sizeof(struct ctrl_watch) == 0x20, "watchdog block");

extern const uint8_t menu_elf_start[];
extern const uint8_t menu_elf_end[];

static int PID = -1;
static int g_sock = -1;

/* Milliseconds on the monotonic clock. The console's wall clock is not trusted in a payload, and a log line needs only a place in
 * time relative to its own run. */
static uint64_t mono_ms(void)
{
	struct timespec ts;
	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
	return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

// 0x9370
/* Een regel is exact de tekst: de meetscripts (ol_measure.py, chain_phases.py, mark_run.py) herkennen regels aan hun begin
 * ("bridge: start", "menu mark 0 0 0", "fs request"), en een tijd-/pid-prefix zou ze allemaal breken. Wie wil weten welke loader een
 * regel schreef, leest de regel "loader build ... pid N" die elke run opent. */
static void LOG(const char *msg)
{
	FILE *f = fopen(LOG_PATH, "a");
	if (!f) return;
	fputs(msg, f);
	fputc('\n', f);
	fclose(f);
}

/* Vaste vorm: label plus drie getallen. De payload heeft geen printf, dus dit telt zelf. */
static void LOG3(const char *label, uint32_t a, uint32_t b, uint32_t c)
{
	char buf[112];
	int n = 0;
	while (label[n] && n < 72) { buf[n] = label[n]; ++n; }
	uint32_t v[3] = {a, b, c};
	for (int k = 0; k < 3; ++k) {
		buf[n++] = ' ';
		char tmp[10];
		int m = 0;
		if (!v[k]) tmp[m++] = '0';
		while (v[k]) { tmp[m++] = (char)('0' + (v[k] % 10u)); v[k] /= 10u; }
		while (m) buf[n++] = tmp[--m];
	}
	buf[n] = 0;
	LOG(buf);
}

static bool send_all(const void *buf, int len)
{
	const uint8_t *p = buf;
	while (len) {
		int n = (int)write(g_sock, p, len);
		if (n <= 0) return false;
		len -= n;
		p += n;
	}
	return true;
}

static bool recv_all(void *buf, int len)
{
	uint8_t *p = buf;
	while (len) {
		int n = (int)read(g_sock, p, len);
		if (n <= 0) return false;
		len -= n;
		p += n;
	}
	return true;
}

static bool send_cmd(uint32_t cmd, const void *body, uint32_t len)
{
	struct cmd_packet hdr = {PACKET_MAGIC, cmd, len};
	return send_all(&hdr, sizeof(hdr)) && send_all(body, len);
}

static bool recv_status_ok(void)
{
	uint32_t status = 0;
	return recv_all(&status, sizeof(status)) && status == CMD_SUCCESS;
}

// 0x9bc0
static int dbg_status(void)
{
	return recv_status_ok() ? 0 : -1;
}

// 0x9a80
/* false when the read did not complete: the buffer is then untouched or partial and must not be believed. */
static bool dbg_read(int pid, uint64_t addr, void *buf, int len)
{
	struct cmd_proc_rw_packet rp = {pid, addr, len};
	if (!send_cmd(CMD_PROC_READ, &rp, sizeof(rp))) return false;
	if (!recv_status_ok()) return false;
	return recv_all(buf, len);
}

/* De gevonden call-site in PLAYER_PED_ID, zodat de probe kan zien of de patch blijft staan. */
static int g_ppid_site = -1;
static uint32_t tramp_sites_patched;
/* Waar de geplaatste code-haak zijn treffers telt: CTRL_ADDR+0x110 voor de ppid-stub, tramp+0x100 voor de inline
 * lock hook. 0 als er geen code-patch is (NOPATCH); de probe meldt dat dan in plaats van een oude teller te lezen. */
static uint64_t g_tramp_hits_addr;
static int find_eboot_pid(void);

/* Draait de menu?  Eén momentopname na de installatie (de tickwatchdog houdt het daarna bij): g_frame komt alleen omhoog uit de
 * padtick (pad.c) en g_hookPos wordt door beide hooks opgehoogd; samen zeggen ze of de haakjes vuren en of de tick doorloopt.
 * Geen wachtlus: de bridge moet direct starten, en de watchdog geeft de verandering in de tijd. */
static void probe_menu(uint64_t image)
{
	/* Een dode pid levert via ps5debug nullen ("ok" maar lo/hi 0); die mogen niet als menutoestand gelezen worden.
	 * Daarom een alive-check vooraf en na de meetserie, plus de succesvlag van de eerste drie reads in het log. */
	if (find_eboot_pid() != PID) { LOG("probe: game gone, geen meting"); return; }
	uint32_t frames = 0, hooks = 0, opened = 0;
	int ok_f = dbg_read(PID, image + MENU_SYM_g_frame, &frames, sizeof(frames)) ? 1 : 0;
	int ok_h = dbg_read(PID, image + MENU_SYM_g_hookPos, &hooks, sizeof(hooks)) ? 1 : 0;
	int ok_o = dbg_read(PID, image + MENU_SYM_g_open, &opened, sizeof(opened)) ? 1 : 0;
	LOG3("probe read ok frame/hooks/open", (uint32_t)ok_f, (uint32_t)ok_h, (uint32_t)ok_o);
	LOG3("tick frame/hooks/open", frames, hooks, opened);
	/* RPC-box: state (0 leeg, 2 wacht, 4 klaar), lengte, soort. Zo is te zien of de brug een frame post en of de menu het opneemt. */
	uint32_t box[6] = {0};
	dbg_read(PID, image + MENU_SYM_ol_rpc_box, box, sizeof(box));
	LOG3("box state/len/kind", box[2], box[3], box[4]);
	/* De twee poorten van script_hook: g_args moet gevuld zijn (anders keert de hook meteen terug) en g_scriptFrame moet bijblijven met g_frame. */
	uint64_t args = 0;
	uint32_t script_frame = 0;
	dbg_read(PID, image + MENU_SYM_g_args, &args, sizeof(args));
	dbg_read(PID, image + MENU_SYM_g_scriptFrame, &script_frame, sizeof(script_frame));
	LOG3("g_args hi/scriptFrame/s-frame", (uint32_t)(args >> 32), script_frame, frames);
	uint64_t pad_slot = 0, acq_slot = 0;
	dbg_read(PID, GAME_PAD_CALLBACK_SLOT, &pad_slot, sizeof(pad_slot));
	dbg_read(PID, GAME_ONACQUIRE_SLOT, &acq_slot, sizeof(acq_slot));
	LOG3("pad/acq slot ok", pad_slot == image + MENU_SYM_pad_hook, acq_slot == image + MENU_SYM_acq_hook, 0);
	/* Staat de call-patch er nog? E8 + rel32 op PLAYER_PED_ID+site; een teruggezette pagina zou hier de originele bytes laten zien. */
	if (g_ppid_site >= 0) {
		uint8_t call5[8] = {0};
		dbg_read(PID, (uint64_t)(GAME_PLAYER_PED_ID + g_ppid_site), call5, sizeof(call5));
		uint32_t rel = (uint32_t)call5[1] | ((uint32_t)call5[2] << 8) | ((uint32_t)call5[3] << 16) | ((uint32_t)call5[4] << 24);
		LOG3("ppid opcode/site/rel", call5[0], (uint32_t)g_ppid_site, rel);
		/* De teller hangt van de haak af: CTRL_ADDR+0x110 voor de ppid-stub, tramp+0x100 voor de inline lock hook.
		 * Hier stond altijd CTRL_ADDR+0x110, zodat een LOCKHOOK-build per definitie 0 las. */
		if (g_tramp_hits_addr) {
			uint32_t tramp_hits = 0;
			dbg_read(PID, g_tramp_hits_addr, &tramp_hits, sizeof(tramp_hits));
			LOG3("trampoline hits/sites", tramp_hits, tramp_sites_patched, 0);
		} else {
			LOG("trampoline: geen code-patch (NOPATCH)");
		}
	}
	LOG(find_eboot_pid() == PID ? "probe: game alive na meetserie" : "probe: game gone tijdens meetserie");
}

// 0x9630
/* false when the write did not complete: the debug server's final status is checked, so a refused or
 * truncated image write cannot silently continue into hook installation. */
static bool dbg_write(int pid, uint64_t addr, const void *buf, int len)
{
	struct cmd_proc_rw_packet wp = {pid, addr, len};
	if (!send_cmd(CMD_PROC_WRITE, &wp, sizeof(wp))) return false;
	if (!recv_status_ok()) return false;
	if (!send_all(buf, len)) return false;
	return dbg_status() == 0;
}

/* The debug server's large proc-writes are not always reliable (the alloc replies already aren't): write the
 * menu image in bounded chunks and check every chunk, so a dropped tail cannot leave .data/.bss zeroed while
 * the .text hooks appear to work. */
static bool dbg_write_image(int pid, uint64_t addr, const uint8_t *buf, uint32_t len)
{
	const uint32_t chunk = 0x10000u;
	for (uint32_t off = 0; off < len; off += chunk) {
		uint32_t n = len - off < chunk ? len - off : chunk;
		if (!dbg_write(pid, addr + off, buf + off, (int)n)) {
			LOG3("warn: dbg_write chunk failed off/len/total", off, n, len);
			return false;
		}
	}
	return true;
}

/* De schrijfbare, file-backed PT_LOAD van de menu-image (de een die ol_rpc_box bevat: .data plus de .table-secties
 * erna). De globale variabelen die de loader zelf zet (g_args, g_orig, ...) staan in .bss, buiten p_filesz, dus dit
 * bereik herschrijven maakt die niet ongedaan.
 *
 * Herstel is protect -> write -> readback: het spel of de menu-runtime kan de imagepagina's na de installatie
 * read-only hebben gezet, waardoor de debug-server de write weigert. Daarom eerst de pagina's van dit segment
 * opnieuw RWX (dbg_protect, prot 7), dan in blokken schrijven, dan de mailbox-magic teruglezen; alleen als die er
 * echt staat (OL_RPC_MAGIC) is het herstel geslaagd. */
/* PS5 kernel pages are 16 KiB; CMD_PROC_PROTECT (sys_proc_cmd mprotect) requires address and length
 * aligned to it. The working visual-page protects are exactly 0x4000; a 4 KiB-rounded length (0x33000)
 * is refused with CMD_ERROR. */
#define PS5_PAGE_SIZE 0x4000u

static bool dbg_protect(int pid, uint64_t addr, uint32_t len);
static bool dbg_protect_range(int pid, uint64_t addr, uint32_t len);

static bool image_restore_data(uint64_t image, const uint8_t *local, const Elf64_Ehdr *eh, const Elf64_Phdr *ph)
{
	for (uint64_t i = 0; i < eh->e_phnum; ++i) {
		if (ph[i].p_type != PT_LOAD) continue;
		if (MENU_SYM_ol_rpc_box >= ph[i].p_vaddr && MENU_SYM_ol_rpc_box < ph[i].p_vaddr + ph[i].p_filesz) {
			uint64_t at = image + ph[i].p_vaddr;
			uint32_t len = (uint32_t)ph[i].p_filesz;
			if (!dbg_protect_range(PID, at, len)) {
				LOG("warn: image restore protect failed");
				return false;
			}
			if (!dbg_write_image(PID, at, local + ph[i].p_vaddr, len)) {
				LOG("warn: image restore write failed");
				return false;
			}
			uint64_t m = 0;
			int ok = dbg_read(PID, image + MENU_SYM_ol_rpc_box, &m, sizeof m) ? 1 : 0;
			LOG3("image restore readback ok/lo/hi", (uint32_t)ok, (uint32_t)m, (uint32_t)(m >> 32));
			return ok && m == OL_RPC_MAGIC;
		}
	}
	LOG("warn: image restore segment not found");
	return false;
}

/* Checkpoint-readback van de mailbox-magic. "ok" zegt of de debug-read zelf lukte, zodat een dood spelproces
 * (ok 0) te onderscheiden is van een gezeroede mailbox in een levend proces (ok 1, lo/hi 0). Met repair wordt een
 * ontbrekende magic eerst uit de byte-exacte lokale image hersteld en teruggelezen. 1 als de mailbox er staat. */
static int magic_check(const char *tag, uint64_t image, const uint8_t *local, const Elf64_Ehdr *eh, const Elf64_Phdr *ph, int repair)
{
	uint64_t m = 0;
	int ok = dbg_read(PID, image + MENU_SYM_ol_rpc_box, &m, sizeof m) ? 1 : 0;
	char label[80];
	snprintf(label, sizeof label, "magic@%s ok/lo/hi", tag);
	LOG3(label, (uint32_t)ok, (uint32_t)m, (uint32_t)(m >> 32));
	if (ok && m != OL_RPC_MAGIC && repair) {
		bool done = image_restore_data(image, local, eh, ph);
		LOG(done ? "image data restored" : "warn: image data restore failed");
		m = 0;
		ok = dbg_read(PID, image + MENU_SYM_ol_rpc_box, &m, sizeof m) ? 1 : 0;
		snprintf(label, sizeof label, "magic@%s-restored ok/lo/hi", tag);
		LOG3(label, (uint32_t)ok, (uint32_t)m, (uint32_t)(m >> 32));
	}
	return ok && m == OL_RPC_MAGIC;
}

// 0x9520
// Returns false when the request failed or the kernel refused the mprotect; the original discards
// the status and returns nothing (callers there ignore it).
static bool dbg_protect(int pid, uint64_t addr, uint32_t len)
{
	struct cmd_proc_protect_packet pp = {pid, addr, len, 7 /* rwx */};
	if (!send_cmd(CMD_PROC_PROTECT, &pp, sizeof(pp))) return false;
	uint32_t status;
	if (!recv_all(&status, sizeof(status))) return false;
	return status == CMD_SUCCESS;
}

/* Align the range outwards to the 16 KiB PS5 page and send one page per CMD_PROC_PROTECT, so a
 * non-16 KiB-multiple length (e.g. the 0x33000 datasegment) cannot make the whole protect fail.
 * A refused page is logged with its offset, size and aligned total. */
static bool dbg_protect_range(int pid, uint64_t addr, uint32_t len)
{
	uint64_t start = addr & ~(uint64_t)(PS5_PAGE_SIZE - 1);
	uint64_t end = ((uint64_t)addr + len + PS5_PAGE_SIZE - 1) & ~(uint64_t)(PS5_PAGE_SIZE - 1);
	for (uint64_t at = start; at < end; at += PS5_PAGE_SIZE) {
		if (!dbg_protect(pid, at, PS5_PAGE_SIZE)) {
			LOG3("warn: dbg_protect page failed off/len/total", (uint32_t)(at - start), PS5_PAGE_SIZE,
			     (uint32_t)(end - start));
			return false;
		}
	}
	return true;
}

// 0x93d0
static uint64_t dbg_alloc(int pid, uint32_t len)
{
	struct cmd_proc_alloc_packet ap = {pid, len};
	uint64_t addr = 0;
	if (!send_cmd(CMD_PROC_ALLOC, &ap, sizeof(ap))) return 0;
	if (!recv_status_ok()) return 0;
	if (!recv_all(&addr, sizeof(addr))) return 0;
	return addr;
}

/* inlined into main @ 0x8c88..0x8dd3; the server sends the address even on failure */
static uint64_t dbg_alloc_hinted(int pid, uint64_t hint, uint32_t len)
{
	struct cmd_proc_alloc_hinted_packet ap = {pid, hint, len};
	uint64_t addr = 0;
	if (!send_cmd(CMD_PROC_ALLOC_HINTED, &ap, sizeof(ap))) return 0;
	bool ok = recv_status_ok();
	recv_all(&addr, sizeof(addr));
	return ok ? addr : 0;
}

static uint64_t rd64(uint64_t addr)
{
	uint64_t v = 0;
	dbg_read(PID, addr, &v, sizeof(v));
	return v;
}

/*
 * 0x9780 — pick the HUD/UI object the menu draws through. [GAME_HUD_LIST] holds a count (+0x1c) and an array
 * (+0x20) of entries; for the first 64, entry->+0x1348 is a candidate object. A candidate qualifies when the
 * string at [[[obj+0xc0]+0x48]+0x68] contains ",824569,"; its score is the u32 at [[[[obj+0xc0]+0x58]+0xd8]]+0xe0.
 * Highest score wins (later entries win ties); a best score below 10 means "not found".
 */
static uint64_t find_hud(void)
{
	uint64_t list = rd64(GAME_HUD_LIST);
	if (!list) return 0;
	uint32_t count = 0;
	dbg_read(PID, list + 0x1c, &count, sizeof(count));
	uint64_t entries = rd64(list + 0x20);
	if (!count) return 0;

	uint32_t best = 0;
	uint64_t hud = 0;
	for (uint64_t i = 0; i < count && i < 64; ++i, entries += 8) {
		uint64_t obj = rd64(rd64(entries) + 0x1348);
		if (!obj) continue;
		uint64_t desc = rd64(obj + 0xc0);
		if (!desc) continue;
		uint64_t info = rd64(desc + 0x48);
		if (!info) continue;
		char name[0x80];
		dbg_read(PID, rd64(info + 0x68), name, sizeof(name));
		name[sizeof(name) - 1] = 0;
		if (!strstr(name, ",824569,")) continue;

		uint32_t score = 0;
		uint64_t p = rd64(rd64(desc + 0x58) + 0xd8);
		if (p && (p = rd64(p)) != 0) score = (uint32_t)rd64(p + 0xe0);
		if (score >= best) {
			best = score;
			hud = obj;
		}
	}
	return best >= 10 ? hud : 0;
}

/* inlined into main @ 0x8820..0x89c4: pid of the (last) process named eboot.bin, or -1 */
static int find_eboot_pid(void)
{
	int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
	size_t len = 0;
	if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0) return -1;
	len += len >> 2;
	uint8_t *buf = malloc(len);
	if (!buf || sysctl(mib, 4, buf, &len, NULL, 0) != 0 || len < sizeof(struct kinfo_proc)) {
		free(buf);
		return -1;
	}
	int pid = -1;
	for (size_t off = 0;;) {
		struct kinfo_proc *kp = (struct kinfo_proc *)(buf + off);
		int size = kp->ki_structsize;
		if (size < (int)sizeof(struct kinfo_proc)) break;
		if (!strcmp(kp->ki_comm, "eboot.bin")) pid = kp->ki_pid;
		off += size;
		if (off + sizeof(struct kinfo_proc) > len) break;
	}
	free(buf);
	return pid;
}

static intptr_t resolve(const char *nid)
{
	intptr_t addr = kernel_dynlib_resolve(PID, 1, nid); /* libkernel */
	if (!addr) addr = kernel_dynlib_resolve(PID, 0x2001, nid); /* libkernel_sys */
	return addr;
}

/* What the 0x220-byte control block written to CTRL_ADDR holds (see the menu's ControlBlock). */
struct control_init {
	uint64_t magic;         /* +0x00 "BBSMENL2" */
	uint32_t stop;          /* +0x08 */
	uint32_t loaded;        /* +0x0c */
	uint64_t game_base;     /* +0x10 */
	uint64_t usleep;        /* +0x18 sceKernelUsleep */
	uint64_t image;         /* +0x20 menu image in the game */
	uint64_t image_size;    /* +0x28 */
	uint64_t orig_pad_cb;   /* +0x30 old [GAME_PAD_CALLBACK_SLOT] */
	uint64_t orig_acquire;  /* +0x38 GAME_ONACQUIRE_ORIG */
	uint8_t pad40[0xc0];    /* +0x40 probe area, used by the menu at run time */
	uint64_t hud;           /* +0x100 find_hud() */
	uint32_t pad_status;    /* +0x108 written by the menu at run time */
	uint32_t visual_magic;  /* +0x10c LEONIDA_VISUAL_MAGIC once the visual_sites pages are writable */
	uint8_t pad110[0x70];    /* +0x110..0x17f: tramp-teller, mark, watchdogs (main.c/bridge.c) */
	uint64_t libc_heap;      /* +0x180 Luau/libc-heap (in de image-allocatie), voor ol_libc_set_arena */
	uint64_t libc_heap_size; /* +0x188 grootte in bytes */
	uint8_t pad190[0x90];    /* +0x190..0x20f */
};
_Static_assert(sizeof(struct control_init) == 0x220, "control block");
_Static_assert(offsetof(struct control_init, libc_heap) == 0x180, "libc_heap offset");
_Static_assert(offsetof(struct control_init, libc_heap_size) == 0x188, "libc_heap_size offset");

static void put64(uint64_t addr, uint64_t v)
{
	dbg_write(PID, addr, &v, sizeof(v));
}

/* Het spel zet zijn eigen hookslots soms terug (gemeten: image en g_args stonden goed, maar de pad- en acquire-slot wezen niet meer
 * naar ons, en dan loopt er geen enkele tick). Controleer daarom na het schrijven wat er werkelijk staat en herstel het; meld het
 * resultaat in plaats van aan te nemen dat een schrijfactie gelukt is. De tickwatchdog doet hetzelfde elke seconde. */
static int hook_slots_ok(uint64_t image, int repair)
{
	int ok = 1;
	uint64_t want_pad = image + MENU_SYM_pad_hook, want_acq = image + MENU_SYM_acq_hook;
	if (rd64(GAME_PAD_CALLBACK_SLOT) != want_pad) {
		ok = 0;
		if (repair) {
			put64(GAME_PAD_CALLBACK_SLOT, want_pad);
			if (rd64(GAME_PAD_CALLBACK_SLOT) == want_pad) { LOG("pad slot hersteld"); ok = 1; }
			else LOG("warn: pad slot herstel mislukt");
		}
	}
	if (rd64(GAME_ONACQUIRE_SLOT) != want_acq) {
		ok = 0;
		if (repair) {
			put64(GAME_ONACQUIRE_SLOT, want_acq);
			if (rd64(GAME_ONACQUIRE_SLOT) == want_acq) { LOG("acq slot hersteld"); ok = 1; }
			else LOG("warn: acq slot herstel mislukt");
		}
	}
	return ok;
}

/* ---- tick watchdog: glue between the menu's counters, the hook slots and tick_watch.c -------------------------------------- */
static struct tickw g_tw;
static const char *g_tick_why = "";    /* the standing verdict as a sentence, appended to the relay's error answers */
static const char *tick_why(void) { return g_tick_why; }
static int g_menu_watch;               /* the menu in the game keeps the watchdog counters */
static uint32_t g_menu_div;            /* ... and this is its pad tick divider */
static int g_menu_padtick;             /* ... and pad_hook calls script_hook itself (menu flags & 1) */

/* Read-only: do both hook slots still point into the menu image? */
static int slots_good(uint64_t image)
{
	return rd64(GAME_PAD_CALLBACK_SLOT) == image + MENU_SYM_pad_hook && rd64(GAME_ONACQUIRE_SLOT) == image + MENU_SYM_acq_hook;
}

/* What the menu in the game is: its build stamp against the one embedded in this loader. Only an identical build has the symbol
 * offsets (MENU_SYM_*) and the watchdog words this loader assumes; a different one (the game kept an older menu while a newer loader
 * attached) is reported and left alone: a watchdog that writes force/relatch requests into a menu that does not know them is noise, and
 * the symbol offsets of the other build are not ours to read. Also logs the build line: stamp, flags, divider. */
static void menu_identify(uint64_t image)
{
	char theirs[48] = {0}, ours[48] = {0};
	uint32_t flags = 0;
	char m[128];
	g_menu_watch = 0; g_menu_div = 0; g_menu_padtick = 0;
	const uint8_t *emb = menu_elf_start;
	/* the embedded menu's stamp: the symbol is an offset in the image, the image is laid out as file offset == vaddr for .data/.rodata
	 * only after loading; so read the stamp from the running image and compare it with what this loader would have installed (its
	 * own copy of the same bytes), found through the program headers */
	const Elf64_Ehdr *eh = (const Elf64_Ehdr *)emb;
	const Elf64_Phdr *ph = (const Elf64_Phdr *)(emb + eh->e_phoff);
	for (uint64_t i = 0; i < eh->e_phnum; ++i) {
		if (ph[i].p_type != PT_LOAD) continue;
		uint64_t at = MENU_SYM_ol_build_stamp;
		if (at >= ph[i].p_vaddr && at + sizeof ours <= ph[i].p_vaddr + ph[i].p_filesz) {
			memcpy(ours, emb + ph[i].p_offset + (at - ph[i].p_vaddr), sizeof ours - 1);
			break;
		}
	}
	if (!dbg_read(PID, image + MENU_SYM_ol_build_stamp, theirs, sizeof theirs - 1) ||
	    !dbg_read(PID, image + MENU_SYM_ol_build_flags, &flags, sizeof flags)) {
		LOG("menu build: unreadable");
		return;
	}
	theirs[sizeof theirs - 1] = 0;
	snprintf(m, sizeof m, "menu build: %s, flags 0x%x (padtick %u, divider %u)", theirs, flags, flags & 1u, (flags >> 8) & 0xffffu);
	LOG(m);
	if (strcmp(theirs, ours) == 0) {
		g_menu_watch = 1;
		g_menu_div = (flags >> 8) & 0xffffu;
		g_menu_padtick = (flags & 1u) != 0;
		if (!(flags & 1u)) LOG("warn: this menu has no pad tick source (built without PADTICK): the tick will not run unless a lock hook is installed");
	} else {
		snprintf(m, sizeof m, "warn: the menu in the game is another build than this loader's (%s): tick watchdog off", ours);
		LOG(m);
	}
}

/* One watchdog step, called once a second from the bridge loop. Logs a verdict only when it changes (plus a heartbeat every minute so
 * a log tail always shows the tick state) and performs the actions the verdict asks for. */
static void tick_watch(uint64_t image)
{
	struct ctrl_watch w;
	struct tickw_sample sm = {0};
	static unsigned beat;
	memset(&w, 0, sizeof w);
	sm.read_ok = dbg_read(PID, CTRL_ADDR + CTRL_WATCH_OFF, &w, sizeof w);
	sm.has_watch = g_menu_watch;
	sm.ticks = w.ticks; sm.passed = w.passed; sm.calls = w.calls; sm.div = g_menu_div;
	sm.slots_ok = slots_good(image);
	unsigned act = tick_watch_step(&g_tw, &sm);
	g_tick_why = tick_watch_text(g_tw.verdict);
	if (act & TICKW_FIX_SLOTS) {
		int ok = hook_slots_ok(image, 1);
		LOG(ok ? "tick watch: hook slots written back" : "tick watch: warn: hook slots could not be written back");
	}
	if (act & TICKW_RELATCH) {
		uint32_t one = 1;
		dbg_write(PID, CTRL_ADDR + CTRL_WATCH_OFF + offsetof(struct ctrl_watch, relreq), &one, sizeof one);
		LOG3("tick watch: pad handle relatch requested, handle/lasth/relatch", w.handle, w.lasth, w.relatch);
	}
	if (act & TICKW_FORCE) {
		uint32_t one = 1;
		dbg_write(PID, CTRL_ADDR + CTRL_WATCH_OFF + offsetof(struct ctrl_watch, force), &one, sizeof one);
		LOG3("tick watch: tick forced, ticks/passed/calls", w.ticks, w.passed, w.calls);
	}
	if (g_tw.changed || ++beat % 60 == 0) {
		static const char *const name[] = {
			[TICKW_UNKNOWN] = "tick: measuring", [TICKW_OK] = "tick ok", [TICKW_SLOT] = "tick STALLED: slot reset",
			[TICKW_SILENT] = "tick STALLED: pad silent", [TICKW_GATE] = "tick STALLED: gate blocks", [TICKW_STUCK] = "tick STALLED: tick hangs",
			[TICKW_FEW] = "tick slow (divider)", [TICKW_NOREAD] = "tick: control page unreadable", [TICKW_BLIND] = "tick: not observable (other menu build)",
		};
		char m[96];
		snprintf(m, sizeof m, "%s, ticks/passed/calls", name[g_tw.verdict]);
		LOG3(m, w.ticks, w.passed, w.calls);
	}
	{
		/* De VISE-status elke seconde loggen (en zeker bij een sprong in ticks of code), zodat de
		 * laatste code vóór een crash in de log staat en niet alleen in het omgevallen spelproces. */
		static uint32_t last_vt, last_vc;
		static unsigned seen;
		uint32_t vt = 0, vc = 0;
		if (dbg_read(PID, CTRL_ADDR + 0x1a0u, &vt, sizeof vt)) {
			if (dbg_read(PID, CTRL_ADDR + 0x1a4u, &vc, sizeof vc)) {
				if (!seen || vt != last_vt || vc != last_vc || g_tw.changed || beat % 60 == 0) {
					LOG3("vise ticks/code", vt, vc, 0);
					seen = 1;
				}
				last_vt = vt; last_vc = vc;
			}
		}
	}
}

#ifdef OL_BRIDGE
/* Resident relay between /data/openleonida-menu-rpc/{request,response} and the menu's own mailbox.  The loader
 * only carries bytes: every reply is produced by ol_rpc_tick() inside the menu's script tick. */
#define BRIDGE_DIR "/data/openleonida-menu-rpc"
static bool bridge_rd(void *ctx, uint64_t off, void *buf, uint32_t len)
{
	struct cmd_proc_rw_packet rp = {PID, *(uint64_t *)ctx + off, len};
	return send_cmd(CMD_PROC_READ, &rp, sizeof(rp)) && recv_status_ok() && recv_all(buf, (int)len);
}
static bool bridge_wr(void *ctx, uint64_t off, const void *buf, uint32_t len)
{
	struct cmd_proc_rw_packet wp = {PID, *(uint64_t *)ctx + off, len};
	return send_cmd(CMD_PROC_WRITE, &wp, sizeof(wp)) && recv_status_ok() && send_all(buf, (int)len) && recv_status_ok();
}
/* Hold the same lock the Leonida ecosystem uses, so leonida-watch sees a loader is resident (waiting for the game, then running) and
 * does not keep sending more. Released only when this process exits. Besides the flock the file carries an owner record with a
 * heartbeat (lock_owner.c): a second loader reads it to tell a healthy loader (stop), an installing one (wait for it), and a wedged
 * one (kill it and take over) apart, instead of only ever giving up. */
#define LEO_LOCK "/data/leonida/loader.lock"
static struct lock_state g_lockst;

/* Is pid a loader of ours, and when did it start? The kernel's process table names a payload by its executable name; the start time
 * together with the pid is what identifies a process when pids are reused. Only a process named like this one is ever killed. */
static int g_self_comm_set;
static char g_self_comm[COMMLEN + 1];
static int proc_is_loader(int pid, long *start_s)
{
	int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
	struct kinfo_proc kp;
	size_t len = sizeof kp;
	memset(&kp, 0, sizeof kp);
	if (sysctl(mib, 4, &kp, &len, NULL, 0) != 0 || len < sizeof kp || kp.ki_pid != pid) return 0;
	if (!g_self_comm_set) {
		struct kinfo_proc me;
		int mm[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)getpid()};
		size_t ml = sizeof me;
		memset(&me, 0, sizeof me);
		if (sysctl(mm, 4, &me, &ml, NULL, 0) == 0 && ml >= sizeof me) { memcpy(g_self_comm, me.ki_comm, sizeof g_self_comm); g_self_comm_set = 1; }
	}
	if (!g_self_comm_set || strcmp(kp.ki_comm, g_self_comm) != 0) return 0;
	*start_s = (long)kp.ki_start.tv_sec;
	return 1;
}
static long lock_wall_s(void) { return (long)time(NULL); }
static int lock_self_pid(void) { return (int)getpid(); }
static int lock_kill(int pid) { return kill(pid, SIGKILL); }
static void lock_sleep_ms(unsigned ms) { usleep(ms * 1000u); }
static const struct lock_ops g_lock_ops = {mono_ms, lock_wall_s, lock_self_pid, proc_is_loader, lock_kill, lock_sleep_ms, LOG};
static int take_lock(void)
{
	return lock_take(&g_lockst, &g_lock_ops, NULL, LEO_LOCK, "/data/leonida");
}
/* SDK ps5/kernel.h process-copy API; the VO mailbox does not share the ps5debug socket. */
static bool vo_bridge_rd(void *ctx, uint64_t off, void *buf, uint32_t len)
{
	return kernel_proc_copyout(PID, (intptr_t)(*(uint64_t *)ctx + off), buf, len) == 0;
}
static bool vo_bridge_wr(void *ctx, uint64_t off, const void *buf, uint32_t len)
{
	return kernel_proc_copyin(PID, buf, (intptr_t)(*(uint64_t *)ctx + off), len) == 0;
}
#define CTRL_VISE_GO 0x198u        /* na bevestigde mailbox: menu mag de VISE-VM starten (types.h OL_CTRL_VISE_GO) */
#define CTRL_VISE_GO_MAGIC 0x56495345u /* "VISE" */

static int bridge_run(uint64_t image)
{
	static struct ol_bridge br;
	uint64_t box = image + MENU_SYM_ol_rpc_box;
#ifdef MENU_SYM_ol_vo_box
	uint64_t vo_box = image + MENU_SYM_ol_vo_box;
#else
	uint64_t vo_box = 0;   /* MINTICK-build: de VO-relay is dan niet gelinkt */
#endif
	char msg[0x80];
	memset(&br, 0, sizeof br);	/* static across game sessions: a relay cut off by a closing game must not linger */
	br.rd = bridge_rd; br.wr = bridge_wr; br.ctx = &box; br.dir = BRIDGE_DIR;
	br.root = "/";	/* the menu's file service reaches the whole filesystem, as Leonida v0.6 does */
	br.note = LOG;	/* diagnostics of the relay: first exchanges in full, errors always */
	br.why = tick_why;	/* a request the menu does not answer gets the watchdog's verdict in its error */
	mkdir(BRIDGE_DIR, 0777);
	LOG("bridge: start");
	remove(BRIDGE_DIR "/request");  /* drop any stale challenge so it cannot seed a new menu instance */
	remove(BRIDGE_DIR "/response");
	/* A half-finished exchange of an earlier loader (killed mid-request) must not linger in the box. */
	{
		int rr = ol_bridge_reset(&br);
		if (rr == 1) LOG("bridge: mailbox normalised");
		else if (rr < 0) {
			uint64_t m = 0;
			dbg_read(PID, box, &m, sizeof m);
			LOG3("bridge: mailbox magic lo/hi", (uint32_t)m, (uint32_t)(m >> 32), 0);
			LOG(rr == -2 ? "bridge: no OpenLeonida mailbox at the menu image" : "bridge: mailbox unreadable at start");
		}
		if (rr >= 0) {
			uint32_t go = CTRL_VISE_GO_MAGIC;
			dbg_write(PID, CTRL_ADDR + CTRL_VISE_GO, &go, sizeof go);
		}
	}
	memset(&g_tw, 0, sizeof g_tw);
	snprintf(msg, sizeof(msg), "bridge: mailbox 0x%lx, holding %s", box, LEO_LOCK);
	LOG(msg);
	lock_beat(&g_lockst, LOCK_ST_BRIDGE);
	uint32_t last_mark = 0xffffffffu;
	unsigned bridge_miss = 0;
	uint64_t next_watch = mono_ms();
	for (unsigned i = 0;; ++i) {
		if (i % 10 == 0 && find_eboot_pid() != PID) {
			vo_relay_stop();
			ol_bridge_abort(&br, "the game closed while the request was waiting");
			LOG("bridge: game gone, stopping");
			return 0;
		}
		if (i % 2 == 0) {
			/* De menu schrijft +/- 0x120 een markercode voor tp_start_floor; wij schrijven elke
			 * wijziging direct weg, zodat de laatste stap bekend is ook als het spel daarna valt. */
			uint32_t mark = 0xfffffffeu; /* sentinel: een mislukte dbg_read mag niet als 0 lezen */
			if (dbg_read(PID, CTRL_ADDR + 0x120, &mark, sizeof(mark)) && mark != last_mark) { last_mark = mark; LOG3("menu mark", mark, 0, 0); }
		}
		{
			/* VISE-laadcode (CTRL+0x1a0 ticks, +0x1a4 code) en arena-gebruik (+0x1a8 cur,
			 * +0x1ac peak, +0x1b0 grootte) elke ronde lezen en een wijziging direct loggen:
			 * zo staat de laatst bereikte code in de log als het spel kort daarna valt. */
			static uint32_t fast_vt, fast_vc, fast_cur, fast_peak, fast_size;
			static unsigned fast_seen;
			uint32_t pair[6] = {0, 0, 0, 0, 0, 0};
			if (dbg_read(PID, CTRL_ADDR + 0x1a0u, pair, sizeof pair)) {
				if (!fast_seen || pair[0] != fast_vt || pair[1] != fast_vc) {
					LOG3("vise ticks/code", pair[0], pair[1], 0);
					fast_vt = pair[0]; fast_vc = pair[1];
				}
				if (!fast_seen || pair[2] != fast_cur || pair[3] != fast_peak || pair[4] != fast_size) {
					LOG3("vise arena cur/peak/size", pair[2], pair[3], pair[4]);
					fast_cur = pair[2]; fast_peak = pair[3]; fast_size = pair[4];
				}
				fast_seen = 1;
			}
		}
		if (mono_ms() >= next_watch) { next_watch += 1000; lock_beat(&g_lockst, -1); tick_watch(image); }
		int r = ol_bridge_step(&br);
		if (r >= 0) bridge_miss = 0;
		else {
			/* De mailbox (-2: magic weg) kan even wegvallen terwijl het spel nog leeft (tijdens een teleport).
			 * Blijf de mark lezen in plaats van meteen te stoppen: anders missen we juist de markers die de
			 * crashfase aanwijzen. Een korte onderbreking telt niet mee zodra de mailbox terug is (bridge_miss
			 * gaat dan op nul). -1 (de ps5debug-stroom is uit de maat) herstelt niet door te wachten. */
			if (r == -2 && find_eboot_pid() == PID && ++bridge_miss < 400) { usleep(50000); continue; }
			vo_relay_stop();
			if (find_eboot_pid() != PID) {
				ol_bridge_abort(&br, "the game closed while the request was waiting");
				LOG("bridge: game gone, stopping");
			} else {
				ol_bridge_abort(&br, r == -2 ? "the menu has no mailbox any more" : "the game memory became unreachable");
				LOG(r == -2 ? "bridge: no OpenLeonida mailbox in this menu, stopping" : "bridge: game memory unreachable, stopping");
			}
			return 6;
		}
		vo_relay_step(&vo_box, vo_bridge_rd, vo_bridge_wr);
		usleep(50000);
	}
}
#endif

// 0x8820
/* Eén regel die zegt welke loader dit log schreef: bouwtijd, pid en de vlaggen waarmee hij gebouwd is. Elke run opent ermee, zodat twee loaders
 * in dezelfde logfile uit elkaar te houden zijn zonder dat elke regel een prefix nodig heeft. */
static void log_build(void)
{
	char m[256];
	snprintf(m, sizeof m, "loader build %s %s, pid %d, flags:"
#ifdef OL_BRIDGE
	         " BRIDGE"
#endif
#ifdef OL_NO_PPID_PATCH
	         " NOPATCH"
#endif
#ifdef OL_LOCK_HOOK
	         " LOCKHOOK"
#endif
#ifdef OL_SITE_STUB
	         " SITESTUB"
#endif
#ifdef OL_SELF_TELEPORT
	         " SELFTEST"
#endif
	         "", __DATE__, __TIME__, (int)getpid());
	LOG(m);
}

int main(void)
{
	char msg[0x100];

	log_build();
#ifdef OL_BRIDGE
	/* Resident waiter: hold the loader lock, then wait for GTA to appear, like v0.6. One loader at a time: a second send waits for an
	 * installing holder, replaces a wedged one, and stops next to a healthy one (lock_owner.c logs which). The game's pid is read after
	 * the lock is ours: waiting for the lock can take a while, and the game may have been restarted meanwhile. */
	if (!take_lock()) return 7;
	PID = find_eboot_pid();
	for (unsigned w = 0; PID < 0; ++w) {
		if (w == 0) LOG("waiting for GTA VI (holding loader lock)");
		lock_beat(&g_lockst, LOCK_ST_WAIT_GAME);
		usleep(1000000);
		PID = find_eboot_pid();
	}
	lock_beat(&g_lockst, LOCK_ST_INSTALL);
#else
	PID = find_eboot_pid();
	if (PID < 0) {
		LOG("game not running");
		return 1;
	}
#endif

	g_sock = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in sa = {0};
	sa.sin_family = AF_INET;
	sa.sin_port = htons(PS5DEBUG_PORT);
	sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (g_sock < 0 || connect(g_sock, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
		LOG("ps5debug not reachable on 744 - load ps5debug first");
		return 2;
	}
	snprintf(msg, sizeof(msg), "pid %d, ps5debug ok", PID);
	LOG(msg);
	/* De proloog van de native-lock, vroeg gelezen: dit is het kandidaat-haakpunt waar elke
	 * native-aanroep doorheen gaat. Zonder deze bytes is een inline haak niet verantwoord. */
	{
		uint32_t lockb[4] = {0};
		dbg_read(PID, GAME_NATIVE_LOCK, lockb, sizeof(lockb));
		LOG3("lock proloog 1/2", lockb[0], lockb[1], 0);
		LOG3("lock proloog 3/4", lockb[2], lockb[3], 0);
	}

	if (rd64(CTRL_ADDR) == CTRL_MAGIC) {
#ifdef OL_BRIDGE
		LOG("menu already loaded - attaching bridge only");
		{
			uint64_t img = rd64(CTRL_ADDR + 0x20);
			/* Eerst herstellen, dan pas meten: de image kan er staan terwijl het spel zijn
			 * hookslots heeft teruggezet, en dan meet je een dode tick die niets zegt. */
			LOG(hook_slots_ok(img, 1) ? "hook slots staan" : "warn: hook slots niet bevestigd");
			menu_identify(img);
			probe_menu(img);
			return bridge_run(img);
		}
#else
		LOG("menu already loaded - restart the game");
		return 0;
#endif
	}

	intptr_t fn_usleep = resolve("1jfXLRVzisc");          /* sceKernelUsleep */
	intptr_t fn_gettimeofday = resolve("ejekcaNQNq0");    /* sceKernelGettimeofday */
	intptr_t fn_utc_to_local = resolve("-o5uEDpN+oY");    /* sceKernelConvertUtcToLocaltime */

	/* Image size = highest PT_LOAD end, rounded up to 16 KiB. */
	const Elf64_Ehdr *eh = (const Elf64_Ehdr *)menu_elf_start;
	const Elf64_Phdr *ph = (const Elf64_Phdr *)(menu_elf_start + eh->e_phoff);
	uint64_t end = 0;
	for (uint64_t i = 0; i < eh->e_phnum; ++i)
		if (ph[i].p_type == PT_LOAD && ph[i].p_vaddr + ph[i].p_memsz > end) end = ph[i].p_vaddr + ph[i].p_memsz;
	uint32_t image_size = ((uint32_t)end + 0x3fff) & ~0x3fffu;

	/* The debug server's allocation replies are not always reliable: a second request in the same process
	 * can come back as garbage (seen: 0x229). Validate and retry, and never patch the game with a bad
	 * trampoline - that writes hooks into low memory and kills GTA. */
	/* Image en Luau/libc-heap als aparte dbg_alloc-blokken: één blok van image_size + heap
	 * (3,7-4,8 MiB) weigerde de debugserver (IMAGE 0x0, alloc failed), terwijl 0x310000 eerder
	 * nog paste. De ctrl-page gaat via dbg_alloc_hinted op CTRL_ADDR (5 allocaties totaal). */
	uint64_t tramp = 0, ext = 0, image = 0, heap = 0;
	for (int i = 0; i < 3; ++i) {
		uint64_t a = dbg_alloc(PID, 0x4000);
		if (a >= 0x4000 && !(a & 0xfff)) { tramp = a; break; }
	}
	for (int i = 0; i < 3; ++i) {
		uint64_t a = dbg_alloc(PID, EXT_SIZE);
		if (a >= 0x4000 && !(a & 0xfff) && a != tramp) { ext = a; break; }
	}
	for (int i = 0; i < 3; ++i) {
		uint64_t a = dbg_alloc(PID, image_size);
		if (a >= 0x4000 && !(a & 0xfff) && a != tramp && a != ext) { image = a; break; }
	}
	/* Heap in een eigen hinted dbg_alloc op een vrije hoge VA-plek: plain dbg_alloc (de arena)
	 * weigerde 1 MiB en raakte daarna uit de pas (garbage-replies), terwijl de image-alloc van
	 * 2,6 MiB wel slaagde. Hinted omzeilt de arena en werkt aantoonbaar voor de ctrl-page. */
	uint32_t libc_heap_size = 0;
	for (int i = 0; i < 3; ++i) {
		uint64_t a = dbg_alloc_hinted(PID, CTRL_ADDR + 0x1000000ull, LIBC_HEAP_SIZE);
		int ok = a >= 0x4000 && !(a & 0xfff) && a != tramp && a != ext && a != image &&
		         !(image && a < image + image_size && a + LIBC_HEAP_SIZE > image) &&
		         !(a < CTRL_ADDR + CTRL_PAGE_SIZE && a + LIBC_HEAP_SIZE > CTRL_ADDR);
		LOG3("heap hinted hi/lo/ok", (uint32_t)(a >> 32), (uint32_t)a, (uint32_t)ok);
		if (ok) { heap = a; libc_heap_size = LIBC_HEAP_SIZE; break; }
	}
	uint64_t ctrl = dbg_alloc_hinted(PID, CTRL_ADDR, CTRL_PAGE_SIZE);
	uint64_t libc_heap = heap;

	snprintf(msg, sizeof(msg), "IMAGE 0x%lx T 0x%lx ext 0x%lx heap 0x%lx size 0x%x ctrl 0x%lx", image, tramp, ext, libc_heap, libc_heap_size, ctrl);
	LOG(msg);
	if (!image || !tramp || !ext || !ctrl || !heap) {
		LOG("alloc failed");
		return 3;
	}
	if (ctrl != CTRL_ADDR) {
		LOG("control page did not land at 0x9200000000 - cannot continue");
		return 4;
	}
	if ((libc_heap & 0xfff) ||
	    (libc_heap < CTRL_ADDR + CTRL_PAGE_SIZE && libc_heap + libc_heap_size > CTRL_ADDR)) {
		LOG("heap allocation invalid - not patching");
		return 5;
	}
	if (tramp > 0x7f000000) { /* the hooked call site must reach it with a rel32 */
		LOG("trampoline out of rel32 reach");
		return 5;
	}
	if (tramp < 0x4000) { /* the debug server hands out blocks from a low base; anything below that is garbage */
		LOG("trampoline allocation invalid - not patching");
		return 5;
	}
	if (!dbg_protect_range(PID, image, image_size)) LOG("warn: image protect failed");
	(void)dbg_protect_range(PID, libc_heap, libc_heap_size);
	(void)dbg_protect_range(PID, ctrl, CTRL_PAGE_SIZE);
	(void)dbg_protect_range(PID, tramp, 0x4000);

	/* Unlock the eboot text pages holding the menu's post-effect toggle sites (visual_sites.h), one
	   16 KiB protect per distinct page.  The menu writes them only when visual_magic below is set. */
	uint32_t visual_pages = 0, visual_failed = 0;
	for (uint32_t i = 0; i < VISUAL_SITE_COUNT; ++i) {
		uint64_t page = (GAME_IMAGE_BASE + visual_sites[i].offset) & ~(uint64_t)(VISUAL_PAGE_SIZE - 1);
		bool seen = false;
		for (uint32_t j = 0; j < i && !seen; ++j)
			seen = ((GAME_IMAGE_BASE + visual_sites[j].offset) & ~(uint64_t)(VISUAL_PAGE_SIZE - 1)) == page;
		if (seen) continue;
		++visual_pages;
		if (!dbg_protect(PID, page, VISUAL_PAGE_SIZE)) ++visual_failed;
	}
	if (visual_pages && !visual_failed) LOG("visual pages unlocked");

	/* Build the image locally: copy PT_LOAD file contents, apply R_X86_64_RELATIVE relocations. */
	uint8_t *local = calloc(1, image_size);
	for (uint64_t i = 0; i < eh->e_phnum; ++i)
		if (ph[i].p_type == PT_LOAD) memcpy(local + ph[i].p_vaddr, menu_elf_start + ph[i].p_offset, ph[i].p_filesz);
	const Elf64_Shdr *sh = (const Elf64_Shdr *)(menu_elf_start + eh->e_shoff);
	for (uint64_t i = 0; i < eh->e_shnum; ++i) {
		if (sh[i].sh_type != SHT_RELA) continue;
		for (uint64_t off = sh[i].sh_offset; off < sh[i].sh_offset + sh[i].sh_size; off += sizeof(Elf64_Rela)) {
			const Elf64_Rela *r = (const Elf64_Rela *)(menu_elf_start + off);
			if (ELF64_R_TYPE(r->r_info) == R_X86_64_RELATIVE) *(uint64_t *)(local + r->r_offset) = image + r->r_addend;
		}
	}
	if (!dbg_write_image(PID, image, local, image_size)) {
		free(local);
		LOG("image write failed");
		return 3;
	}
	/* local blijft leven: magic_check() herstelt hieruit het datasegment als het spel het vóór de bridge wiste. */
	{
		uint64_t m = 0;
		dbg_read(PID, image + MENU_SYM_ol_rpc_box, &m, sizeof m);
		LOG3("image mailbox magic lo/hi", (uint32_t)m, (uint32_t)(m >> 32), 0);
		if (m != OL_RPC_MAGIC) LOG("warn: mailbox magic missing after image write");
	}
	(void)magic_check("write", image, local, eh, ph, 0);

	put64(CTRL_ADDR + 0x800, ext);

	/* The HUD list is empty until the game is actually in gameplay. A resident loader attaches the
	 * instant eboot.bin appears (still loading), so wait for the HUD before activating the menu -
	 * without it acq_hook gates gfx_tick off and the menu never draws. ~180 s cap, then go anyway. */
	uint64_t hud = 0;
	for (int w = 0; w < 360 && !(hud = find_hud()); ++w) {
		if (w == 0) LOG("waiting for in-game HUD");
		lock_beat(&g_lockst, LOCK_ST_HUD);
		if (find_eboot_pid() != PID) { LOG("game gone while waiting for HUD"); return 8; }
		usleep(500000);
	}
	snprintf(msg, sizeof(msg), "hud 0x%lx", hud);
	LOG(msg);
	(void)magic_check("hud", image, local, eh, ph, 0);

	struct control_init cb;
	memset(&cb, 0, sizeof(cb));
	cb.magic = CTRL_MAGIC;
	cb.game_base = GAME_IMAGE_BASE;
	cb.usleep = fn_usleep;
	cb.image = image;
	cb.image_size = image_size;
	cb.libc_heap = libc_heap;
	cb.libc_heap_size = libc_heap_size;
	cb.orig_pad_cb = rd64(GAME_PAD_CALLBACK_SLOT);
	cb.orig_acquire = GAME_ONACQUIRE_ORIG;
	cb.hud = hud;
	cb.visual_magic = visual_pages && !visual_failed ? LEONIDA_VISUAL_MAGIC : 0;
	dbg_write(PID, CTRL_ADDR, &cb, sizeof(cb));

	/* Menu globals the menu cannot resolve itself. */
	put64(image + MENU_SYM_g_orig, cb.orig_pad_cb);
	put64(image + MENU_SYM_g_args, CTRL_ADDR);
	put64(image + MENU_SYM_g_fnGettimeofday, fn_gettimeofday);
	put64(image + MENU_SYM_g_fnUtcToLocal, fn_utc_to_local);
	put64(image + MENU_SYM_g_acq_orig, GAME_ONACQUIRE_ORIG);

	/* Hook 1: pad callback. */
	put64(GAME_PAD_CALLBACK_SLOT, image + MENU_SYM_pad_hook);

	/* Hook 2: OnAcquire. */
	if (rd64(GAME_ONACQUIRE_SLOT) != GAME_ONACQUIRE_ORIG) LOG("warn: OnAcquire slot mismatch");
	put64(GAME_ONACQUIRE_SLOT, image + MENU_SYM_acq_hook);
	/* Lees terug in plaats van aan te nemen: het spel zet zijn slots soms zelf terug. */
	LOG(hook_slots_ok(image, 1) ? "hook slots staan" : "warn: hook slots niet bevestigd");
	(void)magic_check("slots", image, local, eh, ph, 1);
	menu_identify(image);
	(void)magic_check("identify", image, local, eh, ph, 1);

	/* Hook 3: elke `call GAME_NATIVE_LOCK` in PLAYER_PED_ID.  Eén site bleek niet genoeg: de
	 * trampoline werd nooit uitgevoerd (teller bleef 0) terwijl de patch er wel stond, dus het
	 * spel bereikt LOCK via een ander pad in dezelfde functie. Daarom patchen we alle sites in
	 * de eerste 0x400 bytes; elke site springt naar dezelfde trampoline. */
	uint8_t code[0x400];
	dbg_read(PID, GAME_PLAYER_PED_ID, code, sizeof(code));
	int site = -1, sites = 0;
	for (int i = 0; i < (int)sizeof(code) - 5; ++i)
		if (code[i] == 0xe8 && (int64_t)GAME_PLAYER_PED_ID + i + 5 + *(int32_t *)(code + i + 1) == GAME_NATIVE_LOCK) {
			if (site < 0) site = i;
			++sites;
		}
	g_ppid_site = site;
	{
		char m[96];
		int n = 0;
		const char *pre = "ppid call sites found: ";
		while (*pre) m[n++] = *pre++;
		char d[8]; int k = 0;
		if (!sites) d[k++] = '0';
		for (int v = sites; v; v /= 10) d[k++] = (char)('0' + v % 10);
		while (k) m[n++] = d[--k];
		m[n] = 0;
		LOG(m);
	}
	if (site < 0) {
		LOG("warn: PPID call site not found");
	} else {
		/* T+0: inc qword [CTRL_ADDR+0x110] - bewijst dat de trampoline daadwerkelijk loopt;
		 *      push rdi; call [rip+0x32] (-> T+0x40 = script_hook); pop rdi; jmp GAME_NATIVE_LOCK.
		 * De teller staat in het controleblok, niet in de menu-image, zodat hij ook leesbaar is
		 * als de menu zelf niets doet. */
		uint8_t stub[20] = {0x48, 0xff, 0x05, 0, 0, 0, 0, 0x57, 0xff, 0x15, 0x32, 0x00, 0x00, 0x00, 0x5f, 0xe9};
		int32_t inc_disp = (int32_t)((CTRL_ADDR + 0x110) - (tramp + 7));
		memcpy(stub + 3, &inc_disp, sizeof(inc_disp));
		int32_t rel = (int32_t)(GAME_NATIVE_LOCK - (tramp + sizeof(stub)));
		memcpy(stub + 15, &rel, sizeof(rel));
		dbg_write(PID, tramp, stub, sizeof(stub));
		put64(tramp + 0x40, image + MENU_SYM_script_hook);
#ifdef OL_NO_PPID_PATCH
		/* Isolatieproef: image en hooks wel, de code-patch niet. Blijft het spel nu leven,
		 * dan komt de crash van het schrijven in de codepagina en niet van de installatie. */
		LOG("ppid patch overgeslagen (isolatieproef)");
#else
		for (int i = 0; i < (int)sizeof(code) - 5; ++i)
			if (code[i] == 0xe8 && (int64_t)GAME_PLAYER_PED_ID + i + 5 + *(int32_t *)(code + i + 1) == GAME_NATIVE_LOCK) {
				int32_t r2 = (int32_t)(tramp - (GAME_PLAYER_PED_ID + i + 5));
				dbg_write(PID, GAME_PLAYER_PED_ID + i + 1, &r2, sizeof(r2));
			}
		tramp_sites_patched = (uint32_t)sites;
		g_tramp_hits_addr = CTRL_ADDR + 0x110;
#endif
	}
	(void)magic_check("ppid", image, local, eh, ph, 1);

#ifdef OL_SITE_STUB
	/* v0.6-vorm: de stub staat op de call-site zelf, geen aparte trampoline.
	 *   57            push rdi
	 *   e8 rel32      call script_hook        (vanaf site+6, wijst naar onze image)
	 *   5f            pop rdi
	 *   e9 rel32      jmp GAME_NATIVE_LOCK    (vanaf site+12)
	 * Samen 12 van de 13 beschikbare bytes; de dertiende blijft staan als nop-ruimte.
	 * Het originele `call GAME_NATIVE_LOCK` (5 bytes) verdwijnt hiermee, precies zoals v0.6 doet. */
	{
		uint8_t code2[0x400];
		dbg_read(PID, GAME_PLAYER_PED_ID, code2, sizeof(code2));
		int site2 = -1;
		for (int i = 0; i < (int)sizeof(code2) - 5 && site2 < 0; ++i)
			if (code2[i] == 0xe8 && (int64_t)GAME_PLAYER_PED_ID + i + 5 + *(int32_t *)(code2 + i + 1) == GAME_NATIVE_LOCK)
				site2 = i;
		if (site2 < 0) {
			LOG("warn: geen call-site voor de site-stub");
		} else {
			uint64_t at = GAME_PLAYER_PED_ID + site2;
			uint8_t stub2[13];
			dbg_read(PID, at, stub2, sizeof(stub2));          /* bewaar wat er staat, voor de zekerheid */
			uint8_t out[13] = {0x57, 0xe8, 0, 0, 0, 0, 0x5f, 0xe9, 0, 0, 0, 0, stub2[12]};
			int32_t to_hook = (int32_t)((image + MENU_SYM_script_hook) - (at + 6));
			memcpy(out + 2, &to_hook, sizeof(to_hook));
			int32_t to_lock = (int32_t)(GAME_NATIVE_LOCK - (at + 12));
			memcpy(out + 8, &to_lock, sizeof(to_lock));
			if (!dbg_protect_range(PID, at, 0x2000)) LOG("warn: site stub protect failed");
			dbg_write(PID, at, out, sizeof(out));
			{
				uint32_t chk[4] = {0};
				dbg_read(PID, at, chk, sizeof(chk));
				LOG3("site stub bytes 1/2", chk[0], chk[1], (uint32_t)site2);
			}
			LOG("site stub geplaatst");
		}
	}
#endif
#ifdef OL_LOCK_HOOK
	/* Echte inline haak op GAME_NATIVE_LOCK. De proloog is gemeten:
	 *   55                    push rbp
	 *   48 89 e5              mov rbp, rsp
	 *   41 57 41 56 41 55 41 54 push r15..r12
	 *   53 50                 push rbx, push rax
	 * Dat is precies 14 bytes en dus een veilige grens: veertien bytes overschrijven met
	 *   ff 25 00 00 00 00 | <8-byte trampoline>
	 * en de trampoline voert die veertien bytes zelf uit, telt mee, roept script_hook aan en
	 * springt terug naar LOCK+14. Zo draait de tick in de native-aanroep zelf.
	 *
	 * NIET VEILIG: deze trampoline bewaart alleen de 14 proloog-pushes. script_hook is een volledige C-tick (AVX2) en
	 * clobbert rax/rcx/rdx/rsi/rdi/r8-r11 + ymm0-15, terwijl de beller van GAME_NATIVE_LOCK zijn argumenten nog in die
	 * registers heeft. De eerstvolgende native call valt daarna om (console 21-12 17:51: 'lock hook geplaatst' -> probe
	 * las g_args/hookPos 0, slots 0, ppid-opcode 0, game gone). Een menu met pad-tick (flags & 1) draait de tick al in
	 * pad_hook (pad.c:862); daar wordt deze haak overgeslagen. */
	if (g_menu_padtick) {
		LOG("lock hook overgeslagen (menu heeft pad-tick)");
	} else
	{
		uint8_t saved[14];
		dbg_read(PID, GAME_NATIVE_LOCK, saved, sizeof(saved));
		if (saved[0] == 0x55 && saved[1] == 0x48 && saved[2] == 0x89 && saved[3] == 0xe5 && saved[4] == 0x41) {
			uint8_t t[32];
			uint8_t inc[7] = {0x48, 0xff, 0x05, 0, 0, 0, 0};
			int32_t inc_disp = (int32_t)((tramp + 0x100) - (tramp + 7));
			memcpy(inc + 3, &inc_disp, sizeof(inc_disp));
			memcpy(t, inc, sizeof(inc));
			memcpy(t + 7, saved, sizeof(saved));
			/* call qword [rip+disp]: na deze instructie staat RIP op tramp+27, doel is tramp+0x40,
			 * dus disp = 0x40 - 27 = 0x25. */
			uint8_t call[6] = {0xff, 0x15, 0x25, 0x00, 0x00, 0x00};
			memcpy(t + 21, call, sizeof(call));
			uint8_t jmpb[5] = {0xe9, 0, 0, 0, 0};
			int32_t back = (int32_t)((GAME_NATIVE_LOCK + 14) - (tramp + 32));
			memcpy(jmpb + 1, &back, sizeof(back));
			memcpy(t + 27, jmpb, sizeof(jmpb));
			dbg_write(PID, tramp, t, sizeof(t));
			put64(tramp + 0x40, image + MENU_SYM_script_hook);
			uint8_t entry[14] = {0xff, 0x25, 0x00, 0x00, 0x00, 0x00};
			memcpy(entry + 6, &tramp, sizeof(tramp));
			if (!dbg_protect_range(PID, GAME_NATIVE_LOCK, 0x2000)) LOG("warn: lock hook protect failed");
			dbg_write(PID, GAME_NATIVE_LOCK, entry, sizeof(entry));
			LOG("lock hook geplaatst");
			g_tramp_hits_addr = tramp + 0x100;
		} else {
			LOG("warn: lock-proloog onverwacht, geen haak");
		}
	}
#endif
	(void)magic_check("lockhook", image, local, eh, ph, 1);
	LOG("menu installed: L3 + Square");
	(void)magic_check("installed", image, local, eh, ph, 1);
	probe_menu(image);
	if (!magic_check("prebridge", image, local, eh, ph, 1)) LOG("warn: mailbox nog steeds weg vlak voor bridge");
#ifdef OL_SELF_TELEPORT
	/* Zelftest: zet na twintig seconden een teleport naar het dek klaar, zodat de
	 * teleportroute te meten is zonder het bestandskanaal. */
	{
		float dst[3] = {-2139.20f, -5542.18f, 5.08f};   /* veilige straat uit de opgeslagen locatie "gh" */
		usleep(20000000);
		dbg_write(PID, CTRL_ADDR + 0x134, dst, sizeof(dst));
		uint32_t one = 1;
		dbg_write(PID, CTRL_ADDR + 0x130, &one, sizeof(one));
		LOG("zelftest: teleport naar dek gezet");
	}
#endif
#ifdef OL_BRIDGE
	return bridge_run(image);
#else
	return 0;
#endif
}