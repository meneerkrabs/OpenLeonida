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
        replies = {
            'save_location': 'saving /data/leonida/xml/teleports/Pier.xml; saved_locations shows it after the write',
            'saved_locations': 'count=1 last_save=ok \nPier|219.32|-256.91|32.35'}
        teleport._rpc = lambda m, p, tries=40: calls.append(p) or {'result': {'content': [{'type': 'text', 'text': replies[p['name']]}]}}
        r = sl.save('Pier', 219.32, -256.91, 32.35)
        self.assertTrue(r['present']); self.assertEqual(r['last_save'], 'ok '); self.assertEqual(r['path'], '/data/leonida/xml/teleports/Pier.xml')
        self.assertEqual(calls[1]['name'], 'save_location'); self.assertEqual(calls[1]['arguments'], {'name': 'Pier', 'x': 219.32, 'y': -256.91, 'z': 32.35})
        self.assertEqual(calls[0], {'name': 'saved_locations', 'arguments': {}}); self.assertEqual(calls[2], calls[0])
        with self.assertRaises(ValueError): sl.save('../evil', 1, 2, 3)
        with self.assertRaises(ValueError): sl.save('ok', 'x', 2, 3)
        teleport._rpc = lambda m, p, tries=40: {'result': {'content': [{'type': 'text', 'text': 'count=1 last_save=error: open \nother|1.00|2.00|3.00'}]}}
        r = sl.save('ok', 1, 2, 3); self.assertFalse(r['present']); self.assertEqual(r['last_save'], 'error: open ')
        def boom(m, p, tries=40): raise ValueError('timeout')
        teleport._rpc = boom
        with self.assertRaises(ValueError): sl.list_locations()

if __name__ == '__main__':
    unittest.main()
