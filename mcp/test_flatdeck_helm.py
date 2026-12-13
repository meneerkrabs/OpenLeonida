"""Unit tests for flatdeck_helm.py with a fake teleport._rpc; no console, no network."""
import pathlib, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import teleport
import flatdeck_helm as fh


def ok(text):
    return {'jsonrpc': '2.0', 'id': 1, 'result': {'content': [{'type': 'text', 'text': text}]}}


def page(rows):
    return 'page=124 title=Handling count=%d\n' % len(rows) + '\n'.join(rows)


def good(v):
    return page(['0|0|5|0|-|Other', '1|2|0|0|%d|Flatdeck helm' % v])


class Helm(unittest.TestCase):
    def setUp(self):
        self.real = teleport._rpc
        self.calls = []

    def tearDown(self):
        teleport._rpc = self.real

    def fake(self, *replies):
        q = list(replies)

        def rpc(method, params, tries=40):
            self.calls.append(params['name'])
            return q.pop(0) if len(q) > 1 else q[0]
        teleport._rpc = rpc

    def test_blocked_reason(self):
        self.fake(ok(page(['0|5|0|0|-|Helm status: BLOCKED_HEADING', '1|2|0|0|0|Flatdeck helm'])))
        self.assertEqual(fh.status()['helm_status'], 'BLOCKED_HEADING')

    def test_status(self):
        self.fake(ok(good(1)))
        r = fh.status()
        self.assertTrue(r['active']); self.assertFalse(r['movement_proven'])
        self.assertEqual(self.calls, ['menu_page'])

    def test_activate_reads_before_and_after(self):
        self.fake(ok(good(0)), ok('row=1 value=1'), ok(good(1)))
        r = fh.activate()
        self.assertTrue(r['active'])
        self.assertEqual(self.calls, ['menu_page', 'menu_set', 'menu_page'])

    def test_stop(self):
        self.fake(ok(good(1)), ok('row=1 value=0'), ok(good(0)))
        self.assertFalse(fh.stop()['active'])

    def test_readback_mismatch(self):
        self.fake(ok(good(0)), ok('row=1 value=1'), ok(good(0)))
        with self.assertRaisesRegex(ValueError, 'readback'):
            fh.activate()

    def test_missing_row_never_sets(self):
        for rows in (['0|0|5|0|-|Other'],
                     ['0|0|5|0|-|Other', '1|2|0|0|0|Flatdeck helm2'],
                     ['0|0|5|0|-|Other', '1|2|0|0|0|flatdeck helm'],
                     ['0|0|5|0|-|Other', '1|0|7|0|-|Flatdeck helm'],
                     ['0|2|0|0|0|Flatdeck helm', '1|0|5|0|-|Other']):
            self.calls.clear()
            self.fake(ok(page(rows)))
            for f in (fh.status, fh.activate, fh.stop):
                with self.assertRaisesRegex(ValueError, 'coupling missing'):
                    f()
            self.assertNotIn('menu_set', self.calls)

    def test_bad_action(self):
        with self.assertRaises(ValueError):
            fh.run('toggle')

    def test_server_tool(self):
        import server
        self.assertIn('flatdeck_helm', [t['name'] for t in server.tools])
        self.fake(ok(good(1)))
        self.assertTrue(server.invoke('flatdeck_helm', {'action': 'status'})['active'])
        with self.assertRaises(ValueError):
            server.invoke('flatdeck_helm', {})


if __name__ == '__main__':
    unittest.main()
