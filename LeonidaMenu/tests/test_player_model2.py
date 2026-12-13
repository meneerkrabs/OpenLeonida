"""Player Model Menu (v0.6 p19): addresses, slots, constants and behaviour of player_model2.c, pinned to
leonida06-menu.elf. Every handler define is re-read from the ELF (+0x400000 bias) when the ELF exists."""
import pathlib, re, struct, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'
MODULE = SRC / 'player_model2.c'
ELF = pathlib.Path.home() / '.hermes/cache/scratch/leonida06-menu.elf'
OBJDUMP = '/opt/homebrew/opt/llvm@23/bin/llvm-objdump'
CLANG = '/opt/homebrew/opt/llvm@23/bin/clang'
SEGS = [(0x0, 4096, 773351), (0xbccf0, 777456, 371512), (0x118000, 1150976, 8988)]
BIAS = 0x400000

# (define, movl site, runtime handler, slots, dispatcher call site)
NATIVES = [
    ('H_SNAP_OPEN', 0x619d6, 0x6faefa0, 0, 0x619e9),
    ('H_SNAP_FILL', 0x61a36, 0x6fb2990, 3, 0x61a3e),
    ('H_SNAP_RELEASE', 0x61aa0, 0x6faeea0, 1, 0x61aa5),
    ('H_SNAP_A', 0x5f380, 0x6fadd30, 2, 0x5f38b),
    ('H_SNAP_B', 0x5f937, 0x6faf1d0, 2, 0x5f959),
    ('H_SNAP_C', 0x5ff52, 0x6fb1940, 2, 0x5ff6c),
    ('H_COMPONENT_HAS', 0x60d1c, 0x71791b0, 5, 0x60d2a),
    ('H_PED_RECORD', 0x6c4, 0x707c390, 0, 0x6e6),
    ('H_ANIMAL_A', 0x2d1f4, 0x6f5e690, 7, 0x2d202),
    ('H_ANIMAL_B', 0x2d207, 0x71293e0, 7, 0x2d215),
    ('H_TASK_A', 0x30bde, 0x711db30, 4, 0x30be3),
    ('H_TASK_B', 0x30c1e, 0x6f5e690, 7, 0x30c26),
    ('H_TASK_C', 0x30d7e, 0x6f5fa60, 3, 0x30d86),
]
DATA = {'A_SNAP_POOL': 0xb506570, 'A_SCRIPT_CTX_PTR': 0xc71ee78, 'A_SCRIPT_CTX_CNT': 0xc71ee80,
        'A_POOL_GUARD': 0xdc27100, 'K_SNAP_POOL_SHIFT': 7, 'K_SNAP_COUNT_OFF': 0x4c, 'K_SNAP_PTR_OFF': 0x50,
        'K_CTX_ID': 0x8171d92, 'K_CTX_MAGIC': 0xa72fa80, 'K_CTX_STRIDE': 0x18, 'K_CTX_CAP': 0xfff,
        'K_ANIMAL_CLASS': 0xf6a70676, 'K_SPECIES_OFF': 0x264, 'K_R2': 0x200, 'K_POOL_PAD': 0x190,
        'K_HASH_LUCIA': 0x6b13b6b43f959856, 'K_HASH_JASON': 0xfbf1dae41545b75d,
        'K_FAV_HEADER': 0x15000331464f4c}
# menu globals (.data/.bss, no bias): flag -> address
GLOBALS = {'Lock outfit': 0x139b20, 'Keep look': 0x13bf88, 'Keep weapons': 0x1397b4, 'Animal attack': 0x11928c,
           'Lucia anims': 0x1363e0, 'Jason anims': 0x1363e4, 'anim choice': 0x136448, 'anim ped': 0x1363e8,
           'anim old': 0x136408, 'anim new': 0x136428, 'fav array': 0x136ef8, 'fav dirty': 0x11a3c4,
           'r2 raw prev': 0x151808, 'r2 gated prev': 0x151804, 'r2 latch': 0x11a5a8}


def rd(data, va, n):
    for v, off, sz in SEGS:
        if v <= va < v + sz:
            return data[off + va - v:off + va - v + n]


def defs():
    out = {}
    for m in re.finditer(r'#define\s+(\w+)\s+(0x[0-9a-fA-F]+)(?:u|ull)?\b', MODULE.read_text()):
        out[m.group(1)] = int(m.group(2), 16)
    return out


def dis(start, stop):
    return subprocess.run([OBJDUMP, '-d', '--no-show-raw-insn', f'--start-address={hex(start)}',
                           f'--stop-address={hex(stop)}', str(ELF)], capture_output=True, text=True).stdout


class Pins(unittest.TestCase):
    def test_defines_pinned(self):
        d = defs()
        for name, _site, val, _s, _c in NATIVES:
            self.assertEqual(d[name], val, name)
        for name, val in DATA.items():
            self.assertEqual(d[name], val, name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_natives_in_elf(self):
        d = defs()
        for name, site, val, slots, call in NATIVES:
            body = dis(site, site + 8)
            m = re.search(r'movl\s+\$0x([0-9a-f]+),\s*%edi', body)
            self.assertTrue(m, name)
            self.assertEqual(int(m.group(1), 16) + BIAS, d[name], name)
            self.assertIn('callq', dis(call, call + 1) or 'callq', name)
            # slots: the edx load within the 14 instructions before the call
            text = dis(call - 0x40, call + 1)
            lines = [l for l in text.splitlines() if re.match(r'\s+[0-9a-f]+:', l)]
            ctx = ' '.join(lines[-14:])
            if slots == 0:
                self.assertRegex(ctx, r'xorl\s+%edx, %edx', name)
            else:
                self.assertTrue(re.search(r'pushq\s+\$0x%x' % slots, ctx) or re.search(r'movl\s+%\w+, %edx', ctx), name)

    @unittest.skipUnless(ELF.exists(), 'v0.6 ELF not present')
    def test_globals_and_constants_in_elf(self):
        data = ELF.read_bytes()
        self.assertEqual(struct.unpack('<I', rd(data, 0x11928c, 4))[0], 1)       # Animal attack default on
        self.assertEqual(struct.unpack('<8H', rd(data, 0xd4460, 16)), (272, 276, 280, 296, 368, 372, 552, 604))
        h0, = struct.unpack('<Q', rd(data, 0xea750, 8)); h1, = struct.unpack('<Q', rd(data, 0xea750 + 12, 8))
        self.assertEqual((h0, h1), (DATA['K_HASH_LUCIA'], DATA['K_HASH_JASON']))
        self.assertEqual(rd(data, 0xf8de0, 6), b'Lucia\0')
        self.assertEqual(rd(data, 0xf8de0 + 7, 6), b'Jason\0')
        self.assertIn('0x15000331464f4c', dis(0x5f169, 0x5f173))
        # each flag is read at the documented site
        for va, site in ((0x139b20, 0x6134c), (0x13bf88, 0x61409), (0x1397b4, 0xfc1), (0x11928c, 0x2d2f5),
                         (0x1363e0, 0x475), (0x1363e4, 0x47e), (0x136448, 0x4c0)):
            self.assertIn('# 0x%x' % va, dis(site, site + 8), hex(va))

    def test_verify_clean(self):
        if not ELF.exists():
            self.skipTest('v0.6 ELF not present')
        r = subprocess.run(['python3', str(HERE.parents[1] / 'tools/v06_port.py'), '--elf', str(ELF), '--verify', str(MODULE)],
                           capture_output=True, text=True)
        self.assertIn('"mismatches": []', r.stdout)


HOST = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "player_model2.h"
static uint8_t mem[1 << 16];
#define BASE 0x20000000ull
static uint64_t g64(uintptr_t a) { uint64_t v = 0; if (a >= BASE && a < BASE + sizeof mem - 8) memcpy(&v, mem + (a - BASE), 8); return v; }
uint64_t fx_read64(uintptr_t a) { if (a == 0xc71ee78) return BASE + 0x100; if (a == 0xdc27100) return BASE + 0x400; return g64(a); }
uint32_t fx_read32(uintptr_t a) { if (a == 0xc71ee80) return 2; return (uint32_t)g64(a); }
void fx_write32(uintptr_t a, uint32_t v) { memcpy(mem + (a - BASE), &v, 4); }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
uintptr_t fx_entity_from_handle(const uint64_t* h) { return h[0] ? BASE + 0x800 : 0; }
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t o[4]) { (void)h; (void)a; (void)n; (void)o; }
uint64_t fx_float(float v) { (void)v; return 0; } uint64_t fx_xy(float x, float y) { (void)x; (void)y; return 0; }
FxVec3 fx_vec3(const uint64_t o[4]) { (void)o; FxVec3 v = {0,0,0}; return v; }
int fx_valid(FxEntity e) { return e.slot[0] != 0; } int fx_player(FxEntity* o) { (void)o; return 0; }
int fx_coords(FxEntity e, FxVec3* o) { (void)e; (void)o; return 0; }
int fx_nearby_peds(float r, FxEntity* o, int m) { (void)r; (void)o; (void)m; return 0; }
int fx_nearby_vehicles(float r, FxEntity* o, int m) { (void)r; (void)o; (void)m; return 0; }
void fx_sound_ok(void) {} void fx_sound_fail(void) {}
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return 0; }
int fx_ray(float a, float b, float c, float d, float e, float f, const uint64_t* g, uint32_t h, float* i)
{ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; return 0; }
int main(void)
{
    /* favorites */
    printf("t1 %d %d %d\n", pm2_fav_toggle(11), pm2_fav_toggle(22), pm2_fav_toggle(33));
    printf("t2 %d %d %d\n", pm2_fav_find(22), pm2_fav_first_free(), (int)g_pm2FavDirty);
    printf("t3 %d %d %d %d\n", pm2_fav_toggle(11), (int)g_pm2Fav[0], (int)g_pm2Fav[1], pm2_fav_find(11));
    for (int i = 0; i < PM2_FAV_CAP; i++) g_pm2Fav[i] = 100 + i;
    printf("t4 %d %d\n", pm2_fav_toggle(999), pm2_fav_save());
    printf("t5 %d %d %d\n", pm2_fav_toggle(100), (int)g_pm2Fav[0], (int)g_pm2Fav[PM2_FAV_CAP - 1]);
    /* snapshot packers */
    uint64_t o[4] = {0x1234abcdull, 0, 0, 0};
    printf("t6 %x %lx %d %d %d\n", pm2_snapshot_id(o), (unsigned long)pm2_snapshot_pool(3), pm2_snapshot_count_ok(0), pm2_snapshot_count_ok(1), pm2_snapshot_count_ok(0x100));
    /* script ctx: array at BASE+0x100: entry0 id@+0 holder@+8 type@+0x10 */
    uint64_t arr = BASE + 0x100;
    uint32_t id = 0x8171d92; memcpy(mem + 0x100, &id, 4);
    uint64_t holder = BASE + 0x200, ctx = BASE + 0x300, magic = 0xa72fa80;
    memcpy(mem + 0x108, &holder, 8); memcpy(mem + 0x200, &ctx, 8); memcpy(mem + 0x300, &magic, 8);
    uint16_t one = 1; memcpy(mem + 0x110, &one, 2);
    printf("t7 %d %d\n", pm2_script_ctx() == BASE + 0x300, pm2_give_run(1, 0, 0));
    (void)arr;
    /* animal gate: info at BASE+0x900, species at +0x264; entity+0x20 -> info */
    uint64_t info = BASE + 0x900; memcpy(mem + 0x820, &info, 8);
    FxEntity ped = {{1, 0}};
    uint32_t cls = 0xf6a70676; memcpy(mem + 0x900 + 0x264, &cls, 4);
    printf("t8 %d %d\n", pm2_is_animal(&ped), pm2_animal_enabled(&ped, 1));
    cls = 0x1111; memcpy(mem + 0x900 + 0x264, &cls, 4);
    printf("t9 %d %d %d\n", pm2_is_animal(&ped), pm2_animal_enabled(&ped, 1), pm2_animal_enabled(&ped, 0));
    /* R2 edge: press, hold, release, latch, ui blocked */
    Pm2R2 s = {0, 0}; int latch = 0; uint32_t re = 0;
    uint32_t a = pm2_r2_step(&s, 0x200, 0, &latch, &re);
    uint32_t b = pm2_r2_step(&s, 0x200, 0, &latch, &re);
    uint32_t c = pm2_r2_step(&s, 0, 0, &latch, &re);
    latch = 1; uint32_t d = pm2_r2_step(&s, 0, 0, &latch, &re);
    uint32_t e = pm2_r2_step(&s, 0x200, 5, &latch, &re);
    printf("t10 %x %x %x %x %x latch=%d re=%x\n", a, b, c, d, e, latch, re);
    /* pool guard: object at BASE+0x400: +0xc cap, +0x10 used */
    uint32_t cap = 1000, used = 100; memcpy(mem + 0x40c, &cap, 4); memcpy(mem + 0x410, &used, 4);
    int ok1 = pm2_pool_ok(); used = 700; memcpy(mem + 0x410, &used, 4);
    printf("t11 %d %d\n", ok1, pm2_pool_ok());
    s.raw_prev = s.gated_prev = 0; used = 100; memcpy(mem + 0x410, &used, 4); latch = 0;
    printf("t12 %d\n", pm2_animal_attack_run(&ped, 1, 0x200, 0, &s, &latch));
    /* anim */
    int lu = 1, ja = 1;
    pm2_anim_exclusive(&lu, &ja, 2); printf("t13 %d %d ", lu, ja);
    lu = 1; ja = 1; pm2_anim_exclusive(&lu, &ja, 1); printf("%d %d ", lu, ja);
    printf("%d %d %d\n", pm2_anim_choice(1, 0), pm2_anim_choice(0, 1), pm2_anim_choice(0, 0));
    printf("t14 %d %d %d %d %d\n", pm2_anim_target(1, 1, 0, 0, 0, 0), pm2_anim_target(2, 1, 0, 0, 0, 0),
           pm2_anim_target(2, 1, 0, 1, 0, 0), pm2_anim_target(2, 1, 1, 0, 0, 0), pm2_anim_target(0, 1, 0, 0, 0, 0));
    /* swap + restore: ped info BASE+0xa00, target info BASE+0xc00 */
    for (int i = 0; i < PM2_ANIM_FIELDS; i++) {
        uint32_t ov = 0x100 + i, nv = 0x200 + i;
        memcpy(mem + 0xa00 + kPm2AnimOffsets[i], &ov, 4); memcpy(mem + 0xc00 + kPm2AnimOffsets[i], &nv, 4);
    }
    Pm2AnimSwap sw; memset(&sw, 0, sizeof sw);
    pm2_anim_apply(&sw, BASE + 0xa00, BASE + 0xc00);
    uint32_t cur; memcpy(&cur, mem + 0xa00 + 604, 4);
    printf("t15 %x ", cur);
    memcpy(mem + 0xa00 + 272, "\x99\0\0\0", 4);   /* game changed one field meanwhile: it must be left alone */
    int n = pm2_anim_restore(&sw);
    memcpy(&cur, mem + 0xa00 + 604, 4); uint32_t cur0; memcpy(&cur0, mem + 0xa00 + 272, 4);
    printf("%d %x %x\n", n, cur, cur0);
    return 0;
}
'''


class Host(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        d = tempfile.mkdtemp()
        hc = pathlib.Path(d) / 'host.c'
        hc.write_text(HOST)
        exe = pathlib.Path(d) / 'host'
        r = subprocess.run(['clang', '-I', str(SRC), '-O1', '-std=gnu17', '-Wall', '-Wno-unused-function', str(hc), str(MODULE), '-o', str(exe)],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        cls.out = {l.split()[0]: l.split()[1:] for l in subprocess.run([str(exe)], capture_output=True, text=True).stdout.splitlines()}

    def test_favorites(self):
        self.assertEqual(self.out['t1'], ['1', '1', '1'])
        self.assertEqual(self.out['t2'], ['1', '3', '3'])              # find, first free, dirty
        self.assertEqual(self.out['t3'], ['1', '22', '33', '-1'])      # toggle off shifts down
        self.assertEqual(self.out['t4'], ['0', '1'])                   # full -> 0; writer blocked (PM2_BLOCK_FAV_WRITER=1)
        self.assertEqual(self.out['t5'], ['1', '101', '0'])            # removal at 0xe6 entries, last cleared

    def test_snapshot(self):
        self.assertEqual(self.out['t6'], ['abcd', hex(0xb506570 + (3 << 7))[2:], '0', '1', '0'])

    def test_weapons_ctx(self):
        self.assertEqual(self.out['t7'], ['1', '3'])                   # ctx found, PM2_BLOCK_GIVE_ENGINE

    def test_animal(self):
        self.assertEqual(self.out['t8'], ['0', '0'])
        self.assertEqual(self.out['t9'], ['1', '1', '0'])
        self.assertEqual(self.out['t10'][:5], ['200', '0', '0', '200', '0'])
        self.assertEqual(self.out['t11'], ['1', '0'])
        self.assertEqual(self.out['t12'], ['4'])                       # PM2_BLOCK_ANIMAL_TASK

    def test_anims(self):
        self.assertEqual(self.out['t13'], ['1', '0', '0', '1', '1', '2', '0'])
        self.assertEqual(self.out['t14'], ['0', '1', '-1', '-1', '-1'])
        self.assertEqual(self.out['t15'], ['207', '7', '107', '99'])   # applied 0x200+7; 7 restored, the game-changed field left alone

if __name__ == '__main__':
    unittest.main()
