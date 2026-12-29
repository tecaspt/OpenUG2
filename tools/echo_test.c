/* Echo graphs, zones, map and fade (src/echo.h); with a data folder also against the installed files. */
#undef NDEBUG
#include "echo.h"
#include <assert.h>
#include <stdio.h>

static unsigned char *slurp(const char *root, const char *name, long *n) {
    char path[1024]; snprintf(path, sizeof path, "%s/%s", root, name);
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f);
    unsigned char *d = malloc((size_t)*n + 1); assert(d && fread(d, 1, (size_t)*n, f) == (size_t)*n); fclose(f);
    return d;
}
static void be(unsigned char *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void le(unsigned char *p, uint32_t v) { p[3] = v >> 24; p[2] = v >> 16; p[1] = v >> 8; p[0] = v; }
static void lf(unsigned char *p, float f) { uint32_t u; memcpy(&u, &f, 4); le(p, u); }
static EchoMemory mem;

/* input -> plain delay of 16 ms -> both lanes through a splitter; the edges come in the wrong order */
static void graph(void) {
    unsigned char d[0x38 + 4 + 8 + 4 + 24] = {'F','X',11}; EchoGraph g; float l, r;
    be(d + 4, sizeof d); be(d + 12, 3); be(d + 0x24, 2);
    d[0x3c] = 7; d[0x41] = 16;
    d[0x44] = 9; d[0x45] = 0x21;
    be(d + 0x48, 1); be(d + 0x4c, 2); d[0x50] = 1; d[0x51] = 1;
    be(d + 0x54, 0); be(d + 0x58, 1); d[0x5c] = 1; d[0x5d] = 1;
    assert(echo_graph_read(d, sizeof d, ECHO_RATE, &g) && g.nodes == 3 && g.delays == 1);
    int n = g.node[1].length; assert(n == 752);
    memset(&mem, 0, sizeof mem);
    for (int i = 0; i <= n; i++) { echo_step(&g, &mem, i ? 0 : 1, &l, &r); assert(l == r && l == (i == n ? 1.0f : 0.0f)); }
    for (size_t cut = 0; cut < sizeof d; cut++) assert(!echo_graph_read(d, cut, ECHO_RATE, &g));
    be(d + 0x4c, 9); assert(!echo_graph_read(d, sizeof d, ECHO_RATE, &g)); be(d + 0x4c, 2);
    be(d + 0x54, 1); assert(!echo_graph_read(d, sizeof d, ECHO_RATE, &g));    /* a loop */
}
static void fade(void) {
    EchoMap m = {0}; EchoFade f = {.places = ECHO_PLACES_BUILTIN};
    float xy[8] = {0,0, 10,0, 10,10, 0,10};
    EchoZone z = {ECHO_TUNNEL, 4, 5, {0,0,10,10}, xy};
    unsigned short node[2][4] = {{1,1,1,1}, {0,0,0,0}};
    struct { int place, level; } row[1] = {{ECHO_CITY_DENSE, 0}};
    m.zone = &z; m.zones = 1; m.bounds[2] = m.bounds[3] = 100; m.node = node; m.nodes = 2; m.rows = 1;
    m.row = (void *)row;
    assert(echo_zone_at(&m, 5, 5, 4) == ECHO_TUNNEL && echo_zone_at(&m, 5, 5, 6) == -1 && echo_zone_at(&m, 11, 5, 4) == -1);
    z.ceiling = 0; assert(echo_zone_at(&m, 5, 5, 600) == ECHO_TUNNEL);
    for (int i = 0; i < 60; i++) echo_fade_tick(&f, &m, 50, 50, 0, 1/60.0f);
    assert(f.place == ECHO_CITY_DENSE && !f.phase && fabsf(f.level - echo_gain(-1200)) < 1e-6f);
    float last = f.level; int swapped = 0;
    for (int i = 0; i < 60; i++) {                      /* into the tunnel: down to nothing, then up */
        echo_fade_tick(&f, &m, 5, 5, 0, 1/60.0f);
        if (!swapped && f.place == ECHO_TUNNEL) { swapped = i; assert(last < .05f); last = 0; }
        assert(swapped ? f.level >= last - 1e-6f : f.level <= last + 1e-6f); last = f.level;
    }
    assert(swapped >= 7 && swapped <= 10 && f.level == 1);
    for (int i = 0; i < 60; i++) echo_fade_tick(&f, &m, 50, 50, 0, 1/60.0f);
    assert(f.place == ECHO_CITY_DENSE && fabsf(f.level - echo_gain(-1200)) < 1e-6f);
    unsigned char t[24 * ECHO_PLACES] = {0}; EchoPlace p[ECHO_PLACES] = ECHO_PLACES_BUILTIN;
    for (int i = 0; i < ECHO_PLACES; i++) { le(t + 24*i, (uint32_t)-100); le(t + 24*i + 8, (uint32_t)-100); le(t + 24*i + 16, 50); le(t + 24*i + 20, 40); }
    assert(echo_places_read(t, p) && p[11].level == -100 && p[11].out == 50 && p[11].in == 40);
    t[4] = 1; p[0].level = 7; assert(!echo_places_read(t, p) && p[0].level == 7 && !echo_places_read(NULL, p));
}
static void zone_bytes(void) {
    unsigned char d[8 + 100] = {0}; EchoMap m;
    le(d, 0x3414a); le(d + 4, 100); unsigned char *r = d + 8;
    le(r, 6); lf(r + 20, 9); lf(r + 40, 10); lf(r + 44, 10); r[64] = 4; r[66] = 100;
    lf(r + 76, 10); lf(r + 84, 10); lf(r + 88, 10); lf(r + 96, 10);
    echo_map_load(&m, NULL, 0, d, sizeof d);
    assert(m.zones == 1 && echo_zone_at(&m, 5, 5, 0) == ECHO_TUNNEL_SMALL && echo_zone_at(&m, 5, 5, 10) == -1); echo_map_free(&m);
    r[66] = 104; echo_map_load(&m, NULL, 0, d, sizeof d); assert(!m.zones); echo_map_free(&m);
}
static void installed(const char *root) {
    /* sum over time and energy of the answer to one click, right and left, from a separate reading of the files */
    static const struct { int place; float right[2], left[2]; } want[] = {
        {ECHO_ALLEY, {1.000000f, .204918f}, {1.000000f, .221607f}}, {ECHO_SHOW_BASS, {.960061f, .009838f}, {.960061f, .009838f}},
        {ECHO_SHOW_BASS2, {1.256936f, .097972f}, {1.256936f, .097973f}}, {ECHO_SHOW_SMALL, {.180417f, .332736f}, {.180417f, .332736f}},
        {ECHO_CITY_DENSE, {.999931f, .035211f}, {.999544f, .035211f}}, {ECHO_CITY_OPEN, {.999998f, .204918f}, {.999998f, .204918f}},
        {ECHO_GARAGE, {.800473f, .218753f}, {.800473f, .218753f}}, {ECHO_HILLS, {.862732f, .944367f}, {.862732f, .944367f}},
        {ECHO_HILLS_CLOSE, {.843703f, .936848f}, {.843703f, .936848f}}, {ECHO_TUNNEL, {.757129f, .072025f}, {.869868f, .072237f}},
        {ECHO_TUNNEL_SMALL, {1.000000f, .172872f}, {1.000000f, .172872f}} };
    static const struct { const char *track; int zones, rows; } maps[] = {
        {"L4RA",160,32}, {"L4RB",15,26}, {"L4RC",7,17}, {"L4RD",160,31}, {"L4RF",6,18}, {"L4RG",16,20}, {"L4RH",16,17}, {"L4RR",0,17} };
    char name[128]; long n = 0, k = 0;
    for (size_t i = 0; i < sizeof want / sizeof *want; i++) {
        EchoGraph g; snprintf(name, sizeof name, "SOUND/FXEDIT/%s.fx", ECHO_FILE[want[i].place]);
        unsigned char *d = slurp(root, name, &n); assert(d && echo_graph_read(d, (size_t)n, ECHO_RATE, &g)); free(d);
        double sum[2] = {0}, power[2] = {0}; memset(&mem, 0, sizeof mem);
        for (int t = 0; t < ECHO_RATE * 3 / 2; t++) {
            float l, r; echo_step(&g, &mem, t ? 0 : 1, &l, &r);
            sum[0] += r; sum[1] += l; power[0] += (double)r*r; power[1] += (double)l*l;
        }
        const float *w[2] = {want[i].right, want[i].left};
        for (int c = 0; c < 2; c++)
            if (fabs(sum[c] - w[c][0]) > 2e-3 || fabs(power[c] - w[c][1]) > 1e-3) {
                printf("%s side %d: sum %f energy %f, want %f %f\n", name, c, sum[c], power[c], w[c][0], w[c][1]); assert(0);
            }
    }
    for (size_t i = 0; i < sizeof maps / sizeof *maps; i++) {
        EchoMap m; int level, seen = 0;
        snprintf(name, sizeof name, "TRACKS/%s.BUN", maps[i].track); unsigned char *a = slurp(root, name, &n);
        snprintf(name, sizeof name, "TRACKS/ROUTES%s/PathsFreeRoam.bin", maps[i].track); unsigned char *b = slurp(root, name, &k);
        echo_map_load(&m, a, n, b, k);
        printf("echo: %s zones %d cells %d nodes %d\n", maps[i].track, m.zones, m.rows, m.nodes);
        assert(m.zones == maps[i].zones && m.rows == maps[i].rows);
        for (float x = -4000; x < 4000; x += 50) for (float y = -4000; y < 4000; y += 50) seen |= 1 << echo_map_at(&m, x, y, &level);
        assert(seen); echo_map_free(&m); free(a); free(b);
    }
}
int main(int argc, char **argv) {
    assert(echo_delay(35, 44100) == 1424 && echo_delay(45, 44100) == 1424 && echo_delay(160, 44100) == 7088 && echo_delay(280, 44100) == 12016);
    graph(); fade(); zone_bytes();
    if (argc > 1) installed(argv[1]);
    puts("echo: ok");
    return 0;
}
