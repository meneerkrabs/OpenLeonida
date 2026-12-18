"""Run the actual teleport steps with host fakes, including slow-marker tracing."""
import pathlib
import re
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE.parent / 'src'


class TeleportState(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        root = pathlib.Path(tmp.name)
        # Exclude unrelated x86-only assembly and game hooks on ARM hosts.
        runtime = (SRC / 'runtime.c').read_text()
        bodies = re.findall(r'^(?:static )?(?:void|bool|int) tp_\w+\([^\n]*\)\n\{.*?^\}', runtime, re.M | re.S)
        bodies += re.findall(r'^(?:void sound|void warp_seat|bool pv_alive)\([^\n]*\)\n\{.*?^\}', runtime, re.M | re.S)
        bodies.append(runtime[runtime.index('typedef struct BlipPool'):runtime.index('bool tp_start_place')])
        vehicle = (SRC / 'vehsub_game.c').read_text()
        bodies += re.findall(r'^(?:uint64_t vehsub_game_vehicle_model|int vehsub_game_vehicle_class)\([^\n]*\)\n\{.*?^\}', vehicle, re.M | re.S)
        menu = (SRC / 'teleport.c').read_text()
        model = (SRC / 'teleport_model.inc').read_text()
        (root / 'preview.inc').write_text(model[model.index('static PreviewState* preview_refresh_state'):])
        (root / 'outfit.inc').write_text(menu[menu.index('typedef struct OutfitHandle'):menu.index('static void label_refresh')])
        warp = menu[menu.index('typedef struct TeleportPool'):menu.index('static void teleport_request')]
        request = menu[menu.index('static void teleport_request'):menu.index('#include "teleport_wd.inc"')]
        request = re.sub(r'__asm__\("sqrtss .*?"=x"\((\w+)\) : "x"\((\w+)\)\);',
                         r'\1 = __builtin_sqrtf(\2);', request)
        (root / 'tp_request.inc').write_text(request)
        (root / 'tp_warp.inc').write_text(warp)
        (root / 'tp_runtime.inc').write_text('\n'.join(bodies))
        # Follow test_places_refresh.py and strip ELF section attributes on the host.
        obj = root / 'tables.o'
        subprocess.run(['cc', '-std=gnu17', '-D__attribute__(x)=', '-I'+str(SRC),
                        '-c', str(SRC / 'tables/decoded.c'), '-o', str(obj)], check=True)
        cls.exe = root / 'tp'
        cls.exe_load = root / 'tp_load'
        # Twee bouwvarianten, dezelfde gevallen: standaard (SCENE_LOAD overgeslagen) en opt-in (-DOL_SCENE_LOAD, native eenmaal aangeroepen).
        for exe, define in ((cls.exe, []), (cls.exe_load, ['-DOL_SCENE_LOAD'])):
            subprocess.run(['cc', '-std=gnu17', '-Wall', '-Wextra', '-Werror', '-O2', *define,
                            '-I'+str(SRC), '-I'+str(root), str(HERE / 'test_teleport_state.c'),
                            str(SRC / 'tp_move.c'), str(obj), '-lm', '-o', str(exe)], check=True)

    def check_case(self, name):
        for exe in (self.exe, self.exe_load):
            r = subprocess.run([exe, name], capture_output=True, text=True, timeout=5)
            self.assertEqual(r.returncode, 0, f'{exe.name}: {r.stderr}')

    def test_other_tick_player_guards(self):
        # These independent jobs share the same two-slot check tested by test_entities.
        for name, lane in [('wd', 'ped'), ('wv', 'ped'), ('bs', 'ped'), ('model', 'player')]:
            source = (SRC / f'teleport_{name}.inc').read_text()
            for step in source.split('nat_result(NATIVE_PLAYER_PED_ID,')[1:]:
                with self.subTest(job=name):
                    self.assertIn(f'tp_entity({lane}.slot)', step[:220])

    def test_scene(self):
        self.check_case('scene')

    def test_ready(self):
        self.check_case('ready')

    def test_targets(self):
        self.check_case('targets')

    def test_ground_output(self):
        self.check_case('ground_output')

    def test_node_output(self):
        self.check_case('node_output')

    def test_tables(self):
        self.check_case('tables')

    def test_entities(self):
        self.check_case('entities')

    def test_finish_ptr(self):
        self.check_case('finish_ptr')

    def test_vehicle_ptr(self):
        self.check_case('vehicle_ptr')

    def test_statuses(self):
        self.check_case('statuses')

    def test_native_args(self):
        self.check_case('native_args')

    def test_warp_guards(self):
        self.check_case('warp_guards')

    def test_pool_guard(self):
        self.check_case('pool_guard')

    def test_request_guards(self):
        self.check_case('request_guards')

    def test_ray_guard(self):
        self.check_case('ray_guard')

    def test_partial_warp(self):
        self.check_case('partial_warp')

    def test_corrupt_state(self):
        self.check_case('corrupt_state')

    def test_full_queue(self):
        self.check_case('full_queue')

    def test_marker_pointer(self):
        self.check_case('marker_pointer')

    def test_blip_guard(self):
        self.check_case('blip_guard')

    def test_model_guard(self):
        self.check_case('model_guard')

    def test_preview_guard(self):
        self.check_case('preview_guard')

    def test_outfit_guard(self):
        self.check_case('outfit_guard')


if __name__ == '__main__':
    unittest.main()
