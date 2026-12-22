import json, os, pathlib, subprocess, tempfile, unittest
M = pathlib.Path(__file__).resolve().parents[1]; S = M / 'src'
# The generated row tables carry ELF section names; on the host the attribute is dropped, the rows are the same.
CC = ['cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-D__attribute__(x)=', '-I' + str(S)]

class Settings(unittest.TestCase):
    def setUp(self):
        for f in ('src/settings.c', 'src/settings.h', 'src/settings_hotkeys_menu.c', 'src/tables/menu_settings.c', 'src/tables/menu_settings_hotkeys.c', 'tests/settings_worker.c', 'tests/fs_client_stub.c'):
            self.assertTrue((M / f).exists(), 'missing ' + f)
        self.t = tempfile.TemporaryDirectory(); self.addCleanup(self.t.cleanup)
        d = pathlib.Path(self.t.name); exe = d / 'worker'
        subprocess.run(CC + [str(M / 'tests/settings_worker.c'), str(M / 'tests/fs_client_stub.c'), str(M / 'tests/fx_host_stub.c'),
                             *[str(S / f) for f in ('settings.c', 'settings_hotkeys_menu.c', 'globals.c', 'menu_lifecycle.c', 'tables/menu_settings.c', 'tables/menu_settings_hotkeys.c', 'tables/menu_pages.c', 'tables/menu_tp_move.c', 'tables/menu_fun.c', 'fun_menu.c', 'tables/menu_spooner.c', 'spooner_menu.c', 'tables/menu_consumables.c', 'consumables_menu.c', 'tables/menu_weapon.c', 'weapon_menu.c', 'tables/menu_bodyguard.c', 'bodyguard_menu.c', 'tables/menu_self.c', 'self_menu.c', 'tables/menu_world_rest.c', 'world_rest_menu.c', 'world_rest_effects.c', 'tables/menu_patches.c', 'patches_menu.c', 'patches_effects.c', 'mission_replay.c', 'tables/mission_replay_data.c')],
                             *[str(S / f) for f in ('tables/menu_teleport_rest.c', 'teleport_rest_menu.c', 'teleport_rest_effects.c', 'spooner_more.c', 'tables/decoded.c')], *[str(M / 'tests/fx_write_stub.c')],
                             '-o', str(exe)], check=True)
        self.d = d; self.root = d / 'root'; self.root.mkdir(); self.cfg = self.root / 'data/openleonida/config.json'
        self.w = None; self.start()
        self.n = int(self.do('count').split()[1]); self.keys = self.do('keys').split(' ', 1)[1].split('|')

    def start(self):
        if self.w and self.w.poll() is None: self.stop()
        self.w = subprocess.Popen([str(self.d / 'worker')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                                  env={**os.environ, 'OL_FS_ROOT': str(self.root)})
        self.addCleanup(self.stop)

    def stop(self):
        for f in (self.w.stdin, self.w.stdout):
            try: f.close()
            except OSError: pass
        if self.w.poll() is None: self.w.kill()
        self.w.wait()

    def do(self, c):
        self.w.stdin.write(c + '\n'); self.w.stdin.flush()
        r = self.w.stdout.readline().rstrip('\n'); self.assertTrue(r, 'worker stopped on ' + c); return r

    def values(self): return [int(x) for x in self.do('values').split()[1:]]
    def status(self): return self.do('status').split(' ', 1)[1]
    def index(self, label): return self.keys.index(label)
    def saved(self):
        return json.loads(self.cfg.read_text())

    # ---- the real menu tables ---------------------------------------------------------------------------------------------
    def test_settings_come_from_the_real_tables(self):
        self.assertGreaterEqual(self.n, 40)                                                   # every toggle, slider and list of the menu
        self.assertEqual(len(set(self.keys)), len(self.keys), 'two rows share a label: one would overwrite the other')
        for label in ('Load on start', 'Auto teleport to waypoint', 'NPC ESP', 'Hour', 'Water look', 'Forward distance (m)'):
            self.assertIn(label, self.keys)
        self.assertEqual(self.do('wiring'), 'wiring 1 46 Settings Menu settings 11 rows 0:200 0:201 2:- 3:- 3:- 4:- 3:- 3:- 2:- 0:208 5:-')

    def test_actions_and_tick_are_wired_into_the_menu(self):
        pad = (S / 'pad.c').read_text()
        self.assertRegex(pad, r'case 200:\s*settings_save\(\);\s*return;')
        self.assertRegex(pad, r'case 201:\s*settings_load\(\);\s*return;')
        reset_action = pad.partition('case 208:')[2].partition('return;')[0]
        self.assertIn('g_menuAnchor = OL_LAYOUT_ANCHOR_RIGHT;', reset_action)
        self.assertIn('#include "settings.h"', pad)
        tick = (S / 'teleport.c').read_text()
        self.assertIn('\tsettings_tick();\n\tteleport_request();', tick)
        self.assertIn('#include "settings.h"', tick)

    def test_save_writes_the_expected_json(self):
        self.assertEqual(self.status(), 'Nothing saved yet')
        before = self.values()
        self.assertEqual(self.do('save'), 'save 1')
        self.assertEqual(self.status(), 'Saved (%d settings)' % self.n)
        self.assertEqual(self.do('last'), 'last ok 1 error -')
        expected = json.dumps(dict(zip(self.keys, before)), separators=(',', ':'))       # flat object, ints, row order
        self.assertEqual(self.cfg.read_text(), expected)
        self.assertEqual(self.do('json'), 'json ' + expected)

    def test_anchor_choices_and_save_load(self):
        self.assertIn('Anchor', self.keys)
        i = self.index('Anchor')
        self.assertEqual(self.do('choices %d' % i), 'choices Right Centre Left')
        self.assertEqual(self.values()[i], 0)
        for choice in (1, 2):
            with self.subTest(choice=choice):
                self.do('set %d %d' % (i, choice))
                self.assertEqual(self.do('save'), 'save 1')
                self.assertEqual(self.saved()['Anchor'], choice)
                self.start()
                self.assertEqual(self.values()[i], 0)
                self.assertEqual(self.do('load'), 'load 1')
                self.assertEqual(self.values()[i], choice)

    def test_anchor_load_clamps_invalid_choices_and_accepts_older_files(self):
        i = self.index('Anchor')
        self.cfg.parent.mkdir(parents=True)
        self.cfg.write_text('{"Load on start":1}')
        self.do('tick'); self.do('tick')
        self.assertEqual(self.values()[i], 0)
        for raw, expected in ((-1, 0), (3, 2)):
            with self.subTest(raw=raw):
                self.cfg.write_text(json.dumps({'Anchor': raw}))
                self.assertEqual(self.do('load'), 'load 1')
                self.assertEqual(self.values()[i], expected)

    def test_scrollbar_visibility_round_trip(self):
        i = self.index('Scrollbar')
        self.assertEqual(self.values()[i], 1)
        self.do('set %d 0' % i)
        self.assertEqual(self.do('save'), 'save 1')
        self.assertEqual(self.saved()['Scrollbar'], 0)
        self.start()
        self.assertEqual(self.values()[i], 1)
        self.assertEqual(self.do('load'), 'load 1')
        self.assertEqual(self.values()[i], 0)

    def test_branding_rows_are_gone(self):
        # "Footer" is the Settings > Layout request for a footer bar (stored, no renderer hook yet); the
        # branding footer text itself stays out of the tables.
        self.assertIn('Footer', self.keys)
        self.assertFalse(any('AlexZero' in k for k in self.keys))

    def test_save_replaces_an_older_file(self):
        self.do('save'); text = self.cfg.read_text()
        i = self.index('Hour'); self.do('set %d 7' % i)
        self.do('save')
        self.assertEqual(self.saved()['Hour'], 7); self.assertNotEqual(self.cfg.read_text(), text)
        self.assertEqual(self.do('load'), 'load 1'); self.assertEqual(self.values()[i], 7)

    def test_load_restores_changed_values_exactly(self):
        self.do('save'); before = self.values()
        for k in ('Hour', 'NPC ESP', 'Water look', 'Line thickness (px)', 'Signed slider', 'Teleport up altitude (m)', 'Load on start'):
            row = self.keys.index(k); lo, hi = [int(x) for x in self.do('range %d' % row).split()[1:3]]
            self.do('set %d %d' % (row, lo if before[row] != lo else hi))
        self.assertNotEqual(self.values(), before)
        self.assertEqual(self.do('load'), 'load 1')
        self.assertEqual(self.status(), 'Loaded (%d settings)' % self.n)
        self.assertEqual(self.values(), before)

    def test_out_of_range_values_are_clamped_and_unknown_keys_ignored(self):
        self.do('save'); data = self.saved()
        data['Line thickness (px)'] = 999; data['Signed slider'] = -999; data['Hour'] = 77; data['List'] = 50   # sliders 1..6, -10..10, 0..23; list 0..3
        data['NPC ESP'] = 7; data['Totally unknown'] = 5                                                       # toggle min == max == 0: kept as is
        self.cfg.write_text(json.dumps(data))
        self.assertEqual(self.do('load'), 'load 1')
        self.assertEqual(self.status(), 'Loaded (%d settings)' % self.n)
        v = self.values()
        self.assertEqual((v[self.index('Line thickness (px)')], v[self.index('Signed slider')], v[self.index('Hour')], v[self.index('List')]), (6, -10, 23, 3))
        self.assertEqual(v[self.index('NPC ESP')], 7)
        self.assertNotIn('Totally unknown', self.keys)

    def test_missing_file(self):
        before = self.values()
        self.assertEqual(self.do('load'), 'load 1')
        self.assertEqual(self.do('last'), 'last ok 0 error open')
        self.assertEqual(self.status(), 'Nothing saved yet')
        self.assertEqual(self.values(), before); self.assertFalse(self.cfg.exists())

    def test_malformed_file_changes_nothing(self):
        self.do('save'); before = self.values()
        for text in ('{"Hour": 5, "Minute": ', '[1,2]', '{"Hour": "x"}', '{"Hour": 5} trailing', ''):
            self.cfg.write_text(text)
            self.assertEqual(self.do('load'), 'load 1'); self.assertEqual(self.status(), 'Load failed: malformed', text)
            self.assertEqual(self.values(), before, text)

    def test_failures_are_reported(self):
        before = self.values()
        self.do('fail write'); self.do('save'); self.assertEqual(self.status(), 'Save failed: write'); self.assertFalse(self.cfg.exists())
        self.do('fail frame'); self.do('load'); self.assertEqual(self.status(), 'Load failed: frame')
        self.do('fail open'); self.do('load'); self.assertEqual(self.status(), 'Nothing saved yet')
        self.assertEqual(self.values(), before)

    def test_busy_while_a_request_is_outstanding(self):
        self.do('defer 1')
        self.assertEqual(self.do('save'), 'save 1'); self.assertEqual(self.status(), 'Nothing saved yet')   # the result comes on a later tick
        self.assertEqual(self.do('busy'), 'busy 1')
        self.assertEqual(self.do('save'), 'save 0'); self.assertEqual(self.status(), 'Busy')
        self.assertEqual(self.do('load'), 'load 0'); self.assertEqual(self.status(), 'Busy')
        self.assertEqual(self.do('deliver'), 'deliver 1'); self.assertEqual(self.status(), 'Saved (%d settings)' % self.n)
        self.assertEqual(self.do('busy'), 'busy 0')
        self.do('defer 0')

    def test_load_on_start_once_per_session(self):
        self.do('save')                                                                          # the file says Load on start = 0
        self.assertEqual(self.do('tick'), 'tick ready 1'); self.assertEqual(self.do('calls'), 'calls 1')   # not ready when settings_tick ran
        self.assertEqual(self.do('tick'), 'tick ready 1'); self.assertEqual(self.do('calls'), 'calls 2')   # read once...
        self.assertEqual(self.status(), 'Skipped: Load on start is off')                          # ...but not applied: the file has the toggle off
        self.do('tick'); self.assertEqual(self.do('calls'), 'calls 2')                           # once per session
        i = self.index('Load on start'); self.do('set %d 1' % i); self.do('set %d 3' % self.index('Hour'))
        anchor = self.index('Anchor'); self.do('set %d 2' % anchor); self.do('save')
        self.start()                                                                             # a new game session: the toggle starts off, the file says on
        self.assertEqual(self.values()[self.index('Hour')], 0)
        self.assertEqual(self.do('tick'), 'tick ready 1'); self.assertEqual(self.do('calls'), 'calls 0')
        self.assertEqual(self.do('tick'), 'tick ready 1'); self.assertEqual(self.status(), 'Loaded (%d settings)' % self.n)
        self.assertEqual(self.values()[self.index('Hour')], 3); self.assertEqual(self.values()[i], 1)
        self.assertEqual(self.values()[anchor], 2)
        self.assertEqual(self.do('calls'), 'calls 1')
        data = self.saved(); data['Hour'] = 9; self.cfg.write_text(json.dumps(data))
        self.do('tick'); self.do('tick'); self.assertEqual(self.do('calls'), 'calls 1'); self.assertEqual(self.values()[self.index('Hour')], 3)

    def test_load_on_start_without_a_file(self):
        i = self.index('Load on start'); self.do('set %d 1' % i)
        self.do('tick'); self.assertEqual(self.do('calls'), 'calls 0')
        self.do('tick'); self.assertEqual(self.do('calls'), 'calls 1')
        self.assertEqual(self.status(), 'Nothing saved yet'); self.assertEqual(self.values()[i], 1)   # nothing changes

    # ---- the pure functions on hand rows (a label with a quote and a backslash) --------------------------------------------
    def test_escaped_label_round_trips_and_clamps(self):
        built = self.do('qbuild'); self.assertEqual(built, 'qbuild {"Say \\"hi\\"\\\\path":0,"Q slider":4,"Q list":1}')
        self.assertEqual(json.loads(built[len('qbuild '):]), {'Say "hi"\\path': 0, 'Q slider': 4, 'Q list': 1})
        self.assertEqual(self.do('qset 1 55 77'), 'qvalues 1 55 77')
        self.assertEqual(self.do('qapply ' + built[len('qbuild '):]), 'qapply 3'); self.assertEqual(self.do('qvalues'), 'qvalues 0 4 1')
        self.assertEqual(self.do('qapply {"Q slider":-5,"Q list":9,"nope":1}'), 'qapply 2'); self.assertEqual(self.do('qvalues'), 'qvalues 0 1 2')
        self.assertEqual(self.do('qapply {}'), 'qapply 0'); self.assertEqual(self.do('qapply {"Q slider":1.5}'), 'qapply -1')
        self.assertEqual(self.do('qapply {"Q slider":99999999999}'), 'qapply -1'); self.assertEqual(self.do('qvalues'), 'qvalues 0 1 2')

if __name__ == '__main__':
    unittest.main()
