#ifndef OPENUG2_RACE_H
#define OPENUG2_RACE_H
#include <stdint.h>
#include <math.h>
#include "race_rules.h"
enum { N2_RACE_UNKNOWN, N2_RACE_CIRCUIT, N2_RACE_SPRINT, N2_RACE_DRAG,
       N2_RACE_DRIFT, N2_RACE_STREETX, N2_RACE_URL };
typedef struct { char name[64]; uint32_t flags; int length, kind, downhill, allows_reverse, area, point_to_point;
    int intro_type; /* GLOBALB record +0xf6, race-intro selector */ int hidden; /* +0x88: dyno and tuning tracks, never in a track list */
    int8_t traffic_count[4][2]; /* track density, indexed by level and direction */
    int traffic_valid;
    float traffic_start_distance[2], traffic_start_spacing[2];
    float traffic_oncoming_share[4]; /* indexed by density */
    int traffic_skip_start_forward, traffic_placement_valid;
} N2EventInfo;
static inline const char *n2_race_name(int kind) {
    static const char *names[]={"Unknown", "Circuit", "Sprint", "Drag", "Drift", "Street X", "URL"};
    return kind>=0 && kind<=N2_RACE_URL ? names[kind] : names[0];
}
static inline int race_ranks_by_time(int kind) {
    return kind==N2_RACE_CIRCUIT || kind==N2_RACE_SPRINT || kind==N2_RACE_DRAG ||
           kind==N2_RACE_STREETX || kind==N2_RACE_URL;
}
/* A multiplayer Drift field needs the same gate geometry in both
 * views even though it ranks drivers by points. */
static inline int race_uses_shared_course(int kind) {
    return race_ranks_by_time(kind) || kind==N2_RACE_DRIFT;
}
static inline int race_has_traffic(int kind,int downhill) {
    return kind==N2_RACE_CIRCUIT || kind==N2_RACE_SPRINT || kind==N2_RACE_DRAG ||
           (kind==N2_RACE_DRIFT && downhill);
}
static inline int race_drag_failure(int blown,float wall,float vehicle) {
    return rr_drag_failure_value(blown,wall,vehicle);
}
/* [inferred] Legacy host velocity is metres/tick at 60 Hz; pure rules use SI. */
typedef RrDrift RaceDrift;
static inline void race_drift_step(RaceDrift *d,const float velocity[2],float heading,
                            float metres,int grounded,int collision,float dt) {
    if(!velocity)return;
    float si[2]={velocity[0]*RR_LEGACY_TICK_HZ,velocity[1]*RR_LEGACY_TICK_HZ};
    rr_drift_step(d,si,heading,metres,grounded,collision,dt);
}
static inline void race_drift_step_class(RaceDrift *d,const float velocity[2],float heading,
                            float metres,int grounded,int collision,float dt,int vehicle_class) {
    if(!velocity)return;
    float si[2]={velocity[0]*RR_LEGACY_TICK_HZ,velocity[1]*RR_LEGACY_TICK_HZ};
    rr_drift_step_class(d,si,heading,metres,grounded,collision,dt,vehicle_class);
}
/* Supplied environmental inputs are sampled once for this simulation tick. */
static inline void race_drift_step_supplied(RaceDrift *d,const float velocity[2],float heading,
        float dt,RrDriftInputs *i) {
    if(!d || !i || !velocity || !isfinite(heading) ||
       !isfinite(velocity[0]) || !isfinite(velocity[1]))return;
    float x=velocity[0]*RR_LEGACY_TICK_HZ,y=velocity[1]*RR_LEGACY_TICK_HZ;
    float forward=x*cosf(heading)+y*sinf(heading);
    float side=-x*sinf(heading)+y*cosf(heading);
    i->speed=hypotf(x,y);i->angle=rr_drift_angle(side,forward,i->speed);
    i->directional_trigger=forward<0;
    i->wall_cancel=rr_drift_wall_step(&d->wall,d->wall.pending,dt);d->wall.pending=0;
    rr_drift_step_inputs(d,i,dt);
}
static inline float race_drift_source_opponent_factor(int source_backed,int difficulty) {
    if(!source_backed || difficulty<0 || difficulty>2)return 1;
    return rr_drift_object_factor(2,difficulty);
}
static inline void race_drift_step_factors(RaceDrift *d,const float velocity[2],float heading,
                            float metres,int grounded,int collision,float dt,int vehicle_class,float factor) {
    if(!velocity)return;
    float si[2]={velocity[0]*RR_LEGACY_TICK_HZ,velocity[1]*RR_LEGACY_TICK_HZ};
    rr_drift_step_factors(d,si,heading,metres,grounded,collision,dt,vehicle_class,factor);
}
/* closing in m/s, velocity after the contact and turn in legacy units per tick. */
static inline void race_drift_wall_hit(RaceDrift *d,float closing,const float velocity[2],
        float mass,float half_length,float half_width,float heading,float turn,const float normal[2]) {
    if(!velocity || !normal)return;
    float slide=(velocity[1]*normal[0]-velocity[0]*normal[1])*RR_LEGACY_TICK_HZ;
    rr_drift_wall_hit(d,closing,slide,mass,half_length,half_width,heading,turn*RR_LEGACY_TICK_HZ,normal);
}
static inline void race_drift_bank(RaceDrift *d) {rr_drift_bank(d);}
#endif
