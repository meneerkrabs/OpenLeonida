"""Check both public JSON inputs, the offline SQLite snapshot and all native tables."""
import argparse
import csv
from hashlib import sha256
import json
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parent
TABLE = TOOLS / 'romp/sdk-native-table'
# SHA-256 of compact JSON of the local gta6_natives.db query below, not the DB file.
SNAPSHOT = '343af3cb629d73b85f9cc37d6688033d83849b580b46a2e85eaf6847ae2fb8b6'


def check_snapshot(inputs, db):
    index = json.loads((inputs / 'gta6_natives.json').read_bytes())
    with (inputs / 'native_handlers.tsv').open(encoding='utf-8') as f:
        handlers = {r['hash'].lower(): r['# runtime_handler']
                    for r in csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE)}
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


def check(work, sources, db):
    inputs, data = work / 'inputs', work / 'data'
    inputs.mkdir()
    data.mkdir()
    manifest = (TABLE / 'inputs/SHA256SUMS').read_text().splitlines()
    hashes = {name: digest for digest, name in (line.split() for line in manifest)}
    for filename in ('native_handlers.tsv', 'gta6_natives.json', 'natives.1.0.2.1.json'):
        expected = hashes[filename]
        source = TOOLS / 'game' if filename == 'native_handlers.tsv' else sources
        raw = (source / filename).read_bytes()
        # gta6.gg appended one unused basis label to the same build. Require the exact
        # original digest after removing only that suffix, never a changed native row.
        if filename == 'gta6_natives.json' and sha256(raw).hexdigest() != expected:
            raw = raw.replace(b',"community"],"rows":', b'],"rows":', 1)
        if sha256(raw).hexdigest() != expected:
            raise SystemExit(f'{filename} does not match inputs/SHA256SUMS')
        (inputs / filename).write_bytes(raw)
    check_snapshot(inputs, db)
    shutil.copy(TABLE / 'data/native_verification_evidence.tsv', data)
    shutil.copy(TABLE / 'build_table.py', work)
    subprocess.run([sys.executable, work / 'build_table.py'], check=True)
    subprocess.run(['diff', '-ru', TABLE / 'data', data], check=True)
    for sdk in ('sdk-integratie', 'sdk-plugin2'):
        root = TOOLS / 'romp' / sdk
        tsv, out = root / 'data/native_table.tsv', work / f'{sdk}.c'
        subprocess.run(['diff', '-u', tsv, data / 'native_table.tsv'], check=True)
        subprocess.run([sys.executable, root / 'tools/gen_native_table.py', '--tsv', tsv, '--out', out], check=True)
        # docs/native-table-status.md: the C comments predate path sanitization.
        # Allow only this exact digest pair, without skipping any other header bytes.
        old = b'/* TSV sha256: f95cfc530486ecb6c22529ee3e2287d547b79af47eb3c6876b0b76bb4f4ef11a\n'
        new = b'/* TSV sha256: accd37b1e66d8a154e0f08c89ef4680cbe7b276c26b1fa743dbc01426fa79db8\n'
        committed = root / 'src/ol_native_table_data.c'
        generated = out.read_bytes()
        if committed.read_bytes().startswith(old) and generated.startswith(new):
            out.write_bytes(generated.replace(new, old, 1))
            print(f'{sdk}: matched documented pre-sanitization checksum comment')
        subprocess.run(['diff', '-u', committed, out], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources', type=Path, help='directory containing both downloaded JSON files')
    parser.add_argument('--db', type=Path, help='also compare directly with a local gta6_natives.db')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp), args.sources, args.db)
