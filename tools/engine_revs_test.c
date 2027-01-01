/* Checks the engine sound's revs through gear changes and when pulling away. */
#include <assert.h>
#include <stdio.h>
#include "engine_revs.h"
static ShiftFeel f; static PedalFeel p;
static float run(EngineRevs *s, float revs, float load, int gear, float speed, int n, float *low, float *high, float *step) {
    float a = 1e9f, b = 0, c = 0;
    for (int i = 0; i < n; i++) {
        float was = s->revs; int first = !s->started;
        engine_revs_step(s, &f, &p, revs, load, gear, speed, 1000 / 60.f);
        assert(s->revs >= 1000 && s->revs <= 15000 && s->load >= 0 && s->load <= 1 && isfinite(s->change));
        a = fminf(a, s->revs); b = fmaxf(b, s->revs); if (!first) c = fmaxf(c, fabsf(s->revs - was));
    }
    if (low) *low = a;
    if (high) *high = b;
    if (step) *step = c;
    return s->revs;
}
int main(void) {
    for (int level = 0; level < 4; level++) {
        f = shift_feel_builtin(level); p = pedal_feel_builtin(level);
        EngineRevs s = {0}; float low, high, step;
        assert(run(&s, 9000, 1, 2, 30, 30, &low, &high, NULL) == 9000 && low == 9000 && s.load == 1);      /* the car's own */
        /* up: a straight fall with the throttle cut, then settling from above the new revs */
        run(&s, 5500, 1, 3, 30, 8, &low, &high, &step); assert(s.shift == REV_FALL && low > 9000 - f.fall - 1 && high <= 9000 && s.load == 0);
        assert(step < f.fall / f.fall_ms * 17);
        run(&s, 5500, 1, 3, 30, (int)(f.fall_ms * .06f) - 6, NULL, NULL, NULL); assert(s.shift == REV_OVER && s.revs > 5500 && s.revs <= 5500 + f.over && s.load == 1);
        assert(run(&s, 5500, 1, 3, 30, 60, &low, NULL, NULL) == 5500 && low >= 5500 && !s.shift);
        /* down: dips, blips above the new revs, settles */
        run(&s, 7000, 0, 2, 30, (int)(f.dip_ms * .06f), &low, NULL, NULL); assert(low < 5500 - f.dip * .8f);
        run(&s, 7000, 0, 2, 30, (int)((f.blip_ms + 60) * .06f), NULL, &high, NULL); assert(high > 7000 + f.blip * .9f && s.load > 0);
        assert(run(&s, 7000, 0, 2, 30, 150, NULL, NULL, NULL) == 7000 && !s.shift && s.load == 0);
        /* the pedal on the move: a short flare, not again within two seconds */
        run(&s, 7000, 1, 2, 30, 3, NULL, &high, NULL); assert(s.pedal == PEDAL_TAP && high > 7900);
        assert(run(&s, 7000, 1, 2, 30, 40, NULL, NULL, NULL) == 7000 && !s.pedal);
        run(&s, 7000, 0, 2, 30, 5, NULL, NULL, NULL); run(&s, 7000, 1, 2, 30, 3, NULL, &high, NULL); assert(!s.pedal && high == 7000);
        /* pulling away, coming down to the car's revs; and lifting off half way */
        for (int lift = 0; lift < 2; lift++) {
            s = (EngineRevs){0}; run(&s, 1000, 0, 1, 0, 10, NULL, NULL, NULL);
            run(&s, 1200, 1, 1, .5f, (int)(p.rise_ms * .06f), NULL, &high, NULL); assert(s.pedal == PEDAL_RISE && high > 1000 + p.rise * .85f);
            if (lift) { run(&s, 2000, 0, 1, 1, 2, NULL, NULL, NULL); assert(s.pedal == PEDAL_LIFT && s.revs > 3000); }
            assert(run(&s, 1500, !lift, 1, 1, (int)((p.fall_ms + p.lift_ms) * .06f) + 9, NULL, NULL, NULL) == 1500 && !s.pedal);
        }
        /* a pedal pressed gently flares nothing */
        s = (EngineRevs){0}; run(&s, 1000, 0, 1, 0, 3, NULL, NULL, NULL);
        for (int i = 1; i <= 10; i++) run(&s, 1000, .1f * (float)i, 1, 0, 1, NULL, NULL, NULL);
        assert(!s.pedal && s.revs == 1000); run(&s, 1000, 0, 1, 0, 3, NULL, NULL, NULL);
        /* too fast for it, low revs, reverse, nonsense */
        run(&s, 1500, 0, 1, 7, 2, NULL, NULL, NULL); run(&s, 1500, 1, 1, 7, 2, NULL, NULL, NULL); assert(!s.pedal);
        run(&s, 2000, 1, 2, 5, 1, NULL, NULL, NULL); assert(!s.shift);
        run(&s, 5000, 0, -1, 5, 1, NULL, NULL, NULL); assert(!s.shift);
        run(&s, NAN, INFINITY, 0, NAN, 3, NULL, NULL, NULL);
    }
    unsigned char row[96] = {0}; ShiftFeel g = f; PedalFeel q = p;
    assert(!shift_feel_read(row, &g) && !shift_feel_read(NULL, &g) && !pedal_feel_read(row, &q) && !pedal_feel_read(NULL, &q));
    assert(!memcmp(&g, &f, sizeof g) && !memcmp(&q, &p, sizeof q));
    puts("engine-revs-test: up, down, pulling away and odd input: PASS");
    return 0;
}
