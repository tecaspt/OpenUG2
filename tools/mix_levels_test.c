/* Bus levels out of a mix map, tyre slide and road noise rules. A synthetic map; with a data root as the
 * argument also the installed one (levels printed, only their order checked). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "mix_levels.h"
#ifdef NDEBUG
#error assertions required
#endif
static unsigned char d[4096]; static size_t at;
static void w32(uint32_t v) { for (int k = 0; k < 4; k++) d[at++] = (unsigned char)(v >> 8 * k); }
static void set(size_t o, uint32_t v) { size_t keep = at; at = o; w32(v); at = keep; }
static uint32_t cb(int v) { return (uint32_t)v << 16 | 0xd8f0; }
/* Map header, buses, outputs and slot gains; sizes are the file's own item sizes. */
static void map(unsigned id, const uint32_t *w, int nbus, int busw, int nout, int outw, int slotw) {
    size_t base = at; set(0x10 + 4 * id, (uint32_t)base);
    for (int k = 0; k < 8; k++) w32(k ? ~0u : id);
    set(base + 12, (uint32_t)(at - base)); w32((uint32_t)nbus); w32(0); w32(0); w32(0); for (int k = 0; k < busw; k++) w32(*w++);
    set(base + 16, (uint32_t)(at - base)); w32((uint32_t)nout); w32(0); w32(0); w32(0); for (int k = 0; k < outw; k++) w32(*w++);
    set(base + 20, (uint32_t)(at - base)); for (int k = 0; k < slotw; k++) w32(*w++);
}
static float db(float gain) { return 20 * log10f(gain); }
static void parse(void) {
    at = 0; for (int k = 0; k < 16; k++) w32(~0u);
    const uint32_t m0[] = {0xd0000000, cb(0), 0xc0000000, cb(2000), 0x40000000, 0xc0010001, cb(1000), 0x40000000, 0x30000000, 0xe0000001, 0xe0000000};
    const uint32_t m1[] = {
        0xd0010102, cb(100), 0xb0000000, 0xd0000105, cb(200),
        0xc0020100, cb(400), 0x40010000, 0x30010005, 0x80160000,           /* engine -6 */
        0xc0000106, cb(900), 0x40010050,                                    /* skids  -9 */
        0xc0010107, cb(1500), 0x40010060, 0x30010002,                       /* road  -16 */
        0xe0010001, 0xe0000000, 0xe0010602, 0xe000ff38, 0xe101ff38, 0xe0010702, 0xe0000000, 0xe1010000};
    map(0, m0, 1, 2, 2, 7, 2); map(1, m1, 2, 5, 3, 12, 8);
    MixLevels m = MIX_LEVELS_BUILTIN;
    assert(mix_levels_parse(d, at, &m) && m.loaded);
    assert(fabsf(db(m.music) + 4) < .01f);
    assert(fabsf(db(m.skid) + 3 + 2 - 3.0103f) < .01f);      /* two voices at -2 dB */
    assert(fabsf(db(m.road) + 10 - 3.0103f) < .01f);
    for (size_t cut = 0; cut < at; cut++) {                   /* a short file never reads past its end */
        unsigned char *copy = malloc(cut ? cut : 1); assert(copy); memcpy(copy, d, cut);
        MixLevels keep = MIX_LEVELS_BUILTIN;
        if (!mix_levels_parse(copy, cut, &keep)) assert(!keep.loaded && keep.music == .65f);
        free(copy);
    }
}
static float settle(const TyreSlip w[4], TyreBody b) { TyreNoise n = {0}; for (int k = 0; k < 120; k++) tyre_noise_step(&n, w, &b); return n.level; }
static void all(TyreSlip w[4], TyreSlip v) { for (int k = 0; k < 4; k++) w[k] = v; }
static void tyres(void) {
    const TyreBody line = {20, 0, 0, 0, 1}, bend = {20, .03f, 1, 0, 1}, stop = {20, 0, 0, 1, 1}, slide = {20, .6f, 1, 0, 1};
    TyreSlip w[4];
    all(w, (TyreSlip){1, 1, .01f, .8f, .4f}); assert(settle(w, bend) == 0);          /* an ordinary bend */
    all(w, (TyreSlip){1, 1, 0, 7, .4f}); assert(settle(w, bend) == 0);              /* side speed with grip to spare */
    all(w, (TyreSlip){1, 1, 0, 3, .9f}); float hard = settle(w, bend); assert(hard > .1f && hard < .4f);
    assert(settle(w, line) == 0);                                                   /* full power, no wheelspin */
    TyreNoise n = {0}; for (int k = 0; k < 6; k++) tyre_noise_step(&n, w, &bend); assert(n.level == 0);   /* a short peak */
    all(w, (TyreSlip){1, 1, 0, .1f, .2f}); w[2] = w[3] = (TyreSlip){1, 0, 6, 0, 1}; float spin = settle(w, line);
    assert(spin > .5f && spin < .8f);                                               /* wheelspin off the line */
    all(w, (TyreSlip){1, 0, -20, 0, 1}); float lock = settle(w, stop); assert(lock > .35f && lock < .5f);
    all(w, (TyreSlip){1, 0, -4, 6, 1}); float drift = settle(w, slide); assert(drift > .7f && drift > lock && lock > hard);
    all(w, (TyreSlip){0, 0, -4, 6, 0}); assert(settle(w, slide) == 0);               /* airborne */
    n.level = 1; assert(tyre_noise_step(&n, w, &slide) > .6f);                       /* and it fades, it does not click off */
    all(w, (TyreSlip){1, 0, NAN, 0, NAN}); assert(isfinite(settle(w, slide)));
}
static void controls(void) {
    const TyreBody line = {20, 0, 0, 0, 1}, stop = {20, 0, 0, 1, 1}, slide = {20, .6f, 1, 0, 1}, angle = {20, .6f, 0, 0, 1};
    TyreSlip w[4]; TyreNoise n = {0};
    all(w, (TyreSlip){1, 1, 0, .1f, .2f}); w[2] = w[3] = (TyreSlip){1, 0, 6, 0, 1};
    for (int k = 0; k < 60; k++) tyre_noise_step(&n, w, &line);
    assert(n.control[0][0] > .5f && n.control[1][0] == n.control[0][0] && !n.control[0][1] && !n.control[0][2]);   /* wheelspin only */
    n = (TyreNoise){0}; all(w, (TyreSlip){1, 0, -20, 0, 1});
    for (int k = 0; k < 60; k++) tyre_noise_step(&n, w, &stop);
    assert(!n.control[0][0] && !n.control[0][1] && n.control[0][2] > .4f);            /* locked wheels: the side sound (0x46e64a and 0x46e713 both weigh it) */
    n = (TyreNoise){0}; all(w, (TyreSlip){1, 0, -4, 6, 1});
    for (int k = 0; k < 60; k++) tyre_noise_step(&n, w, &slide);
    assert(n.control[0][1] > .95f && fabsf(n.control[1][1] * 2 - n.control[0][1]) < .01f && n.control[0][2] > .3f);
    n = (TyreNoise){0}; all(w, (TyreSlip){1, 1, 0, 0, .1f}); tyre_noise_step(&n, w, &angle);
    assert(n.control[0][1] > .35f && n.control[0][1] < .45f);                         /* the slip angle counts on its own */
}
static void road(void) {
    assert(road_noise_level(0) == 0 && road_noise_level(15) > .3f);
    assert(road_noise_level(27) > road_noise_level(15) && road_noise_level(45) > road_noise_level(75));
    assert(road_noise_level(-20) == road_noise_level(20) && road_noise_level(200) > .3f);
}
int main(int argc, char **argv) {
    parse(); tyres(); controls(); road();
    if (argc > 1) {
        char path[1024]; snprintf(path, sizeof path, "%s/SOUND/MIXMAPS/MAPOUTPUT.mxb", argv[1]);
        FILE *f = fopen(path, "rb");
        if (f) {
            static unsigned char file[64 * 1024]; size_t n = fread(file, 1, sizeof file, f); fclose(f);
            MixLevels m = MIX_LEVELS_BUILTIN;
            assert(mix_levels_parse(file, n, &m));
            printf("installed map, relative to the engine: music %.2f dB, skids %.2f dB, road %.2f dB\n", db(m.music), db(m.skid), db(m.road));
            printf("tyre groups against the skid level: spin %.2f, limit %.2f, side %.2f\n", m.tyre[0], m.tyre[1], m.tyre[2]);
            assert(m.tyre[1] > m.tyre[2] && m.tyre[2] > m.tyre[0]);
            assert(m.music < 1 && m.skid < 1 && m.road < m.skid);
        }
    }
    puts("mix levels tests passed");
    return 0;
}
