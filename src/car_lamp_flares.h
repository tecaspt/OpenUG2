#ifndef CAR_LAMP_FLARES_H
#define CAR_LAMP_FLARES_H
/* Driving-scene car lamp flares: the retail builder (0x490920, mode 0) fed by
 * the per-car gains of the selector at 0x615704 (CAR-LIGHT-FLARES.md).
 * Layer records match the showroom (0x7f3a30/0x7f3a5c/0x7f3a88). */
#include "lamp_flare_math.h"
#include <math.h>

typedef struct {
    unsigned texture;                 /* TPK key, resolved through 0x7f39cc */
    float size_min, size_max;
    float rgb[3], alpha, facing_power, eye_offset, depth_min, depth_max;
} CarLampLayer;

static const CarLampLayer car_lamp_layer[3] = {
    {0x8868656fu, 0, 64, {100,120,170}, 80, 2.8f, .8f, .01f, .048f},
    {0x88d8e8a2u, 28, 28, {100,120,140}, 20, 3.0f, .8f, .01f, .015f},
    {0x3394fe62u, 20, 30, {128,25,25}, 120, .45f, .2f, .01f, .03f},
};

/* Retail gives the front layers the bulb part's colour, not scaled by the
 * intensity (render data +0x380). Stock bulb: 100,95,75. */
static const unsigned char car_lamp_stock_bulb[3] = {100, 95, 75};

/* One layer quad for a lamp at world position `pos` whose emitting axis is
 * `axis` (unit), seen from `eye` with view right/down vectors and the depth
 * scale of 0x5c809d (256 / tan(half nominal FOV)). Returns 0 when the layer
 * is not drawn. Outputs the quad corner origin, its two edge vectors, RGB
 * (0..1) and alpha (0..1). `ndc_depth` is the lamp's [0,1] window depth and
 * `width` the render width; they set the roll of 0x49129d-0x4912d9. */
typedef struct { float origin[3], edge_u[3], edge_v[3], rgb[3], alpha; } CarLampQuad;

static inline void car_lamp_bulb(CarLampQuad *q, const unsigned char rgb[3]) {
    for (int c = 0; c < 3; c++) q->rgb[c] = rgb[c] / 255.0f;
}

static inline int car_lamp_layer_quad_mode(const CarLampLayer *L, float gain,
                                      const float pos[3], const float axis[3],
                                      const float eye[3], const float right[3],
                                      const float down[3], float view_depth,
                                      float ndc_depth, int width, float flare_depth,
                                      int mode, CarLampQuad *q) {
    float te[3] = {eye[0]-pos[0], eye[1]-pos[1], eye[2]-pos[2]};
    float d2 = te[0]*te[0] + te[1]*te[1] + te[2]*te[2];
    if (d2 <= 0 || d2 >= (mode == 1 ? 4000.0f : 40000.0f) || view_depth <= 0 || gain <= 0) return 0;
    float d = sqrtf(d2);
    for (int a = 0; a < 3; a++) te[a] /= d;
    float facing = te[0]*axis[0] + te[1]*axis[1] + te[2]*axis[2];
    if (facing <= 0) return 0;
    /* 0x49129d-0x4912c2: pow(facing, power) * gain, clamped to 1.0 at 0x82d528;
       the clamped value drives size, RGB and alpha alike. */
    float intensity = powf(fminf(facing, 1.0f), L->facing_power) * gain;
    if (intensity > 1.0f) intensity = 1.0f;
    float fade = mode == 1 ? lamp_flare_mode1_fade(d2) : lamp_flare_mode0_fade(d2);
    float half = lamp_flare_half_size(L->size_min, L->size_max, intensity,
                                      view_depth, flare_depth, L->depth_min, L->depth_max);
    float angle = mode == 1 ? 0.0f : 240.0f * ndc_depth / (float)width * (3.14159265358979323846f / 180.0f);
    float cs = cosf(angle), sn = sinf(angle);
    for (int a = 0; a < 3; a++) {
        q->edge_u[a] = 2*half*(cs*right[a] + sn*down[a]);
        q->edge_v[a] = 2*half*(-sn*right[a] + cs*down[a]);
        q->origin[a] = pos[a] + L->eye_offset*te[a] - .5f*(q->edge_u[a] + q->edge_v[a]);
    }
    for (int c = 0; c < 3; c++) {
        q->rgb[c] = truncf(L->rgb[c] * intensity) / 255.0f;
    }
    q->alpha = lamp_flare_alpha(L->alpha, intensity, fade);
    return q->alpha > 0.0f;
}
/* Existing scene callers select mode 0; environment views can request mode 1. */
static inline int car_lamp_layer_quad(const CarLampLayer *L, float gain,
        const float pos[3], const float axis[3], const float eye[3],
        const float right[3], const float down[3], float view_depth,
        float ndc_depth, int width, float flare_depth, CarLampQuad *q) {
    return car_lamp_layer_quad_mode(L, gain, pos, axis, eye, right, down,
                                    view_depth, ndc_depth, width, flare_depth, 0, q);
}
/* View 4 only: 0x5cab15-0x5cacaa. No independent wetness test. */
static inline int car_lamp_mode2_pass(int view, int reflection_level,
                                     int view_enabled, int target_present, int flares_enabled) {
    return view == 4 && reflection_level > 0 && view_enabled && target_present && flares_enabled;
}

/* 0x490b4f-0x490c4a: box spanning source/reflected lamp, expanded by S. */
static inline int car_lamp_mode2_visible(const float pos[3], float ground,
                                        float view_factor, const float m[16]) {
    if (!isfinite(ground) || ground == 999.0f || ground == 9999.0f) return 0;
    float scale = 1.2f + 8.8f*view_factor;
    float reflected = 2*ground-pos[2];
    float lo[3] = {pos[0]-scale, pos[1]-scale, fminf(pos[2], reflected)-scale};
    float hi[3] = {pos[0]+scale, pos[1]+scale, fmaxf(pos[2], reflected)+scale};
    for (int a=0; a<3; a++) for (int sign=-1; sign<=1; sign+=2) {
        float best = m[15]+sign*m[12+a];
        for (int k=0; k<3; k++) {
            float plane = m[4*k+3]+sign*m[4*k+a];
            best += plane*(plane >= 0 ? hi[k] : lo[k]);
        }
        if (best < 0) return 0;
    }
    return 1;
}

/* Mode 2: reflect position and emitting direction (0x490b6b-0x490cb1).
 * The quad stays centred at the reflected lamp plus eye offset (0x49130a,
 * 0x491641-0x4917fc); neither end is anchored at the source lamp.
 * view_factor is the per-view value at +0x509c. */
static inline int car_lamp_mode2_quad(const CarLampLayer *L, float gain,
        const float pos[3], const float axis[3], const float eye[3],
        const float right[3], const float down[3], float view_depth,
        float flare_depth, float ground, float view_factor, CarLampQuad *q) {
    if (!isfinite(ground) || ground == 999.0f || ground == 9999.0f) return 0;
    float reflected[3] = {pos[0], pos[1], 2*ground-pos[2]};
    float te[3] = {eye[0]-reflected[0], eye[1]-reflected[1], eye[2]-reflected[2]};
    float d2 = te[0]*te[0]+te[1]*te[1]+te[2]*te[2];
    if (d2 <= 0 || d2 >= 40000 || view_depth <= 0 || gain <= 0) return 0;
    float d = sqrtf(d2);
    for (int k=0; k<3; k++) te[k] /= d;
    float facing = te[0]*axis[0]+te[1]*axis[1]-te[2]*axis[2];
    if (facing <= 0) return 0;
    float intensity = fminf(powf(fminf(facing, 1.0f), L->facing_power)*gain, 1.0f);
    if (L->size_min+(L->size_max-L->size_min)*intensity <= 0) return 0;
    float half = lamp_flare_half_size(L->size_min, L->size_max, intensity,
                                      view_depth, flare_depth, L->depth_min, L->depth_max);
    float scale = 1.2f + (10.0f-1.2f)*view_factor;
    /* 0x4915a0-0x4915e2 compares source Z minus reflected Z with 4:
       below 4 uses S/2; equality and above use S. */
    if (pos[2]-reflected[2] < 4.0f) scale *= 0.5f;
    for (int k=0; k<3; k++) {
        q->edge_u[k] = 2*half*right[k];
        q->edge_v[k] = 2*half*scale*down[k];
        q->origin[k] = reflected[k]+L->eye_offset*te[k]-.5f*(q->edge_u[k]+q->edge_v[k]);
        q->rgb[k] = truncf(L->rgb[k]*intensity)/255.0f;
    }
    q->alpha = 1.0f;
    return 1;
}

#endif
