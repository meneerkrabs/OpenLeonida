"""Relay timeout, error answer and box normalisation of the loader bridge (LeonidaLoader/source/bridge.c).
The worker (tests/bridge_timeout_worker.c) owns the mailbox and a fake clock; the test plays the menu tick by setting box state."""
import json, os, pathlib, subprocess, tempfile, time, unittest
M = pathlib.Path(__file__).resolve().parents[1]; L = M.parent / 'LeonidaLoader'
EMPTY, WRITING, PENDING, HANDLING, DONE, READING = range(6)
MCP, FS_REQ, FS_RESP = range(3)
CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I' + str(M / 'src'), '-I' + str(L / 'source')]
def call(i, method='tools/call', **params):
    return json.dumps({'jsonrpc': '2.0', 'id': i, 'method': method, 'params': params})
class Rig:
    def __init__(self, d, timeout=0):
        exe = d / 'w'
        subprocess.run(CC + [str(M / 'tests/bridge_timeout_worker.c'), str(L / 'source/bridge.c'), '-o', str(exe)], check=True)
        self.d = d
        self.w = subprocess.Popen([str(exe), str(d)] + ([str(timeout)] if timeout else []), stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def do(self, c):
        self.w.stdin.write(c + '\n'); self.w.stdin.flush(); return self.w.stdout.readline().rstrip('\n')
    def step(self): return int(self.do('step'))
    def box(self): s, k, w = self.do('box').split(); return int(s), int(k), int(w)
    def request(self, text, fresh_mtime=True):
        p = self.d / 'request'
        p.write_text(text)
        if fresh_mtime:   # the relay tells a retry from a re-read by mtime: make the second-granular clock move
            t = time.time() + getattr(self, '_tick', 0); self._tick = getattr(self, '_tick', 0) + 2; os.utime(p, (t, t))
    def response(self): return json.loads((self.d / 'response').read_text())
    def close(self): self.w.kill(); self.w.wait(); self.w.stdin.close(); self.w.stdout.close()
class Timeout(unittest.TestCase):
    def rig(self, timeout=0):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup)
        r = Rig(pathlib.Path(t.name), timeout); self.addCleanup(r.close); return r

    def test_silent_menu_gets_an_error_with_its_id_after_the_timeout(self):
        r = self.rig()
        r.request(call(4711, name='menu_status', arguments={'nonce': 'a' * 32}))
        self.assertEqual(r.step(), 1)                              # delivered
        self.assertEqual(r.box(), (PENDING, MCP, 1))
        r.do('advance 4900'); self.assertEqual(r.step(), 0)        # not yet
        self.assertFalse((r.d / 'response').exists())
        r.do('advance 200'); self.assertEqual(r.step(), 2)         # 5.1 s: the relay answers
        e = r.response()
        self.assertEqual(e['id'], 4711); self.assertEqual(e['jsonrpc'], '2.0')
        self.assertEqual(e['error']['code'], -32001)
        self.assertIn('PENDING', e['error']['message']); self.assertIn('tick is not taking requests', e['error']['message'])
        self.assertEqual(r.box(), (EMPTY, MCP, 0))                 # request taken back: it must not run later on its own
        self.assertEqual(r.step(), 0)                              # the same file is not served again
        self.assertIn('relay error to client id=4711', r.do('notes'))

    def test_watchdog_verdict_goes_into_the_error(self):
        r = self.rig()
        r.do('why game reset pad/acq slot')
        r.request(call(7)); r.step(); r.do('advance 6000'); self.assertEqual(r.step(), 2)
        self.assertIn('; game reset pad/acq slot', r.response()['error']['message'])

    def test_string_id_is_echoed_and_nested_id_is_not_taken(self):
        r = self.rig()
        r.request('{"jsonrpc":"2.0","method":"tools/call","params":{"id":99,"arguments":{"id":"inner"}},"id":"abc-1"}')
        r.step(); r.do('advance 6000'); r.step(); self.assertEqual(r.response()['id'], 'abc-1')

    def test_id_with_escape_or_odd_shape_becomes_null_not_a_broken_answer(self):
        for rid in ('"a\\"b"', '1.5e3', '{"x":1}', '[1]', 'true'):
            r = self.rig()
            r.request('{"jsonrpc":"2.0","id":%s,"method":"ping"}' % rid)
            self.assertEqual(r.step(), 1, rid); r.do('advance 6000'); self.assertEqual(r.step(), 2, rid)
            self.assertIsNone(r.response()['id'], rid)             # always valid JSON

    def test_handling_gets_four_times_as_long(self):
        r = self.rig()
        r.request(call(5)); r.step(); r.do('menu %d %d' % (HANDLING, MCP))
        r.do('advance 19900'); self.assertEqual(r.step(), 0)
        self.assertFalse((r.d / 'response').exists())
        r.do('advance 200'); self.assertEqual(r.step(), 2)
        self.assertIn('HANDLING', r.response()['error']['message']); self.assertIn('handler did not finish', r.response()['error']['message'])

    def test_custom_timeout(self):
        r = self.rig(timeout=1000)
        r.request(call(6)); r.step(); r.do('advance 1100'); self.assertEqual(r.step(), 2)

    def test_menu_reply_after_timeout_is_not_published_to_the_next_client(self):
        r = self.rig()
        r.request(call(1)); r.step(); r.do('advance 6000'); r.step()       # error published, box emptied
        r.do('reply {"jsonrpc":"2.0","id":1,"result":{}}')                  # a late menu reply (race)
        self.assertEqual(r.step(), 0)                                        # dropped as orphan, never published
        self.assertEqual(r.response()['id'], 1); self.assertIn('error', r.response())
        self.assertEqual(r.box()[0], EMPTY)

    def test_reply_is_published_and_box_freed(self):
        r = self.rig()
        r.request(call(8)); r.step()
        r.do('reply {"jsonrpc":"2.0","id":8,"result":{"content":[{"type":"text","text":"ok"}]}}')
        self.assertEqual(r.step(), 2)
        self.assertEqual(r.response()['result']['content'][0]['text'], 'ok')
        self.assertEqual(r.box(), (EMPTY, MCP, 0))

    def test_menu_rejection_is_an_error_answer_not_silence(self):
        r = self.rig()
        r.request(call(9)); r.step(); r.do('fail -1')                       # ol_mcp_dispatch returned -1
        self.assertEqual(r.step(), 2)
        e = r.response(); self.assertEqual(e['id'], 9); self.assertEqual(e['error']['code'], -32603)
        self.assertEqual(r.box(), (EMPTY, MCP, 0))

    def test_notification_needs_no_answer_and_frees_the_box(self):
        r = self.rig()
        r.request('{"jsonrpc":"2.0","method":"notifications/initialized"}'); r.step(); r.do('fail 0')
        self.assertEqual(r.step(), 0); self.assertFalse((r.d / 'response').exists()); self.assertEqual(r.box(), (EMPTY, MCP, 0))

    def test_same_text_is_a_retry_only_when_the_file_was_rewritten(self):
        r = self.rig()
        q = call(12)
        r.request(q); r.step(); r.do('advance 6000'); r.step()               # timed out
        self.assertEqual(r.step(), 0)                                        # no rewrite: not served again
        r.request(q)                                                         # the client retries the very same text: newer mtime
        self.assertEqual(r.step(), 1)                                        # delivered again

    def test_stuck_box_with_a_request_waiting_is_answered_with_an_error(self):
        r = self.rig()
        r.do('menu %d %d' % (WRITING, MCP))                                  # a state the relay never serves, and the menu never leaves
        r.request(call(20))
        self.assertEqual(r.step(), 0)
        r.do('advance 4000'); self.assertEqual(r.step(), 0)
        self.assertFalse((r.d / 'response').exists())
        r.do('advance 1500'); self.assertEqual(r.step(), 2)
        e = r.response(); self.assertEqual(e['id'], 20); self.assertEqual(e['error']['code'], -32002)
        self.assertIn('WRITING', e['error']['message'])
        self.assertEqual(r.step(), 0)                                        # answered once, not again
        r.do('menu %d %d' % (EMPTY, MCP)); self.assertEqual(r.step(), 0)    # and the box freeing later does not resurrect the answered request

    def test_busy_box_that_keeps_changing_is_not_an_error(self):
        r = self.rig()
        r.request(call(21))
        for i in range(8):                                                   # the menu's file traffic: state flips, so the clock restarts
            r.do('menu %d %d' % ((WRITING, READING)[i % 2], MCP)); r.do('advance 1500'); self.assertEqual(r.step(), 0)
        self.assertFalse((r.d / 'response').exists())
        r.do('menu %d %d' % (EMPTY, MCP)); self.assertEqual(r.step(), 1)    # box frees: the request is delivered after all

    def test_reset_drops_a_stale_text_frame_and_keeps_a_file_request(self):
        r = self.rig()
        for st in (PENDING, HANDLING, DONE):
            r.do('set %d %d' % (st, MCP)); self.assertEqual(int(r.do('reset')), 1); self.assertEqual(r.box(), (EMPTY, MCP, 0))
        r.do('set %d %d' % (PENDING, FS_REQ)); self.assertEqual(int(r.do('reset')), 0); self.assertEqual(r.box(), (PENDING, FS_REQ, 0))
        r.do('set %d %d' % (DONE, FS_RESP)); self.assertEqual(int(r.do('reset')), 0); self.assertEqual(r.box(), (DONE, FS_RESP, 0))
        r.do('set %d %d' % (EMPTY, MCP)); self.assertEqual(int(r.do('reset')), 0)

    def test_reset_finishes_an_unfinished_file_reply_as_an_error(self):
        r = self.rig()
        r.do('set %d %d' % (PENDING, FS_RESP))                               # the dead loader wrote kind first, never state
        self.assertEqual(int(r.do('reset')), 1)
        self.assertEqual(r.box()[:2], (DONE, FS_RESP))                       # the menu's file client now gets a (failed) answer

    def test_reset_repairs_an_invalid_kind(self):
        r = self.rig()
        r.do('set %d %d' % (HANDLING, 77)); self.assertEqual(int(r.do('reset')), 1); self.assertEqual(r.box(), (EMPTY, MCP, 0))

    def test_reset_clears_the_relays_own_state(self):
        r = self.rig()
        r.request(call(30)); r.step(); self.assertEqual(r.box()[2], 1)
        r.do('set %d %d' % (EMPTY, MCP)); r.do('reset'); self.assertEqual(r.box()[2], 0)

    def test_abort_answers_a_waiting_client(self):
        r = self.rig()
        self.assertEqual(int(r.do('abort nothing in flight')), 0)
        r.request(call(40)); r.step()
        self.assertEqual(int(r.do('abort the game closed')), 2)
        e = r.response(); self.assertEqual(e['id'], 40); self.assertIn('the game closed', e['error']['message'])
        self.assertEqual(r.box()[2], 0)

    def test_error_text_cannot_break_the_json(self):
        r = self.rig()
        r.do('why a "quoted" back\\slash tab\there')
        r.request(call(50)); r.step(); r.do('advance 6000'); r.step()
        self.assertIn("'quoted'", r.response()['error']['message'])         # parses at all, and the quotes were defused

    def test_missing_mailbox_and_unreadable_box(self):
        r = self.rig()
        r.do('badmagic'); self.assertEqual(r.step(), -2); self.assertEqual(int(r.do('reset')), -2)   # a menu without mailbox
        r.do('goodmagic'); r.do('gone'); self.assertEqual(r.step(), -1); self.assertEqual(int(r.do('reset')), -1)   # game memory unreachable
        r.do('back'); self.assertEqual(r.step(), 0)
    def test_waiting_client_survives_a_short_memory_glitch(self):
        r = self.rig()
        r.request(call(60)); r.step()
        r.do('gone'); self.assertEqual(r.step(), -1)                         # the caller decides what -1 means; the relay state is untouched
        r.do('back'); self.assertEqual(r.box(), (PENDING, MCP, 1))
        r.do('reply {"jsonrpc":"2.0","id":60,"result":{}}'); self.assertEqual(r.step(), 2)
if __name__ == '__main__':
    unittest.main()
