/* Horizon fog: the coloured glow in the sky over far districts (docs/parity/HORIZON-FOG.md).
 * The lights are type 6 records of block 0x34250 in the track file. Pure; tools/horizon_glow_test.c drives it. */
#ifndef OPENUG2_HORIZON_GLOW_H
#define OPENUG2_HORIZON_GLOW_H
#include <math.h>
#include <stdint.h>
#include <string.h>

#define HORIZON_GLOWS 32
#define HORIZON_GRID 10
typedef struct { float rgb[3], pos[3], none, full; } HorizonGlow;   /* none/full: metres of no and of full strength */
typedef struct { float x, y, strength; const HorizonGlow *of; } HorizonSpot;

static inline int horizon_glow_load(const unsigned char *d, long len, HorizonGlow *out, int cap) {
    int n = 0;
    for (long o = 0; d && len - o >= 8;) {
        uint32_t tag, size; memcpy(&tag, d + o, 4); memcpy(&size, d + o + 4, 4);
        if ((uint64_t)size > (uint64_t)(len - o - 8)) break;
        long next = o + 8 + (long)size, r = (o + 23) & ~15L;
        if (tag == 0x34250u && next - r >= 16) {
            int32_t version, count; memcpy(&version, d + r + 8, 4); memcpy(&count, d + r + 12, 4);
            r += 16;
            for (int i = 0; version == 2 && i < count && next - r >= 100 && n < cap; i++, r += 100) {
                int32_t type; HorizonGlow g; int bad = 0;
                memcpy(&type, d + r + 8, 4);
                if (type != 6) continue;
                memcpy(g.rgb, d + r + 12, 12); memcpy(g.pos, d + r + 32, 12);
                memcpy(&g.full, d + r + 44, 4); memcpy(&g.none, d + r + 52, 4);
                for (int a = 0; a < 3; a++)
                    bad |= !(g.rgb[a] >= 0 && g.rgb[a] <= 255) || !(fabsf(g.pos[a]) < 60000.0f);
                if (bad || !(g.none >= 0) || !(g.full > g.none) || !(g.full < 60000.0f)) continue;
                out[n++] = g;
            }
        }
        o = next;
    }
    return n;
}

/* Samples are spaced by a whole number of picture pixels. The vertices
 * themselves still cover the entire view, including the last partial step. */
static inline int horizon_grid_sample(int pixels, int index) {
    return (pixels / (HORIZON_GRID - 1)) * index;
}

/* Original window depth, bottom row first. */
static inline float horizon_row_depth(int row) {
    return .9995f - .0001f * row;
}

/* The lights in front of the camera, projected into the current view. */
static inline int horizon_glow_spots(const HorizonGlow *g, int count, const float eye[3], const float look[3],
                                     const float mvp[16], int width, int height, HorizonSpot out[HORIZON_GLOWS]) {
    int n = 0;
    for (int i = 0; i < count && n < HORIZON_GLOWS; i++) {
        const float *p = g[i].pos, to[3] = {p[0]-eye[0], p[1]-eye[1], p[2]-eye[2]};
        float far = sqrtf(to[0]*to[0] + to[1]*to[1] + to[2]*to[2]);
        float w = mvp[3]*p[0] + mvp[7]*p[1] + mvp[11]*p[2] + mvp[15];
        if (!(to[0]*look[0] + to[1]*look[1] + to[2]*look[2] > 0) || !(w > 1e-3f)) continue;
        float s = far < g[i].none ? 0 : far < g[i].full ? (far - g[i].none) / (g[i].full - g[i].none) : 1;
        if (!(s > 0)) continue;
        out[n++] = (HorizonSpot){ ((mvp[0]*p[0] + mvp[4]*p[1] + mvp[8]*p[2] + mvp[12]) / w * .5f + .5f) * width,
                                  (.5f - (mvp[1]*p[0] + mvp[5]*p[1] + mvp[9]*p[2] + mvp[13]) / w * .5f) * height,
                                  s, &g[i] };
    }
    return n;
}

/* Colour and opacity (0..255) at x,y (y down). up: 0 at the bottom of the picture, 1 at the top. */
static inline void horizon_glow_at(const HorizonSpot *s, int n, float x, float y, float up, unsigned char out[4]) {
    float sum[3] = {0}, taken = 0, all = 0;
    for (int i = 0; i < n; i++) {
        float dx = fabsf(x - truncf(s[i].x)), dy = fabsf(y - truncf(s[i].y));
        float f = (128.0f - .45f * (dx > dy ? dx + floorf(dy*.25f) : dy + floorf(dx*.25f))) / 128.0f;
        if (!(f >= 0)) continue;
        f *= s[i].strength;
        if (taken < 1) for (int a = 0; a < 3; a++) sum[a] += s[i].of->rgb[a] * .5f * f * (1 - taken);
        taken += f;
    }
    for (int a = 0; a < 3; a++) { sum[a] = fminf(sum[a] * 1.8f * 1.8f, 255.0f); all += sum[a]; out[a] = (unsigned char)sum[a]; }
    int opacity = up < .4f ? 0 : (int)((up - .4f) * 425.0f);
    out[3] = (unsigned char)(opacity * fminf(all / 384.0f, 1.0f));
}
#endif
