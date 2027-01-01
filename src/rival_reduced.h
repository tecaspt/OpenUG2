/* Reduced wheel motion for opponent sound. The force on a tyre changes
 * its rotation here. Body motion is always read from the race simulation. */
#ifndef OPENUG2_RIVAL_REDUCED_H
#define OPENUG2_RIVAL_REDUCED_H
#include "rival_wheel.h"
#include "physics.h"

typedef struct {
    float omega[4], reaction[4], load[4], rpm;
    float forward, lateral, yaw, speed;
    int gear, ready;
    unsigned locked;
} RivalReduced;

/* Wheel order FL FR RR RL. The selected gear is returned through gear. */
static inline float rival_reduced_rpm(const DrvCar *c, const float omega[4], int reverse, int *gear) {
    float front = .5f * (omega[0] + omega[1]) * c->final_front;
    float rear = .5f * (omega[2] + omega[3]) * c->final_rear;
    float driven = c->rear_share < .2f ? front : c->rear_share > .8f ? rear : .5f * (front + rear);
    int g = reverse ? DRV_GEAR_R : *gear;
    if (!reverse && (g < 2 || g > c->gear_count + 1)) g = 2;
    float rpm = driven * c->ratio[g] * DRV_KR;
    if (!reverse) {
        while (g < c->gear_count + 1 && rpm > c->up_rpm[g]) {
            g++; rpm = driven * c->ratio[g] * DRV_KR;
        }
        while (g > 2 && rpm < c->down_rpm[g]) {
            g--; rpm = driven * c->ratio[g] * DRV_KR;
        }
    }
    *gear = g;
    return fminf(c->max_rpm, fmaxf(c->idle_rpm, rpm));
}
static inline float rival_reduced_torque(const DrvCar *c, float rpm, float gas) {
    if (rpm <= c->idle_rpm && gas < .1f) return 0;
    float drive = (float)drv_curve(c->torque,DRV_TORQUE_SAMPLES,c->idle_rpm,c->max_rpm,rpm);
    float coast = (float)drv_curve(c->engine_brake,DRV_BRAKE_SAMPLES,c->idle_rpm,c->max_rpm,rpm);
    return gas * drive - (1 - gas) * coast;
}
/* Measured longitudinal reaction versus 3D speed in m/s. */
static inline float rival_reduced_reaction(float speed) {
    float v = fabsf(speed);
    return fminf(.5f, fminf(.05f + .136f * v, .5f - .178f * (20 - v) / 18));
}

/* The model keeps its previous force along the body axis. The threshold
 * and 50 kN cap apply to the two-dimensional force before rotation. */
static inline float rival_reduced_force(float x, float y, float load, float factor, float co, float sn) {
    float speed = hypotf(x,y);
    float gain = 1.25f * load;
    if (speed > .05f) gain *= factor;
    if (gain * speed > 50) gain = 50 / speed;
    return -gain * (co*x - sn*y);
}

/* Estimate support about the mass centre. The race host provides vertical
 * support in m/s² per quarter mass and no aero load. On a level straight
 * the axle totals balance weight and the two downward forces at +/-1 m.
 * The pitch and roll terms use the acceleration at the body, in m/s². */
static inline void rival_reduced_load(const RivalWheelSpec *p, const RivalWheelMotion *m,
                                       float speed, float ax, float ay, float load[4]) {
    const RivalReducedSpec *q = &p->reduced;
    float mass = p->drive.mass;
    float facing = speed > 0 ? fmaxf(0,m->forward/speed) : 0;
    float air = speed * fmaxf(.4f,facing*facing);
    float down = (q->front + q->rear)*air;
    float balance = (q->front - q->rear)*air;
    float rear = (p->tyres.mount[0][0] - q->centre[0])/p->wheelbase;
    for (int i=0;i<4;i++) {
        int wheel = rival_wheel_index(i);
        float share = .5f * (i<2 ? 1-rear : rear);
        float height = q->height[i/2];
        float vertical = .25f * mass * (m->support[wheel] - PHYS_RIDE_G);
        float pitch = (i<2 ? .5f : -.5f) * (balance + mass * ax * height) / p->wheelbase;
        float roll = (wheel&1 ? -1 : 1) * share * mass * ay * height / p->track;
        float force = share * (mass*9.8f + down) + vertical + pitch + roll;
        load[i] = m->contact_mask&(1u<<wheel) ? fmaxf(0,force) : 0;
    }
}

static inline void rival_reduced_start(RivalReduced *s, const DrvCar *c, const RivalWheelState *full,
                                        const RivalWheelMotion *m, float speed, int reverse) {
    *s = (RivalReduced){.ready=1,.gear=2,.forward=m->forward,.lateral=m->lateral,.yaw=m->yaw,.speed=speed};
    if (full && full->ready) {
        s->gear = full->drive.gear;
        s->forward = full->forward;
        s->lateral = full->lateral;
        s->yaw = full->yaw;
        for (int i=0;i<4;i++) s->omega[i] = full->drive.wheel[i].omega;
    } else {
        for (int i=0;i<4;i++) s->omega[i] = m->forward / c->wheel_radius[i];
    }
    s->rpm = rival_reduced_rpm(c,s->omega,reverse,&s->gear);
}

/* Front and rear use the opposite final drive for wheel torque. Shaft
 * speed above uses the final drive on the same axle. The lock has separate
 * apply and release thresholds. */
static inline void rival_reduced_rotate(RivalReduced *s, const DrvCar *c, float torque,
                                         float brake, float react, float h) {
    for (int i=0;i<4;i++) {
        unsigned bit = 1u<<i;
        float w = s->omega[i];
        float share = i<2 ? 1-c->rear_share : c->rear_share;
        float final = i<2 ? c->final_rear : c->final_front;
        float reaction = s->reaction[i] * react;
        if (share>0) reaction /= 1.25f;
        float drag = .5f*brake * fmaxf(-20,fminf(20,w));
        if (brake < .2f) s->locked &= ~bit;
        if (brake > .95f && fabsf(w)<30) s->locked |= bit;
        if (s->locked & bit) s->omega[i] = 0;
        else s->omega[i] = w + h/.008f * (torque*share*final - drag - reaction);
    }
}

/* The public longitudinal slip here is tread-relative vehicle speed.
 * The full wheel model publishes the other sign. Grip usage stays zero. */
static inline int rival_reduced_step(RivalReduced *s, const RivalWheelSpec *p, const RivalWheelState *full,
                                     const RivalWheelMotion *m, float speed, int reverse,
                                     float dt, RivalSkidInput *out) {
    if (!s || !out || !(dt > 0 && dt <= .1f) || !rival_wheel_motion_ok(p,m) ||
        !(speed>=0) || !isfinite(speed) ||
        !(p->reduced.factor>=.25f && p->reduced.factor<=.5f)) return 0;
    const DrvCar *c = &p->drive;
    const RivalReducedSpec *q = &p->reduced;
    int first = !s->ready;
    if (first) rival_reduced_start(s,c,full,m,speed,reverse);
    float ax = (m->forward - s->forward)/dt - m->yaw*m->lateral;
    float ay = (m->lateral - s->lateral)/dt + m->yaw*m->forward;
    float load[4];
    rival_reduced_load(p,m,speed,ax,ay,load);
    if (first) for (int i=0;i<4;i++) s->load[i]=load[i];
    float steer = m->steer*(6.28318530718f/65536.f);
    float co = cosf(steer), sn = sinf(steer);
    float brake = fmaxf(m->brake,.5f*m->handbrake);
    int n = (int)(70*dt) + 1;
    float h = dt/n;
    for (int j=1;j<=n;j++) {
        float t = (float)j/n;
        float forward = s->forward + t*(m->forward - s->forward);
        float lateral = s->lateral + t*(m->lateral - s->lateral);
        float yaw = s->yaw + t*(m->yaw - s->yaw);
        float react = rival_reduced_reaction(s->speed + (float)(j-1)/n*(speed - s->speed));
        float torque = .5f * c->ratio[s->gear] * rival_reduced_torque(c,s->rpm,m->gas);
        rival_reduced_rotate(s,c,torque,brake,react,h);
        for (int i=0;i<4;i++) {
            int wheel = rival_wheel_index(i);
            float a = i<2 ? co : 1, b = i<2 ? sn : 0;
            const float *mount = p->tyres.mount[i];
            float vx = forward - yaw * (mount[1]-q->centre[1]);
            float vy = lateral + yaw * (mount[0]-q->centre[0]);
            float x = a*vx+b*vy - c->wheel_radius[i]*s->omega[i];
            float y = a*vy-b*vx;
            float support = s->load[i] + t*(load[i]-s->load[i]);
            s->reaction[i] = rival_reduced_force(x,y,support,q->factor,a,b);
            out->wheel[wheel] = m->contact_mask&(1u<<wheel) ? (RivalWheelSlip){x,y,0} : (RivalWheelSlip){0};
        }
        s->rpm = rival_reduced_rpm(c,s->omega,reverse,&s->gear);
    }
    s->forward=m->forward; s->lateral=m->lateral; s->yaw=m->yaw; s->speed=speed;
    for (int i=0;i<4;i++) s->load[i]=load[i];
    out->pedal = fmaxf(m->brake,m->handbrake);
    return 1;
}

/* A local player can make contact while this rival is already moving.
 * The replacement solver inherits the gear and wheel speeds. */
static inline int rival_reduced_resume(RivalWheelState *full, const RivalReduced *s,
                                       const RivalWheelSpec *p, const RivalWheelMotion *m) {
    if (!full || !s || !s->ready || !rival_wheel_motion_ok(p,m) ||
        s->gear<0 || s->gear>p->drive.gear_count+1) return 0;
    Drivetrain *d = &full->drive;
    if (!rival_wheel_init(d,p,s->rpm)) return 0;
    full->forward=s->forward; full->lateral=s->lateral; full->yaw=s->yaw;
    d->gear=d->target_gear=s->gear;
    d->mode=DRV_CLUTCH_LOCKED;
    d->engage=1;
    for (int i=0;i<4;i++) d->wheel[i].omega=s->omega[i];
    drv_post(d);
    float angle[4];
    lat_geometry(m->steer,p->wheelbase,p->track,angle);
    rival_wheel_contact(d,p,m,angle,s->forward,s->lateral,s->yaw,0);
    full->ready=1;
    return 1;
}
#endif
