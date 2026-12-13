#include "../src/ship_vehicle.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void){
 double angles[]={0,45,90,180,270,359};
 for(int i=0;i<6;i++){
  double h=angles[i],r=h*acos(-1)/180,x=sin(r),y=cos(r);
  ShipPoint b={29*x,29*y,0},a={-29*x,-29*y,0},seat={20.4*x,20.4*y,5.1};
  ShipVehicle v;assert(ship_vehicle_init(&v,b,a,seat,seat,h,1));
  for(int j=0;j<40;j++)assert(ship_vehicle_step_flatdeck(&v,1,0x10,.25));
  assert(fabs(v.pose.x*y-v.pose.y*x)<.001 && v.pose.x*x+v.pose.y*y>17);
  for(int j=0;j<40;j++)assert(ship_vehicle_step_flatdeck(&v,1,0x30,.25));
  double t=v.pose.heading*acos(-1)/180;
  assert(fabs(v.seat.x-v.pose.x-20.4*sin(t))<.001 && fabs(v.seat.y-v.pose.y-20.4*cos(t))<.001);
  assert(!ship_vehicle_step_flatdeck(&v,2,0x10,.25)&&v.pose.speed==0);
  double start=v.pose.x*sin(t)+v.pose.y*cos(t);
  for(int j=0;j<40;j++)assert(ship_vehicle_step_flatdeck(&v,1,0x40,.25));
  assert(v.pose.x*sin(t)+v.pose.y*cos(t)<start-5);
 }
 puts("6 bearings forward, turn, seat, occupancy and reverse OK");
}
