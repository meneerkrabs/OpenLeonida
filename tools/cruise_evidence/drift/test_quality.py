import copy, json, os, unittest
import quality as q

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
FLAT = os.path.join(ROOT, "docs", "metingen", "flatpair205.json")


TH = {"turn_rate": 0.2, "min_pivot_xy": 1.0, "seam_jump": 1.5}   # testwaarden, GEEN metingen


def good():
    n = [0]

    def o(tag, motion, yr, z=0.0):
        n[0] += 100
        return {"tag": tag, "motion": motion, "tick_before": n[0], "tick_after": n[0], "vehicle_id": "veh-A",
                "pos": [12, 0, z], "pivot": [10, 0, 0], "yaw_rate": yr, "seam": False, "seam_jump": 0.1}
    obs = []
    for m, yr in (("turn", 0.5), ("straight", 0.0)):
        for tag in ("idle", "walk", "idle", "walk", "drift"):
            obs.append(o(tag, m, yr))
    return {"observations": obs, "thresholds": dict(TH)}


class T(unittest.TestCase):
    def test_good_passes(self):
        self.assertTrue(q.passes(good()))

    def fails(self, t, name):
        self.assertFalse(q.check_trial(t)[name][0]); self.assertFalse(q.passes(t))

    def test_tick_mismatch(self):
        t = good(); t["observations"][2]["tick_after"] = 301; self.fails(t, "same_tick")

    def test_vehicle_ids(self):
        t = good(); t["observations"][1]["vehicle_id"] = "veh-B"; self.fails(t, "vehicle_identity")
        t = good(); t["observations"][1]["vehicle_id"] = None; self.fails(t, "vehicle_identity")

    def test_idle_walk_shared_tick(self):
        t = good(); t["observations"][1]["tick_before"] = t["observations"][1]["tick_after"] = 100; self.fails(t, "idle_walk_separate")

    def test_idle_walk_missing_or_not_repeated(self):
        for m in ("turn", "straight"):
            for tag in ("idle", "walk"):
                t = good()
                # laat precies één van (tag, m) over
                idx = [i for i, o in enumerate(t["observations"]) if o["tag"] == tag and o["motion"] == m]
                del t["observations"][idx[0]]
                self.fails(t, "idle_walk_separate")
                t = good()
                t["observations"] = [o for o in t["observations"] if not (o["tag"] == tag and o["motion"] == m)]
                self.fails(t, "idle_walk_separate")

    def test_turn_straight(self):
        t = good(); t["observations"][4]["motion"] = "straight"; self.fails(t, "turn_vs_straight")
        t = good(); t["observations"][9]["yaw_rate"] = 0.9; self.fails(t, "turn_vs_straight")
        t = good(); t["observations"] = [o for o in t["observations"] if o["motion"] != "straight"]
        self.fails(t, "turn_vs_straight")

    def test_pivot_minimum_horizontal(self):
        t = good(); t["observations"][0]["pos"] = [10.5, 0, 0]; self.fails(t, "pivot_distance")   # binnen pivot
        t = good(); t["observations"][0]["pos"] = [10, 0, 50]; self.fails(t, "pivot_distance")    # alleen verticaal weg
        t = good(); t["observations"][0]["pos"] = [50, 0, 0]; self.assertTrue(q.passes(t))        # ver weg is OK
        t = good(); t["observations"][0]["pos"] = None; self.fails(t, "pivot_distance")

    def test_no_invented_thresholds(self):
        for k in TH:
            t = good(); del t["thresholds"][k]
            self.assertFalse(q.passes(t), k)
        t = good(); del t["thresholds"]; self.assertFalse(q.passes(t))
        for v in (q.TURN_RATE, q.MIN_PIVOT_XY_M, q.SEAM_JUMP_M):
            self.assertIsNone(v)

    def test_seam(self):
        t = good(); t["observations"][0]["seam_jump"] = 9; self.fails(t, "seam_marked")
        t = good(); t["observations"][0]["seam"] = None; self.fails(t, "seam_marked")
        t = good(); del t["observations"][0]["seam_jump"]; self.fails(t, "seam_marked")   # expliciete meting vereist
        t = good(); t["observations"][0]["seam_jump"] = "x"; self.fails(t, "seam_marked")
        t = good(); t["observations"][0]["seam_jump"] = 9; t["observations"][0]["seam"] = True
        self.assertTrue(q.passes(t))

    def test_flatpair205_is_not_a_passing_drift_trial(self):
        d = json.load(open(FLAT))
        t = q.from_flatpair(d)
        self.assertEqual([o["tag"] for o in t["observations"]], ["drift", "idle", "walk"])
        self.assertFalse(q.passes(t))
        res = q.check_trial(t)
        for name in ("same_tick", "vehicle_identity", "turn_vs_straight", "pivot_distance", "seam_marked"):
            self.assertFalse(res[name][0], name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
