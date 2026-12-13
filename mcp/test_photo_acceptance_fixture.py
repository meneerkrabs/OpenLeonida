"""Replay simulated v0.6 photo acceptance cases over real MCP stdio.

From the repo root: python3 -B -m unittest discover -s mcp -p test_photo_acceptance_fixture.py -v
"""

import json
from pathlib import Path
import subprocess
import sys
import unittest

if __package__:
    from .test_offline_feature_tools import OFFLINE_RUNNER, SERVER
else:
    from test_offline_feature_tools import OFFLINE_RUNNER, SERVER


FIXTURE = Path(__file__).with_name('fixtures') / 'acceptance-photo.json'
PLAN = 'photo_preset_plan'
COMPARE = 'photo_preset_compare'
FIELDS = ('position', 'time', 'weather', 'camera')


def call(name, arguments):
    return 'tools/call', {'name': name, 'arguments': arguments}


class PhotoAcceptanceFixtureTest(unittest.TestCase):
    def request(self, *requests):
        messages = [('initialize', {
            'protocolVersion': '2025-06-18', 'capabilities': {},
            'clientInfo': {'name': 'photo-acceptance-fixture', 'version': '1'},
        }), *requests]
        wire = ''.join(json.dumps(dict(jsonrpc='2.0', id=i, method=method, params=params),
                                  allow_nan=False) + '\n'
                       for i, (method, params) in enumerate(messages))
        proc = subprocess.run([sys.executable, '-B', '-I', '-c', OFFLINE_RUNNER, str(SERVER)],
                              input=wire, text=True, capture_output=True, timeout=15)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, '')
        replies = [json.loads(line) for line in proc.stdout.splitlines()]
        self.assertEqual([reply['id'] for reply in replies], list(range(len(messages))))
        for reply in replies:
            self.assertEqual(reply['jsonrpc'], '2.0')
            self.assertNotIn('error', reply)
        self.assertIn('tools', replies[0]['result']['capabilities'])
        return [reply['result'] for reply in replies[1:]]

    def payload(self, result):
        self.assertFalse(result.get('isError'), result)
        content, = result['content']
        self.assertEqual(content['type'], 'text')
        return json.loads(content['text'])

    def test_stdio_lists_offline_photo_tools(self):
        listing, = self.request(('tools/list', {}))
        specs = [tool for tool in listing['tools'] if tool['name'].startswith('photo_preset_')]
        self.assertCountEqual([tool['name'] for tool in specs], [PLAN, COMPARE])
        for tool in specs:
            self.assertEqual(tool['annotations'], {'readOnlyHint': True, 'openWorldHint': False})

    def test_simulated_photo_acceptance_cases(self):
        self.assertTrue(FIXTURE.is_file(), f'missing reusable photo fixture: {FIXTURE}')
        fixture = json.loads(FIXTURE.read_text(encoding='utf-8'))
        self.assertEqual(set(fixture), {'version', 'evidence', 'usage', 'defaults', 'cases'})
        self.assertEqual(fixture['version'], 1)
        self.assertEqual(fixture['evidence'], 'simulated')
        self.assertTrue({'midnight_and_angular_wrap', 'outside_default_tolerances', 'wrong_weather',
                         'unsupported_read', 'unsupported_write', 'missing_observations'}
                        <= fixture['cases'].keys())

        requests = []
        for case in fixture['cases'].values():
            plan_args = {**fixture['defaults'], **case.get('capabilities', {})}
            requests.extend((call(PLAN, plan_args), call(COMPARE, {
                **plan_args, 'readback': case['readback'],
            })))

        replies = iter(self.request(*requests))
        for name, case in fixture['cases'].items():
            plan_reply, compare_reply = next(replies), next(replies)
            with self.subTest(case=name):
                plan, report = self.payload(plan_reply), self.payload(compare_reply)
                preset = fixture['defaults']['preset']
                expected = case['expect']
                for result in (plan, report):
                    self.assertIs(result['applied'], False)
                    self.assertEqual(result['capability_source'], 'caller_provided')
                    self.assertEqual(result['unsupported_writes'], expected['unsupported_writes'])
                self.assertEqual(plan['mode'], 'plan_only')
                self.assertEqual(plan['preset'], preset)
                self.assertEqual(plan['steps'], [
                    {'field': field, 'target': preset[field]} for field in expected['steps']
                ])
                self.assertEqual(plan['unverifiable'], expected['unverifiable'])
                self.assertEqual(report['mode'], 'comparison_only')
                self.assertEqual(report['readback_source'], 'caller_provided')
                self.assertIs(report['full_match'], expected['full_match'])
                self.assertEqual(set(expected['checks']), set(FIELDS))
                self.assertEqual(report['checks'], [
                    {'field': field, 'status': expected['checks'][field]} for field in FIELDS
                ])


if __name__ == '__main__':
    unittest.main()
