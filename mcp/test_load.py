import unittest,server
class TestLoad(unittest.TestCase):
 def test_advertised(self): self.assertIn('load_map',[t['name'] for t in server.tools])
 def test_invalid(self):
  with self.assertRaises(ValueError): server.invoke('load_map',{'name':'../bad'})
if __name__=='__main__': unittest.main()
