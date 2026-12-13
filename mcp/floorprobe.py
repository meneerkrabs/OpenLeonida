"""Vloerprobe: meet waar het schip binnen een dragende vloer heeft.

Voor elk kandidaatpunt: teleporteer de speler erheen, wacht even, lees de positie terug en
classificeer. Zo vind je bestaande dekken en trappen zonder beeld of controller, en zonder
eerst een volledige interieur-collision te hoeven uitpakken.

Classificatie (dz = z_na - z_doel):
  staat   |dz| <= 0.6      -> vloer draagt (of de speler stond al op iets)
  gezakt  dz <  -0.6       -> door de vloer gezakt
  gestegen dz >  0.6       -> op iets hogers beland (obstakel/plafond)
  onbekend                 -> geen antwoord binnen de tijd

Gebruik:
  python3 floorprobe.py --z 30.86 --from 253,-265.9 --to 219,-256 --n 8
  python3 floorprobe.py --file punten.json      (lijst [[x,y,z], ...])
Schrijft floorprobe.json en print een tabel.
"""
import argparse, json, pathlib, sys, time

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))


def classify(z_target, z_after, tol=0.6):
    if z_after is None:
        return "onbekend"
    dz = z_after - z_target
    if dz < -tol:
        return "gezakt"
    if dz > tol:
        return "gestegen"
    return "staat"


def points_on_line(a, b, n):
    """n punten van a naar b, beide uiteinden inbegrepen."""
    (x1, y1), (x2, y2) = a, b
    return [[x1 + (x2 - x1) * i / (n - 1), y1 + (y2 - y1) * i / (n - 1)] for i in range(n)] if n > 1 else [[x1, y1]]


def probe(points, settle_s=2.0, mod=None):
    """points: [[x,y,z], ...]. Retourneert een lijst resultaten."""
    import teleport as tp
    from teleport import _rpc

    out = []
    for x, y, z in points:
        row = dict(x=round(x, 2), y=round(y, 2), z=round(z, 2))
        try:
            tp.teleport(x, y, z)
        except Exception as e:
            row.update(result="onbekend", note="teleport: " + str(e)[:60])
            out.append(row)
            continue
        time.sleep(settle_s)
        z_after = None
        try:
            r = _rpc("tools/call", {"name": "native_call", "arguments": {"handler": "0x707c1d0", "args": []}}, tries=40)
            lanes = [int(v, 16) for v in r["result"]["content"][0]["text"].split("lanes=")[1].split(",")]
            r = _rpc("tools/call", {"name": "native_call",
                                    "arguments": {"handler": "0x6f5d2e0",
                                                  "args": [hex(lanes[0]), hex(lanes[1]), "1"]}}, tries=40)
            lanes = [int(v, 16) for v in r["result"]["content"][0]["text"].split("lanes=")[1].split(",")]
            import struct
            z_after = struct.unpack("<f", struct.pack("<I", lanes[1] & 0xffffffff))[0]
        except Exception as e:
            row["note"] = str(e)[:60]
        row["z_after"] = None if z_after is None else round(z_after, 2)
        row["result"] = classify(z, z_after)
        out.append(row)
        print(f"  ({row['x']:8.2f}, {row['y']:8.2f}) z={z:.2f} -> {row['z_after']} : {row['result']}", flush=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--file")
    ap.add_argument("--z", type=float)
    ap.add_argument("--from", dest="a")
    ap.add_argument("--to", dest="b")
    ap.add_argument("--n", type=int, default=8)
    ap.add_argument("--z-levels", help="komma-lijst hoogtes; elk punt wordt op elke hoogte geprobeerd")
    ap.add_argument("--settle", type=float, default=2.0)
    a = ap.parse_args()

    if a.file:
        pts = [p if len(p) == 3 else [p[0], p[1], a.z] for p in json.loads(pathlib.Path(a.file).read_text())]
    else:
        ax, ay = (float(v) for v in a.a.split(","))
        bx, by = (float(v) for v in a.b.split(","))
        levels = [float(v) for v in a.z_levels.split(",")] if a.z_levels else [a.z]
        pts = [[x, y, z] for z in levels for x, y in points_on_line((ax, ay), (bx, by), a.n)]

    print(f"{len(pts)} punten")
    res = probe(pts, a.settle)
    (HERE / "floorprobe.json").write_text(json.dumps(res, indent=1))
    n = {}
    for r in res:
        n[r["result"]] = n.get(r["result"], 0) + 1
    print("\nsamenvatting:", ", ".join(f"{k} {v}" for k, v in sorted(n.items())))


if __name__ == "__main__":
    main()
