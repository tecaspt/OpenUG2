/* What a driven car remembers of its last bump. Retail stamps the clock on it whenever it touches
 * another vehicle (0x5b5246-0x5b52a9; walls do not count, 0x592ed0) and every touch restamps it.
 * - Steering limit, first second, pad and keyboard only (0x405e8e-0x405f36): a share of the normal
 *   limit that recovers with time. The cut is full from 70% of top speed and nothing at rest.
 * - Rear grip bonus in a slide (0x5ec790, used at 0x5a506e): the player's second bonus term exists
 *   only for this event.
 * Both time curves are read from the user's own speed2.exe (0x7e9f58, 0x802570). Where the disc
 * keeps that section protected, simple shapes of this project's own stand in. */
#ifndef OPENUG2_CONTACT_MEMORY_H
#define OPENUG2_CONTACT_MEMORY_H
#include "pe_image.h"

#define CM_STEER_S 1.0f     /* 0x783af8 */
#define CM_GRIP_S 4.0f      /* 0x7a5650; the curve is spent before it */
#define CM_SPEED_SHARE 0.7f /* 0x7844d8 */
enum { CM_STEER, CM_GRIP, CM_CURVES, CM_KNOTS = 4 };
typedef struct { int loaded; float curve[CM_CURVES][CM_KNOTS][2]; } ContactCurves;

/* Accepts the curves only when they read as sane: times from 0 upwards, shares within 0..1. */
static inline int cm_parse(const unsigned char *exe, size_t n, ContactCurves *out) {
    static const uint32_t at[CM_CURVES] = {0x7e9f58, 0x802570};
    ContactCurves c = {.loaded = 1};
    for (int k = 0; k < CM_CURVES; k++) {
        const unsigned char *p = pe_at(exe, n, at[k], CM_KNOTS * 8);
        if (!p) return 0;
        for (int i = 0; i < CM_KNOTS; i++) {
            float t = pe_f32(p + i * 8), v = pe_f32(p + i * 8 + 4);
            if (!(v >= 0 && v <= 1) || !(t <= CM_GRIP_S) ||
                !(i ? t > c.curve[k][i-1][0] : t == 0)) return 0;
            c.curve[k][i][0] = t; c.curve[k][i][1] = v;
        }
    }
    *out = c;
    return 1;
}
/* 0x576790: straight lines between the knots, flat outside them. */
static inline float cm_sample(float knot[CM_KNOTS][2], float t) {
    if (t <= knot[0][0]) return knot[0][1];
    for (int i = 1; i < CM_KNOTS; i++)
        if (t < knot[i][0])
            return knot[i-1][1] + (knot[i][1] - knot[i-1][1]) * (t - knot[i-1][0]) / (knot[i][0] - knot[i-1][0]);
    return knot[CM_KNOTS-1][1];
}
/* Share of the steering limit left `age` seconds after a touch; age <= 0 means none is remembered. */
static inline float cm_steer_share(ContactCurves *c, float age, float forward, float top_speed) {
    if (!(age > 0) || !(age < CM_STEER_S) || !(top_speed > 0)) return 1;
    float share = c && c->loaded ? cm_sample(c->curve[CM_STEER], age) : age < 0.75f ? 0.25f + age : 1;
    float fast = forward / (CM_SPEED_SHARE * top_speed);
    if (fast > 1) fast = 1;
    return share + (1 - fast) * (1 - share);
}
static inline float cm_grip_event(ContactCurves *c, float age) {
    if (!(age > 0) || !(age < CM_GRIP_S)) return 0;
    if (c && c->loaded) return cm_sample(c->curve[CM_GRIP], age);
    if (age < 0.5f) return age * (4 - 4 * age);
    return age < 1 ? 1 : age < 2 ? 2 - age : 0;
}
#endif
