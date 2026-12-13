#include "ship_vehicle.h"

static int resolve(ShipVehicle *v) {
    ShipPoint f;
    if (!ship_transform_point(&v->berth,&v->pose,&v->bow0,&v->bow) ||
        !ship_transform_point(&v->berth,&v->pose,&v->stern0,&v->stern) ||
        !ship_transform_point(&v->berth,&v->pose,&v->seat0,&v->seat) ||
        !ship_transform_point(&v->berth,&v->pose,&v->floor0,&f)) return 0;
    v->floor=(ShipSteerState){f.x,f.y,f.z,v->pose.heading,v->pose.speed};
    return 1;
}

int ship_vehicle_init(ShipVehicle *v, ShipPoint b, ShipPoint s, ShipPoint f, ShipPoint seat,
                      double yaw, unsigned wheel) {
    double dx=b.x-s.x,dy=b.y-s.y;
    if (!v || !wheel || !(dx*dx+dy*dy>=1)) return 0;
    ShipVehicle n={.bow0=b,.stern0=s,.floor0=f,.seat0=seat,.wheel=wheel};
    n.berth=n.pose=(ShipSteerState){(b.x+s.x)/2,(b.y+s.y)/2,(b.z+s.z)/2,yaw,0};
    if (!resolve(&n)) return 0;
    n.previous_floor=n.floor;
    *v=n;
    return 1;
}

static int advance(ShipVehicle *v,unsigned occupant,unsigned pad,double dt,int forward_y) {
    if (!v || !v->wheel) return 0;
    ShipVehicle n=*v;
    n.previous_floor=v->floor;
    if (occupant!=v->wheel) {
        v->previous_floor=v->floor;
        v->pose.speed=v->floor.speed=0;
        return 0;
    }
    /* Preserve acceleration/braking; use a wider turn than the small-boat preset.
       0.25 degrees per metre is a tuning choice, not measured handling. */
    if (!(forward_y ? bridge_drive : bridge_drive_drawable)(&n.pose,v->wheel,occupant,pad,0,dt)) return 0;
    double delta=n.pose.heading-v->pose.heading;
    if (delta>180) delta-=360;
    if (delta< -180) delta+=360;
    double turn=delta*(0.25/6.0);
    ShipSteerState a=v->pose,b=a;
    a.heading=180+delta/2;
    b.heading=180+turn/2;
    ShipPoint p={n.pose.x,n.pose.y,n.pose.z};
    if (!ship_transform_point(&a,&b,&p,&p)) return 0;
    n.pose.x=p.x; n.pose.y=p.y;
    n.pose.heading=v->pose.heading+turn;
    if (n.pose.heading<0) n.pose.heading+=360;
    if (n.pose.heading>=360) n.pose.heading-=360;
    if (!resolve(&n)) return 0;
    *v=n;
    return 1;
}

int ship_vehicle_step(ShipVehicle *v,unsigned occupant,unsigned pad,double dt) {
    return advance(v,occupant,pad,dt,0);
}
int ship_vehicle_step_flatdeck(ShipVehicle *v,unsigned occupant,unsigned pad,double dt) {
    return advance(v,occupant,pad,dt,1);
}

int ship_vehicle_contact(const ShipVehicle *v,const ShipPoint *mesh,unsigned count,
                         const unsigned *ids,unsigned n,ShipPoint from,ShipPoint to,BridgeContact *hit) {
    return v && v->wheel && bridge_sweep(mesh,count,ids,n,&v->previous_floor,&v->floor,from,to,hit);
}
