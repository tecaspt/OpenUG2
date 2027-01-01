/* Opponent tyre body-angle and surface selection rules. */
#ifndef OPENUG2_RIVAL_TYRE_H
#define OPENUG2_RIVAL_TYRE_H
#include "mix_levels.h"

/* Suspension order in the host is front left, front right, rear left, rear right. */
typedef struct RivalTyrePose {
    float speed, forward, angle;
    unsigned contact_mask;
    int ground[4];
    const struct RivalSkidInput *wheels;
} RivalTyrePose;
typedef struct { int started, id[2]; } RivalSurface;

/* Quantized body heading minus direction of travel, wrapped to a half turn. */
static inline float rival_tyre_angle(float head, unsigned bearing) {
    if (!isfinite(head)) return 0;
    float turn = 6.28318530718f;
    int body = (int)lroundf(remainderf(head,turn) * (65536.f/turn));
    int delta = (int)(((unsigned)body - bearing) & 65535u);
    if (delta > 32768) delta -= 65536;
    return delta * (turn/65536.f);
}
static inline int rival_tyre_body_peak(float forward_mps, float angle_rad, int drift, int heavy) {
    if (!isfinite(forward_mps) || forward_mps < 1 || !isfinite(angle_rad)) return 0;
    if (drift) {
        TyreNoise n;
        tyre_drift_body(&n,forward_mps,angle_rad,heavy);
        return (int)(1024 * n.control[angle_rad > 0][1]);
    }
    const TyreTune *t = tyre_tune(tyre_tune_pick(0,heavy != 0));
    float ramp = tyre_unit((fabsf(angle_rad)-t->angle)/(t->angle_full-t->angle));
    return (int)(1024 * (1-t->corner) * ramp);
}
static inline float rival_tyre_body(float forward_mps, float angle_rad, int drift, int heavy) {
    int full = rival_tyre_body_peak(forward_mps,angle_rad,drift,heavy);
    int half = full / 2;
    return ((full+half)/2) / 1024.f;
}
static inline int rival_tyre_material(int a, int b, int olda, int oldb) {
    if (a != b && (olda == b || (olda == a && oldb != a))) return b;
    return a;
}
/* A side changes material only when both of its wheels agree, including in the air. */
static inline int rival_tyre_surface(RivalSurface *s, const int ground[4]) {
    if (!s->started) { s->id[0] = s->id[1] = -1; s->started = 1; }
    int olda = s->id[0], oldb = s->id[1];
    for (int i=0;i<2;i++) if (ground[i]==ground[i+2]) s->id[i]=ground[i];
    return rival_tyre_material(s->id[0],s->id[1],olda,oldb);
}
static inline int rival_tyre_loose(int a) { return a == 8 || a == 9; }
static inline float rival_tyre_ground_gain(int contact_a, int selected) {
    if (!contact_a) return 0;
    /* 0x460af9. Express the reduced Q15 input relative to ordinary ground. */
    return selected == 14 || selected == 15 || selected == 22 ? 11579.f / 32767.f : 1.f;
}
#endif
