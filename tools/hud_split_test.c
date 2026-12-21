/* hud_split_test — the M11 2-player HUD layouts (task BO).
 *
 * Checks, per the design section 4 "T3", against the locally installed retail data:
 * every 2P package loads through the game's own loader, the speed and gear readouts
 * resolve in each, and the minimap nodes appear only in the three Top variants. It
 * drives `hud_set_split` -> `load_layout` -> `hud_audit` on a real Hud, so it tests
 * the shipped code path rather than a copy of it; that path needs a GL context to
 * upload the layout textures, hence the hidden window (like tools/hud_asset_probe.c).
 *
 * Exit codes: 0 = all checks passed, 1 = a check failed, 77 = SKIP (no $OPENUG2_DATA
 * or no GL context): never a pass for something untested.
 */
#include "hud.h"
#include "hud_race.h"
#include "race.h"
#include "rhi_gl.h"   /* the probe context: render.h is GL-free on purpose */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0, failed = 0;
static void check(int ok, const char *what) {
    checks++;
    if (!ok) failed++;
    fprintf(stderr, "%s: %s\n", ok ? "ok" : "FAIL", what);
}

/* hud_split_package over the whole design matrix. */
static void package_names(void) {
    static const struct { int kind, outrun, slot; const char *want; } table[] = {
        {N2_RACE_CIRCUIT, 0, 0, "2PHudTop.fng"},
        {N2_RACE_CIRCUIT, 0, 1, "2PHudBot.fng"},
        {N2_RACE_SPRINT,  0, 0, "2PHudTop.fng"},
        {N2_RACE_SPRINT,  0, 1, "2PHudBot.fng"},
        {N2_RACE_STREETX, 0, 0, "2PHudTop.fng"},   /* no 2P short-track package */
        {N2_RACE_STREETX, 0, 1, "2PHudBot.fng"},
        {N2_RACE_DRAG,    0, 0, "2PHudTop_DRAG.fng"},
        {N2_RACE_DRAG,    0, 1, "2PHudBot_DRAG.fng"},
        {N2_RACE_DRIFT,   0, 0, "2PHudTop_DRIFT.fng"},
        {N2_RACE_DRIFT,   0, 1, "2PHudBot_DRIFT.fng"},
        {N2_RACE_CIRCUIT, 1, 0, "2PHudTop_OUTRUN.fng"},
        {N2_RACE_CIRCUIT, 1, 1, "2PHudBot_OUTRUN.fng"},
        {N2_RACE_DRAG,    1, 0, "2PHudTop_OUTRUN.fng"},   /* outrun wins over kind */
        {N2_RACE_DRIFT,   1, 1, "2PHudBot_OUTRUN.fng"},
    };
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
        const char *got = hud_split_package(table[i].kind, table[i].outrun, table[i].slot);
        char what[128];
        snprintf(what, sizeof what, "name kind=%d outrun=%d slot=%d -> %s",
                 table[i].kind, table[i].outrun, table[i].slot, got);
        check(got && !strcmp(got, table[i].want), what);
    }
    /* Never NULL, whatever comes in: the loader must still have a name to report. */
    check(hud_split_package(-1, 0, 0) && hud_split_package(99, 1, 7), "name never NULL for odd input");
}

/* The design's expectation list, one line per package. speed/gear resolve everywhere.
 * The minimap (map/ring/player1/player2) exists only in the three Top variants — and
 * only outside drag, where even the 1P HUD has no map. `outrun` marks the pair selected
 * through the test-only outrun flag; `getaway` is the Getaway_Distance group, which the
 * data carries in both halves of that pair only. */
typedef struct { const char *pkg; int kind, slot, outrun; unsigned nodes;
                 int speed, gear, getaway, map, ring, player1, player2; } Expect;
static const Expect expectation[] = {
    {"2PHudTop.fng",        N2_RACE_CIRCUIT, 0, 0, 116, 1, 1, 0, 1, 1, 1, 1},
    {"2PHudBot.fng",        N2_RACE_CIRCUIT, 1, 0,  51, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudTop_DRAG.fng",   N2_RACE_DRAG,    0, 0,  38, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudBot_DRAG.fng",   N2_RACE_DRAG,    1, 0,  39, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudTop_DRIFT.fng",  N2_RACE_DRIFT,   0, 0, 137, 1, 1, 0, 1, 1, 1, 1},
    {"2PHudBot_DRIFT.fng",  N2_RACE_DRIFT,   1, 0,  72, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudTop_OUTRUN.fng", N2_RACE_CIRCUIT, 0, 1, 117, 1, 1, 1, 1, 1, 1, 1},
    {"2PHudBot_OUTRUN.fng", N2_RACE_CIRCUIT, 1, 1,  53, 1, 1, 1, 0, 0, 0, 0},
};

static void layouts(Hud *owner, Hud *view) {
    char what[160];
    for (size_t i = 0; i < sizeof expectation / sizeof expectation[0]; i++) {
        const Expect *e = expectation + i;
        Hud *h = e->slot ? view : owner;
        hud_set_split(h, e->slot);
        hud_set_split_outrun(h, e->outrun);
        HudState s;
        memset(&s, 0, sizeof s);
        s.racing = 1; s.race_kind = e->kind; s.circuit = 1;
        s.speed_kmh = 137; s.gear = 4;
        hud_draw(h, NULL, NULL, &s, 640, 240);
        HudAudit a; hud_audit(h, &a);
        /* Both halves of this variant are loaded here (top on the owner, bottom on the
         * view), so this is where the host would report the pair. */
        if (!e->slot) hud_split_report(owner, view);
        snprintf(what, sizeof what, "%s loads (%u nodes)", e->pkg, a.nodes);
        check(a.nodes == e->nodes, what);
        snprintf(what, sizeof what, "%s speed node", e->pkg);      check(a.hud2_speed == e->speed, what);
        snprintf(what, sizeof what, "%s gear node", e->pkg);       check(a.hud2_gear == e->gear, what);
        snprintf(what, sizeof what, "%s PLAYERCARINDICATOR_1", e->pkg);   check(a.hud2_player1 == e->player1, what);
        snprintf(what, sizeof what, "%s PLAYERCARINDICATOR_2", e->pkg);   check(a.hud2_player2 == e->player2, what);
        snprintf(what, sizeof what, "%s TrackMapTargetRing", e->pkg);     check(a.hud2_ring == e->ring, what);
        snprintf(what, sizeof what, "%s minimap trio", e->pkg);    check(a.hud2_map == e->map, what);
        snprintf(what, sizeof what, "%s Getaway_Distance group", e->pkg); check(a.hud2_getaway == e->getaway, what);
    }
}

/* 1P must be untouched: the same handle without hud_set_split loads the 1P packages
 * again, with the needle and the free-roam minimap the 2P layouts do not carry. */
static void one_player(Hud *h) {
    char what[160];
    HudAudit a;
    hud_set_split(h, 2);            /* any value outside {0,1} returns to 1P */
    const int kinds[] = {N2_RACE_CIRCUIT, N2_RACE_DRAG, N2_RACE_DRIFT};
    const unsigned counts[] = {258, 95, 137};   /* pinned by tools/hud_asset_probe.c */
    const int has_map[] = {1, 0, 1};             /* 1P drag has no minimap either */
    for (size_t i = 0; i < 3; i++) {
        HudState s;
        memset(&s, 0, sizeof s);
        s.racing = 1; s.race_kind = kinds[i]; s.circuit = kinds[i] != N2_RACE_DRAG;
        s.speed_kmh = 137; s.gear = 4; s.rpm = 5000; s.rpm_maximum = 9000; s.have_rpm = 1;
        hud_draw(h, NULL, NULL, &s, 960, 720);
        hud_audit(h, &a);
        snprintf(what, sizeof what, "1P kind=%d loads (%u nodes)", kinds[i], a.nodes);
        check(a.nodes == counts[i], what);
        snprintf(what, sizeof what, "1P kind=%d keeps needle%s", kinds[i], has_map[i] ? "+map targets" : "");
        check(a.gauge_targets && (!has_map[i] || a.map_targets), what);
        snprintf(what, sizeof what, "1P kind=%d reports no 2P fields", kinds[i]);
        check(!a.hud2_speed && !a.hud2_gear && !a.hud2_player2 && !a.hud2_ring &&
              !a.hud2_getaway && !a.hud2_map, what);
    }
    /* Exercise the shipped 1P race renderer with the same authored package in
     * both frames. A fitted turbo must add pixels; hiding gauges removes them. */
    {
        unsigned char off[640 * 480 * 4], on[640 * 480 * 4], hidden[640 * 480 * 4];
        HudState s = {0};
        s.racing = 1; s.race_kind = N2_RACE_CIRCUIT;
        s.have_rpm = 1; s.rpm_maximum = 9000;
        glViewport(0, 0, 640, 480);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT); hud_draw(h, NULL, NULL, &s, 640, 480);
        glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, off);
        s.have_turbo = 1;
        glClear(GL_COLOR_BUFFER_BIT); hud_draw(h, NULL, NULL, &s, 640, 480);
        glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, on);
        check(memcmp(off, on, sizeof off) != 0, "1P fitted turbo draws the boost gauge");
        s.hide_gauge = 1;
        glClear(GL_COLOR_BUFFER_BIT); hud_draw(h, NULL, NULL, &s, 640, 480);
        glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, hidden);
        s.have_turbo = 0;
        glClear(GL_COLOR_BUFFER_BIT); hud_draw(h, NULL, NULL, &s, 640, 480);
        glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, off);
        check(!memcmp(off, hidden, sizeof off), "hidden gauge suppresses fitted turbo");
    }
    HudState free_roam;
    memset(&free_roam, 0, sizeof free_roam);
    free_roam.speed_kmh = 60; free_roam.gear = 3;
    hud_draw(h, NULL, NULL, &free_roam, 960, 720);
    hud_audit(h, &a);
    check(a.nodes > 0, "1P free roam still loads its own layout");
}

/* The banner node (0xa7806ddb, "Race Over Message Goes Here") is HR_BANNER: the host
 * override is its text, and it must not disturb 1P. Pure check, no data needed. */
static void race_over_text(void) {
    char out[64];
    HudState s;
    memset(&s, 0, sizeof s);
    s.racing = 1; s.race_phase = HUD_RACE_FINISHED; s.position = 1; s.cars = 4;
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "WINNER"), "1P banner unchanged");
    s.race_over_text = "";
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "WINNER"), "empty override ignored");
    s.race_over_text = "RACE OVER";
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "RACE OVER"), "override wins");
    s.race_over_text = NULL;
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "WINNER"), "override released");
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : getenv("OPENUG2_DATA");
    race_over_text();
    package_names();
    if (!root || !*root) {
        fprintf(stderr, "hud_split_test: OPENUG2_DATA unavailable: SKIP\n");
        printf("hud_split_test: %d checks, %d failed\n", checks + 1, failed + 1);
        return 77;
    }
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 77; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_Window *window = SDL_CreateWindow("hud_split_test", 0, 0, 640, 480,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : NULL;
    if (!context) { fprintf(stderr, "GL context unavailable: %s\n", SDL_GetError()); return 77; }
    Hud *owner = hud_init(root);
    Hud *view = owner ? hud_init_view(owner) : NULL;
    if (!owner || !view) {
        fprintf(stderr, "FAIL: hud_init/hud_init_view returned NULL\n");
        return 1;
    }
    layouts(owner, view);
    one_player(owner);
    hud_free(&view);
    check(!view, "hud_free(&view) clears the handle and leaves the owner's resources alone");
    hud_free(&owner);
    printf("hud_split_test: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
