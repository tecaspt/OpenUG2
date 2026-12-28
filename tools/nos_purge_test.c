/* Nitrous purge rules on made-up values and, with game data, on every purge part of the user's GLOBALB. */
#include "nfsu2.h"
#include "nos_purge.h"
#include "split_view.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static int near(float a, float b, float e) { return fabsf(a - b) <= e; }

static NosPurge made_up(void) {
    NosPurge g = { .nemitter = 2 };
    for (int i = 0; i < 2; i++) {
        NosPurgeEmitter *e = &g.emitter[i];
        e->def = (ShopFxDef){ .cols = 2, .rows = 2, .random_frame = 1, .rate = 4, .life = 0.5f, .speed = 10, .reach = 50 };
        e->inherit = 1; e->place = (uint8_t)i;
        /* z row: outward for the right side, a little up */
        const float axis[3][3] = { { 1, 0, 0 }, { 0, 0.6f, 0.8f }, { 0, -0.8f, 0.6f } };
        memcpy(e->axis, axis, sizeof axis);
        if (i == NOS_PURGE_HOOD) { e->axis[2][1] = 0.8f; e->axis[1][2] = -0.8f; }
        for (int s = 0; s < 2; s++) g.part.nozzle[i][s] = 1;
    }
    return g;
}
static const float nozzle[2][2][3] = { { { 1, 0.3f, 0.7f }, { 1, -0.3f, 0.7f } }, { { 1.6f, 0.8f, 0.3f }, { 1.6f, -0.8f, 0.3f } } };
static const float identity[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 5,6,7,1 };

static void emission(void) {
    static NosPurgeFx fx;
    NosPurge g = made_up();
    uint8_t have[2][2] = { { 1, 1 }, { 1, 1 } };
    const float still[3] = {0}, moving[3] = { 20, 0, 0 }, cam[3] = { 5, 6, 7 }, far[3] = { 500, 0, 0 };
    nos_purge_emit(&fx, &g, nozzle, have, identity, still, cam, 1);
    CHECK(fx.n == 4 * 5);       /* rate 4 with exact quarters: at 1, 3/4, 1/2, 1/4 and 0 */
    for (int i = 0; i < fx.n; i++) {
        const ShopParticle *p = &fx.live[i].p;
        float side = p->p[1] - 6;
        CHECK(p->v[1] * side > 0 && near(fabsf(p->v[1]), 8, 1e-3f));    /* both sides blow away from the car */
        CHECK(near(p->v[2], 6, 1e-3f) && near(p->p[0], fx.live[i].emitter ? 6.6f : 6, 1e-4f));
    }
    fx.n = 0; have[0][0] = 0; g.part.nozzle[1][1] = 0;                  /* no marker, no nozzle */
    nos_purge_emit(&fx, &g, nozzle, have, identity, moving, cam, 1);
    CHECK(fx.n == 2 * 5 && near(fx.live[0].p.v[0], 20, 1e-3f));
    fx.n = 0;
    nos_purge_emit(&fx, &g, nozzle, have, identity, still, far, 1);
    CHECK(!fx.n);
    for (int t = 0; t < 600; t++) { nos_purge_emit(&fx, &g, nozzle, have, identity, still, cam, 1); nos_purge_step(&fx, &g, 1 / 60.0f); }
    CHECK(fx.n >= 10 * 28 && fx.n <= 10 * 31);                          /* steady: 10 a call x half a second */
    for (int t = 0; t < 40; t++) nos_purge_step(&fx, &g, 1 / 60.0f);
    CHECK(!fx.n);
}

/* The actual frame updater, with the same first-view tick gate used by main.c. */
static void independent_players(void) {
    static NosPurgeFx fx[2], saved[2], single[2];
    NosPurge g = made_up();
    const uint8_t have[2][2] = {{1, 1}, {1, 1}};
    const float velocity[2][3] = {{0, 0, 0}, {20, 0, 0}}, eye[3] = {5, 6, 7};
    float model[2][16];
    memcpy(model[0], identity, sizeof identity); memcpy(model[1], identity, sizeof identity);
    model[1][12] += 10;
    for (int view = 0; view < 2; view++) {
        for (int car = 0; car < 2; car++)
            nos_purge_update(&fx[car], &g, nozzle, have, model[car], velocity[car], eye,
                car == 0, sv_effect_ticks(view, 1), 1 / 60.0f);
        if (!view) memcpy(saved, fx, sizeof fx);
        else CHECK(!memcmp(saved, fx, sizeof fx));      /* second view neither emits nor ages */
    }
    CHECK(fx[0].n == 20 && fx[1].n == 0);               /* bottle/throttle gate belongs to each car */
    float left = fx[0].live[0].p.left;
    for (int view = 0; view < 2; view++)
        for (int car = 0; car < 2; car++)
            nos_purge_update(&fx[car], &g, nozzle, have, model[car], velocity[car], eye,
                car == 1, sv_effect_ticks(view, 1), 1 / 60.0f);
    CHECK(fx[0].n == 20 && fx[1].n == 20);
    CHECK(near(left - fx[0].live[0].p.left, 1 / 60.0f, 1e-6f));
    CHECK(fx[1].live[0].p.p[0] > fx[0].live[0].p.p[0] + 9);
    CHECK(near(fx[1].live[0].p.v[0] - fx[0].live[0].p.v[0], 20, 1e-3f));
    memcpy(saved, fx, sizeof fx);
    for (int car = 0; car < 2; car++)
        nos_purge_update(&fx[car], &g, nozzle, have, model[car], velocity[car], eye, 1, 0, 1 / 60.0f);
    CHECK(!memcmp(saved, fx, sizeof fx));                /* paused / zero-tick frame */
    for (int view = 0; view < 2; view++)
        for (int car = 0; car < 2; car++)
            nos_purge_update(&fx[car], &g, nozzle, have, model[car], velocity[car], eye,
                car == 1, sv_effect_ticks(view, 3), 1 / 60.0f);
    memcpy(single, saved, sizeof single);
    for (int tick = 0; tick < 3; tick++)
        for (int car = 0; car < 2; car++)
            nos_purge_update(&single[car], &g, nozzle, have, model[car], velocity[car], eye,
                car == 1, 1, 1 / 60.0f);
    CHECK(!memcmp(single, fx, sizeof fx));               /* three ticks, independent of view count */
}

static void rival_plumes(void) {
    static NosPurgeFx fx[2],saved[2],grouped[2];
    float wait[2][NOS_PURGE_EMITTERS][2]={0},oldwait[2][NOS_PURGE_EMITTERS][2];
    float grouped_wait[2][NOS_PURGE_EMITTERS][2];
    NosPurge g=made_up();const uint8_t have[2][2]={{1,1},{1,1}};
    const float velocity[3]={0},eye[3]={5,6,7};
    nos_rival_step(&fx[0],&g,wait[0],nozzle,have,identity,velocity,eye,1,1/60.0f);
    CHECK(fx[0].n>0 && fx[1].n==0);
    memcpy(saved,fx,sizeof fx);memcpy(oldwait,wait,sizeof wait);
    nos_rival_step(&fx[0],&g,wait[0],nozzle,have,identity,velocity,eye,1,0);
    CHECK(!memcmp(saved,fx,sizeof fx) && !memcmp(oldwait,wait,sizeof wait));
    memcpy(grouped,fx,sizeof fx);memcpy(grouped_wait,wait,sizeof wait);
    for(int t=0;t<3;t++)for(int k=0;k<2;k++)
        nos_rival_step(&fx[k],&g,wait[k],nozzle,have,identity,velocity,eye,k==0,1/60.0f);
    for(int k=0;k<2;k++)for(int t=0;t<3;t++)
        nos_rival_step(&grouped[k],&g,grouped_wait[k],nozzle,have,identity,velocity,eye,k==0,1/60.0f);
    CHECK(!memcmp(grouped,fx,sizeof fx) && !memcmp(grouped_wait,wait,sizeof wait));
    int before=fx[0].n;
    nos_rival_step(&fx[0],&g,wait[0],nozzle,have,identity,velocity,eye,0,1/60.0f);
    CHECK(fx[0].n<=before && wait[0][0][0]==0 && wait[0][1][1]==0);
    for(int t=0;t<40;t++)nos_rival_step(&fx[0],&g,wait[0],nozzle,have,identity,velocity,eye,0,1/60.0f);
    CHECK(!fx[0].n && !fx[1].n);
    g.emitter[0].def.rate=0;
    nos_rival_step(&fx[1],&g,wait[1],nozzle,have,identity,velocity,eye,1,1/60.0f);
    CHECK(fx[1].n>0 && isfinite(wait[1][0][0]));
    g.emitter[0].def.rate=g.emitter[1].def.rate=240;
    nos_rival_step(&fx[0],&g,wait[0],nozzle,have,identity,velocity,eye,1,.1f);
    CHECK(fx[0].n==NOS_PURGE_LIVE && fx[0].live[NOS_PURGE_LIVE-1].emitter==1);
    CHECK(wait[0][0][0]==0 && wait[0][1][1]==0);
}

static void split_bursts(void) {
    static NosPurgeFx fx[2], expected[2];
    NosPurge g = made_up();
    const uint8_t have[2][2] = {{1, 0}, {0, 0}};
    const float zero[3] = {0}, eye[3] = {5, 6, 7};
    for (int car = 0; car < 2; car++) {
        /* Different strengths exercise independent drivetrain events. */
        float burst = car ? .5f : .25f;
        CHECK(sv_effect_burst(0, 0, burst) == 0);
        CHECK(sv_effect_burst(1, 1, burst) == 0);
        nos_purge_emit(&fx[car], &g, nozzle, have, identity, zero, eye, sv_effect_burst(0, 1, burst));
        expected[car] = fx[car];
    }
    CHECK(fx[0].n == 2 && fx[1].n == 3);
    float left[2] = {fx[0].live[0].p.left, fx[1].live[0].p.left};
    for (int view = 0; view < 2; view++) {
        CHECK(sv_effect_burst(view, 0, 1) == 0); /* Off stops births without freezing old particles. */
        CHECK(fx[0].live[0].p.left == left[0] && fx[1].live[0].p.left == left[1]);
        for (int car = 0; car < 2; car++)
            for (int t = 0; t < sv_effect_age_ticks(view, 2, 1); t++)
                nos_purge_step(&fx[car], &g, 1 / 60.0f);
    }
    for (int car = 0; car < 2; car++) {
        nos_purge_step(&expected[car], &g, 1 / 60.0f);
        CHECK(!memcmp(&expected[car], &fx[car], sizeof fx[car]));
        CHECK(near(left[car] - fx[car].live[0].p.left, 1 / 60.0f, 1e-6f));
    }
}

static void colours(void) {
    const float shades[][3] = { { .2f, .4f, .9f }, { .9f, .1f, .3f }, { .5f, .5f, .5f }, { .1f, .8f, .7f }, { 1, 1, 0 } };
    for (int i = 0; i < 5; i++) {
        float h[3], c[3];
        nos_purge_to_hsl(shades[i], h); nos_purge_to_rgb(h, c);
        for (int k = 0; k < 3; k++) CHECK(near(c[k], shades[i][k], 1e-5f));
    }
    ShopFxDef f = {0};
    for (int k = 0; k < 4; k++) { f.key_time[k] = (float)k; f.key_rgba[k][2] = 200; f.key_rgba[k][3] = 40.0f * k; }
    nos_purge_recolour(&f, (const float[3]){ 1 / 3.0f, 0, 0 });         /* blue a third further is red */
    for (int k = 0; k < 4; k++) {
        float u = k / 3.0f;
        CHECK(near(shop_fx_cubic(&f.rgba[0][0], 4, u), 200, 0.01f) && near(shop_fx_cubic(&f.rgba[0][2], 4, u), 0, 0.01f));
        CHECK(near(shop_fx_cubic(&f.rgba[0][3], 4, u), 40.0f * k, 0.01f));
    }
}

static int data(const char *root) {
    char path[1024];
    long len = 0, db, dbn, parts, np;
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    unsigned char *d = n2_read_file(path, &len);
    if (!d) return 0;
    int found = 0, plain = 0;
    CHECK(nos_purge_chunk(d, 0, len, 0x80034602u, &db, &dbn) && nos_purge_chunk(d, db, db + dbn, 0x34604u, &parts, &np));
    for (long i = 0; i + 14 <= np; i += 14) {
        const unsigned char *r = d + parts + i;
        NosPurge g;
        if (r[4] != NOS_PURGE_PART_TYPE) continue;
        found++;
        CHECK(nos_purge_read(&g, d, len, shop_u32(r)) >= 2);
        int nozzles = 0;
        for (int p = 0; p < 2; p++) for (int s = 0; s < 2; s++) nozzles += g.part.nozzle[p][s];
        CHECK(nozzles >= 1);
        int outward[2] = {0};       /* the third type's hood nozzles have a second plume across the car */
        for (int e = 0; e < g.nemitter; e++) {
            const NosPurgeEmitter *q = &g.emitter[e];
            CHECK(!strcmp(q->texture, g.emitter[0].texture) && q->inherit == 1);
            CHECK(q->def.life <= 1 && fabsf(q->axis[2][1]) > 0.2f);
            outward[q->place] |= q->axis[2][1] * (q->place == NOS_PURGE_HOOD ? 1 : -1) > 0;
            for (int k = 0; k < 4; k++) for (int c = 0; c < 4; c++)
                CHECK(near(shop_fx_cubic(&q->def.rgba[0][c], 4, q->def.key_time[k] / 3), q->def.key_rgba[k][c], 0.1f));
        }
        CHECK(outward[0] && outward[1]);
        /* a part without a colour keeps the stored curves: the refit must reproduce them */
        const float *h = g.part.hsl[0];
        if (!h[0] && !h[1] && !h[2] && g.part.effect[0]) {
            long at, size, n = 0;
            const unsigned char *def = NULL;
            if (nos_purge_chunk(d, 0, len, 0x35021u, &at, &size)) def = shop_records(d, at, at + size, 4, SHOP_DEF_BYTES, &n);
            for (long k = 0; def && k < n; k++, def += SHOP_DEF_BYTES) {
                ShopFxDef raw;
                if (shop_u32(def + 8) != g.emitter[0].def.hash || !shop_fx_def_fields(def, &raw)) continue;
                plain++;
                for (int p = 0; p < 4; p++) for (int c = 0; c < 4; c++) CHECK(near(raw.rgba[p][c], g.emitter[0].def.rgba[p][c], 0.5f));
            }
        }
    }
    /* the exhaust flame: XES_NOS_FlameA (docs/parity/NITROUS-FLAME.md), a burst is `rate` times its strength */
    NosPurge f;
    CHECK(nos_purge_read_effect(&f, d, len, "CARFX_NITRO") == 1 && !strcmp(f.emitter[0].texture, "SFX_FIREB"));
    CHECK(f.emitter[0].def.rate == 8 && f.emitter[0].def.rate_var == 0 && near(f.emitter[0].def.life, 0.2f, 1e-5f));
    for (int level = 2; level <= 3; level++) {
        static NosPurgeFx fx;
        const float tip[2][2][3] = {{{-2, 0.4f, 0.3f}, {-2, -0.4f, 0.3f}}}, unit[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}, zero[3] = {0};
        const uint8_t one[2][2] = {{1, 0}}, two[2][2] = {{1, 1}};
        memset(&fx, 0, sizeof fx);
        nos_purge_emit(&fx, &f, tip, one, unit, zero, zero, level * 0.2857142984867096f);
        const int n = 1 + (int)(level * 0.2857142984867096f * 8);
        CHECK(fx.n == n);
        for (int i = 0; i < fx.n; i++) {        /* out of the tip, to the rear of the car */
            const ShopParticle *q = &fx.live[i].p;
            CHECK(near(q->p[0], -2.0239f, 1e-3f) && near(q->p[1], 0.4f, 0.0251f) && near(q->p[2], 0.3f, 0.0251f));
            CHECK(q->v[0] <= -2.39f && q->v[0] >= -6.01f && near(q->v[1], 0, 1e-3f));
        }
        nos_purge_emit(&fx, &f, tip, two, unit, zero, zero, level * 0.2857142984867096f);
        CHECK(fx.n == 3 * n);
        for (int t = 0; t < 13; t++) nos_purge_step(&fx, &f, 1 / 60.0f);
        CHECK(fx.n == 0);
    }
    CHECK(found > 0 && plain > 0);
    printf("nos_purge_test: %d parts, %d without a colour\n", found, plain);
    free(d);
    return 1;
}

int main(int argc, char **argv) {
    emission();
    rival_plumes();
    colours();
    independent_players();
    split_bursts();
    int have = argc > 1 && argv[1][0] && data(argv[1]);
    printf("nos_purge_test: %d checks, %d failures%s\n", checks, failures, have ? "" : " (no game data)");
    return failures != 0;
}
