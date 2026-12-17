"""Unit tests for menu_rows.py with a fake teleport._rpc; no console, no network."""
import pathlib, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import teleport
import menu_rows as mr

PAGE1 = ('page=1 title=Test "Page" count=6'
         '\n0|0|12|7|-|Do thing'
         '\n1|1|0|3|-|Sub > menu'
         '\n2|2|0|0|1|Toggle'
         '\n3|3|0|0|-10|Slider'
         '\n4|0|200|-2147483648|-|He said "hi" \\ a|b  tab \u00e9'
         '\n5|-|-|-|-|')


def ok(text):
    return {'jsonrpc': '2.0', 'id': 1, 'result': {'content': [{'type': 'text', 'text': text}]}}


def refused(text):
    return {'jsonrpc': '2.0', 'id': 1, 'result': {'isError': True, 'content': [{'type': 'text', 'text': text}]}}


class MenuRows(unittest.TestCase):
    def setUp(self):
        self.real = teleport._rpc
        self.calls = []

    def tearDown(self):
        teleport._rpc = self.real

    def fake(self, *replies):
        """Answers the calls in order (the last reply repeats) and records (method, params, tries)."""
        queue = list(replies)

        def rpc(method, params, tries=40):
            self.calls.append((method, params, tries))
            r = queue.pop(0) if len(queue) > 1 else queue[0]
            if isinstance(r, Exception):
                raise r
            return r
        teleport._rpc = rpc

    # ---- parse_page / menu_page ---------------------------------------------------------------------------
    def test_parse_page(self):
        d = mr.parse_page(PAGE1)
        self.assertEqual((d['page'], d['title'], d['count'], d['truncated']), (1, 'Test "Page"', 6, False))
        self.assertEqual(d['rows'][0], {'row': 0, 'type': 0, 'kind': 'action', 'action': 12, 'arg': 7, 'value': None, 'label': 'Do thing'})
        self.assertEqual(d['rows'][1]['kind'], 'submenu')
        self.assertEqual((d['rows'][2]['kind'], d['rows'][2]['value']), ('toggle', 1))
        self.assertEqual((d['rows'][3]['kind'], d['rows'][3]['value']), ('slider', -10))
        self.assertEqual((d['rows'][4]['arg'], d['rows'][4]['label']), (-2147483648, 'He said "hi" \\ a|b  tab \u00e9'))
        self.assertEqual(d['rows'][5], {'row': 5, 'type': None, 'kind': None, 'action': None, 'arg': None, 'value': None, 'label': ''})

    def test_parse_page_edges(self):
        self.assertEqual(mr.parse_page('page=3 title=Empty count=0'), {'page': 3, 'title': 'Empty', 'count': 0, 'rows': [], 'truncated': False})
        self.assertEqual(mr.parse_page('page=4 title= count=2\n0|9|0|0|-|')['rows'][0]['kind'], 'unknown')
        self.assertEqual(mr.parse_page('page=5 title=a count=1 count=2')['title'], 'a count=1')   # the last count wins
        d = mr.parse_page('page=2 title=Big count=600\n0|0|5|-5|-|Row 0 \n...truncated')
        self.assertTrue(d['truncated']); self.assertEqual(len(d['rows']), 1); self.assertEqual(d['rows'][0]['label'], 'Row 0 ')
        self.assertTrue(mr.parse_page('page=2 title=Big count=600\n...truncated')['truncated'])
        for bad in ('', 'listing', 'page=1 title=x', 'page=x title=y count=1', 'page=1 title=x count=1\n0|0|0|0',
                    'page=1 title=x count=1\nx|0|0|0|-|l', 'page=1 title=x count=1\n0|0|0|0|x|l',
                    'page=1 title=x count=2\n...truncated\n1|0|0|0|-|l'):
            with self.assertRaises(ValueError, msg=bad): mr.parse_page(bad)

    def test_menu_page_single_reply(self):
        self.fake(ok(PAGE1))
        d = mr.menu_page(1)
        self.assertEqual((d['page'], d['title'], d['count'], len(d['rows'])), (1, 'Test "Page"', 6, 6))
        self.assertNotIn('truncated', d)
        self.assertEqual(self.calls, [('tools/call', {'name': 'menu_page', 'arguments': {'page': 1}}, None)])

    def test_menu_page_follows_truncation(self):
        self.fake(ok('page=2 title=Big count=5\n0|0|5|0|-|a\n1|0|5|1|-|b\n...truncated'),
                  ok('page=2 title=Big count=5\n2|0|5|2|-|c\n3|0|5|3|-|d\n...truncated'),
                  ok('page=2 title=Big count=5\n4|0|5|4|-|e'))
        d = mr.menu_page(2, tries=9)
        self.assertEqual([r['label'] for r in d['rows']], list('abcde'))
        self.assertEqual([c[1]['arguments'] for c in self.calls], [{'page': 2}, {'page': 2, 'first': 2}, {'page': 2, 'first': 4}])
        self.assertEqual({c[2] for c in self.calls}, {9})

    def test_menu_page_inconsistent_replies(self):
        cases = {
            'other page': [ok('page=3 title=Big count=1\n0|0|5|0|-|a')],
            'count short': [ok('page=2 title=Big count=3\n0|0|5|0|-|a')],
            'count long': [ok('page=2 title=Big count=1\n0|0|5|0|-|a\n1|0|5|1|-|b')],
            'gap': [ok('page=2 title=Big count=2\n0|0|5|0|-|a\n2|0|5|1|-|b')],
            'wrong start': [ok('page=2 title=Big count=3\n0|0|5|0|-|a\n...truncated'), ok('page=2 title=Big count=3\n2|0|5|2|-|c')],
            'changed': [ok('page=2 title=Big count=3\n0|0|5|0|-|a\n...truncated'), ok('page=2 title=Big count=4\n1|0|5|1|-|b')],
            'no progress': [ok('page=2 title=Big count=3\n...truncated')],
        }
        for name, replies in cases.items():
            self.fake(*replies)
            with self.assertRaises(ValueError, msg=name): mr.menu_page(2)

    def test_menu_page_never_loops_forever(self):
        counter = {'n': 0}

        def rpc(method, params, tries=40):
            n = counter['n']; counter['n'] += 1
            return ok('page=2 title=Big count=100000\n%d|0|5|0|-|a\n...truncated' % n)
        teleport._rpc = rpc
        with self.assertRaises(ValueError): mr.menu_page(2)
        self.assertEqual(counter['n'], mr.MAX_CALLS)

    # ---- menu_set -------------------------------------------------------------------------------------------
    def test_menu_set(self):
        self.fake(ok('row=3 value=25'))
        self.assertEqual(mr.menu_set(1, 3, 25), {'page': 1, 'row': 3, 'value': 25, 'requested': 25, 'clamped': False})
        self.assertEqual(self.calls, [('tools/call', {'name': 'menu_set', 'arguments': {'page': 1, 'row': 3, 'value': 25}}, None)])
        self.fake(ok('row=3 value=50'))
        self.assertEqual(mr.menu_set(1, 3, 999), {'page': 1, 'row': 3, 'value': 50, 'requested': 999, 'clamped': True})
        self.fake(ok('row=3 value=-5'))
        self.assertEqual(mr.menu_set(1, 3, -2147483648)['value'], -5)

    def test_menu_set_bad_reply(self):
        for text in ('row=4 value=25', 'row=3', 'row=3 value=x', 'ran action=1 arg=2', '', 'row=3 value=25\nextra'):
            self.fake(ok(text))
            with self.assertRaises(ValueError, msg=text): mr.menu_set(1, 3, 25)

    # ---- menu_run -------------------------------------------------------------------------------------------
    def test_menu_run(self):
        self.fake(ok('ran action=12 arg=7'))
        self.assertEqual(mr.menu_run(1, 0), {'kind': 'action', 'ran': True, 'page': 1, 'row': 0, 'action': 12, 'arg': 7})
        self.assertEqual(self.calls, [('tools/call', {'name': 'menu_run', 'arguments': {'page': 1, 'row': 0}}, None)])
        self.fake(ok('ran action=200 arg=-2147483648'))
        self.assertEqual(mr.menu_run(1, 9, tries=5)['arg'], -2147483648)
        self.assertEqual(self.calls[-1][2], 5)

    def test_menu_run_other_replies(self):
        self.fake(ok('entered page=9'), ok('anim accepted=1'), ok('anim accepted=3'), ok('anim accepted=0'))
        self.assertEqual(mr.menu_run(1, 1), dict(kind='submenu', page=1, row=1, entered_page=9))
        for n in (1, 3):
            self.assertEqual(mr.menu_run(55, 1), dict(kind='animation', page=55, row=1, accepted=n))
        with self.assertRaisesRegex(ValueError, 'refused'):
            mr.menu_run(55, 1)
        self.assertEqual(len(self.calls), 4)

    def test_menu_run_is_sent_once(self):
        self.fake(ValueError('Geen menuantwoord: onbekend of menu niet actief'))
        with self.assertRaises(ValueError): mr.menu_run(1, 0)
        self.assertEqual(len(self.calls), 1)
        for text in ('ran', 'ran action=x arg=1', 'row=0 value=1', ''):
            self.fake(ok(text))
            with self.assertRaises(ValueError, msg=text): mr.menu_run(1, 0)

    # ---- menu_state -----------------------------------------------------------------------------------------
    def test_menu_state(self):
        self.fake(ok('open=1 page=46 sel=17 depth=3'))
        self.assertEqual(mr.menu_state(), {'open': True, 'page': 46, 'sel': 17, 'depth': 3})
        self.assertEqual(self.calls, [('tools/call', {'name': 'menu_state', 'arguments': {}}, None)])
        self.fake(ok('open=0 page=0 sel=-1 depth=0'))
        self.assertEqual(mr.menu_state(), {'open': False, 'page': 0, 'sel': -1, 'depth': 0})
        for text in ('open=2 page=0 sel=0 depth=0', 'open=1 page=0 sel=0', 'menu_ready=true', ''):
            self.fake(ok(text))
            with self.assertRaises(ValueError, msg=text): mr.menu_state()

    # ---- errors shared by all four ----------------------------------------------------------------------------
    def test_is_error_raises_with_the_menu_text(self):
        for fn, text in ((lambda: mr.menu_page(96), 'menu_page: page out of range'),
                         (lambda: mr.menu_set(1, 0, 1), 'menu_set: row has no value'),
                         (lambda: mr.menu_run(1, 2), 'menu_run: row is not runnable'),
                         (lambda: mr.menu_state(), 'menu_state takes no arguments')):
            self.fake(refused(text))
            with self.assertRaises(ValueError) as c: fn()
            self.assertEqual(str(c.exception), text)
        self.fake(refused(''))
        with self.assertRaises(ValueError) as c: mr.menu_state()
        self.assertEqual(str(c.exception), 'menu_state refused')

    def test_old_menu_build_and_malformed_replies(self):
        self.fake({'jsonrpc': '2.0', 'id': 1, 'error': {'code': -32602, 'message': 'Unknown tool'}})
        with self.assertRaises(ValueError) as c: mr.menu_state()
        self.assertEqual(str(c.exception), 'menu_state: Unknown tool')
        for reply in ({}, {'result': {}}, {'result': {'content': []}}, {'result': {'content': [{'type': 'text', 'text': 5}]}}, None, 'x'):
            self.fake(reply)
            with self.assertRaises(ValueError, msg=repr(reply)): mr.menu_state()

    def test_transport_failure_passes_through(self):
        self.fake(ValueError('Geen menuantwoord: onbekend of menu niet actief'))
        for fn in (lambda: mr.menu_page(1), lambda: mr.menu_set(1, 2, 1), lambda: mr.menu_run(1, 0), mr.menu_state):
            with self.assertRaises(ValueError) as c: fn()
            self.assertIn('Geen menuantwoord', str(c.exception))

    def test_arguments_are_checked_before_anything_is_sent(self):
        self.fake(ok('open=0 page=0 sel=0 depth=0'))
        for fn in (lambda: mr.menu_page('1'), lambda: mr.menu_page(1.0), lambda: mr.menu_page(True), lambda: mr.menu_page(None),
                   lambda: mr.menu_page(2 ** 31), lambda: mr.menu_set(1, 2, 1.5), lambda: mr.menu_set(1, '2', 1),
                   lambda: mr.menu_set(1, 2, True), lambda: mr.menu_set(1, 2, -2 ** 31 - 1), lambda: mr.menu_run(1, None),
                   lambda: mr.menu_run(False, 0), lambda: mr.menu_run(1, 2 ** 40)):
            with self.assertRaises(ValueError): fn()
        self.assertEqual(self.calls, [])


if __name__ == '__main__':
    unittest.main()
