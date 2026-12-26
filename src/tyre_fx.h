/* Per-wheel skid effects; resource and trigger trace: docs/parity/TYRE-SMOKE.md. */
#ifndef OPENUG2_TYRE_FX_H
#define OPENUG2_TYRE_FX_H
#include "nos_purge.h"
#include "drive_stage1.h"

enum { TYRE_FX_SURFACES = 29 };
typedef struct { float age[4]; unsigned mask; } TyreFxState;
typedef struct { int contact, gripping, surface; float slip, lateral, point[3]; } TyreFxWheel;

typedef struct { TyreFxState state; NosPurgeFx fx[TYRE_FX_SURFACES]; } TyreFxCar;

/* The skid effect of a surface ID (names at 0x800ee0 + 0x5c). */
static inline const char *tyre_fx_group(int surface) {
    switch (surface) {
    case 0: case 17: case 18: case 19: case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27: case 28: return "";
    case 4: return "XEM_ROADSKBLUE";
    case 5: return "XEM_ROADSKYELW";
    case 6: return "XEM_ROADSKRED";
    case 8: case 9: return "XETT_DIRTRD_SK";
    case 10: case 11: case 12: case 16: return "XETT_RRCSSW_SK";
    case 13: return "XETT_PUDDLE_SK";
    case 14: return "XETT_DEEPWATER_SK";
    case 15: return "XETT_GRASS_SK";
    default: return "XETT_ROAD_SK";
    }
}
/* Slip speeds between which the effect grows (0x800ee0 + 0x60, + 0x64), m/s: all roads alike, looser ground sooner. */
static inline float tyre_fx_high(int surface) { return surface >= 1 && surface <= 7 ? 40 : 20; }
/* Strength 0..1 of one wheel after one tick: slip between the surface's ends, in steps by how long it has slipped (0x5f5896). */
static inline float tyre_fx_condition(TyreFxState *s, int i, const TyreFxWheel *w, float dt) {
    const float low = 5;
    float slip = hypotf(w->slip, w->lateral);
    if (!w->contact || w->gripping || !isfinite(slip) || slip <= low) { s->age[i] = 0; return 0; }
    float age = s->age[i] += dt;
    float strength = (slip - low) / (tyre_fx_high(w->surface) - low);
    strength *= age < .15f ? 0 : age < .7f ? .25f : age < 2 ? .5f : age < 4 ? .75f : 1;
    return fminf(strength, 1);
}
static inline void tyre_fx_drive(const Stage1Drive *s, TyreFxWheel out[4]) {
    for (int i = 0; i < 4; i++) {
        const DrvWheel *w = &s->drivetrain.wheel[i];
        const DrvWheelEnv *e = &s->drivetrain.env.wheel[i];
        out[i].contact = s->contact_ready && s->prepared && s->contacts.wheel[i].contact && e->contact;
        out[i].gripping = w->gripping; out[i].surface = s->contacts.wheel[i].surface;
        out[i].slip = w->slip_speed; out[i].lateral = e->vy;
        memcpy(out[i].point, s->contacts.wheel[i].point, sizeof out[i].point);
        out[i].point[2] += s->drivetrain.car.wheel_radius[i];   /* the effect hangs on the wheel's centre */
    }
}
/* Each wheel gets its own attachment and burst. Particle values remain in the BUN records. */
static inline void tyre_fx_emit(NosPurgeFx *fx, const NosPurge *g, const TyreFxWheel *w,
                                const float velocity[3], float heading, float strength) {
    float model[16] = {0}, nozzle[2][2][3] = {{{0}}};
    uint8_t have[2][2] = {{1,0},{0,0}};
    model[0] = model[5] = cosf(heading); model[1] = sinf(heading); model[4] = -model[1];
    model[10] = model[15] = 1; memcpy(model + 12, w->point, sizeof w->point);
    if (strength > 0) nos_purge_emit(fx, g, (const float (*)[2][3])nozzle, (const uint8_t (*)[2])have,
                                    model, velocity, w->point, strength);
}
/* Called by the simulation, never by a view. No elapsed simulation ticks means no mutation. */
static inline void tyre_fx_update(TyreFxCar *car, const NosPurge effect[TYRE_FX_SURFACES],
                                  const TyreFxWheel wheel[4], const float velocity[3], float heading, int ticks, float dt) {
    for (int tick = 0; tick < ticks; tick++) {
        car->state.mask = 0;
        for (int i = 0; i < 4; i++) {
            int s = wheel[i].surface;
            if (s < 0 || s >= TYRE_FX_SURFACES) { car->state.age[i] = 0; continue; }
            float strength = tyre_fx_condition(&car->state, i, &wheel[i], dt);
            if (strength > 0 && effect[s].nemitter) {
                car->state.mask |= 1u << i;
                tyre_fx_emit(&car->fx[s], &effect[s], &wheel[i], velocity, heading, strength);
            }
        }
        for (int s = 0; s < TYRE_FX_SURFACES; s++) nos_purge_step(&car->fx[s], &effect[s], dt);
    }
}
#endif
