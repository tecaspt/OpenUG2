/* Free-roam GPS against the retail captures: career road closures, start directions, connection cost,
 * zone goals, lookahead and re-solving. Reads the installed game data; skips (77) without it.
 * Usage: gps_career_test dataroot circuit_poses.csv [lot_drive_poses.csv]
 * CSV rows are frame,x,y,z,retail_arrow_deg. GPS_REPLAY_LOG=1 prints the frames. */
#define GPS_MARKER_NO_GPU
#include "career_data.h"
#include "gps_marker.h"
#include "gps_retail.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); \
    putchar('\n'); failures++; } } while (0)

static const GpsRetailPoint spawn = {1695.1f, -883.6f, 23.9f};
static const GpsRetailPoint lot = {-723, -913, 17}, circuit = {719, -505, 11};
static CareerData cd;

static int close_stage(GpsRetailNetwork *n, int stage) {
    GpsRetailBarrier b[CD_MAX_BARRIERS];
    int count = 0;
    for (int i = 0; stage >= 0 && i < cd.nbarrier; i++)
        if (cd.barrier[i].stages >> stage & 1)
            b[count++] = (GpsRetailBarrier){cd.barrier[i].x0, cd.barrier[i].y0, cd.barrier[i].x1, cd.barrier[i].y1};
    CHECK(gps_retail_set_barriers(n, b, (size_t)count), "set barriers");
    return count;
}

static int has_goal(GpsRetailPoint g) {
    for (int i = 0; i < cd.nzone; i++)
        if (cd.zone[i].gps[0] == (int)g.x && cd.zone[i].gps[1] == (int)g.y && cd.zone[i].gps[2] == (int)g.z)
            return 1;
    return 0;
}

static float xy[2 * 8193];
static int path[8193];
static int to_polyline(const GpsRetailRoute *r) {
    int n = (int)r->count;
    if (n < 2 || n > 8192) return 0;
    for (int i = 0; i < n; i++) { xy[2 * i] = r->points[i].x; xy[2 * i + 1] = r->points[i].y; }
    for (int i = 0; i < n; i++) path[i] = i;
    return n;
}

static void routes(GpsRetailNetwork *n) {
    static const struct { const char *name; GpsRetailPoint goal; float cost; } want[] = {
        {"lot", {-723, -913, 17}, 3436.4f}, {"circuit", {719, -505, 11}, 1633.4f}};
    for (int i = 0; i < 2; i++) {
        GpsRetailRoute r = {0};
        CHECK(gps_retail_branch_search(n, spawn, want[i].goal, 0, &r, NULL), "%s: no route", want[i].name);
        CHECK(fabsf(r.cost - want[i].cost) < 1, "%s: cost %.2f", want[i].name, r.cost);
        CHECK(r.count > 10 && r.points[10].y > spawn.y + 20, "%s: does not start north", want[i].name);
        printf("%s: cost %.2f, %zu points\n", want[i].name, r.cost, r.count);
        gps_retail_route_free(&r);
    }
}

/* Career closures on, off, changed; with none (no career) retail's own search leaves to the south. */
static void stages(GpsRetailNetwork *n) {
    static const int count[] = {11, 11, 5, 4, 5, 0};
    for (int s = 0; s < 6; s++) { int got = close_stage(n, s); CHECK(got == count[s], "stage %d: %d closures", s, got); }
    for (int pass = 0; pass < 2; pass++) {
        GpsRetailRoute r = {0};
        CHECK(close_stage(n, -1) == 0, "no career has closures");
        CHECK(gps_retail_branch_search(n, spawn, lot, 0, &r, NULL), "no career: no route");
        CHECK(fabsf(r.cost - 3008.6f) < 1 && r.count > 10 && r.points[10].y < spawn.y - 20,
              "no career: cost %.2f", r.cost);
        gps_retail_route_free(&r);
        close_stage(n, 0);
        routes(n);
    }
}

/* Each start direction is used when it is the shorter one: goals a few roads north and south. */
static void seeds(GpsRetailNetwork *n) {
    GpsRetailPoint goal[2];
    for (int i = 0; i < 2; i++) {
        GpsRetailRoute r = {0};
        close_stage(n, i ? -1 : 0);    /* stage 0 leaves to the north, open roads to the south */
        CHECK(gps_retail_branch_search(n, spawn, lot, 0, &r, NULL) && r.count > 10, "seed %d: no route", i);
        goal[i] = r.count > 10 ? r.points[10] : spawn;
        gps_retail_route_free(&r);
    }
    close_stage(n, -1);
    for (int i = 0; i < 2; i++) {
        GpsRetailRoute r = {0};
        CHECK(gps_retail_branch_search(n, spawn, goal[i], 0, &r, NULL) && r.count > 3 && r.cost < 500,
              "seed %d: cost %.1f, %zu points", i, r.cost, r.count);
        if (r.count > 3)
            CHECK((r.points[3].y - spawn.y) * (i ? -1 : 1) > 0, "seed %d: wrong start direction", i);
        gps_retail_route_free(&r);
    }
}

static void fixtures(GpsRetailNetwork *n) {
    static const float f[][4] = { /* x, y, z, retail arrow */
        {1695.1f, -883.6f, 23.9f, 73.7f},   {1709.2f, -869.1f, 23.8f, 79.3f},
        {1731.9f, -792.1f, 23.75f, 84.2f},  {1628.0f, -420.5f, 32.81f, 141.5f},
        {1179.2f, -257.2f, 17.7f, -176.0f}, {716.1f, -476.7f, 12.74f, -149.2f},
        {570.3f, -491.3f, 17.0f, -130.1f},  {407.6f, -661.2f, 15.36f, -158.4f},
        {-98.7f, -610.0f, 16.39f, 159.6f},  {-358.6f, -669.7f, 18.58f, -178.7f},
        {-583.8f, -696.1f, 17.72f, -109.1f}};
    close_stage(n, 0);
    /* One route from the spawn, progress carried along the drive. */
    GpsRetailRoute r = {0};
    GpsRouteState s = {0};
    int got = gps_retail_branch_search(n, spawn, lot, 0, &r, NULL) ? to_polyline(&r) : 0;
    CHECK(got > 1, "fixtures: no route");
    for (size_t i = 0; got > 1 && i < sizeof f / sizeof f[0]; i++) {
        GpsRetailPoint at = {f[i][0], f[i][1], f[i][2]};
        if (i == 4) {   /* the car leaves the first route on this drive and it is solved again here */
            gps_retail_route_free(&r);
            s = (GpsRouteState){0};
            got = gps_retail_branch_search(n, (GpsRetailPoint){1198.5f, -255.5f, 17.7f}, lot, 0, &r, NULL)
                      ? to_polyline(&r) : 0;
            CHECK(got > 1, "fixtures: no second route");
            if (got < 2) break;
        }
        GpsRouteSample q;
        CHECK(gps_route_sample(&s, xy, got, path, got, at.x, at.y, &q), "fixture %zu: no sample", i);
        float deg = atan2f(q.y - at.y, q.x - at.x) * 180 / 3.14159265f;
        float error = remainderf(deg - f[i][3], 360);
        printf("fixture %zu: retail %.1f port %.1f\n", i, f[i][3], deg);
        CHECK(fabsf(error) <= 5, "fixture %zu: off by %.1f", i, error);
    }
    gps_retail_route_free(&r);
}

/* The game's loop over a captured drive: solve, sample, solve again on leaving the route. Returns the
 * percentage of recorded-arrow frames within 15 degrees, or -1 without the file. The captures carry no
 * frame times, so no speed is derived: the lookahead is the 100 m floor (rules() covers the speed term). */
static float replay(GpsRetailNetwork *n, const char *csv, GpsRetailPoint goal, int first, int last) {
    FILE *f = fopen(csv, "r");
    if (!f) return -1;
    static float X[9000], Y[9000], Z[9000], R[9000];
    static int F[9000], has[9000];
    int m = 0;
    char line[512];
    while (m < 9000 && fgets(line, sizeof line, f)) {
        int frame; float x, y, z, a;
        int k = sscanf(line, "%d,%f,%f,%f,%f", &frame, &x, &y, &z, &a);
        if (k < 4 || frame < first || frame > last) continue;
        F[m] = frame; X[m] = x; Y[m] = y; Z[m] = z; has[m] = k == 5; R[m] = k == 5 ? a : 0; m++;
    }
    fclose(f);
    GpsRetailRoute r = {0};
    GpsRouteState s = {0};
    int need = 1, was_on = 0, got = 0, ok = 0, total = 0, solves = 0;
    const int log = getenv("GPS_REPLAY_LOG") != NULL;
    for (int i = 0; i < m; i++) {
        GpsRetailPoint at = {X[i], Y[i], Z[i]};
        if (need) {
            gps_retail_route_free(&r);
            got = gps_retail_branch_search(n, at, goal, 0, &r, NULL) ? to_polyline(&r) : 0;
            need = was_on = 0; solves++;
            s = (GpsRouteState){0}; s.solve_x = at.x; s.solve_y = at.y;
        }
        GpsRouteSample q;
        float mx = at.x - s.solve_x, my = at.y - s.solve_y;
        if (got < 2 || !gps_route_sample(&s, xy, got, path, got, at.x, at.y, &q)) {
            need = mx * mx + my * my > 25;
            total += has[i];
            continue;
        }
        if (has[i]) {
            float deg = atan2f(q.y - at.y, q.x - at.x) * 180 / 3.14159265f;
            float error = remainderf(deg - R[i], 360);
            total++; ok += fabsf(error) <= 15;
            if (log) printf("P %d %.1f %.1f retail %.1f port %.1f\n", F[i], at.x, at.y, R[i], deg);
        }
        if (gps_retail_on_route(n, &r, at, 5)) was_on = 1;
        else need = was_on || mx * mx + my * my > 25;
    }
    gps_retail_route_free(&r);
    float percent = total ? 100.f * ok / total : 0;
    printf("replay %s: %d/%d within 15 deg (%.1f%%), %d solves\n", csv, ok, total, percent, solves);
    return percent;
}

static void rules(void) {
    GpsRetailPoint g = {0, 0, 10};
    CHECK(gps_retail_arrived((GpsRetailPoint){29, 0, 13}, g), "inside 30 m");
    CHECK(!gps_retail_arrived((GpsRetailPoint){31, 0, 10}, g), "outside 30 m");
    CHECK(!gps_retail_arrived((GpsRetailPoint){0, 0, 14.5f}, g), "other deck");
    const float line[] = {0, 0, 1000, 0};
    const int p[] = {0, 1};
    const float speed[] = {0, 40, 100}, ahead[] = {100, 100, 150};
    for (int i = 0; i < 3; i++) {
        GpsRouteState s = {.speed = speed[i]};
        GpsRouteSample q;
        CHECK(gps_route_sample(&s, line, 2, p, 2, 0, 0, &q) && fabsf(q.x - ahead[i]) < .01f, "lookahead %g", speed[i]);
    }
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s dataroot circuit_poses.csv [lot_poses.csv]\n", argv[0]); return 2; }
    rules();
    char file[1024];
    snprintf(file, sizeof file, "%s/TRACKS/ROUTESL4RA/RoutesFreeRoam.bin", argv[1]);
    GpsRetailNetwork n = {0};
    if (!cd_load(&cd, argv[1]) || !gps_retail_load(&n, file)) {
        printf("SKIP gps_career_test: no game data at %s\n", argv[1]);
        return failures ? 1 : 77;
    }
    CHECK(has_goal(lot), "no zone with the car lot goal");
    CHECK(has_goal(circuit), "no zone with the circuit goal");
    stages(&n);
    seeds(&n);
    fixtures(&n);
    close_stage(&n, 0);
    const struct { const char *csv; GpsRetailPoint goal; int first, last; float least; } drive[] = {
        {argv[2], circuit, 2846, 4419, 96}, {argc > 3 ? argv[3] : "", lot, 1903, 3579, 98}};
    for (int i = 0; i < 2; i++) {
        float percent = replay(&n, drive[i].csv, drive[i].goal, drive[i].first, drive[i].last);
        if (percent < 0) { printf("drive %d: capture not present, not compared\n", i); continue; }
        CHECK(percent >= drive[i].least, "drive %d: %.1f%%", i, percent);
    }
    gps_retail_free(&n);
    printf("gps_career_test: %s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
