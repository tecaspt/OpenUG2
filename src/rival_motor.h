/* Sound-only drive for an opponent. Never writes back to the race car.
 * The speed and RPM fits use ordinary races, Drift and Street X. See AUDIO.md. */
#ifndef OPENUG2_RIVAL_MOTOR_H
#define OPENUG2_RIVAL_MOTOR_H
#include "rival_demand.h"
#include "rival_shift.h"
#include "rival_turbo.h"

typedef struct {
    RivalDemand demand;
    RivalTurboInput input;
    RivalShift shift;
    float rpm, scale, ramp_from, ramp_rpm;
    int gear, starting;
} RivalMotor;
enum { RIVAL_ROAD, RIVAL_DRIFT, RIVAL_STREET_X };
typedef struct RivalMotion {
    float speed, change, steering, top_mps;
    int gears, staged, nitrous, mode;
} RivalMotion;
typedef struct { float torque, demand; int rpm, phase, gear; } RivalMotorFrame;

/* Gear 2 is first. Fit the launch separately on road and Drift. Street X
 * observations only reached second. Higher Street X rates are extrapolated. */
static inline float rival_rpm_rate(int gear, int mode) {
    if (mode == RIVAL_STREET_X) return 4066.667f * expf(-.891998f * (gear - 2));
    if (mode == RIVAL_DRIFT) return gear == 2 ? 4050 : 2155.121f * expf(-.576077f * (gear - 3));
    return gear == 2 ? 4077 : 2139.274f * expf(-.5906723f * (gear - 3));
}
static inline float rival_rpm_lower(int gear) {
    float x = gear - 3;
    return 6192.857f + x * (519.286f - 53.5714f * x);
}
static inline int rival_rpm_gear(float speed, float top, int gears, int mode) {
    float factor = mode == RIVAL_DRIFT ? 1.65f : mode == RIVAL_STREET_X ? 1.25f : 1.22f;
    float ratio = 8 * factor * speed / top;
    return (int)fmaxf(2, fminf(gears + 1, ratio));
}
static inline float rival_rpm_move(float value, float goal, float step) {
    return value + fminf(step, fmaxf(-step, goal - value));
}

/* Only the end time of a downshift depends on the bank's RPM interpolation.
 * The turbo reads the raw sound RPM throughout. The next ramp begins at the
 * last engine output before the preceding ramp's clock advanced past its end. */
static inline void rival_motor_downshift(RivalMotor *v, int prior, float previous_rpm) {
    int phase = v->shift.phase;
    if (phase < 4) return;
    if (phase != prior) {
        v->ramp_from = phase == 4 ? previous_rpm : v->ramp_rpm;
        if (phase == 7) {
            float ms = truncf(.85f * fabsf(v->ramp_from - v->rpm));
            v->shift.down_end = ms < 1 ? .01f : fminf(800, ms) * .001f;
        }
    }
    float elapsed = v->shift.elapsed;
    float scale = v->shift.gear == 2 ? .7f : 1;
    if (phase == 4) v->ramp_rpm = v->ramp_from - 800 * (elapsed / .25f);
    if (phase == 5) {
        float t = elapsed / (.6f * scale);
        v->ramp_rpm = v->ramp_from + (9200 - v->ramp_from) * .5f * (1 - cosf(3.14159265f * t));
    }
    if (phase == 6) v->ramp_rpm = v->ramp_from - 500 * (elapsed / (.37f * scale));
}

/* One sound update. The previous demand and speed-change filter select the
 * step size, then the current demand supplies its direction (0x47c622). */
static inline int rival_motor_step(RivalMotor *s, const RivalMotion *m, float dt, RivalMotorFrame *out) {
    if (!s || !m || !out || !isfinite(m->top_mps) || m->top_mps <= 0 ||
        m->gears < 1 || m->gears > 6 || (unsigned)m->mode > RIVAL_STREET_X) return 0;
    RivalMotor v = *s;
    if (!v.gear || (m->staged && v.demand.state > 1)) {
        v = (RivalMotor){.rpm=1000, .scale=.1f, .gear=2};
    }
    int phase = v.shift.phase, powered = v.demand.active;
    float previous_rpm = v.rpm;
    float coast = m->mode == RIVAL_ROAD ? 2.5f : 1.5f;
    float step = dt * rival_rpm_rate(v.gear, m->mode) * (powered ? 1 : coast);
    if (v.gear < 5) step *= v.scale;
    if (!rival_demand_step(&v.demand, m->speed, m->change, m->steering, m->staged,
                           m->nitrous, phase != 0, dt)) return 0;
    v.scale = fminf(1, fmaxf(.1f, fabsf(v.demand.mean_delta) / .18f));
    float torque;
    if (!rival_turbo_input_step(&v.input, v.demand.active, &torque)) return 0;

    int start = 0;
    if (phase) {
        /* Use the fitted mean of the per-shift variation at the destination. */
        v.rpm = phase < 4 ? rival_rpm_lower(v.gear) + 455 : 8000;
    } else if (m->staged) {
        v.gear = 2; v.rpm = 1000;
    } else {
        if (!powered && v.demand.active && v.gear == 2 && v.rpm <= 1500 && m->speed <= 15*.44704f)
            v.starting = 1;
        if (v.demand.active) {
            float goal = m->speed < 5*.44704f && v.demand.mean_delta < 1 ? 9000 : 10000;
            v.rpm = rival_rpm_move(v.rpm, goal, step);
        } else if (m->speed < 3*.44704f) v.rpm = rival_rpm_move(v.rpm, 1000, 50);
        else v.rpm = rival_rpm_move(v.rpm, 4000, step);
    }
    if (!m->staged) {
        int next = rival_rpm_gear(m->speed, m->top_mps, m->gears, m->mode);
        if (next - v.gear >= 2 || v.gear - next >= 2) v.gear = next;
        if (v.rpm > 9300 && m->gears > 1) {
            start = 1;
            v.gear = next < 3 ? 3 : next;
        } else if (v.gear > 2 && v.rpm < rival_rpm_lower(v.gear)) {
            start = -1;
            v.gear = m->speed > 10*.44704f && next < 3 ? 3 : next;
        }
    }
    if (start && phase) v.shift = (RivalShift){0};
    float cut = rival_shift_step(&v.shift, start, v.gear, v.input.raw, 0, dt);
    if (v.shift.phase != phase) v.shift.gear = v.gear;
    rival_motor_downshift(&v, phase, previous_rpm);
    if (v.shift.phase) {
        if (!rival_turbo_input_override(&v.input, cut, &torque)) return 0;
    } else if (v.starting) {
        if (!rival_turbo_input_override(&v.input, v.input.raw, &torque)) return 0;
    }
    if (!v.demand.active || v.input.raw >= 100 || v.shift.phase) v.starting = 0;
    *out = (RivalMotorFrame){torque, v.demand.active ? 100 : 0, (int)v.rpm, v.shift.phase, v.gear};
    *s = v; return 1;
}
#endif
