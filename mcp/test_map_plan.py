import unittest
from importlib.util import find_spec
class PlanTest(unittest.TestCase):
 def test_valid(self):
  self.assertIsNotNone(find_spec('map_plan'),'missing placement decoder')
  from map_plan import decode
  from pathlib import Path
  rows=decode((Path(__file__).parent/'fixtures/bridge.xml').read_bytes());self.assertEqual(len(rows),14);self.assertEqual(len(set(x['handle'] for x in rows)),14)
 def test_invalid(self):
  from map_plan import decode
  with self.assertRaises(ValueError):decode(b'<fake/>')
