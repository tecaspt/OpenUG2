/* Tyre sound: the layers the original mixes for each side of a car (CARSFX_Skids: set-up 0x4608d0, inputs
 * 0x460a70, levels 0x460c70). Three controls come in: wheelspin, a tyre near its limit, and side drag.
 * The mixing rules are in the control part of the bank itself (SOUND/SKIDS); this file says which of the
 * bank's curves does what, and every curve is read from the player's own file. Fixed shares are round values.
 * docs/parity/TYRE-SOUND.md. */
#ifndef OPENUG2_TYRE_SOUND_H
#define OPENUG2_TYRE_SOUND_H
#include "traffic_sound.h"

enum { TYS_SPIN, TYS_LIMIT, TYS_SIDE, TYS_CONTROLS };
enum { TYS_ROAD, TYS_ROAD_HEAVY, TYS_DRIFT, TYS_DRIFT_HEAVY, TYS_BANKS };
enum { TYS_ANY, TYS_HARD, TYS_LOOSE };
#define TYS_LAYERS 7
#define TYS_SAMPLES 5
#define TYS_CURVES 38
#define TYS_NONE (-1)

typedef struct { float spin, limit, side; } TyreControls;      /* one side of the car, 0..1 */

typedef struct {
    int8_t sample, input, ground;     /* recording; control; on which ground it is heard */
    int8_t gain;                      /* curve: control to loudness */
    int8_t shape;                     /* curve: limit control to a further factor (ducking or stage), or none */
    int8_t cross;                     /* +1 the quiet limit recording, -1 the loud one that takes over, 0 neither */
    int8_t launch;                    /* follows the speed curve that keeps a standing car quiet */
    int8_t steady_gain, steady_pitch; /* 1 = without the slow random wander */
    int8_t pitch;                     /* curve: control to pitch, or none = as recorded */
    int8_t late;                      /* the second side starts later */
    float share, wave;                /* fixed factor; depth of the slow wave in the drift banks */
    float offset, scale, add;         /* pitch = (1 + offset + wander) * curve * scale + add */
    float fade, shape_time;           /* seconds */
} TysLayer;
typedef struct {
    int8_t refs, wander_pitch, wander_gain, side_speed, limit_speed, launch, quiet, cross;
    float wander_time, spin_time, limit_time;
    TysLayer layer[TYS_LAYERS];
} TysRecipe;

/* The numbers after the names are positions in the bank's own list of curves. */
static const TysRecipe tys_recipe[TYS_BANKS] = {
    [TYS_ROAD] = {38, 13, 14, 1, TYS_NONE, 4, 9, 10, .25f, .18f, .18f, {
        {.sample=0, .input=TYS_SPIN,  .ground=TYS_HARD,  .gain=21, .shape=19, .pitch=TYS_NONE, .late=1, .share=1, .scale=1, .fade=.1f},
        {.sample=4, .input=TYS_SPIN,  .ground=TYS_LOOSE, .gain=21, .shape=19, .pitch=20, .late=1, .share=1, .scale=1, .add=.17f, .fade=.1f},
        {.sample=1, .input=TYS_SIDE,  .ground=TYS_HARD,  .gain=3,  .shape=TYS_NONE, .pitch=2, .late=1, .share=1, .scale=1, .fade=.1f},
        {.sample=4, .input=TYS_SIDE,  .ground=TYS_LOOSE, .gain=3,  .shape=TYS_NONE, .pitch=2, .late=1, .share=.8f, .scale=1, .fade=.1f},
        {.sample=2, .input=TYS_LIMIT, .ground=TYS_ANY,   .gain=5,  .shape=TYS_NONE, .cross=1, .launch=1, .steady_pitch=1, .pitch=6, .share=.8f, .scale=1, .fade=.05f},
        {.sample=3, .input=TYS_LIMIT, .ground=TYS_HARD,  .gain=7,  .shape=TYS_NONE, .cross=-1, .launch=1, .steady_gain=1, .pitch=8, .share=1, .scale=1, .add=-.22f, .fade=.05f},
        {.sample=4, .input=TYS_LIMIT, .ground=TYS_LOOSE, .gain=7,  .shape=TYS_NONE, .cross=-1, .launch=1, .steady_gain=1, .pitch=8, .share=1, .scale=1, .add=-.22f, .fade=.05f}}},
    [TYS_ROAD_HEAVY] = {36, 0, 1, 5, 11, 4, 12, 13, .6f, .2f, .24f, {
        {.sample=0, .input=TYS_SPIN,  .ground=TYS_HARD,  .gain=2,  .shape=18, .pitch=3, .late=1, .share=.9f, .offset=.07f, .scale=1, .fade=.1f},
        {.sample=4, .input=TYS_SPIN,  .ground=TYS_LOOSE, .gain=2,  .shape=18, .pitch=3, .late=1, .share=.9f, .offset=.07f, .scale=1, .add=.17f, .fade=.1f},
        {.sample=1, .input=TYS_SIDE,  .ground=TYS_HARD,  .gain=7,  .shape=TYS_NONE, .pitch=6, .late=1, .share=1, .scale=1, .fade=.1f},
        {.sample=4, .input=TYS_SIDE,  .ground=TYS_LOOSE, .gain=7,  .shape=TYS_NONE, .pitch=6, .late=1, .share=1, .scale=1, .fade=.1f},
        {.sample=2, .input=TYS_LIMIT, .ground=TYS_ANY,   .gain=14, .shape=TYS_NONE, .cross=1, .launch=1, .steady_pitch=1, .pitch=28, .share=.8f, .scale=1, .add=.04f, .fade=.05f},
        {.sample=3, .input=TYS_LIMIT, .ground=TYS_HARD,  .gain=14, .shape=TYS_NONE, .cross=-1, .launch=1, .steady_gain=1, .pitch=28, .share=1, .scale=1, .fade=.05f},
        {.sample=4, .input=TYS_LIMIT, .ground=TYS_LOOSE, .gain=14, .shape=TYS_NONE, .cross=-1, .launch=1, .steady_gain=1, .pitch=28, .share=1, .scale=1, .fade=.05f}}},
    [TYS_DRIFT] = {31, 0, 1, 5, 11, 4, TYS_NONE, TYS_NONE, .9f, .28f, .09f, {
        {.sample=0, .input=TYS_SPIN,  .gain=3,  .shape=16, .pitch=2, .late=1, .share=1, .offset=-.11f, .scale=1, .fade=.1f},
        {.sample=1, .input=TYS_SIDE,  .gain=7,  .shape=TYS_NONE, .pitch=6, .late=1, .share=.9f, .wave=.25f, .offset=-.3f, .scale=.95f, .fade=.1f},
        {.sample=2, .input=TYS_LIMIT, .gain=19, .shape=13, .launch=1, .pitch=12, .share=1, .scale=1, .fade=.1f, .shape_time=.12f},
        {.sample=3, .input=TYS_LIMIT, .gain=19, .shape=14, .launch=1, .pitch=12, .share=1, .scale=1, .fade=.1f, .shape_time=.09f},
        {.sample=4, .input=TYS_LIMIT, .gain=19, .shape=15, .launch=1, .steady_pitch=1, .pitch=12, .share=.75f, .scale=1.3f, .fade=.1f, .shape_time=.12f}}},
    [TYS_DRIFT_HEAVY] = {30, 0, 1, 8, TYS_NONE, 15, TYS_NONE, TYS_NONE, 1, .12f, .18f, {
        {.sample=0, .input=TYS_SPIN,  .gain=11, .shape=7, .pitch=12, .late=1, .share=.8f, .scale=1.45f, .fade=.1f},
        {.sample=1, .input=TYS_SIDE,  .gain=10, .shape=TYS_NONE, .pitch=9, .late=1, .share=.75f, .wave=.25f, .scale=1, .fade=.1f},
        {.sample=2, .input=TYS_LIMIT, .gain=2,  .shape=4, .launch=1, .pitch=3, .share=1, .scale=1.15f, .fade=.08f, .shape_time=.25f},
        {.sample=3, .input=TYS_LIMIT, .gain=2,  .shape=5, .launch=1, .pitch=3, .share=.8f, .scale=1, .fade=.08f, .shape_time=.12f},
        {.sample=4, .input=TYS_LIMIT, .gain=2,  .shape=6, .launch=1, .steady_pitch=1, .pitch=3, .share=1, .scale=1, .fade=.08f, .shape_time=.12f}}},
};
static const char *const tys_file[TYS_BANKS] = {
    "SOUND/SKIDS/SKID_PAV_MB.abk", "SOUND/SKIDS/SKID_PAV2_MB.abk",
    "SOUND/SKIDS/SKIDS_DRIFT_MB.abk", "SOUND/SKIDS/SKIDS_DRIFT2_MB.abk"};
/* 0x465b90: the second bank of each pair belongs to sound class 2 (off-roaders and big V8s), the drift pair to drift events. */
static inline int tys_select(int sound_class, int drift) { return (sound_class == 2) + 2 * !!drift; }

typedef struct { int loaded; const TysRecipe *r; TrsCurve curve[TYS_CURVES]; } TysBank;

static inline int tys_parse(const unsigned char *d, size_t n, int which, TysBank *out) {
    *out = (TysBank){0};
    if (!d || which < 0 || which >= TYS_BANKS || n < 0x40 || memcmp(d, "ABKC", 4)) return 0;
    const TysRecipe *r = &tys_recipe[which];
    size_t list = ops_u32(d + 0x34);
    if (list > n || n - list < 4 + 4 * (size_t)r->refs || ops_u32(d + list) != (uint32_t)r->refs) return 0;
    uint8_t need[TYS_CURVES] = {0};
    const int8_t own[] = {r->wander_pitch, r->wander_gain, r->side_speed, r->limit_speed, r->launch, r->quiet, r->cross};
    for (size_t i = 0; i < sizeof own; i++) if (own[i] >= 0) need[own[i]] = 1;
    for (int k = 0; k < TYS_LAYERS; k++) {
        const TysLayer *l = &r->layer[k];
        if (!(l->share > 0)) continue;
        need[l->gain] = 1;
        if (l->shape >= 0) need[l->shape] = 1;
        if (l->pitch >= 0) need[l->pitch] = 1;
    }
    for (int i = 0; i < r->refs; i++) {
        if (!need[i]) continue;
        size_t slot = ops_u32(d + list + 4 + 4 * (size_t)i);
        if (slot > n || n - slot < 4 || !trs_curve_parse(d, n, ops_u32(d + slot), &out->curve[i])) return 0;
    }
    if (out->curve[r->wander_pitch].count != 8 || out->curve[r->wander_gain].count != 8) return 0;
    out->r = r; out->loaded = 1;
    return 1;
}

/* 0x720f32: a straight ramp that reaches a new target after a fixed time. */
typedef struct { float now, to, rate; } TysRamp;
/* One side of one car. */
typedef struct {
    TysRamp control[TYS_CONTROLS], shape[TYS_LAYERS], wander_pitch, wander_gain;
    float fade[TYS_LAYERS], held[TYS_LAYERS], wander_clock, wave;
    uint32_t seed; uint8_t deck[8], dealt, started;
} TysSide;
typedef struct { int on; float gain, pitch; } TysOut;          /* gain 0..1 before the mix map */

static inline float tys_unit(float v) { return v > 0 ? fminf(1, v) : 0; }     /* NaN -> 0 */
static inline float tys_ramp(TysRamp *r, float to, float dt, float time) {
    if (to != r->to) { r->to = to; r->rate = time > 0 ? (to - r->now) / time : 0; }
    float left = to - r->now, step = r->rate * dt;
    return r->now = !(time > 0) || fabsf(step) >= fabsf(left) || step * left <= 0 ? to : r->now + step;
}
static inline float tys_gain(const TrsCurve *c, float x) { return tys_unit(trs_curve(c, x) / 32767); }
/* 0x72025f: eight steps in shuffled order, none twice before all were used. */
static inline int tys_deal(TysSide *s) {
    if (!s->dealt) for (int i = 0; i < 8; i++) s->deck[i] = (uint8_t)i;
    s->seed = s->seed * 1664525u + 1013904223u;
    int i = s->dealt + (int)((s->seed >> 16) % (uint32_t)(8 - s->dealt)), card = s->deck[i];
    s->deck[i] = s->deck[s->dealt]; s->deck[s->dealt] = (uint8_t)card;
    s->dealt = (uint8_t)((s->dealt + 1) & 7);
    return card;
}
/* second: this is the other side of the car, whose loops start a tenth of a second later. */
static inline void tys_step(const TysBank *b, TysSide *s, const TyreControls *in, float mps, int loose, int second,
                            float dt, TysOut out[TYS_LAYERS]) {
    memset(out, 0, TYS_LAYERS * sizeof *out);
    if (!b->loaded || !(dt > 0)) return;
    const TysRecipe *r = b->r;
    float mph = isfinite(mps) ? fminf(1000, fabsf(mps) * 2.237f) : 0;
    float spin = tys_unit(in->spin) * 1024, side = tys_unit(in->side) * 1023;
    side *= tys_unit(trs_curve(&b->curve[r->side_speed], mph) / 1023);
    if (!s->started) { s->started = 1; s->seed ^= second ? 0x9e3779b9u : 0x7f4a7c15u; s->wander_clock = r->wander_time; }
    tys_ramp(&s->control[TYS_SPIN], spin, dt, r->spin_time);
    tys_ramp(&s->control[TYS_LIMIT], tys_unit(in->limit) * 1024, dt, r->limit_time);
    tys_ramp(&s->control[TYS_SIDE], side, dt, .18f);
    s->wander_clock += dt;
    if (s->wander_clock >= r->wander_time) { s->wander_clock = fmodf(s->wander_clock, r->wander_time); tys_deal(s); }
    int card = s->deck[(s->dealt + 7) & 7];
    tys_ramp(&s->wander_pitch, b->curve[r->wander_pitch].value[card] / 4096, dt, .9f);
    tys_ramp(&s->wander_gain, b->curve[r->wander_gain].value[card] / 32767, dt, .9f);
    s->wave = fmodf(s->wave + dt / .6f, 1);      /* [inferred] the original's period moves between .45 and .75 s */
    float control[TYS_CONTROLS]; for (int i = 0; i < TYS_CONTROLS; i++) control[i] = s->control[i].now;
    if (r->limit_speed >= 0) control[TYS_LIMIT] *= tys_unit(trs_curve(&b->curve[r->limit_speed], mph) / 1024);
    float launch = tys_gain(&b->curve[r->launch], fminf(289, mph + spin / 5));
    float low = r->cross >= 0 ? tys_gain(&b->curve[r->cross], trs_curve(&b->curve[r->quiet], control[TYS_LIMIT])) : 1;
    for (int k = 0; k < TYS_LAYERS; k++) {
        const TysLayer *l = &r->layer[k];
        if (!(l->share > 0) || (l->ground == TYS_HARD && loose) || (l->ground == TYS_LOOSE && !loose)) {
            s->fade[k] = s->held[k] = 0;
            continue;
        }
        float x = control[l->input], v = x > 1 ? tys_gain(&b->curve[l->gain], x) : 0;
        if (l->shape >= 0) {
            tys_ramp(&s->shape[k], tys_gain(&b->curve[l->shape], control[TYS_LIMIT]), dt, l->shape_time);
            v *= s->shape[k].now;
        }
        if (l->cross) v *= l->cross > 0 ? low : 1 - low;
        if (l->launch) v *= launch;
        if (!l->steady_gain) v *= tys_unit(1 + s->wander_gain.now);
        v *= l->wave > 0 ? tys_unit(l->share - l->wave * sinf(s->wave * 6.2831853f)) : l->share;
        s->held[k] = v > .0005f ? s->held[k] + dt : 0;
        s->fade[k] = v > .0005f ? fminf(1, s->fade[k] + dt / l->fade) : 0;
        if (!(s->held[k] > 0) || (second && l->late && s->held[k] < .107f)) continue;
        float pitch = 1;
        if (l->pitch >= 0)
            pitch = (1 + l->offset + (l->steady_pitch ? 0 : s->wander_pitch.now)) * trs_curve(&b->curve[l->pitch], x) / 4096 * l->scale + l->add;
        out[k] = (TysOut){1, v * s->fade[k], fmaxf(.25f, pitch)};
    }
}
#endif
