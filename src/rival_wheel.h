/* Audio-only wheel speeds. Body motion and suspension support come from
 * the race car. The solver's reaction never moves that car. */
#ifndef OPENUG2_RIVAL_WHEEL_H
#define OPENUG2_RIVAL_WHEEL_H
#include "rival_reference.h"
#include "rival_skid.h"
#include <math.h>

typedef struct {
    float centre[2], height[2]; /* Joint heights relative to the centre of mass. */
    float front, rear, factor;
} RivalReducedSpec;

typedef struct {
    DrvCar drive;
    BrkCar brakes;
    LatCar tyres;
    float reference_mps, wheelbase, track, inverse_inertia;
    RivalReducedSpec reduced;
    int perf_class, ready;
} RivalWheelSpec;

typedef struct {
    float forward, lateral, yaw;
    float gas, brake, handbrake;
    uint16_t steer;
    float support[4]; /* m/s² per quarter mass, FL FR RL RR */
    unsigned contact_mask;
    int ground[4], staged;
} RivalWheelMotion;

typedef struct {
    Drivetrain drive;
    float forward, lateral, yaw;
    int ready;
} RivalWheelState;

/* The full-wheel hold belongs to the individual rival. A lift extends it
 * only at expiry. Once released, an airborne wheel alone cannot restart it. */
static inline int rival_wheel_hold(unsigned *until, unsigned tick, unsigned hz,
                                  int local_contact, unsigned contact_mask) {
    if (!tick || !*until) *until = 5 * hz;
    if (local_contact) *until = tick + 5 * hz;
    if (tick == *until && (contact_mask & 15u) != 15u) *until += hz;
    return tick < *until;
}

static inline int rival_wheel_spec(RivalWheelSpec *p, const unsigned char *data, long len, const char *name) {
    if (!p) return 0;
    *p = (RivalWheelSpec){0};
    ResCar air;
    p->reference_mps = rival_reference_read(data,len,name,&p->drive,&air);
    if (!p->reference_mps ||
        !stage3_car_read(data,len,name,&p->brakes) || !stage4_car_read(data,len,name,&p->tyres)) return 0;
    p->wheelbase = p->tyres.mount[0][0] - p->tyres.mount[3][0];
    p->track = p->tyres.mount[0][1] - p->tyres.mount[1][1];
    float inertia = lat_inertia(p->drive.mass,p->tyres.dimensions);
    if (!(p->wheelbase > 0) || !(p->track > 0) || !(inertia > 0) ||
        !isfinite(p->wheelbase) || !isfinite(p->track) || !isfinite(inertia)) return 0;
    p->inverse_inertia = 1 / inertia;
    float raw = crat_shift_score(&p->drive,air.drag);
    p->perf_class = drv_perf_class_resolve(0,raw);
    /* A missing score range must not disable the ordinary launch. */
    CtCar contacts;
    float score;
    if (crat_normalize_opponent_score(data,(size_t)len,raw,&score) &&
        stage5_car_read(data,len,name,&contacts)) {
        RivalReducedSpec *q = &p->reduced;
        q->centre[0] = contacts.centre[0];
        q->centre[1] = contacts.centre[1];
        for (int i=0;i<2;i++) q->height[i] = contacts.mount[2*i][2] - contacts.centre[2];
        q->front = air.front;
        q->rear = air.rear;
        q->factor = .25f + .25f * fminf(1, fmaxf(0, score));
    }
    p->ready = 1;
    return 1;
}

/* Steering and drive geometry use FL FR RR RL. The race host and sound
 * controller both use FL FR RL RR. The permutation is its own inverse. */
static inline int rival_wheel_index(int i) { return i < 2 ? i : 5 - i; }

static inline void rival_wheel_contact(Drivetrain *d, const RivalWheelSpec *p,
                                       const RivalWheelMotion *m, const float angle[4],
                                       float forward, float lateral, float yaw, int initial) {
    const LatCar *tyres = &p->tyres;
    DrvEnv e;
    drv_env_default(&e);
    e.signed_forward = forward;
    e.body_speed = hypotf(forward,lateral);
    e.planar_tyres = 1;
    DrvBodyPlanar k = {.mass=d->car.mass,.inv_iz=p->inverse_inertia};
    float velocity[2] = {forward,lateral};
    for (int i=0;i<4;i++) {
        int wheel = rival_wheel_index(i);
        int axle = i / 2;
        DrvWheelEnv *w = &e.wheel[i];
        w->contact = (m->contact_mask >> wheel) & 1;
        w->load = w->contact ? m->support[wheel] * (.25f * d->car.mass) : 0;
        w->locked = d->brakes.locked[i];
        int id = ct_surface_id(m->ground[wheel]);
        const CtSurface *sf = ct_surface(id < 0 ? CT_SURFACE_ID_DEFAULT : id);
        w->mu_peak_surface = sf->peak;
        w->mu_slide_surface = sf->slide;
        w->roll_drag = sf->spin;
        float a = angle[i], point[2];
        lat_contact(velocity,yaw,tyres->mount[i],a,point,&w->vx,&w->vy);
        w->slip_angle = lat_slip(w->vx,w->vy);
        w->lateral_grip_force = lat_grip(w->load,tyres->angle[axle],tyres->reference[axle],
                                         tyres->factor[axle],w->slip_angle,w->vx,1);
        k.pos[i][0] = tyres->mount[i][0];
        k.pos[i][1] = tyres->mount[i][1];
        k.head[i][0] = k.lat[i][1] = cosf(a);
        k.head[i][1] = sinf(a);
        k.lat[i][0] = -k.head[i][1];
        if (initial) d->wheel[i].omega = w->vx / d->car.wheel_radius[i];
    }
    if (initial) drv_post(d);
    drv_couple(d,&e,drv_body_accel_planar,&k);
}

static inline int rival_wheel_motion_ok(const RivalWheelSpec *p, const RivalWheelMotion *m) {
    if (!p || !p->ready || !m ||
        !isfinite(m->forward) || !isfinite(m->lateral) || !isfinite(m->yaw) ||
        !isfinite(m->gas) || !isfinite(m->brake) || !isfinite(m->handbrake)) return 0;
    for (int i=0;i<4;i++)
        if (!isfinite(m->support[i]) || m->support[i] < 0) return 0;
    return 1;
}

static inline int rival_wheel_init(Drivetrain *d, const RivalWheelSpec *p, float rpm) {
    DrvTune tune;
    drv_tune_default(&tune);
    tune.perf_class = (signed char)p->perf_class;
    tune.initial_rpm = rpm;
    return !drv_init(d,&p->drive,&tune) && !drv_brakes_supply(d,&p->brakes,0,0,1);
}

/* Advance only on simulation ticks. The wheel solver's substeps need the
 * intermediate velocity at the contact patch, not a second body trajectory. */
static inline int rival_wheel_step(RivalWheelState *s, const RivalWheelSpec *p,
                                  const RivalWheelMotion *m, float dt, RivalSkidInput *out) {
    if (!s || !out || !(dt > 0 && dt <= .1f) || !rival_wheel_motion_ok(p,m)) return 0;
    float angle[4];
    lat_geometry(m->steer,p->wheelbase,p->track,angle);
    Drivetrain *d = &s->drive;
    if (!s->ready) {
        if (!rival_wheel_init(d,p,0)) return 0;
        s->forward = m->forward;
        s->lateral = m->lateral;
        s->yaw = m->yaw;
        rival_wheel_contact(d,p,m,angle,s->forward,s->lateral,s->yaw,1);
        s->ready = 1;
    }
    DrvInput command = {m->gas,m->brake,m->handbrake,DRV_CMD_AUTO};
    if (m->staged) command = (DrvInput){1,1,0,DRV_GEAR_N};
    drv_frame_begin(d,&command,dt,-1);
    float h;
    int count = drv_substep_count(dt,&h);
    for (int i=1;i<=count;i++) {
        drv_integrate(d,h);
        float t = (float)i / count;
        float forward = s->forward + t * (m->forward - s->forward);
        float lateral = s->lateral + t * (m->lateral - s->lateral);
        float yaw = s->yaw + t * (m->yaw - s->yaw);
        rival_wheel_contact(d,p,m,angle,forward,lateral,yaw,0);
    }
    s->forward = m->forward;
    s->lateral = m->lateral;
    s->yaw = m->yaw;
    for (int i=0;i<4;i++) {
        int wheel = rival_wheel_index(i);
        if (!d->env.wheel[i].contact) {
            out->wheel[wheel] = (RivalWheelSlip){0};
            continue;
        }
        const DrvWheel *w = &d->wheel[i];
        out->wheel[wheel] = (RivalWheelSlip){w->gripping ? 0 : w->slip_speed,
                                            d->env.wheel[i].vy,w->utilisation};
    }
    out->pedal = fmaxf(m->brake,m->handbrake);
    return 1;
}
#endif
