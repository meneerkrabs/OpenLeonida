#pragma once
#include "ship_bridge.h"
/* Kinematic state, not an engine handle. All headings are drawable yaw CW. */
typedef struct {
    ShipSteerState berth, pose, floor, previous_floor;
    ShipPoint bow0, stern0, seat0, floor0, bow, stern, seat;
    unsigned wheel;
} ShipVehicle;
int ship_vehicle_init(ShipVehicle*,ShipPoint,ShipPoint,ShipPoint,ShipPoint,double,unsigned);
int ship_vehicle_step(ShipVehicle*,unsigned,unsigned,double);
/* Flatdeck: heading is the bearing of local +Y. Existing step uses +X. */
int ship_vehicle_step_flatdeck(ShipVehicle*,unsigned,unsigned,double);
int ship_vehicle_contact(const ShipVehicle *v,const ShipPoint *mesh,unsigned count,
                         const unsigned *ids,unsigned n,ShipPoint from,ShipPoint to,BridgeContact *hit);
