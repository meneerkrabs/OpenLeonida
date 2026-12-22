"""Host test for the menu MCP tools in src/mcp_menu.c (menu_page, menu_set, menu_run, menu_state).

mcp_menu.c is compiled with tests/mcp_menu_stub.c, which stands in for get_item/page_items/run_action/go,
the page title and the menu globals. The replies are compared byte for byte."""
import ctypes, json, pathlib, subprocess, tempfile, unittest

M = pathlib.Path(__file__).resolve().parents[1]
PRE = '{"jsonrpc":"2.0","id":7'
OK = ',"result":{"content":[{"type":"text","text":"'
ERR = ',"result":{"isError":true,"content":[{"type":"text","text":"'
END = '"}]}}'
CAP = 4096

PAGE1 = ('page=1 title=Test \\"Page\\" count=14'
         '\\n0|0|12|7|-|Do thing'
         '\\n1|1|0|3|-|Sub > menu'
         '\\n2|2|0|0|1|Toggle'
         '\\n3|3|0|0|10|Slider'
         '\\n4|4|0|0|2|Choice'
         '\\n5|4|21|-4|0|Choice+run'
         '\\n6|5|0|0|-|Info'
         '\\n7|6|0|0|-|Separator'
         '\\n8|7|0|0|-|Browse'
         '\\n9|0|200|-2147483648|-|He said \\"hi\\" \\\\ a|b  tab \u00e9'
         '\\n10|0|5|10|-|Dyn 10'
         '\\n11|2|0|0|-|No value'
         '\\n12|3|0|0|18|Rows'
         '\\n13|1|0|0|9|Font')


def big_row(i):
    return '\\n%d|0|5|%d|-|Row %d %s' % (i, i * 1000 - 5, i, 'x' * (i % 40))


def big_reply(first, cap=CAP):
    """Reference for page 2 (600 rows): a row is kept only while the truncation line and the closing still fit."""
    out = PRE + OK + 'page=2 title=Big count=600'
    room = cap - 1
    for i in range(first, 600):
        row = big_row(i)
        if len(out) + len(row) + len('\\n...truncated' + END) > room:
            return out + '\\n...truncated' + END, i
        out += row
    return out + END, 600


class McpMenu(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        so = pathlib.Path(cls.tmp.name) / 'mcp_menu.so'
        pad = (M / 'src/pad.c').read_text()
        start = pad.rindex('\n', 0, pad.index('pad_enter(const MenuItem'))
        cls.enter = pathlib.Path(cls.tmp.name) / 'enter.c'
        cls.enter.write_text((M / 'tests/mcp_enter_stub.c').read_text() + pad[start:pad.index('\n}', start)+2])
        subprocess.run(['cc', '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror', '-I' + str(M / 'src'),
                        str(M / 'src/mcp_menu.c'), str(M / 'tests/mcp_menu_stub.c'), str(cls.enter), '-o', str(so)], check=True)
        cls.lib = ctypes.CDLL(str(so))
        cls.lib.host_call.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint]
        cls.lib.host_call.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls):
        del cls.lib
        cls.tmp.cleanup()

    def setUp(self):
        for name, value in dict(g_page=0, g_sel=0, g_open=0, g_depth=0, g_valRev=0, g_maxVisible=18,
                                host_toggle=1, host_slider=10, host_choice=2, host_choice_run=0, host_font=9,
                                host_run_n=0, host_go_n=0, host_refuse=0, host_loud_items=0, host_bad_page=0,
                                host_title_loud=0, g_animTarget=0, host_anim_n=0, host_anim_accept=1).items():
            ctypes.c_int32.in_dll(self.lib, name).value = value
        ctypes.c_bool.in_dll(self.lib, 'g_lblQuiet').value = False

    def g(self, name):
        return ctypes.c_int32.in_dll(self.lib, name).value

    def raw(self, tool, args='{}', cap=CAP):
        """The complete reply frame as bytes -> str, or the negative host_call code."""
        buf = ctypes.create_string_buffer(cap)
        a = None if args is None else (args if isinstance(args, str) else json.dumps(args)).encode()
        n = self.lib.host_call(('"%s"' % tool).encode(), a, buf, cap)
        if n < 0:
            return n
        self.assertLess(n, cap)
        self.assertEqual(len(buf.value), n)
        text = buf.value.decode()
        json.loads(text)  # every answer is one valid JSON object
        return text

    def ok(self, tool, args, text):
        self.assertEqual(self.raw(tool, args), PRE + OK + text + END)

    def err(self, tool, args, text):
        self.assertEqual(self.raw(tool, args), PRE + ERR + text + END)

    # ---- menu_page -------------------------------------------------------------------------------------
    def test_page_lists_every_row_type(self):
        self.ok('menu_page', {'page': 1}, PAGE1)
        decoded = json.loads(self.raw('menu_page', {'page': 1}))['result']['content'][0]['text']
        self.assertEqual(decoded.split('\n')[0], 'page=1 title=Test "Page" count=14')
        self.assertEqual(decoded.split('\n')[10], '9|0|200|-2147483648|-|He said "hi" \\ a|b  tab \u00e9')
        self.assertEqual(self.g('host_bad_page'), 0)

    def test_page_first(self):
        self.ok('menu_page', {'page': 1, 'first': 12},
                'page=1 title=Test \\"Page\\" count=14\\n12|3|0|0|18|Rows\\n13|1|0|0|9|Font')
        self.ok('menu_page', {'page': 1, 'first': 14}, 'page=1 title=Test \\"Page\\" count=14')
        self.ok('menu_page', {'first': 0, 'page': 1}, PAGE1)

    def test_page_empty_and_area_pages(self):
        self.ok('menu_page', {'page': 3}, 'page=3 title=Empty count=0')
        self.ok('menu_page', {'page': 83}, 'page=83 title=Main Menu count=0')
        self.ok('menu_page', {'page': 84}, 'page=84 title=Main Menu count=1\\n0|0|3|84|-|Area row')
        self.ok('menu_page', {'page': 90}, 'page=90 title=Main Menu count=1\\n0|0|3|90|-|Area row')
        self.ok('menu_page', {'page': 95}, 'page=95 title=Main Menu count=0')

    def test_page_row_the_menu_does_not_answer(self):
        # no title (null) and a row get_item refuses: the row keeps its line so paging by row count still works
        self.ok('menu_page', {'page': 4}, 'page=4 title= count=3\\n0|2|0|0|1|Four\\n1|-|-|-|-|\\n2|2|0|0|1|Four')

    def test_page_long_label_is_cut_on_a_character_boundary(self):
        label = 'a' + '\u00e9' * 255          # 511 bytes: the 512-byte cut would split a two-byte character
        self.ok('menu_page', {'page': 6}, 'page=6 title=Main Menu count=3' + ''.join(
            '\\n%d|5|0|0|-|%s' % (i, label) for i in range(3)))

    def test_page_does_not_queue_label_requests(self):
        self.raw('menu_page', {'page': 1})
        self.assertEqual(self.g('host_loud_items'), 0)
        self.assertEqual(self.g('host_title_loud'), 0)
        self.assertFalse(ctypes.c_bool.in_dll(self.lib, 'g_lblQuiet').value)
        ctypes.c_bool.in_dll(self.lib, 'g_lblQuiet').value = True      # and an outer quiet section stays quiet
        self.raw('menu_page', {'page': 1})
        self.assertTrue(ctypes.c_bool.in_dll(self.lib, 'g_lblQuiet').value)

    def test_page_truncation_and_paging(self):
        first, seen, calls = 0, [], 0
        while first < 600:
            want, nxt = big_reply(first)
            got = self.raw('menu_page', {'page': 2, 'first': first})
            self.assertEqual(got, want)
            self.assertLessEqual(len(got.encode()), CAP - 1)
            lines = json.loads(got)['result']['content'][0]['text'].split('\n')
            self.assertEqual(lines[0], 'page=2 title=Big count=600')
            self.assertEqual(lines[-1] == '...truncated', nxt < 600)
            rows = [l for l in lines[1:] if l != '...truncated']
            self.assertGreater(len(rows), 0)
            seen += [int(r.split('|')[0]) for r in rows]
            first, calls = nxt, calls + 1
        self.assertEqual(seen, list(range(600)))
        self.assertGreater(calls, 3)
        self.assertTrue(self.raw('menu_page', {'page': 2}).endswith('\\n...truncated' + END))

    def test_page_truncation_at_every_small_cap(self):
        # sweep the reply cap over the edge of each row: never an overflow, never invalid JSON, always the reference
        for cap in range(len(PRE + OK + 'page=2 title=Big count=600' + '\\n...truncated' + END) + 1, 400):
            want, _ = big_reply(0, cap)
            self.assertEqual(self.raw('menu_page', {'page': 2}, cap=cap), want, cap)

    def test_page_reply_that_cannot_fit_is_left_unanswered(self):
        self.assertEqual(self.raw('menu_page', {'page': 2}, cap=len(PRE + OK) + 10), -1)
        self.assertEqual(self.raw('menu_state', {}, cap=len(PRE + OK) + 10), -1)
        self.assertEqual(self.raw('menu_set', {'page': 1, 'row': 2, 'value': 0}, cap=len(PRE + OK) + 6), -1)
        self.assertEqual(self.g('host_toggle'), 1)
        self.assertEqual(self.raw('menu_run', {'page': 1, 'row': 0}, cap=len(PRE + OK) + 6), -1)
        self.assertEqual(self.g('host_run_n'), 0)
        self.assertEqual(self.raw('menu_page', {'page': 999}, cap=len(PRE + ERR) + 4), -1)

    def test_page_errors(self):
        usage = 'menu_page needs integer page and optional integer first; no other fields'
        for bad in ('{}', '{"first":0}', '{"page":"1"}', '{"page":1.0}', '{"page":1e0}', '{"page":true}',
                    '{"page":null}', '{"page":[1]}', '{"page":1,"first":"0"}', '{"page":1,"first":0.5}',
                    '{"page":1,"row":0}', '{"page":1,"page":1}', '{"page":1,"first":0,"first":0}',
                    '{"page":01}', '{"page":+1}', '{"page":-}', '{"page":2147483648}', '{"page":99999999999}',
                    '{"page":1,"first":-2147483649}', '{"pag\\u0065":1}', '[]', 'null', '"x"', '{"page":1} x', None):
            self.err('menu_page', bad, usage)
        for page in (-1, 200, 110, 201, 2147483647, -2147483648):
            self.err('menu_page', {'page': page}, 'menu_page: page out of range')
        for first in (-1, 15, 2147483647):
            self.err('menu_page', {'page': 1, 'first': first}, 'menu_page: first out of range')
        self.err('menu_page', {'page': 3, 'first': 1}, 'menu_page: first out of range')
        self.assertEqual(self.g('host_bad_page'), 0)   # an unknown page never reaches page_items/get_item

    # ---- menu_set --------------------------------------------------------------------------------------
    def test_set_toggle(self):
        self.ok('menu_set', {'page': 1, 'row': 2, 'value': 0}, 'row=2 value=0')
        self.assertEqual(self.g('host_toggle'), 0)
        self.ok('menu_set', {'page': 1, 'row': 2, 'value': 1}, 'row=2 value=1')
        self.ok('menu_set', {'page': 1, 'row': 2, 'value': 7}, 'row=2 value=1')
        self.assertEqual(self.g('host_toggle'), 1)
        self.ok('menu_set', {'page': 1, 'row': 2, 'value': -3}, 'row=2 value=0')
        self.assertEqual(self.g('host_toggle'), 0)
        self.assertEqual(self.g('g_valRev'), 4)

    def test_set_slider(self):
        for value, stored in ((25, 25), (-5, -5), (50, 50), (-6, -5), (51, 50), (2147483647, 50), (-2147483648, -5), (13, 13)):
            self.ok('menu_set', {'page': 1, 'row': 3, 'value': value}, 'row=3 value=%d' % stored)
            self.assertEqual(self.g('host_slider'), stored)
        self.assertEqual(self.g('g_valRev'), 8)

    def test_set_choice(self):
        for value, stored in ((0, 0), (3, 3), (4, 3), (-1, 0), (1, 1)):
            self.ok('menu_set', {'page': 1, 'row': 4, 'value': value}, 'row=4 value=%d' % stored)
            self.assertEqual(self.g('host_choice'), stored)
        self.ok('menu_set', {'page': 1, 'row': 5, 'value': 9}, 'row=5 value=2')   # a choice row with an action
        self.assertEqual(self.g('host_choice_run'), 2)
        self.assertEqual(self.g('host_run_n'), 0)
        self.assertEqual(self.g('host_go_n'), 0)
        self.assertEqual(self.g('host_loud_items'), 0)

    def test_set_leaves_the_selection_alone_except_for_the_row_cap(self):
        ctypes.c_int32.in_dll(self.lib, 'g_page').value = 46
        ctypes.c_int32.in_dll(self.lib, 'g_sel').value = 5
        self.ok('menu_set', {'page': 1, 'row': 3, 'value': 20}, 'row=3 value=20')
        self.assertEqual((self.g('g_page'), self.g('g_sel'), self.g('host_go_n')), (46, 5, 0))
        # change() re-runs go(g_page, g_sel) when the value is g_maxVisible, so the window follows the new cap
        self.ok('menu_set', {'page': 1, 'row': 12, 'value': 3}, 'row=12 value=6')
        self.assertEqual(self.g('g_maxVisible'), 6)
        self.assertEqual((self.g('host_go_n'), self.g('host_go_page'), self.g('host_go_sel')), (1, 46, 5))

    def test_set_errors(self):
        usage = 'menu_set needs integer page, row and value; no other fields'
        for bad in ('{}', '{"page":1,"row":2}', '{"page":1,"value":1}', '{"row":2,"value":1}',
                    '{"page":1,"row":2,"value":"1"}', '{"page":1,"row":2,"value":1.5}', '{"page":1,"row":2,"value":true}',
                    '{"page":1,"row":2.0,"value":1}', '{"page":1,"row":2,"value":1,"first":0}',
                    '{"page":1,"row":2,"value":1,"value":1}', '{"page":1,"row":2,"value":2147483648}', '[]', None):
            self.err('menu_set', bad, usage)
        self.err('menu_set', {'page': 108, 'row': 0, 'value': 1}, 'menu_set: page out of range')
        self.err('menu_set', {'page': -1, 'row': 0, 'value': 1}, 'menu_set: page out of range')
        for row in (-1, 14, 2147483647):
            self.err('menu_set', {'page': 1, 'row': row, 'value': 1}, 'menu_set: row out of range')
        self.err('menu_set', {'page': 3, 'row': 0, 'value': 1}, 'menu_set: row out of range')
        self.err('menu_set', {'page': 4, 'row': 1, 'value': 1}, 'menu_set: row not available')
        for row in (0, 1, 6, 7, 8, 9, 10, 11, 13):   # action, submenu (also the font row with a value), text, separator, browse, toggle without a value
            self.err('menu_set', {'page': 1, 'row': row, 'value': 1}, 'menu_set: row has no value')
        self.assertEqual((self.g('host_toggle'), self.g('host_slider'), self.g('host_choice'), self.g('host_font')), (1, 10, 2, 9))
        self.assertEqual(self.g('g_valRev'), 0)
        self.assertEqual(self.g('host_bad_page'), 0)

    # ---- menu_run --------------------------------------------------------------------------------------
    def test_run_action_row(self):
        ctypes.c_int32.in_dll(self.lib, 'g_open').value = 1
        ctypes.c_int32.in_dll(self.lib, 'g_depth').value = 2
        self.ok('menu_run', {'page': 1, 'row': 0}, 'ran action=12 arg=7')
        self.assertEqual((self.g('host_run_n'), self.g('host_run_action'), self.g('host_run_arg')), (1, 12, 7))
        self.assertEqual((self.g('host_go_n'), self.g('host_go_page'), self.g('host_go_sel')), (1, 1, 0))
        self.assertEqual((self.g('host_run_page'), self.g('host_run_sel')), (1, 0))   # selected before the action ran
        self.assertEqual((self.g('g_open'), self.g('g_depth')), (1, 2))               # never opens, closes or pops
        self.assertEqual(self.g('g_valRev'), 0)

    def test_run_other_runnable_rows(self):
        self.ok('menu_run', {'page': 1, 'row': 9}, 'ran action=200 arg=-2147483648')
        self.ok('menu_run', {'page': 1, 'row': 5}, 'ran action=21 arg=-4')        # choice row with an action
        self.assertEqual(self.g('host_choice_run'), 0)
        self.ok('menu_run', {'page': 1, 'row': 10}, 'ran action=5 arg=10')        # label lives in the tool's buffer
        self.assertEqual(self.g('host_run_label_ok'), 1)
        self.ok('menu_run', {'page': 2, 'row': 599}, 'ran action=5 arg=598995')
        self.ok('menu_run', {'page': 90, 'row': 0}, 'ran action=3 arg=90')
        self.assertEqual((self.g('host_run_n'), self.g('host_run_page'), self.g('host_run_sel')), (5, 90, 0))
        self.assertEqual(self.g('g_open'), 0)                                      # a closed menu stays closed
        self.assertEqual(self.g('host_loud_items'), 0)

    def test_run_quick_animation_preset_row(self):
        ctypes.c_int32.in_dll(self.lib, 'g_animTarget').value = 2
        self.ok('menu_run', {'page': 55, 'row': 1}, 'anim accepted=1')
        self.assertEqual((self.g('host_anim_n'), self.g('host_anim_group'), self.g('host_anim_row'),
                          self.g('host_anim_target')), (1, 1, 1, 2))
        self.assertEqual((self.g('host_run_n'), self.g('host_go_n')), (0, 0))      # not an action row, no selection change
        ctypes.c_int32.in_dll(self.lib, 'host_anim_accept').value = 0
        self.ok('menu_run', {'page': 55, 'row': 0}, 'anim accepted=0')              # refused is reported, not hidden
        self.err('menu_run', {'page': 55, 'row': 2}, 'menu_run: row out of range')
        self.err('menu_run', {'page': 1, 'row': 8}, 'menu_run: row is not runnable')  # a browse row elsewhere stays inert
        self.assertEqual(self.g('host_anim_n'), 2)

    def test_run_enters_destination_and_initializes_it(self):
        self.ok('menu_run', {'page': 1, 'row': 1}, 'entered page=9')
        self.assertEqual((self.g('g_page'), self.g('g_imgDict'), self.g('g_sel')), (9, 3, 0))
        self.assertEqual((self.g('g_depth'), self.g('g_stackPage'), self.g('g_stackSel')), (1, 1, 1))
        self.ok('menu_run', {'page': 1, 'row': 13}, 'entered page=2')
        self.assertEqual((self.g('g_sel'), self.g('g_depth')), (7, 2))

    def test_preview_links_only_from_paint(self):
        for source, arg in ((130, 113), (43, 116), (43, 84)):
            self.assertEqual(self.lib.host_paint_enter(source, arg), 0)
            self.assertEqual((self.g('g_page'), self.g('g_depth')), (0, 0))
        for arg in (114, 115, 84, 116):
            self.assertEqual(self.lib.host_paint_enter(130, arg), -arg)
            self.assertEqual(self.g('g_page'), 41)
        self.assertEqual(self.lib.host_paint_enter(40, -1), -1)

    def test_refused_submenu_keeps_navigation(self):
        ctypes.c_int32.in_dll(self.lib, 'host_refuse').value = 1
        self.err('menu_run', {'page': 1, 'row': 1}, 'menu_run: submenu refused')
        self.assertEqual((self.g('g_page'), self.g('g_sel'), self.g('g_depth')), (0, 0, 0))

    def test_no_room_no_enter_or_animation(self):
        for page in (1, 55):
            self.assertEqual(self.raw('menu_run', {'page': page, 'row': 1}, cap=64), -1)
        self.assertEqual((self.g('host_go_n'), self.g('g_depth'), self.g('host_anim_n')), (0, 0, 0))

    def test_run_errors(self):
        usage = 'menu_run needs integer page and row; no other fields'
        for bad in ('{}', '{"page":1}', '{"row":0}', '{"page":1,"row":"0"}', '{"page":1,"row":0.0}',
                    '{"page":1,"row":0,"value":1}', '{"page":1,"row":0,"row":0}', '{"page":false,"row":0}', '[]', None):
            self.err('menu_run', bad, usage)
        self.err('menu_run', {'page': 108, 'row': 0}, 'menu_run: page out of range')
        for row in (-1, 14):
            self.err('menu_run', {'page': 1, 'row': row}, 'menu_run: row out of range')
        self.err('menu_run', {'page': 4, 'row': 1}, 'menu_run: row not available')
        for row in (2, 3, 4, 6, 8, 11, 12):   # toggle, slider, choice without action, text, separator, browse
            self.err('menu_run', {'page': 1, 'row': row}, 'menu_run: row is not runnable')
        # a submenu row is what an OK press enters, so the MCP client can walk the menu
        for row in (1, 13):
            r = json.loads(self.raw('menu_run', {'page': 1, 'row': row}))['result']
            self.assertTrue(r['content'][0]['text'].startswith('entered page='), r)
        self.err('menu_run', {'page': 1, 'row': 7}, 'menu_run: row is not runnable')   # browse row stays inert
        ctypes.c_int32.in_dll(self.lib, 'g_page').value = 0
        # de submenu-ingang hierboven heeft zelf go() en g_sel gezet: die tellers horen niet bij deze foutproef
        ctypes.c_int32.in_dll(self.lib, 'host_go_n').value = 0
        ctypes.c_int32.in_dll(self.lib, 'g_sel').value = 0
        self.assertEqual((self.g('host_run_n'), self.g('host_go_n'), self.g('g_page'), self.g('g_sel')), (0, 0, 0, 0))
        self.assertEqual(self.g('host_bad_page'), 0)

    # ---- menu_state ------------------------------------------------------------------------------------
    def test_state(self):
        self.ok('menu_state', {}, 'open=0 page=0 sel=0 depth=0')
        self.ok('menu_state', None, 'open=0 page=0 sel=0 depth=0')        # a request without "arguments"
        for name, value in (('g_open', 1), ('g_page', 46), ('g_sel', 17), ('g_depth', 3)):
            ctypes.c_int32.in_dll(self.lib, name).value = value
        self.ok('menu_state', ' { } ', 'open=1 page=46 sel=17 depth=3')
        ctypes.c_int32.in_dll(self.lib, 'g_open').value = 5
        ctypes.c_int32.in_dll(self.lib, 'g_sel').value = -1                # go(page, -1): a page without a selectable row
        self.ok('menu_state', {}, 'open=1 page=46 sel=-1 depth=3')

    def test_state_errors(self):
        for bad in ('{"x":null}', '[]', 'null', '0', '{"open":1,} ', '{"page" 1}'):
            self.err('menu_state', bad, 'menu_state takes no arguments')

    def test_other_tools_are_not_answered(self):
        for tool in ('menu_status', 'menu_pages', 'menu_pag', 'menu', 'teleport', ''):
            self.assertEqual(self.raw(tool, {}), -1)

    # ---- through the real dispatcher, once the call site of INTEGRATION.md is in mcp_protocol.c ----------
    @unittest.skipUnless('ol_mcp_menu' in (M / 'src/mcp_protocol.c').read_text(), 'mcp_protocol.c does not call ol_mcp_menu yet')
    def test_through_dispatch(self):
        with tempfile.TemporaryDirectory() as t:
            so = pathlib.Path(t) / 'dispatch.so'
            subprocess.run(['cc', '-shared', '-fPIC', '-I' + str(M / 'src'), str(M / 'src/mcp_protocol.c'),
                            str(M / 'src/menu_lifecycle.c'), str(M / 'tests/mcp_host_stub.c'), str(M / 'src/mcp_menu.c'),
                            str(M / 'tests/mcp_menu_stub.c'), str(self.enter), '-DMCP_MENU_STUB_NO_PAGE', '-o', str(so)], check=True)
            lib = ctypes.CDLL(str(so))
            lib.ol_mcp_dispatch.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint]
            buf = ctypes.create_string_buffer(CAP)

            def req(method, params, rid=7):
                n = lib.ol_mcp_dispatch(json.dumps(dict(jsonrpc='2.0', id=rid, method=method, params=params)).encode(), buf, CAP)
                self.assertGreater(n, 0)
                self.assertLess(n, CAP)
                return json.loads(buf.value)

            listing = req('tools/list', {}, rid='x' * 78)                 # the longest id the dispatcher accepts
            by_name = {tool['name']: tool for tool in listing['result']['tools']}
            for name, required in (('menu_page', ['page']), ('menu_set', ['page', 'row', 'value']),
                                   ('menu_run', ['page', 'row']), ('menu_state', [])):
                schema = by_name[name]['inputSchema']
                self.assertEqual(schema.get('required', []), required)
                self.assertFalse(schema['additionalProperties'])
            self.assertEqual(sorted(by_name['menu_page']['inputSchema']['properties']), ['first', 'page'])
            text = lambda r: r['result']['content'][0]['text']
            self.assertEqual(text(req('tools/call', {'name': 'menu_state', 'arguments': {}})), 'open=0 page=0 sel=0 depth=0')
            self.assertEqual(text(req('tools/call', {'name': 'menu_state'})), 'open=0 page=0 sel=0 depth=0')
            page = req('tools/call', {'name': 'menu_page', 'arguments': {'page': 1}})
            self.assertEqual(text(page), json.loads('"' + PAGE1 + '"'))
            self.assertEqual(text(req('tools/call', {'name': 'menu_set', 'arguments': {'page': 1, 'row': 3, 'value': 99}})), 'row=3 value=50')
            self.assertEqual(text(req('tools/call', {'name': 'menu_run', 'arguments': {'page': 1, 'row': 0}})), 'ran action=12 arg=7')
            self.assertEqual(text(req('tools/call', {'name': 'menu_state', 'arguments': {}})), 'open=0 page=1 sel=0 depth=0')
            bad = req('tools/call', {'name': 'menu_run', 'arguments': {'page': 1, 'row': 2}})
            self.assertTrue(bad['result']['isError'])
            big = req('tools/call', {'name': 'menu_page', 'arguments': {'page': 2}}, rid='x' * 78)
            self.assertTrue(text(big).endswith('\n...truncated'))
            self.assertIn('error', req('tools/call', {'name': 'menu_nope', 'arguments': {}}))


    def test_open_and_page(self):
        r = json.loads(self.raw('menu_state', {}))['result']
        self.assertIn('open=', r['content'][0]['text'])
        r = json.loads(self.raw('menu_state', {'open': 1}))['result']
        self.assertTrue(r['content'][0]['text'].startswith('open=1'), r)
        self.assertEqual(ctypes.c_int32.in_dll(self.lib,'g_open').value, 1)
        r = json.loads(self.raw('menu_state', {'page': 144}))['result']
        self.assertIn(' page=144', r['content'][0]['text'])
        self.assertEqual(ctypes.c_int32.in_dll(self.lib,'g_page').value, 144)
        json.loads(self.raw('menu_state', {'open': 0, 'page': 11}))['result']
        self.assertEqual(ctypes.c_int32.in_dll(self.lib,'g_open').value, 0)
        self.assertEqual(ctypes.c_int32.in_dll(self.lib,'g_page').value, 11)
        for bad in ({'open': 2}, {'page': 102}, {'page': -1}, {'page': 1000}, {'junk': 1}, {'open': 1, 'x': 2}):
            r = json.loads(self.raw('menu_state', bad))['result']
            self.assertTrue(r.get('isError'), (bad, r))
    def test_page_102_is_refused(self):
        r = json.loads(self.raw('menu_page', {'page': 102}))['result']
        self.assertTrue(r.get('isError'))
        self.assertIn('out of range', r['content'][0]['text'])
        r = json.loads(self.raw('menu_page', {'page': 100, 'first': 0}))['result']
        self.assertFalse(r.get('isError'), r)

if __name__ == '__main__':
    unittest.main()
