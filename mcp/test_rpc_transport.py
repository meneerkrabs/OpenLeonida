"""One write per request. Fake clock and file relay, including time spent inside I/O."""
import io
import json
import time
import unittest
from unittest.mock import patch

import load_map
import menu_status
import server
import teleport


class Transport(unittest.TestCase):
    def setUp(self):
        self.now = 0
        self.calls = []
        self.enterContext(patch.object(time, 'monotonic', lambda: self.now))
        self.enterContext(patch.object(time, 'sleep', self.advance))
        self.enterContext(patch.object(teleport, 'fs', self.fs))
        self.enterContext(patch.object(menu_status, 'fs', self.fs))
        self.reply = {}

    def advance(self, seconds):
        self.now += seconds

    def fs(self, op, **kw):
        self.calls.append((op, self.now, kw.get('timeout')))
        self.advance(.25)
        if op == 'files_write':
            self.request = json.loads(kw['text'])
        if op == 'files_read':
            return {'text': json.dumps(dict(id=self.request['id'], **self.reply))}
        return {}

    def test_io_counts_against_deadline(self):
        self.reply = {'result': {'content': [{'text': 'late'}]}}
        with self.assertRaisesRegex(ValueError, 'timeout'):
            teleport._rpc('tools/call', {}, timeout=.9)
        self.assertEqual([x[0] for x in self.calls], ['files_list', 'files_write', 'files_read'])
        for _, when, budget in self.calls:
            self.assertAlmostEqual(budget, .9 - when)

    def test_no_write_after_expiry(self):
        with self.assertRaisesRegex(ValueError, 'timeout'):
            teleport._rpc('tools/call', {}, timeout=.2)
        self.assertEqual(len(self.calls), 1)

    def test_status_waits_past_15s_and_ignores_stale_nonce(self):
        def answer(op, **kw):
            if op == 'files_read':
                nonce = self.request['params']['arguments']['nonce'] if self.now >= 15 else '0'*32
                text = 'menu_ready=true nonce=%s session=%s tick=1' % (nonce, 'a'*32)
                self.reply = {'result': {'content': [{'text': text}]}}
            return self.fs(op, **kw)
        with patch.object(menu_status, 'fs', answer):
            self.assertTrue(menu_status.check()['menu_ready'])
        self.assertGreaterEqual(self.now, 15)
        self.assertEqual([op for op, _, _ in self.calls].count('files_write'), 1)

    def error(self, tool, args, code):
        request = dict(id=19, method='tools/call', params=dict(name=tool, arguments=args))
        with patch('sys.stdin', io.StringIO(json.dumps(request))), patch('sys.stdout', io.StringIO()) as out:
            server.main()
        res = json.loads(out.getvalue())['result']
        self.assertTrue(res['isError'])
        self.assertTrue(res['content'][0]['text'].startswith(code + ': '), res)
        error = res['structuredContent']['error']
        self.assertEqual(error['code'], code)
        self.assertEqual(error['request_id'], 19)
        self.assertFalse(error['retryable'])
        return error

    def test_stdio_relay_and_menu_errors(self):
        self.reply = {'error': {'code': -32001, 'message': 'menu did not answer'}}
        err = self.error('native_call', dict(handler='1'), 'timeout')
        self.assertEqual(err['details']['relay_code'], -32001)
        self.reply = {'result': {'isError': True, 'content': [{'text': 'Invalid challenge or menu not ready'}]}}
        self.error('menu_status', {}, 'menu_not_ready')
        self.reply = {'result': {'isError': True, 'content': [{'text': 'row unavailable'}]}}
        self.error('menu_run', dict(page=1, row=0), 'operation_failed')
        self.assertEqual(len(self.calls), 9)

    def test_only_missing_file_is_polled_again(self):
        def read(op, **kw):
            value = self.fs(op, **kw)
            if op == 'files_read':
                raise ValueError('ENOENT' if len(self.calls) == 3 else 'access denied')
            return value
        with patch.object(teleport, 'fs', read):
            err = self.error('native_call', dict(handler='1'), 'transport_error')
        self.assertIn('access denied', err['message'])
        self.assertEqual(len(self.calls), 4)

    def test_startup_404_polls_only_the_missing_response(self):
        missing = ('POST /api/ps5/fs/read-preview answered HTTP 404: payload rejected '
                   'FS_READ(/data/openleonida-menu-rpc/response): fs_read_stat_failed')
        def read(op, **kw):
            value = self.fs(op, **kw)
            if op == 'files_read' and len(self.calls) == 3:
                raise ValueError(missing)
            return value
        self.reply = {'result': {'content': [{'text': 'lanes'}]}}
        with patch.object(teleport, 'fs', read):
            self.assertEqual(server.invoke('native_call', dict(handler='1')), 'lanes')
        self.assertEqual([x[0] for x in self.calls],
                         ['files_list', 'files_write', 'files_read', 'files_read'])
        for message in (missing.replace('404', '403'), missing.replace('/response', '/other')):
            self.calls.clear()
            missing = message
            with patch.object(teleport, 'fs', read):
                self.error('native_call', dict(handler='1'), 'transport_error')
            self.assertEqual(len(self.calls), 3)

    def test_uncertain_native_write_is_not_a_status_challenge(self):
        def lost(op, **kw):
            value = self.fs(op, **kw)
            if op == 'files_write':
                raise ValueError('HTTP 502 connection lost')
            return value
        with patch.object(teleport, 'fs', lost):
            self.error('native_call', dict(handler='1'), 'transport_error')
        self.assertEqual([x[0] for x in self.calls], ['files_list', 'files_write'])

    def test_status_ack_loss_still_obeys_deadline(self):
        def lost(op, **kw):
            value = self.fs(op, **kw)
            if op == 'files_write':
                raise ConnectionResetError('connection reset')
            if op == 'files_read':
                return {'text': '{'}
            return value
        with patch.object(menu_status, 'fs', lost), self.assertRaisesRegex(ValueError, 'timeout'):
            menu_status.check(timeout=1.1)
        self.assertEqual([x[0] for x in self.calls], ['files_list', 'files_write', 'files_read'])
        self.assertAlmostEqual(self.now, 1.1)

    def test_bad_reply_does_not_count_as_accepted(self):
        for content in ([], [None], [dict(text=1)]):
            self.reply = {'result': {'content': content}}
            self.error('teleport', dict(x=1, y=2, z=3), 'invalid_reply')

    def test_stale_id_expires_without_another_write(self):
        def stale(op, **kw):
            value = self.fs(op, **kw)
            return {'text': '{"id":-1}'} if op == 'files_read' else value
        with patch.object(teleport, 'fs', stale):
            self.error('native_call', dict(handler='1'), 'timeout')
        self.assertEqual(self.now, 25)
        self.assertEqual([op for op, _, _ in self.calls].count('files_write'), 1)

    def test_menu_run_accepts_late_answer_once(self):
        def late(op, **kw):
            value = self.fs(op, **kw)
            if op == 'files_read' and self.now < 19:
                return {'text': '{"id":-1}'}
            return value
        self.reply = {'result': {'content': [{'text': 'entered page=9'}]}}
        with patch.object(teleport, 'fs', late):
            result = server.invoke('menu_run', dict(page=1, row=1))
        self.assertEqual(result['entered_page'], 9)
        self.assertEqual([op for op, _, _ in self.calls].count('files_write'), 1)

    def test_native_width_on_wire(self):
        self.reply = {'result': {'content': [{'text': 'lanes'}]}}
        for n in (0, 8, 9, 14, 16):
            args = dict(handler='0x42', args=[hex(2**64 - 1 - i) for i in range(n)])
            self.assertEqual(server.invoke('native_call', args), 'lanes')
            self.assertEqual(self.request['params'], dict(name='native_call', arguments=args))
        schema = next(t for t in server.tools if t['name'] == 'native_call')['inputSchema']
        self.assertEqual(schema['properties']['args']['maxItems'], 16)

    def test_native_count_rejected_before_io(self):
        for args in (['1'] * 17, ['1'] * 16 + [None], False):
            self.error('native_call', dict(handler='1', args=args), 'invalid_args')
        self.assertFalse(self.calls)

    def test_http_timeout_is_local(self):
        with patch('urllib.request.urlopen', side_effect=TimeoutError) as send:
            with self.assertRaises(TimeoutError):
                load_map.fs('files_read', path='/test', timeout=.125)
        self.assertEqual(send.call_args.kwargs['timeout'], .125)
        self.assertNotIn('timeout', json.loads(send.call_args.args[0].data)['params']['arguments'])
