"""Mission Replay second layer (src/replay_more.c): pins addresses, strings, tables and the queue state machine
against the v0.6 menu-ELF and runs the logic on a host driver with synthetic game memory.
ELF: LEONIDA06_MENU_ELF or ~/.hermes/cache/scratch/leonida06-menu.elf (ELF-dependent tests skip without it)."""
import json
import os
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
REPO = HERE.parent.parent
ELF = pathlib.Path(os.environ.get('LEONIDA06_MENU_ELF', pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'))
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000
CC = ['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-I' + str(SRC)]

DRIVER = r"""
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "replay_more.h"
static struct { uint64_t base; uint8_t* p; unsigned n; } reg[16]; static int nreg;
static int rd(uint64_t a, void* o, unsigned n) {
    for (int i = 0; i < nreg; ++i) if (a >= reg[i].base && a + n <= reg[i].base + reg[i].n) { memcpy(o, reg[i].p + (a - reg[i].base), n); return 1; }
    memset(o, 0, n); return 0;
}
uint64_t fx_read64(uintptr_t a) { uint64_t v; rd(a, &v, 8); return v; }
uint32_t fx_read32(uintptr_t a) { uint32_t v; rd(a, &v, 4); return v; }
static uint64_t pid_ret = 0x77, probe_ret; static int ncall; static uintptr_t hs[4]; static uint64_t arg0[4]; static int slots[4];
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4]) {
    if (ncall < 4) { hs[ncall] = h; slots[ncall] = n; arg0[ncall] = n ? a[0] : 0; } ++ncall;
    out[0] = h == RM_NATIVE_PLAYER_ID ? pid_ret : probe_ret; out[1] = out[2] = out[3] = 0;
}
static void load(void) {
    char* line = malloc(400000);
    while (fgets(line, 400000, stdin)) {
        char* sp = strchr(line, ' '); if (!sp) continue; *sp = 0; unsigned n = 0; uint8_t* b = malloc(200000);
        for (char* q = sp + 1; q[0] && q[1] && q[0] != '\n'; q += 2) { char t[3] = {q[0], q[1], 0}; b[n++] = (uint8_t)strtoul(t, 0, 16); }
        reg[nreg].base = strtoull(line, 0, 16); reg[nreg].p = b; reg[nreg].n = n; ++nreg;
    }
    free(line);
}
static void pq(const RmState* s) { printf("|st=%d cur=%d iss=%d cnt=%d msg=%d key=%x row=%d", s->state, s->cursor, s->issued, s->count, s->msg, s->key, s->row); }
static int rdy_val; static int rdy_calls;
static int rdy(const RmState* s, int idx, void* ctx) { (void)s; (void)ctx; ++rdy_calls; return idx == rdy_val; }
static void entries(const RmState* s) { for (int i = 0; i < s->count; ++i) printf("|%d:%x", s->e[i].kind, s->e[i].key); }

static int mode_mem(void) {
    load();
    uint64_t k0 = 0x1122334455667788ull, k1 = 0x99aabbccddeeff00ull;
    printf("flag|%d|%d\n", rm_flag_exists(k0, k1), rm_flag_exists(k0 + 1, k1));
    printf("save|%d|%d\n", rm_save_value(k0, k1), rm_save_value(k0, k1 ^ 1));
    uint64_t k[2] = {0, 0}; uint8_t ch = 0;
    uintptr_t o = rm_save_scan(0x5555, k, &ch);
    printf("scan|%lx|%lx|%lx|%d\n", (unsigned long)o, (unsigned long)k[0], (unsigned long)k[1], ch);
    o = rm_save_scan(0x6666, k, &ch); printf("scanmiss|%lx\n", (unsigned long)o);
    printf("story|%lx|%lx\n", (unsigned long)rm_story_object(0x1234), (unsigned long)rm_story_object(0x1235));
    printf("marker|%d|%d|%d|%d\n", rm_marker_found(0x7777, 0), rm_marker_found(0x7778, 0), rm_marker_found(0x7779, 0x8888), rm_marker_found(0x7780, 0x8888));
    RmState s; rm_init(&s); memset(s.e, 0, sizeof s.e); s.count = 5; s.k[0] = k0; s.k[1] = k1;
    s.e[0].kind = 0; s.e[0].key = 0x9001;  /* stat word 0x00: ready (bit7 clear) */
    s.e[1].kind = 0; s.e[1].key = 0x9002;  /* stat word 0x80: not ready */
    s.e[2].kind = 3; s.e[2].key = 0x1234;  /* story byte +0x12 == 0: ready */
    s.e[3].kind = 1; s.e[3].key = 0;       /* flag table hit */
    s.e[4].kind = 2; s.e[4].key = 0x9003;  /* stat word 1: ready */
    printf("ready");
    for (int i = 0; i < 5; ++i) printf("|%d", rm_entry_ready(&s, i));
    printf("\n");
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "mem")) return mode_mem();
    printf("hash|%llx|%llx|%llx|%llx\n", (unsigned long long)rm_key_hash(0, 0), (unsigned long long)rm_key_hash(1, 2),
           (unsigned long long)rm_key_hash(0x1122334455667788ull, 0x99aabbccddeeff00ull),
           (unsigned long long)rm_key_hash(~0ull, ~0ull));
    int f; uint32_t p;
    p = rm_partner(0x030b538du, &f); printf("partner|%x|%d", p, f);
    p = rm_partner(0xff79e6ecu, &f); printf("|%x|%d", p, f);
    p = rm_partner(0x12345678u, &f); printf("|%x|%d\n", p, f);
    for (int i = 0; i < rm_message_count(); ++i) printf("m|%d|%s\n", i, rm_message(i));
    for (int i = 0; i < 8; ++i) printf("l|%d|%s\n", i, rm_log(i));
    printf("gate|%d|%d|%d|%d|%d|%d\n", rm_character_gate(0, 0), rm_character_gate(1, 1), rm_character_gate(1, 0),
           rm_character_gate(2, 1), rm_character_gate(2, 0), rm_character_gate(3, 0));
    printf("win|%d|%d|%d|%d|%d|%d\n", rm_time_window_ok(6, 20, 5), rm_time_window_ok(6, 20, 6), rm_time_window_ok(6, 20, 20),
           rm_time_window_ok(22, 4, 23), rm_time_window_ok(22, 4, 3), rm_time_window_ok(22, 4, 12));
    printf("reload|%d|%d|%d|%d\n", rm_reload_decision(1, 1), rm_reload_decision(1, 4), rm_reload_decision(1, 0), rm_reload_decision(0, 2));
    printf("start|%d|%d|%d|%d|%d|%d|%d|%d\n", rm_start_decision(1, 0, 3, 0), rm_start_decision(0, 2, 3, 0), rm_start_decision(0, 0, 3, 0),
           rm_start_decision(0, 0, 4, 4), rm_start_decision(0, 0, 3, (int32_t)0x80000000), rm_start_decision(0, 0, 1, 0),
           rm_start_decision(0, 0, 6, 0), rm_start_decision(0, 0, 2, 0));
    printf("restore|%d|%d|%d|%d|%d\n", rm_restore_decision(0, 0, 0), rm_restore_decision(4, 1, 5), rm_restore_decision(1, 1, 5),
           rm_restore_decision(1, 1, 0), rm_restore_decision(2, 0, 9));
    printf("ready|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d\n", rm_ready_value(0, -1, 0, 0), rm_ready_value(0, 0, 0, 0), rm_ready_value(0, 0x80, 0, 0),
           rm_ready_value(2, 1, 0, 0), rm_ready_value(2, 0, 0, 0), rm_ready_value(5, 0, 0, 0), rm_ready_value(5, 0x400, 0, 0),
           rm_ready_value(3, 0, 0, 0), rm_ready_value(3, 0, 1, 0), rm_ready_value(3, 0, -1, 0), rm_ready_value(1, 0, 0, 1), rm_ready_value(1, 0, 0, 0));
    pid_ret = 0x77; probe_ret = RM_PROBE_JASON; int j1 = rm_is_jason();
    probe_ret = 5; int j0 = rm_is_jason();
    printf("jason|%d|%d|%d|%lx|%d|%lx|%d|%lx\n", j1, j0, ncall, (unsigned long)hs[0], slots[0], (unsigned long)hs[1], slots[1], (unsigned long)arg0[1]);

    RmState s; rm_init(&s);
    RmStory st[3] = {{0x1111, 1, 1, 0}, {0x2222, 0, 1, 0}, {0x3333, 1, 0, 0}};
    RmBuild b = {7, 0xaaaa, 0x400, 1, 0xbbbb, 0x0, 1, 3, 1, 0, 1, 0x80, 0x11, st, 3, 0, 0, 0, 0};
    int len = rm_build_queue(&s, &b);
    printf("build|%d", len); pq(&s); entries(&s); printf("|w%x/%x\n", s.word0, s.word1);
    RmState s2; RmBuild b2;
    rm_init(&s2); b2 = b; b2.chars = 2; b2.jason = 1; len = rm_build_queue(&s2, &b2); printf("build_lucia|%d", len); pq(&s2); printf("\n");
    rm_init(&s2); b2 = b; b2.partner_word = -1; len = rm_build_queue(&s2, &b2); printf("build_nostory|%d", len); pq(&s2); printf("\n");
    RmStory cool[1] = {{0x4444, 1, 0, 1}};
    rm_init(&s2); b2 = b; b2.story = cool; b2.nstory = 1; len = rm_build_queue(&s2, &b2); printf("build_cool|%d", len); pq(&s2); printf("\n");
    rm_init(&s2); b2 = b; b2.has_window = 1; b2.win_a = 6; b2.win_b = 20; b2.now = 3; len = rm_build_queue(&s2, &b2); printf("build_time|%d", len); pq(&s2); printf("\n");
    rm_init(&s2); b2 = b; b2.backup = 0; b2.chars = 0; b2.stat = 0x400; b2.partner_found = 0; b2.entry_found = 0;
    len = rm_build_queue(&s2, &b2); printf("build_min|%d", len); entries(&s2); printf("|w%x/%x\n", s2.word0, s2.word1);
    int pushed = 0; for (int i = 0; i < 14; ++i) pushed += rm_push(&s2, 2, i);
    printf("full|%d|%d|%d\n", s2.count, pushed, rm_push(&s2, 2, 99));

    RmAct a; RmState r; rm_init(&r);
    r.count = 2; r.e[0].kind = 2; r.e[0].key = 5; r.e[1].kind = 4; r.e[1].key = 6; r.state = 1; r.row = 3; r.key = 6;
    rm_step_run(&r, 100, 0, &a); printf("run1|%d|%d|%d|%d|%d", a.do_call, a.idx, a.flag, a.log, a.logarg); pq(&r); printf("|stamp=%u\n", r.stamp);
    rm_step_run(&r, 110, 0, &a); printf("run2|%d|%d", a.do_call, a.ended); pq(&r); printf("\n");
    rm_step_run(&r, 140, 1, &a); printf("run3|%d|%d|%d", a.do_call, r.e[0].done, r.cursor); pq(&r); printf("\n");
    rm_step_run(&r, 141, 0, &a); printf("run4|%d|%d", a.do_call, a.idx); pq(&r); printf("\n");
    rm_step_run(&r, 142, 1, &a); rm_step_run(&r, 143, 0, &a); printf("run5"); pq(&r); printf("|stamp=%u\n", r.stamp);
    RmState q; rm_init(&q); q.count = 1; q.e[0].kind = 2; q.state = 1; q.issued = 1; q.stamp = 100; q.row = 3;
    rm_step_run(&q, 130, 0, &a); printf("wait|%d|%d", a.log, a.ended); pq(&q); printf("\n");
    rm_step_run(&q, 131, 0, &a); printf("refuse|%d|%d|%d", a.log, a.logarg, a.ended); pq(&q); printf("|shown=%d\n", q.shown);

    RmState m; rm_init(&m); m.state = 2; m.stamp = 1000; m.has_backup = 0; int r1, r2, r3, r4;
    r1 = rm_step_marker(&m, 1001, 0, 1);
    r2 = rm_step_marker(&m, 1015, 0, 0);
    r3 = rm_step_marker(&m, 1000 + 450, 0, 0);
    printf("mk|%d|%d|%d|st=%d\n", r1, r2, r3, m.state);
    r4 = rm_step_marker(&m, 1000 + 465, 0, 0); printf("mk_none|%d", r4); pq(&m); printf("\n");
    rm_init(&m); m.state = 2; m.stamp = 1000; m.iss_dummy_unused: ;
    r1 = rm_step_marker(&m, 1015, 0, 1); printf("mk_found|%d", r1); pq(&m); printf("\n");
    rm_init(&m); m.state = 2; m.stamp = 1000; m.has_backup = 1;
    r1 = rm_step_marker(&m, 1015, -1, 1); printf("mk_nosave|%d", r1); pq(&m); printf("\n");

    RmState d; rm_init(&d); d.state = 3; d.stamp = 500; d.issued = 1; d.word0 = 0x80;
    r1 = rm_step_done(&d, 501, 0x80, 0);
    r2 = rm_step_done(&d, 530, 0, 0); printf("done|%d|%d", r1, r2); pq(&d); printf("|w0=%d\n", d.word0);
    rm_init(&d); d.state = 3; d.stamp = 500; d.issued = 1; d.word0 = 0x80;
    r1 = rm_step_done(&d, 530, 0x80, 0); printf("done_ok|%d", r1); pq(&d); printf("|w0=%d\n", d.word0);
    rm_init(&d); d.state = 3; d.stamp = 500; d.issued = 0;
    r1 = rm_step_done(&d, 530, 0, 0); printf("done_wait|%d", r1); pq(&d); printf("\n");
    rm_init(&d); d.state = 3; d.stamp = 500; d.has_backup = 1; r1 = rm_step_done(&d, 530, 0x80, 5); printf("done_save|%d", r1); pq(&d); printf("\n");

    /* undo: entries 0,1 done, 2 not done; entry 1 is the one still "ready" */
    RmState u; rm_init(&u); u.state = 4; u.count = 3; u.e[0].done = 1; u.e[1].done = 1; u.e[2].done = 0; u.msg = RM_M_REPLAYING; u.stamp = 10; u.word0 = 0x80; u.word1 = 1;
    rdy_val = 1;
    rm_step_undo(&u, 100, rdy, 0, 1, 0x80, 1, &a); printf("undo1|%d|%d|%d|%d", a.do_call, a.idx, a.flag, a.log); pq(&u); printf("|stamp=%u\n", u.stamp);
    rm_step_undo(&u, 110, rdy, 0, 1, 0x80, 1, &a); printf("undo2|%d", a.do_call); pq(&u); printf("\n");
    rm_step_undo(&u, 131, rdy, 0, 1, 0x80, 1, &a); printf("undo3|%d|%d", a.do_call, a.idx); pq(&u); printf("\n");
    rm_step_undo(&u, 170, rdy, 0, 1, 0x80, 1, &a); rm_step_undo(&u, 210, rdy, 0, 1, 0x80, 1, &a); printf("undo4|%d", a.do_call); pq(&u); printf("\n");
    rm_step_undo(&u, 250, rdy, 0, 1, 0x80, 1, &a); printf("undo_stuck|%d|%d|%d", a.do_call, a.log, a.logarg); pq(&u); printf("|e1=%d\n", u.e[1].done);
    rdy_val = 5;
    rm_step_undo(&u, 251, rdy, 0, 1, 0x80, 1, &a); printf("undo_skip|%d", a.do_call); pq(&u); printf("|e0=%d\n", u.e[0].done);
    rm_step_undo(&u, 252, rdy, 0, 1, 0x80, 1, &a); printf("undo_fin|%d|%d", a.log, a.logarg); pq(&u); printf("\n");
    rm_init(&u); u.state = 4; u.count = 1; u.msg = RM_M_COMPLETED; u.word0 = 0x80; u.word1 = 1;
    rm_step_undo(&u, 1, rdy, 0, 1, 0x81, 1, &a); printf("undo_exact"); pq(&u); printf("\n");
    rm_init(&u); u.state = 4; u.count = 1; u.msg = RM_M_COMPLETED; u.word0 = -1; u.word1 = 1;
    rm_step_undo(&u, 1, rdy, 0, 1, 0x81, 2, &a); printf("undo_nocmp"); pq(&u); printf("\n");
    RmState e; rm_init(&e); e.row = 9; e.state = 1; e.issued = 1; e.cursor = 3; rm_end(&e, RM_M_RESTORED);
    printf("end"); pq(&e); printf("|shown=%d\n", e.shown);
    return 0;
}
"""
DRIVER = DRIVER.replace(" m.iss_dummy_unused: ;", "")


def vread(d, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return d[off + va - v: off + va - v + n]
    raise KeyError(hex(va))


def cstr(d, va):
    return vread(d, va, 100).split(b'\0')[0].decode()


def swiss(groups, elem, entries, salt=0):
    """(header at the table address, base address, image). entries = [(key, bytes of the element)]."""
    base = 0x30000000 + elem * 0x100000 + groups * 0x1000 + salt * 0x10000000
    ctrl = [bytearray([0x80] * 16) for _ in range(groups)]
    elems = [bytearray(16 * elem) for _ in range(groups)]
    used = [0] * groups
    for key, body in entries:
        lo = key & 0xffffffff
        g = (lo >> 7) & (groups - 1)
        while used[g] >= 16:
            g = (g + 1) & (groups - 1)
        i = used[g]
        used[g] += 1
        ctrl[g][i] = lo & 0x7f
        elems[g][i * elem:i * elem + len(body)] = body
    img = b''.join(bytes(ctrl[g]) + bytes(elems[g]) for g in range(groups))
    return struct.pack('<IIQ', groups, 0, base), base, img


class ReplayMore(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        t = pathlib.Path(tmp.name)
        (t / 'drv.c').write_text(DRIVER)
        subprocess.run(CC + [str(t / 'drv.c'), str(SRC / 'replay_more.c'), str(SRC / 'mission_extra.c'),
                             str(SRC / 'tables' / 'mission_replay_data.c'), '-o', str(t / 'rm')], check=True, timeout=90)
        cls.exe = t / 'rm'
        cls.src = (SRC / 'replay_more.c').read_text()
        cls.hdr = (SRC / 'replay_more.h').read_text()
        cls.d = ELF.read_bytes() if ELF.exists() else None
        cls.by = cls.parse(cls.drive([]))

    @classmethod
    def drive(cls, args, image=''):
        r = subprocess.run([str(cls.exe)] + args, input=image, capture_output=True, text=True, timeout=30)
        assert r.returncode == 0, r.stderr
        return r.stdout.splitlines()

    @staticmethod
    def parse(lines):
        by = {}
        for l in lines:
            f = l.split('|')
            by.setdefault(f[0], []).append(f[1:])
        return by

    def one(self, k):
        return self.by[k][0]

    @staticmethod
    def mem(*regions):
        return ''.join('%x %s\n' % (a, bytes(d).hex()) for a, d in regions)

    # ------------------------------------------------------------ constants / ELF pins
    def test_header_constants(self):
        for name, val in (('RM_NATIVE_PLAYER_ID', 0x707c550), ('RM_NATIVE_PLAYER_PROBE', 0x707c8d0), ('RM_PROBE_JASON', 0x72b3ff4),
                          ('RM_G_ISSUED', 0x118e3c), ('RM_G_KEY', 0x118e4c), ('RM_G_STAMP', 0x118e50), ('RM_G_FRAME', 0x11a348),
                          ('RM_G_K0', 0x118e58), ('RM_G_K1', 0x118e60), ('RM_G_BACKUP', 0x118e68), ('RM_G_COUNT', 0x118e69),
                          ('RM_G_CHARS', 0x118e6a), ('RM_G_PARTNER', 0x118ecc), ('RM_G_WORD0', 0x118ed0), ('RM_G_WORD1', 0x118ed4),
                          ('RM_TBL_PARTNER', 0xf9df0), ('RM_PARTNERS', 45), ('RM_SAVE_VT', 0xa50ee10), ('RM_QUEUE_MAX', 12),
                          ('RM_FLAG_JASON', 0x257e5bac), ('RM_FLAG_LUCIA', 0x2fe5af54), ('RM_WAIT_ISSUE', 0x1f),
                          ('RM_WAIT_STATE2', 0xf), ('RM_WAIT_STATE3', 0x1e), ('RM_WAIT_MARKER', 0x1c3), ('RM_REISSUE_MAX', 4)):
            m = re.search(r'#define\s+%s\s+(0x[0-9a-fA-F]+|\d+)u?\b' % name, self.hdr)
            self.assertIsNotNone(m, name)
            self.assertEqual(int(m.group(1), 0), val, name)

    def test_verifier_zero_mismatches(self):
        if not ELF.exists():
            self.skipTest('no v0.6 menu-ELF')
        r = subprocess.run(['python3', str(REPO / 'tools' / 'v06_port.py'), '--elf', str(ELF),
                            '--verify', str(SRC / 'replay_more.h')], capture_output=True, text=True, timeout=120)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout)['mismatches'], [])

    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_natives_and_compares_in_elf(self):
        def imm(site):
            out = subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(site)}',
                                  f'--stop-address={hex(site + 8)}', str(ELF)], capture_output=True, text=True).stdout
            return int(re.search(r'movl\s+\$0x([0-9a-f]+),\s*%edi', out).group(1), 16) + BIAS
        self.assertEqual(imm(0x642d), 0x707c550)
        self.assertEqual(imm(0x6449), 0x707c8d0)
        self.assertEqual(vread(self.d, 0x6455 + 1, 4), struct.pack('<I', 0x72b3ff4))     # cmpl $imm,%eax
        self.assertEqual(vread(self.d, 0x62f8b + 2, 4), struct.pack('<I', 0x2fe5af54))   # Lucia flag
        self.assertEqual(vread(self.d, 0x62f98 + 2, 4), struct.pack('<I', 0x257e5bac))   # Jason flag
        self.assertEqual(vread(self.d, 0x62f48 + 3, 4), struct.pack('<I', 0xa50ee10))    # save-entry vtable
        self.assertEqual(vread(self.d, 0x6347e + 3, 4), struct.pack('<I', 0xa55c690))    # story object vtable

    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_partner_table_equals_elf(self):
        raw = vread(self.d, 0xf9df0, 45 * 8)
        want = [struct.unpack_from('<II', raw, i * 8) for i in range(45)]
        self.assertEqual(want, sorted(want))
        got = re.findall(r'\{0x([0-9a-f]{8})u,0x([0-9a-f]{8})u\}', self.src)
        self.assertEqual([(int(a, 16), int(b, 16)) for a, b in got], want)
        self.assertEqual(self.one('partner'), ['25dab739', '1', 'f3cca870', '1', '0', '0'])

    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_strings_equal_elf(self):
        vma = [0xe9ae5, 0xe7b42, 0xd67a0, 0xe2c69, 0xe9b06, 0xdc85d, 0xe9abf, 0xe36b8, 0xe4c9f, 0xd5d8d, 0xdd2fe, 0xe6e98,
               0xdfbf4, 0xdb47c, 0xdf10e, 0xdd315, 0xe6318, 0xe7af5, 0xd6780, 0xe6334, 0xde748, 0xdb49d]
        self.assertEqual(len(vma), len(self.by['m']))
        for (i, s), va in zip(self.by['m'], vma):
            self.assertEqual(s, cstr(self.d, va), 'message %s @%x' % (i, va))
        logs = [0xd5d9a, 0xd6764, 0xd5dbe, 0xde72b, 0xdf0ee, 0xd7b93, 0xe4cb6, 0xdd331]
        for (i, s), va in zip(self.by['l'], logs):
            self.assertEqual(s, cstr(self.d, va), 'log %s @%x' % (i, va))

    def test_messages_agree_with_mission_extra(self):
        ex = (SRC / 'mission_extra.c').read_text()
        for i in range(9):
            self.assertIn('"%s"' % self.by['m'][i][1], ex)

    # ------------------------------------------------------------ hash
    def test_key_hash_vectors(self):
        # produced by emulating the v0.6 menu-ELF bytes 0x6330c..0x63411 (unicorn), not by this C code
        self.assertEqual(self.one('hash'), ['4bbd1bf27da918d6', 'deed8b2be489f006', '3e1e497163239557', 'd8ce73d7a39a46e6'])

    @unittest.skipUnless(ELF.exists(), 'no v0.6 menu-ELF')
    def test_key_hash_against_emulator_if_present(self):
        try:
            from unicorn import Uc, UC_ARCH_X86, UC_MODE_64
            from unicorn.x86_const import UC_X86_REG_RSP, UC_X86_REG_RAX
        except ImportError:
            self.skipTest('unicorn not installed')
        import random
        random.seed(3)
        pairs = [(random.getrandbits(64), random.getrandbits(64)) for _ in range(6)]
        want = []
        for k0, k1 in pairs:
            mu = Uc(UC_ARCH_X86, UC_MODE_64)
            mu.mem_map(0, 0x200000)
            for v, o, s in SEGS:
                mu.mem_write(v, self.d[o:o + s])
            mu.mem_write(0x118e58, struct.pack('<QQ', k0, k1))
            mu.mem_map(0x7000000, 0x10000)
            mu.mem_map(0x1999000, 0x1000)
            mu.mem_write(0x7008000, struct.pack('<Q', 0x1999999))
            mu.reg_write(UC_X86_REG_RSP, 0x7008000)
            mu.emu_start(0x6330c, 0x1999999)
            want.append(mu.reg_read(UC_X86_REG_RAX))
        with tempfile.TemporaryDirectory() as t:
            t = pathlib.Path(t)
            (t / 'h.c').write_text('#include <stdio.h>\n#include <stdlib.h>\n#include "replay_more.h"\n'
                                   'uint64_t fx_read64(uintptr_t a){(void)a;return 0;}\nuint32_t fx_read32(uintptr_t a){(void)a;return 0;}\n'
                                   'void fx_native(uintptr_t h,const uint64_t*a,int n,uint64_t o[4]){(void)h;(void)a;(void)n;(void)o;}\n'
                                   'int main(int c,char**v){for(int i=1;i+1<c;i+=2)printf("%llx\\n",(unsigned long long)'
                                   'rm_key_hash(strtoull(v[i],0,16),strtoull(v[i+1],0,16)));return 0;}\n')
            subprocess.run(CC + [str(t / 'h.c'), str(SRC / 'replay_more.c'), str(SRC / 'mission_extra.c'),
                                 str(SRC / 'tables' / 'mission_replay_data.c'), '-o', str(t / 'h')], check=True)
            args = [x for p in pairs for x in ('%x' % p[0], '%x' % p[1])]
            got = subprocess.run([str(t / 'h')] + args, capture_output=True, text=True).stdout.split()
        self.assertEqual([int(x, 16) for x in got], want)

    # ------------------------------------------------------------ decisions
    def test_character_gate_and_probe(self):
        # chars 0 open; Jason-only on Jason open; Jason-only as Lucia -> 15; Lucia-only as Jason -> 16; both open
        self.assertEqual([int(x) for x in self.one('gate')], [-1, -1, 15, 16, -1, -1])
        j = self.one('jason')
        self.assertEqual(j[:3], ['1', '0', '4'])
        self.assertEqual((int(j[3], 16), j[4], int(j[5], 16), j[6], j[7]), (0x707c550, '0', 0x707c8d0, '1', '77'))

    def test_time_window(self):
        self.assertEqual(self.one('win'), ['0', '1', '0', '1', '1', '0'])

    def test_reload_start_restore(self):
        self.assertEqual([int(x) for x in self.one('reload')], [8, -1, -1, -1])
        # blocked, state != 0, done, several with a held-back bit, done with sign bit, no story, locked, not done
        self.assertEqual([int(x) for x in self.one('start')], [6, 1, -1, 7, 7, 4, 3, 2])
        # idle, state 4 (nothing), running + backup byte > 0, running + backup byte 0, running without backup
        self.assertEqual([int(x) for x in self.one('restore')], [-1, -1, 0, 5, 5])

    def test_ready_predicate(self):
        self.assertEqual([int(x) for x in self.one('ready')], [0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0])

    # ------------------------------------------------------------ queue build
    def test_queue_build(self):
        f = self.one('build')
        self.assertEqual(f[0], '6')
        self.assertIn('st=1 cur=0 iss=0 cnt=6 msg=9 key=aaaa row=7', f[1])
        self.assertEqual(f[2:8], ['1:0', '2:aaaa', '2:bbbb', '3:1111', '4:aaaa', '5:aaaa'])
        self.assertEqual(f[8], 'w80/11')

    def test_queue_build_refusals(self):
        for name, msg in (('build_lucia', 16), ('build_nostory', 4), ('build_cool', 21), ('build_time', 20)):
            f = self.one(name)
            self.assertEqual(f[0], '-1', name)
            self.assertIn('msg=%d ' % msg, f[1], name)
        self.assertIn('cnt=0', self.one('build_cool')[1])
        self.assertIn('cnt=0', self.one('build_time')[1])

    def test_queue_minimal_and_cap(self):
        f = self.one('build_min')
        self.assertEqual(f, ['3', '2:aaaa', '4:aaaa', '5:aaaa', 'w0/0'])
        self.assertEqual(self.one('full'), ['12', '9', '0'])

    # ------------------------------------------------------------ state machine
    def test_run_issue_ready_and_refusal(self):
        r1 = self.one('run1')
        self.assertEqual(r1[:5], ['1', '0', '1', '0', '0'])
        self.assertIn('iss=1', r1[5]); self.assertEqual(r1[6], 'stamp=100')
        self.assertEqual(self.one('run2')[:2], ['0', '0'])
        r3 = self.one('run3')
        self.assertEqual(r3[:3], ['0', '1', '1']); self.assertIn('iss=0', r3[3])
        r4 = self.one('run4')
        self.assertEqual(r4[:2], ['1', '1'])
        r5 = self.one('run5')
        self.assertIn('st=2', r5[0]); self.assertEqual(r5[1], 'stamp=143')
        w = self.one('wait')
        self.assertEqual(w[:2], ['-1', '0']); self.assertIn('st=1', w[2])
        ref = self.one('refuse')
        self.assertEqual(ref[:3], ['1', '0', '1'])
        self.assertIn('st=4 cur=0 iss=0', ref[3]); self.assertIn('msg=12', ref[3]); self.assertEqual(ref[4], 'shown=3')

    def test_marker_and_done_states(self):
        self.assertEqual(self.one('mk'), ['-1', '-1', '-1', 'st=2'])
        mn = self.one('mk_none')
        self.assertEqual(mn[0], '18'); self.assertIn('st=3', mn[1]); self.assertIn('msg=18', mn[1])
        mf = self.one('mk_found')
        self.assertEqual(mf[0], '17'); self.assertIn('st=3', mf[1]); self.assertIn('iss=0', mf[1])
        ms = self.one('mk_nosave')
        self.assertEqual(ms[0], '-1'); self.assertIn('st=2', ms[1])         # no save value: marker ignored, still waiting
        dn = self.one('done')
        self.assertEqual(dn[:2], ['-1', '11']); self.assertIn('st=4', dn[2])
        ok = self.one('done_ok')
        self.assertEqual(ok[0], '10'); self.assertIn('st=4', ok[1]); self.assertIn('msg=10', ok[1]); self.assertEqual(ok[2], 'w0=-1')
        self.assertEqual(self.one('done_wait')[0], '-1'); self.assertIn('st=3', self.one('done_wait')[1])
        sv = self.one('done_save')
        self.assertEqual(sv[0], '-1'); self.assertIn('iss=1', sv[1]); self.assertIn('st=3', sv[1])

    def test_undo(self):
        u1 = self.one('undo1')
        self.assertEqual(u1[:4], ['1', '1', '0', '0'])                 # entry 2 skipped, entry 1 undone with flag 0
        self.assertIn('cur=1 iss=1', u1[4]); self.assertEqual(u1[5], 'stamp=100')
        self.assertEqual(self.one('undo2')[0], '0')                    # wait
        self.assertEqual(self.one('undo3')[:2], ['1', '1'])            # re-issue after 0x1f frames
        self.assertIn('iss=2', self.one('undo3')[2])
        self.assertIn('iss=4', self.one('undo4')[1])                   # issued up to RM_REISSUE_MAX
        st = self.one('undo_stuck')
        self.assertEqual(st[:3], ['0', '3', '1'])                      # RM_L_UNDO_STUCK for entry 1
        self.assertIn('msg=13', st[3]); self.assertEqual(st[4], 'e1=0')
        sk = self.one('undo_skip')
        self.assertEqual(sk[0], '0'); self.assertEqual(sk[2], 'e0=0')  # entry 0 not ready: dropped, no call
        fin = self.one('undo_fin')
        self.assertEqual(fin[:2], ['2', '3']); self.assertIn('st=0', fin[2]); self.assertIn('cnt=0', fin[2])
        self.assertIn('msg=14', self.one('undo_exact')[0])             # stat words differ -> "Not exact"
        self.assertIn('msg=10', self.one('undo_nocmp')[0])             # word0 == -1: no compare
        e = self.one('end')
        self.assertIn('st=4 cur=0 iss=0', e[0]); self.assertIn('msg=5', e[0]); self.assertEqual(e[1], 'shown=9')

    # ------------------------------------------------------------ synthetic game memory
    def test_game_memory_lookups(self):
        h = int(self.one('hash')[2], 16)                  # rm_key_hash(0x1122.., 0x99aa..)
        hf, bf, imf = swiss(1, 8, [(h, struct.pack('<Q', h))])
        hs, bs, ims = swiss(1, 0x10, [(h, struct.pack('<QQ', h, 0x40000000))])
        # save-scan container 0xc754770: group stride 0x110, object pointer at group + 0x18 + i * 0x10
        obj, lst, ent, arr, sbase = 0x41000000, 0x42000000, 0x43000000, 0x44000000, 0x45000000
        o = bytearray(0x90)
        struct.pack_into('<QQ', o, 0, 0xAAAA, 0xBBBB)
        struct.pack_into('<I', o, 0x10, 0x5555)
        struct.pack_into('<Q', o, 0x80, lst)
        struct.pack_into('<H', o, 0x88, 1)
        e = bytearray(0x20)
        struct.pack_into('<Q', e, 0, 0xa50ee10); struct.pack_into('<I', e, 0x10, 2); struct.pack_into('<Q', e, 0x18, arr)
        full = bytearray(0x110)
        full[:16] = bytes([0x01] + [0x80] * 15)
        struct.pack_into('<Q', full, 0x18, obj)
        # story table 0xb5424a0 (elem 0x10): key 0x1234 -> object 0x50000000 whose +0x158 is the story object 0x51000000
        hy, by, imy = swiss(1, 0x10, [(0x1234, struct.pack('<IIQ', 0x1234, 0, 0x50000000))], 1)
        sobj = bytearray(0x160); struct.pack_into('<Q', sobj, 0x158, 0x51000000)
        cobj = bytearray(0x40); struct.pack_into('<Q', cobj, 0, 0xa55c690); struct.pack_into('<Q', cobj, 0x20, 0x50000000)
        # stat table 0xc759118 (elem 0xd0): stat words at +0x18, marker pointer at +0x58
        def stat(key, word, marker=0):
            b = bytearray(0xd0)
            struct.pack_into('<II', b, 0, key, 0); struct.pack_into('<I', b, 0x18, word)
            struct.pack_into('<Q', b, 0x58, marker)
            return key, bytes(b)
        mk1 = 0x52000000
        mk2 = 0x53000000
        pe = bytearray(0x100); struct.pack_into('<Q', pe, 0x58, mk2); struct.pack_into('<Q', pe, 0xa0, 0x54000000)
        struct.pack_into('<I', pe, 0x9c, 2)
        stat_entries = [stat(0x9001, 0x00), stat(0x9002, 0x80), stat(0x9003, 0x01),
                        stat(0x7777, 0, mk1), stat(0x7778, 0, 0)]
        k, body = stat(0x8888, 0, mk2)
        stat_entries.append((0x8888, body))
        hst, bst, imst = swiss(2, 0xd0, stat_entries, 2)
        mk1b = bytearray(0x40); struct.pack_into('<I', mk1b, 0x2c, 1); struct.pack_into('<I', mk1b, 0x38, 0x7777)
        mk2b = bytearray(0x40); struct.pack_into('<I', mk2b, 0x2c, 1)
        recs = bytearray(0x80); struct.pack_into('<I', recs, 0x20, 0x1111); struct.pack_into('<I', recs, 0x28 + 0x20, 0x7780)
        # fallback for 0x7779 / 0x7780 goes through the partner 0x8888 entry; patch partner entry fields
        # (element of 0x8888 is rewritten below with +0xa0 and +0x9c)
        img = bytearray(imst)
        grp_off = None
        for g in range(2):
            for i in range(16):
                off = g * (16 + 16 * 0xd0) + 16 + i * 0xd0
                if struct.unpack_from('<I', img, off)[0] == 0x8888:
                    struct.pack_into('<I', img, off + 0x9c, 2)
                    struct.pack_into('<Q', img, off + 0xa0, 0x54000000)
        flag_stat = self.mem((0xb424d90, hf), (bf, imf), (0xc754bb8, hs), (bs, ims),
                             (0x40000000, struct.pack('<I', 7)),
                             (0xc754770, struct.pack('<IIQ', 1, 0, sbase)), (sbase, bytes(full)), (obj, bytes(o)),
                             (lst, struct.pack('<Q', ent)), (ent, bytes(e)),
                             (arr, struct.pack('<IIII', 0x257e5bac, 0, 0x2fe5af54, 0)),
                             (0xb5424a0, hy), (by, imy), (0x50000000, bytes(sobj)), (0x51000000, bytes(cobj)),
                             (0xc759118, hst), (bst, bytes(img)),
                             (mk1, bytes(mk1b)), (mk2, bytes(mk2b)), (0x54000000, bytes(recs)))
        out = self.parse(self.drive(['mem'], flag_stat))
        self.assertEqual(out['flag'][0], ['1', '0'])
        self.assertEqual(out['save'][0], ['7', '-1'])
        self.assertEqual(out['scan'][0], ['41000000', 'aaaa', 'bbbb', '3'])    # both character bits from the entry
        self.assertEqual(out['scanmiss'][0], ['0'])
        self.assertEqual(out['story'][0], ['51000000', '0'])
        # 0x7777: direct hit; 0x7778: no marker; 0x7779: partner not given; 0x7780: partner 0x8888 record scan hit
        self.assertEqual(out['marker'][0][:3], ['1', '0', '0'])
        self.assertEqual(out['marker'][0][3], '1')

    # ------------------------------------------------------------ housekeeping
    def test_blockers_named(self):
        for name in ('R-OBJ', 'R-STORYW', 'R-SAVE', 'R-UI'):
            self.assertIn(name, self.src)

    def test_nothing_writes_and_two_natives_only(self):
        self.assertNotIn('fx_write', self.src)
        self.assertNotIn('fx_call', self.src)
        self.assertEqual(len(re.findall(r'fx_native\(', self.src)), 2)   # PLAYER_ID + the probe


if __name__ == '__main__':
    unittest.main()
