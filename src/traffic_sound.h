/* Traffic engine sound rules (retail CARSFX_TrafficEngine: vtable 0x78b3a8, start 0x462080, update 0x462240).
 * A traffic car within 70 m of the player loops one of the two recordings of SOUND/IG_GLOBAL/TRAFFIC_MB.abk;
 * six cars can sound at once. The curves from road speed to loudness and pitch are in that bank's own
 * module, and the distance law and level are in SOUND/MIXMAPS/MAPOUTPUT.mxb, so all numbers come from the
 * user's files. */
#ifndef OPENUG2_TRAFFIC_SOUND_H
#define OPENUG2_TRAFFIC_SOUND_H
#include "opponent_sound.h"

#define TRS_VOICES 6            /* 0x48579f: engine objects of the traffic sound manager */
#define TRS_RANGE_M 70.0f       /* 0x78a414 */
#define TRS_LOOPS 2             /* 0x4621c0: successive engines take the recordings in turn */
#define TRS_CURVE_MAX 256
#define TRS_LOOP_MAX 200000

typedef struct { int count; float lo, hi, scale, value[TRS_CURVE_MAX]; } TrsCurve;
typedef struct { uint32_t at, frames, rate; } TrsLoop;   /* at: file offset of the EA-XA stream */
typedef struct {
    int loaded;
    TrsCurve pitch, type_pitch, volume;     /* by speed, by recording, by speed */
    TrsLoop loop[TRS_LOOPS];
} TrsBank;

/* Curve block: type byte (1 s8, 2 s16, else s32), u16 count at +2, input range, step scale, values. */
static inline int trs_curve_parse(const unsigned char *d, size_t n, size_t at, TrsCurve *c) {
    if (at > n || n - at < 16) return 0;
    const unsigned char *p = d + at;
    int width = p[0] == 1 ? 1 : p[0] == 2 ? 2 : 4;
    uint32_t bits = ops_u32(p + 12);
    c->count = p[2] | p[3] << 8;
    c->lo = (float)(int32_t)ops_u32(p + 4); c->hi = (float)(int32_t)ops_u32(p + 8);
    memcpy(&c->scale, &bits, 4);
    if (c->count < 1 || c->count > TRS_CURVE_MAX || (size_t)c->count * (size_t)width > n - at - 16 ||
        !(c->hi > c->lo) || !(c->scale > 0) || !((c->hi - c->lo) * c->scale < (float)c->count)) return 0;
    for (int i = 0; i < c->count; i++) {
        const unsigned char *v = p + 16 + i * width;
        c->value[i] = width == 1 ? (float)(int8_t)v[0] : width == 2 ? (float)(int16_t)(v[0] | v[1] << 8)
                                                                    : (float)(int32_t)ops_u32(v);
    }
    return 1;
}
/* 0x7204f3: linear between the points, held at both ends. */
static inline float trs_curve(const TrsCurve *c, float x) {
    x = (fminf(c->hi, fmaxf(c->lo, x)) - c->lo) * c->scale;
    int i = (int)x, next = i + 1 < c->count ? i + 1 : c->count - 1;
    return c->value[i] + (c->value[next] - c->value[i]) * (x - (float)i);
}

/* Callers validate the reference list once, then bind each expected slot. */
static inline int trs_bank_curve(const unsigned char *d, size_t n, size_t refs, unsigned index,
                                  size_t slot, int low, int high, TrsCurve *curve) {
    if (slot>n || n-slot<4 || refs>n || n-refs<8 || index>(n-refs-8)/4 ||
        ops_u32(d+refs+4+4*index)!=slot) return 0;
    size_t at=ops_u32(d+slot);
    if (at>=n || (d[at]!=1 && d[at]!=2 && d[at]!=4) || !trs_curve_parse(d,n,at,curve)) return 0;
    for (int j=0;j<curve->count;j++)
        if (curve->value[j]<low || curve->value[j]>high) return 0;
    return 1;
}

/* The bank's binary trigger curve is interpolated, then rounded to an integer.
 * Keep just the first audible input. Require one rising edge and no falling edge. */
static inline int trs_bank_gate_end(const TrsCurve *curve, int endpoint) {
    if (!curve || endpoint<=0 || endpoint>32768 || curve->count<2 || curve->count>TRS_CURVE_MAX ||
        curve->lo!=0 || curve->hi!=endpoint || !(curve->scale>0) || !(curve->scale*endpoint<curve->count) ||
        curve->value[0] || curve->value[curve->count-1]!=1) return 0;
    for (int j=1;j<curve->count;j++)
        if (curve->value[j]<curve->value[j-1]) return 0;
    if (trs_curve(curve,(float)endpoint)<.5f) return 0;
    int begin=0, end=endpoint;
    while (begin+1<end) {
        int mid=(begin+end)/2;
        if (trs_curve(curve,(float)mid)>=.5f) end=mid;
        else begin=mid;
    }
    return end;
}

static inline int trs_bank_gate(const TrsCurve *curve) { return trs_bank_gate_end(curve,32767); }

/* The word at +0x34 leads to the module's list of data references: speed to pitch, recording to pitch,
 * trigger, speed to loudness, player. +0x18 is the sample bank. */
static inline int trs_parse(const unsigned char *d, size_t n, TrsBank *out) {
    TrsBank b = {.loaded = 1};
    if (n < 0x40 || memcmp(d, "ABKC", 4)) return 0;
    size_t list = ops_u32(d + 0x34), bank = ops_u32(d + 0x18), at[4];
    if (list > n || n - list < 24 || ops_u32(d + list) != 5 || bank > n || n - bank < 32 || memcmp(d + bank, "BNKl", 4)) return 0;
    for (int k = 0; k < 4; k++) {
        size_t slot = ops_u32(d + list + 4 + 4 * k);
        if (slot > n || n - slot < 4) return 0;
        at[k] = ops_u32(d + slot);
    }
    if (!trs_curve_parse(d, n, at[0], &b.pitch) || !trs_curve_parse(d, n, at[1], &b.type_pitch) ||
        !trs_curve_parse(d, n, at[3], &b.volume)) return 0;
    int loops = 0;
    for (size_t p = bank; p + 4 < n && p < bank + 0x400 && loops < TRS_LOOPS; p++) {
        if (memcmp(d + p, "PT\0\0", 4)) continue;
        uint32_t off = 0, frames = 0, rate = 22050;
        for (size_t q = p + 4; q < n && d[q] != 0xff && d[q] != 0xfe;) {
            int tag = d[q++];
            if (tag == 0xfd) continue;
            if (q >= n || d[q] > 4 || n - q - 1 < d[q]) return 0;
            uint32_t v = 0;
            for (int len = d[q++]; len > 0; len--) v = v << 8 | d[q++];
            if (tag == 0x84) { rate = v; } if (tag == 0x85) { frames = v; } if (tag == 0x88) off = v;
        }
        if (!frames || frames > TRS_LOOP_MAX || rate < 8000 || rate > 48000 || off >= n - bank ||
            (n - bank - off) / 15 < (frames + 27) / 28) return 0;
        b.loop[loops++] = (TrsLoop){(uint32_t)bank + off, frames, rate};
        p += 3;
    }
    if (loops != TRS_LOOPS) return 0;
    *out = b;
    return 1;
}
/* 0x4622e5: the speed input is 1024 at 140 mph, at most 1023. */
static inline float trs_speed_input(float mps) {
    return floorf(fminf(1023, fmaxf(0, fabsf(mps) * 2.237f / 140 * 1024)));
}
static inline float trs_volume(const TrsBank *b, float mps) {
    return fmaxf(0, trs_curve(&b->volume, trs_speed_input(mps)) / 32767);
}
/* Playback rate, 1 = as recorded: a sum in 1/4096 (0x720784, 0x72c92f). The Doppler share is 33 % (0x7f3764),
 * limited to 0.8..1.2 (0x45e290), and enters in 1/16383 (0x462345). */
static inline float trs_rate(const TrsBank *b, int recording, float mps, float opening_mps) {
    float shift = fminf(1.2f, fmaxf(.8f, 1 + .33f * (343 / (343 + fmaxf(-171, opening_mps)) - 1)));
    float sum = 4096 + (shift - 1) * 16383 + trs_curve(&b->pitch, trs_speed_input(mps)) +
                trs_curve(&b->type_pitch, (float)recording);
    return fmaxf(0, sum / 4096);
}

/* 0x463e30 visits each registered car in order. A newcomer cannot take
 * a later car's slot until that car is actually visited and released.
 * voice[v] is the car index or -1. fresh[v] identifies a new allocation. */
static inline void trs_assign_begin(int voice[TRS_VOICES], int fresh[TRS_VOICES], int n) {
    if (n<0) n=0;
    for (int v=0;v<TRS_VOICES;v++) {
        fresh[v]=0;
        if (voice[v]>=n) voice[v]=-1;
    }
}

static inline int trs_assign_visit(int voice[TRS_VOICES], int fresh[TRS_VOICES], int k, float metres) {
    if (k<0) return -1;
    int current=-1, free_slot=-1;
    for (int v=0;v<TRS_VOICES;v++) {
        if (voice[v]==k) current=v;
        else if (voice[v]<0 && free_slot<0) free_slot=v;
    }
    if (!isfinite(metres) || metres<0 || metres>=TRS_RANGE_M) {
        if (current>=0) { voice[current]=-1; fresh[current]=0; }
        return -1;
    }
    if (current>=0) return current;
    if (free_slot<0) return -1;
    voice[free_slot]=k; fresh[free_slot]=1; return free_slot;
}

static inline void trs_assign(int voice[TRS_VOICES], int fresh[TRS_VOICES], const float *metres, int n) {
    if (!metres || n<0) n=0;
    trs_assign_begin(voice,fresh,n);
    for (int k=0;k<n;k++) (void)trs_assign_visit(voice,fresh,k,metres[k]);
}
#endif
