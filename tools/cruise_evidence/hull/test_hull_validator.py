import copy, math, unittest
from hull_validator import validate

Q = {"A": [0.0, 0.0], "B": [50.0, 0.0]}

def mk(direction=1, src="synthetic", n=4, L=10.0, hd=0.5):
    s = []
    for i in range(n):
        c = 5.0 + direction * i * 1.0
        s.append({"t": float(i), "stern": [c - L/2*math.cos(hd), 3 - L/2*math.sin(hd)],
                  "bow": [c + L/2*math.cos(hd), 3 + L/2*math.sin(hd)]})
    return {"source": src, "quay": dict(Q), "samples": s}

class T(unittest.TestCase):
    def test_forward(self):
        r = validate(mk(1)); self.assertTrue(r["valid"], r["errors"])
        self.assertEqual(r["direction"], "vooruit"); self.assertAlmostEqual(r["heading_rad"], 0.5)
        self.assertAlmostEqual(r["length_mean"], 10.0)
    def test_reverse_same_heading(self):
        d = mk(-1); r = validate(d)
        self.assertTrue(r["valid"]); self.assertEqual(r["direction"], "achteruit")
        self.assertAlmostEqual(r["heading_rad"], 0.5)
    def test_synthetic_not_console(self):
        r = validate(mk()); self.assertTrue(r["valid"]); self.assertFalse(r["console_evidence"])
    def test_console_source(self):
        self.assertTrue(validate(mk(src="ps5_console"))["console_evidence"])
    def test_missing_quay(self):
        d = mk(); del d["quay"]["B"]; self.assertFalse(validate(d)["valid"])
    def test_coincident_quay(self):
        d = mk(); d["quay"]["B"] = [0, 0]; self.assertFalse(validate(d)["valid"])
    def test_missing_stern(self):
        d = mk(); del d["samples"][1]["stern"]; self.assertFalse(validate(d)["valid"])
    def test_nan_and_string(self):
        d = mk(); d["samples"][0]["bow"] = [float("nan"), 1]; self.assertFalse(validate(d)["valid"])
        d = mk(); d["samples"][0]["bow"] = ["1", 1]; self.assertFalse(validate(d)["valid"])
        d = mk(); d["samples"][0]["bow"] = [True, 1]; self.assertFalse(validate(d)["valid"])
    def test_not_rigid(self):
        d = mk(); d["samples"][2]["bow"][0] += 0.5
        r = validate(d); self.assertFalse(r["valid"]); self.assertTrue(any("rigide" in e for e in r["errors"]))
    def test_quay_moved(self):
        d = mk(); d["samples"][1]["quay"] = {"A": [0.5, 0], "B": [50, 0]}
        self.assertFalse(validate(d)["valid"])
    def test_stationary(self):
        d = mk(); d["samples"] = [dict(d["samples"][0], t=float(i)) for i in range(3)]
        r = validate(d); self.assertFalse(r["valid"]); self.assertIsNone(r["direction"])
    def test_time_order(self):
        d = mk(); d["samples"][2]["t"] = 0.5; self.assertFalse(validate(d)["valid"])
    def test_too_few(self):
        self.assertFalse(validate(mk(n=1))["valid"])
    def test_bad_input(self):
        for x in (None, [], {}, {"samples": "x"}): self.assertFalse(validate(x)["valid"])
    def test_zero_length(self):
        d = mk(); d["samples"][0]["bow"] = list(d["samples"][0]["stern"]); self.assertFalse(validate(d)["valid"])
    def test_heading_wrap(self):
        r = validate(mk(-1, hd=math.pi - 0.01)); self.assertTrue(r["valid"]); self.assertEqual(r["direction"], "vooruit")

if __name__ == "__main__":
    unittest.main(verbosity=2)
