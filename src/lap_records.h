/* lap_records.h -- the player's best per track, for Quick Race's track list.
 *
 * GL-free (tools/lap_records_test.c). OpenUG2's own text file, laps.sav in the profile's folder;
 * the retail save's records are not read. The original keeps one entry per track and direction (0x502a50) and
 * shows the shortest time (0x502aa0), for drifting the highest score (0x502c50). A circuit's time is one lap,
 * any other course's the whole run. "track" lines are the ones upstream's laps.sav has. */
#ifndef OPENUG2_LAP_RECORDS_H
#define OPENUG2_LAP_RECORDS_H
#include <math.h>
#include <stdio.h>
#include <string.h>

#define LAP_RECORDS_MAX 320
#define LAP_RECORDS_MAGIC "openug2-laps 1"
typedef struct { int id, reverse, score; double best; } LapRecord;   /* best: seconds, or points when score is set */
typedef struct LapRecords_ { int n; LapRecord r[LAP_RECORDS_MAX]; } LapRecords;

static inline double lap_record(const LapRecords *l, int id, int reverse, int score) {   /* 0 when there is none */
    for (int i = 0; l && i < l->n; i++)
        if (l->r[i].id == id && l->r[i].reverse == !!reverse && l->r[i].score == !!score) return l->r[i].best;
    return 0;
}
static inline int lap_record_offer(LapRecords *l, int id, int reverse, int score, double best) {   /* 1 when it is a new record */
    if (id <= 0 || !isfinite(best) || (score ? best < 1 || best >= 1e9 : best < 1 || best >= 36000)) return 0;
    double old = lap_record(l, id, reverse, score);
    if (old > 0 && (score ? best <= old : best >= old)) return 0;
    int i = 0;
    while (i < l->n && !(l->r[i].id == id && l->r[i].reverse == !!reverse && l->r[i].score == !!score)) i++;
    if (i == LAP_RECORDS_MAX) return 0;
    if (i == l->n) l->n++;
    l->r[i] = (LapRecord){ id, !!reverse, !!score, best };
    return 1;
}

/* One race at a time: feed it every tick with the race clock; `crossed` = the player completed a lap on this tick.
 * Returns the race's best lap, or the whole run of a course without laps, on the tick it is finished, else 0. */
typedef struct { int done; double from, best; } LapTimer;
static inline double lap_timer_step(LapTimer *t, int racing, int crossed, int finished, int circuit, double elapsed) {
    if (!racing) { *t = (LapTimer){ 0 }; return 0; }
    if (t->done) return 0;
    if (circuit ? crossed : finished) {
        double s = elapsed - t->from;
        if (t->best <= 0 || s < t->best) t->best = s;
        t->from = elapsed;
    }
    t->done = !!finished;
    return finished ? t->best : 0;
}

int lap_records_save(const LapRecords *l, const char *path);   /* lap_records.c; 1 = the new file is in place */
/* 1 loaded, 0 no file, -1 not this kind of file (leave it alone). */
static inline int lap_records_load(LapRecords *l, const char *path) {
    memset(l, 0, sizeof *l);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[128], kind[16]; int id; double s;
    if (!fgets(line, sizeof line, f) || strncmp(line, LAP_RECORDS_MAGIC, sizeof LAP_RECORDS_MAGIC - 1)) { fclose(f); return -1; }
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%15s %d %lf", kind, &id, &s) != 3) continue;
        int score = !strncmp(kind, "score", 5);
        if (!score && strncmp(kind, "track", 5)) continue;
        lap_record_offer(l, id, !strcmp(kind + 5, "-reverse"), score, s);
    }
    fclose(f);
    return 1;
}
#endif
