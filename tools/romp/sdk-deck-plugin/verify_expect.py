#!/usr/bin/env python3
"""Parent-side independent verification (own Rust-table parser, own BFS, own reference model)."""
import math, pathlib, random, re, struct, subprocess, sys

root = pathlib.Path(__file__).resolve().parent
vdir = root / 'build' / 'verify'
vdir.mkdir(parents=True, exist_ok=True)

HARNESS = r'''
#include <stdio.h>
#include "deck_plugin.h"
int main(void)
{
    char cmd[8];
    const deck_grid_t *g = deck_window_grid();
    while (scanf("%7s", cmd) == 1) {
        if (cmd[0] == 'G') {
            printf("%u %u %u %d %d\n", (unsigned)g->rows, (unsigned)g->bits, (unsigned)g->words_per_row,
                   (int)g->first_row_h, (int)g->right_bit0_h);
            for (uint32_t r = 0; r < g->rows; ++r) {
                for (uint32_t b = 0; b < g->bits; ++b) putchar(deck_grid_cell_valid(g, r, b) ? '1' : '0');
                putchar('\n');
            }
        } else if (cmd[0] == 'V') {
            float f, r;
            if (scanf("%f %f", &f, &r) != 2) return 2;
            printf("%d\n", deck_grid_valid(g, f, r) ? 1 : 0);
        } else if (cmd[0] == 'C') {
            float f, r, df, dr;
            if (scanf("%f %f %f %f", &f, &r, &df, &dr) != 4) return 2;
            deck_move_t m = deck_constrain(g, f, r, df, dr);
            printf("%.9g %.9g %.9g %.9g %u %d %s\n", (double)m.fwd, (double)m.right, (double)m.dfwd,
                   (double)m.dright, m.steps, (int)m.reason, deck_reason_name(m.reason));
        }
    }
    return 0;
}
'''

def rnd(v):
    return int(math.copysign(math.floor(abs(v) + 0.5), v))

def f32(x):
    return struct.unpack('f', struct.pack('f', x))[0]

src = (root / 'ref/pandamart/shipwalkmap.rs').read_text()
first = int(re.search(r'const FIRST_FORWARD:\s*i32\s*=\s*(-?\d+)\s*;', src).group(1))
body = re.search(r'const FLOOR:[^=]*=\s*&\[(.*?)\];', src, re.S).group(1)
rows = [int(h.replace('_', ''), 16) for h in re.findall(r'0x([0-9a-fA-F_]+)', body)]
print(f'[rust] FIRST_FORWARD={first} rows={len(rows)} set_cells={sum(bin(v).count("1") for v in rows)} (design 3.1 says 474 rows / 14295 cells)')

def rust_valid(f, r):
    # bitmask part of shopcruisefloor.rs::valid() (the hand-made aisle() override is not in FLOOR)
    if not (-180.0 <= f <= 144.0) or not (-16.0 <= r <= 37.0):
        return 0
    row = rnd(f * 2.0) - first
    bit = rnd(r * 2.0) + 32
    if row < 0 or row >= len(rows) or bit < 0 or bit > 127:
        return 0
    return (rows[row] >> bit) & 1

# ---- 1. expectation table vs Rust ----
exp_txt = (root / 'tests/floor_window_expect.inc').read_text()
pts = [(float(a), float(b), int(c)) for a, b, c in re.findall(r'\{\s*([-+0-9.eE]+)f?\s*,\s*([-+0-9.eE]+)f?\s*,\s*([01])\s*\}', exp_txt)]
bad = [(f, r, e, rust_valid(f, r)) for f, r, e in pts if rust_valid(f, r) != e]
frac = sum(1 for f, r, _ in pts if abs(f * 4) % 2 == 1 or abs(r * 4) % 2 == 1)
print(f'[expect.inc] points={len(pts)} ones={sum(e for _, _, e in pts)} zeros={sum(1 - e for _, _, e in pts)} quarter-cell points={frac} mismatches_vs_Rust={len(bad)} {bad[:3]}')

# ---- harness around the REAL src/deck_plugin.c ----
hsrc = vdir / 'harness.c'
hsrc.write_text(HARNESS)
hexe = vdir / 'harness'
cp = subprocess.run(['clang', '-std=c11', '-O1', '-ffp-contract=off', '-I', str(root / 'include'), '-I', str(root / 'src'),
                     '-I', str(root / 'ref/VISE-sdk/include'), str(hsrc), str(root / 'src/deck_plugin.c'), '-o', str(hexe)],
                    capture_output=True, text=True)
if cp.returncode != 0:
    print('[harness] COMPILE FAILED:\n' + cp.stderr[:2500])
    sys.exit(3)

def run_h(inp):
    p = subprocess.run([str(hexe)], input=inp, capture_output=True, text=True, timeout=240)
    if p.returncode != 0:
        print('[harness] rc', p.returncode, p.stderr[:300])
    return p.stdout

def fmt(x):
    return x if isinstance(x, str) else repr(float(x))

# ---- 2. window words (via compiled cell API) vs Rust ----
out = run_h('G\n').splitlines()
nrows, nbits, wpr, frh, rbh = map(int, out[0].split())
cells = out[1:1 + nrows]
assert len(cells) == nrows and all(len(c) == nbits for c in cells)
bad = walk = 0
for i in range(nrows):
    for j in range(nbits):
        c = int(cells[i][j]); walk += c
        if c != rust_valid((i + frh) / 2.0, (j + rbh) / 2.0):
            bad += 1
print(f'[window] {nrows}x{nbits} words_per_row={wpr} first_row_h={frh} right_bit0_h={rbh} forward {frh / 2}..{(frh + nrows - 1) / 2} right {rbh / 2}..{(rbh + nbits - 1) / 2} walkable={walk} blocked={nrows * nbits - walk} cell-API-vs-Rust mismatches={bad}')

def exp_win(f, r):
    row = rnd(f * 2.0) - frh
    bit = rnd(r * 2.0) - rbh
    return rust_valid(f, r) if (0 <= row < nrows and 0 <= bit < nbits) else 0

# ---- 2b. differential deck_grid_valid vs Rust model ----
try:
    vp = [(i * 0.125, j * 0.125) for i in range(-120, 121) for j in range(-88, 113)]
    rng = random.Random(1234)
    vp += [(f32(rng.uniform(-14, 14)), f32(rng.uniform(-10, 14))) for _ in range(6000)]
    res = run_h(''.join(f'V {fmt(a)} {fmt(b)}\n' for a, b in vp)).split()
    assert len(res) == len(vp), (len(res), len(vp))
    mism = [(vp[k], int(res[k]), exp_win(*vp[k])) for k in range(len(vp)) if int(res[k]) != exp_win(*vp[k])]
    specials = [('nan', 'nan'), ('inf', '0.0'), ('-inf', '0.0'), ('0.0', 'inf'), ('0.0', 'nan'), ('1e30', '0.0'),
                ('0.0', '-1e30'), ('3.4e38', '3.4e38'), ('-3.4e38', '0.0'), ('1e38', '1e38')]
    sres = run_h(''.join(f'V {a} {b}\n' for a, b in specials)).split()
    print(f'[grid diff] points={len(vp)} (walkable {sum(1 for p in vp if exp_win(*p))}) mismatches vs Rust model={len(mism)} {mism[:3]}; NaN/Inf/huge all rejected={len(sres) == len(specials) and all(s == "0" for s in sres)}')
except Exception as e:
    print('[grid diff] ERROR', repr(e))

# ---- 3. deck_constrain on the real window: own BFS + own reference model ----
try:
    walk_cells = [(i, j) for i in range(nrows) for j in range(nbits) if cells[i][j] == '1']
    blk_cells = [(i, j) for i in range(nrows) for j in range(nbits) if cells[i][j] == '0']

    def cell_ok(f, r):
        row = rnd(f * 2.0) - frh
        bit = rnd(r * 2.0) - rbh
        return 0 <= row < nrows and 0 <= bit < nbits and cells[row][bit] == '1'

    def cell_of(f, r):
        return (rnd(f * 2.0) - frh, rnd(r * 2.0) - rbh)

    comp = {}
    cid = 0
    for start in walk_cells:
        if start in comp:
            continue
        cid += 1
        comp[start] = cid
        stack = [start]
        while stack:
            a, b = stack.pop()
            for na, nb in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                if 0 <= na < nrows and 0 <= nb < nbits and cells[na][nb] == '1' and (na, nb) not in comp:
                    comp[(na, nb)] = cid
                    stack.append((na, nb))
    sizes = sorted([list(comp.values()).count(k) for k in set(comp.values())], reverse=True)
    print(f'[bfs] 4-connected components in window: {cid} (sizes {sizes[:8]})')

    STRIDE = 0.19
    def ref_constrain(f, r, df, dr):
        if not cell_ok(f, r):
            return f, r, 'START_INVALID'
        m = max(abs(df), abs(dr))
        if m == 0:
            return f, r, 'OK'
        n = math.ceil(m / STRIDE)
        steps = min(n, 64)
        sf, sr = df / n, dr / n
        pf, pr = f, r
        limited, blocked = n > 64, False
        for _ in range(steps):
            tf, tr = pf + sf, pr + sr
            if cell_ok(tf, tr) and cell_ok(tf, pr) and cell_ok(pf, tr):
                pf, pr = tf, tr
                continue
            free_f = sf != 0 and cell_ok(tf, pr)
            free_r = sr != 0 and cell_ok(pf, tr)
            if free_f and (not free_r or abs(sf) >= abs(sr)):
                pf = tf; limited = True
            elif free_r:
                pr = tr; limited = True
            else:
                blocked = True
                break
        return pf, pr, ('BLOCKED' if blocked else 'LIMITED' if limited else 'OK')

    def box_free(f, r, df, dr):
        lo_f, hi_f = sorted((f, f + df))
        lo_r, hi_r = sorted((r, r + dr))
        for rr in range(rnd(lo_f * 2) - 1, rnd(hi_f * 2) + 2):
            for bb in range(rnd(lo_r * 2) - 1, rnd(hi_r * 2) + 2):
                row, bit = rr - frh, bb - rbh
                if not (0 <= row < nrows and 0 <= bit < nbits and cells[row][bit] == '1'):
                    return False
        return True

    rng = random.Random(20261220)
    reqs = []
    for _ in range(6000):
        k = rng.random()
        if k < 0.08:
            i, j = rng.choice(blk_cells)
        elif k < 0.10:
            i, j = rng.randrange(-4, nrows + 4), rng.randrange(-4, nbits + 4)
        else:
            i, j = rng.choice(walk_cells)
        f = f32((i + frh) / 2.0 + rng.uniform(-0.24, 0.24))
        r = f32((j + rbh) / 2.0 + rng.uniform(-0.24, 0.24))
        s = rng.random()
        if s < 0.2: df, dr = rng.uniform(-3, 3), 0.0
        elif s < 0.4: df, dr = 0.0, rng.uniform(-3, 3)
        elif s < 0.75: df, dr = rng.uniform(-3, 3), rng.uniform(-3, 3)
        elif s < 0.88: df, dr = rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4)
        else: df, dr = rng.uniform(-14, 14), rng.uniform(-14, 14)
        reqs.append((f, r, f32(df), f32(dr)))
    cres = run_h(''.join(f'C {fmt(a)} {fmt(b)} {fmt(c)} {fmt(d)}\n' for a, b, c, d in reqs)).splitlines()
    assert len(cres) == len(reqs), (len(cres), len(reqs))

    cls = {k: [] for k in ('pos', 'reason', 'component', 'overshoot', 'consistency', 'full_move', 'start_invalid', 'steps_cap')}
    reasons, nfull, moved = {}, 0, 0
    for (f, r, df, dr), ln in zip(reqs, cres):
        t = ln.split()
        pf, pr, adf, adr = map(float, t[0:4])
        steps, name = int(t[4]), t[6].upper().replace('DECK_', '')
        reasons[name] = reasons.get(name, 0) + 1
        ef, er, ename = ref_constrain(f, r, df, dr)
        ctx = ((f, r, df, dr), (round(pf, 4), round(pr, 4), name), (round(ef, 4), round(er, 4), ename))
        if abs(pf - ef) > 5e-3 or abs(pr - er) > 5e-3: cls['pos'].append(ctx)
        elif name != ename: cls['reason'].append(ctx)
        if ename == 'START_INVALID':
            if not (name == 'START_INVALID' and abs(pf - f) < 1e-6 and abs(pr - r) < 1e-6 and steps == 0 or name == 'START_INVALID' and abs(pf - f) < 1e-6 and abs(pr - r) < 1e-6):
                cls['start_invalid'].append(ctx)
            continue
        if steps > 64: cls['steps_cap'].append(ctx)
        if not cell_ok(pf, pr) or comp.get(cell_of(pf, pr)) != comp.get(cell_of(f, r)): cls['component'].append(ctx)
        for a, d in ((pf - f, df), (pr - r, dr)):
            if a * d < -1e-4 or abs(a) > abs(d) + 1e-4:
                cls['overshoot'].append(ctx); break
        if abs((pf - f) - adf) > 1e-4 or abs((pr - r) - adr) > 1e-4: cls['consistency'].append(ctx)
        if abs(pf - f) > 1e-4 or abs(pr - r) > 1e-4: moved += 1
        if max(abs(df), abs(dr)) <= 12 and box_free(f, r, df, dr):
            nfull += 1
            if name != 'OK' or abs((pf - f) - df) > 1e-3 or abs((pr - r) - dr) > 1e-3: cls['full_move'].append(ctx)
    print(f'[constrain] requests={len(reqs)} reasons={reasons} moved={moved} full-free-box cases={nfull}')
    for k, v in cls.items():
        print(f'[constrain] {k}: {len(v)} violations', ('e.g. ' + str(v[:3])) if v else '')
except Exception as e:
    import traceback; traceback.print_exc()
    print('[constrain] ERROR', repr(e))
