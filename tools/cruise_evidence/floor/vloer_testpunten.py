#!/usr/bin/env python3
"""Offline: testpunten op de oorspronkelijke blauwe vloer (Schijnvloer, 94 driehoeken).
Alleen lezen van schijnvloer-bound-voorstel.json en stuurhutvloer-geheugenpatch-plan.json
plus metingen blue205/bluecheck205. Geen console/MCP/geheugen. Draai: python3 vloer_testpunten.py"""
import json, math, itertools, pathlib
BASE = pathlib.Path('/path/to/home/projects')
D = json.load(open(BASE/'gta6-cruiseschipmod/docs/schijnvloer-bound-voorstel.json'))
P = json.load(open(BASE/'gta6-cruiseschipmod/docs/stuurhutvloer-geheugenpatch-plan.json'))
M = BASE/'openleonida-mcp/docs/metingen'
BC = json.load(open(M/'bluecheck205.json')); B205 = json.load(open(M/'blue205.json'))
ORIGIN = (228.602295, -260.785034, 31.912552); HEADING = 195.0  # clockwise, ship_transform_point
YAW = (-HEADING) % 360.0  # CCW for Rz
YAW_PLAN = (-P['yaw_deg']) % 360.0
sc, ce = D['vertex_scale'], D['vertex_centre']
V = [tuple(ce[k] + v[k]*sc[k] for k in range(3)) for v in D['vertices_i16']]
T = D['triangles']
def w2l(p, yaw=YAW):  # inverse van l2w
    a = math.radians(yaw); dx, dy = p[0]-ORIGIN[0], p[1]-ORIGIN[1]
    return (dx*math.cos(a)+dy*math.sin(a), -dx*math.sin(a)+dy*math.cos(a), p[2]-ORIGIN[2])
def l2w(p, yaw=YAW):  # aanname: yaw = standaard CCW-rotatie om Z; conform ship_transform_point
    a = math.radians(yaw); c, s = math.cos(a), math.sin(a)
    return (ORIGIN[0]+p[0]*c-p[1]*s, ORIGIN[1]+p[0]*s+p[1]*c, ORIGIN[2]+p[2])
# --- controles
checks = {}
# 1 centrum: lokaal bbox-midden -> wereld vs plan floor_centre_xy
xs=[v[0] for v in V]; ys=[v[1] for v in V]; zs=[v[2] for v in V]
cl = ((min(xs)+max(xs))/2,(min(ys)+max(ys))/2)
cw = l2w((cl[0],cl[1],0))
checks['bbox_midden_lokaal']=cl
checks['bbox_halve_afmetingen']=((max(xs)-min(xs))/2,(max(ys)-min(ys))/2)
checks['plan_half_sizes']=P['half_sizes']
checks['bbox_midden_wereld']=cw[:2]; checks['plan_centre_xy']=P['floor_centre_xy']
checks['verschil_midden_m']=math.hypot(cw[0]-P['floor_centre_xy'][0],cw[1]-P['floor_centre_xy'][1])
checks['z_vloer_wereld_min_max']=(ORIGIN[2]+min(zs),ORIGIN[2]+max(zs))
checks['gemeten_mesh_z_blue205']=B205['mesh_z']; checks['plan_floor_top_z']=P['floor_top_z']
checks['gemeten_mesh_z_driehoek']=B205['triangle']
# --- driehoeken / randen
def area2(a,b,c): return (b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1])
edgecount={}
for t in T:
    for a,b in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])):
        edgecount.setdefault(frozenset((a,b)),[]).append(1)
bnd=[tuple(sorted(e)) for e,c in edgecount.items() if len(c)==1]
checks['driehoeken']=len(T); checks['randranden_uit_topologie']=len(bnd)
checks['randranden_uit_neighbours_65535']=sum(1 for n in D['neighbours'] for x in n if x==65535)
checks['driehoeken_omhoog_(+z-normaal) / totaal']=None
def dseg(p,a,b):
    ax,ay=V[a][:2];bx,by=V[b][:2];dx,dy=bx-ax,by-ay
    t=max(0,min(1,((p[0]-ax)*dx+(p[1]-ay)*dy)/(dx*dx+dy*dy)))
    return math.hypot(p[0]-ax-t*dx,p[1]-ay-t*dy)
def dist_rand(p): return min(dseg(p,a,b) for a,b in bnd)
def inside(p,t):
    a,b,c=[V[i] for i in t]; s=[area2(a,b,p),area2(b,c,p),area2(c,a,p)]
    return all(x>0 for x in s) or all(x<0 for x in s)
checks['driehoeken_omhoog_(+z-normaal) / totaal']=sum(1 for t in T if area2(*[V[i] for i in t])>0)
# --- kandidaten: incentrum per driehoek, score = afstand tot buitenrand
cands=[]
for i,t in enumerate(T):
    a,b,c=[V[k] for k in t]; la=math.dist(b,c);lb=math.dist(a,c);lc=math.dist(a,b)
    per=la+lb+lc
    if per==0: continue
    p=((la*a[0]+lb*b[0]+lc*c[0])/per,(la*a[1]+lb*b[1]+lc*c[1])/per)
    r=abs(area2(a,b,c))/per  # inradius
    # rand-afstand van punt = min(inradius, afstand tot rand van de mesh)
    cands.append(dict(tri=i,verts=t,pt=p,inr=r,rand=dist_rand(p)))
# meubelkandidaten: bekende wereldposities (alleen indicatief, aard onbekend)
props=[tuple(q) for q in BC['roster_first8'][1:]]  # eerste item is verre ref (-2352,-5384)
extra=[tuple(BC['path'][0]),tuple(BC['path'][1])]
def dist_props(pl):
    pw=l2w((pl[0],pl[1],0)); return min(math.hypot(pw[0]-q[0],pw[1]-q[1]) for q in props)
for c in cands: c['d_props']=dist_props(c['pt'])
good=[c for c in cands if c['rand']>=1.0 and c['inr']>=0.8 and inside(c['pt'],T[c['tri']])]
# greedy: eerst verste hoek-punt, dan maximin-afstand
good.sort(key=lambda c:-c['rand'])
pool=[c for c in good]
first=max(pool,key=lambda c:c['pt'][0]); sel=[first]
for _ in range(2):
    sel.append(max((c for c in pool if c not in sel),key=lambda c:min(math.dist(c['pt'],s['pt']) for s in sel)))
# --- onzekerheid
qx,qy,qz=sc  # half-quantum per vertex
yaw_unc=abs(YAW-YAW_PLAN)  # graden verschil tussen afgeronde en plan-yaw
out=[]
for k,c in enumerate(sel,1):
    pl=(c['pt'][0],c['pt'][1]); t=T[c['tri']]
    z_loc=sum(V[i][2] for i in t)/3  # vlak is ~1 mm hellend; Z uit vlakvergelijking op het punt
    a,b,cc=[V[i] for i in t]; A=area2(a,b,cc)
    w0=area2(pl,b,cc)/A; w1=area2(a,pl,cc)/A; w2=area2(a,b,pl)/A
    z_loc=w0*a[2]+w1*b[2]+w2*cc[2]
    pw=l2w((pl[0],pl[1],z_loc)); pw_plan=l2w((pl[0],pl[1],z_loc),YAW_PLAN)
    rr=math.hypot(*[pl[0],pl[1]])
    u_q=math.hypot(qx/2,qy/2)  # kwantisatie vertex
    u_yaw=rr*math.radians(yaw_unc)
    u_org=5e-7*math.sqrt(2)
    out.append(dict(naam=f'T{k}',driehoek_index=c['tri'],vertex_indices=list(t),
      lokaal_m=dict(x=pl[0],y=pl[1],z=z_loc),
      wereld_m=dict(x=pw[0],y=pw[1],z=pw[2]),
      wereld_m_met_plan_yaw=dict(x=pw_plan[0],y=pw_plan[1],z=pw_plan[2]),
      afstand_tot_buitenrand_m=c['rand'],inradius_driehoek_m=c['inr'],
      afstand_tot_dichtstbijzijnde_bekende_prop_m=c['d_props'],
      onzekerheid_m=dict(kwantisatie_vertex_xy_max=u_q,yaw_afronding_195_vs_plan=u_yaw,origin_afronding=u_org,
        z_vlakhelling_op_punt_max=max(zs)-min(zs),totaal_xy_worstcase=u_q+u_yaw+u_org)))
dm=lambda a,b:math.dist(a,b)
checks['onderlinge_afstanden_m']={'T1-T2':dm(sel[0]['pt'],sel[1]['pt']),'T1-T3':dm(sel[0]['pt'],sel[2]['pt']),'T2-T3':dm(sel[1]['pt'],sel[2]['pt'])}
# trial-positie uit bluecheck205 (speler): positie in lokaal en of die binnen de driehoeken valt
tp=w2l(BC['path'][0]); hit=[i for i,t in enumerate(T) if inside(tp,t)]
checks['bluecheck205_pad0_lokaal']=tp; checks['bluecheck205_pad0_in_driehoek']=hit
checks['bluecheck205_pad0_afstand_rand_m']=dist_rand(tp)
checks['blue205_triangle_30_midden_wereld']=None
t30=[V[i] for i in T[30]]; m30=(sum(p[0] for p in t30)/3,sum(p[1] for p in t30)/3,sum(p[2] for p in t30)/3)
checks['blue205_triangle_30_zwaartepunt_lokaal']=m30; checks['blue205_triangle_30_zwaartepunt_wereld']=l2w(m30)
checks['blue205_triangle_30_mesh_z_berekend']=l2w(m30)[2]
checks['blue205_triangle_30_mesh_z_verschil_m']=abs(l2w(m30)[2]-B205['mesh_z'])
checks['roundtrip_max_fout_m']=max(math.dist(w2l(l2w(v)),v) for v in V)
res=dict(heading_deg_clockwise=HEADING, yaw_deg_ccw=YAW, bron=['gta6-cruiseschipmod/docs/schijnvloer-bound-voorstel.json','gta6-cruiseschipmod/docs/stuurhutvloer-geheugenpatch-plan.json','openleonida-mcp/docs/metingen/blue205.json','openleonida-mcp/docs/metingen/bluecheck205.json'],
  formules=dict(lokaal='v = vertex_centre + i16*vertex_scale',wereld='w = origin + Rz(yaw)*v, Rz tegen de klok in (standaard 2D-rotatie); 165° tegen de klok in voor koers 195°',
   oriëntatie_check='ship_transform_point en bridge_surface_survey.py; oud plan-centrum niet als ijkpunt gebruikt'),
  checks=checks,testpunten=out,
  voorbehouden=['Koersconventie van ship_steer.c. Het oude plan-centrum wijkt af. Geen live verificatie van de meshoriëntatie.',
   'Meubels: geen meubellijst gevonden; alleen de eerste 7 van 12 roster-posities (bluecheck205) zijn gebruikt als indicatieve props, hun aard/afmeting is onbekend. Afstand tot meubels is dus NIET gegarandeerd.',
   'Het lokale vlak is vrijwel vlak (z-spreiding ~1 mm); het gebonden voorstel is OFFLINE en dat de blauwe materiaal-/render-vloer exact gelijk is aan dit bound-voorstel is niet geverifieerd (original_blue_material_verified=false).',
   'Geen live toets; punten zijn niet in-game bevestigd.'])
json.dump(res,open(pathlib.Path(__file__).with_name('vloer_testpunten.json'),'w'),indent=2,ensure_ascii=False)
print(json.dumps(res,indent=1,ensure_ascii=False))