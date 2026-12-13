import json,struct,collections
import sys
b=open(sys.argv[1],'rb').read();n=struct.unpack_from('<I',b,12)[0];g=json.loads(b[20:20+n]);data=b[28+n:]
def values(i):
 a=g['accessors'][i];v=g['bufferViews'][a['bufferView']];f={5126:'<3f',5123:'<H',5125:'<I'}[a['componentType']];return [struct.unpack_from(f,data,v.get('byteOffset',0)+a.get('byteOffset',0)+j*v.get('byteStride',struct.calcsize(f))) for j in range(a['count'])]
import ctypes as C,os,math
f=C.CDLL(sys.argv[2]).bridge_surface
D=C.c_double;U=C.c_uint;P=D*3
f.argtypes=[C.POINTER(P),U,C.POINTER(U),U,D,D,C.POINTER(D)]
p=next(m for m in g['meshes'] if m['name']=='Schijnvloer')['primitives'][0];v=values(p['attributes']['POSITION']);ix=values(p['indices']);vs=(P*len(v))(*(P(*q) for q in v));ids=(U*len(ix))(*(k for k, in ix));print(len(v),len(ix)//3)
for name,x,y in [('port',220.075,-259.005),('starboard',221.010,-255.516),('lift',225,-258.43),('lobby',253,-265.9)]:
 a=math.radians(165);dx=x-228.602295;dy=y+260.785034;z=D();ok=f(vs,len(v),ids,len(ix),math.cos(a)*dx+math.sin(a)*dy,-math.sin(a)*dx+math.cos(a)*dy,C.byref(z));print(name,ok,z.value+31.912552 if ok else None);assert bool(ok)==(name!='lobby')
# Replay a measured PS5 fall, not a live game test. Coordinates are foot estimates.
class Point(C.Structure):
    _fields_=[('x',D),('y',D),('z',D)]
class Pose(C.Structure):
    _fields_=[('x',D),('y',D),('z',D),('yaw',D),('speed',D)]
class Contact(C.Structure):
    _fields_=[('local',Point),('world',Point),('fraction',D),('face',U)]
sweep=C.CDLL(sys.argv[2]).bridge_sweep
sweep.argtypes=[C.POINTER(P),U,C.POINTER(U),U,C.POINTER(Pose),C.POINTER(Pose),Point,Point,C.POINTER(Contact)]
pose=Pose(228.602295,-260.785034,31.912552,195,0)
def check(a,b):
    hit=Contact()
    ok=sweep(vs,len(v),ids,len(ix),C.byref(pose),C.byref(pose),a,b,C.byref(hit))
    return hit if ok else None
if len(sys.argv)>3:
    with open(sys.argv[3]) as inp: rec=json.load(inp)['probe']
    offset=16.79-15.762
    def foot(q):return Point(q[0],q[1],q[2]-offset)
    a,b=foot(rec['target']),foot(rec['positions'][0])
    hit=check(a,b)
    assert hit and abs(hit.world.z-30.6284)<.002
    assert not check(b,a)
    print('offline chord only:',hit.face,hit.world.x,hit.world.y,hit.world.z)
    a0=math.radians(165)
    for i in range(0,len(ix),3):
        x,y,z=[sum(v[ix[k][0]][axis] for k in range(i,i+3))/3 for axis in range(3)]
        wx=pose.x+math.cos(a0)*x-math.sin(a0)*y
        wy=pose.y+math.sin(a0)*x+math.cos(a0)*y
        face=check(Point(wx,wy,pose.z+z+.1),Point(wx,wy,pose.z+z-.1))
        assert face and abs(face.world.z-pose.z-z)<.001, i//3
    print('mesh centroid checks:',len(ix)//3)
