import unittest
import floorprobe as f
class Classify(unittest.TestCase):
    def test_bands(self):
        self.assertEqual(f.classify(30.86,30.86),"staat")
        self.assertEqual(f.classify(30.86,30.40),"staat")     # kleine afwijking
        self.assertEqual(f.classify(30.86,18.36),"gezakt")    # door de vloer
        self.assertEqual(f.classify(30.86,33.78),"gestegen")  # op iets hogers
        self.assertEqual(f.classify(30.86,None),"onbekend")
    def test_line(self):
        pts=f.points_on_line((0,0),(10,0),3)
        self.assertEqual(pts,[[0.0,0.0],[5.0,0.0],[10.0,0.0]])
        self.assertEqual(f.points_on_line((1,2),(3,4),1),[[1,2]])
