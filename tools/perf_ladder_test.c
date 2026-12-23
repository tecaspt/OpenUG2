/* The quality ladder's stepping rules, without a clock or a GPU. */
#include "../src/perf_ladder.h"
#include <assert.h>
#include <stdio.h>

/* Feeds `frames` frames of play; returns the number of steps taken (net). */
static int run(PerfLadder *l, int frames, float total, float cpu, int play, unsigned useful, int floor) {
    int steps = 0;
    for (int i = 0; i < frames; i++) steps += pl_frame(l, total, cpu, play, useful, floor, 1000.0f / 60.0f);
    return steps;
}
int main(void) {
    PerfLadder l;
    const unsigned all = 2 | 4 | 8;
    pl_init(&l, 0);
    assert(!run(&l, 5000, 33, 5, 1, all, 2) && pl_rung(&l, 2) == 0);
    pl_init(&l, 1);
    assert(!run(&l, 5000, 33, 5, 0, all, 0));            /* loading, menus */
    assert(!run(&l, 5000, 33, 25, 1, all, 0));           /* CPU-bound */
    assert(!run(&l, 5000, 16.7f, 5, 1, all, 0));         /* on time */
    pl_init(&l, 1);
    assert(!run(&l, PL_SKIP + 2 * PL_WINDOW - 1, 25, 5, 1, all, 0));
    assert(run(&l, 1, 25, 5, 1, all, 0) == 1 && pl_rung(&l, 0) == 1);
    assert(!run(&l, 400 + 2 * PL_WINDOW - 1, 25, 5, 1, all, 0));   /* 10 s = 400 frames */
    assert(run(&l, 1, 25, 5, 1, all, 0) == 1 && l.rung == 2);
    assert(run(&l, 5000, 25, 5, 1, all, 0) == 1 && l.rung == 3);   /* stops at the top */
    assert(run(&l, 20000, 16.7f, 5, 1, all, 0) == -1 && l.rung == 2);
    assert(!run(&l, 20000, 16.7f, 5, 1, all, 0));                  /* one step up per session */
    pl_init(&l, 1);                                      /* useless rungs are skipped */
    assert(run(&l, PL_SKIP + 2 * PL_WINDOW, 25, 5, 1, 8, 0) == 1 && l.rung == 3);
    pl_init(&l, 1);                                      /* the settings' floor holds */
    assert(pl_rung(&l, 2) == 2 && !run(&l, 20000, 16.7f, 5, 1, all, 2));
    assert(run(&l, PL_SKIP + 2 * PL_WINDOW, 25, 5, 1, all, 2) == 1 && l.rung == 3);
    puts("perf_ladder_test: OK");
    return 0;
}
