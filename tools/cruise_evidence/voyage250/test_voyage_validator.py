"""Tests op echte historische meetfiles (docs/metingen). Geen synthetische succesrapporten:
synthetisch zijn alleen negatieve mutaties (veld weghalen/omdraaien) van echte data."""
import copy, json, os, unittest
from voyage_validator import validate, from_flatpair, check_save, check_course

M = os.path.join(os.path.dirname(__file__), "..", "..", "..", "docs", "metingen")

def L(n):
    with open(os.path.join(M, n)) as f:
        return json.load(f)

class T(unittest.TestCase):
    def setUp(self):
        self.pair, self.ref = L("flatpair205.json"), L("bootreferentie204.json")
        self.d = from_flatpair(self.pair, self.ref)

    def test_historisch_is_nooit_totaal_pass(self):
        r = validate(self.d)
        self.assertEqual(r["status"], "onbekend")
        self.assertFalse(r["console_evidence"])
        for k in ("modelidentiteit", "koerswijziging_wal", "savecheck"):
            self.assertEqual(r["checks"][k]["status"], "onbekend", k)

    def test_flatpair_vooruit_en_speler_op_dek(self):
        r = validate(self.d)["checks"]
        self.assertEqual(r["richting"]["metrics"]["richting"], "vooruit")
        self.assertAlmostEqual(r["richting"]["metrics"]["snelheid_ms"], 2.265, places=2)
        self.assertEqual(r["speler_t.o.v._dek"]["status"], "pass")
        self.assertEqual(r["speler_t.o.v._dek"]["metrics"]["opmerkingen"], [])  # herberekend == opgeslagen local

    def test_achteruit_door_omdraaien_tijd(self):
        d = copy.deepcopy(self.d); v = d["vessel"]
        d["vessel"] = [{"t": 0.0, "matrix": v[1]["matrix"]}, {"t": v[1]["t"], "matrix": v[0]["matrix"]}]
        self.assertEqual(validate(d)["checks"]["richting"]["metrics"]["richting"], "achteruit")

    def test_stilstaand_vaartuig_onbekend(self):
        c = L("flatcourse204.json")["samples"][0]  # echte meting, speed 0
        d = {"vessel": [{"t": 0, "matrix": c["m0"]}, {"t": c["dt"], "matrix": c["m"]}]}
        self.assertEqual(validate(d)["checks"]["richting"]["status"], "onbekend")

    def test_modelhash_echt_en_afwijkend(self):
        h = self.ref["models"]["Flatdeck"]
        d = {"expected_model": {"hash": h["hash"], "extent": h["extent"]}, "model": {"hash": h["hash"], "extent": h["extent"]}}
        self.assertEqual(validate(d)["checks"]["modelidentiteit"]["status"], "pass")
        d["model"] = {"hash": self.ref["models"]["DIBNAH"]["hash"]}
        self.assertEqual(validate(d)["checks"]["modelidentiteit"]["status"], "fail")

    def test_slot_is_geen_modelidentiteit(self):
        d = {"expected_model": {"hash": "0x1"}, "model": {"slot": 560}}
        self.assertEqual(validate(d)["checks"]["modelidentiteit"]["status"], "onbekend")

    def test_koers_tov_wal_onbekend_zonder_wal_en_met_wal(self):
        self.assertEqual(check_course(self.d)["status"], "onbekend")
        d = copy.deepcopy(self.d)
        # vessel-matrices zijn echt; walrichting is hier testinvoer (geen meting)
        d["shore"] = {"line": [[0, 0], [100, 0]]}
        r = check_course(d)
        self.assertIn(r["status"], ("pass", "fail"))
        self.assertIn("verandering_deg", r["metrics"])
        self.assertAlmostEqual(r["metrics"]["verandering_deg"], 0.74, places=1)  # handmatig: ~6,5 -> ~7,3 graden over 8,04 s
        self.assertEqual(r["status"], "fail")  # < 5 graden

    def test_speler_stil_tov_dek_is_onbekend(self):
        d = copy.deepcopy(self.d)
        d["player"] = [d["player"][0], copy.deepcopy(d["player"][0])]
        self.assertEqual(validate(d)["checks"]["speler_t.o.v._dek"]["status"], "onbekend")

    def test_on_vehicle_nul_is_fail_en_ontbrekend_onbekend(self):
        d = copy.deepcopy(self.d); d["player"][0]["on_vehicle"] = 0
        self.assertEqual(validate(d)["checks"]["speler_t.o.v._dek"]["status"], "fail")
        d["player"][0]["on_vehicle"] = None
        self.assertEqual(validate(d)["checks"]["speler_t.o.v._dek"]["status"], "onbekend")

    def test_flat205_zonder_dekbasis_onbekend(self):
        f = L("flat205.json")  # landing zonder basis per speler
        d = {"player": [{"tag": "land", **f["land"]}, {"tag": "idle", **f["idle"]}]}
        self.assertEqual(validate(d)["checks"]["speler_t.o.v._dek"]["status"], "onbekend")

    def test_savecheck_echte_files(self):
        for n in ("romp226.json", "rompcontrole227.json", "far230.json", "farcontrol231.json"):
            self.assertEqual(check_save({"save": L(n)})["status"], "pass", n)

    def test_save_kale_vlag_onbekend_en_afwijking_fail(self):
        self.assertEqual(check_save({"save": {"save": True}})["status"], "onbekend")
        s = L("far230.json"); s["backup_matches"]["0/sdimg_SAVEDATA00"] = False
        self.assertEqual(check_save({"save": s})["status"], "fail")

    def test_ongeldige_invoer(self):
        r = validate([])
        self.assertTrue(all(c["status"] == "onbekend" for c in r["checks"].values()))
        self.assertEqual(r["status"], "onbekend")

if __name__ == "__main__":
    unittest.main()
