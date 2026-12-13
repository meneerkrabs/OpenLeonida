import json
import os
import shutil
import tempfile
import unittest

import route_check as rc


class Basis(unittest.TestCase):
    def test_lopen_geen_sprong(self):
        self.assertEqual(rc.zoek_sprongen([[0, 0, 0], [0.5, 0, 0], [1.0, 0.3, 0.1]]), [])

    def test_xy_sprong(self):
        s = rc.zoek_sprongen([[0, 0, 0], [10, 0, 0]], "x")
        self.assertEqual(len(s), 1)
        self.assertEqual(s[0]["dxy"], 10.0)

    def test_z_sprong(self):
        self.assertEqual(len(rc.zoek_sprongen([[0, 0, 37.79], [0, 0, 34.8]])), 1)

    def test_gat_tussen_stukken(self):
        g = rc.zoek_gaten_tussen_stukken([[[0, 0, 0], [1, 0, 0]], [[1.2, 0, 0], [2, 0, 0]],
                                          [[9, 9, 0], [10, 9, 0]]])
        self.assertEqual(len(g), 1)
        self.assertEqual(g[0]["index"], 2)


class EchteMetingen(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m = rc.Metingen()
        cls.r = rc.controleer_keten(cls.m)
        cls.s = {x["schakel"]: x for x in cls.r["schakels"]}

    def soorten(self, schakel):
        return {x["soort"] for x in self.s[schakel]["markeringen"]}

    def test_geen_flatdeck(self):
        self.assertFalse(self.r["flatdeck_gebruikt"])
        bron = " ".join(x["bron"] for s in self.r["schakels"] for x in s["markeringen"]).lower()
        self.assertNotIn("flat", bron)

    def test_terminalbuis_ontbreekt(self):
        self.assertEqual(self.s["terminalbuis->dek14"]["status"], "ONTBREEKT")
        self.assertEqual(self.soorten("terminalbuis->dek14"), {"ONTBREEKT"})

    def test_lobby_loop_is_sluitend(self):
        l = self.s["dek14->lobby"]
        self.assertEqual(l["status"], "OK")
        self.assertEqual(l["markeringen"], [])
        self.assertEqual(l["z_waarden"], [37.79])
        self.assertGreater(l["gemeten_punten"], 40)

    def test_drie_deuren_geblokkeerd(self):
        d = self.s["lobby-deuren"]["deuren"]
        self.assertEqual(set(d), set(rc.GESLOTEN_DEUREN))
        for naam, v in d.items():
            self.assertLessEqual(v["dichtste_blokkade_m"], rc.DEUR_STRAAL, naam)
        self.assertEqual(self.soorten("lobby-deuren"), {"GEBLOKKEERD"})

    def test_trap_niet_bereikt(self):
        s = self.soorten("lobby->binnentrap")
        self.assertTrue({"ONTBREEKT", "TELESPRONG", "GEBLOKKEERD", "VAL"} <= s)
        m = [x for x in self.s["lobby->binnentrap"]["markeringen"] if x["soort"] == "TELESPRONG"]
        self.assertEqual(len(m), 4)
        for x in m:
            self.assertGreater(x["dxy"], rc.MAX_STAP_XY)

    def test_stuurhut_val_en_telesprong(self):
        s = self.soorten("binnentrap->stuurhut")
        self.assertIn("VAL", s)
        self.assertIn("TELESPRONG", s)
        val = [x for x in self.s["binnentrap->stuurhut"]["markeringen"] if x["soort"] == "VAL"]
        self.assertEqual(len(val), 5)
        self.assertTrue(all(x["z_eind"] < 20 for x in val))

    def test_overgangen_sluiten_niet_aan(self):
        self.assertTrue(all(not o["sluit_aan"] for o in self.r["overgangen"]))
        self.assertFalse(self.r["sluitend"])

    def test_cli_exitcode_1(self):
        self.assertEqual(rc.main([]), 1)


class Mutatie(unittest.TestCase):
    """Op een kopie: 'repareer' data en controleer dat de checker het merkt."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.pad = os.path.join(self.tmp, "m")
        shutil.copytree(rc.STANDAARD_METINGEN, self.pad,
                        ignore=shutil.ignore_patterns("*.jpg", "*.png", "*.xml"))

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def test_terminalmeting_wordt_gezien(self):
        with open(os.path.join(self.pad, "nep.json"), "w") as f:
            json.dump({"note": "terminal tube walk"}, f)
        r = rc.controleer_keten(rc.Metingen(self.pad))
        x = r["schakels"][0]["markeringen"][0]
        self.assertIn("nep.json", x["bron"])

    def test_sprong_in_lobbyloop_wordt_gezien(self):
        p = os.path.join(self.pad, "dek14-gang195.json")
        with open(p) as f:
            d = json.load(f)
        d["continuous_walk_xyz"][5] = [200.0, -250.0, 37.79]
        with open(p, "w") as f:
            json.dump(d, f)
        r = rc.controleer_keten(rc.Metingen(self.pad))
        l = [s for s in r["schakels"] if s["schakel"] == "dek14->lobby"][0]
        self.assertEqual(l["status"], "TELESPRONG")
        self.assertGreaterEqual(len(l["markeringen"]), 2)

    def test_originelen_onaangeroerd(self):
        # de checker mag de echte metingen nooit schrijven
        import hashlib

        def h():
            out = hashlib.sha256()
            for n in sorted(rc.Metingen().alle_json()):
                with open(os.path.join(rc.STANDAARD_METINGEN, n), "rb") as f:
                    out.update(f.read())
            return out.hexdigest()
        voor = h()
        rc.controleer_keten()
        self.assertEqual(voor, h())


if __name__ == "__main__":
    unittest.main()
