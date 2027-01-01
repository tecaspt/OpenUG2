/* Pre-map bank inputs measured on fitted stock turbo families. See AUDIO.md. */
#ifndef OPENUG2_RIVAL_TURBO_LEVEL_H
#define OPENUG2_RIVAL_TURBO_LEVEL_H
#include <math.h>
#include "turbo_sound.h"

/* State 0 is the sustained pair. States 1 and 2 are the two release levels.
 * The recording and the gain curves themselves come from the installed bank. */
static inline float rival_turbo_level(int bank, int state) {
    if ((unsigned)state > 2 || (bank != TURBO_SML1 * TURBO_STAGES &&
        bank != TURBO_SML2 * TURBO_STAGES && bank != TURBO_MED * TURBO_STAGES)) return 0;
    if (!state) return 6499.f / 32768.f;
    /* Origin-constrained fits of the measured input against held spool share. */
    if (bank == TURBO_SML1 * TURBO_STAGES) return state == 1 ? .747654f : .503522f;
    if (bank == TURBO_SML2 * TURBO_STAGES) return state == 1 ? .671363f : .457748f;
    return state == 1 ? .732394f : .549315f;
}

/* 0x4728bc. The first second holds full volume. The following two seconds use
 * a cosine gain. Time beyond the first second carries to the next update. */
typedef struct { float elapsed; int ramp; } RivalSustain;
static inline float rival_turbo_sustain(RivalSustain *s, float share, float dt) {
    if (share < 1) { *s = (RivalSustain){0}; return 1; }
    s->elapsed += dt;
    if (!s->ramp) {
        if (s->elapsed > 1) { s->elapsed -= 1; s->ramp = 1; }
        return 32767.f / 32768.f;
    }
    s->elapsed = fminf(2, s->elapsed);
    int step = (int)(153.6f * s->elapsed);
    int q15 = (int)(32767.0 * cos(3.141592653589793 * step / 1022.0));
    return q15 / 32768.f;
}
#endif
