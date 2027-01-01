/* Class 2 shift sound torque timing. Time is in seconds. */
#ifndef OPENUG2_RIVAL_SHIFT_H
#define OPENUG2_RIVAL_SHIFT_H
#include <math.h>

typedef struct {
    int phase, gear;
    float elapsed, concurrent, start_value, down_end;
} RivalShift;

/* Invalid input leaves the controller unchanged and returns the raw input. */
static inline float rival_shift_step(RivalShift *s, int start, int gear, float raw_torque,
                                     float down_end_seconds, float dt) {
    if (!s || (start != -1 && start != 0 && start != 1) || gear < 2 || gear > 7 ||
        !isfinite(raw_torque) || raw_torque < 0 || raw_torque > 100 ||
        !isfinite(down_end_seconds) || down_end_seconds < 0 || down_end_seconds > .8f ||
        !isfinite(dt) || dt < 0 || s->phase < 0 || s->phase > 7) return raw_torque;
    RivalShift v = *s;
    if (!v.phase) {
        if (!start) return raw_torque;
        v.phase = start > 0 ? 1 : 4; v.gear = gear; v.elapsed = 0;
        v.concurrent = 0; v.start_value = raw_torque;
        v.down_end = down_end_seconds > 0 ? down_end_seconds : .01f;
    }
    v.elapsed += dt;
    if (v.phase == 2 || v.phase == 3) v.concurrent += dt;
    int next = v.phase;
    if (v.phase == 1 && v.elapsed > 450 * .001f) next = 2;
    else if (v.phase == 2 && v.elapsed > 320 * .001f) next = 3;
    else if (v.phase == 3 && (v.gear >= 5 || v.concurrent > .55f)) next = 0;
    else if (v.phase == 4 && v.elapsed > .25f) next = 5;
    else if (v.phase == 5 && v.elapsed > .6f * (v.gear == 2 ? .7f : 1.f)) next = 6;
    else if (v.phase == 6 && v.elapsed > .37f * (v.gear == 2 ? .7f : 1.f)) next = 7;
    else if (v.phase == 7 && v.elapsed > v.down_end) next = 0;
    if (next != v.phase) {
        v.phase = next; v.elapsed = 0;
        /* 0x46f000 starts the auxiliary hold on phase-2 entry. Unlike
         * its RPM ramp, that hold consumes the entry update immediately. */
        if (next == 2) v.concurrent = dt;
        if (next == 5) v.start_value = 0;
        if (next == 6) v.start_value = 100;
        if (next == 7) v.start_value = 0;
    }
    float out = raw_torque, f;
    if (v.phase == 1 || v.phase == 4) {
        f = fminf(1, v.elapsed / (v.phase == 1 ? .1f : .05f)); out = v.start_value * (1-f);
    } else if (v.phase == 5) {
        f = fminf(1, v.elapsed / .215f); out = v.start_value + (100-v.start_value)*f;
    } else if (v.phase == 6) {
        f = fminf(1, v.elapsed / .215f); out = v.start_value * (1-f);
    } else if (v.phase == 7) {
        f = fminf(1, v.elapsed / .06f); out = v.start_value + (raw_torque-v.start_value)*f;
    }
    *s = v; return out;
}
#endif
