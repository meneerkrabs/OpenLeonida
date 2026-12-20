#!/usr/bin/env python3
"""Parent-side mutation check: does tests/host_test.c notice one-token changes in src/deck_plugin.c?
usage: mutate.py [--sample N] [--deadline SECONDS] [--jobs J] [--json FILE]"""
import argparse, concurrent.futures as cf, json, pathlib, random, re, subprocess, sys, time

ap = argparse.ArgumentParser()
ap.add_argument('--sample', type=int, default=0)
ap.add_argument('--deadline', type=float, default=300.0)
ap.add_argument('--jobs', type=int, default=6)
ap.add_argument('--json', default='')
a = ap.parse_args()

root = pathlib.Path(__file__).resolve().parent
lines = (root / 'src' / 'deck_plugin.c').read_text().splitlines(keepends=True)
work = root / 'build' / 'mut'
work.mkdir(parents=True, exist_ok=True)
inc = ['-I', str(root / 'include'), '-I', str(root / 'src'), '-I', str(root / 'tests'),
       '-I', str(root / 'ref/VISE-sdk/include'), '-I', str(root / 'ref/ps5-runtime/include')]
others = [str(root / 'ref/ps5-runtime/src/ps5_vise_host.c'), str(root / 'tests/host_test.c')]

def run(text, tag):
    c = work / f'm_{tag}.c'
    c.write_text(text)
    exe = work / f'm_{tag}'
    try:
        cp = subprocess.run(['clang', '-std=c11', '-O1', '-ffp-contract=off', '-w', *inc, str(c), *others, '-o', str(exe)],
                            capture_output=True, text=True, timeout=90)
    except subprocess.TimeoutExpired:
        return 'invalid'
    if cp.returncode != 0:
        return 'invalid'
    try:
        rp = subprocess.run([str(exe)], capture_output=True, text=True, timeout=15, cwd=str(root))
    except subprocess.TimeoutExpired:
        return 'killed'
    return 'survived' if rp.returncode == 0 else 'killed'

ops = [
    (re.compile(r'<='), '<'), (re.compile(r'>='), '>'),
    (re.compile(r'(?<![<>=!\-])<(?![<=])'), '<='), (re.compile(r'(?<![<>=!\-])>(?![>=])'), '>='),
    (re.compile(r'=='), '!='), (re.compile(r'!='), '=='), (re.compile(r'\+='), '-='),
    (re.compile(r'&&'), '||'), (re.compile(r'\|\|'), '&&'),
    (re.compile(r'(?<![\w.])\d+\.\d+f?(?![\w.])'), None),
]
sites = []
for i, ln in enumerate(lines):
    s = ln.strip()
    if not s or s.startswith(('//', '/*', '*', '#')):
        continue
    code = ln.split('//')[0]
    scan = re.sub(r'/\*.*?\*/', lambda m: ' ' * len(m.group(0)), code)
    for rx, rep in ops:
        for m in rx.finditer(scan):
            if scan[:m.start()].count('"') % 2 == 1:
                continue
            sites.append((i, m.start(), m.end(), m.group(0), rep))
random.seed(7)
total = len(sites)
if a.sample and total > a.sample:
    sites = random.sample(sites, a.sample)
sites.sort(key=lambda t: (t[0], t[1]))

base = run(''.join(lines), 'base')
if base != 'survived':
    print('BASELINE does not build/pass in the mutate.py harness:', base)
    sys.exit(2)

def job(k, site):
    i, s, e, txt, rep = site
    ln = lines[i]
    code = ln.split('//')[0]
    rest = ln[len(code):]
    if rep is None:
        m = re.match(r'(\d+\.\d+)(f?)', txt)
        r = f'{float(m.group(1)) + 0.37:.4f}{m.group(2)}'
    else:
        r = rep
    new = lines[:]
    new[i] = code[:s] + r + code[e:] + rest
    return k, i, ln.strip()[:150], txt, r, run(''.join(new), str(k))

t_end = time.time() + a.deadline
res = []
with cf.ThreadPoolExecutor(max_workers=a.jobs) as ex:
    futs = [ex.submit(job, k, s) for k, s in enumerate(sites)]
    for f in cf.as_completed(futs):
        res.append(f.result())
        if time.time() > t_end:
            for g in futs:
                g.cancel()
            break
res.sort()
stat = {'killed': 0, 'survived': 0, 'invalid': 0}
surv = []
for k, i, code, txt, r, out in res:
    stat[out] += 1
    if out == 'survived':
        surv.append({'line': i + 1, 'code': code, 'from': txt, 'to': r})
summary = {'candidate_sites': total, 'evaluated': len(res), 'killed': stat['killed'], 'survived': stat['survived'],
           'invalid': stat['invalid'], 'survivors': surv}
print(f"mutation: {total} candidate sites, {len(res)} evaluated -> killed {stat['killed']}, survived {stat['survived']}, invalid(no compile) {stat['invalid']}")
for s in surv:
    print(f"  line {s['line']}: {s['code'][:100]}   [{s['from']} -> {s['to']}]")
if a.json:
    pathlib.Path(a.json).write_text(json.dumps(summary, indent=1))
