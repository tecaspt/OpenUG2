#ifndef OPENUG2_SKY_MORPH_H
#define OPENUG2_SKY_MORPH_H
#include "nfsu2.h"
#include <math.h>
#include <stdint.h>
typedef struct {
    int64_t ticks;
    float transition;
    int night_phase, transition_active;
    unsigned ring_index;
} SkyClock;
static void sky_clock_reset(SkyClock *s) {
    *s=(SkyClock){.ticks=4000};
}
static float sky_clock_step(SkyClock *s, float dt) {
    s->ticks+=(int64_t)floorf(dt*4000.0f+0.5f);
    if (!s->transition_active && (s->ticks/4000)%300==60) {
        s->transition_active=1; s->transition=0.0f;
        s->ring_index=(s->ring_index+2u)&7u;
    }
    float progress=0.0f;
    if (s->transition_active) {
        s->transition+=dt; progress=0.5f+0.5f*fminf(s->transition/20.0f,1.0f);
        if (s->transition>=20.0f) { s->transition_active=0; s->night_phase=!s->night_phase; progress=0.0f; }
    }
    return s->night_phase?progress:1.0f-progress;
}
/* Dome entries of the retail ring; each is followed by its cap. */
static int sky_morph_profile(unsigned ring_index) {
    static const int profiles[4]={N2_SKY_SUNRISE,N2_SKY_NIGHT,N2_SKY_SUNSET,N2_SKY_NIGHT};
    return profiles[(ring_index & 7u)/2u];
}
static int sky_morph_previous(unsigned ring_index) {
    return sky_morph_profile((ring_index-2u)&7u);
}
static int sky_morph_initial_profile(int enabled) {
    return enabled ? sky_morph_profile(0) : N2_SKY_NIGHT;
}
#endif
