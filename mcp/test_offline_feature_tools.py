"""Exercise the offline tools over the real MCP server's stdio transport."""

import json
from pathlib import Path
import subprocess
import sys
import unittest

SERVER = Path(__file__).with_name('server.py').resolve()
LEGACY_TOOLS = ['destination', 'search', 'teleport_xml', 'load_map', 'status',
                'teleport', 'native_call', 'saved_locations', 'save_location', 'menu_status']

# Run the real entry point with an audit hook that records attempted side effects
# even if the server catches the resulting exception. No fixture files are written.
OFFLINE_RUNNER = '''
import os, runpy, sys

def audit(event, args):
    write = (event == 'open' and args[2] &
             (os.O_WRONLY | os.O_RDWR | os.O_CREAT | os.O_TRUNC | os.O_APPEND))
    if (write or event.startswith(('socket.', 'subprocess.', 'os.exec', 'os.spawn'))
            or event in {'os.mkdir', 'os.rmdir', 'os.remove', 'os.rename', 'os.link',
                         'os.symlink', 'os.chmod', 'os.chown', 'os.truncate',
                         'os.utime', 'os.system', 'os.posix_spawn'}):
        print(f'unexpected side effect: {event}', file=sys.stderr)
        raise AssertionError(event)

sys.path.insert(0, os.path.dirname(sys.argv[1]))
sys.addaudithook(audit)
runpy.run_path(sys.argv[1], run_name='__main__')
'''


def call(name, arguments):
    return 'tools/call', {'name': name, 'arguments': arguments}


class OfflineFeatureToolsTest(unittest.TestCase):
    def request(self, *requests):
        messages = [('initialize', {}), *requests]
        wire = ''.join(json.dumps(dict(jsonrpc='2.0', id=i, method=method, params=params)) + '\n'
                       for i, (method, params) in enumerate(messages))
        proc = subprocess.run([sys.executable, '-B', '-I', '-c', OFFLINE_RUNNER, str(SERVER)],
                              input=wire, text=True, capture_output=True, timeout=15)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, '')
        replies = [json.loads(line) for line in proc.stdout.splitlines()]
        self.assertEqual([reply['id'] for reply in replies], list(range(len(messages))))
        return [reply['result'] for reply in replies[1:]]

    def payload(self, result):
        self.assertFalse(result.get('isError'), result)
        return json.loads(result['content'][0]['text'])

    def test_menu_search_lists_after_legacy_tools_and_returns_source_provenance(self):
        listing, result = self.request(('tools/list', {}), call('menu_search', {
            'query': 'salon perez', 'kind': 'location', 'limit': 1,
        }))
        names = [row['name'] for row in listing['tools']]
        self.assertEqual(names[:len(LEGACY_TOOLS)], LEGACY_TOOLS)
        self.assertEqual(names.count('menu_search'), 1)
        schema = next(row['inputSchema'] for row in listing['tools'] if row['name'] == 'menu_search')
        self.assertEqual(schema['required'], ['query'])
        self.assertFalse(schema['additionalProperties'])
        self.assertEqual(schema['properties']['limit']['maximum'], 50)
        report = self.payload(result)
        self.assertEqual(report['source'], 'compiled_in_menu_tables')
        self.assertEqual(len(report['matches']), 1)
        entry = report['matches'][0]
        self.assertRegex(entry['id'], r'^location:[a-f0-9]{64}$')
        self.assertEqual(entry['kind'], 'location')
        self.assertEqual(entry['label'], 'Salon Pérez')
        self.assertEqual(entry['path'][:2], ['Main', 'Teleport Menu'])
        self.assertEqual(entry['path'][-1], entry['label'])
        self.assertGreater(report['datasets']['places']['count'], 0)
        self.assertIsNone(report['datasets']['saved_locations']['count'])
        self.assertIn('runtime', report['datasets']['saved_locations']['reason'])

    def test_menu_search_rejects_bad_arguments_and_keeps_serving(self):
        bad = [None, [], {}, {'query': ''}, {'query': ' '}, {'query': 3},
               {'query': 'a' * 257}, {'query': 'a', 'limit': True},
               {'query': 'a', 'limit': 0}, {'query': 'a', 'limit': 51},
               {'query': 'a', 'limit': 1.0}, {'query': 'a', 'kind': None},
               {'query': 'a', 'kind': 'live'}, {'query': 'a', 'repo_root': '/'}]
        results = self.request(*(call('menu_search', args) for args in bad),
                               call('menu_search', {'query': 'a'}), ('ping', {}))
        for args, result in zip(bad, results):
            with self.subTest(arguments=args):
                self.assertTrue(result.get('isError'), result)
                self.assertIn('menu_search', result['content'][0]['text'])
        self.assertEqual(len(self.payload(results[-2])['matches']), 20)
        self.assertEqual(results[-1], {})

    def test_scene_preview_preserves_unknown_models_without_a_catalog(self):
        listing, omitted, empty, known, unmatched = self.request(('tools/list', {}), *(
            call('scene_preview', {'xml': SCENE, **extra}) for extra in (
                {}, {'model_catalog': []}, {'model_catalog': [42]}, {'model_catalog': [43]},
            )
        ))
        by_name = {tool['name']: tool for tool in listing['tools']}
        self.assertEqual(len(by_name), len(listing['tools']))
        self.assertEqual(list(by_name)[:len(LEGACY_TOOLS)], LEGACY_TOOLS)
        for name in ('menu_search', 'scene_preview'):
            self.assertTrue(by_name[name]['annotations']['readOnlyHint'])
            self.assertFalse(by_name[name]['annotations']['openWorldHint'])
        spec = by_name['scene_preview']['inputSchema']
        self.assertEqual(spec['required'], ['xml'])
        self.assertFalse(spec['additionalProperties'])
        self.assertEqual(spec['properties']['xml']['maxLength'], 262_144)
        self.assertEqual(spec['properties']['model_catalog']['maxItems'], 262_144)
        for result, source in ((omitted, 'not_provided'), (empty, 'caller_provided'),
                               (unmatched, 'caller_provided')):
            report = self.payload(result)
            self.assertEqual(report['model_catalog_source'], source)
            self.assertFalse(report['ready'])
            self.assertEqual(report['unresolved_model_hashes'], ['0x2a'])
            self.assertEqual(report['entries'][0]['status'], 'unknown_model')
            self.assertEqual(report['entries'][0]['id'], 17)
        report = self.payload(known)
        self.assertEqual(report['model_catalog_source'], 'caller_provided')
        self.assertTrue(report['ready'])
        self.assertEqual(report['unresolved_model_hashes'], [])
        self.assertEqual(report['entries'][0]['status'], 'valid')
        self.assertEqual(report['entries'][0]['placement']['transform']['X'], 1.0)

    def test_scene_preview_rejects_malformed_and_oversized_input(self):
        cases = [
            ('null arguments', None), ('array arguments', []), ('missing XML', {}),
            ('unknown field', {'xml': SCENE, 'path': '/scene.xml'}),
            ('non-string XML', {'xml': 42}), ('empty XML', {'xml': ''}),
            ('invalid Unicode', {'xml': '\ud800'}), ('malformed XML', {'xml': '<broken'}),
            ('external entity declaration', {'xml': '<!DOCTYPE r SYSTEM "file:///scene.xml">'}),
            ('only inline XML', {'xml': 'https://example.invalid/scene.xml'}),
            ('over byte limit', {'xml': 'é' * 131_073}),
            ('over character limit', {'xml': 'x' * 262_145}),
            ('null catalog', {'xml': SCENE, 'model_catalog': None}),
            ('catalog path', {'xml': SCENE, 'model_catalog': '/catalog.json'}),
            ('catalog object', {'xml': SCENE, 'model_catalog': {'42': True}}),
            ('boolean hash', {'xml': SCENE, 'model_catalog': [True]}),
            ('float hash', {'xml': SCENE, 'model_catalog': [42.0]}),
            ('zero hash', {'xml': SCENE, 'model_catalog': [0]}),
            ('overflow hash', {'xml': SCENE, 'model_catalog': [18_446_744_073_709_551_616]}),
            ('over catalog limit', {'xml': SCENE, 'model_catalog': [42] * 262_145}),
        ]
        results = self.request(*(call('scene_preview', args) for _, args in cases),
                               ('tools/call', {'name': 'scene_preview'}),
                               ('tools/call', None), ('ping', {}))
        for (label, _), result in zip(cases, results):
            with self.subTest(case=label):
                self.assertTrue(result.get('isError'), result)
                self.assertIn('scene_preview', result['content'][0]['text'])
        self.assertTrue(results[-3]['isError'])
        self.assertTrue(results[-2]['isError'])
        self.assertEqual(results[-1], {})


SCENE = '''<SpoonerPlacements version="1">
  <Placement>
    <InitialHandle>17</InitialHandle><ModelHash>0x2a</ModelHash><Type>3</Type>
    <HashName>Fixture</HashName><Scale>1</Scale><FrozenPos>true</FrozenPos>
    <IsVisible>true</IsVisible>
    <PositionRotation><X>1</X><Y>2</Y><Z>3</Z><Pitch>0</Pitch><Roll>0</Roll><Yaw>0</Yaw></PositionRotation>
    <Attachment isAttached="false"/>
  </Placement>
</SpoonerPlacements>'''
