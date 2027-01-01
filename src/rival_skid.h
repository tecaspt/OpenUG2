/* Side controls for a single opponent tyre bank, in 1/1024 units. */
#ifndef OPENUG2_RIVAL_SKID_H
#define OPENUG2_RIVAL_SKID_H
#include "rival_tyre.h"

typedef struct {
    float spin, side, use;
} RivalWheelSlip;

typedef struct RivalSkidInput {
    RivalWheelSlip wheel[4]; /* FL FR RL RR. Both slip components are signed m/s. */
    float lateral, braking, pedal; /* normalized acceleration shares and greater brake pedal */
} RivalSkidInput;

typedef struct {
    int spin, limit, drag;
} RivalSkidLevel;

typedef struct {
    float time, spin[5];
    int drag[5], corner, brake;
} RivalSkidSide;

typedef struct {
    RivalSkidSide side[2]; /* A = left, B = right */
    int next;
} RivalSkid;

static inline int rival_skid_slew(int from, int to, int rise, int fall) {
    if (to > from + rise) return from + rise;
    if (to < from - fall) return from - fall;
    return to;
}

/* Subtract the resting floor before storing each speed. A zeroed window
 * therefore starts at rest. Drag is quantized before filtering, spin after. */
static inline void rival_skid_filter(RivalSkidSide *s, int next, float along, float across,
                                     int tune, int *spin, int *drag) {
    int drift = tune == TYRE_TUNE_DRIFT || tune == TYRE_TUNE_DRIFT_HEAVY;
    int heavy_road = tune == TYRE_TUNE_ROAD_HEAVY;
    float start = drift ? 1.9f : heavy_road ? .64f : .4f;
    float span = (drift ? 12.3f : 11.f) - start;
    float drag_start = drift ? 1.73f : .4f;
    float drag_span = (drift ? 13.5f : heavy_road ? 9.f : 12.f) - drag_start;
    float slip = (drift ? .64f : heavy_road ? .85f : 1.3f) * along;
    float lateral = (drift ? .76f : heavy_road ? 1.21f : 1.2f) * fabsf(across);
    s->spin[next] = fminf(span, fmaxf(0, slip - start));
    s->drag[next] = along < 0 ? (int)(1024 * tyre_unit((lateral - drag_start) / drag_span)) : 0;
    float sum = 0;
    int total = 0;
    for (int i=0;i<5;i++) {
        sum += s->spin[i];
        total += s->drag[i];
    }
    *spin = (int)(1024 * tyre_unit(sum / (5 * span)));
    *drag = total / 5;
}

static inline int rival_skid_hold(RivalSkidSide *s, float speed, float use, float dt, int drift) {
    float threshold = drift ? .5f : .6f;
    float delay = drift ? .12f : .15f;
    if (!(speed > .5f && use > threshold)) s->time = 0;
    else if (s->time <= delay) s->time += dt;
    if (s->time <= delay) return 0;
    return (int)(1024 * tyre_unit((use - threshold) / (1 - threshold)));
}

/* Select with tyre_tune_pick(). The sound bank IDs have a different order.
 * One update of the opponent sound controller. The level for each side is
 * truncated before the bank average. Contact gain is applied downstream. */
static inline RivalSkidLevel rival_skid_step(RivalSkid *v, const RivalTyrePose *p,
                                             const RivalSkidInput *in, int tune, float dt) {
    int drift = tune == TYRE_TUNE_DRIFT || tune == TYRE_TUNE_DRIFT_HEAVY;
    int heavy = tune == TYRE_TUNE_ROAD_HEAVY || tune == TYRE_TUNE_DRIFT_HEAVY;
    RivalSkidLevel out = {0};
    if (!v || !p || !in || !isfinite(dt) || dt <= 0) return out;
    float angle = p->forward >= 1 && isfinite(p->angle) ? p->angle : 0;
    float turn_weight = drift ? .419f : heavy ? .5f : .6f;
    float brake_weight = drift ? .775f : .65f;
    int body = rival_tyre_body_peak(p->forward, angle, drift, heavy);
    int braking = in->pedal > .15f;
    int corner_rise = drift ? (heavy ? 20 : 23) : (heavy ? 30 : 20);
    int corner_fall = drift ? 60 : heavy ? 50 : 45;
    int brake_rise = drift ? 30 : heavy ? 40 : 35;
    int brake_fall = drift || heavy ? 39 : 40;
    for (int side=0;side<2;side++) {
        RivalSkidSide *s = &v->side[side];
        float use = 0, along = 0, across = 0;
        for (int i=side;i<4;i+=2) {
            const RivalWheelSlip *w = &in->wheel[i];
            if (isfinite(w->use)) use = fmaxf(use, fabsf(w->use));
            if (!(p->contact_mask & (1u << i))) continue;
            if (isfinite(w->spin)) along += w->spin;
            if (isfinite(w->side)) across += w->side;
        }
        int spin, drag;
        rival_skid_filter(s, v->next, along, across, tune, &spin, &drag);
        int held = rival_skid_hold(s, p->speed, use, dt, drift);
        int corner = (int)(held * turn_weight * tyre_unit(in->lateral));
        s->corner = rival_skid_slew(s->corner, corner, corner_rise, corner_fall);
        int brake = braking ? (int)(held * brake_weight * tyre_unit(in->braking)) : 0;
        s->brake = rival_skid_slew(s->brake, brake, brake_rise, brake_fall);
        int limit = body + s->corner;
        out.spin += spin;
        out.limit += ((angle > 0) == side) ? limit : limit / 2;
        out.drag += (int)(s->brake * brake_weight);
        if (braking) out.drag += (int)(drag * (1 - brake_weight));
    }
    v->next = (v->next + 1) % 5;
    out.spin /= 2;
    out.limit /= 2;
    out.drag /= 2;
    return out;
}
#endif
