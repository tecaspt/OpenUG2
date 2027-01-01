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
        0xc0020100, cb(400), 0x40010000, 0x30010005, 0x80160000,           /* engine -4: buses rest at 0 dB */
        0xc0000106, cb(900), 0x40010050,                                    /* skids  -9 */
        0xc0010107, cb(1500), 0x40010060, 0x30010002,                       /* road  -15 */
        0xe0010001, 0xe0000000, 0xe0010602, 0xe000ff38, 0xe101ff38, 0xe0010702, 0xe0000000, 0xe1010000};
    map(0, m0, 1, 2, 2, 7, 2); map(1, m1, 2, 5, 3, 12, 8);
    MixLevels m = MIX_LEVELS_BUILTIN;
    assert(mix_levels_parse(d, at, &m) && m.loaded);
    assert(fabsf(db(m.music) + 6) < .01f);
    assert(fabsf(db(m.skid) + 5 + 2 - 3.0103f) < .01f);      /* two voices at -2 dB */
    assert(fabsf(db(m.road) + 11 - 3.0103f) < .01f);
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
    const TyreBody line = {20, 0, 0, 0, 0, 0}, bend = {20, .03f, 1, 0, 0, 0}, stop = {20, 0, 0, 1, 1, 0}, slide = {20, .6f, 1, 0, 1, 0};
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
    const TyreBody line = {20, 0, 0, 0, 0, 0}, stop = {20, 0, 0, 1, 1, 0}, slide = {20, .6f, 1, 0, 1, 0}, angle = {20, .6f, 0, 0, 0, 0};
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
/* Drift and heavy cars have their own settings (rows at 0x7f2f20). */
static float held(const TyreSlip w[4], TyreBody b, int tune, int control) {
    TyreNoise n = {0}; b.tune = tune;
    for (int k = 0; k < 120; k++) tyre_noise_step(&n, w, &b);
    return n.control[1][control];
}
static void tunes(void) {
    const TyreBody angle = {20, -.2f, 0, 0, 0, 0}, wide = {20, -.4f, 0, 0, 0, 0}, bend = {20, 0, 1, 0, 0, 0}, line = {20, 0, 0, 0, 0, 0};
    TyreSlip w[4];
    assert(tyre_tune_pick(0, 0) == TYRE_TUNE_ROAD && tyre_tune_pick(1, 0) == TYRE_TUNE_DRIFT &&
           tyre_tune_pick(0, 1) == TYRE_TUNE_ROAD_HEAVY && tyre_tune_pick(1, 1) == TYRE_TUNE_DRIFT_HEAVY);
    all(w, (TyreSlip){1, 1, 0, 0, .1f});
    assert(held(w, angle, TYRE_TUNE_ROAD, 1) > 0 && held(w, angle, TYRE_TUNE_DRIFT, 1) == 0);
    assert(fabsf(held(w, wide, TYRE_TUNE_DRIFT, 1) - .6f) < .01f && fabsf(held(w, wide, TYRE_TUNE_ROAD, 1) - .3f) < .01f);
    all(w, (TyreSlip){1, 1, 0, 0, .58f});
    assert(held(w, bend, TYRE_TUNE_ROAD, 1) == 0 && held(w, bend, TYRE_TUNE_DRIFT, 1) > 0);
    all(w, (TyreSlip){1, 0, 1.4f, 0, .1f});
    assert(held(w, line, TYRE_TUNE_ROAD, 0) > .2f && held(w, line, TYRE_TUNE_DRIFT, 0) == 0);
}
/* The side inputs use the larger of the two processed brake controls. */
static void pedal_threshold(void) {
    TyreSlip wheels[4]; TyreNoise n = {0};
    TyreBody body = {20, 0, 0, 0, .15f, 0};
    all(wheels, (TyreSlip){1, 0, -4, 8, .2f});
    for (int i = 0; i < 60; i++) tyre_noise_step(&n, wheels, &body);
    assert(n.control[0][2] == 0 && n.control[1][2] == 0);
    body.pedal = nextafterf(.15f, INFINITY);
    tyre_noise_step(&n, wheels, &body);
    assert(n.control[0][2] > 0 && n.control[1][2] > 0);
    body.pedal = .15f; tyre_noise_step(&n, wheels, &body);
    assert(n.control[0][2] == 0 && n.control[1][2] == 0);

    /* No sliding: sustained utilization isolates the deceleration term. */
    all(wheels, (TyreSlip){1, 1, 0, 0, 1});
    body.braking = 1; n = (TyreNoise){0};
    for (int i = 0; i < 60; i++) tyre_noise_step(&n, wheels, &body);
    assert(n.brake[0] == 0 && n.control[0][2] == 0);
    body.pedal = nextafterf(.15f, INFINITY);
    for (int i = 0; i < 60; i++) tyre_noise_step(&n, wheels, &body);
    assert(n.brake[0] > 0 && n.control[0][2] > 0);
    float previous = n.brake[0]; body.pedal = .15f;
    tyre_noise_step(&n, wheels, &body);
    assert(n.brake[0] > 0 && n.brake[0] < previous);
    for (int i = 0; i < 60; i++) tyre_noise_step(&n, wheels, &body);
    assert(n.brake[0] == 0 && n.control[0][2] == 0);

    n = (TyreNoise){0}; body.pedal = 0; body.braking = 0;
    all(wheels, (TyreSlip){1, 0, 6, 0, 1});
    tyre_noise_step(&n, wheels, &body);
    assert(n.control[0][0] > 0 && n.control[1][0] > 0);
    all(wheels, (TyreSlip){0, 0, 6, 8, 1});
    tyre_noise_step(&n, wheels, &body);
    for (int side = 0; side < 2; side++)
        for (int k = 0; k < 3; k++) assert(n.control[side][k] == 0);
}
static void acceleration_case(const float previous[3], const float current[3],
                              const float forward[3], const float lateral[3],
                              float want_lateral, float want_braking) {
    TyreBody body = {23.5f, -.37f, .62f, .19f, .83f, 0};
    tyre_acceleration(&body, previous, current, forward, lateral);
    assert(fabsf(body.lateral - want_lateral) < 1e-6f);
    assert(fabsf(body.braking - want_braking) < 1e-6f);
    assert(body.speed == 23.5f && body.angle == -.37f && body.pedal == .83f);
}
static void acceleration_vector(void) {
    static const float z[3] = {0, 0, 0};
    static const float x[3] = {1, 0, 0};
    static const float nx[3] = {-1, 0, 0};
    static const float y[3] = {0, 1, 0};
    static const float ny[3] = {0, -1, 0};
    static const float zz[3] = {0, 0, 1};
    const float *fwd_x = x, *lat_y = y;

    acceleration_case(z, z, fwd_x, lat_y, 0, 0);                       /* rest clears both */
    acceleration_case(z, zz, fwd_x, lat_y, 0, 0);                      /* pure vertical */
    acceleration_case(z, x, fwd_x, lat_y, 0, 0);                       /* positive forward */
    acceleration_case(z, nx, fwd_x, lat_y, 0, 1);                      /* negative forward */
    acceleration_case(z, y, fwd_x, lat_y, 1, 0);                       /* positive lateral */
    acceleration_case(z, ny, fwd_x, lat_y, 1, 0);                      /* negative lateral */

    /* A 3D delta (2,-3,6) has length 7; both axes use its normalized projection. */
    static const float mixed[3] = {2, -3, 6};
    acceleration_case(z, mixed, fwd_x, lat_y, 3.f / 7.f, 0);
    static const float start[3] = {20, 7, -4}, end[3] = {18, 4, 2};
    acceleration_case(start, start, x, y, 0, 0);
    acceleration_case(start, end, x, y, 3.f / 7.f, 2.f / 7.f);
    const float *fwd_y = y, *lat_x = x;
    acceleration_case(z, mixed, fwd_y, lat_x, 2.f / 7.f, 3.f / 7.f);

    /* Orthonormal rotated and pitched basis: F=(0,0.8,0.6), L=(1,0,0). */
    static const float rf[3] = {0, .8f, .6f}, rl[3] = {1, 0, 0};
    static const float along[3] = {0, -4, -3}, across[3] = {-5, 0, 0};
    acceleration_case(z, along, rf, rl, 0, 1);
    acceleration_case(z, across, rf, rl, 1, 0);

    static const float banked[3] = {0, .8f, .6f};
    acceleration_case(z, zz, x, banked, .6f, 0);

    /* A scaled copy yields identical normalized projections. */
    static const float scaled[3] = {20, -30, 60};
    acceleration_case(z, scaled, fwd_x, lat_y, 3.f / 7.f, 0);
}
static void drift_body(void) {
    const struct { float speed,angle; int heavy,left,right; } cases[]={
        {15,.31f,0,0,0}, {15,-.31f,0,0,0},
        {15,.355f,0,148,297}, {15,-.355f,0,297,148},
        {15,.309864f,0,0,0}, {15,.312932f,0,9,19}, {15,.251573f,1,3,6},
        {15,.4f,0,297,594}, {15,-.4f,0,594,297}, {15,.8f,0,297,594},
        {15,.25f,1,0,0}, {15,.325f,1,148,297},
        {15,-.4f,1,594,297}, {15,.8f,1,297,594},
        {.999f,.4f,0,0,0}, {1,.4f,0,297,594},
        {NAN,.4f,0,0,0}, {INFINITY,.4f,0,0,0}, {-INFINITY,.4f,0,0,0},
        {15,NAN,0,0,0}, {15,INFINITY,0,0,0}, {15,-INFINITY,0,0,0}
    };
    for(size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
        TyreNoise n={0};
        for(int side=0;side<2;side++)for(int k=0;k<3;k++)n.control[side][k]=1;
        tyre_drift_body(&n,cases[i].speed,cases[i].angle,cases[i].heavy);
        assert(fabsf(n.level-((cases[i].left+cases[i].right)/2)/1024.f)<1e-6f);
        assert(fabsf(n.control[0][1]-cases[i].left/1024.f)<1e-6f);
        assert(fabsf(n.control[1][1]-cases[i].right/1024.f)<1e-6f);
        for(int side=0;side<2;side++)assert(n.control[side][0]==0 && n.control[side][2]==0);
    }
}
/* Destination 3 is the second packed entry. Its gain is relative
 * to the output, and a 0 dB scene is still limited to Q15 32767. */
static void blown_engine(void) {
    at = 0; for (int k = 0; k < 16; k++) w32(~0u);
    const uint32_t globals[] = {0xc0000008, cb(50), 0x40000050,
        0xe0000803, 0xe2020000, 0xe303ff6a, 0xe404fed4};
    const uint32_t player[] = {0xc0000100, cb(240), 0x40010000};
    map(0, globals, 0, 0, 1, 3, 4);
    size_t entry = at - 8;
    map(1, player, 0, 0, 1, 3, 0);
    float gain = 0;
    assert(mix_blown_engine_gain(d, at, &gain) && fabsf(gain - .820018f) < 1e-5f);
    assert(!mix_blown_engine_gain(d, entry + 3, &gain));
    set(entry, 0xe301ff6a);
    assert(!mix_blown_engine_gain(d, at, &gain));
    set(entry, 0xe3030032);
    assert(mix_blown_engine_gain(d, at, &gain));
    assert(fabsf(gain - 99 / (127.f * powf(10, -2.4f / 20))) < 1e-5f);
    set(entry + 4, 0xe4030000);
    assert(!mix_blown_engine_gain(d, at, &gain));
}
static void distances(void) {
    at = 0; for (int k = 0; k < 16; k++) w32(~0u);
    const uint32_t m[] = {0xc0010201, cb(0), 0x40020000, 0x90020001};
    map(2, m, 0, 0, 1, 4, 0);
    size_t base = ops_u32(d + 0x18), ref = base + ops_u32(d + base + 16) + 28;
    set(base + 8, (uint32_t)(at - base));
    w32(2); w32(0); w32(0); w32(0);
    for (int id = 0; id < 2; id++) {
        w32(0x81020080); w32(0x90021000u + (uint32_t)id); w32(0x66660000);
        for (int k = 0; k < 4; k++) w32((uint32_t)(id ? 50 : 100) << 16 | 1);
    }
    OpsMix v = {.loaded = 73};
    assert(ops_output_distance_parse(d, at, 2, 1, &v) && v.far_m[0] == 50);
    set(ref, 0x90020000); assert(ops_output_distance_parse(d, at, 2, 1, &v) && v.far_m[0] == 100);
    set(ref, 0x90020002); v.loaded = 73;
    assert(!ops_output_distance_parse(d, at, 2, 1, &v) && v.loaded == 73);
    set(ref, 0x90030000); assert(!ops_output_distance_parse(d, at, 2, 1, &v) && v.loaded == 73);
    set(ref, 0); assert(!ops_output_distance_parse(d, at, 2, 1, &v) && v.loaded == 73);
    set(ref, 0x90020001);
    for (size_t cut = 0; cut < at; cut++) {
        unsigned char *copy = malloc(cut ? cut : 1); assert(copy); memcpy(copy, d, cut);
        assert(!ops_output_distance_parse(copy, cut, 2, 1, &v) && v.loaded == 73);
        free(copy);
    }
    set(at - 24, 0x90021000); set(ref, 0x90020000); /* two matching normal variants */
    assert(!ops_output_distance_parse(d, at, 2, 1, &v) && v.loaded == 73);
}
static void destinations(void) {
    at = 0; for (int k = 0; k < 16; k++) w32(~0u);
    const uint32_t m[] = {0xe0020103, 0xe302ff38, 0xe1000000, 0xe201fed4};
    map(2, m, 0, 0, 0, 0, 4);
    size_t entries = at - 12; float gain = 99;
    assert(mix_destination_gain(d, at, 2, 1, 0, &gain) && fabsf(gain - 1) < 1e-6f);
    assert(mix_destination_gain(d, at, 2, 1, 2, &gain) && fabsf(gain - powf(10, -.1f)) < 1e-6f);
    gain = 99; assert(!mix_destination_gain(d, at, 2, 1, 3, &gain) && gain == 99);
    set(entries + 4, 0xe1007fff); assert(!mix_destination_gain(d, at, 2, 1, 0, &gain) && gain == 99);
    set(entries + 4, 0xe1020000); assert(!mix_destination_gain(d, at, 2, 1, 2, &gain) && gain == 99);
    set(entries + 4, 0x71000000); assert(!mix_destination_gain(d, at, 2, 1, 2, &gain) && gain == 99);
    assert(!mix_destination_gain(d, entries + 2, 2, 1, 2, &gain) && gain == 99);
}
static void road(void) {
    assert(road_noise_level(0) == 0 && road_noise_level(15) > .3f);
    assert(road_noise_level(27) > road_noise_level(15) && road_noise_level(45) > road_noise_level(75));
    assert(road_noise_level(-20) == road_noise_level(20) && road_noise_level(200) > .3f);
}
int main(int argc, char **argv) {
    parse(); tyres(); controls(); tunes(); pedal_threshold(); acceleration_vector(); drift_body(); road(); blown_engine(); destinations(); distances();
    if (argc > 1) {
        char path[1024]; snprintf(path, sizeof path, "%s/SOUND/MIXMAPS/MAPOUTPUT.mxb", argv[1]);
        FILE *f = fopen(path, "rb");
        if (f) {
            static unsigned char file[64 * 1024]; size_t n = fread(file, 1, sizeof file, f); fclose(f);
            OpsMix near = {0}, turbo = {0}, nitro = {0}, skid = {0};
            assert(ops_output_distance_parse(file, n, 2, 0, &near));
            assert(ops_output_distance_parse(file, n, 2, 1, &turbo));
            assert(ops_output_distance_parse(file, n, 2, 2, &nitro));
            assert(ops_output_distance_parse(file, n, 2, 3, &skid));
            for (int k = 0; k < 4; k++) {
                assert(turbo.near_m[k] == 1 && turbo.far_m[k] == 50);
                assert(nitro.near_m[k] == turbo.near_m[k] && nitro.far_m[k] == turbo.far_m[k]);
                assert(skid.near_m[k] == near.near_m[k] && skid.far_m[k] == near.far_m[k]);
            }
            for (unsigned k = 0; k < 3; k++) {
                float gain = 0;
                assert(mix_destination_gain(file, n, 2, 1, k, &gain));
                assert(mix_destination_gain(file, n, 2, 3, k + 3, &gain));
            }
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
