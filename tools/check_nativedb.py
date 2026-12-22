"""Check both public JSON inputs, the offline SQLite snapshot and all native tables."""
import argparse
from collections import Counter
import csv
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parent
TABLE = TOOLS / 'romp/sdk-native-table'
BUILDS = {'gta6_natives.json': '20261129-0653901f-r2', 'natives.1.0.2.1.json': '1.0.2.1'}
# Same gta6.gg build, with one unused basis label. Check both raw and normalized bytes.
COMMUNITY_SHA = '63719c69b545fb0287f4a7d682558c59d43c967f5b0635c27400f71eb75abe74'
# SHA-256 of compact JSON of the local gta6_natives.db query below, not the DB file.
SNAPSHOT = '343af3cb629d73b85f9cc37d6688033d83849b580b46a2e85eaf6847ae2fb8b6'


def parse_manifest(manifest):
    hashes = {}
    for line in manifest:
        match = re.fullmatch(r'([0-9a-f]{64})  (\S+)', line)
        if not match or match[2] in hashes:
            raise ValueError(f'Bad or duplicate inputs/SHA256SUMS entry: {line!r}')
        hashes[match[2]] = match[1]
    if set(hashes) != {'native_handlers.tsv', *BUILDS}:
        raise ValueError('Expected exactly the three native sources in inputs/SHA256SUMS')
    return hashes


def checked_source(filename, raw, expected):
    if filename == 'gta6_natives.json' and sha256(raw).hexdigest() == COMMUNITY_SHA:
        raw = raw.replace(b',"community"],"rows":', b'],"rows":', 1)
    if sha256(raw).hexdigest() != expected:
        raise ValueError(f'{filename} does not match inputs/SHA256SUMS')
    if filename in BUILDS and json.loads(raw).get('build') != BUILDS[filename]:
        raise ValueError(f'{filename}: expected build {BUILDS[filename]}')
    return raw


def check_snapshot(inputs, db):
    index = json.loads((inputs / 'gta6_natives.json').read_bytes())
    handlers = {r['hash'].lower(): r['# runtime_handler'] for r in read_tsv(inputs / 'native_handlers.tsv')}
    rows = []
    # The DB's historical 'funcs' and 'decoded' columns store scripts and return count.
    for key, ns, name, argc, returns, scripts, calls, ret, sig, basis, _flags in index['rows']:
        key = '0x' + key.lower()
        rows.append((key, handlers.get(key), index['ns'][ns] if ns >= 0 else '', name,
                     argc, scripts, calls, ret, sig or '', index['basis'][basis] if basis >= 0 else '', returns))
    rows.sort()
    if db:
        with sqlite3.connect(db.resolve().as_uri() + '?mode=ro', uri=True) as conn:
            if rows != conn.execute('SELECT hash,address,ns,name,nparams,funcs,calls,ret,signature,basis,decoded '
                                    'FROM natives ORDER BY hash').fetchall():
                raise SystemExit('Local SQLite rows differ from gta6.gg + PS5 handlers')
    digest = sha256(json.dumps(rows, separators=(',', ':')).encode()).hexdigest()
    if digest != SNAPSHOT:
        raise SystemExit(f'Offline SQLite snapshot mismatch: {digest}')
    print(f'SQLite snapshot OK: {len(rows)} hashes, {sum(r[1] is not None for r in rows)} PS5 handlers')
    return handlers


def audit(table, conflicts, handlers, report):
    """Check the full PS5 projection (not just SQLite's subset) and the decision ledger."""
    by_hash = {row['joaat-hash']: row for row in table}
    if len({h.lower() for h in by_hash}) != len(table) or len(table) != report['unie']:
        raise ValueError('Duplicate or missing table hash')
    actual = {h.lower(): row['ps5_handler'] for h, row in by_hash.items() if row['ps5_handler']}
    if actual != handlers or len({int(a, 16) for a in actual.values()}) != len(actual):
        raise ValueError('PS5 handler mapping is not one-to-one or differs from native_handlers.tsv')

    proof = {(r['hash'], r['handler'], r['naam']) for r in report['bewijs']}
    verified = {(h, r['ps5_handler'], r['naam']) for h, r in by_hash.items()
                if r['verificatie'] == 'console-bewezen'}
    if verified != proof or Counter(r['verificatie'] for r in table) != report['verificatie']:
        raise ValueError('Table differs from console proof')
    pending = {h for h, row in by_hash.items() if 'name_conflict[' in row['opmerkingen']
               or 'name_decision[' in row['opmerkingen']}
    counts = Counter(dict.fromkeys(report['conflicten'], 0))
    reasons = {s: Counter() for s in ('label', 'priority', 'open')}
    unresolved = []
    seen = set()
    for row in conflicts:
        kind, key = row['type'], row['sleutel']
        status, reason = row['status'], row['reden']
        if (kind, key) in seen or not reason or not reason.strip():
            raise ValueError(f'Duplicate or unexplained conflict: {kind} {key}')
        seen.add((kind, key))
        counts[kind] += 1
        if kind == 'hash_name_conflict':
            labels = dict(pair.split('=', 1) for pair in row['waarden'].split(','))
            source = 'json' if reason in ('json_signature', 'json_namespace_context') else 'vise'
            required = [f'name_decision[{status}:{reason}]',
                        'name_conflict[' + row['waarden'].replace(',', '|') + ']']
            if key not in pending or status not in reasons or row['keuze'] != labels.get(source):
                raise ValueError(f'Inconsistent name conflict source: {key}')
            tags = [t for t in by_hash[key]['opmerkingen'].split(';')
                    if t.startswith(('name_conflict[', 'name_decision['))]
            if row['keuze'] != by_hash[key]['naam'] or sorted(tags) != sorted(required):
                raise ValueError(f'Inconsistent name conflict: {key}')
            if status == 'open':
                unresolved.append([key, row['keuze'], reason])
            pending.remove(key)
            reasons[status][reason] += 1
        elif kind in ('name_multi_hash', 'name_multi_handler'):
            if (row['keuze'], status, reason) != ('-', 'open', 'ambiguous_source_alias'):
                raise ValueError(f'Ambiguous alias conflict: {key}')
        elif kind != 'hash_namespace_conflict' or (status, reason) != ('open', 'namespace_disagreement'):
            raise ValueError(f'Unexpected conflict: {kind} {key}')
    if (pending or dict(counts) != report['conflicten'] or reasons != report['naamkeuzes']
            or unresolved != report['open_namen']):
        raise ValueError('Missing conflict or mismatched conflict totals')


def read_tsv(path):
    with path.open(encoding='utf-8') as f:
        return list(csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE))


def check_status(doc, report, digest):
    for status, reasons in report['naamkeuzes'].items():
        rows = [line for line in doc.splitlines() if line.startswith(f'| `{status}`:')]
        if len(rows) != 1 or rows[0].split('|')[-2].strip() != str(sum(reasons.values())):
            raise ValueError(f'native-table-status.md: stale or missing {status} total')
    if f'Actuele tabel-SHA-256: `{digest}`' not in doc:
        raise ValueError('native-table-status.md: stale or missing table checksum')


def summary(report):
    gg, builds = report['gta6.gg'], report['builds']
    conflicts, decisions = report['conflicten'], report['naamkeuzes']
    raw = report['overlap']['json&vise']
    return '\n'.join([
        f"- Native table: {report['unie']} hashes, {report['unie'] - report['zonder_handler']} PS5 handlers, "
        f"{report['zonder_handler']} unmapped, {report['verificatie']['console-bewezen']} console-backed.",
        f"- Native sources: gta6.gg {builds['gta6-json']} / VISE {builds['vise']}; "
        f"{gg['met_naam']} names in {gg['namespaces']} namespaces, {gg['naam_gelijk']} equal to table, "
        f"{gg['naam_anders']} different, {gg['namespace_anders']} namespace differences.",
        f"- Native gta6.gg vs VISE: {raw['gelijk']} equal, {raw['anders']} different, "
        f"{raw['namespace_verschilt']} raw namespace differences.",
        f"- Native conflicts: {sum(conflicts.values())} raw, {conflicts['hash_name_conflict']} name conflicts "
        f"({sum(decisions['label'].values())} labels reconciled, {sum(decisions['priority'].values())} by priority, "
        f"{sum(decisions['open'].values())} open), "
        f"{conflicts['name_multi_hash']} multi-hash and {conflicts['name_multi_handler']} multi-handler aliases.",
        '- Native open reasons: ' + ', '.join(f'{k}={v}' for k, v in sorted(decisions['open'].items())),
    ])


def check(work, sources, db):
    inputs, data = work / 'inputs', work / 'data'
    inputs.mkdir()
    data.mkdir()
    manifest = (TABLE / 'inputs/SHA256SUMS').read_text().splitlines()
    hashes = parse_manifest(manifest)
    for filename, expected in hashes.items():
        source = TOOLS / 'game' if filename == 'native_handlers.tsv' else sources
        raw = checked_source(filename, (source / filename).read_bytes(), expected)
        (inputs / filename).write_bytes(raw)
    shutil.copy(TABLE / 'inputs/game_code_reviews.tsv', inputs)
    shutil.copy(TABLE / 'data/native_verification_evidence.tsv', data)
    shutil.copy(TABLE / 'build_table.py', work)
    subprocess.run([sys.executable, work / 'build_table.py'], check=True)
    handlers = check_snapshot(inputs, db)
    report = json.loads((data / 'native_table_report.json').read_bytes())
    if report['review_sha256'] != sha256((inputs / 'game_code_reviews.tsv').read_bytes()).hexdigest():
        raise ValueError('Game code review checksum mismatch')
    if report['sha256'] != hashes:
        raise ValueError('Reported native checksums differ from inputs/SHA256SUMS')
    audit(read_tsv(data / 'native_table.tsv'), read_tsv(data / 'conflicts.tsv'), handlers, report)
    check_status((TOOLS.parent / 'docs/native-table-status.md').read_text(encoding='utf-8'), report,
                 sha256((data / 'native_table.tsv').read_bytes()).hexdigest())
    subprocess.run(['diff', '-ru', TABLE / 'data', data], check=True)
    for sdk in ('sdk-integratie', 'sdk-plugin2'):
        root = TOOLS / 'romp' / sdk
        tsv = root / 'data/native_table.tsv'
        subprocess.run(['diff', '-u', tsv, data / 'native_table.tsv'], check=True)
        subprocess.run([sys.executable, root / 'tools/gen_native_table.py', '--tsv', tsv,
                        '--out', root / 'src/ol_native_table_data.c', '--check'], check=True)
    print(summary(report))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources', type=Path, help='directory containing both downloaded JSON files')
    parser.add_argument('--db', type=Path, help='also compare directly with a local gta6_natives.db')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        try:
            check(Path(tmp), args.sources, args.db)
        except ValueError as error:
            parser.error(str(error))
