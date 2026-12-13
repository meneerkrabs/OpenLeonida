"""Exercise the bound route tool through the real MCP stdio entry point."""

import json
import subprocess
import sys
import unittest

from bound_route_feature_tool import TOOL_SPECS
from test_bound_route_feature_tool import arguments
from test_offline_feature_tools import OFFLINE_RUNNER, SERVER, call


NAME = 'route_compare_bound'


class BoundRouteStdioTest(unittest.TestCase):
    def request(self, method, params):
        messages = [dict(jsonrpc='2.0', id=1, method='initialize', params={}),
                    dict(jsonrpc='2.0', id=2, method=method, params=params)]
        proc = subprocess.run(
            [sys.executable, '-I', '-B', '-c', OFFLINE_RUNNER, str(SERVER)],
            input=''.join(json.dumps(msg, allow_nan=False) + '\n' for msg in messages),
            capture_output=True, encoding='utf-8', timeout=10,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stderr, '')
        init, reply = map(json.loads, proc.stdout.splitlines())
        self.assertEqual(init['result']['serverInfo']['name'], 'openleonida')
        self.assertEqual(reply['jsonrpc'], '2.0')
        self.assertEqual(reply['id'], 2)
        self.assertNotIn('error', reply)
        return reply['result']

    def test_lists_exact_adapter_spec_once(self):
        listing = self.request('tools/list', {})
        self.assertEqual([tool for tool in listing['tools'] if tool['name'] == NAME], TOOL_SPECS)

    def test_returns_comparison_with_bound_start_evidence(self):
        args = arguments()
        result = self.request(*call(NAME, args))
        self.assertFalse(result.get('isError', False), result)
        content, = result['content']
        self.assertEqual(content['type'], 'text')
        report = json.loads(content['text'])
        self.assertEqual(report['provenance'], 'externally_supplied')
        self.assertIs(report['hardware_proven'], False)
        self.assertEqual(report['comparison']['first_divergence']['traversal'], ['fall', 'reached'])
        for side in ('a', 'b'):
            evidence = args[f'start_{side}']
            self.assertEqual(report[f'{side}_start'], {
                'evidence_started_at': args[side]['samples'][0]['timestamp'],
                'evidence_start': evidence['observed'],
                'setup_repositions': evidence.get('repositions', []),
            })

    def test_rejects_mismatched_trace_start_as_mcp_tool_error(self):
        args = arguments()
        args['a']['samples'][0]['timestamp'] = 9.5
        result = self.request(*call(NAME, args))
        self.assertEqual(result, {'isError': True, 'content': [{
            'type': 'text', 'text': f'{NAME}: a: first_sample_timestamp_mismatch',
        }]})
