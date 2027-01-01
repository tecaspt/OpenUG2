/* Synthetic checks of the split and lap notice rules; no game data. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "race_notices.h"
#include "hud_race.h"

static RaceNotices n;
static int near_to(double a, double b) { return fabs(a - b) < 1e-9; }
static int no_gap(void *c, int p, int me, int other, double *s) { (void)c; (void)p; (void)me; (void)other; (void)s; return 0; }
static int two_gap(void *c, int p, int me, int other, double *s) { (void)c; (void)p; (void)me; (void)other; *s = 2; return 1; }

static RnInput race(int option) {
    RnInput in = { .event = 7, .laps = 3, .cars = 3, .dt = .5, .have_progress = 1, .players = 1,
                   .progress = { -.01, -.02, -.03 } };
    in.local[0].option = option;
    return in;
}
static void step(RnInput *in, double a, double b, double c) {
    in->progress[0] = a; in->progress[1] = b; in->progress[2] = c;
    rn_step(&n, in, no_gap, 0);
}
static void marks(void) {
    assert(near_to(rn_mark_at(0), 0) && near_to(rn_mark_at(1), .33) && near_to(rn_mark_at(2), .66));
    assert(near_to(rn_mark_at(3), 1) && near_to(rn_mark_at(4), 1.33));
    assert(rn_final_mark(0, 3) == 9 && rn_final_mark(1, 1) == 3 && rn_final_mark(1, 5) == 3);
    RnCar c = { 0 };
    assert(!rn_car_step(&c, -.1, 9, 1) && !rn_car_step(&c, .001, 9, 2) && !rn_car_step(&c, NAN, 9, 2));
    assert(rn_car_step(&c, .34, 9, 3) == 1);
    assert(!rn_car_step(&c, .1, 9, 4) && !rn_car_step(&c, .4, 9, 5));   /* back and again: nothing */
    assert(rn_car_step(&c, 1.01, 9, 6) == 3);
    double t = 0;
    assert(rn_passed(&c, 2, &t) && t == 6 && !rn_passed(&c, 4, &t) && !rn_passed(&c, 0, &t));
    assert(rn_car_step(&c, 50, 9, 7) == 9);
}
static void leader(void) {
    RnInput in = race(RN_LEADER);
    rn_reset(&n);
    step(&in, .001, .002, .003);                 /* start line: silent */
    assert(!rn_view(&n, 0, 1).split);
    step(&in, .2, .34, .25);                     /* t=1: car 1 first at mark 1 */
    step(&in, .34, .5, .4);                      /* t=1.5: I follow */
    RnView v = rn_view(&n, 0, 1);
    assert(v.split && near_to(v.split_seconds, .5) && v.split_red && v.split_age == 0);
    step(&in, .67, .7, .5);                      /* t=2: both at mark 2 together: exact zero */
    assert(near_to(rn_view(&n, 0, 1).split_seconds, .5) && near_to(rn_view(&n, 0, 1).split_age, .5));
    /* I lead; the second has not got there: no estimate, nothing new; with one, it is used. */
    rn_reset(&n);
    step(&in, .34, .2, .1);
    assert(!rn_view(&n, 0, 1).split);
    rn_reset(&n);
    in.progress[0] = .34; in.progress[1] = .2; in.progress[2] = .1;
    rn_step(&n, &in, two_gap, 0);
    v = rn_view(&n, 0, 1);
    assert(v.split && v.split_seconds == -2 && !v.split_red);
    /* A second event while shown keeps the age and the colour. */
    step(&in, .34, .67, .1);                     /* car 1 reaches mark 2 first */
    step(&in, .67, .7, .1);
    v = rn_view(&n, 0, 1);
    assert(near_to(v.split_seconds, .5) && !v.split_red && near_to(v.split_age, 1));
    for (int i = 0; i < 4; i++) step(&in, .67, .7, .1);
    assert(rn_view(&n, 0, 1).split && near_to(rn_view(&n, 0, 1).split_age, 3));
    step(&in, .67, .7, .1);
    assert(!rn_view(&n, 0, 1).split);
    /* Alone, or no marks: nothing. */
    rn_reset(&n); in.cars = 1; step(&in, .34, 0, 0); assert(!rn_view(&n, 0, 1).split);
    rn_reset(&n); in.cars = 3; in.have_progress = 0; step(&in, .34, .5, 0); assert(!rn_view(&n, 0, 1).split);
    /* A retired car is not the leader. */
    rn_reset(&n); in = race(RN_LEADER); in.out[1] = 1;
    step(&in, .1, .4, .34); step(&in, .34, .5, .4);
    assert(near_to(rn_view(&n, 0, 1).split_seconds, .5));
}
/* Run one lap of `seconds` and cross the line. */
static void lap(RnInput *in, double seconds, int finished) {
    in->dt = .5;
    for (double t = .5; t < seconds; t += .5) rn_step(&n, in, no_gap, 0);
    in->local[0].lap_done = 1; in->local[0].finished = finished;
    rn_step(&n, in, no_gap, 0);
    in->local[0].lap_done = 0;
}
static void laps(void) {
    for (int option = RN_LAP_RECORD; option <= RN_OFF; option++) {
        RnInput in = race(option);
        in.have_progress = 0; in.laps = 5;
        rn_reset(&n);
        lap(&in, 40, 0);
        RnView v = rn_view(&n, 0, 1);
        assert(v.lap && v.hold && v.lap_seconds == 40 && !v.lap_best && v.clock == 0);
        assert(v.split == (option == RN_LAP_RECORD || option == RN_BEST_LAP));
        if (option == RN_LAP_RECORD) assert(v.split_seconds == 40 && v.split_red);
        if (option == RN_BEST_LAP) assert(v.split_seconds == -40 && !v.split_red);
        assert(!rn_view(&n, 0, 0).lap && !rn_view(&n, 0, 0).hold);
        for (int i = 0; i < 3; i++) rn_step(&n, &in, no_gap, 0);
        assert(rn_view(&n, 0, 1).lap);
        rn_step(&n, &in, no_gap, 0);             /* 2.0 s */
        assert(!rn_view(&n, 0, 1).lap && rn_view(&n, 0, 1).hold);
        rn_step(&n, &in, no_gap, 0); rn_step(&n, &in, no_gap, 0);
        v = rn_view(&n, 0, 1);
        assert(!v.hold && v.clock == 3);
        lap(&in, 35, 0);                         /* lap 2 takes 38 s from the line: new best */
        v = rn_view(&n, 0, 1);
        assert(v.lap && v.lap_best && v.lap_seconds == 38);
        assert(v.split == (option != RN_OFF));
        if (option == RN_BEST_LAP) assert(v.split_seconds == 2);   /* previous - best */
        if (option == RN_LAST_LAP) assert(v.split_seconds == -2);
        lap(&in, 45, 0);
        v = rn_view(&n, 0, 1);
        assert(!v.lap_best);
        if (option == RN_BEST_LAP) assert(v.split_seconds == 7);
        if (option == RN_LAST_LAP) assert(v.split_seconds == 7);
        for (int i = 0; i < 8; i++) rn_step(&n, &in, no_gap, 0);
        lap(&in, 30, 1);                         /* the finish shows nothing */
        v = rn_view(&n, 0, 1);
        assert(!v.lap && !v.split);
    }
    /* Restart (another event or an explicit reset) clears everything. */
    RnInput in = race(RN_LAP_RECORD);
    rn_reset(&n); lap(&in, 10, 0); in.event = 8; rn_step(&n, &in, no_gap, 0);
    assert(!rn_view(&n, 0, 1).lap && !rn_view(&n, 0, 1).split && rn_view(&n, 0, 1).clock == .5);
    /* Two local players: own option and lap, one session best. */
    rn_reset(&n); in = race(RN_BEST_LAP); in.players = 2; in.local[1].car = 1; in.local[1].option = RN_BEST_LAP;
    in.have_progress = 0;
    lap(&in, 20, 0);
    in.local[1].lap_done = 1; rn_step(&n, &in, no_gap, 0);
    assert(rn_view(&n, 1, 1).split_seconds == .5 && rn_view(&n, 0, 1).split_seconds == -20);
}
/* The Leader estimate through the engine's gap history, with each player first. */
static void gaps(void) {
    static HudRaceGaps g[RN_PLAYERS];
    RnInput in = race(RN_LEADER);
    in.players = 2; in.local[1].car = 2;
    double t = 0;
    for (int i = 0; i <= 20; i++) {
        t = i * .5;
        in.progress[0] = i * .02; in.progress[1] = i * .01; in.progress[2] = i * .015;
        hud_race_notice_gaps(g, &in, t);
    }
    double s = 0;
    assert(hud_race_notice_gap(g, 0, 0, 1, &s) && fabs(s - 5) < .01);      /* car 0 leads car 1 */
    assert(hud_race_notice_gap(g, 1, 2, 0, &s) && fabs(s + 2.5) < .01);    /* car 2 trails car 0 */
    assert(hud_race_notice_gap(g, 1, 2, 1, &s) && fabs(s - 10.0 / 3) < .01);
}
/* The running time of a lap race is the lap's, holding the finished one. */
static void clock_text(void) {
    HudState s = { .racing = 1, .have_race_time = 1, .elapsed_seconds = 90, .race_phase = HUD_RACE_RUNNING };
    char out[64];
    s.notices.clock = 1; s.notices.lap_seconds = 40;
    assert(hud_race_text(&s, HR_TIME, out) && !strcmp(out, "1:30.00"));
    s.lap_clock = 1;
    assert(hud_race_text(&s, HR_TIME, out) && !strcmp(out, "1.00"));
    s.notices.hold = 1;
    assert(hud_race_text(&s, HR_TIME, out) && !strcmp(out, "40.00"));
    s.race_phase = HUD_RACE_FINISHED;
    assert(hud_race_text(&s, HR_TIME, out) && !strcmp(out, "1:30.00"));
}
int main(void) {
    marks(); leader(); laps(); gaps(); clock_text();
    puts("race_notices_test: ok");
    return 0;
}
