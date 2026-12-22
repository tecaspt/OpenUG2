#ifndef TURBO_BOOST_H
#define TURBO_BOOST_H
/* Live turbo boost state machine, retail tick 0x5a0f30 (init 0x5aa6c4 / 0x457b00).
 * Header-only so every target that links drivetrain.c needs no extra object. */
#include <math.h>
#include "retail_sin16.h"

typedef struct TurboBoost {
    float M;        /* max(0, secondary torque samples), set once at init */
    float boost, lift, timer, peak;
    int   state;    /* 0 vacuum, 1 spool, 2 blow-off */
} TurboBoost;

static inline void turbo_init(TurboBoost *t, float max_torque) {
    *t = (TurboBoost){0};
    t->M = max_torque > 0.0f ? max_torque : 0.0f;
}

/* One call per physics substep (dt = substep), after the rev-limiter update.
 * rpm = omega * 9.549304 (0x7a1d28); t0/t2 = idle / max rpm; u = limiter?0:mc*throttle. */
static inline void turbo_tick(TurboBoost *t, float dt, float rpm, float throttle_in,
                              int limiter, float t0, float t2) {
    if (!(t->M > 0.0f) || dt == 0.0f) return;
    const float u = limiter ? 0.0f : throttle_in;
    const float hi = t->M / 0.19f;              /* 0x7a18e4 */
    const float vac = -(0.25f * hi);            /* 0x7a18e8 */
    const float span = t2 - t0;
    if (t->state == 0) {
        if (u >= 0.3f) { t->state = 1; return; }  /* 0x7a18ec */
        float f = 2.0f * (rpm - t0) / span;       /* 0x7a18f0 */
        t->boost = vac * fminf(1.0f, f);
    } else if (t->state == 1) {
        if (u < 0.3f) {
            if (limiter) return;
            t->state = 2; t->timer = dt; t->lift = t->boost; return;
        }
        t->boost = fminf(hi, t->boost + (rpm - t0) / span * fminf(1.0f, u) * 2.0f * dt);
    } else {
        float b = t->timer + 1.1f;                /* 0x787598 */
        float s = retail_sin16(b * b * b * b * 6.5f + 1.5707964f);  /* 0x7a1900 */
        float r = vac + t->lift / hi / t->timer * 0.015f * s;       /* 0x7a18fc */
        r = fminf(t->lift, fmaxf(r, 2.0f * vac));
        int done = 0;
        if (t->peak == 0.0f) t->peak = r;
        else if ((r > t->boost && r < t->peak) || (r < t->boost && r > t->peak)) {
            if (fabsf(t->boost - t->peak) < 0.15f) done = 1;   /* 0x7a18f4 */
            else t->peak = t->boost;
        }
        t->timer += dt; t->boost = r;
        if (done || t->timer > 0.5f) { t->state = 0; t->peak = 0.0f; }  /* 0x7a18f8 */
    }
}
#endif
