/* fe_lot_test -- synthetic checks of the M6 Car Lot (fe_lot.c) and its FeMenu wiring (fe_menu.c):
 * browsing + preview debounce, must_buy Back block, the purchase modal, owned car, roam requests from
 * the lot and from the career Garage. No retail data: the menu runs logic-only (no package).
 *
 * The retail block at the bottom walks the installed-car catalogue and asserts every model the lot
 * can list has a CAR_NAME_<model> key in LANGUAGES/English.bin. fe_lot.c builds that key at run time
 * (snprintf "CAR_NAME_%s" then ug_hash_upper), so no static scan can judge it and a missing key shows
 * the raw folder name ("PEUGOT" instead of "206") instead of failing. With $OPENUG2_DATA unset it
 * prints a SKIP and exits 77, which is not a pass. No retail bytes live in this file. */
#include "fe_lot.h"
#include "fe_menu.h"
#include "fe_screen.h"
#include "resource.h"
#include "ugui/ugui_bundle.h"
#include "ugui/ugui_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CK(c, msg) do { checks++; if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static FemRequest step(FeMenu *m, int frames) {
    FemRequest r; memset(&r, 0, sizeof r);
    for (int k = 0; k < frames; k++) { FemRequest q = fem_update(m, 1.0f / 30); if (q.kind) r = q; }
    return r;
}
static void key(FeMenu *m, SDL_Keycode k) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN; e.key.keysym.sym = k;
    fem_event(m, &e, NULL);
}

static void synthetic_checks(void) {
    FeLotCar cars[4]; memset(cars, 0, sizeof cars);
    const char *names[4] = { "PEUGOT", "FOCUS", "COROLLA", "240SX" };
    for (int i = 0; i < 4; i++) { snprintf(cars[i].name, sizeof cars[i].name, "%s", names[i]); cars[i].starter = 1; }

    /* ---- state machine ---- */
    FeLot l;
    fel_open(&l, cars, 4, 1, 0);
    CK(l.n == 4 && l.sel == 0 && !strcmp(fel_selected(&l), "PEUGOT"), "opens on the first car");
    CK(fel_input(&l, FES_IN_LEFT) == FEL_EV_NONE && l.sel == 0, "left at the first car does not wrap");
    fel_input(&l, FES_IN_RIGHT); fel_input(&l, FES_IN_RIGHT);
    CK(!strcmp(fel_selected(&l), "COROLLA"), "right browses");
    fel_advance(&l, 0.2f); CK(!l.preview[0], "preview debounced");
    fel_advance(&l, 0.2f); CK(!strcmp(l.preview, "COROLLA"), "preview after 0.3 s");
    fel_input(&l, FES_IN_RIGHT); fel_input(&l, FES_IN_RIGHT);
    CK(l.sel == 3 && !l.preview[0], "right stops at the last car, preview reset");
    CK(fel_input(&l, FES_IN_BACK) == FEL_EV_NONE && l.msg == FEL_MSG_MUST_BUY, "must_buy blocks Back");
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && l.purchase.open && l.purchase.focus == 1, "first Accept asks with No focused");
    fel_purchase_text(&l, NULL);
    CK(!strcmp(l.purchase.spec.message, "Do you want this stock 240SX?"), "formats the selected car into the template");
    CK(fel_input(&l, FES_IN_BACK) == FEL_EV_NONE && l.purchase.closing, "Back cancels the question");
    CK(fel_advance(&l, 1) == FEL_EV_NONE && !l.purchase.open, "cancel leaves the lot open");
    fel_input(&l, FES_IN_ACCEPT);
    CK(fel_input(&l, FES_IN_LEFT) == FEL_EV_NONE && l.purchase.open && l.purchase.focus == 0 && l.sel == 3, "Left selects Yes without browsing");
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && l.purchase.closing, "Yes starts the exit");
    CK(fel_advance(&l, .05f) == FEL_EV_NONE, "no purchase during the exit");
    CK(fel_advance(&l, 1) == FEL_EV_BUY && !strcmp(fel_selected(&l), "240SX"), "Yes buys the selected car");
    CK(fel_advance(&l, 1) == FEL_EV_NONE, "purchase is delivered once");
    fel_open(&l, cars, 4, 0, 1234);
    CK(fel_input(&l, FES_IN_BACK) == FEL_EV_LEAVE && l.bank == 1234, "Back leaves when not must_buy");
    cars[0].owned = 1;
    fel_open(&l, cars, 4, 0, 0);
    CK(l.sel == 1, "opens on the first car not owned");
    fel_input(&l, FES_IN_LEFT);
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && l.msg == FEL_MSG_SAME_CAR && !l.purchase.open, "owned car: SAME_CAR");
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE, "owned car never buys");
    cars[0].owned = 0;
    fel_open(&l, NULL, 0, 1, 0);
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && !fel_selected(&l)[0], "empty lot");

    /* ---- FeMenu wiring (logic only: no data root) ---- */
    FeMenu *m = fem_create("/nonexistent-openug2-data", NULL, 0);
    CK(m != NULL, "menu");
    if (!m) return;
    fem_open_lot(m, cars, 4, 1, 0);
    CK(fem_is_open(m) && fem_screen(m) == FEM_SCR_CAREER_LOT && !fem_visual_available(m), "lot opens (logic only)");
    key(m, SDLK_RIGHT); step(m, 15);
    CK(!strcmp(fem_preview_car(m), "FOCUS"), "lot preview follows the browsed car");
    key(m, SDLK_ESCAPE); FemRequest r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_screen(m) == FEM_SCR_CAREER_LOT, "must_buy: Back stays on the lot");
    key(m, SDLK_RETURN); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_lot_confirming(m), "first Accept only asks");
    key(m, SDLK_RETURN); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_lot_confirming(m), "default No is closing");
    r = step(m, 8);
    CK(r.kind == FEM_REQ_NONE && !fem_lot_confirming(m), "default No preserves the lot");
    key(m, SDLK_RETURN); step(m, 2);
    key(m, SDLK_LEFT); step(m, 2);
    key(m, SDLK_RETURN); r = step(m, 8);
    CK(r.kind == FEM_REQ_LOT_BUY && !strcmp(r.car, "FOCUS"), "Yes requests the selected car");
    key(m, SDLK_RETURN); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE, "locked after the request");
    fem_open_lot(m, cars, 4, 0, 500);
    key(m, SDLK_ESCAPE); r = step(m, 2);
    CK(r.kind == FEM_REQ_CAREER_ROAM, "leaving the lot requests roam");
    fem_close(m);
    CK(!fem_preview_car(m)[0], "no preview once closed");
    fem_open_career_garage(m);
    CK(fem_screen(m) == FEM_SCR_GARAGE, "career garage opens");
    key(m, SDLK_ESCAPE); r = step(m, 2);
    CK(r.kind == FEM_REQ_CAREER_ROAM, "leaving the career garage requests roam");
    fem_close(m);
    fem_open(m, FEM_SCR_GARAGE);
    key(m, SDLK_ESCAPE); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_screen(m) == FEM_SCR_MAIN, "Customize garage still returns to Main");
    fem_destroy(m);
}

/* ---- retail: every catalogue car needs a CAR_NAME_<model> key ------------------------------------ */

/* The 0x00039000 chunk of a language file, found exactly as ugui_assets.c does for the bundle copies
 * and as fe_sms_test.c does for its own retail check. */
typedef struct { const uint8_t *hdr; size_t len; int found; } StrTabSeek;
static int find_strtab(void *user, const UgChunkRef *c) {
    StrTabSeek *w = (StrTabSeek *)user;
    if (w->found) return 0;
    if (c->id == UG_CHUNK_STRINGS) { w->hdr = c->hdr; w->len = (size_t)(c->payload - c->hdr) + c->size; w->found = 1; return 1; }
    return 0;
}

static int load_language(UgStrTab *t, const char *root) {
    char path[1100], err[160] = "";
    UgBuf b = { 0, 0 };
    snprintf(path, sizeof path, "%s/LANGUAGES/English.bin", root);
    if (!ug_file_read(path, &b, err, sizeof err)) { fprintf(stderr, "retail: %s\n", err); return 0; }
    StrTabSeek w = { NULL, 0, 0 };
    if (!ug_chunks_walk(b.data, b.len, find_strtab, &w, err, sizeof err) || !w.found) {
        fprintf(stderr, "retail: no string table in English.bin (%s)\n", err);
        ug_buf_free(&b);
        return 0;
    }
    ug_strtab_init(t);
    if (!ug_strtab_load(t, w.hdr, w.len, err, sizeof err)) {
        fprintf(stderr, "retail: %s\n", err);
        ug_buf_free(&b);
        return 0;
    }
    ug_buf_free(&b);
    return 1;
}

/* [data] game_catalog.c calls a car traffic when CARS/<model>/TEXTURES.BIN is empty or absent, and
 * career_host.c:inst_list installs exactly the non-traffic cars -- which is what ch_lot_list hands the
 * lot, so that is the reachable set of fel_sync's CAR_NAME_<model>. The empty-file test is the
 * catalogue's own rule, deliberately not a name guess: FIRETRUCK looks like traffic and is not, and
 * COUPE does not look like traffic and is. Names stay capped at the 63 characters res_list_cars can
 * produce, so "CAR_NAME_" plus the name always fits fel_sync's 64-byte key buffer. -1 is a listing
 * failure, never a pass. */
#define LOT_NAME_MAX 63
#define LOT_STRIFY(x) #x
#define LOT_MAXSTR(x) LOT_STRIFY(x)
static int catalogue_cars(const char *root, char (*names)[LOT_NAME_MAX + 1], int cap) {
    char (*list)[64] = malloc(128 * sizeof *list);
    if (!list) return -1;
    int sel = 0, n = res_list_cars(root, list, 128, "", &sel);
    int out = 0;
    for (int i = 0; i < n; i++) {
        char p[1300];
        snprintf(p, sizeof p, "%s/CARS/%s/TEXTURES.BIN", root, list[i]);
        FILE *f = fopen(p, "rb");
        if (!f) continue;                                   /* res_list_cars already required GEOMETRY.BIN */
        int empty = fseek(f, 0, SEEK_END) == 0 && ftell(f) == 0;
        fclose(f);
        if (empty) continue;                                /* a traffic body: retail never names it */
        if (strlen(list[i]) > LOT_NAME_MAX) {               /* fel_sync's key buffer would truncate */
            fprintf(stderr, "model name %.64s is longer than the lot key buffer allows\n", list[i]);
            free(list);
            return -1;
        }
        if (out >= cap) { free(list); return -1; }
        snprintf(names[out++], LOT_NAME_MAX + 1, "%s", list[i]);
    }
    free(list);
    return out;
}

static int retail_check(const char *root) {
    char names[128][LOT_NAME_MAX + 1];
    int n = catalogue_cars(root, names, (int)(sizeof names / sizeof names[0]));
    if (n < 0) { fprintf(stderr, "retail: catalogue could not be listed\n"); return 1; }
    if (n == 0) { fprintf(stderr, "retail: no installed car found to check (a vacuous pass)\n"); return 1; }
    UgStrTab lang;
    if (!load_language(&lang, root)) return 1;
    int missing = 0;
    for (int i = 0; i < n; i++) {
        /* The explicit precision keeps the compiler's bound proof as narrow as the cap above; the
         * key is what fel_sync builds, so a longer name would hash differently. */
        char key[80];
        snprintf(key, sizeof key, "CAR_NAME_%." LOT_MAXSTR(LOT_NAME_MAX) "s", names[i]);
        if (!ug_strtab_get(&lang, ug_hash_upper(key))) {
            fprintf(stderr, "retail: %s missing from English.bin: the lot would show \"%.31s\"\n", key, names[i]);
            missing++;
        }
    }
    /* The caption wm_snapshot picks for this screen's map icon, and the crib it returns from.
     * The world map has no fallback text for a caption, so a key that stops resolving paints
     * nothing; nothing else in the build checks these two at run time. */
    static const char *const captions[] = {"MINIMAP_CARLOT", "MINIMAP_GARAGE"};
    for (int i = 0; i < 2; i++) {
        const char *text = ug_strtab_get(&lang, ug_hash_upper(captions[i]));
        CK(text && *text, captions[i]);
    }
    ug_strtab_free(&lang);
    printf("retail: %d installed cars, %d missing CAR_NAME_<model>\n", n, missing);
    return missing ? 1 : 0;
}

/* Retail runtime rating captures (0x5b53a0 / 0x5b6a20 / 0x5b5490),
 * recorded in docs/parity/CAREER-LOT-CAMERA.md. */
static void retail_selection_check(FeLot *lot, GvScreen *screen) {
    static const float expected[][3] = {
        {0.093f, 0.030f, 0.405f}, /* MIATA */
        {0.249f, 0.275f, 0.509f}, /* SKYLINE */
    };
    static const uint32_t fills[] = {0x30cf3780u, 0x164274cbu, 0x4ff66e8du};
    static const uint32_t handles[] = {0xdb1ce262u, 0xd14c1fcdu, 0x1b13da4fu};
    static const float starts[] = {-284.3158f, -82.32f, 115.68f};
    static const char *const logos[] = {
        "CARSELECT_MANUFACTURER_MAZDA", "CARSELECT_MANUFACTURER_NISSAN",
    };
    UgScene *scene = &screen->scene;
    int logo = ug_scene_find_name(scene, 0x3e01ad1du);
    int group = ug_scene_find_name(scene, 0xf5a9d520u);
    CK(logo >= 0 && group >= 0, "lot logo and ratings group bind");
    if (logo < 0 || group < 0) return;
    const UgNode *image = &scene->nodes[logo];
    const UgFngObject *authored = image->obj;
    CK(fabsf(authored->pos[0] + 158.f) < 0.01f &&
       fabsf(authored->pos[1] + 145.f) < 0.01f &&
       fabsf(authored->pos[2] - 6.f) < 0.01f &&
       fabsf(authored->size[0] - 128.f) < 0.01f &&
       fabsf(authored->size[1] - 64.f) < 0.01f,
       "manufacturer image has the retail FNG bounds");
    const UgProps image_props = image->props;
    for (int car = 0; car < 2; car++) {
        if (car) fel_input(lot, FES_IN_RIGHT);
        fel_sync(lot, screen);
        CK(lot->car[car].rated, lot->car[car].name);
        CK(!scene->nodes[group].app_hidden, "selected stock car shows ratings");
        for (int bar = 0; bar < 3; bar++) {
            CK(fabsf(lot->car[car].rating[bar] - expected[car][bar]) <= 0.00051f,
               "stock rating matches the retail capture");
            int fill = ug_scene_find_name(scene, fills[bar]);
            CK(fill >= 0 && fabsf(scene->nodes[fill].props.w[UG_P_SIZE] -
                                  164.f * expected[car][bar]) <= 0.084f,
               "fill width matches the retail rating on the 164-unit track");
            int handle = ug_scene_find_name(scene, handles[bar]);
            CK(handle >= 0 && fabsf(scene->nodes[handle].we -
                                    (starts[bar] + 164.f * expected[car][bar])) <= 0.1f,
               "handle follows the retail rating on the 164-unit track");
        }
        uint32_t key = ug_hash_upper(logos[car]);
        int tex = image->tex_override;
        CK(!image->app_hidden && tex > 0 && screen->assets->tex.t[tex - 1].key == key,
           "manufacturer texture follows selection");
        CK(memcmp(&image_props, &image->props, sizeof image_props) == 0,
           "swapping the logo preserves the evaluated FNG properties");
    }
}

static void retail_fade_check(const char *root) {
    UgAssets assets = {0};
    char status[256] = "";
    int loaded = ug_assets_open(&assets, root, NULL, status, sizeof status);
    CK(loaded, status);
    if (!loaded) return;
    FeLotCar cars[] = {{.name = "MIATA"}, {.name = "SKYLINE"}};
    FeLot lot;
    fel_open(&lot, cars, 2, 0, 0);
    GvScreen screen = {0};
    int bound = fel_bind(&lot, &screen, &assets);
    CK(bound, screen.status);
    if (bound) {
        const uint32_t fade = 0x5b0d9106u;
        int target = -1;
        for (int i = 0; i < screen.scene.n; i++) {
            UgNode *node = &screen.scene.nodes[i];
            if (node->pl.cur && node->pl.cur->id == fade) {
                target = i;
                break;
            }
        }
        CK(target >= 0, "Init -> CALL starts FadeIn at screen load");
        if (target >= 0) {
            UgNode *node = &screen.scene.nodes[target];
            gv_screen_update(&screen, 40);
            CK(node->props.w[UG_P_COLOR + 3] == 0, "transparent at 40 ms");
            gv_screen_update(&screen, 70);
            float midpoint = node->props.w[UG_P_COLOR + 3];
            CK(midpoint > 0 && !screen.enter_done, "fading at 110 ms");
            gv_screen_update(&screen, 70);
            CK(node->props.w[UG_P_COLOR + 3] > midpoint, "final opacity at 180 ms");
            CK(screen.enter_done, "CALL posts INIT_COMPLETE at 180 ms");
        }
    }
    if (bound) retail_selection_check(&lot, &screen);
    gv_screen_free(&screen);
    ug_assets_close(&assets);
}

int main(void) {
    synthetic_checks();
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) {
        printf("SKIP retail check: OPENUG2_DATA unset (a skip is not a pass)\n");
        printf("fe_lot_test: %s (%d checks, %d failed) + retail SKIPPED\n", fails ? "FAIL" : "PASS", checks, fails);
        return fails ? 1 : 77;
    }
    retail_fade_check(root);
    int bad = retail_check(root);
    checks++;
    if (bad) fails++;
    printf("fe_lot_test: %s (%d checks, %d failed) + retail %s\n", (fails || bad) ? "FAIL" : "PASS",
           checks, fails, bad ? "FAIL" : "ok");
    return (fails || bad) ? 1 : 0;
}
