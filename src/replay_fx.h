/* Recorded inputs for the existing wheel and exhaust effects; no particles in the ring. */
#ifndef OPENUG2_REPLAY_FX_H
#define OPENUG2_REPLAY_FX_H
#include "replay.h"
#include "tyre_fx.h"
#include "tire_marks.h"
static inline int16_t replay_fx_short(float x, float scale) {
    x *= scale;
    return (int16_t)(!isfinite(x) ? 0 : x > 32767 ? 32767 : x < -32767 ? -32767 : roundf(x));
}
static inline void replay_fx_pack(ReplayFx *f, const float pos[3], const TyreFxWheel wheel[4],
                                  const TmWheelIn marks[4], const float origin[3], const float velocity[3]) {
    for (int k = 0; k < 3; k++) {
        f->origin[k] = replay_fx_short(origin[k] - pos[k], 1000);
        f->velocity[k] = replay_fx_short(velocity[k], 100);
    }
    for (int i = 0; i < 4; i++) {
        ReplayWheelFx *w = &f->wheel[i]; const TmWheelIn *m = &marks[i];
        w->flags = (wheel[i].contact ? 1 : 0) | (wheel[i].gripping ? 2 : 0) |
            (m->contact ? 4 : 0) | (m->masked ? 8 : 0) | (m->sliding ? 16 : 0);
        w->surface = (uint8_t)wheel[i].surface;
        w->slip = replay_fx_short(wheel[i].slip, 100); w->lateral = replay_fx_short(wheel[i].lateral, 100);
        w->load = replay_fx_short(m->N, 100);
        w->utilisation = (uint8_t)fminf(255, fmaxf(0, roundf(m->u * 255)));
        w->width = (uint8_t)fminf(255, fmaxf(0, roundf(m->width * 255)));
        for (int k = 0; k < 3; k++) {
            w->point[k] = replay_fx_short(wheel[i].point[k] - pos[k], 1000);
            w->centre[k] = replay_fx_short(m->C[k] - pos[k], 1000);
            w->velocity[k] = replay_fx_short(m->U[k], 100);
            w->axis[k] = (int8_t)replay_fx_short(m->l[k], 127);
        }
    }
}
static inline void replay_fx_unpack(const ReplayFx *f, const float pos[3], TyreFxWheel wheel[4],
                                    TmWheelIn marks[4], float origin[3], float velocity[3]) {
    for (int k = 0; k < 3; k++) { origin[k] = pos[k] + f->origin[k] * .001f; velocity[k] = f->velocity[k] * .01f; }
    for (int i = 0; i < 4; i++) {
        const ReplayWheelFx *w = &f->wheel[i]; TmWheelIn *m = &marks[i];
        wheel[i].contact = !!(w->flags & 1); wheel[i].gripping = !!(w->flags & 2);
        wheel[i].surface = w->surface; wheel[i].slip = w->slip * .01f; wheel[i].lateral = w->lateral * .01f;
        m->contact = !!(w->flags & 4); m->masked = !!(w->flags & 8); m->sliding = !!(w->flags & 16);
        m->surface = w->surface; m->u = w->utilisation / 255.f; m->width = w->width / 255.f; m->N = w->load * .01f;
        for (int k = 0; k < 3; k++) {
            wheel[i].point[k] = pos[k] + w->point[k] * .001f;
            m->C[k] = pos[k] + w->centre[k] * .001f;
            m->U[k] = w->velocity[k] * .01f; m->l[k] = w->axis[k] / 127.f;
        }
    }
}
#endif
