/* perf_ladder.h -- the quality ladder and its automatic step-down.
 *
 * Header-only and GL-free: tools/perf_ladder_test.c drives it directly.
 *
 * Rungs, each keeping the ones before it: 0 full, 1 cheaper half pass of the
 * glow and no motion blur, 2 multisampling 4x -> 2x, 3 glow off. The settings give a floor; the
 * governor looks at 120-frame windows of real play and goes down after two
 * GPU-bound windows in a row, waits ten seconds between steps and goes back up
 * at most once per session. */
#ifndef OPENUG2_PERF_LADDER_H
#define OPENUG2_PERF_LADDER_H

#include <stdlib.h>
#include <string.h>

#define PL_WINDOW 120
#define PL_TOP 3
#define PL_SKIP 60             /* frames ignored after loading, menus, pause */
#define PL_WAIT_MS 10000.0f

typedef struct {
    int enabled, rung, ups, n, bad, good, skip;
    float wait_ms;
    float total[PL_WINDOW], cpu[PL_WINDOW];
    float med_total, med_cpu;   /* of the last full window */
} PerfLadder;

static void pl_init(PerfLadder *l, int enabled) {
    memset(l, 0, sizeof *l);
    l->enabled = enabled;
    l->skip = PL_SKIP;
}

/* The rung in force, given the settings' floor. */
static int pl_rung(const PerfLadder *l, int floor) {
    if (!l->enabled) return 0;
    return l->rung > floor ? l->rung : floor;
}

static int pl_compare(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

static float pl_median(float *v) {
    qsort(v, PL_WINDOW, sizeof *v, pl_compare);
    return v[PL_WINDOW / 2];
}

/* One presented frame: its whole time, the part of it not spent waiting for
 * the display, and whether it was play (not loading, a menu or pause). Bit r of
 * `useful` says that rung r changes something with the current settings.
 * Returns 1 after a step down, -1 after a step up, else 0. */
static int pl_frame(PerfLadder *l, float total_ms, float cpu_ms, int play, unsigned useful,
                    int floor, float refresh_ms) {
    int now, r;
    if (!l->enabled) return 0;
    if (!play || total_ms <= 0.0f || total_ms > 500.0f) {
        l->n = l->bad = l->good = 0;
        l->skip = PL_SKIP;
        return 0;
    }
    if (l->skip > 0) { l->skip--; return 0; }
    if (l->wait_ms > 0.0f) { l->wait_ms -= total_ms; return 0; }
    l->total[l->n] = total_ms;
    l->cpu[l->n] = cpu_ms;
    if (++l->n < PL_WINDOW) return 0;
    l->n = 0;
    l->med_total = pl_median(l->total);
    l->med_cpu = pl_median(l->cpu);
    if (refresh_ms < 1000.0f / 60.0f) refresh_ms = 1000.0f / 60.0f;   /* 60 Hz is enough */
    now = pl_rung(l, floor);
    if (l->med_total > 1.15f * refresh_ms && l->med_cpu < 0.7f * refresh_ms) {
        l->good = 0;
        if (++l->bad < 2) return 0;
        l->bad = 0;
        for (r = now + 1; r <= PL_TOP; r++) if (useful & (1u << r)) {
            l->rung = r;
            l->wait_ms = PL_WAIT_MS;
            return 1;
        }
        return 0;
    }
    l->bad = 0;
    if (l->med_total >= 1.05f * refresh_ms) { l->good = 0; return 0; }
    if (++l->good < 10 || l->ups || now <= floor) return 0;
    for (r = now - 1; r > floor && !(useful & (1u << r)); r--) {}
    l->rung = r;
    l->ups = 1;
    l->good = 0;
    l->wait_ms = PL_WAIT_MS;
    return -1;
}

#endif
