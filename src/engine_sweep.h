/* Plays an engine recording that sweeps through the revs (docs/parity/AUDIO.md, "How a sweep recording is
 * played"). The recording runs at its own speed; when it has drifted from the wanted place it jumps a whole
 * number of engine cycles with a very short fade. Pure; tools/engine_sweep_test.c drives it. */
#ifndef OPENUG2_ENGINE_SWEEP_H
#define OPENUG2_ENGINE_SWEEP_H
#include <math.h>
#include <stdint.h>
#include <string.h>

/* One decoded recording: sample positions at evenly spaced revs, and where each engine cycle (two turns) starts. */
typedef struct {
    int16_t *samples;
    uint32_t total_samples;
    float rpm_min, rpm_max;
    uint32_t sample_rate;
    uint32_t *rpm_pos;      /* n_rpm+1 sample positions at evenly spaced RPMs */
    int n_rpm;
    uint32_t *grain;        /* n_grain+1 ascending cycle starts */
    int n_grain;
} GinsuSweep;

#define ESW_MAX 1200        /* samples of one block with its fade */
typedef struct {
    int started, wait;                      /* wait: samples until the wanted revs are read again */
    int play, now, target, steps, hold;     /* positions in the recording; hold: samples before the next jump */
    float cycle, ratio;                     /* where `now` is, in cycles; speed below the recording's lowest revs */
    float revs;                             /* what is heard, for the bank's loops */
    int at, count; float part, last, next;
    int16_t out[ESW_MAX];
} EngineSweepVoice;

/* 0x466840 */
static inline float esw_position(const GinsuSweep *s, float rpm) {
    if (rpm <= s->rpm_min) return (float)s->rpm_pos[0];
    if (!(rpm < s->rpm_max)) return (float)s->rpm_pos[s->n_rpm];
    float f = (rpm - s->rpm_min) * (float)s->n_rpm / (s->rpm_max - s->rpm_min);
    int i = (int)f; if (i >= s->n_rpm) i = s->n_rpm - 1;
    return (float)s->rpm_pos[i] + (f - (float)i) * ((float)s->rpm_pos[i+1] - (float)s->rpm_pos[i]);
}
/* 0x466af0 */
static inline float esw_cycle(const GinsuSweep *s, int pos) {
    if (pos <= (int)s->grain[0]) return 0;
    if (pos >= (int)s->grain[s->n_grain]) return (float)s->n_grain;
    int lo = 0, hi = s->n_grain - 1;
    while (lo < hi) { int mid = (lo + hi) / 2; if (pos >= (int)s->grain[mid+1]) lo = mid + 1; else hi = mid; }
    int len = (int)(s->grain[lo+1] - s->grain[lo]);
    return (float)lo + (len > 0 ? (float)(pos - (int)s->grain[lo]) / (float)len : 0);
}
/* 0x466910 */
static inline int esw_cycle_position(const GinsuSweep *s, float c) {
    if (c <= 0) return (int)s->grain[0];
    if (c >= (float)s->n_grain) return (int)s->grain[s->n_grain];
    int i = (int)c;
    return (int)lrintf((float)s->grain[i] + (c - (float)i) * (float)(s->grain[i+1] - s->grain[i]));
}
/* Samples of a cycle, smoothed over its neighbours (0x4669d0). */
static inline float esw_period(const GinsuSweep *s, float c) {
    int n = s->n_grain; const uint32_t *g = s->grain;
    if (n < 2) return fmaxf(1, (float)(g[n] - g[0]));
    c = fminf((float)n, fmaxf(0, c));
    int i = (int)c; if (i > n - 1) i = n - 1;
    float a = i < 1 ? (float)(g[1] - g[0]) : .5f * (float)(g[i+1] - g[i-1]);
    float b = i >= n - 1 ? (float)(g[n] - g[n-1]) : .5f * (float)(g[i+2] - g[i]);
    return fmaxf(1, a + (b - a) * (c - (float)i));
}
static inline void esw_copy(const GinsuSweep *s, int pos, int n, int16_t *to) {
    for (int k = 0; k < n; k++) to[k] = pos + k >= 0 && pos + k < (int)s->total_samples ? s->samples[pos+k] : 0;
}
static inline void esw_lengths(const GinsuSweep *s, int *block, int *fade) {
    *block = (int)lrintf(fminf(.011f * (float)s->sample_rate, ESW_MAX * .9f));
    *fade = (int)lrintf(fminf(.0005f * (float)s->sample_rate, ESW_MAX * .05f));
    if (*block < 1) *block = 1;
    if (*fade < 1) *fade = 1;
}

/* The next 11 ms (0x466d30). A block and the time between two jumps have the same length. */
static inline void esw_block(EngineSweepVoice *v, const GinsuSweep *s) {
    int block, fade, jump = 0;
    float when = 1;
    esw_lengths(s, &block, &fade);
    v->cycle = esw_cycle(s, v->now);
    float step = (float)(v->target - v->now) / (float)v->steps;
    if (v->hold < block) {
        float at = esw_cycle(s, v->play), off = v->cycle - at;      /* cycles from what plays to what is wanted */
        float slope = step / esw_period(s, v->cycle) - (float)block / esw_period(s, at);
        float from = (float)v->hold / (float)block, a = from * slope + off, b = slope + off;
        if (floorf(a) != floorf(b)) {               /* a whole number of cycles off within this block: jump then */
            jump = (int)(a < b ? ceilf(a) : floorf(a));
            when = (jump - off) / slope;
        } else if (ceilf(fabsf(slope)) < fabsf(a)) {        /* too far to wait for that */
            jump = (int)(a < 0 ? ceilf(a) : floorf(a));
            when = from;
        }
        if (!jump) when = 1;
    }
    int n = (int)lrintf((float)block * fminf(1, fmaxf(0, when)));
    esw_copy(s, v->play, n, v->out);
    v->play += n; v->hold = v->hold > n ? v->hold - n : 0;
    if (jump) {
        int16_t *out = v->out + n;
        esw_copy(s, v->play, fade, out);
        v->play = esw_cycle_position(s, esw_cycle(s, v->play) + (float)jump);
        for (int k = 0; k < fade; k++) {
            int16_t in; esw_copy(s, v->play + k, 1, &in);
            out[k] = (int16_t)lrintf((float)out[k] + (float)(in - out[k]) * (float)k / (float)fade);
        }
        v->play += fade; n += fade; v->hold = block - fade;
        if (n < block) {
            esw_copy(s, v->play, block - n, v->out + n);
            v->play += block - n; v->hold -= block - n; n = block;
        }
    }
    v->now = (int)lrintf((float)v->now + step);
    if (v->steps > 1) v->steps--;
    v->count = n; v->at = 0;
}

/* The wanted revs, 60 times a second (0x467230, 0x473e60): reached over the next six blocks. */
static inline void esw_revs(EngineSweepVoice *v, const GinsuSweep *s, float rpm) {
    if (!isfinite(rpm)) rpm = s->rpm_min;
    v->ratio = s->rpm_min > 0 && rpm < s->rpm_min ? fmaxf(0, rpm / s->rpm_min) : 1;
    v->target = (int)lrintf(esw_position(s, rpm)); v->steps = 6;
    if (!v->started) { v->started = 1; v->now = v->play = v->target; v->cycle = esw_cycle(s, v->now); v->steps = 1; }
    v->revs = 120 * (float)s->sample_rate / esw_period(s, v->cycle + .5f) * v->ratio;
}

/* One sample at `rate` a second, -1..1. */
static inline float esw_sample(EngineSweepVoice *v, const GinsuSweep *s, float rpm, int rate) {
    if (v->wait-- <= 0) { v->wait = rate / 60 - 1; esw_revs(v, s, rpm); }
    float value = v->last + (v->next - v->last) * v->part;
    v->part += v->ratio * (float)s->sample_rate / (float)rate;
    while (v->part >= 1) {
        v->part -= 1; v->last = v->next;
        if (v->at >= v->count) esw_block(v, s);
        v->next = (float)v->out[v->at++] / 32768;
    }
    return value;
}
#endif
