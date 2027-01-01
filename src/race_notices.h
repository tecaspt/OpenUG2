/* Split-time and lap-time notices: pure rules, no drawing and no game data.
 * Progress is in laps from the start line (point-to-point: share of the
 * start-finish span). Times are race seconds. docs/parity/RACE-HUD-SPLITS.md */
#ifndef OPENUG2_RACE_NOTICES_H
#define OPENUG2_RACE_NOTICES_H
#include <math.h>
#include <string.h>

enum { RN_CARS = 6, RN_PLAYERS = 2, RN_MARKS = 256 };
/* The Split Time option, in its menu order. */
enum { RN_LEADER, RN_LAP_RECORD, RN_BEST_LAP, RN_LAST_LAP, RN_OFF };
#define RN_SPLIT_SECONDS 3.0   /* hidden once older than this */
#define RN_LAP_SECONDS 2.0     /* shown while younger than this */
#define RN_HOLD_SECONDS 3.0    /* the lap clock holds the finished lap */

typedef struct { int furthest; double passed[RN_MARKS]; } RnCar;   /* ring by mark */
typedef struct {
    int option, split_live, split_red, lap_live, lap_best, laps_done;
    double split_value, split_since;
    double lap_value, lap_since, lap_from, own_best, previous;
} RnPlayer;
typedef struct {
    int active, event;
    double now, session_best;
    RnCar car[RN_CARS];
    RnPlayer player[RN_PLAYERS];
} RaceNotices;

typedef struct {
    int event, point_to_point, laps, cars;
    double dt;
    int have_progress;              /* 0: no marks, lap-end notices only */
    double progress[RN_CARS];
    unsigned char out[RN_CARS];     /* retired: never compared against */
    int players;
    struct { int car, option, lap_done, finished; } local[RN_PLAYERS];
} RnInput;
/* Estimate of T(other) - T(me) while `other` has not reached my mark; 0 = none.
 * The notice shows the opposite: behind is positive, seen as +7.13 in the original. */
typedef int (*RnGap)(void *context, int player, int me, int other, double *seconds);

/* What one player's HUD shows now. */
typedef struct {
    int split, split_red, lap, lap_best, hold;
    double split_seconds, split_age, lap_seconds, clock;
} RnView;

static inline void rn_reset(RaceNotices *n) { memset(n, 0, sizeof *n); }

/* Mark 0 is the start line; then 33 % and 66 % of each lap and the next line. */
static inline double rn_mark_at(int mark) {
    static const double part[3] = { 0, .33, .66 };
    return mark / 3 + part[mark % 3];
}
static inline int rn_final_mark(int point_to_point, int laps) {
    return 3 * (point_to_point || laps < 1 ? 1 : laps);
}
/* Records every mark newly passed; returns the new furthest one, else 0.
 * Mark 0 counts as passed from the start, so it never reports. */
static inline int rn_car_step(RnCar *c, double progress, int final, double now) {
    int was = c->furthest;
    if (!isfinite(progress)) return 0;
    while (c->furthest < final && progress >= rn_mark_at(c->furthest + 1))
        c->passed[++c->furthest % RN_MARKS] = now;
    return c->furthest > was ? c->furthest : 0;
}
static inline int rn_passed(const RnCar *c, int mark, double *time) {
    if (mark < 1 || mark > c->furthest || c->furthest - mark >= RN_MARKS) return 0;
    *time = c->passed[mark % RN_MARKS];
    return 1;
}
/* The best-placed other racer: the leader, or second when `me` leads. */
static inline int rn_rival(const RaceNotices *n, const RnInput *in, int me) {
    int best = -1;
    double best_time = 0;
    for (int k = 0; k < in->cars && k < RN_CARS; k++) {
        if (k == me || in->out[k]) continue;
        double time = 0;
        rn_passed(&n->car[k], n->car[k].furthest, &time);
        if (best < 0 || n->car[k].furthest > n->car[best].furthest ||
            (n->car[k].furthest == n->car[best].furthest &&
             (time < best_time || (time == best_time && in->progress[k] > in->progress[best])))) {
            best = k;
            best_time = time;
        }
    }
    return best;
}
/* A change while shown replaces the text only: timer and script carry on. */
static inline void rn_split_post(RnPlayer *p, double value, double now) {
    if (!p->split_live || now - p->split_since > RN_SPLIT_SECONDS) {
        p->split_live = 1;
        p->split_since = now;
        p->split_red = value > 0;
    }
    p->split_value = value;
}
static inline void rn_lap_done(RaceNotices *n, RnPlayer *p, int final) {
    double lap = n->now - p->lap_from;
    p->lap_from = n->now;
    if (!(lap > 0)) return;
    int first = !p->laps_done++;
    double previous = p->previous;
    p->previous = lap;
    if (first || lap < p->own_best) p->own_best = lap;
    if (n->session_best <= 0 || lap < n->session_best) n->session_best = lap;
    if (final) return;
    p->lap_live = 1;
    p->lap_since = n->now;
    p->lap_value = lap;
    p->lap_best = !first && lap <= p->own_best;
    if (p->option == RN_LAP_RECORD) rn_split_post(p, lap, n->now);
    else if (p->option == RN_BEST_LAP)
        rn_split_post(p, lap == n->session_best ? previous - n->session_best : lap - n->session_best, n->now);
    else if (p->option == RN_LAST_LAP && !first) rn_split_post(p, lap - previous, n->now);
}
/* One simulation tick of a running race. A new event or a restart clears first. */
static inline void rn_step(RaceNotices *n, const RnInput *in, RnGap gap, void *context) {
    if (!n->active || n->event != in->event) {
        rn_reset(n);
        n->active = 1;
        n->event = in->event;
    }
    if (isfinite(in->dt) && in->dt > 0 && in->dt <= 1) n->now += in->dt;
    int cars = in->cars < RN_CARS ? in->cars : RN_CARS;
    int final = rn_final_mark(in->point_to_point, in->laps);
    int reached[RN_CARS] = { 0 };
    for (int k = 0; in->have_progress && k < cars; k++)
        reached[k] = rn_car_step(&n->car[k], in->progress[k], final, n->now);
    for (int i = 0; i < in->players && i < RN_PLAYERS; i++) {
        RnPlayer *p = &n->player[i];
        int me = in->local[i].car;
        if (me < 0 || me >= RN_CARS) continue;
        p->option = in->local[i].option;
        if (p->option == RN_LEADER && me < cars && reached[me] && reached[me] < final) {
            int other = rn_rival(n, in, me), mark = reached[me];
            double mine = 0, theirs = 0, value = 0;
            if (other >= 0 && rn_passed(&n->car[me], mark, &mine)) {
                int known = 0;
                if (rn_passed(&n->car[other], mark, &theirs)) { value = mine - theirs; known = 1; }
                else if (gap) { known = gap(context, i, me, other, &value); value = -value; }
                /* Nothing is shown for a difference that would read as zero. */
                if (known && isfinite(value) && fabs(value) >= .00999) rn_split_post(p, value, n->now);
            }
        }
        if (in->local[i].lap_done && !in->point_to_point)
            rn_lap_done(n, p, in->local[i].finished || p->laps_done + 1 >= in->laps);
    }
}
static inline RnView rn_view(const RaceNotices *n, int player, int lap_info) {
    RnView v = { 0 };
    if (!n->active || player < 0 || player >= RN_PLAYERS) return v;
    const RnPlayer *p = &n->player[player];
    v.clock = n->now - p->lap_from;
    if (p->split_live && p->option != RN_OFF && n->now - p->split_since <= RN_SPLIT_SECONDS) {
        v.split = 1;
        v.split_red = p->split_red;
        v.split_seconds = p->split_value;
        v.split_age = n->now - p->split_since;
    }
    if (p->lap_live && lap_info) {
        double age = n->now - p->lap_since;
        v.lap_seconds = p->lap_value;
        v.lap_best = p->lap_best;
        v.lap = age < RN_LAP_SECONDS;
        v.hold = age < RN_HOLD_SECONDS;
    }
    return v;
}
#endif
