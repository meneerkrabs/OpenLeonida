
import os, re, sys, json, time, hashlib, subprocess, traceback

W = '/path/to/home/.hermes/cache/scratch/sdk-native-backend'
S = '/path/to/home/projects/openleonida-mcp'
SDK = os.path.expanduser('~/ps5-payload-sdk')
os.chdir(W)

def rd(p):
    try:
        return open(p, errors='replace').read()
    except OSError:
        return None

def run(cmd, timeout=900):
    t0 = time.time()
    try:
        p = subprocess.run(cmd, shell=True, capture_output=True, text=True, timeout=timeout, stdin=subprocess.DEVNULL)
        return p.returncode, (p.stdout or '') + (p.stderr or ''), time.time() - t0
    except subprocess.TimeoutExpired:
        return 124, 'TIMEOUT', time.time() - t0

def tail(s, n):
    return '\n'.join(s.rstrip().splitlines()[-n:])

SECTIONS = []
def section(title):
    def deco(fn):
        SECTIONS.append((title, fn))
        return fn
    return deco

FILES = ['include/ps5_vise_backend_openleonida.h', 'src/ps5_vise_backend_openleonida.c', 'tests/host_test.c',
         'build_host.sh', 'build_ps5.sh', 'README.md']

@section('1 RUN (codex)')
def s1():
    st, en, rc = rd('start.txt'), rd('end.txt'), rd('rc.txt')
    dur = int(float(en) - float(st)) if st and en else None
    print('codex rc =', rc.strip() if rc else None, '| duration s =', dur, '' if dur is None else '(%d min %d s)' % (dur // 60, dur % 60))
    ev = []
    for l in (rd('events.jsonl') or '').splitlines():
        try:
            ev.append(json.loads(l))
        except Exception:
            pass
    types = {}
    for e in ev:
        types[e.get('type')] = types.get(e.get('type'), 0) + 1
    print('events', len(ev), types)
    tc = [e for e in ev if e.get('type') == 'turn.completed']
    print('usage', tc[-1].get('usage') if tc else None)
    cmds = [e['item'] for e in ev if e.get('type') == 'item.completed' and e.get('item', {}).get('type') == 'command_execution']
    print('codex commands:', len(cmds), '| nonzero exit:', sum(1 for c in cmds if c.get('exit_code') not in (0, None)))
    errs = [e for e in ev if e.get('type') in ('error', 'turn.failed')]
    print('error events:', [json.dumps(e)[:200] for e in errs[-3:]] or 'none')
    blob = (rd('events.jsonl') or '') + (rd('stderr.log') or '')
    print('model strings in logs:', sorted(set(re.findall(r'gpt-[0-9][A-Za-z0-9._-]*', blob)))[:6], '(passed: --model gpt-6.3-astra)')
    rc_, out, _ = run('ls -t ~/.codex/sessions/*/*/*/rollout-*.jsonl 2>/dev/null | head -6')
    for f in out.split():
        t = rd(f) or ''
        if 'sdk-native-backend' in t:
            print('codex session log', f)
            print('  models:', sorted(set(re.findall(r'"model":\s*"([^"]+)"', t)))[:4], '| effort:', sorted(set(re.findall(r'"effort":\s*"([^"]+)"', t)))[:3])
            break

@section('2 INTEGRITY / SCOPE')
def s2():
    print(run('cmp include/ps5_vise_host.h in/include/ps5_vise_host.h && cmp src/ps5_vise_host.c in/src/ps5_vise_host.c && echo RUNTIME_COPIES_BYTE_IDENTICAL')[1].strip())
    print('in/ + vendor/ files modified after start:', run('find in vendor -type f -newer start.txt')[1].strip() or 'none')
    print('files new/changed after start (excl. build/):')
    print(run("find . -type f -newer start.txt -not -path './build/*' | sort")[1].strip())

@section('3 DELIVERABLES + API NAMES')
def s3():
    for f in FILES:
        if os.path.exists(f):
            data = open(f, 'rb').read()
            n = data.count(b'\n')
            print('%-44s %5d lines %7d B sha256 %s exec=%s' % (f, n, len(data), hashlib.sha256(data).hexdigest()[:12], os.access(f, os.X_OK)))
        else:
            print('%-44s MISSING' % f)
    hdr = rd('include/ps5_vise_backend_openleonida.h') or ''
    names = ['PS5_OL_MAX_SLOTS', 'PS5_OL_LANES', 'ps5_ol_lookup_fn', 'ps5_ol_send_fn', 'ps5_ol_log_fn', 'ps5_ol_capability_fn',
             'ps5_ol_menu_open_fn', 'ps5_ol_deny_fn', 'ps5_ol_native_entry_t', 'ps5_ol_table_t', 'ps5_ol_table_lookup',
             'ps5_ol_backend_config_t', 'ps5_ol_stats_t', 'ps5_ol_backend_t', 'ps5_ol_backend_init', 'ps5_ol_backend_base',
             'ps5_ol_backend_stats', 'ps5_ol_backend_is_menu_open', 'ps5_ol_backend_install_host_hooks']
    print('prescribed API names missing in header:', [n for n in names if n not in hdr] or 'none')
    os.makedirs('build', exist_ok=True)
    open('build/hdrcheck.cpp', 'w').write('#include "ps5_vise_backend_openleonida.h"\nint main() { return 0; }\n')
    rc_, out, _ = run('c++ -std=c++17 -fsyntax-only -I vendor/VISE/sdk/include -I include build/hdrcheck.cpp')
    print('header compiles as C++17 (extern C guard): exit', rc_, out.strip()[:200])

@section('4 LIBRARY SOURCE HYGIENE')
def s4():
    src = rd('src/ps5_vise_backend_openleonida.c') or ''
    lines = src.splitlines()
    for pat in [r'\bmalloc\b', r'\bcalloc\b', r'\brealloc\b', r'\bfree\s*\(', r'\bprintf\b', r'snprintf', r'\bsprintf\b', r'#\s*include']:
        hits = [(i + 1, l.strip()[:70]) for i, l in enumerate(lines) if re.search(pat, l)]
        print('%-14s' % pat, hits[:8] if hits else 'none')
    print('static data/const lines (no function):')
    for i, l in enumerate(lines, 1):
        if re.match(r'\s*static\b', l) and '(' not in l:
            print('  ', i, l.strip()[:110])
    bad = []
    for f in FILES:
        for i, l in enumerate((rd(f) or '').splitlines(), 1):
            if re.search('[\U0001F300-\U0001FAFF\u2600-\u27BF]', l):
                bad.append((f, i))
    print('emoji-like chars:', bad[:5] or 'none')

@section('5 HOST BUILD + TESTS (own run: sh build_host.sh)')
def s5():
    rc_, out, dt = run('sh build_host.sh', timeout=900)
    print('build_host.sh exit =', rc_, '(%.1fs)' % dt)
    print(tail(out, 14))
    oks = [l.strip() for l in out.splitlines() if l.startswith('ok ')]
    uniq = []
    for l in oks:
        if l not in uniq:
            uniq.append(l)
    print('ok-lines total:', len(oks), '| distinct cases:', len(uniq))
    print('cases:', ' | '.join(u[2:].strip()[:34] for u in uniq))
    print('final lines:', [l.strip() for l in out.splitlines() if 'TESTS OK' in l or l.startswith('FAIL')])
    rc2, out2, _ = run('./build/host_test')
    print('direct ./build/host_test exit =', rc2, '|', [l.strip() for l in out2.splitlines() if 'TESTS OK' in l or l.startswith('FAIL')])
    rc3, out3, _ = run('cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wcast-qual -Wstrict-prototypes -Wmissing-prototypes -fsyntax-only -I vendor/VISE/sdk/include -I include src/ps5_vise_backend_openleonida.c tests/host_test.c')
    w = [l.strip()[:150] for l in out3.splitlines() if 'warning:' in l]
    print('extra strict flags (informational): %d warnings' % len(w), w[:4])

@section('6 PS5 BUILD (own run: sh build_ps5.sh)')
def s6():
    rc_, out, dt = run('sh build_ps5.sh', timeout=900)
    print('build_ps5.sh exit =', rc_, '(%.1fs)' % dt)
    print(tail(out, 40))
    nm = SDK + '/host/bin/llvm-nm'
    for o in ['build/ps5/ps5_vise_backend_openleonida.o', 'build/ps5/ps5_vise_host.o']:
        if not os.path.exists(o):
            print(o, 'MISSING')
            continue
        data = open(o, 'rb').read()
        print('-', o, len(data), 'B sha256', hashlib.sha256(data).hexdigest()[:16], '|', run('file -b ' + o)[1].strip())
        rc_, txt, _ = run(nm + ' ' + o)
        exp, loc, und = [], 0, []
        for l in txt.splitlines():
            p = l.split()
            if len(p) == 3:
                if p[1].isupper():
                    exp.append(p[1] + ' ' + p[2])
                else:
                    loc += 1
            elif len(p) == 2 and p[0] == 'U':
                und.append(p[1])
        print('  exported:', exp)
        print('  local symbols:', loc, '| undefined:', und)
        print('  compiler ident:', run("strings -a %s | grep -i -m2 'clang version'" % o)[1].strip().replace('\n', ' / '))
    rc_, out, _ = run(SDK + '/host/bin/prospero-clang -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I vendor/VISE/sdk/include -I include -c src/ps5_vise_backend_openleonida.c -o build/ps5/_verify.o && echo PS5_CC_WARNING_FREE')
    print('own prospero-clang -Werror compile:', out.strip()[-200:])
    try:
        os.remove('build/ps5/_verify.o')
    except OSError:
        pass

@section('7 MUTATION CHECK (own; copies in build/mut/)')
def s7():
    os.makedirs('build/mut', exist_ok=True)
    base = rd('src/ps5_vise_backend_openleonida.c') or ''
    muts = [
        ('NOT_FOUND->INTERNAL', r'VISE_ERR_NOT_FOUND', 'VISE_ERR_INTERNAL'),
        ('UNAVAILABLE->INTERNAL', r'VISE_ERR_UNAVAILABLE', 'VISE_ERR_INTERNAL'),
        ('NOT_SUPPORTED->INTERNAL', r'VISE_ERR_NOT_SUPPORTED', 'VISE_ERR_INTERNAL'),
        ('INVALID_ARG->INTERNAL', r'VISE_ERR_INVALID_ARG', 'VISE_ERR_INTERNAL'),
        ('return_count=0', r'(return_count\s*=\s*)[^;]+;', r'\g<1>0;'),
        ('max-slots+1', r'>\s*PS5_OL_MAX_SLOTS', '> (PS5_OL_MAX_SLOTS + 1u)'),
        ('max-args+1', r'>\s*VISE_NATIVE_MAX_ARGS', '> (VISE_NATIVE_MAX_ARGS + 1u)'),
        ('flags check off', r'flags\s*!=\s*0u?', 'flags != 0xFFFFu'),
        ('handler 0 accepted', r'handler\s*==\s*0u?\b', '0'),
    ]
    killed = survived = na = 0
    for name, pat, rep in muts:
        new, n = re.subn(pat, rep, base)
        if n == 0:
            print('  %-26s N/A (pattern not in source)' % name)
            na += 1
            continue
        open('build/mut/m.c', 'w').write(new)
        rc_, out, _ = run('cc -std=c11 -O1 -w -I vendor/VISE/sdk/include -I include src/ps5_vise_host.c build/mut/m.c tests/host_test.c -o build/mut/m.bin', timeout=120)
        if rc_ != 0:
            print('  %-26s COMPILE-ERROR (n=%d) %s' % (name, n, out.strip()[:80]))
            continue
        rc2, out2, _ = run('./build/mut/m.bin', timeout=30)
        failing = [l.strip()[:60] for l in out2.splitlines() if l.startswith('FAIL')][:2]
        if rc2 != 0:
            killed += 1
        else:
            survived += 1
        print('  %-26s %s (replacements=%d) %s' % (name, 'KILLED' if rc2 != 0 else 'SURVIVED', n, failing))
    print('mutants: killed=%d survived=%d n/a=%d' % (killed, survived, na))

@section('8 FIXTURES VS native_handlers.tsv')
def s8():
    tsv = {}
    for l in open(S + '/tools/game/native_handlers.tsv', errors='replace'):
        if l.startswith('#'):
            continue
        p = l.rstrip('\n').split('\t')
        if len(p) >= 3:
            try:
                tsv[int(p[1], 16)] = (int(p[0], 16), p[2])
            except ValueError:
                pass
    tests = rd('tests/host_test.c') or ''
    fix = [('PLAYER_ID', 0x26A8372BB81C7A4F, 0x707c550), ('PLAYER_PED_ID', 0x6471F11FF69D8A77, 0x707c1d0),
           ('GET_ENTITY_COORDS', 0x6C660BB25792A0F9, 0x6f5d2e0), ('SET_WEATHER_TYPE', 0x01F6A4A5A6E8B0E5, 0x6fc52e0),
           ('CLEAR_WEATHER_TYPE_PERSIST', 0xECE1B51627A201A3, 0x6fcc050)]
    for n, h, hd in fix:
        t = tsv.get(h)
        print('%-26s tsv=%s | hash in test=%s | handler in test=%s' % (n, 'match' if t and t[0] == hd else t,
              bool(re.search('0x%016x' % h, tests, re.I)), bool(re.search('0x0*%x\\b' % hd, tests, re.I))))
    for h in (0x5CE1AA79C886F927, 0xAEF704E212175383):
        print('raycast %#x in test: %s | tsv: %s' % (h, bool(re.search('%x' % h, tests, re.I)), tsv.get(h)))

@section('9 README (citations, ground truth, text)')
def s9():
    rm = rd('README.md') or ''
    lines = rm.splitlines()
    print('README lines:', len(lines), '| table rows:', sum(1 for l in lines if l.startswith('|')),
          '| numbered items:', sum(1 for l in lines if re.match(r'\s*\d+[.)] ', l)))
    pat = re.compile(r'((?:/path/to/home/|~/)?(?:[\w.\-]+/)*[\w.\-]+\.(?:c|h|py|md|tsv|hpp|sh|inc)):(\d+)(?:-(\d+))?')
    seen, unresolved, oor = [], [], []
    for m in pat.finditer(rm):
        p, a, b = m.group(1), int(m.group(2)), m.group(3)
        key = (p, a, b)
        if key in seen:
            continue
        seen.append(key)
        cands = [os.path.expanduser(p)] if p.startswith(('/', '~')) else [
            W + '/' + p, S + '/LeonidaMenu/src/' + p, S + '/mcp/' + p, S + '/' + p, W + '/in/' + p, W + '/vendor/VISE/sdk/include/' + p]
        fp = next((c for c in cands if os.path.isfile(c)), None)
        if not fp:
            unresolved.append(p)
            continue
        fl = (rd(fp) or '').splitlines()
        hi = int(b) if b else a
        if hi > len(fl) or a < 1:
            oor.append((p, a, b, len(fl)))
    print('distinct citations:', len(seen), '| unresolved paths:', unresolved[:6] or 'none', '| out of range:', oor[:6] or 'none')
    print('--- cited line text (first 30, for spot-check) ---')
    shown = 0
    for p, a, b in seen:
        cands = [os.path.expanduser(p)] if p.startswith(('/', '~')) else [
            W + '/' + p, S + '/LeonidaMenu/src/' + p, S + '/mcp/' + p, S + '/' + p, W + '/in/' + p, W + '/vendor/VISE/sdk/include/' + p]
        fp = next((c for c in cands if os.path.isfile(c)), None)
        if fp and shown < 30:
            fl = (rd(fp) or '').splitlines()
            if 1 <= a <= len(fl):
                print('  %s:%d%s | %s' % (os.path.basename(fp), a, '-' + b if b else '', fl[a - 1].strip()[:96]))
                shown += 1
    print('--- natives.h 20-60 (ground truth for handler/lanes claims) ---')
    print(run("sed -n '20,60p' %s/LeonidaMenu/src/natives.h | cut -c1-150" % S)[1])
    print('--- README text (lines cut to 175 chars, max 175 lines) ---')
    for l in lines[:175]:
        print(l[:175])

@section('10 CODEX FINAL MESSAGE (out.md, first 70 lines)')
def s10():
    t = rd('out.md') or '(empty)'
    print('\n'.join(l[:200] for l in t.splitlines()[:70]))

for title, fn in SECTIONS:
    print('\n===== ' + title + ' =====', flush=True)
    try:
        fn()
    except Exception:
        print('VERIFY-SCRIPT ERROR:', traceback.format_exc()[-700:])
