/* Class 2 ordinary driving demand. Time advances at the game sound update. */
#ifndef OPENUG2_RIVAL_DEMAND_H
#define OPENUG2_RIVAL_DEMAND_H
#include <math.h>

typedef struct {
    int state, active, accel, brake, steer_positive, steer_negative;
    float mean_delta, mean_steer, clock, entered;
    float delta[3], steering[15];
    unsigned delta_count, delta_next, steer_count, steer_next;
    float accel_on, accel_off, brake_on, brake_off;
    float positive_on, positive_off, negative_on, negative_off;
} RivalDemand;

/* 0x45b7c0, 0x45b4c0. Countdown timers matter at the threshold. */
static inline void rival_demand_gate(int *on, float value, float high, float low,
                                     float rise, float dt, float *up, float *down) {
    if (!*on) {
        *up = value > low ? *up - dt : rise;
        if (value > high || *up < 0) { *on = 1; *down = .5f; }
    } else {
        *down = value > low ? .5f : *down - dt;
        if (*down < 0) { *on = 0; *up = rise; }
    }
}
static inline int rival_demand_step(RivalDemand *s, float speed_mps, float delta_mps,
                                    float steering_deg, int staged, int nitrous, int shifting, float dt) {
    if (!s || !isfinite(speed_mps) || speed_mps < 0 || !isfinite(delta_mps) ||
        !isfinite(steering_deg) || !isfinite(dt) || dt <= 0 ||
        (staged != 0 && staged != 1) || (nitrous != 0 && nitrous != 1) ||
        (shifting != 0 && shifting != 1) || s->state < 0 || s->state > 6 ||
        s->delta_count > 3 || s->delta_next >= 3 || s->steer_count > 15 || s->steer_next >= 15) return 0;
    RivalDemand v = *s;
    if (!v.delta_count) {
        v.accel_on = .4f; v.brake_on = .1f;
        v.positive_on = v.negative_on = .5f;
    }
    v.delta[v.delta_next] = delta_mps; v.delta_next = (v.delta_next + 1) % 3;
    if (v.delta_count < 3) v.delta_count++;
    v.steering[v.steer_next] = steering_deg; v.steer_next = (v.steer_next + 1) % 15;
    if (v.steer_count < 15) v.steer_count++;
    double d = 0, a = 0;
    for (unsigned i = 0; i < v.delta_count; i++) d += v.delta[i];
    for (unsigned i = 0; i < v.steer_count; i++) a += v.steering[i];
    v.mean_delta = (float)(d / v.delta_count); v.mean_steer = (float)(a / v.steer_count);
    rival_demand_gate(&v.accel, v.mean_delta, 1, 0, .4f, dt, &v.accel_on, &v.accel_off);
    rival_demand_gate(&v.brake, -v.mean_delta, 1, .1f, .1f, dt, &v.brake_on, &v.brake_off);
    rival_demand_gate(&v.steer_positive, v.mean_steer, 3, 1, .5f, dt, &v.positive_on, &v.positive_off);
    rival_demand_gate(&v.steer_negative, -v.mean_steer, 3, 1, .5f, dt, &v.negative_on, &v.negative_off);
    /* 0x46d620 compares the sound clock with the time of the last transition. */
    int previous = v.state;
    v.clock += dt;
    float elapsed = v.clock - v.entered;
    switch (v.state) {
    case 0: v.state = staged ? 1 : 3; break;
    case 1: if (!staged) v.state = 3; break;
    case 2: if (v.accel) v.state = 3; break;
    case 3:
        if (elapsed < 1) break;
        if (v.brake && v.steer_positive) v.state = 5;
        else if (v.brake && v.steer_negative) v.state = 6;
        else if (v.brake) v.state = 4;
        else if (speed_mps < 5.f * .44704f) v.state = 2;
        break;
    case 4:
        if (elapsed < .5f) break;
        if (v.brake && v.steer_positive) v.state = 5;
        else if (v.brake && v.steer_negative) v.state = 6;
        else if (v.accel && !v.brake) v.state = 3;
        break;
    case 5: case 6:
        if (elapsed < .5f) break;
        if (v.accel && !v.brake) v.state = 3;
        else if (v.brake) v.state = 4;
        break;
    }
    if (v.state != previous) v.entered = v.clock;
    /* The shift phase entering this sound update gates the new demand. */
    if (!shifting) v.active = nitrous || v.state == 3;
    *s = v; return 1;
}
#endif
