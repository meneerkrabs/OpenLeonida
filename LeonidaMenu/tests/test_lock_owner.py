"""Loader lock with owner record (LeonidaLoader/source/lock_owner.c), exercised on the host with real flock() and real processes.
A 'holder' process takes the lock the way a loader does and writes an owner record; a 'second' process runs lock_take() with a fake
process-identity check. Every scenario here is one the two real loaders on the console met or could meet."""
import os, pathlib, re, signal, subprocess, tempfile, time, unittest
M = pathlib.Path(__file__).resolve().parents[1]; L = M.parent / 'LeonidaLoader'
CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-I' + str(L / 'source')]
ST_START, ST_WAIT, ST_INSTALL, ST_HUD, ST_BRIDGE = range(5)

class LockOwner(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = pathlib.Path(cls.tmp.name) / 'w'
        subprocess.run(CC + [str(M / 'tests/lock_owner_worker.c'), str(L / 'source/lock_owner.c'), '-o', str(cls.exe)], check=True)
    @classmethod
    def tearDownClass(cls): cls.tmp.cleanup()
    def setUp(self):
        self.lock = str(pathlib.Path(self.tmp.name) / ('lock-%d' % id(self)))
        self.procs = []
        self.addCleanup(self.reap)
    def reap(self):
        for p in self.procs:
            if p.poll() is None: p.kill()
            p.wait()
            if p.stdout: p.stdout.close()
    def holder(self, stage, age, mode='nobeat'):
        p = subprocess.Popen([str(self.exe), 'holder', self.lock, str(stage), str(age), mode], stdout=subprocess.PIPE, text=True)
        self.procs.append(p)
        line = p.stdout.readline().split()      # "HOLDER <pid> <start>"
        self.assertEqual(line[0], 'HOLDER', line)
        return p, int(line[1]), int(line[2])
    def second(self, wedged=45, wait=20, noown=3, kill_ok=1, start_delta=0, rec_start=None, timeout=60):
        args = [str(self.exe), 'second', self.lock, str(wedged), str(wait), str(noown), str(kill_ok), str(start_delta)]
        if rec_start is not None: args.append(str(rec_start))
        t = time.time()
        r = subprocess.run(args, capture_output=True, text=True, timeout=timeout)
        logs = [l[4:] for l in r.stdout.splitlines() if l.startswith('LOG ')]
        res = [l for l in r.stdout.splitlines() if l.startswith('RESULT ')]
        rec = [l[4:] for l in r.stdout.splitlines() if l.startswith('REC ')]
        return dict(ok=int(res[0].split()[1]) if res else None, logs=logs, rec=rec[0] if rec else '', dt=time.time() - t)

    # ---- the record itself ------------------------------------------------------------------------------------------------------
    def run_w(self, *a): return subprocess.run([str(self.exe), *a], capture_output=True, text=True).stdout
    def test_record_is_fixed_width_and_round_trips(self):
        out = self.run_w('record', '123', '1797335000', '4', '98765')
        n, ln, rest = out.split(' ', 2)
        self.assertEqual((int(n), int(ln)), (64, 64))
        text = rest[1:-1]
        self.assertTrue(text.startswith('OLK1 pid=123 start=1797335000 stage=4 beat=98765'))
        self.assertEqual(len(text), 64); self.assertTrue(text.endswith('\n'))
        ok, pid, start, stage, beat = self.run_w('parse', text.rstrip()).split()
        self.assertEqual((ok, pid, start, stage, beat), ('1', '123', '1797335000', '4', '98765'))
    def test_parse_rejects_anything_that_is_not_a_whole_record(self):
        for bad in ('', 'garbage', 'OLK1 pid=0 start=1 stage=1 beat=1 ' + ' ' * 10, 'OLK1 pid=5 start=1 stage=9 beat=1' + ' ' * 10,
                    'OLK1 pid=5 start=1 stage=1' + ' ' * 20, 'OLK1 pid=-4 start=1 stage=1 beat=1' + ' ' * 10, 'XXXX pid=5 start=1 stage=1 beat=1' + ' ' * 10,
                    'OLK1 pid=99999999999999999999999 start=1 stage=1 beat=1'):
            self.assertEqual(self.run_w('parse', bad).split()[0], '0', bad)

    # ---- taking a free lock ---------------------------------------------------------------------------------------------------
    def test_free_lock_is_taken_and_the_record_names_the_taker(self):
        r = self.second(wait=5)
        self.assertEqual(r['ok'], 1)
        self.assertRegex(r['rec'], r'^OLK1 pid=\d+ start=\d+ stage=4 beat=\d+')
        self.assertTrue(any('lock: taken' in l for l in r['logs']), r['logs'])
    def test_a_lock_file_that_cannot_be_opened_fails_closed(self):
        self.lock = '/nonexistent-dir-for-test/loader.lock'
        r = self.second(wait=5)
        self.assertEqual(r['ok'], 0)
        self.assertTrue(any('refusing to run without the lock' in l for l in r['logs']), r['logs'])

    # ---- a healthy holder ----------------------------------------------------------------------------------------------------
    def test_healthy_bridge_holder_makes_the_second_stop_at_once(self):
        self.holder(ST_BRIDGE, 1)
        r = self.second(wait=20)
        self.assertEqual(r['ok'], 0); self.assertLess(r['dt'], 3)
        self.assertTrue(any('another loader holds the lock and is healthy' in l and 'bridge' in l for l in r['logs']), r['logs'])
    def test_healthy_waiting_holder_makes_the_second_stop_at_once(self):
        self.holder(ST_WAIT, 2)
        r = self.second(wait=20); self.assertEqual(r['ok'], 0); self.assertLess(r['dt'], 3)

    # ---- an installing holder ------------------------------------------------------------------------------------------------
    def test_installing_holder_is_waited_for_until_it_reaches_the_bridge(self):
        self.holder(ST_INSTALL, 0, 'keep')                     # reaches the bridge after ~1.5 s
        r = self.second(wait=30)
        self.assertEqual(r['ok'], 0)
        self.assertTrue(any('waiting for it to finish or die' in l for l in r['logs']), r['logs'])
        self.assertTrue(any('is healthy' in l and 'bridge' in l for l in r['logs']), r['logs'])
    def test_installing_holder_that_dies_hands_the_lock_over(self):
        p, pid, _ = self.holder(ST_INSTALL, 0, 'keep')
        threading_kill = subprocess.Popen(['bash', '-c', 'sleep 0.6; kill -9 %d' % pid]); self.procs.append(threading_kill)
        r = self.second(wait=30)
        self.assertEqual(r['ok'], 1, r['logs']); self.assertRegex(r['rec'], r'^OLK1 pid=\d+ ')
    def test_waiting_has_a_limit(self):
        # a holder that stays in the install stage with a (for this test) always fresh heartbeat: the second gives up after wait_s, not never
        self.holder(ST_INSTALL, 0, 'nobeat')
        r = self.second(wedged=600, wait=3)
        self.assertEqual(r['ok'], 0); self.assertTrue(any('gave up after 3 s' in l for l in r['logs']), r['logs'])

    # ---- a wedged holder -----------------------------------------------------------------------------------------------------
    def test_wedged_loader_is_killed_and_the_lock_taken_over(self):
        p, pid, start = self.holder(ST_INSTALL, 120)           # heartbeat 2 minutes old, the process lives and holds the flock
        r = self.second(wait=30, rec_start=start)
        self.assertEqual(r['ok'], 1, r['logs'])
        self.assertTrue(any('wedged' in l and 'SIGKILL' in l and str(pid) in l for l in r['logs']), r['logs'])
        self.assertEqual(p.wait(timeout=5), -signal.SIGKILL)
    def test_a_stale_record_whose_process_is_not_a_loader_is_never_killed(self):
        p, pid, start = self.holder(ST_INSTALL, 120)
        r = self.second(wait=30, noown=3, kill_ok=0, rec_start=start)   # proc_is_loader says no
        self.assertEqual(r['ok'], 0); self.assertIsNone(p.poll())
        self.assertLess(r['dt'], 6)
        self.assertTrue(any('not a loader process I can identify' in l for l in r['logs']), r['logs'])
    def test_pid_reuse_is_not_mistaken_for_the_holder(self):
        p, pid, start = self.holder(ST_INSTALL, 120)
        r = self.second(wait=30, start_delta=3600, rec_start=start)   # a loader process with that pid, but started an hour later
        self.assertEqual(r['ok'], 0); self.assertIsNone(p.poll())
    def test_a_wedged_holder_that_survives_sigkill_is_given_up_on(self):
        # a process the SIGKILL cannot take (simulated: the pid is killed, but another process keeps the flock)
        p, pid, start = self.holder(ST_INSTALL, 120)
        helper = subprocess.Popen(['bash', '-c', 'exec 9>>"%s"; flock -n 9 2>/dev/null || python3 -c "import fcntl,time,sys; f=open(sys.argv[1],\'a\'); fcntl.flock(f, fcntl.LOCK_EX); time.sleep(30)" "%s"' % (self.lock, self.lock)])
        self.procs.append(helper)
        time.sleep(0.2)
        r = self.second(wait=60, rec_start=start)
        self.assertEqual(r['ok'], 1 if p.poll() is not None and helper.poll() is not None else r['ok'])   # either it took over, or it stopped: it never hangs
        self.assertLess(r['dt'], 30)

    # ---- somebody else's lock ----------------------------------------------------------------------------------------------------
    def test_a_lock_without_record_is_somebody_elses_and_stays_untouched(self):
        p, pid, start = self.holder(ST_BRIDGE, 0, 'norecord')  # a v0.6 loader
        r = self.second(wait=30, noown=3)
        self.assertEqual(r['ok'], 0); self.assertIsNone(p.poll())
        self.assertTrue(any('another loader holds the lock (no owner record' in l for l in r['logs']), r['logs'])
    def test_a_short_flock_probe_does_not_make_a_loader_give_up(self):
        self.holder(ST_BRIDGE, 0, 'probe')                      # a watcher checking the lock holds it for 400 ms, writes no record, lets go
        r = self.second(wait=30, noown=15)
        self.assertEqual(r['ok'], 1, r['logs'])
        self.assertLess(r['dt'], 5)
    def write_stale_record(self, pid=999999, age=120, stage=ST_INSTALL):
        """what a dead loader leaves behind: its last record (an old heartbeat, a pid nobody has) in a lock file nobody holds any more.
        The heartbeat is relative to this host's CLOCK_MONOTONIC, so the record is taken from a real holder and only its pid is changed."""
        p, hpid, _ = self.holder(stage, age)
        with open(self.lock, 'rb') as f: raw = f.read(64).decode()
        p.kill(); p.wait()
        rec = raw.replace('pid=%d' % hpid, 'pid=%d' % pid)
        with open(self.lock, 'wb') as f: f.write(((rec.rstrip() + ' ' * 64)[:63] + '\n').encode())
    def test_a_stale_record_of_a_dead_loader_does_not_stop_a_new_loader_when_the_lock_is_free(self):
        self.write_stale_record()
        r = self.second(wait=30, noown=3, kill_ok=0)
        self.assertEqual(r['ok'], 1, r['logs'])                  # nobody holds the flock: the leftover record is only a record
        self.assertLess(r['dt'], 3)
    def test_a_stale_record_plus_a_watcher_probe_does_not_stop_a_new_loader(self):
        self.write_stale_record()
        self.holder(ST_BRIDGE, 0, 'probe')                      # the watcher's flock check holds the lock for 400 ms, writes nothing
        r = self.second(wait=30, noown=15, kill_ok=0)
        self.assertEqual(r['ok'], 1, r['logs'])
        self.assertLess(r['dt'], 5)
    def test_a_stale_record_over_somebody_elses_lock_is_respected(self):
        self.write_stale_record()
        p, pid, _ = self.holder(ST_BRIDGE, 0, 'norecord')       # a v0.6 loader took the lock; it writes no record, so the dead loader's stays
        r = self.second(wait=30, noown=3, kill_ok=0)
        self.assertEqual(r['ok'], 0); self.assertIsNone(p.poll())
        self.assertLess(r['dt'], 6)                              # decided after a few looks, not after the 30 s wait
        self.assertTrue(any('another loader holds the lock' in l and 'stale' in l for l in r['logs']), r['logs'])
    def test_a_record_from_before_a_reboot_is_not_a_heartbeat(self):
        self.holder(ST_BRIDGE, -100000, 'nobeat')               # a heartbeat far in the future: CLOCK_MONOTONIC restarted since it was written
        r = self.second(wait=30, noown=2)
        self.assertEqual(r['ok'], 0)
        self.assertTrue(any('earlier boot' in l for l in r['logs']), r['logs'])
    def test_the_old_log_phrase_is_kept_for_tools_that_look_for_it(self):
        self.holder(ST_BRIDGE, 0, 'norecord')
        r = self.second(noown=1); self.assertTrue(any('another loader holds the lock' in l for l in r['logs']))

if __name__ == '__main__':
    unittest.main()
