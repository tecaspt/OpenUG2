/* Career free-roam tip locators and their one-time message/reward. */
#ifndef OPENUG2_WORLD_TIPS_H
#define OPENUG2_WORLD_TIPS_H
#include "career.h"
#include <math.h>
#include <stdint.h>
#include <limits.h>

/* The locator's hash matches +0x08 of a trigger-15 tip message. */
static inline int world_tip_sms(const CareerData *cd, uint32_t hash) {
    if (!cd || !hash) return -1;
    for (int i = 0; i < cd->nsms; i++)
        if (cd->sms[i].kind == CD_SMS_TIP && cd->sms[i].trigger == 15 && cd->sms[i].arg == hash)
            return i;
    return -1;
}
static inline int world_tip_received(const CareerState *s, uint32_t hash) {
    if (!s || !hash) return 0;
    for (int i = 0; i < s->nsms; i++) if (s->sms[i].hash == hash) return 1;
    return 0;
}
static inline int world_tip_contains(const CdZone *z, float x, float y) {
    if (!z || !isfinite(x) || !isfinite(y)) return 0;
    int inside = 0;
    for (int a = 0, b = 3; a < 4; b = a++) {
        float xa = z->poly[a][0], ya = z->poly[a][1];
        float xb = z->poly[b][0], yb = z->poly[b][1];
        if (!isfinite(xa) || !isfinite(ya) || !isfinite(xb) || !isfinite(yb)) return 0;
        if ((ya > y) != (yb > y) && x < (xb-xa)*(y-ya)/(yb-ya)+xa) inside = !inside;
    }
    return inside;
}
/* Returns the nearest unreceived locator strictly within 200 m in XY. */
static inline int world_tip_nearest(const CareerData *cd, const CareerState *s, const float car[3]) {
    if (!cd || !s || !car || !isfinite(car[0]) || !isfinite(car[1])) return -1;
    float best = 200.0f * 200.0f;
    int found = -1;
    for (int i = 0; i < cd->nzone; i++) {
        const CdZone *z = &cd->zone[i];
        int m = world_tip_sms(cd, z->hash);
        if (m < 0 || world_tip_received(s, cd->sms[m].name_hash)) continue;
        float dx = z->cx - car[0], dy = z->cy - car[1], d = dx*dx + dy*dy;
        if (d < best) { best = d; found = i; }
    }
    return found;
}
/* Caller gates career free roam/no race and persists state. Returns new SMS index, or -1. */
static inline int world_tip_collect(const CareerData *cd, CareerState *s, float x, float y) {
    if (!cd || !s || !isfinite(x) || !isfinite(y)) return -1;
    for (int i = 0; i < cd->nzone; i++) {
        const CdZone *z = &cd->zone[i];
        int m = world_tip_sms(cd, z->hash);
        if (m < 0 || world_tip_received(s, cd->sms[m].name_hash) || !world_tip_contains(z, x, y)) continue;
        const uint8_t *r = cd->sms[m].raw + 12;
        uint32_t u = (uint32_t)r[0] | (uint32_t)r[1]<<8 | (uint32_t)r[2]<<16 | (uint32_t)r[3]<<24;
        int64_t reward = (u & 0x80000000u) ? (int64_t)u - 0x100000000LL : (int64_t)u;
        if ((reward > 0 && s->bank > INT64_MAX - reward) ||
            (reward < 0 && s->bank < INT64_MIN - reward)) return -1;
        if (!cr_sms_receive(s, cd->sms[m].name_hash, 0)) return -1;
        s->bank += reward;
        return m;
    }
    return -1;
}
#endif
