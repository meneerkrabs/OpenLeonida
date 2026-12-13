"""Offline geometry regression. Pass the bound proposal JSON and compiled bridge library. No console proof."""
import json, math, sys
with open(sys.argv[1]) as f: D=json.load(f)
sc, ce = D['vertex_scale'], D['vertex_centre']
V = [tuple(ce[k] + v[k]*sc[k] for k in range(3)) for v in D['vertices_i16']]
T = D['triangles']
import ctypes as C,sys
D=C.c_double;U=C.c_uint;P=D*3
vs=(P*len(V))(*(P(*q) for q in V));ix=sum([list(t) for t in T],[]);ids=(U*len(ix))(*ix)
class Point(C.Structure):
    _fields_=[('x',D),('y',D),('z',D)]
class Pose(C.Structure):
    _fields_=[('x',D),('y',D),('z',D),('yaw',D),('speed',D)]
class Contact(C.Structure):
    _fields_=[('local',Point),('world',Point),('fraction',D),('face',U)]
sweep=C.CDLL(sys.argv[2]).bridge_sweep
sweep.argtypes=[C.POINTER(P),U,C.POINTER(U),U,C.POINTER(Pose),C.POINTER(Pose),Point,Point,C.POINTER(Contact)]
pose=Pose(228.602295,-260.785034,31.912552,195,0)

def world(t,p):
 x,y,z=[sum(V[i][j] for i in t)/3 for j in range(3)];a=math.radians(-p.yaw);return Point(p.x+math.cos(a)*x-math.sin(a)*y,p.y+math.sin(a)*x+math.cos(a)*y,p.z+z)
for nxt in [pose,Pose(pose.x+.2,pose.y+.1,pose.z,196,0)]:
 for mode in ('idle','walk'):
  hits=bad=0
  for i,t in enumerate(T):
   for j,u in enumerate(T):
    if not (i==j if mode=='idle' else len(set(t)&set(u))==2):continue
    h=Contact();a,b=world(t,pose),world(u,nxt);ok=sweep(vs,len(V),ids,len(ix),C.byref(pose),C.byref(nxt),a,b,C.byref(h));hits+=1;bad+=int(not ok or h.face!=j or math.hypot(h.world.x-b.x,h.world.y-b.y)>.001)
  print(nxt.yaw,mode,hits,bad)
  assert hits and bad==0
