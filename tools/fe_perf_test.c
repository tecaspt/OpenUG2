/* fe_perf_test -- synthetic checks of the Performance Shop screens (fe_perf.c) and their FeMenu wiring (fe_menu.c):
 * category / package / single-part navigation, locked level, owned package and part, funds caption, the two-step
 * purchase, refresh after a purchase, roam request. No retail data: the menu runs logic-only (no package). */
#include "fe_perf.h"
#include "fe_menu.h"
#include "fe_screen.h"
#include "fe_dyno_style.h"
#include "fe_dyno_nos_view.h"
#include "gui_view.h"
#include "ugui/ugui_assets.h"
#include <stdlib.h>

#include <stdio.h>
#include <string.h>

static int fails, checks;
static uint8_t saved_tuning[5][41];
static int save_should_fail, curve_calls, curve_record;
static uint8_t curve_tune[41];
static int dyno_curve_source(void *user, const uint8_t *record, float *curve) {
    (void)user; curve_calls++; curve_record=record[3]; memcpy(curve_tune, record, sizeof curve_tune);
    for (int i=0;i<9;i++) curve[i]=.1f+.01f*i;
    return 1;
}
static int save_tuning(void *user, const uint8_t *records) {
    (void)user; if (save_should_fail) return -1;
    memcpy(saved_tuning, records, sizeof saved_tuning); return 0;
}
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
static void level(FePerfShop *s, int cat, int lvl, int open, int n, int32_t part_price, int first_comp) {
    FePerfLevel *L = &s->cat[cat].lvl[lvl - 1];
    L->n = (uint8_t)n; L->open = (uint8_t)open; L->full = 0;
    for (int i = 0; i < n; i++) {
        L->part[i].comp = (int16_t)(first_comp + i); L->part[i].price = part_price; L->part[i].name_key = 0x1000u + (uint32_t)i;
        L->full += part_price;
    }
    L->price = L->full * 9 / 10;
}

int main(void) {
    {
        UgFngObject objects[6] = {{0}}; UgNode nodes[6] = {{0}};
        UgScene scene = {.nodes=nodes,.n=6};
        uint32_t names[] = {0xed03d1d3u,0x100u,0x9c90d375u,0x654668ecu,0x101u,0x7b2dd6dbu};
        for (int i=0;i<6;i++) { objects[i].name_hash=names[i]; nodes[i].obj=&objects[i];
            nodes[i].parent=-1; nodes[i].app_hidden=1; }
        nodes[1].parent=0; nodes[2].tex=nodes[3].tex=nodes[5].tex=1;
        CK(fe_dyno_nos_bind(&scene) && !nodes[0].app_hidden && !nodes[1].app_hidden &&
           !nodes[3].app_hidden && nodes[2].app_hidden && nodes[4].app_hidden,
           "nitrous graph shows authored grid and controls without sample marker");
        nodes[2].tex=0;
        CK(!fe_dyno_nos_bind(&scene), "nitrous graph falls back when marker texture is absent");
        char caption[48];
        fe_dyno_nos_title(caption,sizeof caption,"Torque ( %s )","Nm");
        CK(!strcmp(caption,"Torque ( Nm )"), "nitrous caption inserts metric unit");
        fe_dyno_nos_title(caption,sizeof caption,"%s torque","ft-lbs");
        CK(!strcmp(caption,"ft-lbs torque"), "nitrous caption follows localized placeholder order");
    }
    {
        GuiCarousel car; UgTrack tracks[2] = {0}; UgScript scripts[2] = {0};
        UgFngObject object = {0}; UgNode node = {0}; UgScene scene = {0};
        for (int i = 0; i < 2; ++i) {
            tracks[i].type = UG_VT_COLOR; tracks[i].prop = UG_P_COLOR;
            tracks[i].has_base = 1; tracks[i].base.v[3] = i ? 255 : 0;
            scripts[i].id = i ? 0x001ca7c0u : 0x0016a259u;
            scripts[i].tracks = &tracks[i]; scripts[i].ntracks = 1;
        }
        object.name_hash = 0xa2f11b13u; node.obj = &object;
        node.pl.scripts = scripts; node.pl.nscripts = 2;
        scene.nodes = &node; scene.n = 1;
        gc_init(&car, 0); gc_set_entries(&car, 7, NULL); gc_snap_to(&car, 0);
        fe_dyno_style(&car, &scene, 2u, 0);
        CK(gc_alpha(&car, 0) == 150 && node.props.w[UG_P_COLOR+3] == 255,
           "unavailable selected category fades and shows lock");
        gc_snap_to(&car, 1); fe_dyno_style(&car, &scene, 2u, 1);
        CK(gc_alpha(&car, 1) == 255 && node.props.w[UG_P_COLOR+3] == 0,
           "available selected category is opaque and hides lock");
        CK(fe_dyno_row_rank((1u << 1) | (1u << 4) | (1u << 7), 1) == 0 &&
           fe_dyno_row_rank((1u << 1) | (1u << 4) | (1u << 7), 4) == 1 &&
           fe_dyno_row_rank((1u << 1) | (1u << 4) | (1u << 7), 7) == 2,
           "unavailable parameters do not leave gaps in authored row numbering");
        CK(fe_dyno_name_key(3)==0x0b161ec3u && fe_dyno_name_key(9)==0x6a71e798u &&
           fe_dyno_name_key(24)==0xfe82fde0u && fe_dyno_name_key(25)==0,
           "dyno parameter titles follow the retail dispatch table");
        uint32_t lo,hi;
        CK(fe_dyno_endpoint_keys(3,&lo,&hi) && lo==0x26033125u && hi==0xe66708f3u &&
           fe_dyno_endpoint_keys(18,&lo,&hi) && lo==0x001c0cc9u && hi==0x02cbdc28u &&
           !fe_dyno_endpoint_keys(10,&lo,&hi), "dyno endpoint labels follow the category builders");
        int first=fe_dyno_window(0,5,9,6);
        CK(first==0 && fe_dyno_window(first,6,9,6)==1,
           "dyno viewport scrolls when selection crosses the lower edge");
        first=fe_dyno_window(1,0,9,6);
        CK(first==0 && fe_dyno_window(3,8,9,6)==3 && fe_dyno_window(3,2,9,6)==2,
           "dyno viewport follows selection back across its upper edge");
        GvAnchor anchor={.found=1,.x=-151,.y=-46,.w=250,.h=42};
        float x,y,step;
        CK(fe_dyno_row_anchor(&anchor,&x,&y,&step) && x==-276 && y==-70 && step==42,
           "dyno rows start at the title master and use its height");
    }
    static FePerfShop shop;
    memset(&shop, 0, sizeof shop);
    shop.bank = 1000;
    level(&shop, 1, 1, 1, 2, 300, 0);          /* transmission: Street open */
    level(&shop, 3, 1, 1, 3, 200, 10);         /* engine: Street open ($540), Pro locked */
    level(&shop, 3, 2, 0, 2, 900, 13);
    level(&shop, 8, 1, 1, 1, 5000, 20);        /* tires: Street open, too expensive */

    /* ---- state machine ---- */
    static FePerf p;
    fpr_open(&p, &shop);
    CK(p.page == FEP_PAGE_CAT && p.ncats == 3 && fpr_cat(&p) == 1, "categories with packages only, first focused");
    CK(fpr_input(&p, FES_IN_LEFT) == FEP_EV_NONE && fpr_cat(&p) == 1, "left at the first category does not wrap");
    CK(fpr_input(&p, 6) == FEP_EV_NONE && fpr_cat(&p) == 1, "down ignored on a carousel");
    fpr_input(&p, FES_IN_RIGHT);
    CK(fpr_cat(&p) == 3, "right browses to engine");
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_PAGE && p.page == FEP_PAGE_PKG, "Accept opens the packages");
    CK(p.npkgs == 3 && fpr_level(&p) == 1, "Street, Pro, Choose Individual Parts; Street focused");
    CK(!strcmp(fpr_package(&p), "UI_ChoosePerformancePackage.fng"), "package page package");
    fpr_input(&p, FES_IN_RIGHT);
    CK(fpr_level(&p) == 2 && fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.msg == FEP_MSG_LOCKED && !p.confirm, "locked level: LOCKED");
    fpr_input(&p, FES_IN_LEFT);
    CK(p.msg == FEP_MSG_NONE, "browsing clears the caption");
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.confirm && p.msg == FEP_MSG_CONFIRM, "first Accept asks");
    CK(fpr_input(&p, FES_IN_BACK) == FEP_EV_NONE && !p.confirm && p.page == FEP_PAGE_PKG, "Back cancels the question");
    fpr_input(&p, FES_IN_ACCEPT);
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_BUY && p.buy_cat == 3 && p.buy_lvl == 1 && p.buy_comp == -1, "second Accept buys the package");

    /* refresh after a purchase: package owned, bank debited, position kept */
    shop.bank -= shop.cat[3].lvl[0].price;
    for (int i = 0; i < 3; i++) shop.cat[3].lvl[0].part[i].owned = 1;
    shop.cat[3].lvl[0].owned_all = 1;
    fpr_refresh(&p, &shop, FEP_MSG_NONE);
    CK(p.page == FEP_PAGE_PKG && fpr_cat(&p) == 3 && fpr_level(&p) == 1 && p.shop.bank == 460, "refresh keeps the page and selection");
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.msg == FEP_MSG_OWNED && !p.confirm, "owned package: OWNED");
    fpr_refresh(&p, &shop, FEP_MSG_NO_FUNDS);
    CK(p.msg == FEP_MSG_NO_FUNDS, "host refusal caption");

    /* single parts */
    fpr_input(&p, FES_IN_RIGHT); fpr_input(&p, FES_IN_RIGHT);
    CK(fpr_level(&p) == FEP_SPECIFIC, "Choose Individual Parts focused");
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_PAGE && p.page == FEP_PAGE_PARTS && p.nrows == 3, "parts page lists only unlocked parts");
    CK(!strcmp(fpr_package(&p), "UI_BuyPerformanceParts.fng"), "parts page package");
    CK(p.row_sel == 0, "every open part owned: first row focused");
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.msg == FEP_MSG_OWNED, "owned part: OWNED");
    fpr_input(&p, 6); fpr_input(&p, 6); fpr_input(&p, 6);
    CK(p.row_sel == 2, "down stops at the last row");
    {   /* a paid part of a locked level is listed, free and asks the install question */
        shop.cat[3].lvl[1].part[1].bought = 1; shop.cat[3].lvl[1].part[1].worse = 1; shop.cat[3].lvl[1].part[1].price = 0;
        fpr_refresh(&p, &shop, FEP_MSG_NONE);
        fpr_input(&p, 6);
        CK(p.nrows == 4 && p.row_sel == 3 && fpr_question(&p) == 0xf1bd1a8au, "paid part listed, warned about");
        CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.confirm && fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_BUY && p.buy_comp == 14,
           "paid part installs");
    }
    CK(fpr_input(&p, FES_IN_BACK) == FEP_EV_PAGE && p.page == FEP_PAGE_PKG, "Back: parts -> packages");
    CK(fpr_input(&p, FES_IN_BACK) == FEP_EV_PAGE && p.page == FEP_PAGE_CAT && fpr_cat(&p) == 3, "Back: packages -> categories");
    fpr_input(&p, FES_IN_RIGHT);
    fpr_input(&p, FES_IN_ACCEPT);
    CK(fpr_cat(&p) == 8 && fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.msg == FEP_MSG_NO_FUNDS && !p.confirm, "price above bank: NO_FUNDS");
    fpr_input(&p, FES_IN_RIGHT); fpr_input(&p, FES_IN_ACCEPT);
    CK(p.page == FEP_PAGE_PARTS && fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && p.msg == FEP_MSG_NO_FUNDS, "single part above bank: NO_FUNDS");
    shop.bank = 6000; fpr_refresh(&p, &shop, FEP_MSG_NONE);
    fpr_input(&p, FES_IN_ACCEPT);
    CK(fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_BUY && p.buy_cat == 8 && p.buy_lvl == 1 && p.buy_comp == 20, "second Accept buys the part");
    fpr_input(&p, FES_IN_BACK); fpr_input(&p, FES_IN_BACK);
    CK(fpr_input(&p, FES_IN_BACK) == FEP_EV_LEAVE, "Back from the categories leaves");
    fpr_open(&p, NULL);
    CK(p.ncats == 0 && fpr_input(&p, FES_IN_ACCEPT) == FEP_EV_NONE && fpr_input(&p, FES_IN_BACK) == FEP_EV_LEAVE, "empty shop");

    /* ---- FeMenu wiring (logic only: no data root) ---- */
    shop.bank = 1000;
    FeMenu *m = fem_create("/nonexistent-openug2-data", NULL, 0);
    CK(m != NULL, "menu");
    if (!m) { printf("fe_perf_test: FAIL\n"); return 1; }
    fem_open_perf(m, &shop);
    CK(fem_is_open(m) && fem_screen(m) == FEM_SCR_CAREER_PERF && !fem_visual_available(m), "perf shop opens (logic only)");
    key(m, SDLK_RETURN); step(m, 2);
    key(m, SDLK_RETURN); FemRequest r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE, "first Accept on Street only asks");
    key(m, SDLK_RETURN); r = step(m, 2);
    CK(r.kind == FEM_REQ_PERF_BUY && r.perf_cat == 1 && r.perf_lvl == 1 && r.perf_comp == -1, "second Accept requests the package");
    key(m, SDLK_ESCAPE); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_screen(m) == FEM_SCR_CAREER_PERF, "locked after the request");
    fem_perf_refresh(m, &shop, FEP_MSG_NO_FUNDS);
    key(m, SDLK_ESCAPE); r = step(m, 2);
    key(m, SDLK_ESCAPE); r = step(m, 2);
    CK(r.kind == FEM_REQ_CAREER_ROAM, "refresh unlocks; leaving the shop requests roam");
    fem_close(m);
    uint8_t tune[5][41]; memset(tune, 100, sizeof tune);
    tune[0][23]=105; tune[0][32]=107;
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    fem_dyno_scalar_setup(m, 3, 0, -1, 1);
    CK(fem_screen(m) == FEM_SCR_DYNO, "dyno opens");
    const float dyno_curve[9] = {.1f,.12f,.14f,.16f,.18f,.17f,.16f,.15f,.14f};
    fem_dyno_set_curve_source(m, dyno_curve_source);
    fem_dyno_start(m, dyno_curve, 800, 7500);
    CK(curve_calls == 1 && curve_record == 100 && curve_tune[23] == 105 && curve_tune[32] == 107, "dyno requests both live curve records");
    fem_dyno_start(m, dyno_curve, 800, 7500);
    CK(curve_calls == 2, "dyno rebuilds the curve for a new run");
    key(m, SDLK_ESCAPE); step(m, 1); /* initial chart -> main */
    key(m, SDLK_RETURN); step(m, 1); /* main -> setting */
    key(m, SDLK_RETURN); step(m, 1); /* setting -> categories */
    key(m, SDLK_RETURN); step(m, 1); /* suspension */
    key(m, SDLK_RIGHT); step(m, 1);  /* first value */
    key(m, SDLK_ESCAPE); step(m, 1);
    key(m, SDLK_ESCAPE); step(m, 1);
    key(m, SDLK_ESCAPE); step(m, 1);
    key(m, SDLK_RIGHT); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1); /* run with unsaved edits */
    CK(curve_calls == 3 && curve_record == 103, "dyno run requests the edited curve");
    key(m, SDLK_ESCAPE); step(m, 1);
    save_should_fail = 1;
    key(m, SDLK_ESCAPE); step(m, 1);
    CK(fem_screen(m) == FEM_SCR_DYNO, "failed save keeps editing session");
    save_should_fail = 0;
    key(m, SDLK_ESCAPE); step(m, 1);
    CK(fem_screen(m) == FEM_SCR_CRIB, "dyno returns to crib");
    CK(saved_tuning[0][3] == 103 && saved_tuning[0][0] == 100, "editing saves selected value");
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    fem_dyno_nos_setup(m, 2, 1, 3, 0.5f, 0.4f, 0.6f);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    for (int i = 0; i < 6; i++) { key(m, SDLK_RIGHT); step(m, 1); }
    key(m, SDLK_RETURN); step(m, 1); /* nitrous */
    key(m, SDLK_RIGHT); step(m, 1);
    key(m, SDLK_DOWN); step(m, 1); /* NOS ignores up/down */
    for (int i = 0; i < 4; i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][16] == 110 && saved_tuning[0][17] == 90,
       "nitrous left/right edits depletion and ignores down");
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    const float gear_base[6]={3,2.97f,2,1.5f,1.1f,.8f};
    const float gear_low[6]={-1,-1,-1,-1,-1,-.5f}, gear_high[6]={1,1,1,1,1,1};
    fem_dyno_gear_setup(m,0,6,10,1,gear_base,gear_base,gear_low,gear_high);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RIGHT); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1); /* drivetrain */
    key(m, SDLK_RIGHT); step(m, 1);  /* first gear */
    for (int i=0;i<4;i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][10]==96 && saved_tuning[0][11]==95,
       "gear editing converts speed and updates the adjacent ratio");
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    fem_dyno_scalar_setup(m, 21, 2, 1, 3);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    for (int i=0;i<2;i++) { key(m, SDLK_RIGHT); step(m, 1); }
    key(m, SDLK_RETURN); step(m, 1); /* downforce */
    key(m, SDLK_RIGHT); step(m, 1);
    for (int i=0;i<4;i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][21]==103, "configured scalar uses a thirtieth-range step");
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    float graph_base[9]={0}, graph_low[9], graph_high[9];
    for (int i=0;i<9;i++) { graph_low[i]=-1; graph_high[i]=1; }
    fem_dyno_graph_setup(m, 0, 23, graph_base, graph_low, graph_high, graph_base);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    for (int i = 0; i < 4; i++) { key(m, SDLK_RIGHT); step(m, 1); }
    key(m, SDLK_RETURN); step(m, 1); /* ECU graph */
    key(m, SDLK_LEFT); step(m, 1);   /* wraps first point to last */
    key(m, SDLK_UP); step(m, 1);     /* increase last point */
    key(m, SDLK_RIGHT); step(m, 1);  /* wraps back to first */
    key(m, SDLK_DOWN); step(m, 1);   /* decrease first point */
    for (int i = 0; i < 4; i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][31] == 112 && saved_tuning[0][23] == 88 && saved_tuning[0][24] == 95,
       "graph wraps point selection and up/down changes the selected point");
    fem_close(m);
    fem_open_dyno(m, tune, (1u << 3) | (1u << 0), save_tuning, NULL);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RIGHT); step(m, 1); /* unavailable drivetrain */
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_LEFT); step(m, 1); /* still on categories */
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RIGHT); step(m, 1); /* first available row, ID 3 */
    key(m, SDLK_DOWN); step(m, 1);  /* skip ID 7 */
    key(m, SDLK_RIGHT); step(m, 1); /* ID 0 */
    for (int i = 0; i < 4; i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][0] == 107 && saved_tuning[0][3] == 107 && saved_tuning[0][7] == 100,
       "unavailable category is blocked and unavailable rows are skipped");
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RIGHT); step(m, 1); /* immediate press */
    step(m, 7);                    /* 280 of the initial 320 ticks */
    step(m, 1);                    /* first repeat */
    step(m, 3);                    /* 120 ticks: second repeat */
    SDL_Event release; memset(&release, 0, sizeof release);
    release.type = SDL_KEYUP; release.key.keysym.sym = SDLK_RIGHT;
    fem_event(m, &release, NULL);
    step(m, 20);                   /* releasing prevents further repeats */
    for (int i = 0; i < 4; i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][3] == 121, "held slider repeats after its delay, then stops on release");
    fem_open_dyno(m, tune, 0x1ffffffu, save_tuning, NULL);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    key(m, SDLK_RETURN); step(m, 1);
    SDL_Event pad; memset(&pad, 0, sizeof pad);
    pad.type = SDL_CONTROLLERBUTTONDOWN; pad.cbutton.button = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    fem_event(m, &pad, NULL); step(m, 1);
    step(m, 7);                    /* still below the first threshold */
    pad.type = SDL_CONTROLLERBUTTONUP; fem_event(m, &pad, NULL);
    step(m, 20);
    for (int i = 0; i < 4; i++) { key(m, SDLK_ESCAPE); step(m, 1); }
    CK(saved_tuning[0][3] == 107, "controller release before the first threshold prevents repeat");
    fem_close(m);
    fem_destroy(m);

    const char *root = getenv("OPENUG2_DATA");
    if (root && *root) {
        static const char *packages[] = {"UI_PerformanceDyno_MAIN.fng", "UI_PerformanceTuning_Setting.fng",
            "UI_PerformanceTuning_Master.fng", "UI_PerformanceTuning_Sliders.fng", "UI_PerformanceTuning_Drivetrain.fng",
            "UI_PerformanceTuning_Graph.fng", "UI_PerformanceTuning_NOS.fng", "UI_PerformanceDyno_Chart.fng",
            "UI_PerformanceDyno_Results.fng"};
        UgAssets assets; char message[256];
        int ok = ug_assets_open(&assets, root, NULL, message, sizeof message);
        CK(ok && ug_assets_load_tuning(&assets), "load tuning bundle");
        if (ok) for (unsigned i = 0; i < sizeof packages / sizeof packages[0]; i++)
            CK(ug_assets_package(&assets, packages[i]) != NULL, "tuning package available");
        if (ok) {
            GvScreen sliders={0};
            CK(gv_screen_load(&sliders,&assets,"UI_PerformanceTuning_Sliders.fng"), "load scalar tuning screen");
            if (sliders.loaded) {
                float x,y,step;
                int anchored=fe_dyno_row_anchor(&sliders.title_master,&x,&y,&step);
                if (anchored && (fabsf(x+276.705f)>=.1f || fabsf(y+70.027f)>=.1f || fabsf(step-42.054f)>=.1f))
                    fprintf(stderr,"scalar title master: %.3f %.3f %.3f; authored %.3f %.3f %.3f %.3f\n",
                            x,y,step,sliders.title_master.x,sliders.title_master.y,
                            sliders.title_master.w,sliders.title_master.h);
                CK(anchored &&
                   fabsf(x+276.705f)<.1f && fabsf(y+70.027f)<.1f && fabsf(step-42.054f)<.1f,
                   "scalar tuning rows use the authored title master");
                FeDynoRowLayout row={0};
                int arrow=ug_scene_find_name(&sliders.scene,0x7bcd6704u);
                int base=ug_scene_find_name(&sliders.scene,0x654668ecu);
                CK(arrow>=0 && base>=0 &&
                   fe_dyno_row_layout(&sliders.title_master,&sliders.data_master,
                                      sliders.scene.nodes[arrow].obj->size[0],
                                      sliders.scene.nodes[base].obj->size[1],0,1,0,&row) &&
                   fabsf(row.base_x-28.6075f)<.1f && fabsf(row.base_y+71.7904f)<.1f &&
                   fabsf(row.base_w-204.785f)<.1f && fabsf(row.caption_y+55.7904f)<.1f &&
                   fabsf(row.value_x+48.3925f)<.1f, "scalar controls follow both authored masters");
                gv_screen_free(&sliders);
            }
            {   /* Performance Stats on the parts page */
                static FePerfShop stats; static FePerf page; GvScreen parts={0};
                memset(&stats,0,sizeof stats);
                level(&stats,3,1,1,2,200,10);
                stats.peaks=(FePerfPeaks){1,{200,100},{.25f,.5f}};
                stats.cat[3].lvl[0].part[0].with=(FePerfPeaks){1,{210,110},{.5f,.75f}};
                stats.cat[3].lvl[0].part[1].owned=1;
                fpr_open(&page,&stats);
                fpr_input(&page,FES_IN_ACCEPT); fpr_input(&page,FES_IN_RIGHT); fpr_input(&page,FES_IN_ACCEPT);
                CK(page.page==FEP_PAGE_PARTS && fpr_bind(&page,&parts,&assets) && fpr_sync(&page,&parts,16), "parts page binds");
                CK(!strcmp(page.gain[0],"7.38 ft-lbs") && !strcmp(page.gain[1],"13.41 bhp"), "gain in ft-lbs and bhp");
                int fill=parts.loaded?ug_scene_find_name(&parts.scene,0xe433adb4u):-1;
                CK(fill>=0 && !parts.scene.nodes[fill].app_hidden, "torque gain on the bar");
                page.shop.metric=1; fpr_sync(&page,&parts,16);
                CK(!strcmp(page.gain[0],"10.00 Nm") && !strcmp(page.gain[1],"10.00 kW"), "gain in Nm and kW");
                fpr_input(&page,6); fpr_sync(&page,&parts,16);
                CK(!strcmp(page.gain[0],"0.00 Nm") && fill>=0 && parts.scene.nodes[fill].app_hidden, "installed part: no change");
                gv_screen_free(&parts);
            }
            GvScreen screen={0};
            CK(gv_screen_load(&screen,&assets,"UI_PerformanceTuning_NOS.fng"), "load nitrous graph screen");
            if (screen.loaded) {
                for (int i=0;i<screen.scene.n;i++) screen.scene.nodes[i].app_hidden=1;
                int bound=fe_dyno_nos_bind(&screen.scene);
                if (!bound) {
                    const uint32_t ids[]={0xed03d1d3u,0x9c90d375u,0x7b2dd6dbu,0x654668ecu};
                    for (int i=0;i<4;i++) {
                        int at=ug_scene_find_name(&screen.scene,ids[i]);
                        fprintf(stderr,"nitrous object %08x: node %d texture %d\n",ids[i],at,
                                at>=0?screen.scene.nodes[at].tex:0);
                    }
                }
                CK(bound, "bind authored nitrous graph");
                fe_dyno_nos_captions(&screen.scene,"Duration (s)","Torque (Nm)");
                int duration=ug_scene_find_name(&screen.scene,0x83841a5eu);
                int torque=ug_scene_find_name(&screen.scene,0xcb9a2c64u);
                CK(duration>=0 && torque>=0 &&
                   screen.scene.nodes[duration].text_override && screen.scene.nodes[torque].text_override &&
                   !strcmp(screen.scene.nodes[duration].text_override,"Duration (s)") &&
                   !strcmp(screen.scene.nodes[torque].text_override,"Torque (Nm)"),
                   "nitrous graph uses runtime captions");
                ug_scene_relayout(&screen.scene);
                UgCanvas cv; UgCtx ui; ug_cv_init(&cv); ug_ctx_init(&ui); ug_cv_clear(&cv);
                ug_text_set_face(ug_assets_main_face(&assets));
                int drawn=gv_screen_draw(&screen,&ui,&cv);
                if (!drawn || !cv.n)
                    fprintf(stderr,"nitrous graph: %s, missing textures %d, vertices %d\n",
                            screen.status,ug_scene_missing_textures(&screen.scene),cv.n);
                CK(drawn && cv.n>0, "authored nitrous graph emits geometry");
                ug_text_set_face(NULL);
                ug_cv_free(&cv); gv_screen_free(&screen);
            }
        }
        ug_assets_close(&assets);
    }

    printf("fe_perf_test: %s (%d checks, %d failed)\n", fails ? "FAIL" : "PASS", checks, fails);
    return fails ? 1 : 0;
}
