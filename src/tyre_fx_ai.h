/* Bounded smoke state for simulated cars without per-wheel physics. */
#ifndef OPENUG2_TYRE_FX_AI_H
#define OPENUG2_TYRE_FX_AI_H
#include "tyre_fx.h"

enum { TYRE_AI_SLOTS = 6 };
typedef struct { int owner; unsigned generation; TyreFxCar car; } TyreAiSlot;
typedef struct { TyreAiSlot slot[TYRE_AI_SLOTS]; } TyreAiPool;

static inline void tyre_ai_reset(TyreAiPool *pool) { memset(pool, 0, sizeof *pool); }
static inline void tyre_ai_release(TyreAiPool *pool, int slot) {
    memset(&pool->slot[slot], 0, sizeof pool->slot[slot]);
}
static inline int tyre_ai_slot(TyreAiPool *pool, int actor, unsigned generation) {
    int free_slot = -1;
    for (int i = 0; i < TYRE_AI_SLOTS; i++) {
        TyreAiSlot *s = &pool->slot[i];
        if (s->owner == actor + 1) {
            if (s->generation != generation) tyre_ai_release(pool, i);
            else return i;
        }
        if (!s->owner && free_slot < 0) free_slot = i;
    }
    if (free_slot >= 0) {
        pool->slot[free_slot].owner = actor + 1;
        pool->slot[free_slot].generation = generation;
    }
    return free_slot;
}
static inline int tyre_ai_near(const float pos[3], const float eye1[3], const float *eye2) {
    for (int i = 0; i < 2; i++) {
        const float *eye = i ? eye2 : eye1;
        if (!eye) continue;
        float x = pos[0]-eye[0], y = pos[1]-eye[1], z = pos[2]-eye[2];
        if (x*x+y*y+z*z < 150.0f*150.0f) return 1;
    }
    return 0;
}
/* The simulation exports body lateral speed but no wheel lock or spin. */
static inline void tyre_ai_motion(TyreFxWheel wheel[4], float vx, float vy, float heading) {
    float lateral = -vx*sinf(heading) + vy*cosf(heading);
    for (int i = 0; i < 4; i++) {
        wheel[i].slip = 0;
        wheel[i].lateral = lateral;
        wheel[i].gripping = 0;
    }
}
#endif
