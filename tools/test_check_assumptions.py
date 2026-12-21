"""Exercise the assumptions gate as CI invokes it, including its exit status."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


CHECKER = Path(__file__).with_name('check_assumptions.py').resolve()
HEADER = 'component\tassumption\thow_verified\tstatus\n'
ROW = 'Menu\tThe entry point is explicit\tLeonidaMenu/src/runtime.c: menu_entry\tverified\n'


class AssumptionsTest(unittest.TestCase):
    def check(self, text):
        with tempfile.TemporaryDirectory() as directory:
            table = Path(directory) / 'assumptions.tsv'
            table.write_text(text, encoding='utf-8')
            return subprocess.run([sys.executable, str(CHECKER), str(table)], cwd=directory,
                                  text=True, capture_output=True, timeout=10)

    def assert_invalid(self, text, message, line=2):
        result = self.check(text)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(f'assumptions.tsv:{line}:', result.stderr)
        self.assertIn(message, result.stderr)

    def test_local_evidence_links_in_docs(self):
        root = CHECKER.parents[1]
        for name in ('ARCHITECTURE.md', 'ENGINEERING-CHECKLIST.md'):
            doc = root / 'docs' / name
            for link in re.findall(r'\]\(([^)#\s]+)', doc.read_text(encoding='utf-8')):
                if '://' not in link:
                    with self.subTest(document=name, link=link):
                        target = (doc.parent / link).resolve()
                        self.assertIn(root, target.parents)
                        self.assertTrue(target.is_file())

    def test_header_and_rows_required(self):
        self.assert_invalid('', 'header', 1)
        self.assert_invalid(HEADER.replace('how_verified', 'notes') + ROW, 'header', 1)
        self.assert_invalid(HEADER, 'missing assumptions')

    def test_row_contract(self):
        for field in ('component', 'assumption', 'how_verified', 'status'):
            with self.subTest(field=field):
                values = ROW.strip().split('\t')
                values[HEADER.strip().split('\t').index(field)] = '   '
                self.assert_invalid(HEADER + '\t'.join(values), field)
        self.assert_invalid(HEADER + ROW.replace('verified', 'passed'), 'status')

    def test_allowed_statuses(self):
        table = HEADER + ROW + ROW.replace('verified', 'historical') + 'Menu\tStack fits\t\tunknown\n'
        result = self.check(table)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_column_count(self):
        for malformed in (ROW.rstrip().rsplit('\t', 1)[0], ROW.rstrip() + '\textra'):
            with self.subTest(row=malformed):
                self.assert_invalid(HEADER + malformed + '\n', 'columns')

    def test_evidence_paths(self):
        for path in ('missing.c', 'README.md, missing.c', 'docs', '../README.md',
                     str(CHECKER), '.git/config'):
            with self.subTest(path=path):
                broken = ROW.replace('LeonidaMenu/src/runtime.c', path)
                self.assert_invalid(HEADER + ROW + broken, 'file', 3)
        valid = ROW.replace('LeonidaMenu/src/runtime.c', 'README.md, LeonidaMenu/src/runtime.c')
        result = self.check(HEADER + valid)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_evidence_needs_both_source_and_description(self):
        for proof in ('README.md', 'README.md:  ', ': not a source'):
            with self.subTest(proof=proof):
                self.assert_invalid(HEADER + f'Menu\tEntry\t{proof}\tverified\n', 'how_verified')


if __name__ == '__main__':
    unittest.main()
