#!/usr/bin/env python3
"""usage: accept2.py CHECK_LOG BASELINE_MUT_JSON NEW_MUT_JSON  -> exit 0 = accept pass 2"""
import json, pathlib, re, sys
log = pathlib.Path(sys.argv[1]).read_text(errors='replace')
ok = True
notes = []
def need(c, msg):
    global ok
    if not c:
        ok = False
    notes.append(('OK   ' if c else 'FAIL ') + msg)
m = re.search(r'HOST TESTS OK: (\d+) cases, (\d+) checks', log)
need('build_host rc=0' in log, 'build_host.sh rc=0')
need(bool(m) and int(m.group(1)) >= 31 and int(m.group(2)) >= 15541, 'host tests >= 31 cases / 15541 checks: ' + (m.group(0) if m else 'none'))
need('SANITIZER PASS OK' in log, 'sanitizer pass OK')
need('build_ps5 rc=0' in log and 'PS5 SYMBOL CHECK OK' in log, 'build_ps5.sh rc=0 + symbol check')
u = re.search(r'-- undefined: ([^\n]*)', log)
und = u.group(1).split() if u else ['?']
need(all(x in ('memcpy', 'memset', 'memmove') for x in und), 'undefined symbols within allowlist: %s' % (und,))
dflt = re.findall(r'^\s+(?:FUNC|OBJECT|NOTYPE) DEFAULT (\S+)\s*$', log, re.M)
need(sorted(dflt) == ['vise_plugin_init', 'vise_plugin_shutdown'], 'default-visibility globals: %s' % (dflt,))
need('mismatches_vs_Rust=0' in log and 'cell-API-vs-Rust mismatches=0' in log and 'mismatches vs Rust model=0' in log, 'independent window cross-check: 0 mismatches')
viol = re.findall(r'\[constrain\] (\w+): (\d+) violations', log)
need(len(viol) >= 8 and all(int(n) == 0 for _, n in viol), 'independent constrain model: %d classes, nonzero=%s' % (len(viol), [(k, n) for k, n in viol if int(n)]))
need('no forbidden includes' in log and 'no windows/d3d/malloc/printf/long double refs' in log, 'source hygiene grep clean')
try:
    new = json.loads(pathlib.Path(sys.argv[3]).read_text())
    old = json.loads(pathlib.Path(sys.argv[2]).read_text())
    rate = lambda d: d['killed'] / max(1, d['killed'] + d['survived'])
    need(rate(new) >= rate(old), 'mutation kill rate %.3f (killed %d of %d) >= baseline %.3f (%d of %d)' % (
        rate(new), new['killed'], new['killed'] + new['survived'], rate(old), old['killed'], old['killed'] + old['survived']))
except Exception as e:
    need(False, 'mutation json: %r' % (e,))
print('\n'.join(notes))
print('VERDICT:', 'ACCEPT pass 2' if ok else 'REJECT pass 2')
sys.exit(0 if ok else 1)
