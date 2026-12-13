#pragma once
#include "ship_steer.h"
/* Feet in world coordinates, poses of the original drawable, clockwise yaw. */
typedef struct { ShipPoint local,world; double fraction; unsigned face; } BridgeContact;
int bridge_sweep(const ShipPoint*,unsigned,const unsigned*,unsigned,
 const ShipSteerState*,const ShipSteerState*,ShipPoint,ShipPoint,BridgeContact*);
/* Use with the same clockwise local +X drawable pose as bridge_sweep. */
int bridge_drive_drawable(ShipSteerState*,unsigned,unsigned,unsigned,int,double);
int bridge_drive(ShipSteerState*,unsigned,unsigned,unsigned,int,double);
int bridge_surface(const ShipPoint*,unsigned,const unsigned*,unsigned,double,double,double*);
