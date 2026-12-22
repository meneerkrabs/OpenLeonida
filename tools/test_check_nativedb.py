"""Offline gates for source pins, native names and PS5 handler identity."""
from collections import defaultdict
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    assert spec and spec.loader
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


check = load(Path(__file__).with_name('check_nativedb.py'))
build = load(check.TABLE / 'build_table.py')


class Decisions(unittest.TestCase):
    def decision(self, vise, gg, tsv=''):
        h = '0x0000000000000001'
        names = {'tsv': {h: tsv}, 'json': {h: gg}, 'vise': {h: vise}}
        tags = defaultdict(list)
        best, aliases, _ = build.index_names([h], names, tags)
        conflicts = build.find_conflicts(names, best, aliases, defaultdict(set), {}, tags)
        row, = conflicts['hash_name_conflict']
        self.assertEqual(row[4:5], [best[h]])
        self.assertIn(f'name_decision[{row[5]}:{row[6]}]', tags[h])
        return row[4:]

    def test_only_one_leading_underscore_is_spelling(self):
        self.assertEqual(self.decision('PED::READ', 'PED::_READ'),
                         ['PED::READ', 'label', 'leading_underscore'])
        for other in ('PED::__READ', 'PED::READ_2', 'PED::RE_AD'):
            self.assertEqual(self.decision('PED::READ', other)[1:],
                             ['open', 'external_disagreement'])

    def test_external_agreement_beats_local_label_not_namespace(self):
        for other in ('PED::STAMINA', 'PED::_STAMINA'):
            self.assertEqual(self.decision('PED::STAMINA', other, 'HEALTH'),
                             ['PED::STAMINA', 'label', 'external_agreement'])
        self.assertEqual(self.decision('PED::READ', 'ENTITY::_READ')[1:],
                         ['open', 'namespace_disagreement'])
        self.assertEqual(self.decision('PED::READ', '', 'WRITE')[1:],
                         ['open', 'tsv_disagreement'])


class Inputs(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.inputs = Path(tmp.name)
        (self.inputs / 'gta6_natives.json').write_text('{"build":"test","rows":[],"ns":[]}')
        (self.inputs / 'natives.1.0.2.1.json').write_text(
            '{"schema":"vise.native_map.v1","build":"test","natives":[]}')

    def test_handler_bijection_including_case_and_padding(self):
        for second, message in [('0x01a\t0x0000000000000002', 'handler_multi_hash'),
                                ('0x2\t0x000000000000000a', 'duplicate hash'),
                                ('0x1A\t0x000000000000000A', 'duplicate hash'),
                                ('0x0\t0x0000000000000002', 'invalid row')]:
            with self.subTest(second=second), self.assertRaisesRegex(ValueError, message):
                (self.inputs / 'native_handlers.tsv').write_text(
                    '# runtime_handler\thash\tname\tparams\treturn\n'
                    '0x1A\t0x000000000000000A\tFOO\t\tAny\n' + second + '\tBAR\t\tAny\n')
                build.read_inputs({}, self.inputs)


class Snapshot(unittest.TestCase):
    def test_pinned_crosswalk(self):
        report = json.loads((check.TABLE / 'data/native_table_report.json').read_bytes())
        self.assertIn('gta6.gg', report)
        gg = report['gta6.gg']
        self.assertEqual((gg['in_tabel'], gg['met_handler'], gg['met_naam'], gg['namespaces']),
                         (6798, 6618, 1809, 52))
        self.assertEqual((gg['naam_gelijk'], gg['naam_anders'], gg['namespace_gelijk'],
                          gg['namespace_anders']), (1643, 166, 1803, 6))
        self.assertEqual((gg['nieuwe_hashes'], gg['nieuwe_namen'], gg['tsv_placeholder_met_naam']),
                         (0, 0, 1710))
        self.assertEqual(report['naamkeuzes'], {
            'label': {'leading_underscore': 18, 'external_agreement': 13},
            'open': {'namespace_disagreement': 6, 'external_disagreement': 143, 'tsv_disagreement': 25},
        })
        self.assertEqual(sum(sum(group.values()) for group in report['naamkeuzes'].values()),
                         report['conflicten']['hash_name_conflict'])


class SourcePins(unittest.TestCase):
    def test_exact_manifest(self):
        manifest = (check.TABLE / 'inputs/SHA256SUMS').read_text()
        rows = manifest.splitlines()
        for invalid in [rows[:-1], rows + rows[:1], rows + ['a' * 64 + '  extra.tsv'],
                        [rows[0][1:], *rows[1:]]]:
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, 'SHA256SUMS'):
                check.parse_manifest(invalid)

    def test_version_checked_even_if_digest_matches(self):
        for name in ('natives.1.0.2.1.json', 'gta6_natives.json'):
            raw = b'{"build":"wrong"}'
            with self.subTest(source=name), self.assertRaisesRegex(ValueError, 'build'):
                check.checked_source(name, raw, check.sha256(raw).hexdigest())

    def test_arbitrary_community_suffix_is_not_a_pinned_variant(self):
        raw = b'{"build":"20261129-0653901f-r2","basis":["test"],"rows":[]}'
        variant = raw.replace(b'],"rows":', b',"community"],"rows":')
        with self.assertRaisesRegex(ValueError, 'SHA256SUMS'):
            check.checked_source('gta6_natives.json', variant, check.sha256(raw).hexdigest())


class Audit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        data = check.TABLE / 'data'
        cls.table = check.read_tsv(data / 'native_table.tsv')
        cls.conflicts = check.read_tsv(data / 'conflicts.tsv')
        cls.report = json.loads((data / 'native_table_report.json').read_bytes())
        cls.handlers = {r['hash'].lower(): r['# runtime_handler']
                        for r in check.read_tsv(check.TOOLS / 'game/native_handlers.tsv')}

    def test_ci_summary_includes_unresolved_names_and_coverage(self):
        summary = check.summary(self.report)
        for expected in ('6831 hashes', '6649 PS5 handlers', '182 unmapped', '6 console',
                         '238 raw', '205 name', '31 labels', '174 open', '6 namespace differences'):
            self.assertIn(expected, summary)

    def test_exact_ps5_projection(self):
        check.audit(self.table, self.conflicts, self.handlers, self.report)
        for table in [self.table + self.table[:1], self.table[1:],
                      [dict(self.table[0], ps5_handler='0x1234'), *self.table[1:]]]:
            with self.assertRaisesRegex(ValueError, 'hash|handler'):
                check.audit(table, self.conflicts, self.handlers, self.report)

    def test_every_conflict_needs_matching_decision_and_reason(self):
        first, *rest = self.conflicts
        for conflicts in [rest, [first, *self.conflicts], [dict(first, reden=''), *rest],
                          [dict(first, reden='external_agreement'), *rest],
                          [dict(first, keuze='BAD'), *rest], [dict(first, waarden='vise=BAD'), *rest],
                          [*self.conflicts[:-1], dict(self.conflicts[-1], reden='')]]:
            with self.assertRaisesRegex(ValueError, 'conflict'):
                check.audit(self.table, conflicts, self.handlers, self.report)
