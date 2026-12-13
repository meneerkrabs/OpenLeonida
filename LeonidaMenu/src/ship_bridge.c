#include "ship_bridge.h"
int bridge_sweep(const ShipPoint *v,unsigned nv,const unsigned *ix,unsigned n,
 const ShipSteerState *prev,const ShipSteerState *next,ShipPoint from,ShipPoint to,BridgeContact *out){
    const ShipSteerState origin={0};
    ShipPoint p,q;
    if (!v || !ix || !out || n%3 || n>1000000 ||
        !ship_transform_point(prev,&origin,&from,&p) ||
        !ship_transform_point(next,&origin,&to,&q)) return 0;
    /* Intersect the foot segment in the moving mesh frame, earliest downward
       crossing only. world is the contact carried to the end of the tick. */
    BridgeContact best={.fraction=2};
    for (unsigned i=0;i<n;i+=3){
        if (ix[i]>=nv || ix[i+1]>=nv || ix[i+2]>=nv) return 0;
        ShipPoint a=v[ix[i]], b=v[ix[i+1]], c=v[ix[i+2]];
        double nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
        double ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
        double nz=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        if (!(nz>1e-10)) continue;
        double start=nx*(p.x-a.x)+ny*(p.y-a.y)+nz*(p.z-a.z);
        double end=nx*(q.x-a.x)+ny*(q.y-a.y)+nz*(q.z-a.z);
        if (!(start>=0 && end<=0 && start>end)) continue;
        double t=start/(start-end);
        ShipPoint local={p.x+t*(q.x-p.x),p.y+t*(q.y-p.y),0};
        if (t<best.fraction && bridge_surface(v,nv,ix+i,3,local.x,local.y,&local.z)){
            best.local=local; best.face=i/3; best.fraction=t;
        }
    }
    /* Resting contact is not a downward crossing. Require BOTH endpoints
       on the existing mesh; no extension across a missing endpoint.
       One millimetre tolerance for float roundoff, not a step height. */
    double z0;
    if (bridge_surface(v,nv,ix,n,p.x,p.y,&z0) &&
        p.z>=z0-.001 && p.z<=z0+.001){
        /* A seam can intersect at t=0. Prefer supported destination
           over that stale starting contact. */
        BridgeContact end_hit={.fraction=2};
        for (unsigned i=0;i<n;i+=3){
            double z1;
            if (bridge_surface(v,nv,ix+i,3,q.x,q.y,&z1) &&
                q.z>=z1-.001 && q.z<=z1+.001 &&
                (end_hit.fraction>1 || z1>end_hit.local.z)){
                end_hit.local=(ShipPoint){q.x,q.y,z1};
                end_hit.face=i/3; end_hit.fraction=1;
            }
        }
        if (end_hit.fraction==1) best=end_hit;
    }
    if (best.fraction>1 || !ship_transform_point(&origin,next,&best.local,&best.world)) return 0;
    *out=best;
    return 1;
}
/* Intersect the actual upward-facing indexed mesh, not its bounding rectangle. */
int bridge_surface(const ShipPoint *v,unsigned nv,const unsigned *ix,unsigned n,
                   double x,double y,double *z){
    if (!v || !ix || !z || n%3 || n>1000000) return 0;
    int found=0;
    double top=0;
    for (unsigned i=0;i<n;i+=3){
        if (ix[i]>=nv || ix[i+1]>=nv || ix[i+2]>=nv) return 0;
        ShipPoint a=v[ix[i]],b=v[ix[i+1]],c=v[ix[i+2]];
        double ux=b.x-a.x,uy=b.y-a.y,vx=c.x-a.x,vy=c.y-a.y;
        double det=ux*vy-uy*vx;
        if (!(det>1e-10)) continue;
        double u=((x-a.x)*vy-(y-a.y)*vx)/det;
        double w=((y-a.y)*ux-(x-a.x)*uy)/det;
        if (!(u>=-1e-8 && w>=-1e-8 && u+w<=1.00000001)) continue;
        double hit=a.z+u*(b.z-a.z)+w*(c.z-a.z);
        if (hit>-1e6 && hit<1e6 && (!found || hit>top)){found=1;top=hit;}
    }
    if (found) *z=top;
    return found;
}

/* Seat IDs are nonzero and must come from an occupancy check, not proximity. */
int bridge_drive(ShipSteerState *s,unsigned wheel,unsigned occupied,unsigned pad,
                 int blocked,double dt){
    if (!s) return 0;
    if (!wheel || occupied!=wheel || blocked){s->speed=0;return 0;}
    ShipSteerInput in={!!(pad&0x10)-!!(pad&0x40),
                       !!(pad&0x20)-!!(pad&0x80),(pad&0x50)==0x50};
    return ship_steer_step(s,in,dt);
}

int bridge_drive_drawable(ShipSteerState *pose,unsigned wheel,unsigned occupied,
                          unsigned pad,int blocked,double dt){
    if (!pose) return 0;
    if (!wheel || occupied!=wheel || blocked){pose->speed=0;return 0;}
    if (!(pose->heading>=0 && pose->heading<360)) return 0;
    ShipSteerState helm=*pose;
    /* At berth: world yaw 165 CCW = mesh 195 CW = bow bearing 285 CW. */
    helm.heading+=90;
    if (helm.heading>=360) helm.heading-=360;
    if (!bridge_drive(&helm,wheel,occupied,pad,blocked,dt)) return 0;
    helm.heading-=90;
    if (helm.heading<0) helm.heading+=360;
    *pose=helm;
    return 1;
}
