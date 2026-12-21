#!/usr/bin/env python3
"""Validate the assumptions ledger offline, without interpreting the evidence."""

import argparse
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parents[1]
HEADER = 'component\tassumption\thow_verified\tstatus'


def repository_file(name):
    path = Path(name)
    if path.is_absolute() or '..' in path.parts:
        return False
    try:
        file = (ROOT / path).resolve(strict=True)
        relative = file.relative_to(ROOT)
        return '.git' not in relative.parts and file.is_file()
    except (OSError, RuntimeError, ValueError):
        # Missing file, symlink loop, invalid path or symlink outside the checkout.
        return False


def errors(lines):
    if not lines or lines[0] != HEADER:
        yield 1, f'expected header {HEADER!r}'
        return
    if len(lines) == 1:
        yield 2, 'missing assumptions'
    for number, line in enumerate(lines[1:], 2):
        fields = line.split('\t')
        if len(fields) != 4:
            yield number, f'expected 4 columns, got {len(fields)}'
            continue
        component, assumption, evidence, status = fields
        if not component.strip():
            yield number, 'empty component'
        if not assumption.strip():
            yield number, 'empty assumption'
        if status not in ('verified', 'unknown', 'historical'):
            yield number, f'invalid status {status!r}; use verified, unknown or historical'
        if status == 'unknown' and not evidence.strip():
            continue
        sources, _, detail = evidence.partition(': ')
        if not sources.strip() or not detail.strip():
            yield number, 'expected how_verified in the form "file[, file]: evidence"'
            continue
        for name in sources.split(','):
            if not repository_file(name.strip()):
                yield number, f'not a repository file: {name.strip()!r}'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('table', type=Path, nargs='?', default=ROOT / 'docs/ASSUMPTIONS.tsv')
    table = parser.parse_args().table
    try:
        lines = table.read_text(encoding='utf-8').splitlines()
    except (OSError, UnicodeError) as exc:
        print(f'{table}: {exc}', file=sys.stderr)
        return 1
    failed = False
    for number, message in errors(lines):
        print(f'{table}:{number}: {message}', file=sys.stderr)
        failed = True
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
