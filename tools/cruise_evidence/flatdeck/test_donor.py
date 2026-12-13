import unittest, math
from donor import build, load
class Binding(unittest.TestCase):
 def test_axis(self):
  b=build();p=b['local_m'];bow=p['cruise_hull_bow'];stern=p['cruise_hull_stern']
  self.assertGreater(bow[1],0);self.assertAlmostEqual(bow[0],0);self.assertAlmostEqual(stern[1],-bow[1]);self.assertNotIn('po_01_pedbridge_legs_b',p)
  w={n:v for n,h,v in load('midden203')['models']};w['helm']=load('dek14-schacht197/liftmarker197/stuurproef236')['during']
  for n in p:
   for m in p:self.assertAlmostEqual(math.dist(p[n],p[m]),math.dist(w[n],w[m]),places=6)
 def test_wrong_model(self):
  with self.assertRaises(ValueError):build('sea_yacht')
