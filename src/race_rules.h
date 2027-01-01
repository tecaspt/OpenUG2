/* [inferred] Pure race policies, no SDL/GL or mutable global state.
 * Data supplies RPMs and language identities; callers supply the retail shift
 * window. Other time policies remain provisional. */
#ifndef OPENUG2_RACE_RULES_H
#define OPENUG2_RACE_RULES_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include "drift_route.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Over-revving in a drag race, 0x5a11e0-0x5a1289 and 0x5943ba-0x594412. */
#define RR_DRAG_HEAT_PER_SECOND .45f
#define RR_DRAG_COOL_PER_SECOND .1f
#define RR_DRAG_WEAK_HEAT .6f
#define RR_DRAG_WEAK_LOSS .75f
#define RR_DRAG_BLOWN_HEAT 1.2f
#define RR_SHIFT_FEEDBACK_SECONDS 1.0f
/* 0x59fb70–0x59fc61 compares one contact, in tonne metres per second. */
#define RR_DRAG_FAILURE_IMPULSE 30.0f
enum { RR_FAIL_NONE, RR_FAIL_ENGINE, RR_FAIL_CRASH, RR_FAIL_KNOCKOUT, RR_FAIL_INVALID_RULES,
       RR_FAIL_DNF };   /* left the race before finishing: the race pause's Return to Explore Mode,
                          or a scripted drive a test shortcut shortens (task AX) */
enum { RR_SHIFT_NONE, RR_SHIFT_EARLY, RR_SHIFT_GOOD, RR_SHIFT_PERFECT, RR_SHIFT_LATE };
/* [inferred] Inline primitives retain physics-only test/link compatibility.
 * External wrappers below use these same canonical policies. */
/* 0x594f20 and 0x4c73b6: window is the class/gear value after scaling. */
static inline int rr_drag_grade_value(float rpm,float shift,float window,int from,int to) {
    if(!isfinite(rpm)||rpm<0||!isfinite(shift)||shift<=0||!isfinite(window)||window<=0||
       from<1||to>6||to!=from+1)return RR_SHIFT_NONE;
    double delta=(float)(shift-rpm), early=0.95f*(double)window;
    if(delta>=0.0) {
        double quality=1.0-delta/early;
        return quality<=0.0?RR_SHIFT_EARLY:quality<=0.5?RR_SHIFT_GOOD:RR_SHIFT_PERFECT;
    }
    return -delta<window-early?RR_SHIFT_PERFECT:RR_SHIFT_LATE;
}
/* 0x594fc0-0x594fea: what a shift counts for afterwards. Up to the best moment it is one of two steps. */
static inline float rr_drag_shift_strength(float rpm,float shift,float window,int from,int to) {
    int grade=rr_drag_grade_value(rpm,shift,window,from,to);
    return grade==RR_SHIFT_GOOD?.5f:grade==RR_SHIFT_PERFECT?(rpm>shift?1:.85f):0;
}
static inline float rr_drag_heat_value(float heat,float rpm,float redline,float dt) {
    if(!isfinite(heat)||!isfinite(rpm)||!isfinite(redline)||redline<=0||!isfinite(dt)||dt<=0)return heat;
    return fminf(RR_DRAG_BLOWN_HEAT,fmaxf(0,heat+dt*(rpm>redline?RR_DRAG_HEAT_PER_SECOND:-RR_DRAG_COOL_PER_SECOND)));
}
/* What a hot engine still pulls: all of it up to .6, a quarter from 1 on. */
static inline float rr_drag_heat_power(float heat) {
    return heat>RR_DRAG_WEAK_HEAT?1-RR_DRAG_WEAK_LOSS*(fminf(heat,1)-RR_DRAG_WEAK_HEAT)/(1-RR_DRAG_WEAK_HEAT):1;
}
static inline int rr_drag_failure_value(int blown,float wall,float vehicle) {
    return blown?RR_FAIL_ENGINE:wall>=RR_DRAG_FAILURE_IMPULSE ||
        vehicle>=RR_DRAG_FAILURE_IMPULSE?RR_FAIL_CRASH:RR_FAIL_NONE;
}
int rr_drag_failure(int blown,float wall,float vehicle);
int rr_drag_grade(float rpm,float shift_rpm,float window_rpm,int from_gear,int to_gear);
float rr_drag_heat(float heat,float rpm,float redline_rpm,float dt);
/* [data] Installed English label keys; zero for no feedback. */
uint32_t rr_drag_grade_label(int grade);
#define RR_MAX_CARS 6
#define RR_LEGACY_TICK_HZ 60.0f
#define RR_DRIFT_MAX_MULTIPLIER 5
#define RR_SCORE_LIMIT 1000000000.0f
/* Retail row 0, GLOBALB.BUN 0x76e210; constants below are binary32 values
 * from the PC 1.2 executable at the indicated image addresses. */
enum { RR_DRIFT_ACTIVE=0, RR_DRIFT_STARTING=1, RR_DRIFT_IDLE=2,
       RR_DRIFT_BANKED=3, RR_DRIFT_CANCELLED=4 };
/* Collision event sum, accepted record and its consumption latch; the rules
 * are at rr_drift_collision_accumulate and the two functions after it. */
typedef struct { float vector[3],magnitude; } RrDriftCollisionEvent;
typedef struct { float age,severity; int valid,type,special; } RrDriftContactRecord;
typedef struct { int latched; } RrDriftContact;
/* One car's wall contacts: the open collision event, its age since creation
 * and since the last touch (s), and the impulse waiting for the next step. */
typedef struct {
    RrDriftCollisionEvent event;RrDriftContactRecord record;RrDriftContact contact;
    float age,quiet,pending;int open;
} RrDriftWall;
typedef struct {
    float bank,chain,quiet,angle; /* existing RaceDrift prefix */
    float raw_chain,multiplier;
    unsigned banked_chains,cancelled_chains;
    float duration,last_angle_gate,last_product;
    int state,initialized;
    int speed_multiplier, multiplier_cooldown_active;
    float multiplier_cooldown;
    float directional_elapsed;
    int directional_active;
    int bonus_active; /* wheel or traffic proximity factor exceeds one */
    RrDriftWall wall;
    float best_score,longest_seconds;
} RrDrift;
/* Distances are metres, speed is m/s, angles and angular state are radians.
 * Initialize with rr_drift_inputs_default: zero is meaningful for factors. */
typedef struct {
    float angle, speed, angular_state, angle_gate;
    float wheel_reference_speed, object_factor;
    float other_distance;
    const float *traffic_distances;
    int traffic_count, other_present, other_eligible;
    int wheel_nonunit_count, vehicle_class, angle_blocked, previous_gate;
    int directional_trigger; /* negative forward speed or the separately supplied flag */
    int scoring_multiplier; /* 0: retail controller, positive: explicit override */
    float edge_zone_factor; /* provisional, neutral 1 */
    int wall_cancel;        /* result of rr_drift_wall_step, not a contact boolean */
} RrDriftInputs;
static inline RrDriftInputs rr_drift_inputs_default(void) {
    RrDriftInputs i={0};
    i.wheel_reference_speed=100; i.object_factor=1; i.edge_zone_factor=1;
    i.scoring_multiplier=0; return i;
}
/* 0x56d81d: participant type 2 uses the event setting's table. */
static inline float rr_drift_object_factor(int participant_type,int event_setting) {
    static const float factors[3]={1.0f,1.25f,1.5f};
    if(participant_type!=2)return 1.0f;
    if(event_setting<0 || event_setting>=3)return NAN;
    return factors[event_setting];
}
/* 0x5b4ec4: class from the calculated performance integral, before the
 * optional post-class tuning. The integral itself needs retail torque data. */
static inline int rr_drift_class_from_performance(float performance) {
    if(!isfinite(performance) || performance<0)return -1;
    if(performance>500)return 0;
    if(performance>401)return 1;
    if(performance>273)return 2;
    return 3;
}
/* The multiplier controller and the next-target display share the same tiers. */
static inline int rr_drift_next_target(int car_class,int level) {
    static const int points[4][4]={{350,1400,4200,11200},{300,1200,3600,9600},
        {250,1000,3000,8000},{200,800,2400,6400}};
    return car_class>=0 && car_class<4 && level>=1 && level<5 ? points[car_class][level-1] : 0;
}
/* 0x56cb50: points thresholds and speed hysteresis. The caller supplies the
 * class and uses the resulting level for this update's points input. */
static inline int rr_drift_multiplier_step(RrDrift *d,int car_class,float speed,float dt) {
    static const float speed_limit[6]={0,0,8.333333969116211f,11.111111640930176f,
        13.88888931274414f,16.666667938232422f};
    const float margin=1.388888955116272f;
    if(!d || car_class<0 || car_class>3 || !isfinite(speed) || speed<0 ||
       !isfinite(dt) || dt<=0)return 0;
    int level=d->speed_multiplier;
    if(level<1 || level>5)level=1;
    if(d->multiplier_cooldown_active)d->multiplier_cooldown+=dt;
    if(level>1 && (d->multiplier_cooldown_active || speed<speed_limit[level]+margin)) {
        if(!d->multiplier_cooldown_active || d->multiplier_cooldown>1.5f) {
            level--;d->multiplier_cooldown_active=1;d->multiplier_cooldown=0;
        }
    } else if(d->multiplier_cooldown_active) {
        if(d->multiplier_cooldown>1.5f) {
            d->multiplier_cooldown_active=0;d->multiplier_cooldown=0;
        }
    } else if(!(level<4 && speed<speed_limit[level+1]-margin) &&
              d->state==RR_DRIFT_ACTIVE && level<5 &&
              d->chain>rr_drift_next_target(car_class,level))level++;
    d->speed_multiplier=level;
    return level;
}
/* 0x5a9430/0x5a9620: an event starts at zero and adds each contact vector
 * and its length. The scalar is a sum of lengths, not the length of the sum.
 * The caller owns event lifetime and supplies the retail-equivalent vectors. */
/* 0x592bd0: elapsed_ticks is the signed clock difference since the last
 * accumulation, in 1/4000-second ticks. The event expires at 1200 ticks. */
static inline int rr_drift_collision_event_active(int32_t elapsed_ticks) {
    return elapsed_ticks<1200;
}
/* 0x5a0160: the type-3 surface check uses the normal's third component. */
static inline int rr_drift_surface_near_vertical(float normal_z) {
    return isfinite(normal_z) && fabsf(normal_z)<.1f;
}
/* 0x56fb66: the near-vertical and two-type-0 cases bypass this vehicle
 * state gate. Other collision callback filters must still be applied. */
static inline int rr_drift_contact_vehicle_allows(int near_vertical,int pair,
                                                   int flagged_count,float axis_z) {
    if(!isfinite(axis_z))return 0;
    return near_vertical || pair || flagged_count<=0 || axis_z<=.9f;
}
static inline int rr_drift_collision_accumulate(RrDriftCollisionEvent *event,
                                                 const float vector[3]) {
    if(!event || !vector || !isfinite(vector[0]) || !isfinite(vector[1]) ||
       !isfinite(vector[2]))return 0;
    float length=sqrtf(vector[0]*vector[0]+vector[1]*vector[1]+vector[2]*vector[2]);
    if(!isfinite(length) || !isfinite(event->magnitude+length))return 0;
    for(int k=0;k<3;k++)if(!isfinite(event->vector[k]+vector[k]))return 0;
    for(int k=0;k<3;k++)event->vector[k]+=vector[k];
    event->magnitude+=length;
    return 1;
}
/* 0x56fb20: accepted collision records refresh timestamp and magnitude.
 * pair_contact is 0 for the type-3 branch; pair_special is the result of
 * the participant-type check for the other branch. */
static inline int rr_drift_contact_record(RrDriftContactRecord *r,float event_age,
                                           float magnitude,int pair_contact,int pair_special) {
    if(!r || !isfinite(event_age) || event_age<0 || event_age>.1f ||
       !isfinite(magnitude) || magnitude<3)return 0;
    r->age=0;r->severity=magnitude;r->valid=1;
    r->type=pair_contact?0:3;r->special=pair_contact && pair_special;
    return 1;
}
/* 0x56dca0 and 0x56eddb: the contact record is consumed once per
 * half-second window. This does not infer a record from a collision boolean. */
static inline int rr_drift_contact_cancel(RrDriftContact *c,float age,float severity,
                                          int type,int special) {
    if(!c || !isfinite(age) || !isfinite(severity) || age<0)return 0;
    if(age>=.5f){c->latched=0;return 0;}
    if(c->latched)return 0;
    c->latched=(type==3 || special);
    return c->latched && severity>.2f;
}
/* 0x5af0e0: length of the impulse (tonne m/s) of one wall contact, for the
 * vehicle body class 0x7a2470. The wall has no inverse mass or inertia.
 *  - normal part: (1+e) * closing speed at the contact point / effective
 *    inverse mass, at least 0.3 * mass (0x5af4a7-0x5af4e4), e = 0.1*0.5 for a
 *    near-vertical wall (0x5a0c90);
 *  - inverse mass is limited to 1/1.85 (0x593a00), and the inverse inertia is
 *    scaled by 0.4 in the ordinary vehicle state (0x593a40);
 *  - friction 0.3*0.3 (0x5a0be0) of the normal part, faded below 1 m/s of
 *    sliding, at right angles to it.
 * closing, slide: body-centre speeds into and along the wall (m/s). normal
 * points out of the wall. [inferred] The contact point is the box corner that
 * leads into the wall, or the middle of a side lying flat on it, and yaw
 * inertia is that of the box. first=0 omits the 0.3*mass minimum: it belongs
 * to a new touch, while the host reports a resting car on every tick. */
static inline float rr_drift_wall_impulse(float closing,float slide,float mass,
        float half_length,float half_width,float heading,float yaw_rate,
        const float normal[2],int first) {
    if(!normal || !isfinite(closing) || !isfinite(slide) || !isfinite(heading) ||
       !isfinite(yaw_rate) || !isfinite(normal[0]) || !isfinite(normal[1]))return 0;
    if(!(mass>0))mass=1.4f; /* same neutral mass as phys_car_contacts */
    if(!(half_length>.5f))half_length=2.2f;
    if(!(half_width>.25f))half_width=1;
    float along=normal[0]*cosf(heading)+normal[1]*sinf(heading);
    float across=-normal[0]*sinf(heading)+normal[1]*cosf(heading);
    float x=half_length*fabsf(along)>.02f?-copysignf(half_length,along):0;
    float y=half_width*fabsf(across)>.02f?-copysignf(half_width,across):0;
    float lever=x*across-y*along;
    closing-=yaw_rate*lever;
    if(closing<=0)return 0;
    float inertia=mass*(half_length*half_length+half_width*half_width)/3;
    float inverse=1/fmaxf(mass,1.85f)+.4f*lever*lever/inertia;
    float push=1.05f*closing/inverse;
    if(first)push=fmaxf(push,.3f*fmaxf(mass,1.85f));
    float friction=.09f*fminf(1,fabsf(slide));
    return push*sqrtf(1+friction*friction);
}
/* One update of the wall rule. impulse is this tick's contact (0: none).
 * 0x5a9430/0x5a9620 open an event and add to it, 0x592bd0 closes it 0.3 s
 * after its last touch, 0x56fb20 records it only during its first 0.1 s, and
 * 0x56dca0/0x56eddb consume the record. Returns 1 to cancel the chain. */
static inline int rr_drift_wall_step(RrDriftWall *w,float impulse,float dt) {
    if(!w || !isfinite(dt) || dt<=0)return 0;
    if(w->open){w->age+=dt;w->quiet+=dt;
        if(!rr_drift_collision_event_active((int32_t)lroundf(w->quiet*4000)))w->open=0;}
    if(w->record.valid)w->record.age+=dt;
    if(isfinite(impulse) && impulse>0) {
        const float vector[3]={impulse,0,0};
        if(!w->open){memset(&w->event,0,sizeof w->event);w->open=1;w->age=0;}
        w->quiet=0;
        if(rr_drift_collision_accumulate(&w->event,vector))
            rr_drift_contact_record(&w->record,w->age,w->event.magnitude,0,0);
    }
    return w->record.valid && rr_drift_contact_cancel(&w->contact,w->record.age,
        w->record.severity,w->record.type,w->record.special);
}
/* Host contact for the next step of this car's scoring. */
static inline void rr_drift_wall_hit(RrDrift *d,float closing,float slide,float mass,
        float half_length,float half_width,float heading,float yaw_rate,const float normal[2]) {
    if(d && closing>0)d->wall.pending+=rr_drift_wall_impulse(closing,slide,mass,
        half_length,half_width,heading,yaw_rate,normal,!d->wall.open);
}
/* 0x56fbc0-0x56fbf8: a hit between two cars counts only when one of them is a
 * traffic car. momentum: what the host exchanged, tonne m/s. It shares the
 * wall's event, as retail keeps one record per scoring car. */
static inline void rr_drift_traffic_hit(RrDrift *d,float momentum) {
    if(d && isfinite(momentum) && momentum>0)d->wall.pending+=momentum;
}
static inline float rr_drift_angle_factor(RrDrift *d,const RrDriftInputs *i) {
    /* 0x79da50 and 0x79da60, including their fourth entries. */
    static const float high[4]={13.88888931274414f,12.5f,11.111111640930176f,8.333333969116211f};
    static const float low[4]={11.111111640930176f,9.722222328186035f,8.333333969116211f,6.94444465637207f};
    float result=0, angle=fabsf(i->angle);
    if(i->angle_blocked)return 0;
    if(i->angle_gate>=d->last_angle_gate) {
        int high_table=d->state!=RR_DRIFT_ACTIVE ||
            (fabsf(i->angular_state)>.10000000149f && i->angle*i->angular_state<0);
        float threshold=(high_table?high:low)[i->vehicle_class];
        if(!i->previous_gate && angle>5.0f*.01745329238474369f && i->speed>threshold) {
            float v=i->speed/8.333333969116211f;
            result=v*v*angle;
        }
    }
    if(i->angle_gate>d->last_angle_gate)d->last_angle_gate=i->angle_gate;
    return result;
}
static inline float rr_drift_wheel_factor(const RrDriftInputs *i) {
    if(i->wheel_nonunit_count<=1)return 1;
    if(i->wheel_reference_speed<=0)return 0;
    return i->wheel_nonunit_count*fmaxf(0,fminf(1,i->speed/(i->wheel_reference_speed*.25f)));
}
static inline float rr_drift_proximity_factor(const RrDriftInputs *i,int active) {
    if(!active)return 1;
    float speed=fmaxf(2.777777910232544f,fminf(44.4444465637207f,i->speed));
    float strength=(speed-2.777777910232544f)/(44.4444465637207f-2.777777910232544f);
    float factor=1;
    for(int n=0;n<i->traffic_count;n++) {
        float distance=fmaxf(1,fminf(20,i->traffic_distances[n]));
        factor+=(1-(distance-1)/19)*strength;
    }
    return factor;
}
static inline void rr_drift_bank(RrDrift *d) {
    if(!d)return;
    if(d->initialized && d->state==RR_DRIFT_ACTIVE) {
        float value=truncf(d->chain);
        d->bank=fminf(RR_SCORE_LIMIT,d->bank+value);d->banked_chains++;
        d->best_score=fmaxf(d->best_score,d->chain);
        d->longest_seconds=fmaxf(d->longest_seconds,d->duration);
        d->state=RR_DRIFT_BANKED;
    }
}
/* 0x56dfa0: recovery cancels a starting or active drift and resets its speed multiplier. */
static inline void rr_drift_cancel(RrDrift *d) {
    if(!d || !d->initialized)return;
    d->speed_multiplier=1;
    if(d->state==RR_DRIFT_STARTING){d->chain=d->raw_chain=0;d->state=RR_DRIFT_IDLE;d->cancelled_chains++;}
    else if(d->state==RR_DRIFT_ACTIVE){d->state=RR_DRIFT_CANCELLED;d->cancelled_chains++;}
}
/* 0x56dee0: caller supplies the same 4000-Hz clock used for this update. */
static inline void rr_drift_directional_tick(uint32_t *stamp,float *remaining,
        uint32_t now,int trigger) {
    if(!stamp || !remaining)return;
    *remaining=-1;
    if(!trigger){*stamp=0;return;}
    if(*stamp==0 || *stamp==INT32_MAX)*stamp=now;
    uint32_t difference=now-*stamp;int32_t signed_difference;
    memcpy(&signed_difference,&difference,sizeof signed_difference);
    double elapsed=(double)signed_difference*(double).00025f;
    if(elapsed>4.0)*stamp=0;
    if(elapsed>1.0)*remaining=(float)(4.0-elapsed);
}
/* 0x56ed40 product and row-0 points update. Positive products refresh the
 * input timestamp; state 1 must qualify before state 0 can bank. */
static inline void rr_drift_step_inputs(RrDrift *d,const RrDriftInputs *i,float dt) {
    if(!d || !i || !isfinite(dt) || dt<=0 || !isfinite(i->angle) ||
       !isfinite(i->speed) || i->speed<0 || !isfinite(i->angular_state) ||
       !isfinite(i->angle_gate) || !isfinite(i->wheel_reference_speed) ||
       !isfinite(i->object_factor) || i->object_factor<0 ||
       !isfinite(i->edge_zone_factor) || i->edge_zone_factor<0 ||
       i->vehicle_class<0 || i->vehicle_class>3 || i->wheel_nonunit_count<0 ||
       i->wheel_nonunit_count>4 || i->traffic_count<0 ||
       (i->traffic_count && !i->traffic_distances) || i->scoring_multiplier<0)return;
    if(i->other_present && !isfinite(i->other_distance))return;
    for(int n=0;n<i->traffic_count;n++)if(!isfinite(i->traffic_distances[n]))return;
    if(!d->initialized){d->initialized=1;d->state=RR_DRIFT_IDLE;d->multiplier=1;}
    /* 0x56fe74 clears completed states at the following scheduler update. */
    if(d->state==RR_DRIFT_BANKED || d->state==RR_DRIFT_CANCELLED) {
        d->chain=d->raw_chain=d->duration=0;d->state=RR_DRIFT_IDLE;
    }
    d->angle=fabsf(i->angle)*57.2957763671875f;
    int score_multiplier=rr_drift_multiplier_step(d,i->vehicle_class,i->speed,dt);
    if(i->scoring_multiplier)score_multiplier=i->scoring_multiplier;
    /* 0x56dee0: approximate the retail clock with the caller's elapsed time. */
    if(!i->directional_trigger){d->directional_active=0;d->directional_elapsed=0;}
    else if(!d->directional_active){d->directional_active=1;d->directional_elapsed=0;}
    else if((d->directional_elapsed+=dt)>4.0f){d->directional_active=0;d->directional_elapsed=0;}
    RrDriftInputs angle_input=*i;
    angle_input.previous_gate=i->previous_gate || d->directional_active;
    float angle=rr_drift_angle_factor(d,&angle_input);
    float other=(!i->other_present || (i->other_eligible && i->other_distance<30))?1:0;
    float proximity=rr_drift_proximity_factor(i,d->state==RR_DRIFT_ACTIVE);
    float wheel=rr_drift_wheel_factor(i);
    d->bonus_active=wheel>1 || proximity>1;
    float product=i->object_factor*wheel*proximity*1.0f*other*angle*i->edge_zone_factor;
    if(i->wall_cancel) {
        rr_drift_cancel(d);
        return;
    }
    if(product>0 && isfinite(product)) {
        d->quiet=0;d->last_product=product;d->multiplier=(float)score_multiplier;
        if(d->state==RR_DRIFT_IDLE){d->state=RR_DRIFT_STARTING;d->duration=0;}
    } else d->quiet+=dt;
    if(d->state==RR_DRIFT_ACTIVE || d->state==RR_DRIFT_STARTING) {
        d->duration+=dt;
        if(d->quiet>.30000004172325134f) {
            if(d->state==RR_DRIFT_ACTIVE)rr_drift_bank(d);
            else {d->state=RR_DRIFT_IDLE;d->chain=d->raw_chain=d->duration=0;}
            return;
        }
        if(d->quiet<2*dt) {
            float base=120.0f*d->last_product;
            float next=base*d->multiplier*dt+1.0f*d->chain;
            d->raw_chain=fminf(RR_SCORE_LIMIT,d->raw_chain+fminf(next,base*dt));
            d->chain=fminf(RR_SCORE_LIMIT,next);
        }
        if(d->state==RR_DRIFT_STARTING && d->duration>.10000000894069672f && d->raw_chain>50)
            d->state=RR_DRIFT_ACTIVE;
    }
}
/* A standing car has no direction of travel: its settling read 180 degrees. */
static inline float rr_drift_angle(float side,float forward,float speed) {return speed>.5f?atan2f(side,forward):0;}
/* The legacy host lacks retail wheel surfaces. A contact boolean carries no
 * strength, so collision is not used: walls arrive through rr_drift_wall_hit. */
static inline void rr_drift_step_factors(RrDrift *d,const float velocity[2],float heading,
        float metres,int grounded,int collision,float dt,int vehicle_class,float object_factor) {
    (void)metres;(void)grounded;(void)collision;
    if(!velocity || !isfinite(heading) || !isfinite(velocity[0]) || !isfinite(velocity[1]))return;
    float forward=velocity[0]*cosf(heading)+velocity[1]*sinf(heading);
    float side=-velocity[0]*sinf(heading)+velocity[1]*cosf(heading);
    RrDriftInputs i=rr_drift_inputs_default();
    i.vehicle_class=vehicle_class>=0 && vehicle_class<4?vehicle_class:0;
    i.object_factor=object_factor;
    i.speed=hypotf(velocity[0],velocity[1]);
    i.angle=rr_drift_angle(side,forward,i.speed);
    i.directional_trigger=forward<0;
    i.wall_cancel=rr_drift_wall_step(&d->wall,d->wall.pending,dt);d->wall.pending=0;
    rr_drift_step_inputs(d,&i,dt);
}
static inline void rr_drift_step_class(RrDrift *d,const float velocity[2],float heading,
        float metres,int grounded,int collision,float dt,int vehicle_class) {
    rr_drift_step_factors(d,velocity,heading,metres,grounded,collision,dt,vehicle_class,1);
}
static inline void rr_drift_step(RrDrift *d,const float velocity[2],float heading,
        float metres,int grounded,int collision,float dt) {
    rr_drift_step_class(d,velocity,heading,metres,grounded,collision,dt,0);
}
/* [inferred] Competition ranks: equal points share a rank, never use road position. */
int rr_points_place(const float *points,int count,int player);

#define RR_MAX_URL_RACES 16
#define RR_DEFAULT_URL_ROUNDS 3
/* [inferred] Notify once per leader-completed lap. Tie loses greatest entrant ID. */
typedef struct { int count,remaining,last_lap;uint8_t alive[RR_MAX_CARS];int place[RR_MAX_CARS]; } RrKnockout;
int rr_knockout_init(RrKnockout *,int count);
int rr_knockout_lap(RrKnockout *,int completed_lap,const float progress[RR_MAX_CARS]);
int rr_knockout_winner(const RrKnockout *);
typedef struct {
    int count,races,completed;int event_id[RR_MAX_URL_RACES];
    uint32_t points[RR_MAX_CARS];unsigned wins[RR_MAX_CARS];uint16_t per_place[RR_MAX_CARS];
    uint16_t awarded[RR_MAX_URL_RACES][RR_MAX_CARS];
    uint8_t won[RR_MAX_URL_RACES][RR_MAX_CARS],placed[RR_MAX_URL_RACES][RR_MAX_CARS];
    unsigned finishes[RR_MAX_CARS];
} RrUrl;
void rr_url_default_points(uint16_t out[RR_MAX_CARS]);
/* [inferred] Deterministic QR fallback grouping; explicit sequences replace it when decoded. */
int rr_url_select_events(const int *available,int count,int first,int rounds,int out[RR_MAX_URL_RACES]);
int rr_url_init(RrUrl *,int count,const int *events,int races,const uint16_t points[RR_MAX_CARS]);
/* [inferred] places indexed by persistent entrant ID; zero = DNF. Transactional validation. */
int rr_url_record(RrUrl *,int event_id,const int places[RR_MAX_CARS]);
int rr_url_undo_last(RrUrl *);
int rr_url_place(const RrUrl *,int entrant);
/* Row of the points table: by total, equal totals in entrant order with the player last (0x4a4730; the list is
 * filled opponents first, 0x532ff4-0x53306e). The event winner prefers the player instead (rr_url_winner). */
int rr_url_row(const RrUrl *,int entrant);
int rr_url_next_event(const RrUrl *);
int rr_url_winner(const RrUrl *); /* -1 incomplete, zero points, or unresolved non-player tie */
/* Apply 0x528710's tie rule in the supplied participant traversal order.
 * order must contain each entrant ID once. Returns -1 for invalid or empty results. */
int rr_url_winner_ordered(const RrUrl *, const int *order);

#define RR_URL_FINISH_GRACE_SECONDS 30.0
#define RR_ROUND_TIME_CAP_SECONDS 86400.0
/* [inferred] Collect the whole field after the player finishes. Timeout marks
 * remaining entrants DNF; no fabricated progress-based finish order. */
typedef struct {
    int count,ready;double seconds,after_player;
    uint8_t done[RR_MAX_CARS],failed[RR_MAX_CARS];
    double finish_time[RR_MAX_CARS];float progress[RR_MAX_CARS];
} RrRound;
int rr_round_init(RrRound *,int count);
/* -1 invalid, 0 collecting, 1 ready. */
int rr_round_step(RrRound *,const int *finished,const int *failed,const float *progress,double dt);
/* A zero grace waits for every entrant; positive grace marks pending entrants out. */
int rr_round_step_grace(RrRound *,const int *finished,const int *failed,const float *progress,double dt,double grace);
/* Finalize unfinished racers from elapsed time and fraction of the course. */
int rr_round_project(RrRound *,float course_length);
/* Load the retail computer-name block and select distinct names for a field. */
#define RR_RACER_NAME_COUNT 53
int rr_racer_names_load(const char *root,char names[RR_RACER_NAME_COUNT][32]);
void rr_racer_names_select(const char names[RR_RACER_NAME_COUNT][32],uint32_t seed,int count,char out[RR_MAX_CARS][32]);

enum { RR_DOWNHILL_FIRST = 4174, RR_DOWNHILL_COURSES = 6, RR_DOWNHILL_RIVALS = 3 };
typedef struct {
    float score[RR_DOWNHILL_COURSES][4][3];
    int loaded;
} RrDownhillData;
typedef struct {
    int count;
    float score[RR_DOWNHILL_RIVALS];
    char name[RR_MAX_CARS][32];
} RrDownhillRivals;
int rr_downhill_parse(const unsigned char *data,size_t size,RrDownhillData *out);
void rr_downhill_builtin(RrDownhillData *out);
int rr_downhill_load(const char *root,RrDownhillData *out);
void rr_downhill_init(RrDownhillRivals *out,const RrDownhillData *data,int course,
                      int local_players,int network,int car_class,int difficulty,
                      const char names[RR_RACER_NAME_COUNT][32],uint32_t seed);
int rr_downhill_place(const RrDownhillRivals *rivals,float banked);
/* Rank recorded successful finishers so far; unfinished, failed or invalid entrants return zero. */
int rr_round_finish_place(const RrRound *,int entrant);
int rr_round_places(const RrRound *,int places[RR_MAX_CARS]);

/* [inferred] Explicit selections; -1 preserves authored/host defaults. */
typedef struct { int opponents,traffic,catch_up,reverse,lap_knockout; } RrOptions;
#define RR_TRAFFIC_OFF 0
#define RR_TRAFFIC_LOW 4
#define RR_TRAFFIC_MEDIUM 8
#define RR_TRAFFIC_HIGH 16
#define RR_CATCHUP_RANGE_METRES 100.0f
#define RR_CATCHUP_MAX_ADJUSTMENT .20f
static inline int rr_options_valid_value(const RrOptions *r) {
    return r && r->opponents>=-1 && r->opponents<RR_MAX_CARS && r->traffic>=-1 && r->traffic<=3 &&
        r->catch_up>=-1 && r->catch_up<=1 && r->reverse>=0 && r->reverse<=1 &&
        r->lap_knockout>=0 && r->lap_knockout<=1;
}
static inline int rr_opponent_count_value(const RrOptions *r,int authored,int grid) {
    if(!rr_options_valid_value(r)||authored<0||grid<1)return -1;
    int n=r->opponents<0?authored:r->opponents;
    if(n>grid-1 || n>=RR_MAX_CARS)return -1;
    return n;
}
static inline float rr_catchup_fallback_value(float gap) {
    if(!isfinite(gap))return 0;
    return -fmaxf(-1,fminf(1,gap/RR_CATCHUP_RANGE_METRES))*RR_CATCHUP_MAX_ADJUSTMENT;
}
RrOptions rr_options_default(void);
int rr_options_valid(const RrOptions *);
int rr_opponent_count(const RrOptions *,int authored,int grid);

/* Starting order (0x5264a0): the player's slot among the whole field. */
enum { RR_GRID_FIRST, RR_GRID_LAST, RR_GRID_RANDOM };
int rr_grid_order(int kind);          /* Quick Race, by N2_RACE_* (0x53f357..0x53fc0f) */
int rr_grid_order_career(int type);   /* career, by record byte +0xf (table 0x5325bc) */
/* slot[0] is the player's 1-based slot, slot[k] opponent k's; total <= RR_MAX_CARS. prev_place > 0 (career heat 2
 * and later, 0x526568-0x52662e) puts the player on that slot, whatever the order. */
void rr_grid(int order,int total,uint32_t draw,int prev_place,int slot[]);
int rr_traffic_target(const RrOptions *,int host_default);
int rr_roam_traffic_target(int host_default,int career_free_roam,int explicit_target,int multiplayer);
float rr_catchup_fallback(float gap);
/* [inferred] Reverse index; circuits retain the start/finish at index zero. */
static inline int rr_direction_index(int index,int count,int circuit,int reverse) {
    if(index<0||index>=count||count<2||(reverse!=0&&reverse!=1))return -1;
    return !reverse?index:circuit?(count-index)%count:count-1-index;
}

/* [inferred] Data transfer only. Caller chooses eligibility/crediting; no balances. */
enum { RR_REWARD_UNKNOWN=0,RR_REWARD_DATA=1,RR_REWARD_INFERRED=2 };
#define RR_REWARD_FIRST_CASH 1000u
#define RR_REWARD_SECOND_CASH 500u
#define RR_REWARD_THIRD_CASH 250u
#define RR_REWARD_FIRST_REPUTATION 100u
#define RR_REWARD_SECOND_REPUTATION 50u
#define RR_REWARD_THIRD_REPUTATION 25u
typedef struct { uint32_t cash[RR_MAX_CARS],reputation[RR_MAX_CARS];int provenance; } RrRewardTable;
typedef struct { uint32_t cash,reputation;int available,inferred; } RrReward;
/* [inferred] Explicit opt-in provisional policy, not a recovered retail table. */
RrRewardTable rr_reward_inferred_default(void);
RrReward rr_reward(const RrRewardTable *,int place,int failed);

#ifdef __cplusplus
}
#endif

#endif
