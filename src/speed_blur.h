/* speed_blur.h -- retail's speed motion blur (0x5cc460, only call 0x5cb31f):
 * two 4-tap passes about the screen centre, along the camera's velocity,
 * blended over the world before the cars and the HUD are drawn. */
#ifndef SPEED_BLUR_H
#define SPEED_BLUR_H

#include "rhi.h"
#include <math.h>

/* Speeds are in m/s. */
#define SPEED_BLUR_START  25.0f
#define SPEED_BLUR_CAP    0.65f
#define SPEED_BLUR_CUT_M  30.0f   /* a longer eye step in one frame is a cut */

typedef struct SpeedBlurMotion {
    float eye[3], vel[3];
    float nitrous;               /* 0x870900 */
    int have_eye;
} SpeedBlurMotion;

/* The camera velocity. `reset` marks a spawn or load; dt == 0 (paused) keeps
 * the last velocity. */
static inline void speed_blur_track(SpeedBlurMotion *m, const float eye[3], float dt, int reset) {
    float d[3];
    for (int c = 0; c < 3; c++) d[c] = eye[c] - m->eye[c];
    if (reset || !m->have_eye || d[0]*d[0] + d[1]*d[1] + d[2]*d[2] > SPEED_BLUR_CUT_M*SPEED_BLUR_CUT_M) {
        for (int c = 0; c < 3; c++) m->vel[c] = 0;
        if (reset) m->nitrous = 0;
    } else if (dt > 0) {
        for (int c = 0; c < 3; c++) m->vel[c] = d[c] / dt;
    }
    for (int c = 0; c < 3; c++) m->eye[c] = eye[c];
    m->have_eye = 1;
}

/* One rendered frame of the nitrous term; `on` while the bottle burns, the car
 * moves forwards and it is not purging. */
static inline float speed_blur_nitrous(float n, int on) {
    return on ? fminf(1.0f, n + 0.2f) : fmaxf(0.0f, n - 0.1f);
}

/* Purging (0x5ecdb0): burning without throttle or below 5 mph. */
static inline int speed_blur_purging(int burning, float throttle, float speed_ms) {
    return burning && (fabsf(throttle) <= 0.001f || speed_ms < 2.2352f);
}

/* The blend byte; 0 means the blur is skipped. */
static inline int speed_blur_byte(float speed_ms, float nitrous) {
    float a = fminf(fmaxf((speed_ms - SPEED_BLUR_START) / 100.0f, 0.0f), 1.0f) + 1.1f*nitrous;
    a = fminf(a, SPEED_BLUR_CAP);
    return a < 1.0f/255.0f ? 0 : (int)(255.0f*a);
}

/* The first pass's tap scale; the second uses four times it. */
static inline float speed_blur_k(float speed_ms, float nitrous) {
    float a = fminf(fmaxf((speed_ms - SPEED_BLUR_START) / 100.0f, 0.0f), 1.0f) + 1.1f*nitrous;
    return fminf(a, SPEED_BLUR_CAP) * (1.0f + 0.5f*nitrous) * 0.0075f;
}

/* Offset of tap i from texture coordinate (u, v), v up:
 * i*k*(dir.z*(2*uv - 1) - dir.xy), dir = unit velocity (right, up, forward). */
static inline void speed_blur_tap(const float dir[3], float k, int i,
                                  float u, float v, float out[2]) {
    out[0] = i*k*(dir[2]*(2.0f*u - 1.0f) - dir[0]);
    out[1] = i*k*(dir[2]*(2.0f*v - 1.0f) - dir[1]);
}

/* Zero-initialize. */
typedef struct SpeedBlur {
    RhiTexture tex[3];           /* scene copy, pass 1, pass 2 (half size only) */
    RhiShader shader;
    RhiPipeline tap, blend;
    RhiBuffer vertices;
    int width, height, half;     /* half: run the two passes at half size */
    int copy;                    /* always copy the scene, as without a scene target */
} SpeedBlur;

/* Blurs the width x height main target in place, between scene draws. `view`
 * is the column-major view matrix. Returns 1 when it drew. */
int speed_blur_draw(SpeedBlur *, int width, int height, RhiBackend,
                    const SpeedBlurMotion *, const float view[16]);
/* The origin applies to direct main-target copies and composites. A selected
 * scene target already contains only this view and uses its local origin. */
int speed_blur_draw_view(SpeedBlur *, int x, int y, int width, int height, RhiBackend,
                         const SpeedBlurMotion *, const float view[16]);
void speed_blur_destroy(SpeedBlur *);
#endif
