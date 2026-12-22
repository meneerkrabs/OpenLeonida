"""Offline native-index. Uitvoeren met python3 build_table.py."""
import csv
import json
import random
import re
from bisect import bisect_left
from collections import Counter, defaultdict
from hashlib import sha256
from itertools import combinations
from pathlib import Path

ROOT = Path(__file__).resolve().parent
IN = ROOT / 'inputs'
OUT = ROOT / 'data'
SOURCES = {'tsv': 'handlers-tsv', 'json': 'gta6-json', 'vise': 'vise'}
PRIORITY = ('vise', 'json', 'tsv')  # label only; PS5 addresses always come from TSV
HEADER = 'joaat-hash naam ps5_handler bron verificatie opmerkingen'.split()
TYPES = ('hash_multi_handler', 'handler_multi_hash', 'handler_multi_name',
         'hash_name_conflict', 'hash_namespace_conflict', 'name_multi_hash', 'name_multi_handler')


# Letterlijk uit tools/v06_quick_anims.py:40-51 via inputs/repo_notes.md
def joaat(text):
    """Jenkins one-at-a-time over the ASCII-lowercased name: v0.6 menu vaddr 0x669bf + finaliser at 0x2197a."""
    h = 0
    for c in text.encode('latin1'):
        if 0x41 <= c <= 0x5A:
            c += 0x20
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def write_tsv(file, header, rows):
    with (OUT / file).open('w', encoding='utf-8', newline='') as f:
        for row in [header, *rows]:
            if len(row) != len(header) or any(re.search(r'[\r\n\t]', x) for x in row):
                raise ValueError(row)
            f.write('\t'.join(row) + '\n')


def bare(name):
    return name.rsplit('::', 1)[-1].upper()


def ns(name):
    return name.rpartition('::')[0]


def hexsort(items):
    return sorted(items, key=lambda x: int(x, 16))


def label(sources):
    sources = set(sources)
    parts = [token for s, token in SOURCES.items() if s in sources]
    return '+'.join(parts) + ('-only' if len(parts) == 1 else '')


def lookup(labels, index):
    if type(index) is not int:
        raise ValueError(index)
    if index == -1:
        return ''
    if not 0 <= index < len(labels):
        raise ValueError(index)
    return labels[index]


def parse(s, row, j):
    addr = ''
    tags = []
    if s == 'tsv':
        addr, h, name, _, _ = row
        if not re.fullmatch('0x[0-9a-fA-F]{1,16}', addr) or not int(addr, 16):
            raise ValueError(addr)
        addr = hex(int(addr, 16))
    elif s == 'json':
        h, ix, name, _, _, _, _, _, _, bi, _ = row
        prefix = lookup(j['ns'], ix)
        if prefix and name:
            name = prefix + '::' + name
        basis = lookup(j['basis'], bi)
        if basis:
            tags.append('json_basis=' + basis)
    else:
        h, name = row['hash'], row['name']
        if not re.fullmatch('0x[0-9a-fA-F]+', row['rva']):
            raise ValueError(row['rva'])
        tags.append('vise_rva=' + row['rva'])
        if row.get('verified_x64_sig'):
            tags.append('vise_x64_sig=' + row['verified_x64_sig'])
    if not re.fullmatch(r'(?:0x)?[0-9a-fA-F]{16}', h) or not isinstance(name, str):
        raise ValueError(h)
    if any(re.search(r'[;\t\r\n]', field) for field in [name, *tags]):
        raise ValueError('Ongeldig scheidingsteken')
    return '0x%016X' % int(h, 16), addr.lower(), name.strip(), tags


def read_inputs(report, inputs=IN):
    j = json.loads((inputs / 'gta6_natives.json').read_text(encoding='utf-8'))
    v = json.loads((inputs / 'natives.1.0.2.1.json').read_text(encoding='utf-8'))
    with (inputs / 'native_handlers.tsv').open(encoding='utf-8') as f:
        header, *tsv = csv.reader(f, delimiter='\t', quoting=csv.QUOTE_NONE)
    if header != ['# runtime_handler', 'hash', 'name', 'params', 'return']:
        raise ValueError('Onjuiste kop in native_handlers.tsv')
    if v['schema'] != 'vise.native_map.v1':
        raise ValueError('Onbekend VISE-profiel')
    report['sha256'] = {name: sha256((inputs / name).read_bytes()).hexdigest()
                        for name in ('native_handlers.tsv', 'gta6_natives.json', 'natives.1.0.2.1.json')}
    report['builds'] = {'gta6-json': j['build'], 'vise': v['build']}
    names = {s: {} for s in SOURCES}
    addr = defaultdict(set)
    rev = defaultdict(set)
    tags = defaultdict(list)
    report['bronnen'] = {}
    gg = {}
    for s, rows in [('tsv', tsv), ('json', j['rows']), ('vise', v['natives'])]:
        c = dict(rijen=len(rows), misvormd=0, echt=0, leeg=0, placeholder=0)
        examples = {}
        for index, row in enumerate(rows, 1):
            try:
                h, a, n, extra = parse(s, row, j)
            except (TypeError, ValueError, KeyError, IndexError) as error:
                raise ValueError(f'{s}: invalid row {index}: {error}') from error
            if h in names[s]:
                raise ValueError(f'{s}: duplicate hash {h} at row {index}')
            if a and a in rev:
                raise ValueError(f'handler_multi_hash: {a} for {h} and {sorted(rev[a])}')
            kind = ('leeg' if not bare(n) else 'placeholder' if
                    re.fullmatch('_?0X[0-9A-F]+', bare(n)) else 'echt')
            c[kind] += 1
            if kind != 'echt':
                examples.setdefault(kind, [h, n])
                n = ''
            names[s][h] = n
            tags[h].extend(extra)
            if s == 'json':
                gg[h] = (lookup(j['basis'], row[9]), str(row[4]), row[7], row[8])
            if a:
                addr[h].add(a)
                rev[a].add(h)
        c['uniek'] = len(names[s])
        c['dubbel'] = len(rows) - c['misvormd'] - c['uniek']
        c['naamloos'] = c['leeg'] + c['placeholder']
        c['voorbeelden'] = examples
        report['bronnen'][s] = c
    return names, addr, rev, tags, gg


CHECKS = [
    ('TASK_GO_STRAIGHT_TO_COORD', '0xB0E190742894A84B', '0x71308a0'),
    ('TASK_FOLLOW_NAV_MESH_TO_COORD', '0xB1BB46ECEA2C5862', '0x7137080'),
    ('TASK_ENTER_VEHICLE', '0xB92F63573DF1AF55', '0x6eecbe0'),
    ('GET_ENTITY_COORDS', '0x6C660BB25792A0F9', '0x6f5d2e0'),
    ('REQUEST_MODEL', '0x9DB903CF05D701C5', '0x70d1e10'),
    ('PLAYER_PED_ID', '', '0x707c1d0'),
    ('HAS_MODEL_LOADED', '', '0x70d0cd0'),
    ('HAS_MODEL_LOADED', '', '0x70d2750'),
    ('GET_MODEL_DIMENSIONS', '', '0x6fc7d40'),
    ('ATTACH_ENTITY_TO_ENTITY', '', '0x6f63bb0'),
    ('SET_ENTITY_COORDS', '', '0x6f5e540'),
    ('FREEZE_ENTITY_POSITION', '', '0x6f721a0'),
]


def check_notes(names, best, addr, rev, aliases):
    def describe(hs):
        return [dict(hash=h, naam=best[h] or '_'+h, handlers=hexsort(addr[h]),
                     tsv=names['tsv'].get(h, '')) for h in sorted(hs)]

    checks = []
    for n, h, a in CHECKS:
        matched = {k for k in rev.get(a, ()) if bare(best[k]) == n and (not h or k == h)}
        actual = {k for k in aliases.get(n, {}) if bare(best[k]) == n}
        checks.append(dict(naam=n, hash=h, handler=a, klopt=bool(matched),
                           op_hash=describe([h] if h in best else []),
                           op_handler=describe(rev.get(a, ())), op_naam=describe(actual)))
    return checks


def evidence(best, addr, report):
    # Handmatig geselecteerde letterlijke fragmenten. De build blijft zelfstandig
    # reproduceerbaar met alleen de invoer en dit bewijsbestand.
    valid = {}
    errors = []
    with (OUT / 'native_verification_evidence.tsv').open(encoding='utf-8') as f:
        reader = csv.reader(f, delimiter='\t', quoting=csv.QUOTE_NONE)
        if next(reader, []) != ['hash', 'handler', 'naam', 'evidence', 'letterlijk citaat']:
            raise ValueError('Onjuiste kop in bewijsbestand')
        for i, row in enumerate(reader, 2):
            if len(row) != 5:
                errors.append(f'regel {i} mist de vijf bewijsvelden')
                continue
            h, a, n, ref, quote = row
            if h not in best or not a or a not in addr[h]:
                errors.append(f'regel {i} onbekend paar {h} {a}')
            elif not best[h] or n != best[h] or not re.fullmatch(r'/[^;]+:[1-9][0-9]*', ref):
                errors.append(f'regel {i} onjuiste naam of verwijzing voor {h} {a}')
            elif not quote.strip() or len(quote) > 200 or (h, a) in valid:
                errors.append(f'regel {i} ongeldig citaat of dubbel bewijs voor {h} {a}')
            else:
                valid[h, a] = dict(hash=h, handler=a, naam=n, evidence=ref, citaat=quote)
    report.update(bewijs=list(valid.values()), bewijsfouten=errors)
    return valid


def sample(names, aliases, report):
    controls = {x: '0x%08x' % joaat(x) for x in ['dict', 'cped']}
    ok = controls == {'dict': '0x1715cbb7', 'cped': '0x94821659'}
    cols = [k+'_'+p for k in ['kaal', 'volledig'] for p in ['64', 'laag', 'hoog']]
    rows = []
    pool = sorted(n for n, hs in aliases.items() if len(set.union(*hs.values())) >= 2)
    if ok:
        rng = random.Random(20261220)
        selection = rng.sample(pool, min(50, len(pool)))
        if len(selection) < 50:
            rest = sorted(aliases.keys() - set(pool))
            selection.extend(rng.sample(rest, min(len(rest), 50-len(selection))))
        for n in selection:
            # Bij een alias op meerdere hashes geldt dezelfde bronprioriteit.
            h, name = next((h, names[s][h]) for s in PRIORITY
                           for h in sorted(aliases[n]) if s in aliases[n][h])
            v = int(h, 16)
            values = [joaat(n), joaat(name) if ns(name) else None]
            flags = [str(int(x == y)) if x is not None else '' for x in values
                     for y in (v, v & 0xffffffff, v >> 32)]
            rows.append([h, n, name] + ['0x%08x' % x if x is not None else '' for x in values] + flags)
    write_tsv('joaat_sample.tsv', ['hash', 'kaal', 'naam', 'joaat_kaal', 'joaat_volledig']+cols, rows)
    report['joaat'] = dict(controles=controls, geslaagd=ok, pool=len(pool), n=len(rows),
                           met_namespace=sum(bool(r[4]) for r in rows),
                           treffers={c: sum(r[i+5]=='1' for r in rows) for i,c in enumerate(cols)} if ok else {})


def overlaps(names, report):
    keys = {s: set(m) for s, m in names.items()}
    union = sorted(set.union(*keys.values()))
    real = {s: {h for h, n in m.items() if n} for s, m in names.items()}
    sets = {s: {bare(n) for n in m.values() if n} for s, m in names.items()}
    report['unie'] = len(union)
    report['alle_drie'] = len(set.intersection(*keys.values()))
    report['alleen'] = {s: len(k - set.union(*(keys[o] for o in keys if o != s))) for s,k in keys.items()}
    report['overlap'] = {}
    for s, t in combinations(names, 2):
        both = keys[s] & keys[t]
        named = real[s] & real[t]
        same = {h for h in named if bare(names[s][h]) == bare(names[t][h])}
        different_ns = {h for h in named if ns(names[s][h]) and ns(names[t][h])
                        and ns(names[s][h]).upper() != ns(names[t][h]).upper()}
        report['overlap'][s+'&'+t] = dict(
            hashes=len(both), namen=len(sets[s] & sets[t]), gelijk=len(same),
            anders=len(named-same), naamloos=len(both-named),
            een_naamloos=len(both & (real[s] ^ real[t])),
            beide_naamloos=len(both - real[s] - real[t]),
            namespace_verschilt=len(different_ns), alleen_namespace=len(same & different_ns))
    coverage = {s: len(keys['tsv'] & k) for s,k in real.items()}
    coverage.update(extern=len(keys['tsv'] & (real['json'] | real['vise'])),
                    nergens=len(keys['tsv'] - set.union(*real.values())))
    report['tsv_met_naam'] = coverage
    return union


def index_names(union, names, tags):
    best = {}
    aliases = defaultdict(lambda: defaultdict(set))
    sources = {}
    for h in union:
        sources[h] = label([s for s in names if h in names[s]])
        d = {s: names[s][h] for s in PRIORITY if names[s].get(h)}
        best[h] = next(iter(d.values()), '')
        if not best[h]:
            tags[h].append('unnamed')
        for s, n in d.items():
            aliases[bare(n)][h].add(s)
    return best, aliases, sources


def crosswalk(names, best):
    """Measure gta6.gg against the chosen labels and the union without that index."""
    gg, vise, tsv = names['json'], names['vise'], names['tsv']
    named = {h for h, n in gg.items() if n}
    comparable = {h for h in named if best.get(h)}
    namespaces = {h for h in comparable if ns(gg[h]) and ns(best[h])}
    same = sum(bare(gg[h]) == bare(best[h]) for h in comparable)
    same_ns = sum(ns(gg[h]).upper() == ns(best[h]).upper() for h in namespaces)
    return dict(in_tabel=len(gg.keys() & best.keys()), met_handler=len(gg.keys() & tsv.keys()),
                met_naam=len(named), namespaces=len({ns(gg[h]) for h in named if ns(gg[h])}),
                naam_gelijk=same, naam_anders=len(comparable) - same,
                namespace_gelijk=same_ns, namespace_anders=len(namespaces) - same_ns,
                nieuwe_hashes=len(gg.keys() - vise.keys() - tsv.keys()),
                nieuwe_namen=sum(not (vise.get(h) or tsv.get(h)) for h in named),
                tsv_placeholder_met_naam=sum(not tsv[h] for h in named & tsv.keys()))


# Manual judgments are not another native source or console evidence.
REVIEWS = {
    'vise_profile': ('vise', 'priority'),
    'vise_signature': ('vise', 'priority'),
    'json_signature': ('json', 'priority'),
    'ambiguous_effect': ('vise', 'open'),
    'ambiguous_polarity': ('vise', 'open'),
    'return_mismatch': ('vise', 'open'),
}


def read_reviews(path, names, gg):
    reviews = {}
    with path.open(encoding='utf-8') as f:
        reader = csv.reader(f, delimiter='\t', quoting=csv.QUOTE_NONE)
        if next(reader, []) != 'hash vise json returns ret signature reden onderbouwing'.split():
            raise ValueError('Bad game code review header')
        for i, row in enumerate(reader, 2):
            if len(row) != 8:
                raise ValueError(f'Bad game code review row {i}')
            h, vise, index, returns, ret, signature, reason, note = row
            if (h in reviews or not note.strip() or reason not in REVIEWS
                    or names['vise'].get(h) != vise or names['json'].get(h) != index
                    or gg.get(h) != ('game code', returns, ret, signature)):
                raise ValueError(f'Duplicate, invalid or stale game code review at {i}: {h}')
            reviews[h] = reason
    return reviews


def normalized(name):
    return ns(name).upper(), bare(name).removeprefix('_')


def namespace_hint(h, addr, anchors, tags):
    """Use only the closest fully agreed PS5 label on either side, never an Xbox RVA."""
    if not addr[h]:
        return ''
    here = int(next(iter(addr[h])), 16)
    i = bisect_left(anchors, (here,))
    if not 0 < i < len(anchors):
        return ''
    left, right = anchors[i-1:i+1]
    tags[h].append('ns_context[' + '|'.join(f'{k}={prefix}:{a-here:+d}'
                                            for a, k, prefix in (left, right)) + ']')
    if left[2] == right[2] and max(here-left[0], right[0]-here) <= 0x800:
        return left[2]
    return ''


def name_decision(h, labels, aliases, external_pairs, basis, hint, reviews):
    """Return source, decision strength and reason. Never infer a PS5 address."""
    default = next(iter(labels))  # PRIORITY, including when evidence is inconclusive
    if hint is not None:
        if hint and set(labels) == {'vise', 'json'}:
            for source, name in labels.items():
                if ns(name).upper() == hint:
                    return source, 'priority', source + '_namespace_context'
        return default, 'open', 'namespace_boundary'
    words = {s: normalized(n)[1] for s, n in labels.items()}
    if len(set(words.values())) == 1:
        return default, 'label', 'leading_underscore'
    if 'vise' not in labels or not ns(labels['vise']):
        return default, 'open', 'missing_profile'
    if 'json' not in labels:
        others = [sources for key, sources in aliases[bare(labels['tsv'])].items()
                  if key != h and 'vise' in sources]
        if any('json' in sources for sources in others):
            return 'vise', 'priority', 'tsv_alias_in_both'
        if others:
            return 'vise', 'priority', 'tsv_alias_in_vise'
        return 'vise', 'priority', 'vise_over_tsv'
    if not ns(labels['json']):
        return default, 'open', 'missing_namespace'
    if words['vise'] == words['json']:
        return 'vise', 'label', 'external_agreement'
    if 'tsv' in labels:
        return default, 'open', 'three_way_disagreement'
    prefix = ns(labels['vise']).upper() + '_'
    if words['vise'].removeprefix(prefix) == words['json'].removeprefix(prefix):
        return 'vise', 'label', 'namespace_prefix'
    if (normalized(labels['json']), normalized(labels['vise'])) in external_pairs:
        return default, 'open', 'swapped_alias'
    if basis == 'game code':
        if h not in reviews:
            raise ValueError(f'Missing game code review: {h}')
        reason = reviews.pop(h)
        return *REVIEWS[reason], reason
    reasons = {'RDR3': 'vise_over_rdr3', 'hand': 'vise_over_hand', '': 'vise_over_unattributed'}
    if basis in reasons:
        return 'vise', 'priority', reasons[basis]
    return default, 'open', 'unreviewed_basis'


def find_conflicts(names, best, aliases, addr, rev, tags, gg=None, reviews=None):
    """Finalize best in place, keeping all aliases for reverse lookups."""
    gg = gg or {}
    reviews = dict(reviews or {})
    external_pairs = {(normalized(n), normalized(names['json'][h]))
                      for h, n in names['vise'].items() if n and names['json'].get(h)}
    anchors = sorted((int(a, 16), h, ns(n).upper()) for h, n in names['vise'].items()
                     if ns(n) and n == names['json'].get(h) for a in addr[h])
    conflicts = {k: [] for k in TYPES}

    def add(kind, key, values, origin='handlers-tsv', choice='-', status='open', reason=None):
        conflicts[kind].append([kind, key, ','.join(values), origin, choice, status, reason or kind])

    for h in best:
        d = {s: names[s][h] for s in PRIORITY if names[s].get(h)}
        prefixes = {s: ns(n) for s, n in d.items() if ns(n)}
        different_ns = len({v.upper() for v in prefixes.values()}) > 1
        different = len(set(map(bare, d.values()))) > 1
        if different:
            vals = [s+'='+n for s,n in d.items()]
            tags[h].append('name_conflict['+'|'.join(vals)+']')
            basis = gg[h][0] if h in gg else ''
            hint = namespace_hint(h, addr, anchors, tags) if different_ns else None
            source, status, reason = name_decision(h, d, aliases, external_pairs, basis, hint, reviews)
            best[h] = d[source]
            tags[h].append(f'name_decision[{status}:{reason}]')
            add('hash_name_conflict', h, vals, label(d), best[h], status, reason)
        if different_ns:
            vals = [s+'='+v for s,v in prefixes.items()]
            tags[h].append('ns_conflict['+'|'.join(vals)+']')
            if not different:
                add('hash_namespace_conflict', h, vals, label(prefixes), best[h], reason='namespace_disagreement')
        if len(addr[h]) > 1:
            tags[h].append('multi_handler['+','.join(hexsort(addr[h]))+']')
            add('hash_multi_handler', h, hexsort(addr[h]))
    if reviews:
        raise ValueError(f'Unused game code reviews: {sorted(reviews)}')
    for a in hexsort(rev):
        hs = rev[a]
        if len(hs) > 1:
            add('handler_multi_hash', a, sorted(hs))
            nn = {bare(m[h]) for m in names.values() for h in hs if m.get(h)}
            if len(nn) > 1:
                add('handler_multi_name', a, sorted(nn),
                    label(s for s in names if s == 'tsv' or any(names[s].get(h) for h in hs)))
    for n in sorted(aliases):
        hs = aliases[n]
        with_addr = [h for h in sorted(hs) if addr[h]]
        aa = {a for h in with_addr for a in addr[h]}
        if len(hs) > 1:
            add('name_multi_hash', n, sorted(hs), ','.join(h+'='+label(hs[h]) for h in sorted(hs)),
                reason='ambiguous_source_alias')
            for h in hs:
                if bare(best[h]) == n:
                    tags[h].append('dup_name[%d]' % len(hs))
        if len(aa) > 1:
            origin = ','.join(h+'='+label(hs[h]) for h in with_addr)
            add('name_multi_handler', n, hexsort(aa), 'handlers-tsv,'+origin, reason='ambiguous_source_alias')
    return conflicts


def table_rows(best, sources, addr, rev, tags, proof):
    rows = []
    for h, n in best.items():
        for a in hexsort(addr[h]) or ['']:
            notes = tags[h].copy()
            if a and len(rev[a]) > 1:
                notes.append('shared_handler['+','.join(sorted(rev[a])[:5])+']')
            status = 'kandidaat'
            if (h,a) in proof:
                status = 'console-bewezen'
                notes.append('evidence='+proof[h,a]['evidence'])
            rows.append([h, n or '_'+h, a, sources[h], status, ';'.join(notes)])
    return rows


def findings(r):
    coverage = r['tsv_met_naam']
    return [
        f"{sum(not c['klopt'] for c in r['notities'])} notitieparen wijken af van de gekozen naam.",
        f"{r['conflicten']['hash_name_conflict']} hashes hebben uiteenlopende kale namen.",
        f"{r['conflicten']['name_multi_hash']} namen uit de bronnen verwijzen naar meerdere hashes, "
        f"{r['conflicten']['name_multi_handler']} ook naar meerdere handlers.",
        f"{r['overlap']['tsv&vise']['anders']} echte TSV-namen wijken af van VISE op dezelfde hash.",
        f"{coverage['vise']-coverage['json']} meer TSV-hashes krijgen een naam via VISE dan via gta6-json.",
        f"{r['zonder_handler']} hashes hebben geen PS5-handler.",
        f"{coverage['nergens']} TSV-hashes hebben nergens een naam.",
        f"{r['overlap']['json&vise']['namespace_verschilt']} hashes hebben verschillende namespaces in JSON en VISE."
    ]


def describe(rows):
    return ', '.join(x['hash']+' '+x['naam']+' '+('/'.join(x['handlers']) or 'geen handler')
                     for x in rows) or '—'


def markdown(r):
    lines = ['# GTA VI · offline native-tabel', '',
             'GTA6-index '+r['builds']['gta6-json']+' en VISE Xbox '+r['builds']['vise']+'. '
             'De sleutel `joaat-hash` bevat de oorspronkelijke 64-bits native-hash. '
             'Alle PS5-adressen komen uit handlers-tsv. VISE-RVA’s staan alleen in opmerkingen.', '',
             '## Dekking', '']
    def table(headers, rows):
        lines.extend(['| '+' | '.join(headers)+' |', '|'+ '---|'*len(headers)])
        for row in rows:
            lines.append('| '+' | '.join(str(x).replace('|', '\\|') for x in row)+' |')
        lines.append('')

    fields = ['rijen', 'uniek', 'dubbel', 'misvormd', 'echt', 'naamloos', 'leeg', 'placeholder']
    table(['Invoer', 'SHA-256'], r['sha256'].items())
    table(['Bron']+fields, [[s]+[v[k] for k in fields] for s,v in r['bronnen'].items()])
    for s,v in r['bronnen'].items():
        for kind,(h,n) in v['voorbeelden'].items():
            lines.append(f"- {s} · {kind} bij `{h}` met waarde `{json.dumps(n)}`.")
    lines.extend(['', f"De unie telt **{r['unie']} hashes** en {r['rijen']} rijen. "
                  f"{r['alle_drie']} hashes staan in alle bronnen. Alleen per bron geldt "
                  + ', '.join(f"{s} {v}" for s,v in r['alleen'].items())+'.', ''])
    table(['Broncombinatie', 'Rijen'], r['bron'].items())
    table(['Verificatie', 'Rijen'], r['verificatie'].items())
    lines.extend(['## Overlap', '',
                  'De naamdoorsnede telt unieke kale namen zonder onderscheid naar hoofdletters. '
                  'De overige vergelijkingen gebruiken uitsluitend gedeelde hashes. '
                  'Naamloos omvat één of beide kanten. Namespacevergelijkingen vereisen twee bekende namespaces.', ''])
    fields = list(next(iter(r['overlap'].values())))
    table(['Paar']+fields, [[s]+[v[k] for k in fields] for s,v in r['overlap'].items()])
    table(['Naam voor TSV-hash', 'Hashes'], r['tsv_met_naam'].items())
    lines.extend(['Extern betekent gta6-json of VISE.', '', '## gta6.gg tegenover de gekozen tabel', '',
                  'gta6-json is de gta6.gg-index, geen extra stem. Nieuwe hashes en namen zijn gemeten '
                  'ten opzichte van VISE + TSV; naam- en namespacevergelijkingen vereisen twee bekende waarden. '
                  'De index levert geen PS5-adressen.', ''])
    table(['Meting', 'Aantal'], r['gta6.gg'].items())
    lines.extend(['## Opvallende verschillen', ''])
    lines.extend('- '+x for x in r['opvallend'])
    lines.extend(['', '## Conflicten', '',
                  'Alle echte namen uit de bronnen tellen mee voor omgekeerde zoekacties, inclusief afgewezen aliassen. '
                  'Standaard geldt VISE, dan gta6-json, dan TSV. De tag dup_name geldt voor de gekozen naam. '
                  'handler_multi_name vereist verschillende hashes. hash_namespace_conflict telt uitsluitend '
                  'gelijke kale namen met andere namespaces. Bij een afwijkende naam én namespace telt de hash '
                  'eenmaal onder hash_name_conflict. Alle gevallen staan in [conflicts.tsv](conflicts.tsv).', ''])
    table(['Type','Aantal'], r['conflicten'].items())
    lines.extend(['`label` is overeenstemming na spellingcontrole of tussen beide externe bronnen. '
                  '`priority` kiest de sterkste naambron zonder overeenstemming. `open` behoudt het '
                  'profiel als weergavenaam, niet als oordeel. Geen van de drie is consolebewijs. '
                  'Omgekeerde aliassen hebben geen unieke keuze.', '',
                  'Zie de [beslisregels](../../../../docs/native-table-status.md) en '
                  '[signatuurbeoordelingen](../inputs/game_code_reviews.tsv) '
                  f"(SHA-256 `{r['review_sha256']}`). Alleen `json_signature` en `json_namespace_context` "
                  'geven gta6.gg voorrang op VISE.', ''])
    table(['Status', 'Reden', 'Hashes'], [(status, reason, count) for status, reasons in r['naamkeuzes'].items()
                                          for reason, count in reasons.items()])
    lines.extend(['### Alle open naamkeuzes', ''])
    table(['Hash', 'Weergavenaam', 'Reden'], r['open_namen'])
    for k, examples in r['voorbeelden'].items():
        if examples:
            lines.extend(['### '+k, ''])
            table(['Sleutel','Waarden','Bronnen'], examples)
    lines.extend(['## Controle van de notities', '',
                  'Een ontbrekende verwachte hash is aangegeven met een streep. De controle gebruikt de gekozen naam. '
                  'De zoekactie op naam toont de gekozen koppeling als het genoteerde adres afwijkt.', ''])
    table(['Notitie','Hash','Handler','Klopt','Op hash','Op handler','Op naam'],
          [[x['naam'], x['hash'] or '—', x['handler'], 'ja' if x['klopt'] else 'nee',
            describe(x['op_hash']), describe(x['op_handler']), describe(x['op_naam'])] for x in r['notities']])
    lines.extend(['SET_ENTITY_COORDS staat als hex-placeholder in deze handlerlijst. De letterlijke naam ontbreekt '
                  'zoals in COORDINATION.md regel 81. De koppeling komt van de andere bronnen. '
                  'De skill meldt op regel 97 een 1 bij 0x70d0cd0 en uitval op 0x70d2750. '
                  'Beide blijven kandidaat. Dezelfde TSV-naam bij een ander adres bewijst geen werking.', '',
                  '## Consolebewijs', '',
                  r['bewijsbeleid'], '',
                  'Alleen expliciete bestaande waarnemingen gelden. Er was geen consolecontact. '
                  'COORDINATION.md regel 49 plaatst de regels eronder op de PS5. '
                  'Bij GET_ENTITY_TYPE is de naam eenduidig gekoppeld. De freeze-meting betreft de aangegeven '
                  'handler, zie ook COORDINATION.md regel 372. Deze observaties bewijzen geen volledige signatuur.', ''])
    table(['Naam', 'Hash', 'Handler', 'Vindplaats', 'Letterlijk fragment'],
          [[x[k] for k in ('naam','hash','handler','evidence','citaat')] for x in r['bewijs']])
    lines.extend(['- FOUT '+x for x in r['bewijsfouten']])
    lines.extend(['', 'PLAYER_ID en GET_PED_MAX_HEALTH hebben tegenstrijdige adreslabels '
                  '(COORDINATION.md regels 50 en 375). GET_MODEL_DIMENSIONS heeft een maatvoorbeeld '
                  'in de skill op regel 67 zonder expliciete PS5-vermelding bij die meting. '
                  'Een werkende parameterindeling of een losse 1 is onvoldoende bewijs.', '',
                  '## Joaat', ''])
    j = r['joaat']
    lines.append('Positieve controles '+', '.join(k+' = '+v for k,v in j['controles'].items())+'.')
    if j['geslaagd']:
        lines.extend(['', f"Uit {j['pool']} gesorteerde kale namen in minstens twee bronnen zijn "
                      f"{j['n']} namen getrokken met seed 20261220. Bij aliassen bepaalt de bronprioriteit "
                      f"de hash. Voor {j['met_namespace']} is de namespace bekend.", ''])
        table(['Vergelijking','Treffers'], j['treffers'].items())
        if not any(j['treffers'].values()):
            lines.append('Geen overeenkomst in deze steekproef. Dit ondersteunt de repo-notitie en '
                         'identificeert de hashfunctie niet.')
    else:
        lines.append('FOUT bij positieve controle. Geen interpretatie.')
    return '\n'.join(lines)+'\n'


def summary(r):
    for k in ('bronnen','unie','alle_drie','alleen','overlap','tsv_met_naam','rijen','bron',
              'verificatie','conflicten','gta6.gg','naamkeuzes','joaat','bewijsfouten'):
        print(k, json.dumps(r[k], ensure_ascii=False))
    for k, group in r['voorbeelden'].items():
        for key, values, _ in group[:3]:
            print(k, key, values)
    for x in r['notities']:
        print(x['naam'], x['handler'], 'OK' if x['klopt'] else 'AFWIJKING', describe(x['op_handler']),
              '' if x['klopt'] else 'op naam '+describe(x['op_naam']))
    for x in r['opvallend']:
        print('-', x)


def main():
    OUT.mkdir(exist_ok=True)
    r: dict = {'bewijsbeleid': (
        'De build vertrouwt de handmatig beoordeelde fragmenten in native_verification_evidence.tsv. '
        'Hij controleert het paar, de gekozen naam, de vorm van de verwijzing en de citaatlengte. '
        'De oorspronkelijke documenten worden bij een herbouw niet opnieuw ingelezen. '
        'Controleer bij wijzigingen elk citaat letterlijk op de vermelde regel en beoordeel het effect opnieuw.'
    )}
    names, addr, rev, tags, gg = read_inputs(r)
    review_file = IN / 'game_code_reviews.tsv'
    reviews = read_reviews(review_file, names, gg)
    r['review_sha256'] = sha256(review_file.read_bytes()).hexdigest()
    union = overlaps(names, r)
    best, aliases, sources = index_names(union, names, tags)
    conflicts = find_conflicts(names, best, aliases, addr, rev, tags, gg, reviews)
    r['open_namen'] = [[row[1], row[4], row[6]] for row in conflicts['hash_name_conflict'] if row[5] == 'open']
    r['gta6.gg'] = crosswalk(names, best)
    r['naamkeuzes'] = {status: Counter(row[6] for row in conflicts['hash_name_conflict'] if row[5] == status)
                       for status in ('label', 'priority', 'open')}
    proof = evidence(best, addr, r)
    rows = table_rows(best, sources, addr, rev, tags, proof)
    r.update(rijen=len(rows), bron=Counter(x[3] for x in rows), verificatie=Counter(x[4] for x in rows),
             zonder_handler=sum(not x[2] for x in rows),
             conflicten={k: len(v) for k,v in conflicts.items()},
             voorbeelden={k: [x[1:4] for x in v[:10]] for k,v in conflicts.items()},
             notities=check_notes(names, best, addr, rev, aliases))
    r['opvallend'] = findings(r)
    sample(names, aliases, r)
    write_tsv('native_table.tsv', HEADER, rows)
    write_tsv('conflicts.tsv', ['type','sleutel','waarden','bronnen','keuze','status','reden'],
              [x for group in conflicts.values() for x in group])
    (OUT / 'native_table_report.json').write_text(json.dumps(r, indent=2, ensure_ascii=False)+'\n', encoding='utf-8')
    (OUT / 'native_table_report.md').write_text(markdown(r), encoding='utf-8')
    summary(r)
    if r['bewijsfouten'] or not r['joaat']['geslaagd']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
