#include "../src/ship_bridge.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void){
 ShipPoint v[]={{0,0,0},{1,0,0},{0,1,.01}};
 unsigned idx[]={0,1,2}; double z=0;
 assert(bridge_surface(v,3,idx,3,.25,.5,&z));
 assert(z>.00499 && z<.00501);
 assert(!bridge_surface(v,3,idx,3,.9,.9,&z));
 ShipSteerState a={10,20,3,0,0},b={11,20,3,90,0};
 ShipPoint from={10.25,20.5,4.005},to={11.5,19.75,2.005};
 BridgeContact hit;
 assert(bridge_sweep(v,3,idx,3,&a,&b,from,to,&hit));
 assert(fabs(hit.fraction-.5)<1e-6 && hit.face==0);
 assert(fabs(hit.world.x-11.5)<1e-6 && fabs(hit.world.y-19.75)<1e-6);
 assert(fabs(hit.world.z-3.005)<1e-6);
 assert(!bridge_sweep(v,3,idx,3,&b,&a,to,from,&hit));
 assert(!bridge_sweep(v,3,idx,3,&a,&a,(ShipPoint){10.9,20.9,4},(ShipPoint){10.9,20.9,2},&hit));
 /* Exactly resting feet do not cross the plane downward. Keep support
    during a turn, including a walk across a shared triangle edge. */
 ShipPoint deck[]={{0,0,0},{10,0,0},{0,10,0},{10,10,0}};
 unsigned faces[]={0,1,2,1,3,2};
 ShipPoint rest={18,21,3}, carried={12,12,3}, walked={14,12,3};
 assert(bridge_sweep(deck,4,faces,6,&a,&b,rest,carried,&hit));
 assert(fabs(hit.world.x-12)<1e-6 && fabs(hit.world.y-12)<1e-6);
 assert(bridge_sweep(deck,4,faces,6,&a,&b,rest,walked,&hit));
 assert(hit.face==1 && fabs(hit.local.x-8)<1e-6 && fabs(hit.local.y-3)<1e-6);
 assert(!bridge_sweep(deck,4,faces,6,&a,&b,rest,(ShipPoint){23,12,3},&hit));
 assert(!bridge_sweep(deck,4,faces,6,&a,&b,rest,(ShipPoint){14,12,3.01},&hit));
 idx[2]=3; assert(!bridge_surface(v,3,idx,3,.1,.1,&z));
 ShipSteerState s={0,0,0,0,0};
 assert(!bridge_drive(&s,7,8,0x10,0,.1));
 assert(!bridge_drive(&s,7,0,0x10,0,.1));
 assert(!bridge_drive(&s,7,7,0x10,1,.1));
 assert(s.speed==0 && s.y==0);
 assert(bridge_drive(&s,7,7,0x30,0,.1));
 assert(s.speed>0 && s.y>0 && s.heading>0);
 assert(!bridge_drive(&s,7,0,0x10,0,.1) && s.speed==0);
 assert(bridge_drive(&s,7,7,0x40,0,.1) && s.speed<0);
 /* The bridge mesh points along local +X, not the helm's +Y. */
 ShipSteerState mesh={228.602295,-260.785034,31.912552,195,0};
 assert(bridge_drive_drawable(&mesh,7,7,0x10,0,.2));
 assert(fabs(mesh.x-228.602295+.02*cos(M_PI/12))<1e-7);
 assert(fabs(mesh.y+260.785034-.02*sin(M_PI/12))<1e-7);
 assert(mesh.heading==195 && mesh.z==31.912552);
 assert(!bridge_drive_drawable(&mesh,7,8,0x10,0,.2) && mesh.speed==0);
 assert(bridge_drive_drawable(&mesh,7,7,0x40,0,.2));
 assert(fabs(mesh.x-228.602295)<1e-7 && fabs(mesh.y+260.785034)<1e-7);
 mesh.heading=270;mesh.speed=0;
 assert(bridge_drive_drawable(&mesh,7,7,0x30,0,.2) && mesh.heading>270 && mesh.heading<271);
 puts("bridge tests passed");
}
