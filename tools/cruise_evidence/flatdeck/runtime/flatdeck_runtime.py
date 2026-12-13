"""Offline Flatdeck runtime adapter: gemeten 4x3 voertuigmatrix -> wereldcoordinaten van
stuurstoel (helm) en rompankers. Geen console, geen geheugen, geen deploy, geen nieuwe objecten.

Conventie (gevalideerd tegen flatpair205 player basis/local): rijvector-matrix,
 rij0 = rechts, rij1 = voorwaarts (+Y lokaal), rij2 = omhoog, rij3 = oorsprong.
 wereld = oorsprong + x*rij0 + y*rij1 + z*rij2. Rechtshandig (rij0 x rij1 = rij2), orthonormaal."""
from pathlib import Path
import json, math
HERE = Path(__file__).resolve().parent
FLAT = HERE.parent
DATA = HERE.parents[3] / 'docs/metingen'
DONOR_HASH = '0xc5bd523449a93c6f'
TOL = 2e-3  # float32-meetruis

class MatrixError(ValueError):
    pass

def _dot(a, b): return sum(x*y for x, y in zip(a, b))
def _cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]

def validate(m):
    if not isinstance(m, (list, tuple)) or len(m) != 4:
        raise MatrixError('matrix moet 4 rijen hebben')
    for r in m:
        if not isinstance(r, (list, tuple)) or len(r) != 3:
            raise MatrixError('elke rij moet 3 getallen hebben')
        for v in r:
            if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
                raise MatrixError('niet-eindig of niet-numeriek element')
    x, y, z = m[0], m[1], m[2]
    for n, v in (('rechts', x), ('voorwaarts', y), ('omhoog', z)):
        if abs(math.sqrt(_dot(v, v)) - 1) > TOL:
            raise MatrixError(f'as {n} niet genormeerd (schaal/nul)')
    for a, b, n in ((x, y, 'rechts.voorwaarts'), (x, z, 'rechts.omhoog'), (y, z, 'voorwaarts.omhoog')):
        if abs(_dot(a, b)) > TOL:
            raise MatrixError(f'assen niet orthogonaal: {n}')
    if _dot(_cross(x, y), z) < 1 - 10*TOL:
        raise MatrixError('asconventie fout: niet rechtshandig (rechts x voorwaarts != omhoog)')
    if abs(y[2]) > 0.9 or abs(x[2]) > 0.9:
        raise MatrixError('voertuig kantelt >64 graden: onwaarschijnlijke meting')
    return [list(map(float, r)) for r in m]

def to_world(m, p):
    m = validate(m)
    return [m[3][i] + p[0]*m[0][i] + p[1]*m[1][i] + p[2]*m[2][i] for i in range(3)]

def to_local(m, w):
    m = validate(m)
    d = [w[i] - m[3][i] for i in range(3)]
    return [_dot(d, m[0]), _dot(d, m[1]), _dot(d, m[2])]

def load_anchors():
    return json.loads((FLAT / 'flatdeck_anchors.json').read_text())

def identity(evidence):
    """Matrixidentiteit alleen bewezen met modelhash == donor; poolslot alleen is geen bewijs."""
    h = evidence.get('model_hash')
    if h == DONOR_HASH:
        return {'status': 'bewezen', 'reden': 'modelhash gelijk aan PS5-geverifieerde donor'}
    return {'status': 'onbewezen',
            'reden': 'alleen poolslot %s bekend; slot kan hergebruikt/ander voertuig zijn' % evidence.get('slot')
                     if h is None else 'modelhash wijkt af van donor'}

def predict(matrix, evidence=None):
    a = load_anchors()
    return {'label': 'VOORSPELLING', 'bron': 'offline; geen console',
            'world_m': {n: to_world(matrix, p) for n, p in a['local_m'].items()},
            'identiteit': identity(evidence or {})}

def _mats(s):
    for k in ('m0', 'm', 'matrix', 'basis'):
        if k in s:
            yield k, s[k]

def replay(name='flatpair205'):
    d = json.loads((DATA / (name + '.json')).read_text())
    out = {'matrices': [], 'player_replay': []}
    slot = None
    for i, s in enumerate(d['samples']):
        slot = s.get('slot', slot)
        for k, m in _mats(s):
            try:
                validate(m); ok, why = True, None
            except MatrixError as e:
                ok, why = False, str(e)
            out['matrices'].append({'sample': i, 'veld': k, 'valid': ok, 'fout': why})
        if 'basis' in s:
            pred = predict(s['basis'], {'slot': slot})
            rt = to_local(s['basis'], s['pos'])
            err = math.dist(rt, s['local'])
            out['player_replay'].append({
                'tag': s['tag'],
                'console': {'label': 'CONSOLE-GEMETEN', 'speler_wereld': s['pos'],
                            'speler_lokaal': s['local'], 'round_trip_err_m': err},
                'voorspelling': {'label': 'VOORSPELLING', 'helm_wereld': pred['world_m']['helm'],
                                 'romp_bow_wereld': pred['world_m']['cruise_hull_bow'],
                                 'helm_afstand_tot_gemeten_speler_m': math.dist(pred['world_m']['helm'], s['pos'])}})
    out['kade'] = {'label': 'CONSOLE-GEMETEN (kade, niet gemengd)', 'target': d.get('target'),
                   'path': d.get('path'), 'opmerking': 'ongewijzigd uit meting; niet getransformeerd'}
    out['identiteit'] = identity({'slot': slot})
    return out

if __name__ == '__main__':
    print(json.dumps(replay(), indent=1))
