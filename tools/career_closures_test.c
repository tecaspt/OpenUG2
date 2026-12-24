/* Career road closures against the installed game data (docs/parity/CAREER-CLOSURES.md): placement and
 * quad counts per stage, visibility rows, two drive-through segments, racer routing, the old-save check and
 * that no shop, lot or event start loses its route. Skips (77) without the data.
 * ai.c is included for its static road chooser. Usage: career_closures_test dataroot */
#include <assert.h>
#include "../src/ai.c"
#include "career.h"
#include "career_closures.h"
#include "world.h"
#include "world_collision.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); \
    putchar('\n'); failures++; } } while (0)

static const int EVENTS[] = {-2, -3, -4, -5, -6, -1 /* stage 5 and no career */, 4001 /* a race */};
static CareerData cd;

typedef struct { const WGSelection *s; int active; uint32_t seen[512]; } Count;
static int count_member(const WGMember *m, void *ctx) {
    Count *c = ctx;
    if (wg_career_stage(m->group_name) < 0 || !wg_selection_visible(c->s, m->section, m->instance)) return 1;
    uint32_t key = (uint32_t)m->section << 16 | m->instance;
    for (int i = 0; i < c->active; i++) if (c->seen[i] == key) return 1;
    assert(c->active < 512);
    c->seen[c->active++] = key;
    return 1;
}

static void placements(const WGTable *table, int group) {
    static const int want[] = {33, 33, 19, 16, 8, 0, 0};
    for (int e = 0; e < 7; e++) {
        WGSelection s;
        CHECK(wg_selection_open(table, EVENTS[e], group, &s), "selection %d", EVENTS[e]);
        static Count c;
        memset(&c, 0, sizeof c);
        c.s = &s;
        CHECK(wg_visit(table, count_member, &c), "visit");
        CHECK(c.active == want[e], "event %d: %d placements, want %d", EVENTS[e], c.active, want[e]);
        /* rows of the report: stages 0-3, stage 2 only, stage 4 only */
        const int stage = EVENTS[e] <= -2 ? -2 - EVENTS[e] : -1;
        for (int row = 100; row <= 105; row++)
            CHECK(!!wg_selection_visible(&s, 1718, (unsigned)row) == (stage >= 0 && stage <= 3),
                  "1718/%d event %d", row, EVENTS[e]);
        CHECK(!!wg_selection_visible(&s, 304, 114) == (stage == 2), "304/114 event %d", EVENTS[e]);
        for (int row = 39; row <= 42; row++)
            CHECK(!!wg_selection_visible(&s, 904, (unsigned)row) == (stage == 4), "904/%d event %d", row, EVENTS[e]);
        free(s.items);
    }
}

typedef struct { const WGSelection *s; int rows, shown, other; uint32_t seen[1024]; } Beams;
static int beam_member(const WGMember *m, void *ctx) {
    Beams *b = ctx;
    if (!wg_marker_group(m->group_name)) return 1;
    uint32_t key = (uint32_t)m->section << 16 | m->instance;
    for (int i = 0; i < b->rows; i++) if (b->seen[i] == key) return 1;
    assert(b->rows < 1024);
    b->seen[b->rows++] = key;
    b->shown += wg_selection_visible(b->s, m->section, m->instance);
    b->other += !!(wg_selection_find(b->s, m->section, m->instance)->membership & (WG_OTHER | WG_EVENT));
    return 1;
}

/* Shop beams and lamps: one marker group stands in career free roam, none elsewhere; the closures do not move it. */
static void markers(const WGTable *table) {
    static const struct { int active, race, stage, owns, group, rows; } want[] = {
        {0, -1, 0, 0, WG_MARKERS_NONE, 0},      {0, -1, 5, 1, WG_MARKERS_NONE, 0},
        {1, 7, 0, 1, WG_MARKERS_NONE, 0},       {1, 7, 3, 1, WG_MARKERS_NONE, 0},
        {1, -1, 0, 0, WG_MARKERS_STAGE0A, 2},   {1, -1, 0, 1, WG_MARKERS_STAGE0, 5},
        {1, -1, 1, 1, WG_MARKERS_FREE_ROAM, 54}, {1, -1, 4, 1, WG_MARKERS_FREE_ROAM, 54},
        {1, -1, 5, 1, WG_MARKERS_FREE_ROAM, 54},
    };
    for (size_t i = 0; i < sizeof want / sizeof *want; i++) {
        int group = career_marker_group(want[i].active, want[i].race, want[i].stage, want[i].owns);
        CHECK(group == want[i].group, "state %zu: marker group %d, want %d", i, group, want[i].group);
        WGSelection s;
        CHECK(wg_selection_open(table, career_closure_event(want[i].active, want[i].race, want[i].stage), group, &s), "state %zu", i);
        static Beams b;
        memset(&b, 0, sizeof b);
        b.s = &s;
        CHECK(wg_visit(table, beam_member, &b), "visit");
        CHECK(b.shown == want[i].rows, "state %zu: %d of %d rows, want %d", i, b.shown, b.rows, want[i].rows);
        CHECK(!b.other, "state %zu: %d marker rows also in another group", i, b.other);
        free(s.items);
    }
    WGSelection s;
    CHECK(!wg_selection_open(table, -1, WG_MARKERS_COUNT, &s) && !wg_selection_open(table, -1, -1, &s), "bad marker group");
}

static void scene_free(N2Scene *s) {
    for (int k = 0; k < s->count; k++) { free(s->meshes[k].verts); free(s->meshes[k].idx);
        free(s->meshes[k].wall_verts); free(s->meshes[k].wall_idx); }
    free(s->meshes);
    *s = (N2Scene){0};
}

/* Drives a-b at road height z over the event's packed walls; returns 1 when the car gets past b's side. */
static int drive(const UG2TrackCollision *data, int event, int traffic, const float a[2], const float b[2], float z) {
    /* only the polygons near the segment */
    UG2TrackCollision near = *data;
    near.polygons = malloc(data->count * sizeof *near.polygons);
    near.count = 0;
    for (size_t k = 0; k < data->count; k++) {
        const float *p = data->polygons[k].corners[0];
        if (hypotf(p[0] - a[0], p[1] - a[1]) < 200) near.polygons[near.count++] = data->polygons[k];
    }
    N2Scene scene = {0};
    assert(wce_bun(&scene, &near, 1, event));
    free(near.polygons);
    /* the ground grid needs a road under the whole drive */
    scene.meshes = realloc(scene.meshes, (size_t)(scene.count + 1) * sizeof *scene.meshes);
    N2Mesh road = {0};
    road.verts = calloc(20, sizeof *road.verts);
    road.idx = malloc(6 * sizeof *road.idx);
    const float q[4][2] = {{-250, -250}, {250, -250}, {250, 250}, {-250, 250}};
    for (int v = 0; v < 4; v++) {
        road.verts[v * 5] = a[0] + q[v][0]; road.verts[v * 5 + 1] = a[1] + q[v][1]; road.verts[v * 5 + 2] = z;
    }
    memcpy(road.idx, (uint16_t[]){0, 1, 2, 0, 2, 3}, 6 * sizeof *road.idx);
    road.nverts = 4; road.nidx = 6; road.cat = N2_ROAD; road.scen = N2_SC_TERRAIN;
    scene.meshes[scene.count++] = road;
    scene.cap = scene.count;
    float (*bounds)[4] = malloc((size_t)scene.count * sizeof *bounds);
    float (*obst)[4] = malloc((size_t)scene.count * sizeof *obst);
    float (*obz)[2] = malloc((size_t)scene.count * sizeof *obz);
    int *src = malloc((size_t)scene.count * sizeof *src);
    for (int k = 0; k < scene.count; k++) {
        const N2Mesh *m = scene.meshes + k;
        float *q = bounds[k];
        q[0] = q[1] = 1e30f; q[2] = q[3] = -1e30f;
        for (int v = 0; v < m->nverts; v++) {
            q[0] = fminf(q[0], m->verts[v * 5]); q[1] = fminf(q[1], m->verts[v * 5 + 1]);
            q[2] = fmaxf(q[2], m->verts[v * 5]); q[3] = fmaxf(q[3], m->verts[v * 5 + 1]);
        }
    }
    WGroundGrid grid = {0};
    assert(world_ground_grid_build(&grid, &scene, (const float (*)[4])bounds));
    world_ground_grid_activate(&grid);
    int n = phys_collect_walls(&scene, obst, src, obz, scene.count);
    phys_wall_index_build((const float (*)[4])obst, (const float (*)[2])obz, n);
    static const float bb[6] = {-1.97f, -.94f, 0, 1.97f, .94f, 1.37f};
    float dx = b[0] - a[0], dy = b[1] - a[1], len = hypotf(dx, dy);
    float pos[3] = {a[0], a[1], z}, vel[2] = {.4f * dx / len, .4f * dy / len}, heading = atan2f(dy, dx);
    g_phys_pass_closures = traffic;
    for (int t = 0; t < (int)(len / .4f) + 1; t++) {
        float old[3] = {pos[0], pos[1], pos[2]};
        pos[0] += vel[0]; pos[1] += vel[1];
        int rails = 0;
        world_body_walls_move(&scene, old, pos, vel, heading, bb, z + .05f, z + bb[5], 0,
            (const float (*)[4])obst, (const float (*)[2])obz, n, src, NULL, 0, NULL, &rails);
    }
    g_phys_pass_closures = 0;
    int passed = ((pos[0] - a[0]) * dx + (pos[1] - a[1]) * dy) / len > len - 1;
    phys_wall_index_build(NULL, NULL, 0);
    world_ground_grid_activate(NULL);
    world_ground_grid_free(&grid);
    free(bounds); free(obst); free(obz); free(src);
    scene_free(&scene);
    return passed;
}

static void collision(const UG2TrackCollision *data) {
    static const int want[] = {50, 50, 23, 20, 14, 0, 0};
    for (int e = 0; e < 7; e++) {
        N2Scene s = {0};
        CHECK(wce_bun(&s, data, 1, EVENTS[e]), "wce_bun %d", EVENTS[e]);
        int n = 0;
        for (int k = 0; k < s.count; k++) n += s.meshes[k].career_closure;
        CHECK(n == want[e], "event %d: %d quads, want %d", EVENTS[e], n, want[e]);
        scene_free(&s);
    }
    static const float south[2][2] = {{1601.2f, -913.8f}, {1597.3f, -933.5f}};
    static const float west[2][2] = {{-513, -1901}, {-533, -1901}};
    for (int e = 0; e < 6; e++) {
        const int stage = EVENTS[e] <= -2 ? -2 - EVENTS[e] : -1;
        int got = drive(data, EVENTS[e], 0, south[0], south[1], 34.5f);
        CHECK(got == !(stage >= 0 && stage <= 3), "south exit, event %d: player passed=%d", EVENTS[e], got);
        CHECK(drive(data, EVENTS[e], 1, south[0], south[1], 34.5f), "south exit, event %d: traffic", EVENTS[e]);
        got = drive(data, EVENTS[e], 0, west[0], west[1], 3.7f);
        CHECK(got == (stage != 4), "stage-4 road, event %d: player passed=%d", EVENTS[e], got);
        CHECK(drive(data, EVENTS[e], 1, west[0], west[1], 3.7f), "stage-4 road, event %d: traffic", EVENTS[e]);
    }
}

/* A fork: straight on crosses a closure, the side road does not. */
static void racers(void) {
    float xy[] = {0, 0, 10, 0, 20, 0, 18, 6};
    int next[] = {1, 2, -1, -1};
    AiRoadNet roads = {.xy = xy, .next = next, .n = 4};
    CdBarrier line = {15, -3, 15, 3, 1u << 0};
    AiTrafficWorld w = {.closed = &line, .nclosed = 1, .closed_bit = 1u << 0};
    int traffic = traffic_next(&roads, &w, NULL, 1, 0, 0, 0, NULL, 0, NULL, 0);
    int racer = traffic_next(&roads, &w, NULL, 1, 0, 0, 0, NULL, 0, NULL, 1);
    CHECK(traffic == 2, "traffic takes the straight road, got %d", traffic);
    CHECK(racer != 2, "racer turns away, got %d", racer);
    w.closed_bit = 1u << 1;
    racer = traffic_next(&roads, &w, NULL, 1, 0, 0, 0, NULL, 0, NULL, 1);
    CHECK(racer == 2, "another stage: straight on, got %d", racer);
}

static int zone_goal(uint32_t hash, GpsRetailPoint *g) {
    int z = cd_find_zone(&cd, hash);
    if (z < 0) return 0;
    *g = cd.zone[z].gps[0] || cd.zone[z].gps[1]
        ? (GpsRetailPoint){(float)cd.zone[z].gps[0], (float)cd.zone[z].gps[1], (float)cd.zone[z].gps[2]}
        : (GpsRetailPoint){cd.zone[z].cx, cd.zone[z].cy, 15};
    return 1;
}
static int reaches(const GpsRetailNetwork *n, GpsRetailPoint a, GpsRetailPoint b) {
    GpsRetailRoute r = {0};
    int ok = gps_retail_branch_search(n, a, b, 0, &r, NULL);
    gps_retail_route_free(&r);
    return ok;
}

static void routes(GpsRetailNetwork *n) {
    const GpsRetailPoint spawn = {1709, -876, 23.7f}, lot = {-723, -913, 17};
    for (int stage = 0; stage <= 4; stage++) {
        static GpsRetailPoint goal[CD_MAX_RACES + CD_MAX_SHOPS];
        static const char *name[CD_MAX_RACES + CD_MAX_SHOPS];
        int ng = 0;
        CareerState st = {0};
        st.stage = stage;
        for (int i = 0; i < cd.nshop; i++)
            if (cr_shop_open(&st, &cd, i) && zone_goal(cd.shop[i].zone_hash, &goal[ng])) name[ng++] = cd.shop[i].name;
        int nshops = ng;
        for (int i = 0; i < cd.nrace; i++)
            if (cd.race[i].stage == stage && zone_goal(cd.race[i].locator_hash, &goal[ng])) name[ng++] = cd.race[i].name;
        static char open[CD_MAX_RACES + CD_MAX_SHOPS][3];
        for (int i = 0; i < ng; i++) {
            open[i][0] = (char)reaches(n, spawn, goal[i]);
            open[i][1] = stage ? (char)reaches(n, lot, goal[i]) : 0;
            open[i][2] = (char)reaches(n, goal[i], lot);
        }
        GpsRetailBarrier b[CD_MAX_BARRIERS];
        int nb = 0;
        for (int i = 0; i < cd.nbarrier; i++)
            if (cd.barrier[i].stages >> stage & 1)
                b[nb++] = (GpsRetailBarrier){cd.barrier[i].x0, cd.barrier[i].y0, cd.barrier[i].x1, cd.barrier[i].y1};
        CHECK(nb && gps_retail_set_barriers(n, b, (size_t)nb), "stage %d closures", stage);
        int kept = 0, had = 0;
        for (int i = 0; i < ng; i++) {
            const GpsRetailPoint from[3] = {spawn, lot, goal[i]}, to[3] = {goal[i], goal[i], lot};
            for (int q = 0; q < 3; q++) {
                if (!open[i][q]) continue;
                int ok = reaches(n, from[q], to[q]);
                had++; kept += ok;
                CHECK(ok, "stage %d %s: %s lost", stage, name[i],
                      q == 0 ? "from the airport" : q == 1 ? "from the lot" : "back to the lot");
            }
        }
        gps_retail_set_barriers(n, b, 0);
        printf("stage %d: %d shops, %d events, %d/%d routes kept\n", stage, nshops, ng - nshops, kept, had);
    }
}

/* Old saves: a shop that opens later stands in a district that is closed at stage 0. */
static void shut_in(GpsRetailNetwork *n) {
    const float airport[3] = {1709, -876, 23.7f};
    CHECK(!career_pose_shut_in(n, &cd, 0, airport), "airport");
    int found = 0, later = 0;
    for (int i = 0; i < cd.nshop; i++) {
        GpsRetailPoint g;
        if (cd.shop[i].open_stage < 1 || cd.shop[i].open_stage > 4 || !zone_goal(cd.shop[i].zone_hash, &g)) continue;
        const float p[3] = {g.x, g.y, g.z};
        later++;
        found += career_pose_shut_in(n, &cd, 0, p);
        CHECK(!career_pose_shut_in(n, &cd, 5, p), "stage 5 is open");
    }
    printf("shut in at stage 0: %d of %d later shops\n", found, later);
    CHECK(found > 0, "no pose is ever shut in");
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s dataroot\n", argv[0]); return 2; }
    char path[1100];
    long len = 0, slen = 0;
    snprintf(path, sizeof path, "%s/TRACKS/L4RA.BUN", argv[1]);
    unsigned char *companion = n2_read_file(path, &len);
    snprintf(path, sizeof path, "%s/TRACKS/STREAML4RA.BUN", argv[1]);
    unsigned char *stream = companion ? n2_read_file(path, &slen) : NULL;
    if (!stream) { puts("career_closures_test: SKIP (no data)"); return 77; }
    WGTable table;
    UG2TrackGroups activation = {0};
    UG2TrackCollision data = {0};
    assert(wg_open_file(companion, (size_t)len, &table));
    assert(ug2_track_groups_read(companion, (size_t)len, &activation));
    assert(ug2_track_collision_read(stream, (size_t)slen, &activation, NULL, &data));
    for (int group = WG_MARKERS_NONE; group < WG_MARKERS_COUNT; group++) placements(&table, group);
    markers(&table);
    collision(&data);
    racers();
    assert(cd_load(&cd, argv[1]));
    GpsRetailNetwork n = {0};
    snprintf(path, sizeof path, "%s/TRACKS/ROUTESL4RA/RoutesFreeRoam.bin", argv[1]);
    assert(gps_retail_load(&n, path));
    routes(&n);
    shut_in(&n);
    gps_retail_free(&n);
    ug2_track_collision_free(&data);
    free(companion); free(stream);
    printf("career_closures_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
