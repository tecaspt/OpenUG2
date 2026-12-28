/* Player coast after a successful finish. The host owns the race clock,
 * collision/support checks and the lifetime of the borrowed route. */
#ifndef OPENUG2_FINISH_ROLL_H
#define OPENUG2_FINISH_ROLL_H
#include "ai.h"
#include "world.h"
#include <math.h>
#include <string.h>

/* Coast and braking values follow the project's presentation policy. */
#define FINISH_ROLL_COAST_S 1.2f
#define FINISH_ROLL_BRAKE .45f
#define FINISH_ROLL_STOP_MPS .6f
/* Bound the motion even when a tournament is still waiting for its field. */
#define FINISH_ROLL_LIMIT_S 3.0

typedef struct {
    int live, joined, stopped;
    double seconds;
    float lane;
    AiDrive line;
} FinishRoll;

typedef struct {
    int active, handbrake, straight;
    float throttle, brake, steer;
} FinishRollInput;

/* Keep the finish position independent of the short motion before results.
 * The route itself belongs to the event. Clear this object before rebinding it. */
typedef struct {
    FinishRoll roll;
    int recorded, segment;
    float pos[3], heading, half;
} FinishCrossing;

static inline void finish_roll_record(FinishCrossing *crossing, const WRace *race,
                                       int gate, const float pos[3], float heading) {
    if (!crossing || crossing->recorded || !race || !race->active || !race->finished ||
        race->failed || gate < 0 || gate >= race->ngate || gate >= WORLD_MAXGATE ||
        !pos || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2]) || !isfinite(heading)) return;
    const WGate *line = &race->gate[gate];
    crossing->recorded = 1;
    crossing->segment = line->course_segment > 0 ? line->course_segment - 1 : -1;
    crossing->half = line->half;
    memcpy(crossing->pos, pos, sizeof crossing->pos);
    crossing->heading = heading;
}

/* Before rollout, a finished player waited at the line with zero speed.
 * Preserve that input while the remaining field finishes racing. */
static inline void finish_roll_field_player(const FinishCrossing *crossing, AiCar *player) {
    if(!crossing || !crossing->recorded || !player)return;
    memcpy(player->pos,crossing->pos,sizeof crossing->pos);
    player->head=crossing->heading;
    player->vel[0]=player->vel[1]=player->spd=0;
}

typedef struct {
    const AiCar *cars;
    const int *present;
    int count;
} FinishRollField;

/* Probe each quarter-metre of the requested tick without applying any
 * contact response to the live car or its ride state. */
static inline int finish_roll_clear(const AiTrafficWorld *world,const VehicleWheelConfig *wheel,
        const float bb[6],float body_ride,const PhysRideState *ride,const float from[3],
        float old_heading,const float to[3],float heading,const FinishRollField *field) {
    if(field && (field->count<0 || field->count>N_WORLD_AI ||
       (field->count && (!field->cars || !field->present))))return 0;
    if(!world || !world->scene || !world_ground_grid_matches(world->scene) || !wheel || !bb || !ride || !from || !to ||
       !isfinite(body_ride) || !isfinite(old_heading) || !isfinite(heading) ||
       !isfinite(wheel->front_axle) || !isfinite(wheel->rear_axle) ||
       !isfinite(wheel->front_track) || !isfinite(wheel->rear_track) ||
       wheel->front_track<=0 || wheel->rear_track<=0 || ride->contact_mask!=15 ||
       world->nobst<0 || (world->nobst && (!world->obst || !world->obstsrc)))return 0;
    for(int i=0;i<3;i++)if(!isfinite(from[i]) || !isfinite(to[i]))return 0;
    for(int i=0;i<6;i++)if(!isfinite(bb[i]))return 0;
    if(bb[0]>=bb[3] || bb[1]>=bb[4] ||
       !isfinite(ride->z) || !isfinite(ride->vz) || !isfinite(ride->pitch) || !isfinite(ride->roll))return 0;
    for(int i=0;i<4;i++)if(!isfinite(ride->compression[i]))return 0;
    float dx=to[0]-from[0],dy=to[1]-from[1],distance=hypotf(dx,dy);
    if(!isfinite(distance) || distance>PHYS_MAXSPD*2 || fabsf(to[2]-from[2])>PHYS_MAXSPD*2)return 0;
    float angle=atan2f(sinf(heading-old_heading),cosf(heading-old_heading));
    if(!isfinite(angle))return 0;
    float bx=fmaxf(fabsf(bb[0]),fabsf(bb[3])),by=fmaxf(fabsf(bb[1]),fabsf(bb[4]));
    float body_radius=hypotf(bx,by);
    float front=hypotf(wheel->front_axle,wheel->front_track*.5f);
    float rear=hypotf(wheel->rear_axle,wheel->rear_track*.5f);
    float travel=distance+fabsf(angle)*fmaxf(body_radius,fmaxf(front,rear));
    if(!isfinite(travel) || travel>16*PHYS_MAXSPD)return 0;
    int steps=(int)ceilf(travel/.25f);if(steps<1)steps=1;
    AiCar body={.half_length=(bb[3]-bb[0])*.5f,.half_width=(bb[4]-bb[1])*.5f,
                .height=bb[5]-bb[2]};
    for(int k=0;k<=steps;k++) {
        float t=(float)k/steps,h=old_heading+angle*t;
        float p[3]={from[0]+t*dx,from[1]+t*dy,from[2]+t*(to[2]-from[2])};
        if(field) {
            memcpy(body.pos,p,sizeof p);body.head=h;
            for(int j=0;j<field->count;j++)if(field->present[j]) {
                PhysCarObservation contact;
                if(phys_car_observe(&body,&field->cars[j],&contact) && contact.overlapping)return 0;
            }
        }
        float vel[2]={0,0};
        PhysRideState probe=*ride;probe.z+=p[2]-from[2];
        PhysRideSupport support={0};
        for(int i=0;i<4;i++) {
            support.ax[i]=i<2?wheel->front_axle:wheel->rear_axle;
            support.ay[i]=(i&1?-1.f:1.f)*(i<2?wheel->front_track:wheel->rear_track)*.5f;
        }
        WGroundHit hit[4];
        if(world_ride_gather(world->scene,p,h,vel,h,&probe,&support,hit,NULL,NULL)!=4)return 0;
        for(int i=0;i<4;i++)if(hit[i].cat!=WSURF_ROAD)return 0;
        float lo=p[2]+body_ride+bb[2],hi=p[2]+body_ride+bb[5];
        if(hi-lo<.5f)hi=lo+1.5f;
        if(world->nobst && collide_body_walls_preview(p,vel,h,bb,world->obst,world->obstz,
                world->nobst,lo,hi,world->scene,world->obstsrc))return 0;
        if(world_body_wall_push(world->scene,p,vel,h,bb,lo,hi,NULL))return 0;
    }
    return 1;
}

/* Seed from the host's finish segment. Never search an overlapping course
 * for a different segment. Direction is relative to the supplied path order. */
static inline int finish_roll_join(FinishRoll *r,const N2Path *path,int segment,int direction,
                                   const float pos[3],float heading,float corridor) {
    if(!ai_drive_route_valid(path) || !pos || segment<0 || segment>=path->n-1 ||
       (direction!=1 && direction!=-1) || !isfinite(pos[0]) || !isfinite(pos[1]) ||
       !isfinite(heading) || !isfinite(corridor) || corridor<0 || corridor>60) return 0;
    float dx=path->xy[2*segment+2]-path->xy[2*segment];
    float dy=path->xy[2*segment+3]-path->xy[2*segment+1];
    float length=hypotf(dx,dy), t=((pos[0]-path->xy[2*segment])*dx+
                                   (pos[1]-path->xy[2*segment+1])*dy)/(length*length);
    t=fmaxf(0,fminf(1,t));
    float x=path->xy[2*segment]+t*dx,y=path->xy[2*segment+1]+t*dy;
    float error=hypotf(pos[0]-x,pos[1]-y);
    float dot=direction*(dx*cosf(heading)+dy*sinf(heading))/length;
    if(error>corridor || dot<.5f)return 0;
    float total=0,at=0;
    for(int i=0;i<path->n-1;i++) {
        float len=hypotf(path->xy[2*i+2]-path->xy[2*i],path->xy[2*i+3]-path->xy[2*i+1]);
        if(i<segment)at+=len;
        total+=len;
    }
    at+=t*length;
    AiDrive *d=&r->line;
    memset(d,0,sizeof *d);
    d->path=path;d->segment=segment;d->direction=direction;d->length=total;
    d->start=d->progress=d->checkpoint=direction>0?at:total-at;
    d->error=error;d->error_limit=fmaxf(12,corridor);
    d->loop=hypotf(path->xy[0]-path->xy[2*path->n-2],
                   path->xy[1]-path->xy[2*path->n-1])<.01f;
    r->lane=direction*(-(pos[0]-x)*dy+(pos[1]-y)*dx)/length;
    return 1;
}

/* Call once per physics tick. Speed is signed m/s and dt is seconds. The
 * host supplies the finish segment/direction only on entry and must reset the
 * helper before replacing the borrowed path. supported means the next motion
 * has usable road and clearance; when false the host must also retain the last
 * safe pose. With no valid route the result requests a supported straight coast.
 * A stopped car stays parked until wanted becomes zero. */
static inline FinishRollInput finish_roll_step(FinishRoll *r,int wanted,const N2Path *path,
        int segment,int direction,const float pos[3],float heading,float speed_mps,
        float corridor,float dt,int supported) {
    FinishRollInput out={0};
    if(!r)return out;
    if(!wanted){memset(r,0,sizeof *r);return out;}
    out.active=1;
    if(!r->live) {
        r->live=1;
        r->joined=finish_roll_join(r,path,segment,direction,pos,heading,corridor)?1:-1;
    }
    if(!pos || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(heading) ||
       !isfinite(speed_mps) || !isfinite(dt) || dt<=0 || !supported ||
       speed_mps<=FINISH_ROLL_STOP_MPS || r->seconds+dt>FINISH_ROLL_LIMIT_S+1e-6) r->stopped=1;
    if(r->stopped){out.handbrake=1;return out;}
    r->seconds+=dt;
    if(r->seconds>=FINISH_ROLL_COAST_S)out.brake=FINISH_ROLL_BRAKE;
    out.straight=1;
    if(r->joined>0 && r->line.path==path) {
        ai_drive_step(&r->line,pos,heading,speed_mps/PHYS_TICKRATE);
        r->line.stalled=0;
        if(!r->line.failed && !r->line.finished &&
           (r->line.loop || r->line.length-r->line.progress>=15)) {
            float h=r->line.target_heading;
            float x=r->line.target[0]-sinf(h)*r->lane;
            float y=r->line.target[1]+cosf(h)*r->lane;
            float angle=atan2f(y-pos[1],x-pos[0])-heading;
            angle=atan2f(sinf(angle),cosf(angle));
            out.steer=fmaxf(-1,fminf(1,angle/.5f));
            out.straight=0;
        }
    } else if(r->joined>0) {
        r->stopped=out.handbrake=1;
        out.brake=0;
    }
    return out;
}
#endif
