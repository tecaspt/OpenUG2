/* Shop marker effects (src/shop_markers.h, src/shop_fx.h): record layout, links and limits on synthetic chunks,
 * the particle rules on made-up definitions, then the counts and curves of the installed game data. Usage: shop_markers_test [dataroot]; the data part is skipped without it. */
#include <stdio.h>
#include <stdlib.h>
#include "nfsu2.h"
#include "shop_fx.h"
#include "event_markers.h"

static int checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static void w32(unsigned char *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> 8 * i); }
static void wf(unsigned char *p, float v) { uint32_t u; memcpy(&u, &v, 4); w32(p, u); }

/* A made-up definition; the numbers are the test's own. */
static void make_def(unsigned char *r, const char *name, const char *texture, uint32_t hash) {
    memset(r, 0, SHOP_DEF_BYTES);
    w32(r + 8, hash);
    r[0x19] = 1; r[0x1a] = 2; r[0x1c] = 1;
    wf(r + 0x34, 7); wf(r + 0x3c, 1.5f); wf(r + 0x44, 3); wf(r + 0x48, .25f); wf(r + 0x50, 20);
    wf(r + 0x80, 90); wf(r + 0x84, -1); wf(r + 0x88, .5f);
    for (int k = 0; k < 4; k++) { wf(r + 0x90 + 4 * k, (float)k); wf(r + 0x13c, 80); wf(r + 0x170, 2); }
    strcpy((char *)r + 0x180, name); strcpy((char *)r + 0x1c0, texture);
}
static void make_placement(unsigned char *r, uint32_t link, uint32_t group, float x) {
    memset(r, 0, SHOP_PLACEMENT_BYTES);
    w32(r + 8, link); w32(r + 0xc, link); w32(r + 0x10, 1); w32(r + 0x2c, group);
    for (int a = 0; a < 3; a++) wf(r + 0x40 + 20 * a, 1);
    wf(r + 0x70, x); wf(r + 0x74, 2); wf(r + 0x78, 3); wf(r + 0x7c, 1);
}
/* container { chunk { padding, header, records } }; returns the file length */
static long wrap(unsigned char *d, uint32_t tag, uint32_t version, uint32_t count, long bytes) {
    long size = 16 + count * bytes;             /* payload starts at 16: already aligned */
    w32(d, 0x80035000u); w32(d + 4, (uint32_t)size + 8);
    w32(d + 8, tag); w32(d + 12, (uint32_t)size);
    memset(d + 16, 0, 16); w32(d + 24, version); w32(d + 28, count);
    return 16 + size;
}

static ShopMarkers m;
static void synthetic(void) {
    static unsigned char region[32 + 3 * SHOP_DEF_BYTES], stream[32 + 3 * SHOP_PLACEMENT_BYTES];
    int part = -1;
    CHECK(shop_effect_of("XEE_Event_BODYSHOP_IconA_02", &part) == SHOP_BODY && part == SHOP_FX_ICON, "icon name");
    CHECK(shop_effect_of("XEE_Event_CARLOT_SmokeB_01", &part) == SHOP_CARLOT && part == SHOP_FX_SMOKEB, "smoke name");
    CHECK(shop_effect_of("XEE_Event_Circuit_IconA_01", NULL) == -1 && shop_effect_of("XEE_Event_GARAGE_Beam_01", NULL) == -1 &&
          shop_effect_of(NULL, NULL) == -1, "race markers and unknown parts are not shops");
    long rl = wrap(region, 0x35021, 4, 3, SHOP_DEF_BYTES), sl = wrap(stream, 0x35020, 6, 3, SHOP_PLACEMENT_BYTES);
    make_def(region + 32, "XEE_Event_GRAPHICS_SmokeA_01", "TEX_A", 11);
    make_def(region + 32 + SHOP_DEF_BYTES, "XE_Other_SmokeA_01", "TEX_B", 12);
    make_def(region + 32 + 2 * SHOP_DEF_BYTES, "XEE_Event_GRAPHICS_SmokeB_01", "TEX_A", 13);
    make_placement(stream + 32, 13, 77, 5);
    make_placement(stream + 32 + SHOP_PLACEMENT_BYTES, 12, 77, 6);      /* not a shop */
    make_placement(stream + 32 + 2 * SHOP_PLACEMENT_BYTES, 11, 78, 7);
    CHECK(shop_markers_read(&m, region, rl, stream, sl) == 2 && m.ndef == 2 && m.ntexture == 1, "%d placements, %d defs", m.nplacement, m.ndef);
    CHECK(m.placement[0].def == 1 && m.placement[0].group == 77 && m.placement[1].def == 0 && m.placement[1].group == 78, "linked by hash, not by order");
    CHECK(m.placement[1].pos[0] == 7 && m.placement[1].pos[2] == 3 && m.placement[1].axis[2][2] == 1, "matrix kept");
    const ShopFxDef *f = &m.def[0];
    CHECK(f->rate == 7 && f->life == 1.5f && f->speed == 3 && f->speed_var == .25f && f->cone == 20 && f->reach == 90 &&
          f->accel == -1 && f->drag == .5f && f->cols == 2 && f->rows == 4 && f->rgba[3][3] == 80 && f->size[3] == 2, "definition fields");
    CHECK(shop_markers_read(&m, region, rl, stream, 40) == 0, "a truncated file yields nothing");
    w32(stream + 28, 4);
    CHECK(shop_markers_read(&m, region, rl, stream, sl) == 0, "a count past the chunk is refused");
    w32(stream + 28, 0xffffffffu);
    CHECK(shop_markers_read(&m, region, rl, stream, sl) == 0, "a huge count is refused");
    w32(stream + 28, 3); w32(stream + 24, 5);
    CHECK(shop_markers_read(&m, region, rl, stream, sl) == 0, "another version is refused");
    w32(stream + 24, 6); wf(stream + 32 + 0x70, NAN);
    CHECK(shop_markers_read(&m, region, rl, stream, sl) == 1, "a placement that is not a number is dropped");
    wf(region + 32 + 0x3c, 0);
    CHECK(shop_markers_read(&m, region, rl, stream, sl) == 0 && m.ndef == 1, "a definition without a life is dropped");
    static unsigned char global[32 + 2 * SHOP_DEF_BYTES + 32 + 2 * SHOP_PLACEMENT_BYTES];
    long a = wrap(global, 0x35021, 4, 2, SHOP_DEF_BYTES);
    make_def(global + 32, "XEE_Event_Circuit_IconA_01", "EVENT_ICON", 101);
    make_def(global + 32 + SHOP_DEF_BYTES, "XEE_Event_Circuit_RingA_01", "EVENT_RING", 102);
    long b = wrap(global + a, 0x35020, 6, 2, SHOP_PLACEMENT_BYTES);
    make_placement(global + a + 32, 102, 0, 3);
    make_placement(global + a + 32 + SHOP_PLACEMENT_BYTES, 101, 0, 4);
    w32(global + a + 32 + 0x10, 3); w32(global + a + 32 + SHOP_PLACEMENT_BYTES + 0x10, 3);
    CHECK(event_markers_read(&m, global, a + b) == 2 && m.ndef == 2 && m.ntexture == 2, "event definitions and templates");
    CHECK(m.def[m.placement[0].def].part == SHOP_FX_RING && m.def[m.placement[1].def].part == SHOP_FX_ICON, "event templates link by hash");
}

static ShopFx fx, fx2;
static const float HERE[3] = { 0, 0, 0 };

/* One emitter at the origin with a definition the caller has filled in. */
static ShopFxDef *one(void) {
    memset(&m, 0, sizeof m);
    m.nplacement = m.ndef = m.ntexture = 1;
    m.placement[0].group = 5;
    for (int a = 0; a < 3; a++) m.placement[0].axis[a][a] = 1;
    ShopFxDef *f = &m.def[0];
    f->cols = f->rows = 1; f->rate = 10; f->life = 2; f->reach = 50; f->rgba[3][3] = 200; f->size[3] = 2;
    shop_fx_reset(&fx, 1);
    return f;
}
static int run(float seconds, float dt, uint32_t group, const float cam[3], int particles) {
    int n = 0;
    for (float t = 0; t < seconds; t += dt) n = shop_fx_step(&fx, &m, group, cam, dt, particles);
    return n;
}

static void motion(void) {
    ShopFxDef *f = one();
    const float away[3] = { 0, 40, 40 };
    for (int fps = 30; fps <= 120; fps *= 2) {
        shop_fx_reset(&fx, 1);
        int n = run(5, 1.0f / fps, 5, HERE, 1);
        CHECK(n >= 19 && n <= 20, "%d a frame rate of %d: rate x life", n, fps);
    }
    CHECK(run(.5f, .02f, 6, HERE, 1) > 0 && run(3, .02f, 6, HERE, 1) == 0, "another group: live ones finish, none start");
    run(1, .02f, 5, HERE, 1);
    CHECK(run(.5f, .02f, 5, away, 1) > 0 && run(3, .02f, 5, away, 1) == 0, "beyond the 3D distance: the same");
    CHECK(run(3, .02f, 5, HERE, 0) == 0, "particle option off");
    f->always = 1;
    CHECK(run(3, .02f, 5, HERE, 0) > 0, "an emitter marked to stay ignores the option");
    const int before = fx.emitter[0].n;
    CHECK(shop_fx_step(&fx, &m, 5, HERE, 0, 1) == before, "no time, no change");

    /* drag and downward acceleration against the exact fall: v = sqrt(a/d) tanh(sqrt(a d) t) */
    f = one(); f->life = 50; f->rate = .1f; f->accel = 4; f->drag = .25f;
    for (int i = 0; i < 1000; i++) shop_fx_step(&fx, &m, 5, HERE, .001f, 1);
    CHECK(fx.emitter[0].n == 1 && fabsf(fx.emitter[0].live[0].v[2] + 4 * tanhf(1.0f)) < .01f, "fall speed %.3f", fx.emitter[0].live[0].v[2]);
    /* drag alone: v = v0 / (1 + d v0 t), whichever way it goes */
    for (int way = -1; way <= 1; way += 2) {
        f = one(); f->life = 50; f->rate = .1f; f->speed = 8; f->drag = .25f; m.placement[0].axis[2][2] = (float)way;
        for (int i = 0; i < 1000; i++) shop_fx_step(&fx, &m, 5, HERE, .001f, 1);
        CHECK(fabsf(fx.emitter[0].live[0].v[2] - way * 8 / 3.0f) < .01f, "drag slows both ways: %.3f", fx.emitter[0].live[0].v[2]);
    }

    /* a cone of c degrees turns by at most c/2 about each axis; speed varies downwards only */
    f = one(); f->life = 4; f->speed = 10; f->speed_var = .2f; f->cone = 10;
    run(4, .02f, 5, HERE, 1);
    float slow = 99, fast = 0, narrow = 1;
    for (int i = 0; i < fx.emitter[0].n; i++) {
        const float *v = fx.emitter[0].live[i].v, l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        slow = fminf(slow, l); fast = fmaxf(fast, l); narrow = fminf(narrow, v[2] / l);
    }
    CHECK(slow >= 7.999f && slow < 8.8f && fast <= 10.001f && fast > 9.2f, "speeds %.2f to %.2f", slow, fast);
    CHECK(narrow > cosf(.0873f * 1.5f) && narrow < .9999f, "cone %.4f", narrow);

    /* radial: level, and to every side */
    f = one(); f->life = 4; f->speed = 3; f->radial = 1;
    run(4, .02f, 5, HERE, 1);
    int side = 0; float up = 0;
    for (int i = 0; i < fx.emitter[0].n; i++) {
        const float *v = fx.emitter[0].live[i].v;
        side |= 1 << ((v[0] > 0) | (v[1] > 0) << 1); up = fmaxf(up, fabsf(v[2]));
    }
    CHECK(side == 15 && up < 1e-5f, "quadrants %x, vertical %.3f", side, up);
    memcpy(&fx2, &fx, sizeof fx);
    shop_fx_reset(&fx, 1); run(4, .02f, 5, HERE, 1);
    CHECK(!memcmp(&fx, &fx2, sizeof fx), "the same seed gives the same particles");
    shop_fx_reset(&fx, 2); run(4, .02f, 5, HERE, 1);
    CHECK(memcmp(&fx, &fx2, sizeof fx), "another seed does not");
}

static void sprites(void) {
    ShopFxDef *f = one();
    ShopFxView view = { { 0, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 1, 0, 0 }, 500, 512 };
    ShopParticle p = { { 10, 0, 0 }, { 0, 0, 0 }, 1, 0, 1, 3 };
    RenderSprite q;
    f->cols = f->rows = 2; f->shape = 1;
    f->rgba[3][0] = 300; f->rgba[3][1] = -5; f->rgba[3][2] = 120;
    CHECK(shop_fx_sprite(f, &p, &view, &q) && q.ax[1] == -1 && q.ay[2] == .5f && q.c[0] == 10, "half extents, half height");
    CHECK(q.rgba[0] == 255 && q.rgba[1] == 0 && q.rgba[2] == 120 && q.rgba[3] == 200, "colour clamped, alpha as stored");
    CHECK(q.uv[0] == .5f && q.uv[1] == .5f && q.uv[2] == 1 && q.uv[3] == 1, "last atlas frame");
    f->rgba[3][3] = 20.9f; CHECK(!shop_fx_sprite(f, &p, &view, &q), "alpha 20 is not drawn");
    f->rgba[3][3] = 21; CHECK(shop_fx_sprite(f, &p, &view, &q), "alpha 21 is");
    f->rgba[3][3] = 20; f->flat = 1; f->shape = 0; p.turn = 1.5707963f;
    CHECK(shop_fx_sprite(f, &p, &view, &q) && fabsf(q.ax[1] - 1) < 1e-5f && fabsf(q.ay[0] + 1) < 1e-5f && !q.ax[2], "flat: turned in XY, no alpha limit");
    f->flat = 0; f->rgba[3][3] = 200; p.p[0] = 1;
    CHECK(shop_fx_sprite(f, &p, &view, &q) && fabsf(q.ay[2] - .512f) < 1e-5f, "capped at 512 pixels: %.3f", q.ay[2]);
    RenderSprite r = { { 1, 2, 3 }, { 4, 0, 0 }, { 0, 0, 5 }, { .1f, .2f, .3f, .4f }, { 9, 8, 7, 6 } };
    float v[20]; unsigned char col[16];
    render_sprite_quad(&r, v, col);
    const float want[20] = { -3,2,-2,.1f,.4f, 5,2,-2,.3f,.4f, 5,2,8,.3f,.2f, -3,2,8,.1f,.2f };
    CHECK(!memcmp(v, want, sizeof v), "corners and texture coordinates");
    for (int k = 0; k < 4; k++) CHECK(!memcmp(col + 4 * k, r.rgba, 4), "corner %d colour", k);
    p.p[0] = -1; CHECK(!shop_fx_sprite(f, &p, &view, &q), "behind the camera");
}

static uint32_t hash_of(const char *s) { uint32_t h = 0xffffffffu; while (*s) h = h * 33u + (unsigned char)*s++; return h; }

static int data(const char *root) {
    char path[1100];
    long rl = 0, sl = 0;
    snprintf(path, sizeof path, "%s/TRACKS/L4RA.BUN", root);
    unsigned char *region = n2_read_file(path, &rl);
    snprintf(path, sizeof path, "%s/TRACKS/STREAML4RA.BUN", root);
    unsigned char *stream = region ? n2_read_file(path, &sl) : NULL;
    if (!stream) { free(region); return 0; }
    int all = shop_markers_read(&m, region, rl, stream, sl);
    CHECK(all == 104 && m.ndef == 32 && m.ntexture == 8, "%d placements, %d definitions, %d textures", all, m.ndef, m.ntexture);
    static const struct { const char *group; int sites[SHOP_KINDS]; } want[] = {
        { "FREE_ROAM",         { 6, 4, 4, 5, 3, 1 } },
        { "FREE_ROAM_STAGE0",  { 0, 0, 0, 0, 1, 1 } },
        { "FREE_ROAM_STAGE0A", { 0, 0, 0, 0, 1, 0 } },
    };
    int seen = 0;
    for (int g = 0; g < 3; g++) for (int k = 0; k < SHOP_KINDS; k++) for (int p = 0; p < SHOP_FX_PARTS; p++) {
        int n = 0;
        for (int i = 0; i < all; i++) {
            const ShopFxDef *f = &m.def[m.placement[i].def];
            n += f->kind == k && f->part == p && m.placement[i].group == hash_of(want[g].group);
        }
        CHECK(n == want[g].sites[k], "%s kind %d part %d: %d, want %d", want[g].group, k, p, n, want[g].sites[k]);
        seen += n;
    }
    CHECK(seen == all, "%d placements in another group", all - seen);

    /* the stored cubics meet the stored keys at key time / 3 */
    float worst = 0;
    for (int i = 0; i < m.ndef; i++) for (int k = 0; k < 4; k++) {
        const ShopFxDef *f = &m.def[i];
        const float u = f->key_time[k] / 3;
        for (int c = 0; c < 4; c++) worst = fmaxf(worst, fabsf(shop_fx_cubic(&f->rgba[0][c], 4, u) - f->key_rgba[k][c]));
        worst = fmaxf(worst, fabsf(shop_fx_cubic(f->size, 1, u) - f->key_size[k]));
    }
    CHECK(worst < .01f, "curves miss a key by %.4f", worst);

    /* option off: a site keeps exactly the parts marked to stay, and smoke is never one of them */
    for (int i = 0; i < m.ndef; i++)
        CHECK(!m.def[i].always || m.def[i].part < SHOP_FX_SMOKEA, "smoke definition %d ignores the option", i);
    for (int i = 0; i < all; i++) if (m.def[m.placement[i].def].part == SHOP_FX_RING) {
        shop_fx_reset(&fx, 7);
        for (int t = 0; t < 120; t++) shop_fx_step(&fx, &m, m.placement[i].group, m.placement[i].pos, 1 / 60.f, 0);
        CHECK(!fx.emitter[i].n == !m.def[m.placement[i].def].always, "ring %d with the option off", i);
    }

    /* steady counts beside each shop: rate x life of its own four emitters */
    const uint32_t open = hash_of("FREE_ROAM");
    for (int i = 0; i < all; i++) {
        const ShopPlacement *s = &m.placement[i];
        const ShopFxDef *f = &m.def[s->def];
        CHECK(f->rate * f->life < SHOP_FX_LIVE - 1, "definition %d needs %.0f particles", s->def, f->rate * f->life);
        if (s->group != open || f->part != SHOP_FX_RING) continue;
        shop_fx_reset(&fx, 7);
        for (int t = 0; t < 600; t++) shop_fx_step(&fx, &m, open, s->pos, 1 / 60.f, 1);
        for (int j = 0; j < all; j++) {
            const ShopFxDef *g = &m.def[m.placement[j].def];
            const int near = m.placement[j].group == open && shop_fx_near(&m.placement[j], s->pos, g->reach);
            const float steady = near ? g->rate * g->life : 0;
            CHECK(fabsf(fx.emitter[j].n - steady) <= 1.01f, "placement %d from %d: %d live, steady %.1f", j, i, fx.emitter[j].n, steady);
        }
    }
    free(region); free(stream);
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root);
    long gl = 0; unsigned char *global = n2_read_file(path, &gl);
    CHECK(global != NULL, "GLOBALB available");
    if (global) {
        event_markers_read(&m, global, gl);
        for (int family = 0; family < EVENT_FAMILIES; family++) {
            int parts = 0;
            for (int i = 0; i < m.nplacement; i++) {
                ShopFxDef *f = &m.def[m.placement[i].def];
                if (f->kind == family) parts |= 1 << f->part;
            }
            CHECK((parts & 3) == 3, "event family %d has icon and ring templates (parts %x)", family, parts);
            if (family == EVENT_SUV) CHECK(parts & (1 << SHOP_FX_SMOKEA), "SUV smoke template");
        }
        free(global);
    }
    return 1;
}

int main(int argc, char **argv) {
    synthetic();
    motion();
    sprites();
    int have = argc > 1 && argv[1][0] && data(argv[1]);
    printf("shop_markers_test: %d checks, %d failures%s\n", checks, failures, have ? "" : " (no game data)");
    return failures != 0;
}
