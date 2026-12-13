#include "ship_vehicle.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static double dist(ShipPoint a,ShipPoint b){return hypot(a.x-b.x,a.y-b.y);}
int main(void){
 ShipPoint bow={209.814972,-254.35878,8.859581},stern={457.745911,-320.791718,8.113301};
 ShipPoint floor_origin={228.602295,-260.785034,31.912552},seat={221.01,-255.52,31.91};
 ShipVehicle v={0};
 assert(ship_vehicle_init(&v,bow,stern,floor_origin,seat,195,1));
 assert(!ship_vehicle_step(&v,0,0x10,.25));
 for(int i=0;i<8;i++)assert(ship_vehicle_step(&v,1,0x10,.25));
 assert(fabs(dist(v.bow,bow)-2)<.0001 && v.bow.x<bow.x);
 assert(fabs(dist(v.seat,seat)-2)<.0001);
 for(int i=0;i<8;i++)assert(ship_vehicle_step(&v,1,0x30,.25));
 assert(v.pose.heading>195 && v.pose.heading<197);
 assert(fabs(dist(v.bow,v.stern)-dist(bow,stern))<.0001);
 assert(fabs(dist(v.seat,v.bow)-dist(seat,bow))<.0001);
 for(int i=0;i<16;i++)assert(ship_vehicle_step(&v,1,0x40,.25));
 assert(v.pose.speed<0);
 ShipPoint mesh[]={{0,0,0},{2,0,0},{0,2,0}},local={.5,.5,0},from,to;
 unsigned ids[]={0,1,2};BridgeContact hit;ShipSteerState zero={0};
 assert(ship_transform_point(&zero,&v.previous_floor,&local,&from));
 assert(ship_transform_point(&zero,&v.floor,&local,&to));
 assert(ship_vehicle_contact(&v,mesh,3,ids,3,from,to,&hit));
 assert(dist(hit.world,to)<.001);
 local.x=4;
 assert(ship_transform_point(&zero,&v.floor,&local,&to));
 assert(!ship_vehicle_contact(&v,mesh,3,ids,3,from,to,&hit));
 puts("vehicle: forward, turn, reverse, rigid seat OK");
}
