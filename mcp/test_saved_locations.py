import pathlib, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import saved_locations as sl

class SavedLocations(unittest.TestCase):
    def test_parse_list(self):
        d = sl.parse_list('count=2 last_save=ok \nBrug hout F|219.32|-256.91|32.35\nDek 14|255.20|-252.60|36.76')
        self.assertEqual(d['count'], 2); self.assertEqual(d['locations'][1]['z'], 36.76); self.assertEqual(d['last_save'], 'ok ')
        with self.assertRaises(ValueError): sl.parse_list('count=2 last_save=ok \nonly|1|2|3')
        with self.assertRaises(ValueError): sl.parse_list('listing')
    def test_name_rule(self):
        for bad in ('', ' leading', '../evil', 'a"b', 'x' * 49, 'a/b'):
            self.assertIsNone(sl.NAME.match(bad), bad)
        self.assertTrue(sl.NAME.match('Brug hout F-2'))
    def test_save_relay(self):
        calls = []
        import teleport
        self.addCleanup(setattr, teleport, '_rpc', teleport._rpc)
        teleport._rpc = lambda m, p, tries=40: calls.append(p) or {'result': {'content': [{'text': 'queued id=7'}]}}
        r = sl.save('Pier', 219.32, -256.91, 32.35)
        self.assertEqual(r, dict(queued=True, operation_id=7, reply='queued id=7', path=sl.DIR+'Pier.xml'))
        self.assertEqual(calls, [{'name': 'save_location', 'arguments': {'name': 'Pier', 'x': 219.32, 'y': -256.91, 'z': 32.35}}])
        with self.assertRaises(ValueError): sl.save('../evil', 1, 2, 3)
        with self.assertRaises(ValueError): sl.save('ok', 'x', 2, 3)
        teleport._rpc = lambda *a, **kw: {'result': {'isError': True, 'content': [{'text': 'save_location busy'}]}}
        with self.assertRaisesRegex(ValueError, 'busy'): sl.save('ok', 1, 2, 3)
        def boom(m, p, tries=40): raise ValueError('timeout')
        teleport._rpc = boom
        with self.assertRaises(ValueError): sl.list_locations()

if __name__ == '__main__':
    unittest.main()
