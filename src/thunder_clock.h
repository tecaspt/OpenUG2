/* Game-time waits and eligible sound updates for thunder requests. */
#ifndef OPENUG2_THUNDER_CLOCK_H
#define OPENUG2_THUNDER_CLOCK_H
#include "sfx_random.h"
#include <math.h>

typedef struct {
    float elapsed;
    unsigned delay, count;
} ThunderClock;

typedef enum { THUNDER_NONE, THUNDER_LIGHT, THUNDER_HEAVY } ThunderRequest;

/* Dry time counts toward the next wait. Only eligible wet updates can
 * advance the counter after that wait. A playing stream consumes the
 * attempt without drawing a new delay. A pending request has no voice. */
static inline ThunderRequest thunder_clock_tick(ThunderClock *s, uint32_t *seed,
                                                float dt, float rain, int loading, int playing)
{
    if (!s || !seed || !isfinite(dt) || dt <= 0) return THUNDER_NONE;
    s->elapsed += dt;
    if (loading || !isfinite(rain) || rain <= .25f || s->elapsed <= s->delay)
        return THUNDER_NONE;
    if (s->count) {
        if (++s->count > 32) s->count = 0;
        return THUNDER_NONE;
    }
    s->elapsed = 0;
    if (playing) return THUNDER_NONE;
    s->delay = 25 + sfx_game_random(seed, 20);
    s->count = 1;
    return rain < .5f ? THUNDER_LIGHT : THUNDER_HEAVY;
}
#endif
