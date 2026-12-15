"""Tick watchdog (LeonidaLoader/source/tick_watch.c) and pad-hook bookkeeping (LeonidaMenu/src/pad_watch.h).
The scenarios are the three suspects of the dead-tick analysis: (a) the game put its pad/acquire slot back, (b) the pad handle latch
points at a handle that is not polled any more, (c) pad frames pass but the tick does not complete. Both units are exercised through a
host worker that speaks one line per command."""
import pathlib, subprocess, tempfile, unittest
M = pathlib.Path(__file__).resolve().parents[1]; L = M.parent / 'LeonidaLoader'
CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I' + str(M / 'src'), '-I' + str(L / 'source')]
UNKNOWN, OK, SLOT, SILENT, GATE, STUCK, FEW, NOREAD, BLIND = range(9)
NONE, FIX_SLOTS, RELATCH, FORCE = 0, 1, 2, 4

class Worker:
    def __init__(self, exe):
        self.w = subprocess.Popen([str(exe)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def do(self, c):
        assert self.w.stdin is not None and self.w.stdout is not None
        self.w.stdin.write(c + '\n'); self.w.stdin.flush(); return self.w.stdout.readline().rstrip('\n')
    def close(self):
        self.w.kill(); self.w.wait()
        for f in (self.w.stdin, self.w.stdout):
            if f: f.close()

def build(tmp, worker, *sources):
    exe = pathlib.Path(tmp) / worker.replace('.c', '')
    subprocess.run(CC + [str(M / 'tests' / worker), *map(str, sources), '-o', str(exe)], check=True)
    return exe

class TickWatch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name, 'tick_watch_worker.c', L / 'source/tick_watch.c')
    @classmethod
    def tearDownClass(cls): cls.tmp.cleanup()
    def setUp(self):
        self.w = Worker(self.exe); self.addCleanup(self.w.close)
    def s(self, ticks, passed, calls, slots=1, read=1, watch=1):
        v, act, ch, st, fo, fx, rl = map(int, self.w.do('s %d %d %d %d %d %d' % (read, watch, ticks, passed, calls, slots)).split())
        return dict(v=v, act=act, changed=ch, stalled=st, forced=fo, fixed=fx, relatched=rl)
    def run_secs(self, n, ticks, passed, calls, **kw):
        """n seconds with constant counters; returns the list of per-second results"""
        return [self.s(ticks, passed, calls, **kw) for _ in range(n)]

    def test_running_tick_is_ok_and_quiet(self):
        self.s(10, 100, 100)                                   # first sample: nothing to compare with
        for i in range(1, 12):
            r = self.s(10 + i, 100 + 6 * i, 100 + 6 * i)
            self.assertEqual((r['v'], r['act']), (OK, NONE))
        self.assertEqual(r['forced'] + r['fixed'] + r['relatched'], 0)

    def test_a_game_reset_the_slot_is_written_back_and_the_tick_returns(self):
        self.s(5, 50, 50)
        rs = self.run_secs(3, 5, 50, 50, slots=0)               # 1 s, 2 s, 3 s without a tick, slots wrong
        self.assertEqual([r['act'] for r in rs], [NONE, NONE, FIX_SLOTS])
        self.assertEqual((rs[-1]['v'], rs[-1]['changed']), (SLOT, 1))
        rs = self.run_secs(5, 5, 50, 50, slots=0)               # still wrong: tried again after 5 s, not every second
        self.assertEqual([bool(r['act'] & FIX_SLOTS) for r in rs], [False, False, False, False, True])
        r = self.s(6, 56, 56, slots=1); self.assertEqual((r['v'], r['changed']), (OK, 1))

    def test_wrong_acquire_slot_is_repaired_even_while_the_tick_runs(self):
        self.s(5, 50, 50)
        acts = [self.s(5 + i, 50 + 6 * i, 50 + 6 * i, slots=0)['act'] for i in range(1, 8)]   # pad slot fine (ticks run), acquire slot reset
        self.assertTrue(any(a & FIX_SLOTS for a in acts))

    def test_b_gate_blocks_relatch_and_force(self):
        self.s(5, 50, 50)
        rs = [self.s(5, 50, 50 + 6 * (i + 1)) for i in range(7)]   # pad_hook is called (calls rise), passed stands still
        self.assertEqual([r['v'] for r in rs[:2]], [UNKNOWN, UNKNOWN])
        self.assertEqual((rs[2]['v'], rs[2]['act'], rs[2]['changed']), (GATE, RELATCH | FORCE, 1))
        self.assertEqual([r['act'] for r in rs[3:]], [NONE, NONE, FORCE, NONE])     # a forced tick every 3 s, the relatch only once
        self.assertEqual(rs[-1]['relatched'], 1)

    def test_a_forced_tick_does_not_clear_a_standing_fault(self):
        self.s(5, 50, 50)
        for i in range(3): self.s(5, 50, 50 + 6 * (i + 1))      # GATE, forced
        r = self.s(6, 50, 80)                                    # the forced tick completed: worked around, the gate is still shut
        self.assertEqual(r['v'], GATE)
        r = self.s(6, 50, 86); self.assertEqual(r['v'], GATE)

    def test_the_gate_fault_clears_after_ticks_of_their_own(self):
        self.s(5, 50, 50)
        for i in range(3): self.s(5, 50, 50 + 60 * (i + 1))     # GATE, forced
        r = self.s(6, 50, 290); self.assertEqual(r['v'], GATE)   # the forced tick
        r = self.s(7, 110, 350); self.assertEqual(r['v'], GATE)  # the gate opened (passed rises), first tick of its own: not yet
        r = self.s(8, 170, 410); self.assertEqual((r['v'], r['changed']), (OK, 1))

    def test_c_tick_hangs_is_forced_not_relatched(self):
        self.s(5, 50, 50)
        rs = [self.s(5, 50 + 60 * (i + 1), 50 + 60 * (i + 1)) for i in range(6)]   # 60 frames per second pass the gate, no tick completes
        self.assertEqual([r['v'] for r in rs[:2]], [UNKNOWN, UNKNOWN])
        self.assertEqual((rs[2]['v'], rs[2]['act']), (STUCK, FORCE))
        self.assertEqual([r['act'] for r in rs[3:]], [NONE, NONE, FORCE])
        self.assertEqual(rs[-1]['relatched'], 0)

    def test_a_coarse_divider_is_slow_not_stuck(self):
        self.w.do('d 300')                                      # one tick per 300 pad frames = once per 5 s at 60 frames per second
        self.s(5, 50, 50)
        rs = [self.s(5, 50 + 60 * (i + 1), 50 + 60 * (i + 1)) for i in range(4)]
        self.assertEqual(rs[2]['v'], FEW)                        # 180 frames since the last tick: fewer than two dividers: not a fault
        self.assertEqual(rs[2]['act'], FORCE)                    # but a tick is forced so the RPC does not wait 5 s

    def test_pad_silent_is_reported_without_action(self):
        self.s(5, 50, 50)
        rs = self.run_secs(5, 5, 50, 50)
        self.assertEqual((rs[2]['v'], rs[2]['act'], rs[2]['changed']), (SILENT, NONE, 1))
        self.assertEqual([r['changed'] for r in rs[3:]], [0, 0])   # logged on change only
        self.assertEqual(sum(r['act'] for r in rs), 0)

    def test_the_verdict_clears_when_ticks_resume(self):
        self.s(5, 50, 50)
        self.run_secs(4, 5, 50, 50)
        r = self.s(6, 51, 51); self.assertEqual((r['v'], r['changed']), (OK, 1))

    def test_unreadable_page_judges_nothing(self):
        r = self.s(0, 0, 0, read=0); self.assertEqual(r['v'], NOREAD)
        self.s(5, 50, 50); self.s(6, 56, 56)                     # readable again: normal service
        for _ in range(5): r = self.s(0, 0, 0, read=0)           # an unreadable page does not count as a stall and does not erase OK
        self.assertEqual((r['v'], r['act']), (OK, NONE))

    def test_menu_without_watchdog_block_is_blind_not_stalled(self):
        for _ in range(8):
            r = self.s(0, 0, 0, watch=0)
            self.assertEqual((r['v'], r['act']), (BLIND, NONE))
        self.assertEqual(r['forced'] + r['fixed'] + r['relatched'], 0)

    def test_a_steady_ten_hertz_tick_is_never_called_slow_or_stalled(self):
        self.s(0, 0, 0)
        for sec in range(1, 40):
            r = self.s(sec * 10, sec * 100, sec * 100)
            self.assertEqual((r['v'], r['act']), (OK, NONE), sec)

    def test_a_long_run_with_one_hiccup_costs_one_verdict_change_each_way(self):
        self.s(0, 0, 0)
        changes = 0
        for sec in range(1, 60):
            ticks = sec * 10 if not 20 <= sec < 25 else 200       # five seconds without a tick, frames and calls keep going
            r = self.s(ticks if sec < 25 else (sec - 5) * 10, sec * 100, sec * 100)
            changes += r['changed']
        self.assertLessEqual(changes, 3)                         # OK -> STUCK -> OK (plus the first UNKNOWN -> OK)

class PadWatch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name, 'pad_watch_worker.c')
    @classmethod
    def tearDownClass(cls): cls.tmp.cleanup()
    def setUp(self):
        self.w = Worker(self.exe); self.addCleanup(self.w.close)
    def call(self, h):
        r = self.w.do('call %d' % h); f, l = map(int, r.split()); return f, l
    def word(self, off, val=None): return int(self.w.do('word %x' % off if val is None else 'word %x %d' % (off, val)))
    def state(self): return dict(zip(('calls', 'passed', 'foreign', 'relatch', 'latched'), map(int, self.w.do('state').split())))

    def test_first_handle_latches_and_counts_everything(self):
        self.assertEqual(self.call(7), (0, 7))
        for _ in range(4): self.call(7)
        self.call(9)                                             # a foreign handle: counted as a call, not latched
        st = self.state(); self.assertEqual((st['calls'], st['latched'], st['foreign']), (6, 7, 1))
        self.assertEqual(self.word(0x14c), 6); self.assertEqual(self.word(0x150), 7); self.assertEqual(self.word(0x158), 9)

    def test_passed_counts_gate_passes_only(self):
        self.call(7); self.w.do('passed'); self.w.do('passed'); self.call(9)
        self.assertEqual(self.word(0x144), 2); self.assertEqual(self.state()['passed'], 2)

    def test_stale_latch_follows_the_handle_that_is_polled(self):
        self.call(7)
        for i in range(239):
            self.call(9); self.assertEqual(self.state()['latched'], 7, i)
        self.call(9)                                             # the 240th foreign call in a row
        st = self.state(); self.assertEqual((st['latched'], st['relatch'], st['foreign']), (9, 1, 0))
        self.assertEqual(self.word(0x150), 9); self.assertEqual(self.word(0x154), 1)

    def test_a_call_of_the_latched_handle_resets_the_stale_count(self):
        self.call(7)
        for _ in range(200): self.call(9)
        self.call(7)                                             # the latched handle is alive after all
        for _ in range(200): self.call(9)
        self.assertEqual(self.state()['latched'], 7); self.assertEqual(self.state()['relatch'], 0)

    def test_two_handles_alternating_never_relatch(self):
        self.call(7)
        for _ in range(1000): self.call(7); self.call(9)
        self.assertEqual(self.state()['relatch'], 0); self.assertEqual(self.state()['latched'], 7)

    def test_loader_relatch_request_drops_the_latch_at_once(self):
        self.call(7); self.call(7)
        self.word(0x15c, 1)                                      # the loader's watchdog asked
        self.assertEqual(self.call(9), (0, 9))
        st = self.state(); self.assertEqual((st['latched'], st['relatch']), (9, 1))
        self.assertEqual(self.word(0x15c), 0)                    # the request is consumed

    def test_loader_force_request_is_one_shot(self):
        self.call(7)
        self.word(0x148, 1)
        self.assertEqual(self.call(7)[0], 1); self.assertEqual(self.word(0x148), 0)
        self.assertEqual(self.call(7)[0], 0)

    def test_force_reaches_a_blocked_gate(self):
        self.call(7); self.word(0x148, 1)
        f, l = self.call(9)                                      # a handle that does not pass the gate still reports the request
        self.assertEqual((f, l), (1, 7))

    def test_without_a_control_block_nothing_is_written_and_nothing_breaks(self):
        self.w.do('noctl')
        self.assertEqual(self.call(7), (0, 7)); self.assertEqual(self.call(9), (0, 7))
        self.assertEqual(self.state()['calls'], 2); self.assertEqual(self.word(0x14c), 0)

if __name__ == '__main__':
    unittest.main()
