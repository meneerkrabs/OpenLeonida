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
                             ['priority', 'vise_over_unattributed'])
        self.assertEqual(self.decision('TASK::_TASK_SET_FLAG', 'TASK::_SET_FLAG'),
                         ['TASK::_TASK_SET_FLAG', 'label', 'namespace_prefix'])
        self.assertEqual(self.decision('TASK::_TASK_SET_FLAG', 'PED::_SET_FLAG')[1:],
                         ['open', 'namespace_boundary'])

    def test_external_agreement_beats_local_label_not_namespace(self):
        for other in ('PED::STAMINA', 'PED::_STAMINA'):
            self.assertEqual(self.decision('PED::STAMINA', other, 'HEALTH'),
                             ['PED::STAMINA', 'label', 'external_agreement'])
        self.assertEqual(self.decision('PED::READ', 'ENTITY::_READ')[1:],
                         ['open', 'namespace_boundary'])
        self.assertEqual(self.decision('PED::READ', '', 'WRITE')[1:],
                         ['priority', 'vise_over_tsv'])

    def test_look_elsewhere_but_detect_reciprocal_swap(self):
        names = {'vise': {'a': 'PED::ONE', 'b': 'PED::TWO', 'c': 'PED::THREE'},
                 'json': {'a': 'PED::_TWO', 'b': 'PED::_ONE', 'c': ''},
                 'tsv': {'c': 'TWO'}}
        tags = defaultdict(list)
        best, aliases, _ = build.index_names('abc', names, tags)
        conflicts = build.find_conflicts(names, best, aliases, defaultdict(set), {}, tags)
        self.assertEqual([r[5:] for r in conflicts['hash_name_conflict']], [
            ['open', 'swapped_alias'], ['open', 'swapped_alias'],
            ['priority', 'tsv_alias_in_vise']])
        names['json']['b'] = 'PED::TWO'
        best, aliases, _ = build.index_names('abc', names, tags)
        conflicts = build.find_conflicts(names, best, aliases, defaultdict(set), {}, tags)
        self.assertEqual(conflicts['hash_name_conflict'][-1][5:],
                         ['priority', 'tsv_alias_in_both'])

    def test_namespace_needs_two_close_exact_anchors(self):
        def decide(lower='ENTITY::A', upper='ENTITY::B', distance=0x800):
            names = {'vise': {'a': lower, 'b': 'PED::READ', 'c': upper},
                     'json': {'a': lower, 'b': 'ENTITY::_READ', 'c': upper}, 'tsv': {}}
            tags = defaultdict(list)
            addr = {'a': {'0x1000'}, 'b': {'0x1100'}, 'c': {hex(0x1100 + distance)}}
            best, aliases, _ = build.index_names('abc', names, tags)
            ledger = build.find_conflicts(names, best, aliases, addr, {}, tags)
            row, = ledger['hash_name_conflict']
            self.assertEqual(row[4], best['b'])
            return row[4:]

        self.assertEqual(decide(), ['ENTITY::_READ', 'priority', 'json_namespace_context'])
        self.assertEqual(decide('PED::A', 'PED::B'), ['PED::READ', 'priority', 'vise_namespace_context'])
        for choice in (decide('PED::A'), decide(distance=0x801), decide('CAR::A', 'CAR::B')):
            self.assertEqual(choice, ['PED::READ', 'open', 'namespace_boundary'])


class Inputs(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.inputs = Path(tmp.name)
        (self.inputs / 'gta6_natives.json').write_text('{"build":"test","rows":[],"ns":[]}')
        (self.inputs / 'natives.1.0.2.1.json').write_text(
            '{"schema":"vise.native_map.v1","build":"test","natives":[]}')

    def test_game_code_review_is_bound_to_labels_signature_and_scope(self):
        h = '0x0000000000000001'
        names = {'vise': {h: 'PED::ONE'}, 'json': {h: 'PED::TWO'}, 'tsv': {}}
        gg = {h: ('game code', '1', 'BOOL', 'int index')}
        header = 'hash\tvise\tjson\treturns\tret\tsignature\treden\tonderbouwing\n'
        row = f'{h}\tPED::ONE\tPED::TWO\t1\tBOOL\tint index\tjson_signature\tindex\n'
        path = self.inputs / 'game_code_reviews.tsv'

        def decide(text):
            path.write_text(header + text)
            tags = defaultdict(list)
            best, aliases, _ = build.index_names([h], names, tags)
            reviews = build.read_reviews(path, names, gg)
            ledger = build.find_conflicts(names, best, aliases, defaultdict(set), {}, tags, gg, reviews)
            return ledger['hash_name_conflict'][0][4:]

        self.assertEqual(decide(row), ['PED::TWO', 'priority', 'json_signature'])
        self.assertEqual(decide(row.replace('json_signature', 'ambiguous_effect')),
                         ['PED::ONE', 'open', 'ambiguous_effect'])
        for bad in ('', row*2, row.replace('int index', 'int value'), row.replace('PED::ONE', 'PED::OLD'),
                    row.replace('json_signature', 'fake'), row.replace('\tindex\n', '\t\n')):
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, 'review'):
                decide(bad)
        gg[h] = ('RDR3', '1', 'BOOL', 'int index')
        with self.assertRaisesRegex(ValueError, 'review'):
            decide(row)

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
                          gg['namespace_anders']), (1646, 163, 1804, 5))
        raw = report['overlap']['json&vise']
        self.assertEqual((raw['gelijk'], raw['anders'], raw['namespace_verschilt']), (1643, 166, 6))
        self.assertEqual(report['verificatie'], {'kandidaat': 6825, 'console-bewezen': 6})
        self.assertEqual((gg['nieuwe_hashes'], gg['nieuwe_namen'], gg['tsv_placeholder_met_naam']),
                         (0, 0, 1710))
        self.assertEqual(report['naamkeuzes'], {
            'label': {'leading_underscore': 18, 'external_agreement': 13, 'namespace_prefix': 4},
            'priority': {'vise_over_rdr3': 95, 'vise_over_unattributed': 17, 'vise_over_hand': 2,
                         'vise_over_tsv': 15, 'tsv_alias_in_vise': 2, 'tsv_alias_in_both': 8,
                         'vise_namespace_context': 3, 'json_namespace_context': 1,
                         'vise_profile': 7, 'vise_signature': 5, 'json_signature': 2},
            'open': {'namespace_boundary': 2, 'swapped_alias': 2, 'return_mismatch': 1,
                     'ambiguous_effect': 6, 'ambiguous_polarity': 2},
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
                         '238 raw', '205 name', '35 labels', '157 by priority', '13 open',
                         '5 namespace differences', '6 raw namespace differences', 'swapped_alias=2'):
            self.assertIn(expected, summary)

    def test_preserve_source_conflicts_and_limit_label_changes(self):
        raw = 'type\tsleutel\twaarden\tbronnen\n' + ''.join(
            '\t'.join(r[k] for k in ('type', 'sleutel', 'waarden', 'bronnen')) + '\n' for r in self.conflicts)
        # Four original columns, including all reverse aliases, from 031ff3a.
        self.assertEqual(check.sha256(raw.encode()).hexdigest(),
                         '9cedcb171cd6bb537b52708b0f84a34c1a87c93d82d6553c3f8e3fb36f0036e7')
        changed = {r['sleutel']: r['keuze'] for r in self.conflicts if r['type'] == 'hash_name_conflict'
                   and r['keuze'] != dict(pair.split('=') for pair in r['waarden'].split(','))['vise']}
        self.assertEqual(changed, {
            '0x10FE878A519C8447': 'PLAYER::_SPECIAL_ABILITY_SET_DISABLED',
            '0x60660F2A720A095E': 'VEHICLE::_GET_TRAIN_MODEL_FROM_TRAIN_CONFIG_BY_CAR_INDEX',
            '0xD043456D3733248E': 'ENTITY::_IS_TRACKED_ENTITY_VISIBLE',
        })

    def test_reject_consistent_but_wrong_choice_and_false_console_proof(self):
        first, *rest = self.conflicts
        key = first['sleutel']
        wrong = dict(first, keuze=first['waarden'].split('json=')[1])
        for change, entry in [({'naam': wrong['keuze']}, wrong),
                              ({'verificatie': 'console-bewezen'}, first),
                              ({'opmerkingen': next(r['opmerkingen'] for r in self.table if r['joaat-hash'] == key)
                                + ';name_decision[open:other]'}, first)]:
            table = [dict(r, **change) if r['joaat-hash'] == key else r for r in self.table]
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, 'conflict|proof'):
                check.audit(table, [entry, *rest], self.handlers, self.report)

    def test_documented_decisions_and_table_digest_cannot_drift(self):
        doc = (check.TOOLS.parent / 'docs/native-table-status.md').read_text()
        digest = check.sha256((check.TABLE / 'data/native_table.tsv').read_bytes()).hexdigest()
        check.check_status(doc, self.report, digest)
        for bad in (doc.replace(digest, '0' * 64), doc.replace('| 174 | 13 |', '| 174 | 14 |'),
                    doc.replace('`priority`:', '`lost`:')):
            with self.assertRaisesRegex(ValueError, 'native-table-status'):
                check.check_status(bad, self.report, digest)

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
