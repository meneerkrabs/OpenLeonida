import json, math, pathlib, tempfile, unittest
import loslaat_analyse as la

class Synthetisch(unittest.TestCase):
    def test_apart_gerapporteerd(self):
        r, _ = la.analyseer_log({'path': [[0, 0, 5], [10, 20, 3]],
                                 'released': [[13, 24, 1], [13, 24, 1]],
                                 'target': [99, 99, 9], 'before': [1, 1, 1]})
        self.assertEqual(r['loslaat_positie'], [10, 20, 3])
        self.assertEqual(r['eerste_gemeten_positie'], [13, 24, 1])
        self.assertAlmostEqual(r['horizontale_verschuiving_m'], 5.0)
        self.assertAlmostEqual(r['verticale_verandering_m'], -2.0)

    def test_geen_rand_of_oordeel(self):
        r, _ = la.analyseer_log({'path': [[0, 0, 5]], 'released': [[0, 0, 5]]})
        for k in ('rand', 'rand_m', 'steun', 'uitkomst', 'vloer_grens'):
            self.assertNotIn(k, r)
        self.assertFalse(r['verschuiving_boven_resolutie'])

    def test_startpunt_beinvloedt_niets(self):
        base = {'path': [[1, 1, 1]], 'released': [[2, 1, 1]]}
        a, _ = la.analyseer_log(dict(base, before=[0, 0, 0], target=[5, 5, 5]))
        b, _ = la.analyseer_log(dict(base, before=[50, 50, 50], target=[-5, 0, 0]))
        for k in ('loslaat_positie', 'eerste_gemeten_positie', 'horizontale_verschuiving_m'):
            self.assertEqual(a[k], b[k])

    def test_ontbrekend_wordt_overgeslagen(self):
        self.assertIsNotNone(la.analyseer_log({'path': [[1, 2, 3]]})[1])
        self.assertIsNotNone(la.analyseer_log({'path': [], 'released': []})[1])
        with tempfile.TemporaryDirectory() as t:
            (pathlib.Path(t)/'blueX.json').write_text('{kapot')
            res = la.analyseer_map(t)
            self.assertEqual(len(res['overgeslagen']), 1)

class EchteLogs(unittest.TestCase):
    def test_bekende_runs(self):
        res = {r['run']: r for r in la.analyseer_map()['runs']}
        a = res['blue218ahead']
        self.assertEqual(a['loslaat_positie'], [218.0, -258.72, 32.74])
        self.assertEqual(a['eerste_gemeten_positie'], [220.05, -258.79, 16.79])
        self.assertAlmostEqual(a['horizontale_verschuiving_m'], math.hypot(2.05, -0.07), 3)
        t = res['blue213T1']
        self.assertEqual(t['horizontale_verschuiving_m'], 0.0)
        self.assertAlmostEqual(t['verticale_verandering_m'], -0.15, 3)
        self.assertNotIn('blue205', res)  # geen path/released

if __name__ == '__main__':
    unittest.main()
