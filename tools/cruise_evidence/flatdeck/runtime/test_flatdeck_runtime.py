import unittest, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import flatdeck_runtime as fr

I = [[1,0,0],[0,1,0],[0,0,1],[10,20,30]]
# yaw +90deg: local +Y (forward) -> world -X ; local +X (right) -> world +Y
YAW90 = [[0,1,0],[-1,0,0],[0,0,1],[0,0,0]]

class Matrix(unittest.TestCase):
    def test_identity_transform(self):
        self.assertEqual(fr.to_world(I,[1,2,3]),[11,22,33])
    def test_forward_is_plus_y_row1(self):
        self.assertEqual(fr.to_world(YAW90,[0,1,0]),[-1,0,0])
        self.assertEqual(fr.to_world(YAW90,[1,0,0]),[0,1,0])
    def test_full_3d_tilt(self):
        c,s=math.cos(.3),math.sin(.3)  # pitch about X: forward gains up
        m=[[1,0,0],[0,c,s],[0,-s,c],[0,0,0]]
        w=fr.to_world(m,[0,0,1]); self.assertAlmostEqual(w[1],-s); self.assertAlmostEqual(w[2],c)
        w=fr.to_world(m,[0,1,0]); self.assertAlmostEqual(w[2],s)
    def test_roundtrip(self):
        m=[[0,1,0],[-1,0,0],[0,0,1],[5,6,7]]
        self.assertEqual(fr.to_local(m,fr.to_world(m,[1,2,3])),[1,2,3])
    def test_rejects_left_handed(self):
        with self.assertRaises(fr.MatrixError): fr.validate([[1,0,0],[0,1,0],[0,0,-1],[0,0,0]])
    def test_rejects_swapped_axes(self):  # right/forward swapped = mirrored
        with self.assertRaises(fr.MatrixError): fr.validate([[0,1,0],[1,0,0],[0,0,1],[0,0,0]])
    def test_rejects_scaled_and_skewed(self):
        with self.assertRaises(fr.MatrixError): fr.validate([[2,0,0],[0,2,0],[0,0,2],[0,0,0]])
        with self.assertRaises(fr.MatrixError): fr.validate([[1,0,0],[1,1,0],[0,0,1],[0,0,0]])
    def test_rejects_nan_inf_shape_zero(self):
        for bad in ([[1,0,0],[0,1,0],[0,0,1],[float('nan'),0,0]],
                    [[1,0,0],[0,1,0],[0,0,1],[float('inf'),0,0]],
                    [[1,0,0],[0,1,0],[0,0,1]],
                    [[0,0,0]]*4, None, "x", [[1,0,0],[0,1,0],[0,0,1],[0,0]],
                    [[True,0,0],[0,1,0],[0,0,1],[0,0,0]]):
            with self.assertRaises(fr.MatrixError): fr.validate(bad)
    def test_rejects_vertical_forward(self):
        with self.assertRaises(fr.MatrixError): fr.validate([[1,0,0],[0,0,1],[0,-1,0],[0,0,0]])

class Identity(unittest.TestCase):
    def test_pool_slot_only_unproven(self):
        r=fr.identity({'slot':560})
        self.assertEqual(r['status'],'onbewezen')
    def test_wrong_hash_unproven(self):
        self.assertEqual(fr.identity({'slot':1,'model_hash':'0x1'})['status'],'onbewezen')
    def test_hash_proven(self):
        self.assertEqual(fr.identity({'slot':1,'model_hash':'0xc5bd523449a93c6f'},)['status'],'bewezen')

class Adapter(unittest.TestCase):
    def test_labels_and_kade_separate(self):
        out=fr.predict(I)
        self.assertEqual(out['label'],'VOORSPELLING')
        self.assertIn('helm',out['world_m']); self.assertIn('cruise_hull_bow',out['world_m'])
        self.assertNotIn('kade',out['world_m'])
        self.assertEqual(out['identiteit']['status'],'onbewezen')
    def test_anchor_math(self):
        a=fr.load_anchors(); out=fr.predict(YAW90)
        h=a['local_m']['helm']; self.assertAlmostEqual(out['world_m']['helm'][0],-h[1])
    def test_no_scaling_or_extra_objects(self):
        out=fr.predict(I); self.assertEqual(set(out['world_m']),set(fr.load_anchors()['local_m']))

class Replay(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.rep=fr.replay()
    def test_covers_all_matrices(self):
        self.assertEqual(len(cls_ := self.rep['matrices']),7)
    def test_all_real_valid(self):
        self.assertTrue(all(m['valid'] for m in self.rep['matrices']),[m for m in self.rep['matrices'] if not m['valid']])
    def test_console_vs_prediction_separate(self):
        pl=self.rep['player_replay']; self.assertEqual(len(pl),3)
        for p in pl:
            self.assertEqual(p['console']['label'],'CONSOLE-GEMETEN'); self.assertEqual(p['voorspelling']['label'],'VOORSPELLING')
            self.assertLess(p['console']['round_trip_err_m'],0.02)  # measured local consistent with basis
    def test_kade_separate_and_identity(self):
        self.assertEqual(self.rep['kade']['label'],'CONSOLE-GEMETEN (kade, niet gemengd)')
        self.assertEqual(self.rep['identiteit']['status'],'onbewezen')
if __name__=='__main__': unittest.main()
