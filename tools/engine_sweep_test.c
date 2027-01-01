/* Checks how a sweep recording is played: right revs, no clicks, nothing read outside the recording. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "engine_sweep.h"
#define N 160000
static int16_t pcm[N];
static uint32_t cycles[4000], places[51];
/* A made-up engine from 1000 to 7000 rpm whose wave repeats once a cycle. */
static void make(GinsuSweep *s, int falling) {
    double phase = 0; int n = 0;
    *s = (GinsuSweep){.samples = pcm, .total_samples = N, .rpm_min = 1000, .rpm_max = 7000, .sample_rate = 32000, .rpm_pos = places, .n_rpm = 50, .grain = cycles};
    cycles[0] = 0;
    for (int i = 0; i < N; i++) {
        double t = (double)i / (N - 1), rpm = falling ? 7000 - 6000 * t : 1000 + 6000 * t;
        pcm[i] = (int16_t)lrint(9000 * sin(phase * 2 * 3.14159265358979) + 3000 * sin(phase * 8 * 3.14159265358979));
        double was = phase; phase += rpm / 120 / 32000;
        if (floor(phase) > floor(was)) cycles[++n] = (uint32_t)i + 1;
    }
    s->n_grain = n;
    /* like the real ones, the places keep clear of both ends: at least one whole cycle is left behind the last */
    long from = 480, to = N - 1 - (falling ? 4600 : 1100);
    for (int k = 0; k <= 50; k++) places[falling ? 50 - k : k] = (uint32_t)(from + (to - from) * k / 50);
    float a = 6000.f * (float)from / (N - 1), b = 6000.f * (float)to / (N - 1);
    s->rpm_min = falling ? 7000 - b : 1000 + a; s->rpm_max = falling ? 7000 - a : 1000 + b;
}
/* Cycles a second heard at steady revs, from upward zero crossings of a slow version of the sound. */
static double heard(const GinsuSweep *s, float rpm, float *step) {
    EngineSweepVoice v = {0}; float last = 0, lp = 0, p = 0; int up = 0; double first = 0, end = 0; *step = 0;
    for (int i = 0; i < 44100 * 4; i++) {
        float x = esw_sample(&v, s, rpm, 44100), a = .0012f * rpm / 1000;
        lp += (x - lp) * a; p += (lp - p) * a;
        if (i > 44100) {
            *step = fmaxf(*step, fabsf(x - last));
            static float q; if (q < 0 && p >= 0) { if (!up++) first = i; end = i; } q = p;
        }
        last = x;
    }
    return up > 1 ? (up - 1) * 44100. / (end - first) : 0;
}
int main(void) {
    GinsuSweep s;
    for (int falling = 0; falling < 2; falling++) {
        make(&s, falling);
        for (float rpm = 1500; rpm <= 6500; rpm += 500) {
            float step; double hz = heard(&s, rpm, &step), want = rpm / 120;
            /* the steepest slope of the wave itself is 9000+4*3000 a cycle */
            float slope = 21000 * 6.2832f * rpm / 120 / 44100 / 32768;
            if (fabs(hz / want - 1) > .05 || step > slope * 1.6f) { printf("%s %.0f rpm: %.2f Hz for %.2f, step %.4f for %.4f\n", falling ? "falling" : "rising", rpm, hz, want, step, slope); return 1; }
        }
        /* below the recording: slowed down */
        EngineSweepVoice v = {0}; for (int i = 0; i < 44100; i++) esw_sample(&v, &s, 500, 44100);
        assert(fabsf(v.ratio - 500 / s.rpm_min) < 1e-6f && fabsf(v.revs / 500 - 1) < .2f);
        /* a pull from bottom to top in two seconds follows the revs, and never stops */
        v = (EngineSweepVoice){0}; int quiet = 0, most = 0;
        for (int i = 0; i < 88200; i++) {
            float rpm = 1000 + 6000 * i / 88200.f, x = esw_sample(&v, &s, rpm, 44100);
            quiet = fabsf(x) < .001f ? quiet + 1 : 0; if (quiet > most) most = quiet;
            if (i > 22050 && rpm < 6700) assert(fabsf(v.revs / rpm - 1) < .15f && abs(v.now - v.play) < 6000);
        }
        assert(most < 60);
    }
    /* cycles: there and back */
    for (int pos = 100; pos < (int)cycles[s.n_grain]; pos += 777) assert(abs(esw_cycle_position(&s, esw_cycle(&s, pos)) - pos) <= 1);
    assert(esw_cycle(&s, -5) == 0 && esw_cycle(&s, N * 2) == s.n_grain);
    assert(esw_position(&s, 0) == places[0] && esw_position(&s, 9999) == places[50]);
    /* odd recordings: two cycles, table past the end, very high rate */
    uint32_t two[3] = {0, 300, 900}, off[3] = {0, 5000, 90000};
    GinsuSweep odd = {.samples = pcm, .total_samples = 1000, .rpm_min = 1000, .rpm_max = 2000, .sample_rate = 4000000, .rpm_pos = off, .n_rpm = 2, .grain = two, .n_grain = 2};
    for (int r = 0; r < 3; r++) {
        odd.sample_rate = r == 0 ? 4000000 : r == 1 ? 1 : 32000;
        EngineSweepVoice v = {0};
        for (int i = 0; i < 20000; i++) assert(fabsf(esw_sample(&v, &odd, i % 3000 == 7 ? NAN : (float)(i % 4000), 44100)) <= 1);
    }
    puts("engine-sweep-test: revs, joins, slow revs, a full pull and odd recordings: PASS");
    return 0;
}
