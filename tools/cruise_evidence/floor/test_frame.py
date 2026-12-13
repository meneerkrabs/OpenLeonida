import json, math, pathlib, shutil, subprocess, sys, tempfile, unittest

class FloorFrame(unittest.TestCase):
    def test_project_using_ship_heading(self):
        here = pathlib.Path(__file__).parent
        with tempfile.TemporaryDirectory() as tmp:
            script = shutil.copy(here/'vloer_testpunten.py', tmp)
            result = json.loads(subprocess.check_output([sys.executable, script]))
        # ship_transform_point: clockwise heading from local to world
        a = math.radians(195)
        for sample in result['testpunten']:
            p, w = sample['lokaal_m'], sample['wereld_m']
            self.assertAlmostEqual(w['x'],228.602295 + math.cos(a)*p['x'] + math.sin(a)*p['y'])
            self.assertAlmostEqual(w['y'],-260.785034 - math.sin(a)*p['x'] + math.cos(a)*p['y'])
        self.assertLess(result['checks']['roundtrip_max_fout_m'],1e-8)
