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
#include "fe_rating_bars.h"
#include "fe_menu.h"
#include "gui_view.h"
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
typedef struct { int count, event[16]; } LotSounds;
static void lot_sound(void *user, int event) {
    LotSounds *s = user;
    if (s->count < 16) s->event[s->count++] = event;
}
static void key(FeMenu *m, SDL_Keycode k) {
    SDL_Event e; memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN; e.key.keysym.sym = k;
    fem_event(m, &e, NULL);
}

/* Slider draw 0x540d67–0x540e5d and lot margin at 0x4a2300.
 * This fixture exercises the actual scene writes without installed assets. */
static void synthetic_bars(void) {
    GvScreen screen = {0};
    UgNode nodes[9] = {0};
    UgFngObject objects[9] = {0};
    screen.scene.nodes = nodes;
    screen.scene.n = 9;
    for (int k = 0; k < 3; k++) {
        for (int j = 0; j < 3; j++) {
            int i = k * 3 + j;
            nodes[i].obj = &objects[i];
            objects[i].name_hash = fe_rating_nodes[k][j];
        }
        objects[k * 3].pos[0] = 100.f * k;
        objects[k * 3].pos[1] = 20.f;
        objects[k * 3].size[0] = 256.f;
        objects[k * 3 + 2].size[1] = 6.f;
    }
    const float ratings[3] = {0.f, .5f, 1.f};
    fe_rating_bars(&screen, ratings);
    for (int k = 0; k < 3; k++) {
        float left = 100.f * k - 82.f;
        float width = 164.f * ratings[k];
        CK(fabsf(nodes[k * 3 + 2].props.w[UG_P_SIZE] - width) < .001f &&
           fabsf(nodes[k * 3 + 2].props.w[UG_P_POS] - (left + width / 2)) < .001f &&
           fabsf(nodes[k * 3 + 1].props.w[UG_P_POS] - (left + width)) < .001f,
           "asset-independent slider geometry");
    }
    /* Rating routines 0x5b53a0, 0x5b6a20 and 0x5b5490 clamp before
     * the slider draw at 0x540d67–0x540e5d. Out-of-range host inputs
     * must not extend a fill past either end of the track. */
    const float outside[3] = {-.5f, 1.5f, .25f};
    fe_rating_bars(&screen, outside);
    CK(nodes[2].props.w[UG_P_SIZE] == 0.f &&
       nodes[5].props.w[UG_P_SIZE] == 164.f &&
       nodes[8].props.w[UG_P_SIZE] == 41.f,
       "slider bounds keep fills within the track");
}

/* Selection refresh 0x4afef1–0x4aff34 supplies the three stock ratings
 * to the sliders; 0x540d67–0x540e5d scales them on the authored track. */
static void synthetic_selection_ratings(void) {
    GvScreen screen = {0};
    UgNode nodes[10] = {0};
    UgFngObject objects[10] = {0};
    int order[10];
    screen.loaded = 1;
    screen.scene.nodes = nodes;
    screen.scene.order = order;
    screen.scene.n = 10;
    for (int i = 0; i < 10; i++) {
        order[i] = i;
        nodes[i].obj = &objects[i];
        nodes[i].parent = -1;
        nodes[i].app_opacity = 1;
    }
    objects[9].guid = 0xe1d21;
    for (int k = 0; k < 3; k++) {
        for (int j = 0; j < 3; j++) objects[k * 3 + j].name_hash = fe_rating_nodes[k][j];
        objects[k * 3].size[0] = 256;
        objects[k * 3 + 2].size[1] = 6;
    }
    FeLotCar cars[] = {
        {.name = "MIATA", .rated = 1, .rating = {.093f, .030f, .405f}},
        {.name = "SKYLINE", .rated = 1, .rating = {.249f, .275f, .509f}},
        {.name = "UNKNOWN"}
    };
    FeLot lot;
    fel_open(&lot, cars, 3, 0, 0);
    for (int selection = 0; selection < 2; selection++) {
        fel_sync(&lot, &screen);
        CK(!nodes[9].app_hidden, "rated selection shows panel");
        for (int k = 0; k < 3; k++) {
            CK(fabsf(nodes[k * 3 + 2].props.w[UG_P_SIZE] - 164.f * cars[selection].rating[k]) < .001f,
               "selected stock rating scales its own bar");
            /* 0x540d20–0x540e5d moves the handle on the same track. */
            CK(fabsf(nodes[k * 3 + 1].props.w[UG_P_POS] -
                     (-82.f + 164.f * cars[selection].rating[k])) < .001f,
               "selected stock rating moves its own handle");
        }
        fel_input(&lot, FES_IN_RIGHT);
    }
    fel_sync(&lot, &screen);
    CK(nodes[9].app_hidden, "unrated selection hides stale ratings");
    fel_input(&lot, FES_IN_LEFT);
    fel_sync(&lot, &screen);
    CK(!nodes[9].app_hidden, "returning to rated selection restores panel");
    /* Refresh 0x4afef1–0x4aff34 must restore all three selected values. */
    for (int k = 0; k < 3; k++)
        CK(fabsf(nodes[k * 3 + 2].props.w[UG_P_SIZE] - 164.f * cars[1].rating[k]) < .001f,
           "returning from an unrated car restores each bar");
}

/* Selection changes only the texture at 0x4afe0c–0x4afe52; the
 * ManufacturerLogo image retains its authored placement. */
static void synthetic_logo(void) {
    unsigned char pixel[4] = {255, 255, 255, 255};
    UgTexture textures[3] = {0};
    textures[0].key = ug_hash_upper("CARSELECT_MANUFACTURER_MAZDA");
    textures[1].key = ug_hash_upper("CARSELECT_MANUFACTURER_FORD");
    textures[2].key = ug_hash_upper("GENERICPLACEHOLDER");
    for (int i = 0; i < 3; i++) textures[i].rgba = pixel;
    UgAssets assets = {0};
    assets.tex.t = textures;
    assets.tex.n = 3;
    UgFngObject object = {0};
    object.guid = 0xdcac4;
    object.type = UG_OBJ_IMAGE;
    UgNode node = {0};
    node.obj = &object;
    node.parent = -1;
    node.app_opacity = 1;
    node.props.w[UG_P_POS] = -158;
    node.props.w[UG_P_POS + 1] = -145;
    node.props.w[UG_P_POS + 2] = 6;
    node.props.w[UG_P_SIZE] = 128;
    node.props.w[UG_P_SIZE + 1] = 64;
    int order = 0;
    GvScreen screen = {0};
    screen.loaded = 1;
    screen.assets = &assets;
    screen.scene.nodes = &node;
    screen.scene.n = 1;
    screen.scene.order = &order;
    FeLotCar cars[] = {{.name = "MIATA"}, {.name = "FOCUS"}};
    FeLot lot;
    fel_open(&lot, cars, 2, 0, 0);
    lot.make_logo[0] = textures[0].key;
    lot.make_logo[1] = textures[1].key;
    UgProps placement = node.props;
    fel_sync(&lot, &screen);
    CK(node.tex_override == 1 && !node.app_hidden, "first manufacturer texture");
    fel_input(&lot, FES_IN_RIGHT);
    fel_sync(&lot, &screen);
    CK(node.tex_override == 2 && !node.app_hidden, "selection changes manufacturer texture");
    lot.make_logo[1] = ug_hash_upper("MISSING_MANUFACTURER");
    fel_sync(&lot, &screen);
    CK(node.tex_override == 3 && !node.app_hidden, "missing manufacturer uses placeholder");
    /* If neither lookup succeeds, 0x4afe22–0x4afe52 cannot bind an
     * image; a later selection must still restore its manufacturer. */
    assets.tex.n = 2;
    fel_sync(&lot, &screen);
    CK(!node.tex_override && node.app_hidden, "missing placeholder hides the image");
    fel_input(&lot, FES_IN_LEFT);
    fel_sync(&lot, &screen);
    CK(node.tex_override == 1 && !node.app_hidden, "returning from placeholder restores manufacturer");
    CK(!memcmp(&placement, &node.props, sizeof placement) &&
       node.we == -158 && node.wf == -145 && node.wz == 6,
       "manufacturer selection preserves authored placement");
}

/* The lot uses the same authored rail as the other car selectors. */
static void synthetic_rail(int lot_names) {
    GvScreen screen = {0};
    UgAssets assets = {0};
    UgNode nodes[4] = {0};
    UgFngObject objects[4] = {0};
    int order[] = {0, 1, 2, 3};
    const char *names[] = {"ScrollBar_Backing", "ScrollBar_Handle", "ScrollBar_Arrow_1", "ScrollBar_Arrow_2"};
    screen.loaded = 1; screen.assets = &assets;
    screen.scene.nodes = nodes; screen.scene.order = order; screen.scene.n = 4;
    for (int i = 0; i < 4; i++) {
        nodes[i].obj = &objects[i]; nodes[i].parent = -1; nodes[i].app_opacity = 1;
        static const uint32_t lot_hash[] = {0x66eaf210u,0x95043b2du,0x42aa46bcu,0x42aa46bdu};
        objects[i].name_hash = lot_names ? lot_hash[i] : ug_hash_upper(names[i]);
    }
    objects[0].size[0] = 564; objects[0].pos[0] = 3;
    objects[1].pos[0] = 277; /* authored sample at the right end */
    nodes[0].props.w[UG_P_POS] = 3;
    nodes[1].props.w[UG_P_POS] = 277;
    ug_scene_relayout(&screen.scene);
    FeLotCar cars[3] = {0}; FeLot lot;
    fel_open(&lot, cars, 3, 0, 0);
    const float expected[] = {-271, 3, 277};
    for (int i = 0; i < 3; i++) {
        lot.sel = i; fel_sync(&lot, &screen);
        CK(fabsf(nodes[1].we - expected[i]) < .001f, "lot scroll dot follows selection");
        CK(nodes[2].app_hidden == (i == 0), "lot left arrow at boundary");
        CK(nodes[3].app_hidden == (i == 2), "lot right arrow at boundary");
    }
    lot.n = 1; lot.sel = 0; fel_sync(&lot, &screen);
    CK(nodes[0].app_hidden && nodes[1].app_hidden, "single car hides rail");
}

/* Run the same SDL event decoder as the live question, in an 800x480 letterboxed window. */
static GdInput dialog_event(FeLot *lot, SDL_Event e, Uint32 type) {
    e.type = type;
    return fel_dialog_event(lot, &e, 800, 480);
}

static void purchase_events(void) {
    FeLotCar car = { .name = "FOCUS", .price = 100 };
    FeLot lot;
    fel_open(&lot, &car, 1, 0, 500);
    fel_input(&lot, FES_IN_ACCEPT);
    float yes[4], no[4];
    gd_spec_button_extent(&lot.purchase.spec, 0, yes);
    gd_spec_button_extent(&lot.purchase.spec, 1, no);
    int x = (int)(400 + (yes[0] + yes[2]) / 2), y = (int)(240 + (yes[1] + yes[3]) / 2);
    SDL_Event finger = {0}, mouse = {0}, other = {0};
    finger.tfinger.touchId = 3;
    finger.tfinger.fingerId = 42;
    finger.tfinger.x = x / 800.f;
    finger.tfinger.y = y / 480.f;
    mouse.button.button = SDL_BUTTON_LEFT;
    mouse.button.x = x;
    mouse.button.y = y;
    mouse.button.which = SDL_TOUCH_MOUSEID;
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(!lot.purchase.closing, "generated mouse events alone cannot confirm");
    dialog_event(&lot, finger, SDL_FINGERDOWN);
    CK(!lot.purchase.closing && fel_advance(&lot, 1) == FEL_EV_NONE, "finger down stays pending");
    other = finger;
    other.tfinger.touchId++;
    dialog_event(&lot, other, SDL_FINGERUP);
    CK(!lot.purchase.closing, "another touch device cannot release the first contact");
    other = finger;
    other.tfinger.fingerId++;
    dialog_event(&lot, other, SDL_FINGERDOWN);
    dialog_event(&lot, finger, SDL_FINGERUP);
    dialog_event(&lot, other, SDL_FINGERUP);
    CK(!lot.purchase.closing, "another finger down cancels the gesture");
    dialog_event(&lot, finger, SDL_FINGERDOWN);
    other = finger;
    other.tfinger.x += .1f;
    dialog_event(&lot, other, SDL_FINGERMOTION);
    dialog_event(&lot, finger, SDL_FINGERUP);
    CK(!lot.purchase.closing, "swipe returning inside Yes cannot buy");
    dialog_event(&lot, finger, SDL_FINGERDOWN);
    dialog_event(&lot, other, SDL_APP_WILLENTERBACKGROUND);
    dialog_event(&lot, finger, SDL_FINGERUP);
    CK(!lot.purchase.closing, "backgrounding disarms the press");
    dialog_event(&lot, finger, SDL_FINGERDOWN);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    dialog_event(&lot, finger, SDL_FINGERUP);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    dialog_event(&lot, finger, SDL_FINGERUP);
    CK(fel_advance(&lot, 1) == FEL_EV_BUY && fel_advance(&lot, 1) == FEL_EV_NONE,
       "one tap with duplicate releases buys once");

    fel_input(&lot, FES_IN_ACCEPT);
    mouse.button.which = 7;
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    other = mouse;
    other.button.x = (int)(400 + (no[0] + no[2]) / 2);
    dialog_event(&lot, other, SDL_MOUSEBUTTONUP);
    CK(!lot.purchase.closing, "release on the other button cancels");
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    other = (SDL_Event){0};
    other.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    dialog_event(&lot, other, SDL_WINDOWEVENT);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(!lot.purchase.closing, "focus loss clears a mouse hold");
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    other = mouse;
    other.button.button = SDL_BUTTON_RIGHT;
    dialog_event(&lot, other, SDL_MOUSEBUTTONDOWN);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(fel_advance(&lot, 1) == FEL_EV_NONE && !lot.purchase.open, "Back precedes release in one poll");

    fel_input(&lot, FES_IN_ACCEPT);
    mouse.type = SDL_MOUSEBUTTONDOWN;
    fel_dialog_event(&lot, &mouse, 0, 0);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(!lot.purchase.closing, "an invisible button cannot acquire the press");
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    fel_open(&lot, &car, 1, 0, 500);
    fel_input(&lot, FES_IN_ACCEPT);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(!lot.purchase.closing, "a reopened dialog cannot accept the old release");
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    other = (SDL_Event){0};
    other.motion.which = 7;
    other.motion.x = x;
    other.motion.y = y;
    dialog_event(&lot, other, SDL_MOUSEMOTION);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(!lot.purchase.closing, "motion with left up clears a missed release");
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONDOWN);
    dialog_event(&lot, mouse, SDL_MOUSEBUTTONUP);
    CK(fel_advance(&lot, 1) == FEL_EV_BUY, "fresh press recovers a missing release");
}

static void synthetic_checks(void) {
    synthetic_rail(0);
    synthetic_rail(1);
    synthetic_bars();
    synthetic_selection_ratings();
    synthetic_logo();
    /* 0x511e83–0x511e8e hashes a record's make even when it is empty. */
    unsigned char chunk[16 + 0x890] = {0};
    chunk[0] = 0x00; chunk[1] = 0x46; chunk[2] = 0x03;
    chunk[4] = 0x98; chunk[5] = 0x08;
    memcpy(chunk + 16, "CORSA", 6);
    UgAssets assets = {0};
    assets.nfiles = 1;
    assets.files[0].data = chunk; assets.files[0].len = sizeof chunk;
    strcpy(assets.file_names[0], "GLOBAL/fixture");
    strcpy(assets.language, "English");
    FeLotCar empty_make_car = {.name = "CORSA"};
    FeLot empty_make_lot;
    fel_open(&empty_make_lot, &empty_make_car, 1, 0, 0);
    fel_make_logos(&empty_make_lot, &assets);
    const char *region_setting = getenv("OPENUG2_RETAIL_REGION");
    const char *expected_make = fel_logo_make(fel_logo_region(region_setting), 1, 0, "");
    char expected_logo[64];
    snprintf(expected_logo, sizeof expected_logo, "CARSELECT_MANUFACTURER_%s", expected_make);
    CK(empty_make_lot.make_logo[0] == ug_hash_upper(expected_logo),
       "empty make is hashed for a non-override record");
    /* 0x511eb0 compares index 7 even if a record name is changed. */
    unsigned char indexed[16 + 8 * 0x890] = {0};
    indexed[0] = 0x00; indexed[1] = 0x46; indexed[2] = 0x03;
    unsigned payload = sizeof indexed - 8;
    memcpy(indexed + 4, &payload, 4);
    memcpy(indexed + 16 + 7 * 0x890, "INDEXED", 8);
    memcpy(indexed + 16 + 7 * 0x890 + 0xc0, "MAKE", 5);
    assets.files[0].data = indexed; assets.files[0].len = sizeof indexed;
    FeLotCar indexed_car = {.name = "INDEXED"};
    FeLot indexed_lot;
    fel_open(&indexed_lot, &indexed_car, 1, 0, 0);
    char saved_region[32];
    snprintf(saved_region, sizeof saved_region, "%s", region_setting ? region_setting : "");
    setenv("OPENUG2_RETAIL_REGION", "eu", 1);
    fel_make_logos(&indexed_lot, &assets);
    CK(indexed_lot.make_logo[0] == ug_hash_upper("CARSELECT_MANUFACTURER_VAUXHALL"),
       "regional override follows record index rather than model name");
    if (*saved_region) setenv("OPENUG2_RETAIL_REGION", saved_region, 1);
    else unsetenv("OPENUG2_RETAIL_REGION");
    assets.files[0].data = chunk; assets.files[0].len = sizeof chunk;
    /* 0x511e60 uses the active car record; a later GLOBALB source must
     * not replace a make already resolved from the loaded asset set. */
    unsigned char duplicate[sizeof chunk];
    memcpy(duplicate, chunk, sizeof duplicate);
    memcpy(chunk + 16 + 0xc0, "FIRST", 6);
    memcpy(duplicate + 16 + 0xc0, "SECOND", 7);
    memcpy(chunk + 16, "MIATA", 6);
    memcpy(duplicate + 16, "MIATA", 6);
    assets.nfiles = 2;
    assets.files[1].data = duplicate; assets.files[1].len = sizeof duplicate;
    strcpy(assets.file_names[1], "GLOBAL/duplicate");
    FeLotCar repeated_car = {.name = "MIATA"};
    FeLot repeated_lot;
    fel_open(&repeated_lot, &repeated_car, 1, 0, 0);
    fel_make_logos(&repeated_lot, &assets);
    CK(repeated_lot.make_logo[0] == ug_hash_upper("CARSELECT_MANUFACTURER_FIRST"),
       "later GLOBALB source does not replace active manufacturer");
    CK(!fel_leave_allowed(1) && fel_leave_allowed(0), "host blocks only must-buy lot exits");
    char cash[48];
    fel_format_cash(cash, sizeof cash, 1450);
    CK(!strcmp(cash, "1,450"), "lot cash uses grouped bank amount");
    fel_format_cash(cash, sizeof cash, -1234567);
    CK(!strcmp(cash, "-1,234,567"), "negative bank amount groups after sign");
    CK(fel_logo_region(NULL) == FEL_REGION_US && fel_logo_region("eu") == FEL_REGION_EU &&
       fel_logo_region("jp") == FEL_REGION_JP && fel_logo_region("other") == FEL_REGION_OTHER, "explicit retail region");
    CK(!strcmp(fel_logo_make(FEL_REGION_EU, 1, 7, "X"), "VAUXHALL"), "English European Corsa");
    CK(!strcmp(fel_logo_make(FEL_REGION_EU, 0, 7, "X"), "OPEL"), "other European Corsa");
    CK(!strcmp(fel_logo_make(FEL_REGION_US, 1, 7, "X"), "X"), "US retains record make");
    CK(!strcmp(fel_logo_make(FEL_REGION_JP, 1, 0x17, "X"), "NISSAN") &&
       !strcmp(fel_logo_make(FEL_REGION_JP, 1, 0x0e, "X"), "TOYOTA"), "Japanese make overrides");
    CK(!strcmp(fel_logo_make(FEL_REGION_OTHER, 1, 7, "X"), "OPEL"), "other region Corsa");
    /* 0x511ea7–0x511f2c applies the non-US Corsa override in Japan too. */
    CK(!strcmp(fel_logo_make(FEL_REGION_JP, 1, 7, "X"), "OPEL") &&
       !strcmp(fel_logo_make(FEL_REGION_EU, 1, 0x17, "X"), "X"),
       "regional overrides apply only to their specified models and regions");
    FeLotCar cars[4]; memset(cars, 0, sizeof cars);
    const char *names[4] = { "PEUGOT", "FOCUS", "COROLLA", "240SX" };
    for (int i = 0; i < 4; i++) { snprintf(cars[i].name, sizeof cars[i].name, "%s", names[i]); cars[i].starter = 1; }

    purchase_events();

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
    cars[0].price = 15000;
    fel_open(&l, cars, 4, 0, 14999);
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && l.msg == FEL_MSG_NO_FUNDS && !l.purchase.open, "priced car refuses insufficient funds before confirmation");
    fel_open(&l, cars, 4, 0, 15000);
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && l.purchase.open, "priced car confirms when affordable");
    cars[0].price = 0;
    fel_open(&l, NULL, 0, 1, 0);
    CK(fel_input(&l, FES_IN_ACCEPT) == FEL_EV_NONE && !fel_selected(&l)[0], "empty lot");

    /* ---- FeMenu wiring (logic only: no data root) ---- */
    FeMenu *m = fem_create("/nonexistent-openug2-data", NULL, 0);
    CK(m != NULL, "menu");
    if (!m) return;
    /* Distinct keydowns can arrive in one SDL poll before the next update. */
    fem_open_lot(m, cars, 4, 1, 0);
    LotSounds sounds={0};
    gv_set_nav_hook(lot_sound,&sounds);
    key(m,SDLK_LEFT);
    CK(!sounds.count,"pressing the first endpoint is silent");
    key(m,SDLK_RIGHT);key(m,SDLK_RIGHT);
    CK(sounds.count==2 && sounds.event[0]==GV_NAV_RIGHT && sounds.event[1]==GV_NAV_RIGHT,
       "each real move sounds immediately before the model is ready");
    FemRequest queued=step(m,20);
    CK(queued.kind==FEM_REQ_NONE && !strcmp(fem_preview_car(m),"COROLLA"),
       "two queued Right keys advance two cars in order");
    key(m,SDLK_RIGHT);key(m,SDLK_RIGHT);step(m,20);
    CK(!strcmp(fem_preview_car(m),"240SX"),"queued Right keys clamp at last car");
    key(m,SDLK_LEFT);key(m,SDLK_LEFT);step(m,20);
    CK(!strcmp(fem_preview_car(m),"FOCUS"),"two queued Left keys move back twice");
    key(m,SDLK_LEFT);key(m,SDLK_LEFT);step(m,20);
    CK(!strcmp(fem_preview_car(m),"PEUGOT"),"queued Left keys clamp at first car");
    CK(sounds.count==6 && sounds.event[2]==GV_NAV_RIGHT && sounds.event[3]==GV_NAV_LEFT &&
       sounds.event[4]==GV_NAV_LEFT && sounds.event[5]==GV_NAV_LEFT,
       "both endpoints are silent and preview updates request no extra sounds");
    SDL_Event browse_pad={0};
    browse_pad.type=SDL_CONTROLLERBUTTONDOWN;
    browse_pad.cbutton.button=SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    fem_event(m,&browse_pad,NULL);fem_event(m,&browse_pad,NULL);
    step(m,20);
    CK(sounds.count==8 && sounds.event[6]==GV_NAV_RIGHT && sounds.event[7]==GV_NAV_RIGHT &&
       !strcmp(fem_preview_car(m),"COROLLA"),"controller steps share the ordered browse path");
    gv_set_nav_hook(NULL,NULL);

    /* The displayed model must match the selected row before a question. */
    fem_set_current(m,"PEUGOT",NULL);
    fem_open_lot(m,cars,4,0,500);
    key(m,SDLK_RIGHT);key(m,SDLK_RETURN);
    FemRequest ready=step(m,1);
    CK(ready.kind==FEM_REQ_NONE && !fem_lot_confirming(m),"a stale displayed car cannot open a question");
    step(m,20);
    CK(!strcmp(fem_preview_car(m),"FOCUS") && !fem_lot_confirming(m),
       "dwell requests the new preview without automatically buying");
    fem_set_current(m,"FOCUS",NULL);
    key(m,SDLK_RETURN);step(m,2);
    CK(fem_lot_confirming(m),"loaded selected car permits the question");
    key(m,SDLK_LEFT);step(m,2);key(m,SDLK_RETURN);
    fem_set_current(m,"PEUGOT",NULL);
    ready=step(m,12);
    CK(ready.kind==FEM_REQ_NONE && !fem_lot_confirming(m),
       "a changed displayed car cancels a closing purchase");
    CK(!fem_preview_car(m)[0],"failed preview stops automatic reload");
    step(m,20);
    CK(!fem_preview_car(m)[0],"failed preview stays blocked without input");
    key(m,SDLK_RETURN);ready=step(m,1);
    CK(ready.kind==FEM_REQ_NONE && !fem_lot_confirming(m),"explicit retry does not buy");
    step(m,20);
    CK(!strcmp(fem_preview_car(m),"FOCUS") && !fem_lot_confirming(m),"explicit retry requests the same preview after dwell");
    fem_set_current(m,"FOCUS",NULL);
    key(m,SDLK_ESCAPE);ready=step(m,1);
    CK(ready.kind==FEM_REQ_CAREER_ROAM,"loaded preview can request exit");
    fem_lot_exit_failed(m);
    CK(!strcmp(fem_preview_car(m),"FOCUS"),"failed exit preserves the selection and preview");
    key(m,SDLK_ESCAPE);ready=step(m,1);
    CK(ready.kind==FEM_REQ_CAREER_ROAM,"failed exit unlocks Back for explicit retry");

    fem_set_current(m,"FOCUS",NULL);
    fem_open_lot(m, cars, 4, 1, 0);
    key(m,SDLK_UP);key(m,SDLK_RIGHT);key(m,SDLK_RETURN);key(m,SDLK_RIGHT);key(m,SDLK_DOWN);
    queued=step(m,2);
    CK(queued.kind==FEM_REQ_NONE && fem_lot_confirming(m),
       "queued Right then Accept asks about the new selection");
    key(m,SDLK_LEFT);step(m,2);key(m,SDLK_RETURN);
    int purchases=0;char purchased[32]={0};
    for(int tick=0;tick<30;tick++) {
        FemRequest q=fem_update(m,1.0f/30);
        if(q.kind==FEM_REQ_LOT_BUY) { purchases++;snprintf(purchased,sizeof purchased,"%s",q.car); }
        else CK(q.kind==FEM_REQ_NONE,"confirmation emits no unrelated request");
    }
    CK(purchases==1 && !strcmp(purchased,"FOCUS"),
       "one confirmation buys the newly selected car exactly once");

    fem_open_lot(m, cars, 4, 1, 0);
    CK(fem_is_open(m) && fem_screen(m) == FEM_SCR_CAREER_LOT && !fem_visual_available(m), "lot opens (logic only)");
    key(m, SDLK_RIGHT); step(m, 15);
    CK(!strcmp(fem_preview_car(m), "FOCUS"), "lot preview follows the browsed car");
    key(m, SDLK_ESCAPE); FemRequest r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_screen(m) == FEM_SCR_CAREER_LOT, "must_buy: Back stays on the lot");
    CK(!strcmp(fem_preview_car(m), "FOCUS"), "blocked Back preserves the lot preview");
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
    CK(fem_is_open(m) && !fem_preview_car(m)[0], "purchase request suppresses preview while open");
    key(m, SDLK_RETURN); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE, "locked after the request");
    fem_open_lot(m, cars, 4, 0, 500);
    fem_lot_buy_failed(m, "FOCUS", 1);
    CK(!fem_lot_confirming(m) && !fem_preview_car(m)[0], "save failure clears confirmation and preview");
    r = step(m, 20);
    CK(r.kind == FEM_REQ_NONE && !strcmp(fem_preview_car(m), "FOCUS"), "retry restores attempted car after dwell");
    key(m, SDLK_RETURN); r = step(m, 2);
    CK(r.kind == FEM_REQ_NONE && fem_lot_confirming(m), "retry asks before purchase");
    fem_open_lot(m, cars, 4, 0, 500);
    fem_lot_buy_failed(m, "FOCUS", 1);
    key(m, SDLK_ESCAPE); r = step(m, 2);
    CK(r.kind == FEM_REQ_CAREER_ROAM, "failed purchase still permits exit");
    FeLot retry_lot;
    fel_open(&retry_lot, cars, 4, 1, 500);
    int first=retry_lot.sel;
    UgAssets empty_assets = {0};
    GvScreen notice = {.loaded=1,.assets=&empty_assets};
    UgFngObject title = {.guid=0xddf04};
    UgNode node = {.obj=&title,.parent=-1,.app_opacity=1};
    int title_order = 0;
    notice.scene.nodes = &node; notice.scene.order = &title_order; notice.scene.n = 1;
    retry_lot.car[first].price = 100;
    fel_buy_failed(&retry_lot, "missing", 1);
    fel_sync(&retry_lot, &notice);
    CK(node.text_override && !strcmp(node.text_override, "Save Failed"),
       "a save refusal replaces the price in the displayed header");
    CK(retry_lot.sel==first && retry_lot.msg==FEL_MSG_SAVE_FAILED, "missing retry model retains safe focus and failure notice");
    fel_advance(&retry_lot, 1);
    CK(retry_lot.preview[0], "save failure retains normal dwell preview");
    fel_buy_failed(&retry_lot, "missing", 0);
    CK(!retry_lot.preview[0] && retry_lot.preview_wait == 0, "asset failure clears an existing preview request");
    fel_sync(&retry_lot, &notice);
    CK(node.text_override && strstr(node.text_override, "unavailable") && !strchr(node.text_override, '$'),
       "an unavailable model explains why no purchase was made");
    CK(retry_lot.sel==first && retry_lot.msg==FEL_MSG_UNAVAILABLE, "unavailable model retains safe focus and explains refusal");
    for (int i = 0; i < 10; i++) fel_advance(&retry_lot, 1);
    CK(!retry_lot.preview[0] && retry_lot.preview_wait == 0, "asset failure suppresses repeated dwell previews");
    fel_input(&retry_lot, FES_IN_LEFT);
    fel_advance(&retry_lot, 1);
    CK(retry_lot.sel == first && !retry_lot.preview[0], "moving past the boundary keeps the failed row blocked");
    fel_input(&retry_lot, FES_IN_ACCEPT);
    fel_input(&retry_lot, FES_IN_BACK);
    fel_advance(&retry_lot, 1);
    CK(!retry_lot.purchase.open && !retry_lot.preview[0], "cancel keeps the failed row blocked");
    fel_input(&retry_lot, FES_IN_ACCEPT);
    fel_input(&retry_lot, FES_IN_LEFT);
    fel_input(&retry_lot, FES_IN_ACCEPT);
    CK(fel_advance(&retry_lot, 1) == FEL_EV_BUY && !retry_lot.preview[0], "explicit retry can buy without restoring dwell preview");
    fel_input(&retry_lot, FES_IN_RIGHT);
    fel_advance(&retry_lot, 1);
    CK(!strcmp(retry_lot.preview, "FOCUS"), "moving to another row restores dwell preview");
    fel_input(&retry_lot, FES_IN_LEFT);
    CK(!retry_lot.preview[0], "moving back clears the previous row's pending preview");
    fel_advance(&retry_lot, 1);
    CK(!strcmp(retry_lot.preview, "PEUGOT"), "returning to the failed row allows a fresh dwell preview");
    fel_buy_failed(&retry_lot, "PEUGOT", 0);
    fel_open(&retry_lot, cars, 4, 1, 500);
    fel_advance(&retry_lot, 1);
    CK(!strcmp(retry_lot.preview, "PEUGOT"), "fresh open clears the failure block");
    fel_buy_failed(&retry_lot, "PEUGOT", 0);
    fel_buy_failed(&retry_lot, "PEUGOT", 1);
    fel_advance(&retry_lot, 1);
    CK(!strcmp(retry_lot.preview, "PEUGOT"), "save failure clears a previous asset failure block");
    CK(fel_input(&retry_lot,FES_IN_BACK)==FEL_EV_NONE && retry_lot.msg==FEL_MSG_MUST_BUY, "save failure preserves must-buy restriction");
    /* A real catalogue with missing views cannot authorize a blind purchase. */
    static GameCatalog catalog;
    FeMenu *blind = fem_create("/nonexistent-openug2-data", &catalog, 0);
    CK(blind != NULL, "missing-view menu");
    if (blind) {
        fem_open_lot(blind, cars, 4, 0, 500);
        key(blind, SDLK_RETURN); step(blind, 1);
        key(blind, SDLK_LEFT); key(blind, SDLK_RETURN);
        r = step(blind, 12);
        CK(r.kind == FEM_REQ_NONE && !fem_lot_confirming(blind), "missing lot cannot confirm");
        fem_destroy(blind);
    }
    fem_set_current(m,"PEUGOT",NULL);
    fem_open_lot(m, cars, 4, 0, 500);key(m,SDLK_RETURN);step(m,2);
    SDL_Event pad={0};pad.type=SDL_CONTROLLERBUTTONDOWN;pad.cbutton.button=SDL_CONTROLLER_BUTTON_A;
    fem_event(m,&pad,NULL);r=step(m,8);
    CK(r.kind==FEM_REQ_NONE && !fem_lot_confirming(m),"controller accepts default No once");
    fem_open_lot(m, cars, 4, 0, 500);key(m,SDLK_RETURN);step(m,2);
    pad.cbutton.button=SDL_CONTROLLER_BUTTON_B;fem_event(m,&pad,NULL);r=step(m,8);
    CK(r.kind==FEM_REQ_NONE && !fem_lot_confirming(m),"controller Back cancels");
    FeLotCar boundary[2] = {0};
    snprintf(boundary[0].name, sizeof boundary[0].name, "CIVIC");
    snprintf(boundary[1].name, sizeof boundary[1].name, "COROLLA");
    fem_open_lot(m, boundary, 2, 0, 500);
    key(m, SDLK_RIGHT);
    for (int i = 0; i < 17; i++) fem_update(m, 1.0f / 60);
    CK(!fem_preview_car(m)[0], "preview is pending before the 18th update");
    r = fem_update(m, 1.0f / 60);
    CK(r.kind == FEM_REQ_NONE && !strcmp(fem_preview_car(m), "COROLLA"),
       "18th update delivers the preview without Back");
    fem_open_lot(m, boundary, 2, 0, 500);
    key(m, SDLK_RIGHT);
    for (int i = 0; i < 17; i++) fem_update(m, 1.0f / 60);
    CK(!fem_preview_car(m)[0], "preview is pending before Back");
    key(m, SDLK_ESCAPE);
    r = fem_update(m, 1.0f / 60);
    CK(r.kind == FEM_REQ_CAREER_ROAM && fem_is_open(m) && !fem_preview_car(m)[0],
       "Back on the 18th update suppresses the due preview while open");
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
        {0.12672f, 0.030f, 0.31764f}, /* PEUGOT, capture frame 3800 */
        {0.08597f, 0.030f, 0.33013f}, /* FOCUS, capture frame 3900 */
        {0.093f, 0.030f, 0.405f}, /* MIATA */
        {0.249f, 0.275f, 0.509f}, /* SKYLINE */
    };
    static const uint32_t fills[] = {0x30cf3780u, 0x164274cbu, 0x4ff66e8du};
    static const uint32_t handles[] = {0xdb1ce262u, 0xd14c1fcdu, 0x1b13da4fu};
    static const float starts[] = {-284.3158f, -82.32f, 115.68f};
    static const char *const logos[] = {
        "CARSELECT_MANUFACTURER_PEUGEOT", "CARSELECT_MANUFACTURER_FORD",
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
    for (int car = 0; car < 4; car++) {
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
            /* Capture NDC x width times 320 gives 640-wide canvas units. */
            static const float capture_ndc[2][3] = {
                {0.0650f, 0.0154f, 0.1628f},
                {0.0441f, 0.0154f, 0.1692f}
            };
            if (car < 2 && fill >= 0)
                CK(fabsf(scene->nodes[fill].props.w[UG_P_SIZE] -
                         320.f * capture_ndc[car][bar]) < 0.04f,
                   "fill width matches the captured screen-space quad");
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
    /* 0x4afe22–0x4afe52 falls back without changing the image bounds. */
    lot->make_logo[lot->sel] = ug_hash_upper("CARSELECT_MANUFACTURER_MISSING_TEST");
    fel_sync(lot, screen);
    int placeholder = gv_texture(screen->assets, ug_hash_upper("GENERICPLACEHOLDER"));
    CK(image->tex_override == placeholder && image->app_hidden == !placeholder,
       "missing manufacturer uses placeholder");
    CK(memcmp(&image_props, &image->props, sizeof image_props) == 0,
       "placeholder preserves manufacturer placement");
    /* A subsequent selection must replace the fallback with the selected
     * manufacturer's texture (0x4afe0c–0x4afe52). */
    fel_input(lot, FES_IN_LEFT);
    fel_sync(lot, screen);
    for (int bar = 0; bar < 3; bar++) {
        int fill = ug_scene_find_name(scene, fills[bar]);
        CK(fill >= 0 && fabsf(scene->nodes[fill].props.w[UG_P_SIZE] -
                             164.f * expected[2][bar]) <= .084f,
           "reverse selection refreshes each stock rating bar");
    }
    int restored = image->tex_override;
    CK(!image->app_hidden && restored > 0 &&
       screen->assets->tex.t[restored - 1].key == ug_hash_upper(logos[2]),
       "selection after placeholder restores manufacturer texture");
    CK(memcmp(&image_props, &image->props, sizeof image_props) == 0,
       "restored manufacturer preserves placement");
    /* Exercise the ordinary slider at both endpoints and the midpoint, independently
     * of the rounded stock rating captures. 0x540d67-0x540e5d scales the
     * normalized value by the track and positions the fill from its left edge. */
    const float values[3] = {0.f, .5f, 1.f};
    fe_rating_bars(screen, values);
    for (int bar = 0; bar < 3; bar++) {
        int bk = ug_scene_find_name(scene, fe_rating_nodes[bar][0]);
        int fill = ug_scene_find_name(scene, fills[bar]);
        int tab = ug_scene_find_name(scene, handles[bar]);
        if (bk < 0 || fill < 0 || tab < 0) {
            CK(0, "ordinary bar objects exist");
            continue;
        }
        const UgFngObject *back = scene->nodes[bk].obj;
        float left = back->pos[0] - back->size[0] * .5f + 46.f;
        float width = values[bar] * (back->size[0] - 92.f);
        CK(fabsf(scene->nodes[fill].props.w[UG_P_SIZE] - width) < .001f &&
           fabsf(scene->nodes[fill].props.w[UG_P_POS] - (left + width * .5f)) < .001f &&
           fabsf(scene->nodes[tab].props.w[UG_P_POS] - (left + width)) < .001f,
           "ordinary fill and handle at endpoint or midpoint");
    }
    const float outside[3] = {-1.f, 2.f, .25f};
    fe_rating_bars(screen, outside);
    int low = ug_scene_find_name(scene, fills[0]);
    int high = ug_scene_find_name(scene, fills[1]);
    CK(low >= 0 && high >= 0 && scene->nodes[low].props.w[UG_P_SIZE] == 0 &&
       fabsf(scene->nodes[high].props.w[UG_P_SIZE] - 164.f) < .001f,
       "ordinary bars bound out-of-range host ratings");
}

static void retail_fade_check(const char *root) {
    UgAssets assets = {0};
    char status[256] = "";
    int loaded = ug_assets_open(&assets, root, NULL, status, sizeof status);
    CK(loaded, status);
    if (!loaded) return;
    FeLotCar cars[] = {{.name = "PEUGOT"}, {.name = "FOCUS"},
                       {.name = "MIATA"}, {.name = "SKYLINE"}};
    /* A prefilled modified-car rating must not override the stock lot value
     * resolved by the retail refresh at 0x496160–0x4961db. */
    cars[0].rated = 1;
    cars[0].rating[0] = cars[0].rating[1] = cars[0].rating[2] = 1.f;
    FeLot lot;
    fel_open(&lot, cars, 4, 0, 0);
    GvScreen screen = {0};
    int bound = fel_bind(&lot, &screen, &assets);
    CK(bound, screen.status);
    if (bound) {
        lot.bank = 1450;
        fel_sync(&lot, &screen);
        int cash_found = 0;
        for (int i = 0; i < screen.scene.n; i++) {
            UgNode *node = &screen.scene.nodes[i];
            if (node->obj->guid == 0xe1c11) {
                cash_found = 1;
                CK(node->text_override && !strcmp(node->text_override, "1,450"),
                   "lot PLAYER_CASH displays the grouped bank amount");
            }
        }
        CK(cash_found, "lot PLAYER_CASH object found");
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
        int rail=ug_scene_find_name(&screen.scene,0x66eaf210u);
        int tab=ug_scene_find_name(&screen.scene,0x95043b2du);
        int left=ug_scene_find_name(&screen.scene,0x42aa46bcu);
        int right=ug_scene_find_name(&screen.scene,0x42aa46bdu);
        CK(rail>=0 && tab>=0 && left>=0 && right>=0,"retail lot rail objects found");
        if(rail>=0 && tab>=0 && left>=0 && right>=0) {
            CK(ug_scene_start_script(&screen.scene,tab,fade),"lot tab fade starts");
            const int selected[]={0,1,3};
            for(unsigned k=0;k<sizeof selected/sizeof *selected;k++) {
                lot.sel=selected[k];fel_sync(&lot,&screen);
                float cx=screen.scene.nodes[rail].we;
                float width=screen.scene.nodes[rail].obj->size[0];
                float expected=cx-width*.5f+8.f+(width-16.f)*selected[k]/3.f;
                CK(fabsf(screen.scene.nodes[tab].we-expected)<.01f,"retail lot dot follows selected car");
                CK(screen.scene.nodes[left].app_hidden==(selected[k]==0),"retail lot left boundary");
                CK(screen.scene.nodes[right].app_hidden==(selected[k]==3),"retail lot right boundary");
                gv_screen_update(&screen,40);
                CK(fabsf(screen.scene.nodes[tab].we-expected)<.01f,"lot fade preserves dot position");
            }
            lot.sel=0;
        }
    }
    if (bound) retail_selection_check(&lot, &screen);
    gv_screen_free(&screen);
    /* The decoded file list can be absent while the installed GLOBALB is
     * present: 0x511e60–0x511e8e still selects the record's make. */
    UgAssets disk_only = assets;
    disk_only.nfiles = 0;
    FeLot disk_lot;
    fel_open(&disk_lot, cars, 4, 0, 0);
    fel_make_logos(&disk_lot, &disk_only);
    CK(disk_lot.make_logo[0] == ug_hash_upper("CARSELECT_MANUFACTURER_PEUGEOT") &&
       disk_lot.make_logo[3] == ug_hash_upper("CARSELECT_MANUFACTURER_NISSAN"),
       "manufacturer selection reads installed records without decoded asset files");
    /* The FNG is still available, but neither decoded nor on-disk GLOBALB
     * can supply the stock record used by 0x496160–0x4961db. */
    UgAssets missing = assets;
    missing.nfiles = 0;
    snprintf(missing.dir, sizeof missing.dir, "/nonexistent-openug2-data");
    FeLot stale;
    fel_open(&stale, cars, 1, 0, 0);
    GvScreen no_ratings = {0};
    int missing_bound = fel_bind(&stale, &no_ratings, &missing);
    CK(missing_bound, "lot binds without stock physics data");
    if (missing_bound) CK(!stale.car[0].rated, "missing stock data clears modified-car ratings");
    gv_screen_free(&no_ratings);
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
