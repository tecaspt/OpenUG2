/* career_test.c -- synthetic unit test for career.c (no retail data). */
#include "career.h"
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static CareerData cd;
enum { H_A = 0x100, H_B, H_C, H_D, H_E, H_F, H_G, H_H, H_I };
/* Fills a race slot in the caller's table; mk() is the shared global build fixture. */
static void mk_in(CareerData *d, int i, const char *name, uint32_t hash, int mode, int cat, int stage, uint32_t arg, uint32_t purse, uint32_t rep)
{
    CdRace *r = &d->race[i];
    memset(r, 0, sizeof *r);
    strcpy(r->name, name); r->name_hash = hash; r->locator_hash = hash + 0x1000;
    r->unlock_mode = (uint8_t)mode; r->category = (uint8_t)cat; r->stage = (uint8_t)stage;
    r->unlock_arg = arg; r->purse = purse; r->rep_base = rep;
}
static void mk(int i, const char *name, uint32_t hash, int mode, int cat, int stage, uint32_t arg, uint32_t purse, uint32_t rep)
{
    mk_in(&cd, i, name, hash, mode, cat, stage, arg, purse, rep);
}
static void mkzone(int i, uint32_t hash, float x0, float y0, float x1, float y1)
{
    cd.zone[i].hash = hash;
    cd.zone[i].poly[0][0] = x0; cd.zone[i].poly[0][1] = y0; cd.zone[i].poly[1][0] = x1; cd.zone[i].poly[1][1] = y0;
    cd.zone[i].poly[2][0] = x1; cd.zone[i].poly[2][1] = y1; cd.zone[i].poly[3][0] = x0; cd.zone[i].poly[3][1] = y1;
}
static void build_data(void)
{
    memset(&cd, 0, sizeof cd);
    mk(0, "S1_A", H_A, CD_UNLOCK_STAGE,    CD_CAT_WORLD,   1, 0, 250, 10);
    mk(1, "S1_B", H_B, CD_UNLOCK_STAGE,    CD_CAT_WORLD,   1, 0, 300, 12);
    mk(2, "S1_C", H_C, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD,   1, 0, 100, 5);
    mk(3, "S1_U", H_D, CD_UNLOCK_URL,      CD_CAT_URL,     1, 1u << 16, 500, 20);   /* needs 1 stage win */
    mk(4, "S1_SPON", H_E, CD_UNLOCK_SPONSOR, CD_CAT_SPONSOR, 1, 0, 400, 15);
    mk(5, "S1_SUV", H_F, CD_UNLOCK_STAGE,  CD_CAT_WORLD,   1, 0, 999, 99);
    cd.race[5].suv = 1;
    mk(6, "S1_HID", H_G, CD_UNLOCK_STAGE,  CD_CAT_WORLD,   1, 0, 999, 99);
    cd.race[6].hidden = 1;
    mk(7, "S2_A", H_H, CD_UNLOCK_STAGE,    CD_CAT_WORLD,   2, 0, 600, 30);
    mk(8, "S2_B", H_I, CD_UNLOCK_STAGE,    CD_CAT_WORLD,   2, 0, 700, 35);
    cd.nrace = 9;
    cd.stage[0].index = 1; cd.stage[0].req_total = 2; cd.stage[0].req_url = 0; cd.stage[0].final_race = H_B;
    cd.stage[1].index = 2; cd.stage[1].req_total = 2; cd.stage[1].req_url = 1; cd.stage[1].nsponsors = 0;
    cd.nstage = 2;
    for (int i = 0; i < cd.nstage; i++) {
        memset(cd.stage[i].active_limit, -1, sizeof cd.stage[i].active_limit);
        cd.stage[i].hidden_limit = -1;
    }
    mkzone(0, H_A + 0x1000, 0, 0, 10, 10);
    mkzone(1, H_B + 0x1000, 100, 100, 110, 110);
    mkzone(2, H_H + 0x1000, 200, 200, 210, 210);
    cd.nzone = 3;
}
static CrResult res(uint32_t h, int place, int failed, int aborted);
static int state_eq(const CareerState *a, const CareerState *b);

/* ---- M6 stage 0 / car lot data ---- */
enum { H_OPT = 0x200, H_DA, H_DB, H_S1, H_URL, H_LOT1 = 0x300, H_CRIB, H_LOT2, H_PERF };
static uint32_t nh(const char *s) { uint32_t h = 0xFFFFFFFFu; while (*s) h = h * 33u + (uint8_t)*s++; return h; }
static void mkshop_in(CareerData *d, int i, const char *name, uint32_t hash, int type, int stage)
{
    CdShop *p = &d->shop[i];
    memset(p, 0, sizeof *p);
    strcpy(p->name, name); p->hash = hash; p->zone_hash = hash + 0x1000; p->type = (uint8_t)type; p->open_stage = (uint8_t)stage;
}
static void mkshop(int i, const char *name, uint32_t hash, int type, int stage)
{
    mkshop_in(&cd, i, name, hash, type, stage);
}
static void build_lot_data(void)
{
    memset(&cd, 0, sizeof cd);
    mk(0, "S0_OPT", H_OPT, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 0, 0, 200, 4);
    mk(1, "DDAY_A", H_DA, CD_UNLOCK_SCRIPTED, CD_CAT_INTRO, 0, 0, 0, 0);
    cd.race[1].type = CD_TYPE_SCRIPTED; cd.race[1].shop_hash = H_LOT1; cd.race[1].preset_hash = 0x777;
    mk(2, "DDAY_B", H_DB, CD_UNLOCK_SCRIPTED, CD_CAT_INTRO, 0, H_DA, 0, 0);
    cd.race[2].type = CD_TYPE_SCRIPTED; cd.race[2].shop_hash = H_CRIB;
    mk(3, "S1_R", H_S1, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 1, H_DB, 300, 5);
    mk(4, "S2_URL", H_URL, CD_UNLOCK_STAGE, CD_CAT_URL, 2, 0, 900, 9);
    cd.nrace = 5;
    cd.stage[0].index = 0; cd.stage[0].req_total = 1; cd.stage[0].final_race = H_DB;
    cd.stage[1].index = 1; cd.stage[1].req_total = 1;
    cd.stage[2].index = 2; cd.stage[2].req_total = 9;
    cd.nstage = 3;
    for (int i = 0; i < cd.nstage; i++) memset(cd.stage[i].active_limit, -1, sizeof cd.stage[i].active_limit);
    mkshop(0, "LOT1", H_LOT1, CD_SHOP_CAR_LOT, 0);
    mkshop(1, "CRIB", H_CRIB, CD_SHOP_CRIB, 0);
    mkshop(2, "LOT2", H_LOT2, CD_SHOP_CAR_LOT, 2);
    mkshop(3, "PERF", H_PERF, CD_SHOP_PERF, 0);
    cd.nshop = 4;
    mkzone(0, H_OPT + 0x1000, 0, 0, 10, 10);
    mkzone(1, H_LOT1 + 0x1000, 100, 0, 115, 15);
    mkzone(2, H_CRIB + 0x1000, 200, 0, 221, 21);
    mkzone(3, H_LOT2 + 0x1000, 300, 0, 315, 15);
    mkzone(4, H_PERF + 0x1000, 400, 0, 415, 15);
    cd.nzone = 5;
    cd.unlock[0].car_hash = nh("CAR_U"); cd.unlock[0].race[0] = H_URL;
    cd.unlock[1].car_hash = nh("CAR_V"); cd.unlock[1].race[1] = H_URL;
    cd.unlock[2].car_hash = nh("CAR_W"); cd.unlock[2].race[0] = H_URL; cd.unlock[2].race[1] = H_URL;
    cd.nunlock = 3;
}
static int lot_has(const CrLotCar *c, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) if (!strcmp(c[i].name, name)) return i;
    return -1;
}

static void test_shop_height(void)
{
    static CareerState state;
    float height = -999;
    build_lot_data(); cr_new_stage0(&state, &cd, 0);
    cd.nmarker = 1;
    cd.marker[0] = (CdMarker){ H_LOT1, 105, 5, 10, 0 };
    CHECK(cr_shop_height(&cd, 0, &height) && height == 10);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 10) == 0);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 17.99f) == 0);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 2.01f) == 0);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 18) == -1);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 2) == -1);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, NAN) == -1);
    CHECK(cr_shop_hit(&state, &cd, 50, 50, 10) == -1);
    cd.shop[0].hidden = 1;
    CHECK(cr_shop_discover(&state, &cd, 105, 5, 30) == -1 && state.nshop_seen == 0);
    CHECK(cr_shop_discover(&state, &cd, 105, 5, 10) == 0 && state.nshop_seen == 1);
    CHECK(cr_shop_discover(&state, &cd, 105, 5, 10) == -1);
    cd.shop[0].hidden = 0;
    cd.marker[0].z = 0;
    CHECK(cr_shop_height(&cd, 0, &height) && height == 0); /* sea level is a valid marker */
    cd.marker[0].x = 100; cd.marker[0].y = 0;
    CHECK(cr_shop_height(&cd, 0, &height)); /* edge marker */
    cd.marker[0].z = NAN;
    CHECK(!cr_shop_height(&cd, 0, &height));
    cd.marker[0].z = 10;
    cd.marker[0].x = 500;
    CHECK(!cr_shop_height(&cd, 0, &height)); /* unrelated placement */
    cd.nmarker = 0;
    cd.zone[1].gps[0] = 105; cd.zone[1].gps[1] = 5; cd.zone[1].gps[2] = 10;
    CHECK(cr_shop_height(&cd, 0, &height) && height == 10);
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 30) == -1);
    cd.zone[1].gps[0] = 500; /* distant approach is not a height under this zone */
    CHECK(!cr_shop_height(&cd, 0, &height));
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 30) == 0); /* missing safe height keeps XY behavior */
    cd.nmarker = 1; cd.marker[0] = (CdMarker){ H_LOT1, 105, 5, 193, 0 };
    cd.zone[1].gps[2] = 10;
    CHECK(!cr_shop_height(&cd, 0, &height)); /* conflicting records */
    CHECK(cr_shop_hit(&state, &cd, 105, 5, 10) == 0);
    CHECK(!cr_shop_height(NULL, 0, &height) && !cr_shop_height(&cd, -1, &height));
    CHECK(!cr_shop_height(&cd, cd.nshop, &height) && !cr_shop_height(&cd, 0, NULL));
}

static void test_lot(void)
{
    static CareerState s, t;
    static const char *const inst[] = { "STARTER1", "CAR_U", "CAR_V", "CAR_W" };
    static const char *const inst_b[] = { "CAR_V", "CAR_W" };
    static const char *const inst_none[] = { "STARTER1" };
    CrLotCar lot[16];
    CrOutcome o;
    int n, list[CD_MAX_RACES];
    CrResult r;
    build_lot_data();
    CHECK(cr_region_pick(&cd, inst, 4) == 0);        /* both columns complete: tie -> A */
    CHECK(cr_region_pick(&cd, inst_b, 2) == 1);      /* A lacks CAR_U -> B */
    CHECK(cr_region_pick(&cd, inst_none, 1) == 0);   /* neither -> A */
    CHECK(cr_region_pick(&cd, NULL, 0) == 0);
    cr_new_stage0(&s, &cd, 0);
    CHECK(s.started && s.stage == 0 && !s.intro_done && s.bank == 0 && s.nowned == 0 && s.region == 0 && !s.car[0]);
    cr_new_stage0(&t, &cd, 7);
    CHECK(t.region == CR_REGION_UNKNOWN);
    /* objectives and map */
    CHECK(cr_objective(&s, &cd) == 1);
    n = cr_list(&s, &cd, list, CD_MAX_RACES);
    CHECK(n == 0);                                   /* no events before the car purchase (0x527d30) */
    CHECK(cr_shop_open(&s, &cd, 0) && cr_shop_open(&s, &cd, 1) && !cr_shop_open(&s, &cd, 2) && cr_shop_open(&s, &cd, 3));
    CHECK(!cr_shop_open(&s, &cd, -1) && !cr_shop_open(&s, &cd, 9));
    CHECK(cr_shop_hit(&s, &cd, 105, 5, 0) == 0 && cr_shop_hit(&s, &cd, 220, 20, 0) == 1);
    CHECK(cr_shop_hit(&s, &cd, 305, 5, 0) == -1 && cr_shop_hit(&s, &cd, 405, 5, 0) == 3 && cr_shop_hit(&s, &cd, 50, 50, 0) == -1);
    {   /* hidden shops: closed until their place is visited (0x51313A, 0x512ff0) */
        static CareerState h, back;
        static uint8_t file[65536];
        size_t len = 0;
        h = s; cd.shop[0].hidden = 1; cd.shop[2].hidden = 1;
        CHECK(!cr_shop_open(&h, &cd, 0) && cr_shop_hit(&h, &cd, 105, 5, 0) == -1 && cr_shop_open(&h, &cd, 1));
        CHECK(cr_shop_discover(&h, &cd, 50, 50, 0) == -1 && cr_shop_discover(&h, &cd, 305, 5, 0) == -1);   /* nowhere; later stage */
        CHECK(cr_shop_discover(&h, &cd, 105, 5, 0) == 0 && cr_shop_discover(&h, &cd, 105, 5, 0) == -1);
        CHECK(cr_shop_open(&h, &cd, 0) && cr_shop_hit(&h, &cd, 105, 5, 0) == 0);
        len = cr_serialize(&h, file, sizeof file);
        CHECK(len > 0 && cr_parse(&back, file, len) == ST_OK && state_eq(&h, &back));
        h = s; h.shops_ready = 0; cr_refresh(&h, &cd);   /* a save without the record */
        CHECK(h.shops_ready && h.nshop_seen == 1 && cr_shop_open(&h, &cd, 0));
        cd.shop[0].hidden = 0; cd.shop[2].hidden = 0;
    }
    /* lot inventory, region A */
    n = cr_lot_list(&s, &cd, inst, 4, lot, 16);
    CHECK(n == 2 && !strcmp(lot[0].name, "STARTER1") && !strcmp(lot[1].name, "CAR_V"));
    CHECK(lot[0].starter && lot[1].starter && !lot[0].owned && lot[0].price == 0 && cr_rule_car_price(&cd, "CAR_V") == 0);
    CHECK(cr_lot_list(&s, &cd, inst, 4, lot, 1) == 1);
    {   /* Catalog costs affect later purchases, never the first starter or a failed purchase. */
        CareerState priced = s;
        cd.nstock_paint = 1;
        cd.stock_paint[0].car = cd_hash("CAR_V");
        cd.stock_paint[0].price = 18000;
        CHECK(cr_rule_car_price(&cd, "CAR_V") == 18000);
        CareerState first = s;
        CHECK(cr_lot_list(&first, &cd, inst, 4, lot, 16) == 2 && lot[1].price == 0);
        CHECK(cr_lot_buy(&first, &cd, inst, 4, "CAR_V", NULL) == CR_LOT_OK && first.bank == 0);
        CHECK(cr_lot_buy(&priced, &cd, inst, 4, "STARTER1", NULL) == CR_LOT_OK && priced.bank == 0);
        CHECK(cr_lot_list(&priced, &cd, inst, 4, lot, 16) == 2 && lot[1].price == 18000);
        CareerState unchanged = priced;
        CHECK(cr_lot_buy(&priced, &cd, inst, 4, "CAR_V", NULL) == CR_LOT_E_FUNDS && state_eq(&priced, &unchanged));
        priced.bank = 18001;
        CHECK(cr_lot_buy(&priced, &cd, inst, 4, "CAR_V", NULL) == CR_LOT_OK && priced.bank == 1 && cr_owns(&priced, "CAR_V"));
        cd.stock_paint[0].price = -1;
        CHECK(cr_rule_car_price(&cd, "CAR_V") == 0);
        cd.nstock_paint = 0;
    }
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "CAR_U", &o) == CR_LOT_E_LOCKED);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "NOPE", &o) == CR_LOT_E_ARG);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, NULL, &o) == CR_LOT_E_ARG);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "", &o) == CR_LOT_E_ARG);
    /* an optional stage-0 win must not end stage 0 (req_total 1 is not the stage-0 rule) */
    r = res(H_OPT, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1 && s.stage == 0 && s.bank == 200 && !cr_stage_complete(&s, &cd));
    /* buy: DDAY_A resolved by the choice */
    memset(&o, 0x55, sizeof o);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "STARTER1", &o) == CR_LOT_OK);
    CHECK(o.first_win == 1 && o.stage_before == 0 && o.stage_after == 0 && o.reward.cash == 0);
    CHECK(!strcmp(s.car, "STARTER1") && s.nowned == 1 && !strcmp(s.owned[0], "STARTER1") && s.active == 0);
    CHECK(cr_owns(&s, "STARTER1") && !cr_owns(&s, "CAR_V") && !cr_owns(&s, NULL) && s.bank == 200);
    CHECK(cr_objective(&s, &cd) == 2 && s.stage == 0 && !s.intro_done);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "STARTER1", &o) == CR_LOT_E_SAME);
    n = cr_lot_list(&s, &cd, inst, 4, lot, 16);
    CHECK(n == 2 && lot[0].owned && !lot[1].owned);
    /* the crib resolves DDAY_B: stage 0 -> 1 only there */
    CHECK(cr_objective_done(&s, &cd, 0, &o) == 0 && s.stage == 0);   /* wrong shop */
    CHECK(cr_objective_done(&s, &cd, 1, &o) == 1);
    CHECK(o.first_win && o.stage_before == 0 && o.stage_after == 1 && s.stage == 1 && s.intro_done);
    CHECK(cr_objective(&s, &cd) == -1 && cr_objective_done(&s, &cd, -1, &o) == 0 && o.stage_after == 1);
    CHECK(s.won == 1 && s.entered == 1);             /* story events are not counted as race wins */
    n = cr_list(&s, &cd, list, CD_MAX_RACES);
    CHECK(n == 1 && list[0] == 3);
    /* A purchase preserves the first car's installed parts. */
    s.paint[0][0] = 1234;
    s.tuning[0][2][17] = 173;
    memset(s.tuning[1], 0, sizeof s.tuning[1]);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "CAR_V", &o) == CR_LOT_OK && o.first_win == 0 && o.stage_after == 1);
    CHECK(s.nowned == 2 && !strcmp(s.owned[0], "STARTER1") && !strcmp(s.owned[1], "CAR_V") && !strcmp(s.car, "CAR_V"));
    CHECK(s.active == 1 && s.paint[0][0] == 1234 && s.paint[1][0] == 0);
    CHECK(s.tuning[0][2][17] == 173 && s.tuning[1][0][0] == 100 && s.tuning[1][4][40] == 100);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "STARTER1", &o) == CR_LOT_E_SAME);
    /* unlock race won -> CAR_U and CAR_W on sale (region A) */
    s.stage = 5;   /* shop 0x9103 opens at stage 5 */
    r = res(H_URL, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    n = cr_lot_list(&s, &cd, inst, 4, lot, 16);
    CHECK(n == 4 && lot_has(lot, n, "CAR_U") >= 0 && !lot[lot_has(lot, n, "CAR_U")].starter);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "CAR_W", &o) == CR_LOT_OK && !strcmp(s.car, "CAR_W"));
    t = s; t.nowned = CR_MAX_OWNED;
    CHECK(cr_lot_buy(&t, &cd, inst, 4, "CAR_U", &o) == CR_LOT_E_FULL);
    CHECK(t.nowned == CR_MAX_OWNED && !strcmp(t.car, "CAR_W") && t.paint[0][0] == 1234);
    CHECK(cr_shop_open(&s, &cd, 2));
    /* region B: CAR_V locked, CAR_U a starter */
    cr_new_stage0(&t, &cd, 1);
    n = cr_lot_list(&t, &cd, inst, 4, lot, 16);
    CHECK(n == 2 && lot_has(lot, n, "CAR_U") >= 0 && lot_has(lot, n, "CAR_V") < 0);
    /* unknown region: picked from the installed cars and fixed on the first buy */
    cr_new_stage0(&t, &cd, -1);
    n = cr_lot_list(&t, &cd, inst_b, 2, lot, 16);
    CHECK(n == 0);                                   /* region B by pick; CAR_V/CAR_W locked */
    CHECK(cr_lot_buy(&t, &cd, inst_b, 2, "CAR_V", &o) == CR_LOT_E_LOCKED && t.region == CR_REGION_UNKNOWN);
    CHECK(cr_lot_buy(&t, &cd, inst, 4, "STARTER1", &o) == CR_LOT_OK && t.region == 0);
}

/* schema 2 OWNED TLV, schema 1 migration, schema 3 rejection, truncation */
static void test_save2(void)
{
    static CareerState s, t, u;
    static uint8_t buf[16384], blk[512], tmp[1024];
    uint8_t a[8];
    size_t len, bl, tl, i;
    StContainerView v;
    cr_new(&s, &cd, "FIRST");
    CHECK(s.nowned == 1 && !strcmp(s.owned[0], "FIRST") && s.region == CR_REGION_UNKNOWN);
    strcpy(s.owned[1], "SECOND_CAR_WITH_A_31_CHAR_NAME_"); s.nowned = 2; s.active = 1; s.region = 1;
    strcpy(s.car, "SECOND_CAR_WITH_A_31_CHAR_NAME_");
    s.paint[0][0] = 1234; s.paint[1][0] = 5678;
    s.perf[0][0] = 1; s.perf[1][0] = 2;
    s.vinyl[0][0].design = 44; s.extra_visual[1][161] = 55;
    s.stage = 0; s.bank = 12345;
    len = cr_serialize(&s, buf, sizeof buf);
    CHECK(len > 0);
    CHECK(st_container_parse(buf, len, &v) == ST_OK && v.size_a == 8 && v.a[4] == CR_SCHEMA);
    memset(&t, 0x33, sizeof t);
    CHECK(cr_parse(&t, buf, len) == ST_OK && state_eq(&s, &t));
    for (i = 0; i < len; i++) CHECK(cr_parse(&u, buf, i) != ST_OK);
    s.nowned = 6;
    CHECK(cr_serialize(&s, buf, sizeof buf) == 0);
    s.nowned = 2;
    /* schema 1 blob written by hand: CORE, CAR, POSE */
    a[0] = 0x4F; a[1] = 0x55; a[2] = 0x43; a[3] = 0x52; a[4] = 1; a[5] = a[6] = a[7] = 0;
    memset(blk, 0, sizeof blk);
    bl = 0;
    blk[bl] = 1; blk[bl + 4] = 24; bl += 8;
    blk[bl] = 1; blk[bl + 1] = 3; blk[bl + 2] = 1; blk[bl + 4] = 0x10; blk[bl + 5] = 0x27; bl += 24;   /* stage 3, bank 10000 */
    blk[bl] = 3; blk[bl + 4] = 6; bl += 8; memcpy(blk + bl, "OLDCAR", 6); bl += 6;
    blk[bl] = 4; blk[bl + 4] = 16; bl += 8 + 16;
    blk[bl] = 5; blk[bl + 4] = 3; bl += 8 + 3;      /* a tag-5 TLV is not defined in schema 1: dropped */
    tl = st_container_build(tmp, sizeof tmp, a, 8, blk, (uint32_t)bl);
    CHECK(tl > 0);
    memset(&t, 0x44, sizeof t);
    CHECK(cr_parse(&t, tmp, tl) == ST_OK);
    CHECK(t.stage == 3 && t.bank == 10000 && t.started == 1 && !strcmp(t.car, "OLDCAR") && t.nextra == 0);
    CHECK(t.nowned == 1 && !strcmp(t.owned[0], "OLDCAR") && t.active == 0 && t.region == CR_REGION_UNKNOWN);
    len = cr_serialize(&t, buf, sizeof buf);       /* re-saved as schema 2 */
    CHECK(len > 0 && cr_parse(&u, buf, len) == ST_OK && state_eq(&t, &u));
    CHECK(st_container_parse(buf, len, &v) == ST_OK && v.a[4] == CR_SCHEMA);
    /* schema 1 without a car: owns nothing */
    tl = st_container_build(tmp, sizeof tmp, a, 8, blk, 32);
    CHECK(cr_parse(&t, tmp, tl) == ST_OK && t.nowned == 0 && t.region == CR_REGION_UNKNOWN);
    /* schema 3 refused */
    a[4] = CR_SCHEMA + 1;
    tl = st_container_build(tmp, sizeof tmp, a, 8, blk, 32);
    CHECK(cr_parse(&t, tmp, tl) == ST_E_INCOMPATIBLE);
    /* malformed OWNED TLVs (schema 2) */
    a[4] = 2;
    {
        static const uint8_t bad5[4][4] = { { 6, 0, 0, 0 }, { 1, 1, 0, 0 }, { 0, 1, 0, 0 }, { 1, 0, 0, 0 } };
        static const uint32_t badlen[4] = { 4 + 32 * 6, 36, 4, 35 };   /* last: length short of n x 32 */
        int k;
        for (k = 0; k < 4; k++) {
            memset(blk, 0, sizeof blk);
            blk[0] = 5; blk[4] = (uint8_t)badlen[k]; blk[5] = (uint8_t)(badlen[k] >> 8);
            memcpy(blk + 8, bad5[k], 4);
            tl = st_container_build(tmp, sizeof tmp, a, 8, blk, 8 + badlen[k]);
            CHECK(tl > 0 && cr_parse(&t, tmp, tl) == ST_E_CORRUPT);
        }
        /* well-formed empty OWNED */
        memset(blk, 0, sizeof blk);
        blk[0] = 5; blk[4] = 4; blk[10] = 1;
        tl = st_container_build(tmp, sizeof tmp, a, 8, blk, 12);
        CHECK(cr_parse(&t, tmp, tl) == ST_OK && t.nowned == 0 && t.region == 1);
    }
}

static void test_save3(void)
{
    static CareerState s,t;static uint8_t bytes[16384],block[8192],out[16384];
    StContainerView v;uint8_t header[8];size_t n;
    cr_new(&s,&cd,"GOLF");s.config[0].car.parts[N2_PART_AUDIO]=1001;
    strcpy(s.config[0].rim_brand,"NFSU");s.config[0].rim_style=2;
    n=cr_serialize(&s,bytes,sizeof bytes);
    CHECK(n&&st_container_parse(bytes,n,&v)==ST_OK);
    memcpy(header,v.a,8);memcpy(block,v.b,v.size_b);
    size_t at=0;
    while(at+8<=v.size_b&&block[at]!=6) {
        uint32_t size=(uint32_t)block[at+4]|(uint32_t)block[at+5]<<8;
        at+=8+size;
    }
    CHECK(at+96<=v.size_b);
    /* Schema 2 migration keeps ownership but installs stock. */
    header[4]=2;n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    CHECK(cr_parse(&t,out,n)==ST_OK&&t.nowned==1&&t.config[0].car.parts[N2_PART_AUDIO]==0);
    header[4]=3;
    /* Count mismatch, invalid value, duplicate config record, no output mutation. */
    uint8_t saved=block[at+4];block[at+4]=0;
    n=st_container_build(out,sizeof out,header,8,block,(uint32_t)at+8);
    CHECK(cr_parse(&t,out,n)==ST_E_CORRUPT);block[at+4]=saved;
    block[at+8]=255;block[at+9]=255;
    n=st_container_build(out,sizeof out,header,8,block,v.size_b);
    CareerState before=t;
    CHECK(cr_parse(&t,out,n)==ST_E_CORRUPT&&state_eq(&t,&before));
    memcpy(block,v.b,v.size_b);memcpy(block+v.size_b,block+at,96);
    n=st_container_build(out,sizeof out,header,8,block,v.size_b+96);
    CHECK(cr_parse(&t,out,n)==ST_E_CORRUPT);
}

static uint32_t rim_rd32(const uint8_t *p) { return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static void test_rim_history(void)
{
    static CareerState s,t,before;static uint8_t bytes[17408],out[17408],block[16384];
    const unsigned index=(15*16+2)*3; /* NFSU, style 3, first size */
    StContainerView v;cr_new(&s,&cd,"GOLF");
    size_t n=cr_serialize(&s,bytes,sizeof bytes);CHECK(n && st_container_parse(bytes,n,&v)==ST_OK);
    size_t at=0;while(at+8<=v.size_b && rim_rd32(v.b+at)!=0x5250)at+=8+rim_rd32(v.b+at+4);
    CHECK(at==v.size_b); /* empty legacy state has no extension */
    s.nowned=2;strcpy(s.owned[1],"CIVIC");s.rim_outer[1]=23;
    strcpy(s.config[1].rim_brand,"NFSU");s.config[1].rim_style=3;s.config[1].rim_id=index+1;
    s.rim_bought[1][index/8]|=(uint8_t)(1u<<(index%8));
    n=cr_serialize(&s,bytes,sizeof bytes);CHECK(n && cr_parse(&t,bytes,n)==ST_OK);
    CHECK(t.rim_outer[0]==0 && t.rim_outer[1]==23 && t.config[1].rim_id==index+1 && t.config[1].rim_style==3 && !memcmp(t.rim_bought,s.rim_bought,sizeof s.rim_bought));
    CHECK(st_container_parse(bytes,n,&v)==ST_OK);memcpy(block,v.b,v.size_b);
    at=0;while(at+8<=v.size_b && rim_rd32(block+at)!=0x5250)at+=8+rim_rd32(block+at+4);
    CHECK(at+8+4+2*148<=v.size_b && rim_rd32(block+at+4)==4+2*148);
    if(at+8+4+2*148>v.size_b)return;
    size_t payload=at+8,row=payload+4+148;before=t;
    const size_t offsets[]={at+2,at+4,payload,payload+1,payload+2,payload+3,row,row+1,row+2,row+4+index/8};
    const uint8_t values[]={1,0,2,3,1,1,22,1,0,0};
    for(unsigned i=0;i<sizeof offsets/sizeof *offsets;i++) {
        uint8_t old=block[offsets[i]];block[offsets[i]]=values[i];
        size_t m=st_container_build(out,sizeof out,v.a,v.size_a,block,v.size_b);
        int status = offsets[i] == payload ? ST_E_INCOMPATIBLE : ST_E_CORRUPT;
        CHECK(m && cr_parse(&t,out,m)==status && !memcmp(&t,&before,sizeof t));block[offsets[i]]=old;
    }
    block[row]=34;block[row+2]=(uint8_t)(index+2);block[row+3]=(uint8_t)((index+2)>>8);
    n=st_container_build(out,sizeof out,v.a,v.size_a,block,v.size_b);
    CHECK(n && cr_parse(&t,out,n)==ST_E_CORRUPT && !memcmp(&t,&before,sizeof t));
    memcpy(block,v.b,v.size_b);
    memcpy(block+v.size_b,block+at,8+4+2*148);
    n=st_container_build(out,sizeof out,v.a,v.size_a,block,v.size_b+8+4+2*148);
    CHECK(n && cr_parse(&t,out,n)==ST_E_CORRUPT && !memcmp(&t,&before,sizeof t));
    size_t config=0;while(config+8<=v.size_b && rim_rd32(block+config)!=6)config+=8+rim_rd32(block+config+4);
    CHECK(config+8+2*88<=v.size_b);
    if(config+8+2*88<=v.size_b) {
        CHECK(rim_rd32(block+config+8+88+84)==1); /* old readers' NFSU fallback */
        block[config+8+88+84]=2;
        n=st_container_build(out,sizeof out,v.a,v.size_a,block,v.size_b);
        CHECK(n && cr_parse(&t,out,n)==ST_OK && !t.config[1].rim_id && t.config[1].rim_style==2 &&
              !memcmp(t.rim_bought,s.rim_bought,sizeof s.rim_bought));
        block[config+8+88+84]=1;
        memcpy(block+config+8+88+60,"BBS\0",4);
        n=st_container_build(out,sizeof out,v.a,v.size_a,block,v.size_b);
        CHECK(n && cr_parse(&t,out,n)==ST_OK && !t.config[1].rim_id && t.rim_outer[1]==23 &&
              (t.rim_bought[1][index/8]&(1u<<(index%8))));
    }
    strcpy(s.config[1].rim_brand,"BBS");CHECK(!cr_serialize(&s,out,sizeof out));
}

static CrResult res(uint32_t h, int place, int failed, int aborted)
{
    CrResult r; memset(&r, 0, sizeof r);
    r.race_hash = h; r.place = place; r.ncars = 4; r.failed = failed; r.aborted = aborted; r.seconds = 60.0;
    return r;
}
static int listed(const CareerState *s, int race)
{
    int o[CD_MAX_RACES], n = cr_list(s, &cd, o, CD_MAX_RACES), i;
    for (i = 0; i < n; i++) if (o[i] == race) return 1;
    return 0;
}
static CrReward custom(void *user, const CdRace *race, const CrResult *r, int first)
{
    CrReward rw = {1234, 56};
    (void)race; (void)r; (void)first;
    (*(int *)user)++;
    return rw;
}
static int state_eq(const CareerState *a, const CareerState *b)
{
    int i;
    /* Task AP: CareerState grew the vinyl layers after perf/paint, changing the byte offsets that
     * cr_serialize walks. Hand-parsed old-format states (schema <= 4) must compare equal to a fresh
     * round trip, so compare per owned car member-wise, never raw struct bytes. */
    if (a->started != b->started || a->stage != b->stage || a->intro_done != b->intro_done || a->bank != b->bank ||
        a->rep != b->rep || a->entered != b->entered || a->won != b->won || a->nrec != b->nrec ||
        a->nowned != b->nowned || a->active != b->active || a->region != b->region ||
        strcmp(a->car, b->car) || memcmp(a->pose, b->pose, sizeof a->pose) || a->nextra != b->nextra ||
        memcmp(a->extra, b->extra, a->nextra)) return 0;
    if (a->races_ready != b->races_ready || a->nactive != b->nactive || a->race_seed != b->race_seed ||
        memcmp(a->active_race, b->active_race, (size_t)a->nactive * sizeof a->active_race[0])) return 0;
    if (a->shops_ready != b->shops_ready || a->nshop_seen != b->nshop_seen ||
        memcmp(a->shop_seen, b->shop_seen, sizeof a->shop_seen)) return 0;
    if (a->mag_mask != b->mag_mask || a->dvd_mask != b->dvd_mask || a->stars != b->stars) return 0;
    for (i = 0; i < a->nowned; i++) {
        if (strcmp(a->owned[i], b->owned[i]) || memcmp(&a->config[i], &b->config[i], sizeof a->config[i]) ||
            memcmp(a->perf[i], b->perf[i], sizeof a->perf[i]) || memcmp(a->paint[i], b->paint[i], sizeof a->paint[i]) ||
            memcmp(a->body_bought[i], b->body_bought[i], sizeof a->body_bought[i]) ||
            a->rim_outer[i] != b->rim_outer[i] ||
            memcmp(a->rim_bought[i], b->rim_bought[i], sizeof a->rim_bought[i]) ||
            memcmp(a->vinyl[i], b->vinyl[i], sizeof a->vinyl[i]) ||
            memcmp(a->extra_visual[i], b->extra_visual[i], sizeof a->extra_visual[i])) return 0;
    }
    for (i = 0; i < a->nrec; i++)
        if (a->rec[i].hash != b->rec[i].hash || a->rec[i].best_place != b->rec[i].best_place ||
            a->rec[i].flags != b->rec[i].flags || a->rec[i].attempts != b->rec[i].attempts) return 0;
    return 1;
}

static int visual_key_order(const void *a, const void *b)
{
    const CdVisualPart *x = a, *y = b;
    return (x->key > y->key) - (x->key < y->key);
}

static int mask_contains(uint32_t part, void *ctx)
{
    const uint32_t *mask = ctx;
    return part < CD_PERF_COMPS && (mask[part >> 5] & (1u << (part & 31))) != 0;
}

static void test_aero_from_visual_parts(void)
{
    static CareerData data;
    static CareerState state;
    memset(&data, 0, sizeof data);
    memset(&state, 0, sizeof state);
    state.nowned = 1;
    strcpy(state.owned[0], "TESTCAR");
    const char *names[] = {"TESTCAR_KIT01_FRONT_BUMPER", "TESTCAR_KIT01_REAR_BUMPER",
                           "TESTCAR_KIT01_SKIRT", "SPOILER_STYLE02", "TESTCAR_KITW01_BODY",
                           "CARBON_SPOILER"};
    const int levels[] = {1, 2, 3, 4, 1, 2};
    const int slots[] = {1, 2, 11, 12, 6, 12};
    for (int i = 0; i < 6; i++)
        data.visual_part[i] = (CdVisualPart){.key = cd_hash(names[i]), .level = levels[i], .slot = slots[i]};
    data.visual_part[5].carbon = 1;
    data.nvisual_part = 6;
    qsort(data.visual_part, 6, sizeof data.visual_part[0], visual_key_order);
    for (int group = 0; group < 4; ++group) {
        int first = 56 + group * 3;
        for (int level = 0; level < 3; ++level) {
            int part = first + level;
            CdPerfComp *component = &data.perf_comp[part];
            *component = (CdPerfComp){.valid = 1, .cat = 9, .excl = {-1,-1,-1,-1,-1}};
            component->excl[0] = (int8_t)(first + (level + 1) % 3);
            component->excl[1] = (int8_t)(first + (level + 2) % 3);
            data.perf_pkg[9][level].comp[group] = (int8_t)part;
            data.perf_pkg[9][level].n = 4;
        }
    }
    /* A component can be listed by category 9 even if a later record gave it
       a different category in the index. Clearing follows the package list. */
    data.perf_comp[55] = (CdPerfComp){.valid = 1, .cat = 1, .excl = {-1,-1,-1,-1,-1}};
    data.perf_pkg[9][0].comp[0] = 55;
    data.perf_comp[57].excl[2] = 55;
    data.perf_comp[56].axis[0] = 0.25f;
    data.perf_comp[63].axis[1] = 0.5f;
    data.perf_comp[67].axis[1] = 0.75f;
    data.perf_comp[7] = (CdPerfComp){.valid = 1, .cat = 1, .axis = {0.4f}};
    state.config[0].car.body_kit = 1;
    state.config[0].car.spoiler_style = 2;
    state.perf[0][0] = 1u << 7;
    state.perf[0][1] = (1u << (57 - 32)) | (1u << (55 - 32)); /* stale aero must be rebuilt */
    uint32_t mask[3];
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(mask[0] == (1u << 7));
    CHECK(mask[1] == ((1u << (56 - 32)) | (1u << (61 - 32)) | (1u << (63 - 32))));
    CHECK(mask[2] == (1u << (67 - 64)));
    data.perf_comp[8] = (CdPerfComp){.valid = 1, .cat = 3, .excl = {-1,-1,-1,-1,-1}};
    data.perf_pkg[3][0] = (CdPerfPkg){.n = 1, .comp = {8}};
    uint32_t preview[3], saved[3];
    memcpy(saved, state.perf[0], sizeof saved);
    cr_perf_preview_effective_package(&state, &data, 3, 1, preview);
    CHECK(preview[0] == (mask[0] | (1u << 8)) && preview[1] == mask[1] && preview[2] == mask[2]);
    CHECK(memcmp(saved, state.perf[0], sizeof saved) == 0);
    data.perf_comp[8].require[0] = 10; /* component 9 is absent */
    cr_perf_preview_effective_package(&state, &data, 3, 1, preview);
    CHECK(memcmp(preview, mask, sizeof mask) == 0);
    data.perf_comp[8].require[0] = 0;
    data.ntune_desc = 2;
    data.tune_desc[0] = (CdTuneDesc){.part = 56, .id = 21, .grade = 1};
    data.tune_desc[1] = (CdTuneDesc){.part = 66, .id = 22, .grade = 2};
    CHECK(cd_tune_desc(&data, 21, mask_contains, mask) == &data.tune_desc[0]);
    CHECK(cd_tune_desc(&data, 22, mask_contains, mask) == NULL);
    float fractions[CD_PERF_CATS][4];
    cr_perf_mask_fraction(&data, mask, fractions);
    CHECK(fractions[1][0] == 0.4f && fractions[9][0] == 0.25f && fractions[9][1] == 1.0f);
    state.extra_visual[0][12] = cd_hash("CARBON_SPOILER");
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(mask[2] == (1u << (66 - 64)));
    CHECK(cd_tune_desc(&data, 22, mask_contains, mask) == &data.tune_desc[1]);
    state.extra_visual[0][6] = cd_hash("TESTCAR_KITW01_BODY");
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(mask[1] == ((1u << (58 - 32)) | (1u << (61 - 32))));
    CHECK(mask[2] == ((1u << (64 - 64)) | (1u << (67 - 64))));
    data.perf_pkg[9][2].comp[0] = 55;
    data.perf_comp[55].require[0] = 9; /* component 8 is absent */
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(mask_contains(57, mask) && !mask_contains(55, mask) && !mask_contains(58, mask));
    CHECK(mask_contains(61, mask) && mask_contains(64, mask) && mask_contains(67, mask));
    state.extra_visual[0][6] = 0;
    data.perf_comp[56].require[0] = 9;
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(!mask_contains(56, mask));
    state.perf[0][0] |= 1u << 8;
    data.perf_comp[56].excl[2] = 7;
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(mask_contains(56, mask) && !mask_contains(7, mask));
    state.nowned = 0;
    cr_perf_effective_mask(&state, &data, mask);
    CHECK(mask[0] == 0 && mask[1] == 0 && mask[2] == 0);
}

/* ---- performance shop (synthetic data) ---- */
static void test_perf(void)
{
    static CareerData pd;
    static CareerState s, t;
    static uint8_t buf[16384];
    int32_t paid;
    float u[CD_PERF_CATS][4];
    size_t len;
    memset(&pd, 0, sizeof pd);
    /* one race in stage 3 for the win counter, one perf shop open from stage 0, one gated shop open at stage 4 */
    pd.race[0].name_hash = 0x500; pd.race[0].stage = 3; pd.race[0].category = CD_CAT_WORLD; pd.race[0].unlock_mode = CD_UNLOCK_STAGE;
    pd.nrace = 1; pd.nstage = 0;
    pd.shop[0].hash = 0x9001; pd.shop[0].type = CD_SHOP_PERF; pd.shop[0].open_stage = 0;
    pd.shop[1].hash = 0x9002; pd.shop[1].type = CD_SHOP_PERF; pd.shop[1].open_stage = 4;
    pd.shop[2].hash = 0x9003; pd.shop[2].type = CD_SHOP_BODY; pd.shop[2].open_stage = 0;
    pd.nshop = 3;
    /* engine (cat 3): L1 = comps 15 ($500, 0.1) + 16 ($250, 0.2); L2 = comp 19 ($1000, 0.7) exclusive with 15 */
    pd.perf_comp[15] = (CdPerfComp){ .valid = 1, .cat = 3, .lvl = 1, .price = 500,  .axis = { 0.1f, -1, -1, -1 }, .excl = { 19, -1, -1, -1, -1 } };
    pd.perf_comp[16] = (CdPerfComp){ .valid = 1, .cat = 3, .lvl = 1, .price = 250,  .axis = { 0.2f, -1, -1, -1 }, .excl = { -1, -1, -1, -1, -1 } };
    pd.perf_comp[19] = (CdPerfComp){ .valid = 1, .cat = 3, .lvl = 2, .price = 1000, .axis = { 0.9f, -1, -1, -1 }, .excl = { 15, -1, -1, -1, -1 } };
    pd.perf_pkg[3][0] = (CdPerfPkg){ 2, { 15, 16 } };
    pd.perf_pkg[3][1] = (CdPerfPkg){ 1, { 19 } };
    pd.nperf_comp = 3;
    /* unlock id 1 (engine): L1 start, L2 = 1 win in stage 3 (type 2 {count 1, stage 3}), L3 shop 0x9002 */
    pd.ulk[0].id = 1;
    pd.ulk[0].l[0] = (CdUnlockLvl){ 0xFFFF, 0xFFFF, CD_ULK_START, 1, 0 };
    pd.ulk[0].l[1] = (CdUnlockLvl){ 0xFFFF, 0xFFFF, CD_ULK_WINS, 2, (3u << 16) | 1u };
    pd.ulk[0].l[2] = (CdUnlockLvl){ 0xFFFF, 0xFFFF, CD_ULK_SHOP, 3, 0x9002 };
    pd.nulk = 1;

    memset(&s, 0, sizeof s);
    s.started = 1; s.stage = 3; s.nowned = 1; strcpy(s.owned[0], "CAR_P"); strcpy(s.car, "CAR_P");
    CHECK(cr_perf_unlock_id(3) == 1 && cr_perf_unlock_id(-1) == -1 && cr_perf_unlock_id(CD_PERF_CATS) == -1);
    CHECK(cr_unlock_ok(&s, &pd, 1, 1));
    CHECK(!cr_unlock_ok(&s, &pd, 1, 2));                 /* stage 3, 0 wins */
    CHECK(!cr_unlock_ok(&s, &pd, 1, 3));                 /* gated shop opens at stage 4 */
    CHECK(!cr_unlock_ok(&s, &pd, 77, 1) && !cr_unlock_ok(&s, &pd, 1, 0) && !cr_unlock_ok(&s, &pd, 1, 4));
    CHECK(cr_perf_price(&s, &pd, 0, 3, 1, -1) == 675);     /* (500 + 250) * 0.9 */
    CHECK(cr_perf_price(&s, &pd, 0, 3, 1, 16) == 250 && cr_perf_price(&s, &pd, 0, 3, 1, 19) == -1);
    s.bank = 600;
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_E_FUNDS && paid == 0 && s.bank == 600);
    CHECK(cr_perf_buy(&s, &pd, 2, 3, 1, 16, &paid) == CR_PERF_E_ARG);    /* body shop does not sell engines */
    CHECK(cr_perf_buy(&s, &pd, 1, 3, 1, 16, &paid) == CR_PERF_E_ARG);    /* shop not open yet */
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, 16, &paid) == CR_PERF_OK && paid == 250 && s.bank == 350 && cr_perf_owned(&s, 16));
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, 16, &paid) == CR_PERF_E_OWNED);
    CHECK(cr_perf_price(&s, &pd, 0, 3, 1, -1) == 500);     /* one part left: no discount */
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_E_FUNDS && s.bank == 350);
    s.bank = 500;
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_OK && paid == 500 && s.bank == 0);
    CHECK(cr_perf_owned(&s, 15) && cr_perf_owned(&s, 16));
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_E_OWNED);
    cr_perf_fraction(&s, &pd, u);
    CHECK(u[3][0] > 0.299f && u[3][0] < 0.301f && u[3][1] == 0.0f && cr_perf_level_of(u[3][0]) == 0);
    s.bank = 5000;
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 2, 19, &paid) == CR_PERF_E_LOCKED);
    s.rec[0].hash = 0x500; s.rec[0].best_place = 1; s.rec[0].flags = CR_REC_WON; s.nrec = 1;   /* 1 win in stage 3 */
    CHECK(cr_unlock_ok(&s, &pd, 1, 2));
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 2, 19, &paid) == CR_PERF_OK && paid == 1000 && s.bank == 4000);
    CHECK(cr_perf_owned(&s, 19) && !cr_perf_owned(&s, 15) && cr_perf_owned(&s, 16));   /* 19 replaces 15 */
    cr_perf_fraction(&s, &pd, u);
    CHECK(u[3][0] == 1.0f && cr_perf_level_of(u[3][0]) == 3);   /* 0.2 + 0.9 clamped */
    /* 15 is paid for: it goes back on for nothing, with a warning, and 19 then does too */
    CHECK(cr_perf_bought(&s, 15) && !cr_perf_bought(&s, 14) && cr_perf_worse(&s, &pd, 15) && !cr_perf_worse(&s, &pd, 16));
    CHECK(cr_perf_price(&s, &pd, 0, 3, 1, 15) == 0 && cr_perf_price(&s, &pd, 0, 3, 1, -1) == 0);
    {
        static uint8_t blob[65536]; static CareerState back;
        size_t len = cr_serialize(&s, blob, sizeof blob);
        CHECK(len && cr_parse(&back, blob, len) == ST_OK && !memcmp(back.perf_bought, s.perf_bought, sizeof s.perf_bought));
    }
    s.bank = 0;
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, 15, &paid) == CR_PERF_OK && paid == 0 && cr_perf_owned(&s, 15) && !cr_perf_owned(&s, 19));
    CHECK(!cr_perf_worse(&s, &pd, 19) && cr_perf_buy(&s, &pd, 0, 3, 2, 19, &paid) == CR_PERF_OK && paid == 0 && cr_perf_owned(&s, 19));
    /* Megalow: two levels, 20% off a package */
    { uint32_t name = pd.shop[0].hash; CareerState fresh = s;
      memset(fresh.perf, 0, sizeof fresh.perf); memset(fresh.perf_bought, 0, sizeof fresh.perf_bought);
      pd.shop[0].hash = 0x7fc8d0d0u;
      CHECK(cr_perf_shop_levels(&pd, 0) == 2 && cr_perf_price(&fresh, &pd, 0, 3, 1, -1) == 600);
      pd.shop[0].hash = name;
      CHECK(cr_perf_shop_levels(&pd, 0) == 3 && cr_perf_price(&fresh, &pd, 0, 3, 1, -1) == 675); }
    s.bank = 4000;
    s.stage = 4;
    CHECK(cr_unlock_ok(&s, &pd, 1, 2) && cr_unlock_ok(&s, &pd, 1, 3));   /* past stage 3; gated shop open */
    CHECK(cr_perf_level_of(0.33f) == 1 && cr_perf_level_of(0.66f) == 2 && cr_perf_level_of(0.1f) == 0);

    /* paint: two gloss colours (L1, open from start via id 37), one pearl (L3, id 39, gated on a shop) */
    pd.shop[3].hash = 0x9004; pd.shop[3].type = CD_SHOP_PAINT; pd.shop[3].open_stage = 0; pd.nshop = 4;
    pd.paint[0] = (CdPaint){ .key = 0xA1, .group = CD_PAINT_GLOSS, .level = 1, .rgb = { 10, 20, 30 } };
    pd.paint[1] = (CdPaint){ .key = 0xA2, .group = CD_PAINT_GLOSS, .level = 1, .rgb = { 40, 50, 60 } };
    pd.paint[2] = (CdPaint){ .key = 0xA3, .group = CD_PAINT_PEARL, .level = 3 };
    pd.paint[3] = (CdPaint){ .key = 0xA4, .group = CD_PAINT_RIM, .level = 1 };
    pd.npaint = 4;
    pd.ulk[1].id = 37;
    pd.ulk[1].l[0] = (CdUnlockLvl){ 0, 25, CD_ULK_START, 1, 0 };
    pd.ulk[1].l[1] = (CdUnlockLvl){ 0, 60, CD_ULK_START, 2, 0 };
    pd.ulk[2].id = 39;
    pd.ulk[2].l[2] = (CdUnlockLvl){ 0, 100, CD_ULK_SHOP, 3, 0x9009 };   /* shop that does not exist: never */
    pd.nulk = 3;
    CHECK(cr_paint_slot(CD_PAINT_METAL) == 0 && cr_paint_slot(CD_PAINT_RIM) == 1 && cr_paint_slot(99) == -1);
    CHECK(cr_paint_unlock_id(CD_PAINT_CALIPER) == 79 && cr_paint_unlock_id(CD_PAINT_GLOSS) == 37 &&
          cr_paint_unlock_id(CD_PAINT_METAL) == 38 && cr_paint_unlock_id(CD_PAINT_PEARL) == 39 && cr_paint_unlock_id(CD_PAINT_HOSE) == 40);
    CHECK(cr_paint_open(&s, &pd, 0) && !cr_paint_open(&s, &pd, 2) && !cr_paint_open(&s, &pd, 3));   /* id 77 missing */
    CHECK(cr_paint_price(&pd, 0) == 25 && cr_paint_price(&pd, 2) == 100 && cr_paint_price(&pd, 3) == 0);
    s.bank = 30;
    CHECK(cr_paint_buy(&s, &pd, 0, 0, &paid) == CR_PERF_E_ARG);          /* a perf shop does not paint */
    CHECK(cr_paint_buy(&s, &pd, 3, 0, &paid) == CR_PERF_OK && paid == 25 && s.bank == 5 && cr_paint_installed(&s, 0) == 0xA1);
    CHECK(cr_paint_buy(&s, &pd, 3, 0, &paid) == CR_PERF_E_OWNED);
    CHECK(cr_paint_buy(&s, &pd, 3, 1, &paid) == CR_PERF_E_FUNDS && cr_paint_installed(&s, 0) == 0xA1);
    CHECK(cr_paint_buy(&s, &pd, 3, 2, &paid) == CR_PERF_E_LOCKED);
    s.bank = 4000;
    /* save round trip (schema 4) and corrupt TLV 7 */
    len = cr_serialize(&s, buf, sizeof buf);
    CHECK(len > 0);
    CHECK(cr_parse(&t, buf, len) == ST_OK && t.perf[0][0] == s.perf[0][0] && t.perf[0][1] == s.perf[0][1] && t.paint[0][0] == 0xA1u);
    CHECK(t.bank == s.bank && cr_perf_owned(&t, 19) && cr_perf_owned(&t, 16) && !cr_perf_owned(&t, 15));
    /* a new lot car starts stock */
    {
        static CareerState n2; n2 = s;
        memset(n2.perf, 0, sizeof n2.perf);
        CHECK(!cr_perf_owned(&n2, 19));
    }
}

static void test_sms(void)
{
    CareerState s, t;
    static uint8_t buf[16384], block[4096], a[8];
    build_data(); cr_new(&s,&cd,"CAR_X");
    CHECK(s.sms_ready && !s.nsms);
    CHECK(cr_sms_receive(&s,123,0));
    CHECK(!cr_sms_receive(&s,123,1) && cr_sms_unread(&s)==1);
    CHECK(cr_sms_receive(&s,456,1));
    CHECK(!cr_sms_read(&s,789));
    size_t n=cr_serialize(&s,buf,sizeof buf);
    CHECK(n && cr_parse(&t,buf,n)==ST_OK && t.nsms==2);
    CHECK(t.sms[0].hash==123 && !t.sms[0].read && t.sms[1].hash==456 && t.sms[1].read);
    CHECK(cr_sms_read(&t,123) && !cr_sms_unread(&t));
    for (int i=2;i<CD_MAX_SMS;i++) CHECK(cr_sms_receive(&s,1000+i,i&1));
    CHECK(!cr_sms_receive(&s,9999,0));
    n=cr_serialize(&s,buf,sizeof buf);
    CHECK(n && cr_parse(&t,buf,n)==ST_OK && t.nsms==CD_MAX_SMS);
    StContainerView v; CHECK(st_container_parse(buf,n,&v)==ST_OK);
    memcpy(a,v.a,8); memcpy(block,v.b,v.size_b);
    size_t pos=0; while(pos<v.size_b && block[pos]!=8) pos+=8+((unsigned)block[pos+4]|((unsigned)block[pos+5]<<8));
    CHECK(pos<v.size_b);
    block[pos+12+8]=block[pos+12]; /* duplicate hash */
    memcpy(block+pos+12+8,block+pos+12,4);
    n=st_container_build(buf,sizeof buf,a,8,block,v.size_b);
    CHECK(cr_parse(&t,buf,n)==ST_E_CORRUPT);
    a[4]=4;
    n=st_container_build(buf,sizeof buf,a,8,block,(uint32_t)pos);
    CHECK(cr_parse(&t,buf,n)==ST_OK && !t.sms_ready && !t.nsms);
    cd.nsms=3;
    strcpy(cd.sms[0].name,"SMS_INSTRUCTION"); cd.sms[0].name_hash=123; cd.sms[0].kind=CD_SMS_MSG; cd.sms[0].trigger=3; cd.sms[0].arg=10;
    cd.sms[1]=cd.sms[0]; strcpy(cd.sms[1].name,"ENGAGE_TIPS_SMS"); cd.sms[1].name_hash=456; cd.sms[1].kind=CD_SMS_TIP;
    cd.sms[2]=cd.sms[0]; strcpy(cd.sms[2].name,"SMS_UNLOCK_01"); cd.sms[2].name_hash=789; cd.sms[2].kind=CD_SMS_UNLOCK; cd.sms[2].trigger=12; cd.sms[2].arg=0x10001;
    cd.nulk=1; cd.ulk[0].id=1; cd.ulk[0].l[0].type=CD_ULK_WINS; cd.ulk[0].l[0].value=0x10001;
    CHECK(cr_sms_deliver(&t,&cd,-1,0,1)==1 && t.sms_ready && !cr_sms_unread(&t));
    cr_new(&s,&cd,"CAR_X");
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==0 && s.nsms==0); /* tips come from world locators */
    CHECK(cr_sms_deliver(&s,&cd,-1,9,0)==0);
    CHECK(cr_sms_deliver(&s,&cd,-1,10,0)==1 && s.sms[0].hash==123);
    s.rec[0].hash=H_A; s.rec[0].flags=CR_REC_WON; s.nrec=1;
    CHECK(cr_sms_deliver(&s,&cd,-1,10,0)==1 && s.sms[1].hash==789);
    CHECK(cr_sms_deliver(&s,&cd,-1,1000,0)==0);
    /* Triggers 12, 10 and 9 count the world, URL and sponsor wins of the stage in the argument (0x501370). The car
     * messages are URL counts, whatever region the career has. */
    static const struct { int trigger, cat; } count[] = {{12, CD_CAT_WORLD}, {10, CD_CAT_URL}, {9, CD_CAT_SPONSOR}};
    for (int k = 0; k < 3; k++) {
        static const uint32_t race[] = {H_A, H_B, H_C};
        memset(&cd,0,sizeof cd);
        for (int j = 0; j < 3; j++) {
            mk(j,"S2_RACE",race[j],CD_UNLOCK_STAGE,count[k].cat,2,0,0,0);
            snprintf(cd.sms[j].name,sizeof cd.sms[j].name,"SMS_CAR_UNLOCK_%d",j+1);
            cd.sms[j].name_hash=800+j;cd.sms[j].kind=j==1?CD_SMS_UNLOCK:CD_SMS_MSG;
            cd.sms[j].trigger=count[k].trigger;cd.sms[j].arg=0x20001+j;
        }
        mk(3,"S2_SUV",H_D,CD_UNLOCK_STAGE,CD_CAT_WORLD,2,0,0,0);cd.race[3].suv=1;
        cd.nrace=4;cd.nsms=3;
        cr_new(&s,&cd,"CAR_X");s.stage=2;s.region=k&1;
        s.nrec=1;s.rec[0].hash=H_D;s.rec[0].flags=CR_REC_WON;   /* SUV wins are not world wins */
        CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==0);
        for (int j = 0; j < 3; j++) {
            s.nrec=j+2;s.rec[j+1].hash=race[2-j];s.rec[j+1].flags=CR_REC_WON;
            CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==1 && s.sms[j].hash==800u+j);
            CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==0);
        }
    }
    /* 0x529bd0: one message for the first outrun won, one for the first lost */
    cd.sms[0].trigger=5;cd.sms[1].trigger=6;cr_new(&s,&cd,"CAR_X");
    CHECK(cr_apply_outrun(&s,&cd,0)==0 && s.nsms==1 && s.sms[0].hash==801);
    cr_apply_outrun(&s,&cd,1);cr_apply_outrun(&s,&cd,1);
    CHECK(s.nsms==2 && s.sms[1].hash==800);
}

/* The conditions of the retail event list, stage end, shops and contracts, on a small table. */
static void test_retail_gates(void)
{
    static CareerData d;
    static CareerState s, t;
    static uint8_t buf[16384];
    int list[CD_MAX_RACES];
    enum { W1 = 0x700, W2, HID, SPON, URL1, URL2, LAST, SUV };
    memset(&d, 0, sizeof d);
    mk_in(&d, 0, "W1", W1, CD_UNLOCK_STAGE, CD_CAT_WORLD, 5, 4, 0, 0);
    mk_in(&d, 1, "W2", W2, CD_UNLOCK_STAGE, CD_CAT_WORLD, 5, 4, 0, 0);
    mk_in(&d, 2, "HID", HID, CD_UNLOCK_STAGE, CD_CAT_WORLD, 5, 4, 0, 0); d.race[2].hidden = 1;
    mk_in(&d, 3, "SPON", SPON, CD_UNLOCK_STAGE, CD_CAT_SPONSOR, 5, 4, 0, 0);
    mk_in(&d, 4, "URL1", URL1, CD_UNLOCK_URL, CD_CAT_URL, 5, 2u << 16 | 5, 0, 0);
    mk_in(&d, 5, "URL2", URL2, CD_UNLOCK_URL_FINAL, CD_CAT_URL, 5, 1u << 24 | 1u << 16 | 3u << 8 | 5, 0, 0);
    mk_in(&d, 6, "LAST", LAST, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 5, URL2, 0, 0);
    mk_in(&d, 7, "SUV", SUV, CD_UNLOCK_STAGE, CD_CAT_WORLD, 5, 4, 0, 0); d.race[7].suv = 1;
    d.nrace = 8; d.nzone = 1; d.zone[0].hash = HID + 0x1000;
    d.zone[0].poly[1][0] = d.zone[0].poly[2][0] = d.zone[0].poly[2][1] = d.zone[0].poly[3][1] = 8;
    d.nstage = 1; d.stage[0].index = 5; d.stage[0].final_race = LAST; d.stage[0].nsponsors = 2;
    d.stage[0].sponsor[0] = 0x800; d.stage[0].sponsor[1] = 0x801; d.stage[0].sponsor_wins[0] = d.stage[0].sponsor_wins[1] = 1;
    d.nsponsor = 2; d.sponsor[0].hash = 0x800; d.sponsor[1].hash = 0x801; d.sponsor[1].reputation = 200;
    strcpy(d.sponsor[0].name, "A"); strcpy(d.sponsor[1].name, "B"); d.sponsor[0].race[0] = 1;
    d.dvd_stage[0] = 5; d.dvd_required = 1;
    memset(d.stage[0].active_limit, -1, sizeof d.stage[0].active_limit);
    d.stage[0].hidden_limit = -1;
    cr_new(&s, &d, "CAR_X"); s.stage = 5; cr_refresh(&s, &d);
#define WIN(h) cr_apply(&s, &d, &(CrResult){.race_hash = (h), .place = 1}, NULL, NULL, NULL)
    CHECK(cr_list(&s, &d, list, CD_MAX_RACES) == 2 && list[0] == 0 && list[1] == 1);   /* not the hidden and the last race */
    CHECK(cr_available(&s, &d, 2) && cr_zone_hit(&s, &d, 4, 4) == 2);                  /* but it is there (0x52804b) */
    CHECK(!cr_available(&s, &d, 7) && !cr_available(&s, &d, 6));
    CHECK(!cr_sponsor_pending(&s, &d));                      /* contracts wait for a world win (0x50069a) */
    s.stage_wins[4] = 2; s.stage_rep[4] = 300;               /* 150 per win in the stage before (0x5005e0) */
    CHECK(WIN(W1) && cr_sponsor_eligible(&s, &d, 0) && !cr_sponsor_eligible(&s, &d, 1));
    CHECK(s.stage_wins[5] == 1 && s.stage_rep[5] == 300);
    s.stage_rep[4] = 400; CHECK(cr_sponsor_eligible(&s, &d, 1));
    size_t n = cr_serialize(&s, buf, sizeof buf);
    CHECK(n && cr_parse(&t, buf, n) == ST_OK && t.stage_rep[4] == 400 && t.stage_wins[4] == 2 && t.stage_wins[5] == 1);
    CHECK(cr_sponsor_choose(&s, &d, 0) && cr_available(&s, &d, 3) && WIN(SPON));
    CHECK(!cr_available(&s, &d, 4));                         /* a sponsor win is not a world win (0x513510) */
    CHECK(WIN(W2) && cr_available(&s, &d, 4) && WIN(URL1));
    CHECK(!cr_available(&s, &d, 5) && WIN(HID) && !cr_available(&s, &d, 5));   /* the counts are there, the cover is not */
    s.dvd_mask = 1; cr_refresh(&s, &d);
    CHECK(cr_available(&s, &d, 5) && !cr_available(&s, &d, 6) && !cr_stage_complete(&s, &d));
    CHECK(WIN(URL2) && cr_list(&s, &d, list, CD_MAX_RACES) == 1 && list[0] == 6);       /* only the last race (0x527dce) */
    CHECK(!cr_stage_complete(&s, &d) && WIN(LAST) && cr_stage_complete(&s, &d));
    CHECK(cr_list(&s, &d, list, CD_MAX_RACES) == 0 && !cr_advance(&s, &d) && s.stage == 5);
    /* a save that won the last race under older rules keeps its other events */
    cr_new(&s, &d, "CAR_X"); s.stage = 5; WIN(LAST);
    CHECK(cr_list(&s, &d, list, CD_MAX_RACES) == 2);
    /* shops: 0x512870 */
    d.nshop = 1; d.shop[0].type = CD_SHOP_BODY; d.shop[0].open_stage = 5;
    static const struct { int mode; uint32_t arg, race; } shop[] = {{CD_SHOP_IF_RACE, W1, W1}, {CD_SHOP_IF_URL, 1, URL1},
        {CD_SHOP_IF_WORLD, 1, W2}, {CD_SHOP_IF_SPONSOR, 1, SPON}};
    for (int i = 0; i < 4; i++) {
        cr_new(&s, &d, "CAR_X"); s.stage = 5;
        d.shop[0].known = CD_SHOP_IF_ALWAYS; CHECK(cr_shop_open(&s, &d, 0));
        d.shop[0].known = (uint8_t)shop[i].mode; d.shop[0].known_arg = shop[i].arg;
        CHECK(!cr_shop_open(&s, &d, 0) && WIN(shop[i].race) && cr_shop_open(&s, &d, 0));
        s.stage = 4; CHECK(!cr_shop_open(&s, &d, 0));
    }
#undef WIN
}

/* Active rotation on invented data: more events than slots in every discipline. */
static int offered_range(const CareerState *s, const CareerData *d, int first, int count)
{
    int n = 0;
    for (int i = first; i < first + count; i++) n += cr_available(s, d, i);
    return n;
}

static void test_active_races(void)
{
    static CareerData d;
    static CareerState s, t, before;
    static uint8_t bytes[16384], other[16384], block[16384];
    const int discipline[] = {0, 4, 5, 1, 2};
    const int cap[] = {1, 1, 2, 1, 1, 2};
    memset(&d, 0, sizeof d);
    for (int i = 0; i < 42; i++) {
        char name[32]; snprintf(name, sizeof name, "ROTATE_%d", i);
        mk_in(&d, i, name, 0x9000u + i, CD_UNLOCK_STAGE, CD_CAT_WORLD, 1, 0, 0, 0);
    }
    for (int k = 0; k < 5; k++) {
        for (int j = 0; j < 3; j++) {
            d.race[3 * k + j].type = (uint8_t)discipline[k];
            d.race[20 + 3 * k + j].category = CD_CAT_SPONSOR;
            d.race[20 + 3 * k + j].type = (uint8_t)discipline[k];
        }
        d.race[15 + k].suv = 1; d.race[15 + k].type = (uint8_t)discipline[k];
    }
    for (int i = 35; i < 38; i++) { d.race[i].hidden = 1; d.race[i].type = (uint8_t)discipline[i - 35]; }
    d.race[38].category = CD_CAT_URL; d.race[38].unlock_mode = CD_UNLOCK_URL; d.race[38].unlock_arg = 3u << 16;
    d.race[39].category = CD_CAT_URL; d.race[39].unlock_mode = CD_UNLOCK_URL_FINAL;
    d.race[39].unlock_arg = 1u << 24 | 4u << 16 | 18u << 8;
    d.race[40].unlock_mode = CD_UNLOCK_SCRIPTED; d.race[40].unlock_arg = d.race[39].name_hash;
    d.race[41].stage = 2;
    d.nrace = 42; d.nstage = 2;
    d.stage[0].index = 1; d.stage[0].final_race = d.race[40].name_hash;
    d.stage[0].hidden_limit = 1; d.stage[0].nsponsors = 1; d.stage[0].sponsor[0] = 123;
    for (int k = 0; k < 6; k++) d.stage[0].active_limit[k] = (int8_t)cap[k];
    d.stage[1].index = 2; d.stage[1].final_race = d.race[41].name_hash; d.stage[1].active_limit[0] = 1;
    d.nsponsor = 1; d.sponsor[0].hash = 123; strcpy(d.sponsor[0].name, "ROTATION");
    d.sponsor[0].race[0] = d.sponsor[0].race[1] = 1;
    d.sponsor[0].race[2] = 2; d.sponsor[0].race[3] = 3;
    d.nstock_paint = 1; d.stock_paint[0].car = cd_hash("TRUCK"); d.stock_paint[0].type = 8;
    cr_new(&s, &d, "ROAD");
    cr_new(&t, &d, "ROAD");
    CHECK(s.races_ready && state_eq(&s, &t));
    for (int k = 0; k < 5; k++) CHECK(offered_range(&s, &d, 3 * k, 3) == cap[k]);
    CHECK(offered_range(&s, &d, 15, 5) == 0 && offered_range(&s, &d, 20, 15) == 0);
    CHECK(offered_range(&s, &d, 35, 3) == 1 && cr_available(&s, &d, 35)); /* table order */
    CHECK(!cr_available(&s, &d, 38) && !cr_available(&s, &d, 40));
    int withheld = 0;
    for (int i = 0; i < 15; i++) withheld += cr_eligible(&s, &d, i) && !cr_available(&s, &d, i);
    CHECK(withheld == 9);
    before = s;
    cr_refresh(&s, &d);
    CHECK(state_eq(&s, &before)); /* querying/refreshing never rotates unfinished races */
    int first = -1;
    for (int i = 0; i < 15 && first < 0; i++) if (cr_available(&s, &d, i)) first = i;
    CHECK(first >= 0);
    if (first < 0) return;
    CrResult r = res(d.race[first].name_hash, 2, 0, 0);
    CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL));
    CHECK(s.nactive == before.nactive && s.race_seed == before.race_seed &&
          !memcmp(s.active_race, before.active_race, sizeof s.active_race));
    r.place = 1; r.aborted = 1;
    CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL));
    CHECK(!memcmp(s.active_race, before.active_race, sizeof s.active_race));
    r.aborted = 0;
    CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL) && !cr_available(&s, &d, first));
    for (int i = 0; i < before.nactive; i++) {
        int at = cd_find(&d, before.active_race[i]);
        CHECK(at == first || cr_available(&s, &d, at));
    }
    CHECK(offered_range(&s, &d, 3 * (first / 3), 3) + (first / 3 == 0) == cap[first / 3]); /* hidden counts in its discipline */
    CHECK(cr_sponsor_choose(&s, &d, 0));
    CHECK(offered_range(&s, &d, 20, 3) == 2 && offered_range(&s, &d, 23, 3) == 1 &&
          offered_range(&s, &d, 26, 3) == 1 && offered_range(&s, &d, 29, 6) == 0);
    /* The fourth contract selector also contributes; every sponsor discipline can be requested. */
    for (int k = 0; k < 5; k++) {
        memset(d.sponsor[0].race, 0, sizeof d.sponsor[0].race);
        d.sponsor[0].race[3] = (uint8_t[]){1, 3, 2, 4, 5}[k];
        cr_new(&t, &d, "ROAD"); CHECK(cr_sponsor_choose(&t, &d, 0));
        CHECK(offered_range(&t, &d, 20 + 3 * k, 3) == 1 && offered_range(&t, &d, 20, 15) == 1);
    }
    d.sponsor[0].race[0] = d.sponsor[0].race[1] = 1;
    d.sponsor[0].race[2] = 2; d.sponsor[0].race[3] = 3;
    /* Buying an SUV replenishes its own quota without replacing road events. */
    static const char *const installed[] = {"ROAD", "TRUCK"};
    before = s;
    CHECK(cr_lot_buy(&s, &d, installed, 2, "TRUCK", NULL) == CR_LOT_OK);
    CHECK(offered_range(&s, &d, 15, 5) == 2);
    for (int i = 0; i < before.nactive; i++) CHECK(cr_available(&s, &d, cd_find(&d, before.active_race[i])));
    s.active = 0; strcpy(s.car, "ROAD"); cr_refresh(&s, &d);
    CHECK(offered_range(&s, &d, 15, 5) == 0);
    CHECK(s.nactive == before.nactive && !memcmp(s.active_race, before.active_race, sizeof s.active_race));
    /* Full save round trip preserves order and the next random replacement. */
    size_t n = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(n && cr_parse(&t, bytes, n) == ST_OK && state_eq(&s, &t));
    int hidden = 35;
    r = res(d.race[hidden].name_hash, 1, 0, 0);
    CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL) && cr_apply(&t, &d, &r, NULL, NULL, NULL));
    CHECK(state_eq(&s, &t) && cr_available(&s, &d, 36) && offered_range(&s, &d, 35, 3) == 1);
    size_t m = cr_serialize(&t, other, sizeof other);
    CHECK(m && cr_parse(&before, other, m) == ST_OK && state_eq(&t, &before));
    /* Optional means absent, not a truncated new record. Load old saves through the data-aware path. */
    StContainerView view;
    CHECK(st_container_parse(bytes, n, &view) == ST_OK);
    size_t pos = 0;
    while (pos + 8 <= view.size_b && view.b[pos] != 17) {
        uint32_t len = view.b[pos + 4] | (uint32_t)view.b[pos + 5] << 8 |
                       (uint32_t)view.b[pos + 6] << 16 | (uint32_t)view.b[pos + 7] << 24;
        pos += 8u + len;
    }
    CHECK(pos + 8 < view.size_b);
    n = st_container_build(other, sizeof other, view.a, view.size_a, view.b, (uint32_t)pos);
    CHECK(n && cr_parse(&t, other, n) == ST_OK && !t.races_ready && !t.nactive);
    char root[] = "build/scratch/active_test_XXXXXX", profile[128];
    CHECK(mkdtemp(root) != NULL);
    snprintf(profile, sizeof profile, "%s/ROTATION", root); CHECK(mkdir(profile, 0700) == 0);
    CHECK(cr_save_file(root, "ROTATION", &t) == ST_OK);
    CHECK(cr_load_sync(root, "ROTATION", &t, &d) == ST_OK && t.races_ready && t.nactive > 0);
    CHECK(offered_range(&t, &d, 35, 3) == 1);
    /* Duplicate records, duplicate hashes, and an oversized count fail without changing the destination. */
    memcpy(block, view.b, view.size_b); memcpy(block + view.size_b, view.b + pos, view.size_b - pos);
    n = st_container_build(other, sizeof other, view.a, view.size_a, block, (uint32_t)(2 * view.size_b - pos));
    before = t;
    CHECK(n && cr_parse(&t, other, n) == ST_E_CORRUPT && state_eq(&t, &before));
    memcpy(block, view.b, view.size_b); block[pos + 12] = CR_ACTIVE_MAX + 1;
    n = st_container_build(other, sizeof other, view.a, view.size_a, block, view.size_b);
    CHECK(n && cr_parse(&t, other, n) == ST_E_CORRUPT && state_eq(&t, &before));
    memcpy(block, view.b, view.size_b); memcpy(block + pos + 20, block + pos + 16, 4);
    n = st_container_build(other, sizeof other, view.a, view.size_a, block, view.size_b);
    CHECK(n && cr_parse(&t, other, n) == ST_E_CORRUPT && state_eq(&t, &before));
    /* A finite list must replenish through every prerequisite and leave a playable next stage. */
    for (int guard = 0; guard < 100 && s.stage == 1; guard++) {
        int next = -1;
        for (int i = 0; i < d.nrace && next < 0; i++) if (cr_available(&s, &d, i)) next = i;
        CHECK(next >= 0);
        if (next < 0) break;
        CHECK(offered_range(&s, &d, 35, 3) <= 1);
        if (next == 40) CHECK(s.nactive == 1);
        r = res(d.race[next].name_hash, 1, 0, 0);
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL));
    }
    CHECK(s.stage == 2 && s.nactive == 1 && cr_available(&s, &d, 41));
    r = res(d.race[41].name_hash, 1, 0, 0);
    CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL) && cr_stage_complete(&s, &d) && !s.nactive);
    /* Zero forbids additions; -1 consumes the remaining pool, bounded by the list capacity. */
    memset(d.stage[0].active_limit, 0, sizeof d.stage[0].active_limit); d.stage[0].hidden_limit = 0;
    cr_new(&s, &d, "ROAD"); CHECK(s.nactive == 0);
    d.stage[0].active_limit[0] = -1; d.stage[0].hidden_limit = -1;
    cr_refresh(&s, &d);
    CHECK(offered_range(&s, &d, 0, 3) == 3 && offered_range(&s, &d, 35, 3) == 3);
    /* Different saved seeds select different subsets; repeated runs use no wall clock or global random state. */
    d.stage[0].active_limit[0] = 1; d.stage[0].hidden_limit = 0;
    uint32_t selected = 0; int varied = 0;
    for (uint32_t seed = 0; seed < 16; seed++) {
        cr_new(&s, &d, "ROAD"); s.nactive = 0; s.race_seed = seed; cr_refresh(&s, &d);
        CHECK(s.nactive == 1);
        if (!seed) selected = s.active_race[0]; else varied |= selected != s.active_race[0];
    }
    CHECK(varied);
    /* Even an unlimited pool larger than the array must drain without starving its URL gate. */
    memset(&d, 0, sizeof d);
    for (int i = 0; i < 81; i++)
        mk_in(&d, i, "CAPACITY", 0xA000u + i, CD_UNLOCK_STAGE, CD_CAT_WORLD, 1, 0, 0, 0);
    d.nrace = 81; d.nstage = 1; d.stage[0].index = 1; d.stage[0].active_limit[0] = -1;
    d.stage[0].final_race = d.race[80].name_hash;
    d.race[80].category = CD_CAT_URL; d.race[80].unlock_mode = CD_UNLOCK_URL; d.race[80].unlock_arg = 80u << 16;
    cr_new(&s, &d, "ROAD"); CHECK(s.nactive == CR_ACTIVE_MAX);
    for (int step = 0; step < 81; step++) {
        CHECK(s.nactive > 0 && s.nactive <= CR_ACTIVE_MAX);
        int next = cd_find(&d, s.active_race[0]);
        CHECK(next >= 0 && cr_available(&s, &d, next));
        r = res(s.active_race[0], 1, 0, 0);
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, NULL));
    }
    CHECK(cr_stage_complete(&s, &d) && !s.nactive);
}

/* ---- career status: covers, star rating, req_dvd gate, progress (docs/parity/CAREER-STATUS.md) ---- */

/* Keep enough distinct non-SUV world events in each stage for its final cover. */
#define CV_PER_STAGE 35
/* The i-th world race, addressed by the hash career_data.c would give its name: race lookups go through
 * cd_hash(name), so a made-up hash would leave cr_apply() and the win counters unable to find it. */
static uint32_t cv_hash(int i)
{
    char name[32];
    snprintf(name, sizeof name, "S%d_W%02d", 1 + i / CV_PER_STAGE, i % CV_PER_STAGE);
    return cd_hash(name);   /* the same hash career_data.c gives the race it is named after */
}
static void build_cover_data(CareerData *d)
{
    int i;
    char name[32];
    memset(d, 0, sizeof *d);
    for (i = 0; i < 5 * CV_PER_STAGE; i++) {
        snprintf(name, sizeof name, "S%d_W%02d", 1 + i / CV_PER_STAGE, i % CV_PER_STAGE);
        mk_in(d, i, name, cv_hash(i), CD_UNLOCK_STAGE, CD_CAT_WORLD, 1 + i / CV_PER_STAGE, 0, 100, 5);
    }
    d->nrace = 5 * CV_PER_STAGE;
    d->stage[0].index = 0; d->stage[0].req_total = 1; d->stage[0].req_dvd = 0;
    d->stage[1].index = 1; d->stage[1].req_total = 2; d->stage[1].req_dvd = 0;
    d->stage[2].index = 2; d->stage[2].req_total = 2; d->stage[2].req_dvd = 1;
    d->stage[3].index = 3; d->stage[3].req_total = 2; d->stage[3].req_dvd = 2;
    d->stage[4].index = 4; d->stage[4].req_total = 2; d->stage[4].req_dvd = 3;
    d->stage[5].index = 5; d->stage[5].req_total = 2; d->stage[5].req_dvd = 4;
    d->nstage = 6;
    for (i = 0; i < CR_MAG_COVERS; i++) {
        const CrCover *cover = cr_cover_magazine(i);
        d->magazine[i] = (CdMagazine){ .stage = cover->stage, .wins = cover->n };
    }
    for (i = 0; i < d->nstage; i++) d->stage[i].photo_multiplier = 100;
    for (i = 2; i < d->nstage; i++) d->stage[i].final_race = cv_hash((i - 1) * CV_PER_STAGE + 1);
    for (i = 0; i < CR_MAG_COVERS; i++) d->magazine[i].photo_cash = 500;
    for (i = 0; i < CR_DVD_COVERS; i++) d->dvd_cash[i] = 500;
    d->paint[0] = (CdPaint){.key = 3, .group = CD_PAINT_METAL, .level = 2};
    d->paint[1] = (CdPaint){.key = 4, .group = CD_PAINT_RIM, .level = 2};
    d->paint[2] = (CdPaint){.key = 5, .group = CD_PAINT_CALIPER, .level = 2};
    d->npaint = 3;
    d->visual_points[38][1] = 519;
    d->visual_points[77][1] = 520;
    d->visual_points[79][1] = 520;
    d->visual_part[0] = (CdVisualPart){.key = cd_hash("240SX_STYLE01_HOOD"), .level = 1};
    d->nvisual_part = 1;
    d->visual_points[11][0] = 500;
    d->nmagazine = CR_MAG_COVERS;
    d->dvd_required = (1u << CR_DVD_COVERS) - 1;
    memcpy(d->dvd_stage, (uint8_t[]){2, 3, 3, 4, 4, 4, 5, 5, 5, 5}, CR_DVD_COVERS);

}
/* Wins are planted as records; races are laid out CV_PER_STAGE per stage (race i is stage i/CV_PER_STAGE + 1),
 * so a stage's races are a contiguous slice and a stage can never show more wins than it has races - exactly
 * as in the retail tables. plant_stage(s, st, n) wins the first n races of stage st and keeps whatever records
 * are already planted, so a career can sweep stage 1 and then race in stage 2 the way the real tables allow. */
static int take_cover(CareerState *s, const CareerData *cd, CrAwardKind kind, int index)
{
    CrAwardFlow flow = {.award = {kind, index}, .page = CR_AWARD_CONFIRM};
    if (!cr_award_confirm(&flow, s, cd, 0)) return 0;
    if (flow.page == CR_AWARD_PREVIEW && !cr_award_confirm(&flow, s, cd, 0)) return 0;
    return flow.page == CR_AWARD_REWARD;
}

static int plant_stage(CareerState *s, int stage, int n)
{
    int i, from = (stage - 1) * CV_PER_STAGE;
    for (i = 0; i < n; i++) {
        s->rec[from + i].hash = cv_hash(from + i);
        s->rec[from + i].best_place = 1;
        s->rec[from + i].flags = CR_REC_WON;
    }
    if (from + n > s->nrec) s->nrec = from + n;
    return s->nrec;
}
static void test_covers(void)
{
    static CareerData d;
    static CareerState s, t;
    static uint8_t buf[16384];
    size_t n;
    int i;
    build_cover_data(&d);

    /* the hardcoded magazine table matches the award rows (tools/career_status_probe.py prints the same) */
    CHECK(CR_MAG_COVERS == 20 && CR_DVD_COVERS == 10);
    CHECK(cr_cover_magazine(0)->stage == 2 && cr_cover_magazine(0)->n == 4);
    CHECK(cr_cover_magazine(1)->stage == 2 && cr_cover_magazine(1)->n == 8);
    CHECK(cr_cover_magazine(2)->stage == 3 && cr_cover_magazine(2)->n == 2);
    CHECK(cr_cover_magazine(5)->stage == 3 && cr_cover_magazine(5)->n == 18);
    CHECK(cr_cover_magazine(11)->stage == 4 && cr_cover_magazine(11)->n == 27);
    CHECK(cr_cover_magazine(19)->stage == 5 && cr_cover_magazine(19)->n == 34);
    CHECK(cr_cover_magazine(-1) == NULL && cr_cover_magazine(CR_MAG_COVERS) == NULL);
    /* rows are in career order: stage rising, then the win condition rising */
    for (i = 1; i < CR_MAG_COVERS; i++) {
        const CrCover *a = cr_cover_magazine(i - 1), *b = cr_cover_magazine(i);
        CHECK(a->stage < b->stage || (a->stage == b->stage && a->n < b->n));
    }
    CHECK(cr_mag_index(2, 4) == 0 && cr_mag_index(3, 18) == 5 && cr_mag_index(5, 34) == 19);
    CHECK(cr_mag_index(2, 5) == -1 && cr_mag_index(1, 4) == -1 && cr_mag_index(0, 0) == -1);
    /* the ten DVD rows are star levels 1..10, one each */
    CHECK(cr_cover_dvd_stars(0) == 1 && cr_cover_dvd_stars(4) == 5 && cr_cover_dvd_stars(9) == 10);
    CHECK(cr_cover_dvd_stars(-1) == 0 && cr_cover_dvd_stars(10) == 0);

    memset(&s, 0, sizeof s);
    CHECK(cr_star_rating(&s, &d) == 0);
    s.nowned = 1;
    strcpy(s.owned[0], "240SX");
    memset(s.perf, 0xff, sizeof s.perf);
    CHECK(cr_star_rating(&s, &d) == 0);
    s.active = 4;
    CHECK(cr_star_rating(&s, &d) == 0);
    s.active = 0;
    s.started = 1;
    s.stage = 2;
    s.config[0].car.hood_style = 1;
    d.visual_points[11][0] = 499;
    CHECK(cr_star_rating(&s, &d) == 0 && cr_covers_sync(&s, &d) == 0 && s.bank == 0);
    d.visual_points[11][0] = 500;
    CHECK(cr_covers_sync(&s, &d) == 0 && s.bank == 0);
    CHECK(take_cover(&s, &d, CR_AWARD_DVD, 0) && s.bank == 600);
    CHECK(cr_covers_sync(&s, &d) == 1 && s.bank == 600);
    d.visual_points[11][0] = 5000;
    CHECK(cr_star_rating(&s, &d) == CR_STARS_MAX);
    const uint32_t dvd_masks[] = {1, 7, 63, 1023};
    for (int stage = 2; stage <= 5; stage++) {
        s.stage = (uint8_t)stage;
        for (int i = 0; i < CR_DVD_COVERS; i++)
            if (d.dvd_stage[i] == stage && !cr_dvd_won(&s, i)) CHECK(take_cover(&s, &d, CR_AWARD_DVD, i));
        CHECK(s.dvd_mask == dvd_masks[stage - 2]);
    }
    d.visual_points[11][0] = 500;

    memset(&s, 0, sizeof s);
    s.started = 1; s.stage = 1; s.nowned = 1;
    CHECK(cr_covers_sync(&s, &d) == 0);
    plant_stage(&s, 1, 10);
    s.stage = 2;
    CHECK(cr_covers_sync(&s, &d) == 0);
    s.paint[0][0] = 3;
    CHECK(cr_covers_sync(&s, &d) == 0 && s.bank == 0);
    CHECK(take_cover(&s, &d, CR_AWARD_DVD, 0) && s.bank == 603);
    plant_stage(&s, 2, 4);
    d.race[CV_PER_STAGE].suv = 1;
    CHECK(cr_covers_sync(&s, &d) == 1 && !cr_mag_won(&s, 0));
    d.race[CV_PER_STAGE].suv = 0;
    CHECK(cr_covers_sync(&s, &d) == 1 && !cr_mag_won(&s, 0) && s.bank == 603);
    CHECK(take_cover(&s, &d, CR_AWARD_MAGAZINE, 0) && s.bank == 1206);
    CHECK(cr_covers_sync(&s, &d) == 2 && s.bank == 1206);
    plant_stage(&s, 2, 8);
    plant_stage(&s, 3, 18);
    CHECK(take_cover(&s, &d, CR_AWARD_MAGAZINE, 1));
    s.stage = 2;
    CHECK(!take_cover(&s, &d, CR_AWARD_MAGAZINE, 2));
    s.stage = 3;
    for (int i = 2; i < 6; i++) CHECK(take_cover(&s, &d, CR_AWARD_MAGAZINE, i));
    plant_stage(&s, 4, 27);
    plant_stage(&s, 5, 33);
    s.stage = 5;
    for (int i = 6; i < 19; i++) CHECK(take_cover(&s, &d, CR_AWARD_MAGAZINE, i));
    CHECK(cr_mag_count(&s) == 19 && !cr_mag_won(&s, 19));
    plant_stage(&s, 5, 34);
    CHECK(take_cover(&s, &d, CR_AWARD_MAGAZINE, 19));
    CHECK(s.mag_mask == (1u << CR_MAG_COVERS) - 1u);

    {
        CareerState shop_state;
        cr_new(&shop_state, &d, "240SX");
        shop_state.stage = 2;
        d.nshop = 1;
        d.shop[0].type = CD_SHOP_BODY;
        CHECK(cr_covers_sync(&shop_state, &d) == 0);
        GarageConfig config = { .car.hood_style = 1 };
        CHECK(cr_body_cost(&shop_state, &d, &config) == CR_PERF_E_LOCKED);
        d.nulk = 1;
        d.ulk[0] = (CdUnlock){.id = 11, .l = {{.type = CD_ULK_START, .b = 120}}};
        shop_state.bank = 120;
        CHECK(cr_shop_install(&shop_state, &d, 0, &config) == ST_OK && shop_state.bank == 0);
        CHECK(!cr_dvd_won(&shop_state, 0));
        CHECK(take_cover(&shop_state, &d, CR_AWARD_DVD, 0));
        config.car.hood_style = 0;
        CHECK(cr_shop_install(&shop_state, &d, 0, &config) == ST_OK);
        CHECK(shop_state.stars == 0 && cr_dvd_won(&shop_state, 0));
    }

    /* the pool cap is the cumulative req_dvd, matching the award rows' star levels */
    CHECK(cr_dvd_cap_stage(&d, 0) == 0 && cr_dvd_cap_stage(&d, 1) == 0);
    CHECK(cr_dvd_cap_stage(&d, 2) == 1 && cr_dvd_cap_stage(&d, 3) == 3);
    CHECK(cr_dvd_cap_stage(&d, 4) == 6 && cr_dvd_cap_stage(&d, 5) == 10);
    CHECK(cr_dvd_cap_stage(&d, 9) == 0);
    CHECK(cr_dvd_covers_met(&s, &d, 2) == 1 && cr_dvd_covers_met(&s, &d, 3) == 0);
    s.stage = 3;
    for (int i = 0; i < 3; i++) s.paint[0][i] = 3 + i;
    CHECK(cr_star_rating(&s, &d) == 3);
    CHECK(!cr_dvd_covers_met(&s, &d, 3));
    CHECK(take_cover(&s, &d, CR_AWARD_DVD, 1));
    CHECK(take_cover(&s, &d, CR_AWARD_DVD, 2));
    CHECK(cr_dvd_covers_met(&s, &d, 3) && !cr_dvd_won(&s, 3));
    memset(s.paint, 0, sizeof s.paint);
    cr_covers_sync(&s, &d);
    CHECK(s.stars == 0 && s.dvd_mask == 7 && cr_dvd_covers_met(&s, &d, 3));
    CHECK(cr_dvd_covers_met(NULL, &d, 2) && cr_dvd_covers_met(&s, NULL, 2));

    /* and through cr_apply: the star level, not just the win count, releases the stage */
    {
        CrResult r; CrOutcome o;
        memset(&s, 0, sizeof s);
        s.started = 1; s.stage = 2; s.nowned = 1; s.active = 0;
        strcpy(s.owned[0], "240SX"); strcpy(s.car, "240SX");
        s.paint[0][0] = 3;
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(CV_PER_STAGE); r.place = 1;   /* a stage-2 race */
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 2);
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(CV_PER_STAGE + 1); r.place = 1;
        /* the last race is won, and stage 2's req_dvd of 1 is covered by a 1-star car: the stage releases. */
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 2);
        CHECK(take_cover(&s, &d, CR_AWARD_DVD, 0) && s.stage == 3);
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(2 * CV_PER_STAGE); r.place = 1;
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 3);   /* stage 3: not its last race */
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(2 * CV_PER_STAGE + 1); r.place = 1;
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 3);   /* last race won, still 1 star */
        s.paint[0][0] = 3; s.paint[0][1] = 4; s.paint[0][2] = 5;
        CHECK(cr_star_rating(&s, &d) == 3);                                  /* now the car carries stage 3 */
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(2 * CV_PER_STAGE); r.place = 1;   /* re-run a won race: an attempt */
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 3);
        CHECK(take_cover(&s, &d, CR_AWARD_DVD, 1) && s.stage == 3);
        CHECK(take_cover(&s, &d, CR_AWARD_DVD, 2) && s.stage == 4);
    }

    /* progress rows */
    memset(&s, 0, sizeof s);
    s.stage = 3; s.nowned = 1; s.active = 0; strcpy(s.owned[0], "240SX");
    plant_stage(&s, 1, 8);                                       /* stage 1 swept: 8 wins against req_total 2 */
    CHECK(cr_region_percent(&s, &d, 1) == 400);                  /* 8 of req_total 2; retail's own sample reads 120.00% */
    CHECK(cr_region_percent(&s, &d, 3) == 0);
    CHECK(cr_region_percent(&s, &d, 0) == 100);                  /* the intro has no region row */
    CHECK(cr_region_percent(&s, &d, 9) == 100);
    CHECK(cr_region_percent(&s, NULL, 1) == 100);
    CHECK(cr_wins_in(&s, &d, 1, CD_CAT_WORLD) == 8 && cr_wins_in(&s, &d, 1, CD_CAT_URL) == 0);
    CHECK(cr_wins_in(&s, NULL, 1, CD_CAT_WORLD) == 0);
    s.entered = 20; s.won = 5;
    CHECK(cr_win_percent(&s) == 25 && cr_win_percent(NULL) == 0);
    s.entered = 0; s.won = 0;
    CHECK(cr_win_percent(&s) == 0);

    /* TLV 11 round-trip, and the old-save migration through the file layer */
    s.started = 1; s.stage = 3; s.covers_migrate = 1; plant_stage(&s, 1, 8); plant_stage(&s, 2, 4);
    s.entered = 20; s.won = 12; s.bank = 5000;
    s.paint[0][0] = 3; s.paint[0][1] = 4; s.paint[0][2] = 5;
    cr_covers_sync(&s, &d);
    CHECK(s.mag_mask != 0 && s.dvd_mask != 0 && s.stars == 3);
    n = cr_serialize(&s, buf, sizeof buf);
    CHECK(n != 0);
    memset(&t, 0xAA, sizeof t);
    CHECK(cr_parse(&t, buf, n) == ST_OK);
    CHECK(t.mag_mask == s.mag_mask && t.dvd_mask == s.dvd_mask && t.stars == s.stars);
    CHECK(state_eq(&s, &t));
    StContainerView old_view;
    CHECK(st_container_parse(buf, n, &old_view) == ST_OK);
    uint8_t old_header[8], old_save[16384];
    memcpy(old_header, old_view.a, sizeof old_header);
    old_header[4] = 7;
    size_t old_len = st_container_build(old_save, sizeof old_save, old_header, sizeof old_header,
                                        old_view.b, old_view.size_b);
    CHECK(cr_parse(&t, old_save, old_len) == ST_OK && t.covers_migrate);
    CHECK(t.mag_mask == 0 && t.dvd_mask == 0);
    CHECK(cr_covers_sync(&t, &d) == cr_mag_count(&s) + cr_dvd_count(&s));
    CHECK(state_eq(&s, &t));
    /* A save from before schema 7 stores no TLV 11. Rewriting the container with that block dropped and the
     * schema stamped back to 5 must still load, and cr_load_sync() must hand back the covers the records
     * already earned - that is the old-save migration. */
    {
        char root[96], path[192];
        static const char *base = "build/scratch/career_test_cv_XXXXXX";
        char tpl[80];
        CHECK(mkdtemp(strcpy(tpl, base)) != NULL);
        snprintf(root, sizeof root, "%s", tpl);
        CHECK(mkdir(strcat(strcpy(path, root), "/SAVE"), 0700) == 0);
        CHECK(cr_save_file(root, "SAVE", &s) == ST_OK);
        /* rewrite the file as a schema-5 save: TLV 11 removed */
        {
            uint8_t raw[16384];
            size_t got;
            StContainerView v;
            static uint8_t block[16384], hdr[8];
            size_t pos = 0, nb = 0;
            FILE *f;
            int found = 0;
            snprintf(path, sizeof path, "%s/SAVE/%s", root, CR_FILE_NAME);
            f = fopen(path, "rb");
            CHECK(f != NULL);
            got = f ? fread(raw, 1, sizeof raw, f) : 0;
            if (f) fclose(f);
            CHECK(st_container_parse(raw, got, &v) == ST_OK);
            memcpy(hdr, v.a, 8);
            while (pos < v.size_b) {
                unsigned tag = (unsigned)v.b[pos] | ((unsigned)v.b[pos + 1] << 8);
                uint32_t l = (uint32_t)v.b[pos + 4] | ((uint32_t)v.b[pos + 5] << 8) |
                             ((uint32_t)v.b[pos + 6] << 16) | ((uint32_t)v.b[pos + 7] << 24);
                if (tag == 11) { found = 1; pos += 8 + l; continue; }   /* drop the cover block */
                memcpy(block + nb, v.b + pos, 8u + l); nb += 8u + l;
                pos += 8 + l;
            }
            CHECK(found == 1);                       /* schema 8 always writes TLV 11 */
            CHECK(nb + 8 <= sizeof raw);
            hdr[4] = 5; hdr[5] = hdr[6] = hdr[7] = 0;   /* stamp schema 5 */
            n = st_container_build(raw, sizeof raw, hdr, 8, block, (uint32_t)nb);
            CHECK(n != 0);
            f = fopen(path, "wb");
            CHECK(f && fwrite(raw, 1, n, f) == n);
            if (f) fclose(f);
        }
        memset(&t, 0, sizeof t);
        CHECK(cr_load_file(root, "SAVE", &t) == ST_OK);
        CHECK(t.mag_mask == 0 && t.dvd_mask == 0 && t.stars == 0);   /* nothing stored to read back */
        memset(&t, 0, sizeof t);
        CHECK(cr_load_sync(root, "SAVE", &t, &d) == ST_OK);
        CHECK(t.mag_mask == s.mag_mask && t.dvd_mask == s.dvd_mask && t.stars == s.stars);
        /* the plain load plus an explicit sync reaches the same state as the schema-8 save */
        memset(&t, 0, sizeof t);
        CHECK(cr_load_file(root, "SAVE", &t) == ST_OK && cr_covers_sync(&t, &d) > 0);
        CHECK(state_eq(&s, &t));
        CHECK(cr_load_sync(root, "SAVE", &t, NULL) == ST_OK);   /* no tables: the stored snapshot stands */
        remove(path);
        snprintf(path, sizeof path, "%s/SAVE", root); rmdir(path);
        rmdir(root);
    }
}

static void test_sponsors(void)
{
    static CareerData data;
    CareerState state, loaded;
    uint8_t bytes[16384];
    CrOutcome out;
    memset(&data, 0, sizeof data);
    data.nstage = 2; data.stage[0].index = 2; data.stage[0].nsponsors = 2;
    data.stage[0].sponsor[0] = 1001; data.stage[0].sponsor[1] = 1002;
    data.stage[0].final_race = 2003; data.stage[0].req_total = 4; data.stage[0].req_sponsor = 3; data.stage[0].req_url = 1;
    data.stage[1].index = 3; data.stage[1].req_total = 20;
    data.nsponsor = 3;
    for (int i = 0; i < 3; i++) {
        strcpy(data.sponsor[i].name, "CONTRACT"); data.sponsor[i].hash = 1001+i;
        data.sponsor[i].signing = 1275; data.sponsor[i].race_purse = 900;
        memset(data.sponsor[i].race, 1, 3);
    }
    data.sponsor[1].reputation = 75;
    data.nrace = 5;
    for (int i = 0; i < 5; i++) {
        data.race[i].name_hash = 2001+i; data.race[i].stage = 2;
        data.race[i].category = i == 4 ? CD_CAT_URL : CD_CAT_SPONSOR;
        data.race[i].unlock_mode = i == 0 ? CD_UNLOCK_SPONSOR : CD_UNLOCK_STAGE;
        data.race[i].purse = 1000;
    }
    cr_new(&state, &data, "CAR"); state.stage = 2;
    CHECK(cr_sponsor_pending(&state, &data));
    CHECK(!cr_sponsor_eligible(&state, &data, 1));
    CHECK(!cr_sponsor_choose(&state, &data, -1));
    CHECK(!cr_sponsor_choose(&state, &data, 2));
    CHECK(!cr_sponsor_choose(&state, &data, 1));
    CHECK(state.bank == 0 && !state.sponsor[2]);
    CHECK(!cr_available(&state, &data, 0) && !cr_available(&state, &data, 1));
    state.rep = 150; state.won = 2; state.entered = 9;   /* per win: lost races do not count (0x513430) */
    CHECK(cr_sponsor_eligible(&state, &data, 1));
    CHECK(cr_sponsor_choose(&state, &data, 0));
    CHECK(state.bank == 1275 && cr_sponsor_current(&state, &data) == 0);
    CHECK(!cr_sponsor_choose(&state, &data, 1) && state.bank == 1275);
    CHECK(!cr_sponsor_pending(&state, &data));
    CHECK(cr_eligible(&state, &data, 0) && cr_eligible(&state, &data, 1));
    int active_sponsor = 0;
    for (int i = 0; i < 4; i++) active_sponsor += cr_available(&state, &data, i);
    CHECK(active_sponsor == 3); /* three randomly chosen circuit events */
    size_t length = cr_serialize(&state, bytes, sizeof bytes);
    CHECK(length && cr_parse(&loaded, bytes, length) == ST_OK);
    CHECK(loaded.sponsor[2] == 1001 && loaded.bank == 1275);
    CHECK(!cr_sponsor_choose(&loaded, &data, 0));
    CrResult result = {.race_hash = 2005, .place = 2, .ncars = 4, .seconds = 20};
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out));
    CHECK(!out.reward.cash && state.bank == 1275);
    result.place = 1; result.failed = 1;
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out) && !out.reward.cash);
    result.failed = 0; result.aborted = 1;
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out) && !out.reward.cash);
    result.aborted = 0;
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out));
    CHECK(out.reward.cash == 1000 && state.bank == 2275);
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out) && !out.reward.cash);
    for (int i = 0; i < 3; i++) {
        result.race_hash = 2001+i;
        CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out));
        CHECK(out.reward.cash == 900);
    }
    CHECK(state.stage == 3 && out.stage_after == 3 && state.bank == 4975);
    CHECK(state.sponsor[2] == 1001 && cr_sponsor_current(&state, &data) == -1);
    /* Previous schema has no selection and must offer a contract without phantom credit. */
    StContainerView view;
    CHECK(st_container_parse(bytes, length, &view) == ST_OK);
    uint8_t header[8], oldbody[16384]; memcpy(header, view.a, 8); header[4] = 5;
    size_t oldsize = 0;
    for (size_t pos = 0; pos < view.size_b;) {
        unsigned tag = view.b[pos] | (unsigned)view.b[pos + 1] << 8;
        uint32_t len = view.b[pos + 4] | (uint32_t)view.b[pos + 5] << 8 |
                       (uint32_t)view.b[pos + 6] << 16 | (uint32_t)view.b[pos + 7] << 24;
        if (tag != 9 && tag != 11 && tag != 17) { memcpy(oldbody + oldsize, view.b + pos, 8u + len); oldsize += 8u + len; }
        pos += 8u + len;
    }
    size_t oldlength = st_container_build(bytes, sizeof bytes, header, 8, oldbody, (uint32_t)oldsize);
    CHECK(oldlength && cr_parse(&loaded, bytes, oldlength) == ST_OK);
    CHECK(!loaded.sponsor[2] && loaded.bank == 1275 && cr_sponsor_pending(&loaded, &data));
}

/* ---- vinyl shop (Task AP, docs/parity/VINYLS.md) ---- */
static void test_vinyl(void)
{
    static CareerData vd;
    static CareerState s, t;
    static uint8_t buf[16384];
    uint32_t c3[CR_VINYL_COLORS];
    int32_t paid;
    /* regression guard: TLV 10 must fit the serialize buffer at maximum occupancy */
    {
        CareerState big; uint8_t bigbuf[24576];
        memset(&big, 0, sizeof big); big.started = 1; big.nowned = CR_MAX_OWNED;
        for (int i = 0; i < CR_MAX_OWNED; i++) {
            sprintf(big.owned[i], "CAR_%d", i);
            big.vinyl[i][3].design = 0x1234u;
        }
        CHECK(cr_serialize(&big, bigbuf, sizeof bigbuf) > 0);
    }
    /* no-vinyl states serialize byte-identically to a fresh (pre-vinyl) writer: TLV 10 stays absent */
    {
        CareerState a, b; uint8_t ba[8192], bb[8192];
        memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        a.started = b.started = 1; a.stage = b.stage = 1; a.nowned = b.nowned = 1;
        strcpy(a.owned[0], "CAR"); strcpy(b.owned[0], "CAR"); strcpy(a.car, "CAR"); strcpy(b.car, "CAR");
        b.vinyl[2][1].design = 0;   /* still all-empty: must not emit TLV 10 */
        size_t la = cr_serialize(&a, ba, sizeof ba), lb = cr_serialize(&b, bb, sizeof bb);
        CHECK(la > 0 && la == lb && !memcmp(ba, bb, la));
        a.vinyl[0][0].design = 7;   /* now TLV 10 appears and the blob grows */
        la = cr_serialize(&a, ba, sizeof ba);
        CHECK(la > lb && cr_parse(&b, ba, la) == ST_OK && b.vinyl[0][0].design == 7);
    }
    {
        CareerState big; uint8_t bigbuf[24576];
        memset(&big, 0, sizeof big); big.started = 1; big.nowned = CR_MAX_OWNED;
        for (int i = 0; i < CR_MAX_OWNED; i++) sprintf(big.owned[i], "CAR_%d", i);
        CHECK(cr_serialize(&big, bigbuf, sizeof bigbuf) > 0);
    }
    size_t len;

    CHECK(cr_vinyl_hash("flame_005") == cr_vinyl_hash("FLAME_005"));   /* case-insensitive like cd_hash */

    /* shop data: one open paint shop, one perf shop, one closed paint shop; vinyl categories 49 (L1 start, $150) and
     * 83 (L1 never, L2 shop-gated, $400); colours: two open VINYL colours (L1/L2), one locked (L3), one gloss. */
    memset(&vd, 0, sizeof vd);
    vd.shop[0] = (CdShop){ .hash = 0x9101, .type = CD_SHOP_PAINT, .known = 1, .open_stage = 0 };
    vd.shop[1] = (CdShop){ .hash = 0x9102, .type = CD_SHOP_PERF, .known = 1, .open_stage = 0 };
    vd.shop[2] = (CdShop){ .hash = 0x9103, .type = CD_SHOP_PAINT, .known = 1, .open_stage = 5 };
    vd.nshop = 3;
    vd.ulk[0] = (CdUnlock){ .id = 76, .l = { { 0xFFFF, 25, CD_ULK_START, 1, 0 }, { 0xFFFF, 60, CD_ULK_START, 2, 0 },
                                             { 0xFFFF, 100, CD_ULK_NEVER, 3, 0 } } };
    vd.ulk[1] = (CdUnlock){ .id = 49, .l = { { 0xFFFF, 150, CD_ULK_START, 1, 0 }, { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 2, 0 },
                                             { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 3, 0 } } };
    vd.ulk[2] = (CdUnlock){ .id = 55, .l = { { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 1, 0 }, { 0xFFFF, 400, CD_ULK_SHOP, 2, 0x9103 },
                                             { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 3, 0 } } };
    vd.nulk = 3;
    vd.paint[0] = (CdPaint){ .key = 0xC010, .group = CD_PAINT_VINYL, .level = 1, .name = "VINYL_A" };
    vd.paint[1] = (CdPaint){ .key = 0xC020, .group = CD_PAINT_VINYL, .level = 2, .name = "VINYL_B" };
    vd.paint[2] = (CdPaint){ .key = 0xC030, .group = CD_PAINT_VINYL, .level = 3, .name = "VINYL_C" };
    vd.paint[3] = (CdPaint){ .key = 0xC040, .group = CD_PAINT_GLOSS, .level = 1, .name = "GLOSS_A" };
    vd.npaint = 4;
    {   /* the parts list names the designs: group, level and number of colours */
        static const struct { const char *name; uint8_t group, level, colours; } v[] = {
            { "FLAME_005", 8, 1, 3 }, { "STRIPE_002", 8, 1, 3 }, { "STRIPE_002A", 8, 1, 1 }, { "ART_F_1", 25, 2, 0 },
            { "TOP_CIRCUIT_001", 25, 2, 2 }, { "HOOD_SKYLINE_001", 25, 2, 2 }, { "UNIQUE_1_OCTO", 24, 4, 0 }, { "DEBUG_001", 28, 1, 0 } };
        for (int i = 0; i < 8; i++) {
            CdVisualPart part = { .key = cd_hash(v[i].name), .slot = 50, .level = v[i].level, .variant = v[i].group,
                                  .colours = v[i].colours, .texture_length = (uint8_t)strlen(v[i].name) };
            int at = vd.nvisual_part++;
            for (; at > 0 && vd.visual_part[at - 1].key > part.key; at--) vd.visual_part[at] = vd.visual_part[at - 1];
            vd.visual_part[at] = part;
        }
    }
    CHECK(cr_vinyl_part(&vd, "SKYLINE_STRIPE_002A", "SKYLINE") && cr_vinyl_part(&vd, "SKYLINE_STRIPE_002A", "SKYLINE")->colours == 1);
    CHECK(!cr_vinyl_part(&vd, "SKYLINE_STRIPE_002_MASK", "SKYLINE") && !cr_vinyl_part(&vd, "DEBUG_001", NULL));

    memset(&s, 0, sizeof s);
    s.started = 1; s.stage = 1; s.nowned = 1; s.active = 0;
    strcpy(s.owned[0], "SKYLINE"); strcpy(s.car, "SKYLINE"); s.bank = 1000;
    CHECK(cr_vinyl_shop_open(&s, &vd, 0) && !cr_vinyl_shop_open(&s, &vd, 1) && !cr_vinyl_shop_open(&s, &vd, 2) &&
          !cr_vinyl_shop_open(&s, &vd, 9));
    CHECK(cr_vinyl_open(&s, &vd, "FLAME_005", NULL) && !cr_vinyl_open(&s, &vd, "SKYLINE_ART_F_1", "SKYLINE") && !cr_vinyl_open(&s, &vd, "UNIQUE_1_OCTO", NULL) && !cr_vinyl_open(&s, &vd, "DEBUG_001", NULL));
    CHECK(cr_vinyl_price(&s, &vd, "FLAME_005", NULL) == 150 && cr_vinyl_price(&s, &vd, "SKYLINE_ART_F_1", "SKYLINE") == -1);

    /* validation errors first (no money moves) */
    c3[0] = 0xC010; c3[1] = 0; c3[2] = 0;
    CHECK(cr_vinyl_buy(&s, &vd, 1, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* perf shop */
    CHECK(cr_vinyl_buy(&s, &vd, 2, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* closed */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 4, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* layer */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "DEBUG_001", c3, &paid) == CR_PERF_E_ARG);                      /* not a design */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, "SKYLINE", "SKYLINE_ART_F_1", (uint32_t[CR_VINYL_COLORS]){0,0,0}, &paid) == CR_PERF_E_LOCKED);              /* tier 2 locked */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, "SKYLINE", "SKYLINE_ART_F_1", c3, &paid) == CR_PERF_E_ARG);                 /* own palette: no colours */
    c3[1] = 0xC040;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* gloss key */
    c3[1] = 0xC030;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* locked colour */
    CHECK(s.bank == 1000);

    /* funds, install, no-change, recolour, remove */
    c3[0] = 0xC010; c3[1] = 0xC020; c3[2] = 0xC010;
    paid = 0;
    s.bank = 100;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_FUNDS && s.bank == 100);
    s.bank = 1000;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_OK && paid == 150 && s.bank == 850);
    CHECK(cr_vinyl_layer(&s, 0) && cr_vinyl_layer(&s, 0)->design == cr_vinyl_hash("FLAME_005") &&
          cr_vinyl_layer(&s, 0)->colour[1] == 0xC020 && cr_vinyl_layer(&s, 1) && cr_vinyl_layer(&s, 4) == NULL);
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_OWNED && s.bank == 850);
    c3[1] = 0xC010;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_OK && paid == 0 && s.bank == 850);
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "STRIPE_002", c3, &paid) == CR_PERF_OK && paid == 150 && s.bank == 700);
    CHECK(cr_vinyl_layer(&s, 0)->design == cr_vinyl_hash("STRIPE_002"));
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, NULL, (uint32_t[CR_VINYL_COLORS]){0,0,0}, &paid) == CR_PERF_OK &&
          paid == 0 && cr_vinyl_layer(&s, 0)->design == 0);
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "", c3, &paid) == CR_PERF_E_ARG);   /* remove must not carry colours */

    /* tier 2 opens when the gate's shop opens (0x9103: open_stage 2): save round trip incl. TLV 10 */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 1, NULL, "TOP_CIRCUIT_001", (uint32_t[CR_VINYL_COLORS]){0xC010,0,0}, &paid) == CR_PERF_E_LOCKED);
    s.stage = 5;   /* shop 0x9103 opens at stage 5 */
    CHECK(cr_vinyl_open(&s, &vd, "TOP_CIRCUIT_001", NULL) && cr_vinyl_open(&s, &vd, "HOOD_SKYLINE_001", NULL));
    c3[0] = 0xC010; c3[1] = 0xC020; c3[2] = 0;
    s.bank = 1100;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 1, NULL, "TOP_CIRCUIT_001", c3, &paid) == CR_PERF_OK && paid == 400 && s.bank == 700);
    CHECK(cr_vinyl_buy(&s, &vd, 0, 3, NULL, "HOOD_SKYLINE_001", c3, &paid) == CR_PERF_OK && paid == 400 && s.bank == 300);
    {   /* a design on all four layers: takes the others off, and any other design or a removal takes it off */
        CareerState f = s; const uint32_t none[CR_VINYL_COLORS] = {0}; int layers;
        for (int i = 0; i < vd.nvisual_part; i++)
            if (vd.visual_part[i].slot == 50 && vd.visual_part[i].key == cd_hash("ART_F_1")) vd.visual_part[i].full = 1;
        f.bank = 5000;
        CHECK(cr_vinyl_full_layer(&f, &vd) == -1);
        CHECK(cr_vinyl_buy(&f, &vd, 0, 2, NULL, "ART_F_1", none, &paid) == CR_PERF_OK && paid == 400 && cr_vinyl_full_layer(&f, &vd) == 2);
        for (int i = layers = 0; i < CR_VINYL_LAYERS; i++) layers += f.vinyl[0][i].design != 0;
        CHECK(layers == 1);
        CHECK(cr_vinyl_buy(&f, &vd, 0, 0, NULL, "ART_F_1", none, &paid) == CR_PERF_E_OWNED && f.bank == 4600);
        CareerState g = f;
        CHECK(cr_vinyl_buy(&g, &vd, 0, 0, NULL, "", none, &paid) == CR_PERF_OK && !g.vinyl[0][2].design && g.bank == 4600);
        CHECK(cr_vinyl_buy(&f, &vd, 0, 0, NULL, "TOP_CIRCUIT_001", c3, &paid) == CR_PERF_OK && f.vinyl[0][0].design && !f.vinyl[0][2].design);
        for (int i = 0; i < vd.nvisual_part; i++) vd.visual_part[i].full = 0;
    }
    {   /* carbon parts against vinyls, and hood decals */
        static const CdVisualPart add[] = {
            { .key = 0xCF09, .slot = 9, .level = 1, .carbon = 1 }, { .key = 0xCF93, .slot = 51, .level = 1 } };
        for (int k = 0; k < 2; k++) {
            int at = vd.nvisual_part++;
            for (; at > 0 && vd.visual_part[at - 1].key > add[k].key; at--) vd.visual_part[at] = vd.visual_part[at - 1];
            vd.visual_part[at] = add[k];
        }
        for (int i = 0; i < vd.nvisual_part; i++)
            if (vd.visual_part[i].key == cd_hash("HOOD_SKYLINE_001")) vd.visual_part[i].variant = 20;
        CareerState f = s;   /* top layer design on layer 1, hood design on layer 3 */
        CHECK(!cr_visual_warning(&f, &vd, 9, 0) && cr_visual_warning(&f, &vd, 9, 0xCF09) == 0xb3bbb11du);
        f.extra_visual[0][97] = 5; f.decal_colour[0][0] = 6; f.extra_visual[0][105] = 7;
        CHECK(cr_visual_warning(&f, &vd, 9, 0) == 0x903854f0u && cr_visual_warning(&f, &vd, 9, 0xCF09) == 0x9796dfb4u);
        CHECK(cr_install_visual_part(&f, &vd, 9, 0xCF09) == ST_OK && f.vinyl[0][1].design && !f.vinyl[0][3].design);
        CHECK(!f.extra_visual[0][97] && !f.decal_colour[0][0] && f.extra_visual[0][105] == 7);
        CHECK(cr_vinyl_refusal(&f, &vd, "HOOD_SKYLINE_001", "SKYLINE") == 0x3706f93du && !cr_vinyl_refusal(&f, &vd, "FLAME_005", "SKYLINE"));
        f = s;
        CHECK(cr_visual_warning(&f, &vd, 93, 0xCF93) == (uint32_t)CR_WARN_CARBON_KIT);
        CHECK(cr_install_visual_part(&f, &vd, 93, 0xCF93) == ST_OK && !f.vinyl[0][1].design && f.vinyl[0][3].design);
        CHECK(cr_vinyl_refusal(&f, &vd, "TOP_CIRCUIT_001", "SKYLINE") == 0xeb587f14u && !cr_vinyl_refusal(&f, &vd, "FLAME_005", "SKYLINE"));
        CHECK(cr_vinyl_buy(&f, &vd, 0, 0, "SKYLINE", "TOP_CIRCUIT_001", c3, &paid) == CR_PERF_E_ARG);
        for (int i = 0; i < vd.nvisual_part; i++)
            if (vd.visual_part[i].key == cd_hash("HOOD_SKYLINE_001")) vd.visual_part[i].variant = 25;
    }
    len = cr_serialize(&s, buf, sizeof buf);
    CHECK(len > 0);
    memset(&t, 0, sizeof t);
    CHECK(cr_parse(&t, buf, len) == ST_OK && state_eq(&s, &t));
    CHECK(t.vinyl[0][0].design == 0 && !memcmp(t.vinyl[0], s.vinyl[0], sizeof t.vinyl[0]));
    {   /* an old save (schema 5, written before vinyls existed) simply lacks TLV 10: parse must accept it. */
        StContainerView v;
        uint8_t blk[16384], hdr[8];
        size_t bl = 0, pos = 0, tl;
        CHECK(st_container_parse(buf, len, &v) == ST_OK);
        memcpy(hdr, v.a, 8);
        int dropped = 0;
        while (pos + 8 <= v.size_b) {
            uint32_t l = (uint32_t)v.b[pos + 4] | ((uint32_t)v.b[pos + 5] << 8);
            if (l > v.size_b - pos - 8) break;
            if (v.b[pos] == 10 && !v.b[pos + 1]) dropped = 1;
            else { memcpy(blk + bl, v.b + pos, 8 + l); bl += 8 + l; }
            pos += 8 + l;
        }
        CHECK(dropped);   /* the vinyl TLV was there and went away */
        tl = st_container_build(buf, sizeof buf, hdr, 8, blk, (uint32_t)bl);
        CHECK(tl > 0);
        memset(&t, 0xAA, sizeof t);
        CHECK(cr_parse(&t, buf, tl) == ST_OK && t.vinyl[0][1].design == 0 && t.bank == s.bank);
    }
}

static void test_visual_preview_lookup(void)
{
    static CareerData cd;
    CareerState state;
    cr_new(&state,&cd,"350Z");
    /* Sorted keys from the PC parts table. */
    cd.nvisual_part=7;
    cd.visual_part[0]=(CdVisualPart){.key=0x11a8b9ce,.slot=7,.level=1,.carbon=1};
    cd.visual_part[1]=(CdVisualPart){.key=0x2ef293bd,.slot=12,.level=3,.carbon=1};
    cd.visual_part[2]=(CdVisualPart){.key=0x8e4bccad,.slot=9,.level=4,.variant=5};
    cd.visual_part[3]=(CdVisualPart){.key=0x9739d858,.slot=28,.level=2,.spinner=1,
                                     .texture=0x693089cf,.spinner_texture=0x996a175d};
    cd.visual_part[4]=(CdVisualPart){.key=0xbd9c0865,.slot=52,.level=1,.texture=0x352d08d1};
    cd.visual_part[5]=(CdVisualPart){.key=0xea2c5594,.slot=9,.level=3,.carbon=1};
    cd.visual_part[6]=(CdVisualPart){.key=0xf8798275,.slot=53,.level=1,.material=0xd51aaccd};

    state.extra_visual[0][9]=0x8e4bccad;
    state.extra_visual[0][7]=0x11a8b9ce;
    state.extra_visual[0][12]=0x2ef293bd;
    state.extra_visual[0][153]=0xf8798275;
    state.extra_visual[0][105]=0xbd9c0865;
    state.config[0].car.parts[N2_PART_HOOD]=103;
    N2CarConfig look=state.config[0].car;
    cr_visual_preview_config(&state,&cd,CD_VISUAL_SLOTS,0,&look);
    CHECK(look.parts[N2_PART_HOOD]==122 && look.parts[N2_PART_SCOOP]==5001 &&
          look.parts[N2_PART_SPOILER]==2001);
    CHECK(look.showroom_carbon==((1u<<N2_PART_SCOOP)|(1u<<N2_PART_SPOILER)));
    look=state.config[0].car;
    cr_visual_preview_config(&state,&cd,9,0xea2c5594,&look);
    CHECK(look.parts[N2_PART_HOOD]==121 && (look.showroom_carbon&(1u<<N2_PART_HOOD)));
    look=state.config[0].car;
    cr_visual_preview_config(&state,&cd,9,0,&look);
    CHECK(look.parts[N2_PART_HOOD]==103 && !(look.showroom_carbon&(1u<<N2_PART_HOOD)));
    CHECK(state.extra_visual[0][9]==0x8e4bccad);

    const CdVisualPart *tint=cr_visual_preview_part(&state,&cd,153,CD_VISUAL_SLOTS,0);
    CHECK(tint && tint->material==0xd51aaccd);
    CHECK(!cr_visual_preview_part(&state,&cd,153,153,0));
    CHECK(!cr_visual_preview_part(&state,&cd,153,153,0xbd9c0865));
    const CdVisualPart *decal=cr_visual_preview_part(&state,&cd,105,CD_VISUAL_SLOTS,0);
    CHECK(cr_visual_decal_texture(decal,105)==0x11003fd9);
    CHECK(cr_visual_decal_texture(decal,121)==0x10fd70de);
    CHECK(!cr_visual_decal_texture(decal,153));
    CHECK(cr_visual_decal_model("350Z",0,0)==0x3c563437);
    CHECK(cr_visual_decal_model("350Z",1,0)==0x3c132a50);
    CHECK(cr_visual_decal_model("350Z",3,2)==0x9d274c2c);
    CHECK(!cr_visual_decal_model("350Z",7,0));

    const CdVisualPart *spinner=cr_visual_preview_part(&state,&cd,31,31,0x9739d858);
    CHECK(spinner && spinner->texture==0x693089cf && spinner->spinner_texture==0x996a175d);
    CHECK(cd_hash_continue(0x9739d858,"_A")==0x4d115ad8);
    CHECK(cd_hash_continue(0x9739d858,"_SPIN_A")==0x37a1c571);
}

static void test_visual_slot_install(void)
{
    static CareerData cd;
    CareerState s, t;
    uint8_t bytes[16384];
    cd.visual_part[0] = (CdVisualPart){.key = 1, .slot = 54, .level = 2};
    cd.visual_part[1] = (CdVisualPart){.key = 2, .slot = 48, .level = 1};
    cd.nvisual_part = 2;
    cd.visual_points[25][1] = 70;
    cd.visual_points[26][1] = 100;
    cd.visual_points[81][0] = -1;
    cr_new(&s, &cd, "240SX");
    strcpy(s.owned[1], "COROLLA");
    s.nowned = 2;
    CHECK(cr_install_visual_part(&s, &cd, 154, 1) == ST_OK);
    CHECK(cr_install_visual_part(&s, &cd, 155, 1) == ST_OK);
    CHECK(cr_install_visual_part(&s, &cd, 74, 2) == ST_OK);
    CHECK(cr_visual_points(&s, &cd) == 170);
    CHECK(cr_install_visual_part(&s, &cd, 154, 2) == ST_E_ARG && s.extra_visual[0][154] == 1);
    s.active = 1;
    CHECK(cr_visual_points(&s, &cd) == 0);
    CHECK(cr_install_visual_part(&s, &cd, 155, 1) == ST_OK);
    CHECK(cr_visual_points(&s, &cd) == 100);
    size_t len = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(len && cr_parse(&t, bytes, len) == ST_OK && state_eq(&s, &t));
    t.active = 0;
    CHECK(cr_install_visual_part(&t, &cd, 155, 0) == ST_OK);
    CHECK(cr_visual_points(&t, &cd) == 70 && t.extra_visual[1][155] == 1);
}

/* The carbon entry and regular Hoods list both edit the same fitted part. */
static void test_split_hood_shop(void)
{
    static CareerData d;
    CareerState s;
    CrVisualOffer offers[CR_VIS_MAX_OFFERS];
    d.nshop = 2;
    d.shop[0] = (CdShop){.type = CD_SHOP_BODY, .open_stage = 1};
    d.shop[1] = (CdShop){.type = CD_SHOP_SPECIALTY, .open_stage = 1};
    d.nulk = 2;
    d.ulk[0] = (CdUnlock){.id = 11, .l = {{.type = CD_ULK_START, .b = 100}}};
    d.ulk[1] = (CdUnlock){.id = 34, .l = {{.type = CD_ULK_NEVER, .b = 170}}};
    cr_new(&s, &d, "GOLF");
    s.bank = 500;
    CHECK(!cr_visual_offers(&s, &d, CR_VIS_SPECIALTY, 9, offers));
    CHECK(cr_visual_menu_locked(&s, &d, CR_VIS_SPECIALTY, 9));
    uint32_t key = cd_hash("GOLF_STYLE01_HOOD");
    d.nvisual_part = 1;
    d.visual_part[0] = (CdVisualPart){.slot = 9, .key = key, .level = 1, .variant = 5};
    CHECK(cr_visual_offers(&s, &d, CR_VIS_SPECIALTY, 9, offers) == 1 &&
          offers[0].part == d.visual_part && !offers[0].open);
    CHECK(cr_visual_menu_locked(&s, &d, CR_VIS_SPECIALTY, 9));
    CHECK(cr_visual_buy(&s, &d, 1, CR_VIS_SPECIALTY, 9, key) == CR_PERF_E_LOCKED);
    d.ulk[1].l[0].type = CD_ULK_START;
    CHECK(!cr_visual_menu_locked(&s, &d, CR_VIS_SPECIALTY, 9));
    CHECK(cr_visual_buy(&s, &d, 0, CR_VIS_CARBON, 9, key) == CR_PERF_E_ARG);
    /* Neither form of an ordinary body request can bypass the Specialty price. */
    GarageConfig cfg = s.config[0];
    cfg.car.parts[N2_PART_HOOD] = 102;
    CHECK(cr_body_cost(&s, &d, &cfg) == CR_PERF_E_LOCKED);
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_HOOD) != ST_OK);
    cfg.car.parts[N2_PART_HOOD] = 0;
    cfg.car.hood_style = 1;
    CHECK(cr_shop_install(&s, &d, 0, &cfg) != ST_OK && s.bank == 500);
    CHECK(cr_visual_buy(&s, &d, 1, CR_VIS_SPECIALTY, 9, key) == CR_PERF_OK && s.bank == 330);
    CHECK(cr_visual_buy(&s, &d, 1, CR_VIS_SPECIALTY, 9, 0) == CR_PERF_E_ARG);
    CHECK(cr_visual_buy(&s, &d, 0, CR_VIS_CARBON, 9, 0) == CR_PERF_E_ARG);
    CHECK(s.extra_visual[0][9] == key && s.bank == 330);
    /* Older saves may contain the same part in the ordinary slot. */
    s.extra_visual[0][9] = 0;
    s.config[0] = cfg;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && s.bank == 330);
}

static void test_covered_hood(void)
{
    static CareerData d;
    d.nshop = 1;
    d.shop[0] = (CdShop){.type = CD_SHOP_BODY, .open_stage = 1};
    d.nulk = 1;
    d.ulk[0] = (CdUnlock){.id = 11, .l = {{.type = CD_ULK_START, .b = 250}}};
    uint32_t carbon = cd_hash("GOLF_STYLE02_HOOD_CF"), normal = cd_hash("GOLF_STYLE01_HOOD");
    d.nvisual_part = 2;
    d.visual_part[normal > carbon] = (CdVisualPart){.slot = 9, .key = normal, .level = 1};
    d.visual_part[carbon > normal] = (CdVisualPart){.slot = 9, .key = carbon, .level = 1, .carbon = 1};
    for (int i = 0; i < 2; ++i) {
        CareerState s;
        cr_new(&s, &d, "GOLF");
        s.bank = 500;
        int value = i ? 102 : 0;
        s.config[0].car.parts[N2_PART_HOOD] = value;
        CHECK(cr_install_visual_part(&s, &d, 9, carbon) == ST_OK);
        CrVisualOffer offer;
        cr_body_offer(&s, &d, N2_PART_HOOD, value, NULL, &offer);
        CHECK(!offer.installed && offer.open && offer.price == 0);
        GarageRequest req = {.action = GAR_PREVIEW, .slot = N2_PART_HOOD, .config = s.config[0]};
        GarageConfig look;
        cr_visual_request_config(&s, &d, &req, &look);
        CHECK(look.car.parts[N2_PART_HOOD] == value && !look.car.showroom_carbon);
        cr_visual_preview_config(&s, &d, CR_VIS_LEGACY + N2_PART_HOOD, 0, &look.car);
        CHECK(look.car.parts[N2_PART_HOOD] == value && !look.car.showroom_carbon);
        req.action = GAR_RESTORE;
        cr_visual_request_config(&s, &d, &req, &look);
        CHECK(look.car.parts[N2_PART_HOOD] == 103 && (look.car.showroom_carbon & (1u << N2_PART_HOOD)));
        CHECK(cr_shop_install_part(&s, &d, 0, &req.config, N2_PART_FRONT) == ST_OK);
        CHECK(s.extra_visual[0][9] == carbon && s.bank == 500);
        CHECK(cr_shop_install_part(&s, &d, 0, &req.config, N2_PART_HOOD) == ST_OK);
        CHECK(!s.extra_visual[0][9] && s.bank == 500 && s.config[0].car.parts[N2_PART_HOOD] == value);
        cr_body_offer(&s, &d, N2_PART_HOOD, value, NULL, &offer);
        CHECK(offer.installed);
    }
    CareerState legacy;
    cr_new(&legacy, &d, "GOLF");
    GarageConfig *base = &legacy.config[0];
    CrVisualOffer offer;
    base->car.body_kit = 1;
    CHECK(cr_body_model_value(&legacy, &d, N2_PART_HOOD) == 1); /* No corresponding KIT01_HOOD. */
    base->car.hood_style = 1;
    CHECK(cr_body_model_value(&legacy, &d, N2_PART_HOOD) == 102);
    cr_body_offer(&legacy, &d, N2_PART_HOOD, 102, NULL, &offer);
    CHECK(offer.installed);
    cr_body_offer(&legacy, &d, N2_PART_HOOD, 1, NULL, &offer);
    CHECK(!offer.installed && offer.open && !offer.price);
    GarageConfig stock = *base;
    stock.car.parts[N2_PART_HOOD] = 1;
    CHECK(cr_shop_install_part(&legacy, &d, 0, &stock, N2_PART_HOOD) == ST_OK);
    CHECK(cr_body_model_value(&legacy, &d, N2_PART_HOOD) == 1 && base->car.hood_style == 1 && base->car.body_kit == 1);
}

/* Hand-build checksum-valid records to exercise the parser independently of the writer. */
static void test_body_history_format(void)
{
    static CareerState s, t, before;
    static uint8_t bytes[17408], block[1024];
    uint8_t head[8];
    StContainerView v;
    cr_new(&s, &cd, "GOLF");
    size_t n = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(n && st_container_parse(bytes, n, &v) == ST_OK);
    if (!n || v.size_a != 8) return;
    memcpy(head, v.a, sizeof head);
    const int row = 12 + CR_BODY_BOUGHT_BYTES, garage = 44;
    for (int k = 0; k < 10; k++) {
        memset(block, 0, sizeof block);
        block[0] = 0x50; block[1] = 0x42; block[4] = row - 8;
        block[8] = 1; block[9] = 1; block[12] = 2;
        uint8_t *g = block + row;
        g[0] = 5; g[4] = 36; g[8] = 1;
        memcpy(g + 12, "GOLF", 4);
        int size = row + garage, status = ST_E_CORRUPT;
        switch (k) {
        case 0: status = ST_OK; break; /* Ownership can follow the extension. */
        case 1: block[8] = 2; status = ST_E_INCOMPATIBLE; break;
        case 2: block[9] = 0; break;
        case 3: block[9] = 2; break;
        case 4: block[10] = 1; break;
        case 5: memcpy(block + size, block, row); size += row; break;
        case 6: memcpy(block + size, g, garage); size += garage; break;
        case 7: size -= garage; break;
        case 8: block[4]--; memmove(g - 1, g, garage); size--; break;
        case 9:
            memmove(g + CR_BODY_BOUGHT_BYTES, g, garage);
            memset(g, 0, CR_BODY_BOUGHT_BYTES);
            size += CR_BODY_BOUGHT_BYTES; block[9] = 2;
            block[4] = (uint8_t)(2 * CR_BODY_BOUGHT_BYTES + 4);
            block[5] = (uint8_t)((2 * CR_BODY_BOUGHT_BYTES + 4) >> 8);
            break; /* Two complete rows but only one owned car. */
        }
        n = st_container_build(bytes, sizeof bytes, head, sizeof head, block, (uint32_t)size);
        memset(&before, 0x5a, sizeof before); memcpy(&t, &before, sizeof t);
        CHECK(n && cr_parse(&t, bytes, n) == status);
        if (status == ST_OK) CHECK(t.body_bought[0][0] == 2 && !t.nextra);
        else CHECK(!memcmp(&t, &before, sizeof t));
    }

    /* A schema-12 opaque tag 19 remains opaque and the newer extension survives. */
    s.extra[0] = 19; s.nextra = 8; s.body_bought[0][0] = 2;
    n = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(n && cr_parse(&t, bytes, n) == ST_OK && t.nextra == 8 &&
          !memcmp(s.extra, t.extra, 8) && t.body_bought[0][0] == 2);

    /* All optional sections, all five rows and a full unknown-tag buffer must fit. */
    cr_new(&s, &cd, "GOLF");
    s.nowned = CR_MAX_OWNED;
    for (int i = 1; i < CR_MAX_OWNED; i++) snprintf(s.owned[i], sizeof s.owned[i], "EXTRA_%d", i);
    s.nrec = CD_MAX_RACES; s.nsms = CD_MAX_SMS;
    s.races_ready = s.shops_ready = 1; s.nactive = CR_ACTIVE_MAX; s.nshop_seen = CD_MAX_SHOPS;
    for (int i = 0; i < CD_MAX_RACES; ++i) s.rec[i].hash = i + 1;
    for (int i = 0; i < CD_MAX_SMS; ++i) s.sms[i].hash = i + 1;
    for (int i = 0; i < CR_ACTIVE_MAX; ++i) s.active_race[i] = i + 1;
    for (int i = 0; i < CD_MAX_SHOPS; ++i) s.shop_seen[i] = i + 1;
    s.vinyl[0][0].design = 1; s.extra_visual[0][9] = 1; s.decal_layout[0][0] = 1;
    s.stage_wins[0] = 1; s.outrun_wins[0] = 1; s.unique_done[0] = 1;
    s.tuning[0][0][0] = 120; s.perf_bought[0][0] = 1;
    memset(s.body_bought, 0xff, sizeof s.body_bought);
    for(int i=0;i<CR_MAX_OWNED;i++) {
        unsigned index=(15*16+2)*3;
        s.rim_outer[i]=23;strcpy(s.config[i].rim_brand,"NFSU");s.config[i].rim_style=3;s.config[i].rim_id=index+1;
        memset(s.rim_bought[i],0xff,sizeof s.rim_bought[i]);
    }
    s.nextra = sizeof s.extra; s.extra[0] = 0x88;
    s.extra[4] = (uint8_t)(s.nextra - 8); s.extra[5] = (uint8_t)((s.nextra - 8) >> 8);
    n = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(n && !cr_serialize(&s, bytes, n - 1));
    CHECK(n && cr_parse(&t, bytes, n) == ST_OK && state_eq(&s, &t));
}

static void test_body_purchase_history(void)
{
    static CareerData d;
    static CareerState s, loaded, legacy;
    static uint8_t bytes[16384];
    const char *names[] = {"GOLF_KIT01_FRONT_BUMPER", "GOLF_KIT02_FRONT_BUMPER",
                           "SPOILER_STYLE03_HATCH", "GOLF_STYLE01_HOOD", "GOLF_STYLE01_HOOD_CF"};

    memset(&d, 0, sizeof d);
    d.nshop = 1;
    d.shop[0] = (CdShop){.type = CD_SHOP_BODY, .open_stage = 1};
    d.nulk = 4;
    d.ulk[0] = (CdUnlock){.id = 18, .l = {{.type = CD_ULK_START, .b = 100}, {.type = CD_ULK_NEVER, .b = 200}}};
    d.ulk[1] = (CdUnlock){.id = 12, .l = {{.type = CD_ULK_START, .b = 150}}};
    d.ulk[2] = (CdUnlock){.id = 11, .l = {{.type = CD_ULK_START, .b = 120}}};
    d.ulk[3] = (CdUnlock){.id = 75, .l = {{.type = CD_ULK_START, .b = 180}}};
    d.nvisual_part = 5;
    for (int i = 0; i < 5; i++)
        d.visual_part[i] = (CdVisualPart){.key = cd_hash(names[i]), .level = 1};
    d.visual_part[1].level = 2;
    d.visual_part[4].slot = 9;
    d.visual_part[4].carbon = 1;
    qsort(d.visual_part, 5, sizeof d.visual_part[0], visual_key_order);

    cr_new(&s, &d, "GOLF");
    s.bank = 99;
    GarageConfig cfg = s.config[0];
    CrVisualOffer offer;
    cfg.car.parts[N2_PART_FRONT] = 2;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_FRONT) != ST_OK && s.bank == 99);
    CHECK(cr_body_offer(&s, &d, N2_PART_FRONT, 2, NULL, &offer) && offer.open && offer.price == 100 && !offer.installed);
    s.bank = 1000;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && s.bank == 900);
    CHECK(cr_body_offer(&s, &d, N2_PART_FRONT, 2, NULL, &offer) && offer.installed);
    cfg.car.parts[N2_PART_FRONT] = 0;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && s.bank == 900);
    size_t n = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(n && cr_parse(&loaded, bytes, n) == ST_OK);
    CHECK(cr_body_offer(&loaded, &d, N2_PART_FRONT, 2, NULL, &offer) && offer.open && !offer.installed && !offer.price);
    CHECK(cr_body_offer(&loaded, &d, N2_PART_FRONT, 3, NULL, &offer) && !offer.open && offer.price == 200);
    cfg = loaded.config[0];
    cfg.car.parts[N2_PART_FRONT] = 3;
    CHECK(cr_shop_install_part(&loaded, &d, 0, &cfg, N2_PART_FRONT) != ST_OK);
    cfg.car.parts[N2_PART_FRONT] = 2;
    CHECK(cr_shop_install_part(&loaded, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && loaded.bank == 900);

    /* A second copy of the same car has its own body purchase history. */
    legacy = loaded;
    legacy.nowned = 2;
    strcpy(legacy.owned[1], "GOLF");
    legacy.active = 1;
    cfg = legacy.config[1];
    cfg.car.body_kit = 1;
    for (int i = 0; i < N2_PART_COUNT; i++) CHECK(cfg.car.parts[i] == 0);
    CHECK(cr_body_cost(&legacy, &d, &cfg) == 100);
    CHECK(cr_shop_install_part(&legacy, &d, 0, &cfg, GARAGE_KIT) == ST_OK && legacy.bank == 800);
    CHECK(cr_body_cost(&legacy, &d, &cfg) == 0);
    cfg.car.body_kit = 2;
    CHECK(cr_body_cost(&legacy, &d, &cfg) == CR_PERF_E_LOCKED &&
          cr_shop_install_part(&legacy, &d, 0, &cfg, GARAGE_KIT) != ST_OK && legacy.bank == 800);
    cfg = legacy.config[1];
    cfg.car.parts[N2_PART_FRONT] = 1;
    CHECK(cr_shop_install_part(&legacy, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && legacy.bank == 800);
    n = cr_serialize(&legacy, bytes, sizeof bytes);
    CHECK(n && cr_parse(&s, bytes, n) == ST_OK);
    cfg = s.config[1];
    cfg.car.parts[N2_PART_FRONT] = 2;
    CHECK(cr_body_cost(&s, &d, &cfg) == 0 &&
          cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && s.bank == 800);
    cfg = s.config[1];
    cfg.car.hood_style = 1;
    CHECK(cfg.car.parts[N2_PART_HOOD] == 0 && cr_body_cost(&s, &d, &cfg) == 120);
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_HOOD) == ST_OK && s.bank == 680);
    CHECK(s.config[0].car.parts[N2_PART_FRONT] == 2 && s.config[0].car.hood_style == 0 &&
          s.config[0].car.parts[N2_PART_HOOD] == 0);

    CHECK(cr_body_offer(&loaded, &d, N2_PART_SPOILER, 2003, NULL, &offer) && offer.price == 150 && !offer.installed);
    cfg = loaded.config[0];
    cfg.car.parts[N2_PART_SPOILER] = 2003;
    CHECK(cr_shop_install_part(&loaded, &d, 0, &cfg, N2_PART_SPOILER) == ST_OK && loaded.bank == 750);
    cfg.car.parts[N2_PART_SPOILER] = 0;
    CHECK(cr_shop_install_part(&loaded, &d, 0, &cfg, N2_PART_SPOILER) == ST_OK);
    CHECK(cr_body_offer(&loaded, &d, N2_PART_SPOILER, 2003, NULL, &offer) && !offer.price && !offer.installed);
    loaded.nowned = 2;
    strcpy(loaded.owned[1], "CIVIC");
    strcpy(loaded.car, "CIVIC");
    loaded.active = 1;
    CHECK(cr_body_offer(&loaded, &d, N2_PART_SPOILER, 2003, NULL, &offer) && offer.price == 150 && !offer.installed);

    /* A fitted part in an older state is retained before its first replacement. */
    cr_new(&legacy, &d, "GOLF");
    legacy.bank = 500;
    legacy.config[0].car.parts[N2_PART_FRONT] = 2;
    n = cr_serialize(&legacy, bytes, sizeof bytes);
    CHECK(n && cr_parse(&legacy, bytes, n) == ST_OK);
    cfg = legacy.config[0];
    cfg.car.parts[N2_PART_FRONT] = 0;
    CHECK(cr_shop_install_part(&legacy, &d, 0, &cfg, N2_PART_FRONT) == ST_OK);
    CHECK(cr_body_offer(&legacy, &d, N2_PART_FRONT, 2, NULL, &offer) && offer.open && !offer.installed && !offer.price);
    cfg.car.parts[N2_PART_FRONT] = 2;
    CHECK(cr_shop_install_part(&legacy, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && legacy.bank == 500);

    cr_new(&legacy, &d, "GOLF");
    legacy.config[0].car.body_kit = 1;
    CHECK(cr_body_model_value(&legacy, &d, N2_PART_FRONT) == 2);
    CHECK(cr_body_offer(&legacy, &d, N2_PART_FRONT, 2, NULL, &offer) && offer.installed);
    cr_body_offer(&legacy, &d, N2_PART_FRONT, 1, NULL, &offer);
    CHECK(!offer.installed && offer.open && !offer.price);
    cfg = legacy.config[0];
    cfg.car.parts[N2_PART_FRONT] = 1;
    CHECK(cr_shop_install_part(&legacy, &d, 0, &cfg, N2_PART_FRONT) == ST_OK && legacy.config[0].car.body_kit == 1);
    CHECK(cr_body_offer(&legacy, &d, N2_PART_FRONT, 2, NULL, &offer) && !offer.installed && !offer.price);

    cr_new(&s, &d, "GOLF");
    s.bank = 1000;
    cfg = s.config[0];
    cfg.car.parts[N2_PART_HOOD] = 102;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_HOOD) == ST_OK && s.bank == 880);
    uint32_t carbon = cd_hash("GOLF_STYLE01_HOOD_CF");
    CHECK(cr_visual_buy(&s, &d, 0, CR_VIS_CARBON, 9, carbon) == CR_PERF_OK && s.bank == 700);
    CHECK(cr_visual_buy(&s, &d, 0, CR_VIS_CARBON, 9, carbon) == CR_PERF_E_OWNED && s.bank == 700);
    cfg = s.config[0];
    cfg.car.parts[N2_PART_HOOD] = 1;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_HOOD) == ST_OK && s.bank == 700);
    CHECK(cr_body_offer(&s, &d, N2_PART_HOOD, 102, NULL, &offer) && offer.open && !offer.installed && !offer.price);
    cfg.car.parts[N2_PART_HOOD] = 102;
    CHECK(cr_shop_install_part(&s, &d, 0, &cfg, N2_PART_HOOD) == ST_OK && s.bank == 700);
    CHECK(cr_visual_buy(&s, &d, 0, CR_VIS_CARBON, 9, carbon) == CR_PERF_OK && s.bank == 700);

    /* Either legacy representation of the same split hood is already installed. */
    uint32_t split = cd_hash("GOLF_STYLE01_HOOD");
    for (int i = 0; i < d.nvisual_part; i++) {
        if (d.visual_part[i].key == split) {
            d.visual_part[i].slot = 9;
            d.visual_part[i].variant = 5;
        }
    }
    d.nshop = 2;
    d.shop[1] = (CdShop){.type = CD_SHOP_SPECIALTY, .open_stage = 1};
    d.nulk = 5;
    d.ulk[4] = (CdUnlock){.id = 34, .l = {{.type = CD_ULK_START, .b = 175}}};
    cr_new(&s, &d, "GOLF");
    s.bank = 500;
    s.config[0].car.parts[N2_PART_HOOD] = 102;
    CHECK(cr_visual_buy(&s, &d, 1, CR_VIS_SPECIALTY, 9, split) == CR_PERF_E_OWNED && s.bank == 500);
    s.config[0].car.parts[N2_PART_HOOD] = 0;
    s.extra_visual[0][9] = split;
    CHECK(cr_body_offer(&s, &d, N2_PART_HOOD, 102, NULL, &offer) && offer.installed && !offer.price);
}

/* Body shop prices and gates come from the parts table, matched by model name. */
static void test_spinner_checkout(void)
{
    static CareerData d;static CareerState s,before,loaded;static GarageRims rows;static uint8_t bytes[17408];
    CrRimBrands brands;CrVisualOffer offer;CdRimIdentity a,b,regular;
    memset(&d,0,sizeof d);cr_new(&s,&d,"CIVIC");s.bank=1000;
    d.nstock_paint=1;d.stock_paint[0].car=cd_hash("CIVIC");d.stock_paint[0].outer_radius=24;
    d.nshop=2;d.shop[0]=(CdShop){.type=CD_SHOP_BODY};d.shop[1]=(CdShop){.type=CD_SHOP_SPECIALTY};
    d.nulk=2;d.ulk[0]=(CdUnlock){.id=13,.l={{.type=CD_ULK_START,.b=100}}};
    d.ulk[1]=(CdUnlock){.id=33,.l={{.type=CD_ULK_START,.b=200}}};
    CHECK(cd_rim_for_index(24,960,&a) && cd_rim_for_index(24,961,&b) && cd_rim_for_index(24,144,&regular));
    CdRimIdentity ids[]={a,b,regular};
    for(int i=0;i<3;i++) {
        CdVisualPart *p=&d.visual_part[d.nvisual_part++];
        *p=(CdVisualPart){.key=ids[i].key,.group=cd_hash(ids[i].brand),.slot=28,.level=1,
            .inner_radius=ids[i].inner,.outer_radius=24,.order=(uint16_t)i,.model_a={1,2},
            .texture=3,.spinner_texture=4,.spinner=i<2};
    }
    /* A slot-29 placeholder and incomplete spinner rows must not enter the list. */
    d.visual_part[d.nvisual_part++]=(CdVisualPart){.key=1,.slot=29,.level=1,.spinner=1};
    CdRimIdentity invalid;CHECK(cd_rim_for_index(24,962,&invalid));
    d.visual_part[d.nvisual_part++]=(CdVisualPart){.key=invalid.key,.group=cd_hash("SPINNER"),.slot=28,.level=1,
        .inner_radius=invalid.inner,.outer_radius=24,.model_a={1,0},.texture=3,.spinner_texture=4,.spinner=1};
    for(int i=0;i<4;i++) {
        CdRimIdentity x;CHECK(cd_rim_for_index(24,963+i,&x));
        CdVisualPart *p=&d.visual_part[d.nvisual_part++];
        *p=(CdVisualPart){.key=x.key,.group=cd_hash(i==3?"BBS":"SPINNER"),.slot=28,.level=1,
            .inner_radius=x.inner,.outer_radius=i==2?23:24,.model_a={1,2},.texture=i==0?0:3,
            .spinner_texture=i==1?0:4,.spinner=1};
    }
    qsort(d.visual_part,d.nvisual_part,sizeof d.visual_part[0],visual_key_order);
    CHECK(cr_spinner_catalogue(&s,&d,&rows,&brands) && rows.count==2);
    CHECK(cr_spinner_offer(&s,&d,961,&offer) && offer.open && offer.price==200 && !offer.installed);
    CHECK(!cr_spinner_offer(&s,&d,963,&offer) && !cr_spinner_offer(&s,&d,0,&offer));
    GarageConfig rim={.rim_brand="BBS",.rim_style=1,.rim_id=145};
    CHECK(cr_shop_install_part(&s,&d,0,&rim,GARAGE_RIM)==ST_OK && s.bank==900);
    s.paint[0][1]=123;s.extra_visual[0][74]=456;
    GarageConfig spin={.rim_brand="SPINNER",.rim_style=1,.rim_id=961};
    before=s;CHECK(cr_shop_install_part(&s,&d,0,&spin,GARAGE_RIM)!=ST_OK && !memcmp(&s,&before,sizeof s));
    s.bank=199;before=s;CHECK(cr_shop_install_part(&s,&d,1,&spin,GARAGE_RIM)!=ST_OK && !memcmp(&s,&before,sizeof s));
    s.bank=900;CHECK(cr_shop_install_part(&s,&d,1,&spin,GARAGE_RIM)==ST_OK && s.bank==700);
    CHECK(s.config[0].rim_id==961 && s.extra_visual[0][31]==a.key && s.paint[0][1]==123 && s.extra_visual[0][74]==456);
    CHECK(cr_rim_offer(&s,&d,145,&offer) && !offer.installed && !offer.price);
    before=s;CHECK(cr_shop_install_part(&s,&d,1,&rim,GARAGE_RIM)!=ST_OK && !memcmp(&s,&before,sizeof s));
    GarageConfig stock={.rim_brand="NFSU",.rim_style=1};
    CHECK(cr_shop_install_part(&s,&d,1,&stock,GARAGE_RIM)!=ST_OK && !memcmp(&s,&before,sizeof s));
    spin.rim_id=962;CHECK(cr_shop_install_part(&s,&d,1,&spin,GARAGE_RIM)==ST_OK && s.bank==500 && s.extra_visual[0][31]==b.key);
    size_t n=cr_serialize(&s,bytes,sizeof bytes);CHECK(n && cr_parse(&loaded,bytes,n)==ST_OK);
    /* A reader with an exact spinner fit can lose the legacy overlay. */
    before=loaded;before.extra_visual[0][31]=0;
    CHECK(cr_spinner_offer(&before,&d,962,&offer) && offer.installed && !offer.price);
    CHECK(cr_visual_preview_part(&before,&d,31,CD_VISUAL_SLOTS,0)==offer.part);
    CHECK(!cr_visual_preview_part(&before,&d,31,CR_VIS_LEGACY+GARAGE_RIM,0));
    CHECK(!cr_visual_preview_part(&before,&d,31,31,0));
    CHECK(cr_visual_points(&before,&d)==cr_visual_points(&loaded,&d));
    before.extra_visual[0][31]=a.key;
    CHECK(cr_spinner_offer(&before,&d,962,&offer) && !offer.installed && !offer.price);
    CHECK(cr_spinner_offer(&before,&d,961,&offer) && offer.installed);
    CHECK(cr_visual_preview_part(&before,&d,31,CD_VISUAL_SLOTS,0)==offer.part);
    spin.rim_id=961;CHECK(cr_spinner_offer(&loaded,&d,961,&offer) && !offer.installed && !offer.price);
    CHECK(cr_shop_install_part(&loaded,&d,1,&spin,GARAGE_RIM)==ST_OK && loaded.bank==500 && loaded.extra_visual[0][31]==a.key);
    CHECK(cr_shop_install_part(&loaded,&d,0,&rim,GARAGE_RIM)==ST_OK && !loaded.extra_visual[0][31] && loaded.bank==500);
    loaded.config[0].rim_id=0;loaded.extra_visual[0][31]=a.key;
    CHECK(cr_spinner_offer(&loaded,&d,961,&offer) && !offer.price);
}

static void test_rim_checkout(void)
{
    static CareerData d;
    static CareerState s, before, loaded;
    static GarageRims rows;
    CrRimBrands brands;
    CrVisualOffer offer;
    static uint8_t bytes[17408];
    cr_new(&s, &d, "CIVIC");
    d.nstock_paint = 1;
    d.stock_paint[0].car = cd_hash("CIVIC");
    d.stock_paint[0].outer_radius = 24;
    d.nshop = 1; d.shop[0].type = CD_SHOP_BODY;
    d.nulk = 1; d.ulk[0].id = 13;
    d.ulk[0].l[0] = (CdUnlockLvl){.type = CD_ULK_START, .b = 250};
    d.visual_points[13][0] = 45;
    /* BBS one, the same style for a smaller car, ordinary NFSU one,
     * a unique, a Spinner, a non-menu brand and a row without a model. */
    static const int ids[] = {144,145,146,144,720,732,960,48,147};
    static const int order[] = {9,1,6,7,8,2,3,4,5};
    for (unsigned j = 0; j < sizeof ids / sizeof *ids; ++j) {
        CdRimIdentity rim;
        int outer = j == 3 ? 23 : 24;
        CHECK(cd_rim_for_index(outer, ids[j], &rim));
        CdVisualPart *p = &d.visual_part[d.nvisual_part++];
        *p = (CdVisualPart){.key = rim.key, .group = cd_hash(rim.brand), .slot = 28, .level = j == 5 ? 4 : 1,
            .inner_radius = rim.inner, .outer_radius = outer, .order = order[j], .spinner = j == 6, .model_a = {j == 8 ? 0u : 7u}};
        snprintf(p->name, sizeof p->name, "%s%d", rim.brand, rim.style);
    }
    qsort(d.visual_part, d.nvisual_part, sizeof d.visual_part[0], visual_key_order);
    CHECK(cr_rim_catalogue(&s, &d, &rows, &brands));
    CHECK(brands.count == 16 && !strcmp(brands.name[2],"BBS") && !strcmp(brands.name[15],"STOCK"));
    CHECK(brands.start[0] == 0 && brands.start[2] == 0 && brands.start[3] == 3 && brands.start[15] == 4);
    CHECK(rows.count == 5 && rows.options[0].rim_id == 146 && rows.options[1].rim_id == 147 &&
          rows.options[2].rim_id == 145 && rows.options[3].rim_id == 721 && !rows.options[4].rim_id);
    CHECK(cr_rim_offer(&s, &d, 0, &offer) && offer.open && offer.installed && !offer.price);
    CHECK(!cr_rim_offer(&s, &d, 961, &offer) && !cr_rim_offer(&s, &d, 49, &offer));
    CHECK(!cr_rim_offer(&s, &d, 148, &offer) && !cr_rim_offer(&s, &d, CD_RIM_COUNT+1, &offer));
    CHECK(cr_rim_offer(&s, &d, 733, &offer) && !offer.open);
    CdRimIdentity spin;
    CHECK(cd_rim_for_index(24, 960, &spin));
    s.extra_visual[0][31] = spin.key;
    s.paint[0][1] = 123;
    s.extra_visual[0][74] = 456;
    CHECK(cr_visual_preview_part(&s, &d, 31, CD_VISUAL_SLOTS, 0) != NULL);
    CHECK(!cr_visual_preview_part(&s, &d, 31, CR_VIS_LEGACY + GARAGE_RIM, 0));
    CHECK(cr_rim_offer(&s, &d, 0, &offer) && !offer.installed);
    GarageConfig factory = {.rim_brand="NFSU", .rim_style=1};
    CHECK(cr_shop_install_part(&s, &d, 0, &factory, N2_PART_HOOD) == ST_OK && s.extra_visual[0][31] == spin.key);
    CHECK(cr_shop_install_part(&s, &d, 0, &factory, GARAGE_RIM) == ST_OK && !s.extra_visual[0][31]);
    CHECK(s.paint[0][1] == 123 && s.extra_visual[0][74] == 456);
    s.extra_visual[0][31] = spin.key;
    GarageConfig fit = {.rim_brand="BBS", .rim_style=1, .rim_id=145};
    s.bank = 249;
    before = s;
    CHECK(cr_body_cost(&s, &d, &fit) == CR_PERF_E_FUNDS);
    CHECK(cr_shop_install_part(&s, &d, 0, &fit, GARAGE_RIM) != ST_OK && !memcmp(&s,&before,sizeof s));
    s.bank = 1000; before = s;
    CHECK(cr_shop_install_part(&s, &d, 0, &fit, N2_PART_HOOD) != ST_OK && !memcmp(&s,&before,sizeof s));
    CHECK(cr_shop_install_part(&s, &d, 0, &fit, GARAGE_RIM) == ST_OK && s.bank == 750);
    CHECK(cr_rim_offer(&s, &d, 145, &offer) && offer.installed && !offer.price);
    CHECK(!s.extra_visual[0][31] && s.paint[0][1] == 123 && s.extra_visual[0][74] == 456);
    CHECK(cr_rim_price(&d, offer.part) == 250 && !cr_rim_price(&d, NULL));
    CHECK(cr_rim_part(&d, "CIVIC", &fit) == offer.part && !cr_rim_part(&d, "GOLF", &fit));
    CHECK(cr_rim_offer(&s, &d, 146, &offer) && !offer.installed && offer.price == 250);
    fit.rim_id = 146;
    CHECK(cr_shop_install_part(&s, &d, 0, &fit, GARAGE_RIM) == ST_OK && s.bank == 500);
    fit.rim_id = 145;
    CHECK(cr_body_cost(&s, &d, &fit) == 0 && cr_shop_install(&s, &d, 0, &fit) == ST_OK && s.bank == 500);
    GarageConfig stock = {.rim_brand="NFSU", .rim_style=1};
    CHECK(cr_rim_offer(&s, &d, 0, &offer) && !offer.installed && !offer.price);
    CHECK(cr_shop_install(&s, &d, 0, &stock) == ST_OK && s.bank == 500);
    int baseline = cr_visual_points(&s, &d);
    stock.rim_id = 721;
    CHECK(cr_shop_install(&s, &d, 0, &stock) == ST_OK && s.bank == 250);
    CHECK(cr_visual_points(&s, &d) == baseline + 45);
    d.visual_points[33][0] = 90;
    s.extra_visual[0][31] = spin.key;
    CHECK(cr_visual_points(&s, &d) == baseline + 90);
    CHECK(cr_rim_offer(&s, &d, 721, &offer) && !offer.installed && !offer.price);
    CHECK(cr_shop_install_part(&s, &d, 0, &stock, GARAGE_RIM) == ST_OK && s.bank == 250);
    CHECK(cr_visual_points(&s, &d) == baseline + 45 && !s.extra_visual[0][31]);
    CHECK(cr_rim_offer(&s, &d, 721, &offer) && offer.installed && !offer.price);
    CHECK(cr_rim_offer(&s, &d, 0, &offer) && !offer.installed);
    size_t n = cr_serialize(&s,bytes,sizeof bytes);
    CHECK(n && cr_parse(&loaded,bytes,n) == ST_OK && loaded.config[0].rim_id == 721);
    CHECK(loaded.paint[0][1] == 123 && loaded.extra_visual[0][74] == 456);
    CHECK(cr_rim_offer(&loaded, &d, 146, &offer) && !offer.installed && !offer.price);
    CHECK(cr_rim_offer(&loaded, &d, 147, &offer) && !offer.installed && offer.price == 250);
    before = s;
    fit.rim_style = 2;
    CHECK(cr_shop_install(&s, &d, 0, &fit) != ST_OK && !memcmp(&s,&before,sizeof s));
    fit.rim_id = 0;
    CHECK(cr_shop_install(&s, &d, 0, &fit) != ST_OK && !memcmp(&s,&before,sizeof s));
    fit.rim_style = 1;
    s.config[0] = fit; /* old style-only fit carries no size */
    memset(s.rim_bought,0,sizeof s.rim_bought);
    s.rim_outer[0] = 0;
    CHECK(cr_body_cost(&s, &d, &fit) == 0);
    CHECK(cr_rim_offer(&s, &d, 145, &offer) && !offer.installed && offer.price == 250);
    CHECK(cr_rim_offer(&s, &d, 146, &offer) && !offer.installed && offer.price == 250);
}

static void test_body_offers(void)
{
    static const char *const name[] = {"GOLF_KIT09_FRONT_BUMPER", "GOLF_STYLE01_HEADLIGHT",
        "SPOILER_STYLE03_HATCH", "ROOF_STYLE02_DUAL", "EXHAUST_STYLE01_LEVEL1", "BBS_STYLE02_17_23"};
    static const uint8_t level[] = {2, 1, 1, 3, 2, 2};
    static const uint32_t category[] = {18, 15, 12, 20, 21, 13};
    static CareerData d;
    CareerState s;
    CrVisualOffer offer;
    memset(&d, 0, sizeof d);
    cr_new(&s, &d, "GOLF");
    d.nvisual_part = d.nulk = 6;
    for (int i = 0; i < 6; i++) {
        d.visual_part[i] = (CdVisualPart){.key = cd_hash(name[i]), .level = level[i]};
        d.ulk[i].id = category[i];
        for (int l = 0; l < 3; l++)
            d.ulk[i].l[l] = (CdUnlockLvl){.b = (uint16_t)(100 * (i + 1) + l), .type = CD_ULK_START};
    }
    qsort(d.visual_part, 6, sizeof d.visual_part[0], visual_key_order);
    CHECK(cr_body_offer(&s, &d, N2_PART_FRONT, 10, NULL, &offer) && offer.price == 101 && offer.open);
    CHECK(cr_body_offer(&s, &d, N2_PART_HEADLIGHT, 102, NULL, &offer) && offer.price == 200);
    CHECK(cr_body_offer(&s, &d, N2_PART_SPOILER, 2003, NULL, &offer) && offer.price == 300);
    CHECK(cr_body_offer(&s, &d, N2_PART_SCOOP, 5102, NULL, &offer) && offer.price == 402);
    CHECK(cr_body_offer(&s, &d, N2_PART_EXHAUST, 4001, NULL, &offer) && offer.price == 501);
    CHECK(cr_body_offer(&s, &d, GARAGE_RIM, 2, "BBS", &offer) && offer.price == 601 && !offer.installed);
    /* Stock and unlisted parts are free; both stock spellings count as installed. */
    CHECK(!cr_body_offer(&s, &d, N2_PART_FRONT, 1, NULL, &offer) && offer.installed && !offer.price && offer.open);
    CHECK(!cr_body_offer(&s, &d, N2_PART_FRONT, 13, NULL, &offer) && !offer.installed && !offer.price);

    d.nshop = 1; d.shop[0].type = CD_SHOP_BODY; d.shop[0].open_stage = 0;
    GarageConfig cfg = *cr_car_config(&s);
    cfg.car.parts[N2_PART_FRONT] = 10; cfg.car.parts[N2_PART_HEADLIGHT] = 102;
    s.bank = 300;
    CHECK(cr_body_cost(&s, &d, &cfg) == CR_PERF_E_FUNDS && cr_shop_install(&s, &d, 0, &cfg) == ST_E_ARG && s.bank == 300);
    s.bank = 310;
    CHECK(cr_body_cost(&s, &d, &cfg) == 301 && cr_shop_install(&s, &d, 0, &cfg) == ST_OK && s.bank == 9);
    CHECK(cr_body_cost(&s, &d, &cfg) == 0); /* installed parts cost nothing again */
    d.ulk[0].l[1].type = CD_ULK_NEVER;
    CHECK(cr_body_cost(&s, &d, &cfg) == 0); /* and stay usable */
    cfg.car.parts[N2_PART_FRONT] = 0;
    CHECK(cr_shop_install(&s, &d, 0, &cfg) == ST_OK && s.bank == 9);
    cfg.car.parts[N2_PART_FRONT] = 10;
    CHECK(cr_body_cost(&s, &d, &cfg) == CR_PERF_E_LOCKED && cr_shop_install(&s, &d, 0, &cfg) == ST_E_ARG);

    /* A category locks when only its stock part is open; the mirror list never does. */
    d.nvisual_part = 2;
    d.visual_part[0] = (CdVisualPart){.key = 1, .slot = 53, .level = 1, .name = "LIGHT RED"};
    d.visual_part[1] = (CdVisualPart){.key = 2, .slot = 30, .level = 1, .name = "ECHO"};
    d.nulk = 2; d.ulk[0].id = 32; d.ulk[1].id = 19;
    d.ulk[0].l[0].type = d.ulk[1].l[0].type = CD_ULK_NEVER;
    CHECK(cr_visual_menu_locked(&s, &d, CR_VIS_SPECIALTY, 153) && !cr_visual_menu_locked(&s, &d, CR_VIS_BODY, 32));
    d.ulk[0].l[0].type = CD_ULK_START;
    CHECK(!cr_visual_menu_locked(&s, &d, CR_VIS_SPECIALTY, 153));
}

static void test_visual_shop(void)
{
    static CareerData cd;
    CareerState s, t;
    CrVisualMenu menu[CR_VIS_MAX_MENU];
    CrVisualOffer offers[CR_VIS_MAX_OFFERS];
    const int body[] = {CR_VIS_LEGACY+N2_PART_FRONT, CR_VIS_LEGACY+N2_PART_REAR,
        CR_VIS_LEGACY+N2_PART_SKIRT, CR_VIS_LEGACY+N2_PART_SPOILER, CR_VIS_LEGACY+N2_PART_HOOD,
        CR_VIS_LEGACY+N2_PART_SCOOP, CR_VIS_LEGACY+N2_PART_HEADLIGHT, CR_VIS_LEGACY+N2_PART_TAILLIGHT,
        32, CR_VIS_LEGACY+N2_PART_EXHAUST, CR_VIS_LEGACY+GARAGE_RIM, CR_VIS_CARBON, 6};
    const int specialties[] = {CR_VIS_GAUGES, CR_VIS_NEON, 153, 159, 162, 161, CR_VIS_AUDIO,
        31, 9, 160};
    const int decals[] = {CR_VIS_WINDSHIELD, CR_VIS_REAR_WINDOW, CR_VIS_LEFT_DOOR,
        CR_VIS_RIGHT_DOOR, CR_VIS_LEFT_QUARTER, CR_VIS_RIGHT_QUARTER};
    CHECK(cr_visual_menu(CR_VIS_BODY, menu) == (int)(sizeof body / sizeof body[0]));
    for (unsigned i = 0; i < sizeof body / sizeof body[0]; i++) CHECK(menu[i].id == body[i]);
    CHECK(cr_visual_menu(CR_VIS_SPECIALTY, menu) == (int)(sizeof specialties / sizeof specialties[0]));
    for (unsigned i = 0; i < sizeof specialties / sizeof specialties[0]; i++) CHECK(menu[i].id == specialties[i]);
    CHECK(cr_visual_menu(CR_VIS_CARBON, menu) == 6 && menu[0].id == 9 && menu[2].id == 7);
    memset(&s, 0, sizeof s);
    s.nowned = 1;
    s.extra_visual[0][96] = 1;
    CHECK(cr_visual_menu_state(CR_VIS_CARBON, &s, menu) == 6);
    CHECK(menu[4].label == 0x1036e38eu && menu[4].fallback == NULL);
    CHECK(menu[5].label == 0xb229fa7eu && menu[5].fallback == NULL);
    s.extra_visual[0][96] = 0;
    s.extra_visual[0][93] = 1;
    cr_visual_menu_state(CR_VIS_CARBON, &s, menu);
    CHECK(menu[4].label == 0xf8111a17u && menu[4].fallback == NULL);
    CHECK(menu[5].label == 0xe170f115u && menu[5].fallback == NULL);
    s.nowned = 0;
    cr_visual_menu_state(CR_VIS_CARBON, &s, menu);
    CHECK(menu[4].label == 0xf8111a17u && menu[5].label == 0xb229fa7eu);
    CHECK(cr_visual_menu(CR_VIS_NEON, menu) == 3);
    CHECK(menu[0].id == 154 && menu[1].id == 155 && menu[2].id == 157);
    CHECK(cr_visual_menu(CR_VIS_DECALS, menu) == (int)(sizeof decals / sizeof decals[0]));
    for (unsigned i = 0; i < sizeof decals / sizeof decals[0]; i++) CHECK(menu[i].id == decals[i]);
    CHECK(cr_visual_menu(CR_VIS_WINDSHIELD, menu) == 1 && menu[0].id == 105);
    CHECK(cr_visual_menu(CR_VIS_LEFT_DOOR, menu) == 6 && menu[5].id == 126);
    CHECK(cr_visual_menu(CR_VIS_AUDIO, menu) == 2 && menu[0].id == 34 && menu[1].id == CR_VIS_COMPONENTS);
    CHECK(cr_visual_menu(CR_VIS_COMPONENTS, menu) == 12 && menu[11].id == 46);

    cd.nvisual_part = 2;
    cd.visual_part[0] = (CdVisualPart){.key=1,.slot=53,.level=2,.order=2,.name="Tint 2"};
    cd.visual_part[1] = (CdVisualPart){.key=2,.slot=53,.level=1,.order=1,.name="Tint 1"};
    cd.nshop = 3;
    cd.shop[0] = (CdShop){.type=CD_SHOP_SPECIALTY,.open_stage=1};
    cd.shop[1] = (CdShop){.type=CD_SHOP_SPECIALTY,.open_stage=4,.hash=42};
    cd.shop[2] = (CdShop){.type=CD_SHOP_BODY,.open_stage=1};
    cd.nulk = 1;
    cd.ulk[0] = (CdUnlock){.id=32,.l={{.type=CD_ULK_START,.b=100},
                                       {.type=CD_ULK_SHOP,.value=42,.b=200}}};
    cr_new(&s, &cd, "240SX");
    s.bank = 500;
    s.stage = 1;
    CHECK(cr_visual_offers(&s,&cd,CR_VIS_SPECIALTY,153,offers) == 3);
    CHECK(offers[0].installed && offers[0].price == 0);
    CHECK(offers[1].part->key == 2 && offers[1].open && offers[1].price == 100);
    CHECK(offers[2].part->key == 1 && !offers[2].open && offers[2].price == 200);
    CHECK(cr_visual_buy(&s,&cd,0,CR_VIS_SPECIALTY,153,1) == CR_PERF_E_LOCKED && s.bank == 500);
    CHECK(cr_visual_buy(&s,&cd,2,CR_VIS_SPECIALTY,153,2) == CR_PERF_E_ARG && s.bank == 500);
    CHECK(cr_visual_buy(&s,&cd,0,CR_VIS_SPECIALTY,153,2) == CR_PERF_OK && s.bank == 400);
    CHECK(cr_visual_buy(&s,&cd,0,CR_VIS_SPECIALTY,153,2) == CR_PERF_E_OWNED && s.bank == 400);
    s.stage = 4;
    s.bank = 199;
    CHECK(cr_visual_buy(&s,&cd,0,CR_VIS_SPECIALTY,153,1) == CR_PERF_E_FUNDS && s.extra_visual[0][153] == 2);
    s.bank = 200;
    CHECK(cr_visual_buy(&s,&cd,0,CR_VIS_SPECIALTY,153,1) == CR_PERF_OK && s.bank == 0);
    CHECK(cr_visual_buy(&s,&cd,0,CR_VIS_SPECIALTY,153,0) == CR_PERF_OK && s.extra_visual[0][153] == 0);
    cd.ulk[0].l[1].type = CD_ULK_WINS;
    cd.ulk[0].l[1].value = 2u << 16 | 1u;
    CHECK(cr_visual_offers(&s,&cd,CR_VIS_SPECIALTY,153,offers) == 3 && !offers[2].open);
    cd.nrace = 1;
    cd.race[0] = (CdRace){.name_hash=123,.category=CD_CAT_WORLD,.stage=2};
    s.nrec = 1;
    s.rec[0] = (CrRaceRec){.hash=123,.flags=CR_REC_WON};
    cd.race[0].category = CD_CAT_URL;
    CHECK(cr_visual_offers(&s,&cd,CR_VIS_SPECIALTY,153,offers) == 3 && !offers[2].open);
    cd.race[0].category = CD_CAT_WORLD;
    CHECK(cr_visual_offers(&s,&cd,CR_VIS_SPECIALTY,153,offers) == 3 && offers[2].open);
    for (int i = 0; i < 10; i++) cr_apply_outrun(&s, &cd, 1);
    cr_apply_outrun(&s, &cd, 0);
    uint8_t bytes[16384];
    size_t n = cr_serialize(&s,bytes,sizeof bytes);
    CHECK(n && cr_parse(&t,bytes,n) == ST_OK && t.outrun_wins[4] == 10);
}

static void test_retail_visual_shop(const CareerData *cd)
{
    CareerState s;
    CrVisualOffer offers[CR_VIS_MAX_OFFERS];
    cr_new(&s,cd,"240SX");
    CHECK(cd->widebody_stage == 5 && cd->widebody_wins == 11);
    for (int stage = 1; stage <= 5; stage++) {
        s.stage = (uint8_t)stage;
        CHECK(cr_visual_offers(&s,cd,CR_VIS_BODY,6,offers) == 5);
        for (int i = 1; i < 5; i++)
            CHECK(offers[i].part->variant == i && !offers[i].open && offers[i].price == 0);
    }
    for (int i = 0; i < 11; i++) cr_apply_outrun(&s,cd,1);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_BODY,6,offers) == 5 && !offers[4].open);
    CrAwardFlow flow = {.award = {CR_AWARD_UNIQUE, cd->nunique - 1}, .page = CR_AWARD_CHOOSE};
    CrUniqueChoice choices[CR_UNIQUE_CHOICES];
    int count = cr_unique_choices(&s, cd, flow.award.index, choices);
    CHECK(count == 4);
    for (int i = 0; i < count; i++)
        if (choices[i].key == offers[4].part->key) CHECK(cr_award_confirm(&flow, &s, cd, i));
    GarageConfig look = {0};
    cr_visual_config(&s,cd,&look);
    CHECK(look.car.widebody == 5 && cr_visual_points(&s,cd) == 1000);

    int hoods = cr_visual_offers(&s,cd,CR_VIS_SPECIALTY,9,offers);
    CHECK(hoods == 5 && offers[0].part && offers[0].price == 1700);
    for (int i = 0; i < hoods; i++)
        CHECK(offers[i].part && !offers[i].part->carbon && offers[i].part->variant == 5);
    hoods = cr_visual_offers(&s,cd,CR_VIS_CARBON,9,offers);
    CHECK(hoods > 20);
    for (int i = 0; i < hoods; i++)
        CHECK(offers[i].part && offers[i].part->carbon && offers[i].part->variant != 5);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_AUDIO,34,offers) == 4);
    CHECK(!strcmp(offers[1].part->name,"STANDARD LAYOUT") && offers[1].price == 150);
    CHECK(offers[2].price == 300 && offers[3].price == 1000);
    int special = -1;
    for (int i = 0; i < cd->nshop; i++) if (cd->shop[i].type == CD_SHOP_SPECIALTY) special = i;
    s.shops_ready = 0;   /* every shop counts as found: this test is about the parts */
    CHECK(cr_visual_buy(&s,cd,special,CR_VIS_AUDIO,34,offers[1].part->key) == CR_PERF_OK);
    cr_visual_config(&s,cd,&look);
    CHECK(look.car.parts[N2_PART_AUDIO] == 2);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_COMPONENTS,35,offers) > 1 && offers[1].open && offers[1].price == 100);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_COMPONENTS,37,offers) > 1 && !offers[1].open && offers[1].price == 300);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_SPECIALTY,31,offers) > 1 && offers[1].part->spinner);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_WINDSHIELD,105,offers) > 30 && offers[1].price == 25);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_GAUGES,164,offers) == 13 && !offers[1].open);
    CHECK(cr_visual_offers(&s,cd,CR_VIS_COLOURS,74,offers) == 61 && offers[1].part->group == 0xda27u);
}

static void test_retail_visual_parts(const CareerData *cd)
{
    static const struct { unsigned slot; uint32_t key; int points; } parts[] = {
        {6, 0x2ceb12af, 1000},                   /* 240SX Apocalypse widebody */
        {93, 0x5ca4321c, 1000}, {96, 0x5ca4321c, 300},
        {153, 0x6a254e36, 100},                 /* Dark Pearl Black tint */
        {155, 0x5fb0f3d1, 200}, {156, 0x5fb0f3d1, 40}, {157, 0x5fb0f3d1, 200},
        {158, 0x2471fa9e, 40}, {159, 0x822bc580, 60},
        {160, 0xaa816ba5, 300}, {161, 0x7f9d4638, 300},
        {162, 0x1dbaabb2, 200}, {163, 0xc344e9a8, 100},
        {164, 0x136707, 0},                     /* Blue gauge colour shares a key with a bulb */
        {32, 0xce8a9024, 300},                  /* Carbon Streetstack wing mirror */
        {35, 0x556149af, 40}, {36, 0x556149af, 40},
        {37, 0x018a7ed8, 50}, {38, 0x018a7ed8, 50},
        {39, 0x018a7edd, 60}, {40, 0x018a7edd, 60},
        {41, 0x556149af, 40}, {42, 0x556149af, 40},
        {43, 0x556149af, 40}, {44, 0x556149af, 40},
        {45, 0x018a7ed8, 50}, {46, 0x018a7ed8, 50}
    };
    CareerState s, t;
    uint8_t bytes[16384];
    cr_new(&s, cd, "240SX");
    size_t len = cr_serialize(&s, bytes, sizeof bytes);
    StContainerView v;
    CHECK(len && st_container_parse(bytes, len, &v) == ST_OK);
    uint8_t schema8[8] = {'O', 'U', 'C', 'R', 8};
    uint8_t old_save[16384];
    size_t old_len = st_container_build(old_save, sizeof old_save, schema8, 8, v.b, v.size_b);
    CHECK(old_len && cr_parse(&t, old_save, old_len) == ST_OK && state_eq(&s, &t));

    s.config[0].car.body_kit = 1;
    const CdVisualPart *nozzles = cd_extra_visual_part(cd, 162, 0x97353087);
    CHECK(nozzles && !strcmp(nozzles->name, "TYPE 3 UPPER RIGHT LOWER LEFT NOZZLES"));
    CHECK(cr_visual_points(&s, cd) == 255);
    CHECK(cr_install_visual_part(&s, cd, 6, cd_hash("350Z_KITW01_BODY")) == ST_E_ARG);
    CHECK(cr_install_visual_part(&s, cd, 161, 0x5fb0f3d1) == ST_E_ARG);
    CHECK(cr_install_visual_part(&s, cd, CD_VISUAL_SLOTS, 0) == ST_E_ARG);
    CHECK(cr_install_visual_part(&s, cd, 78, 0x6f67ac5) == ST_E_ARG);
    CHECK(cr_install_visual_part(&s, cd, 97, 0x6f67ac5) == ST_OK);
    CHECK(cr_visual_points(&s, cd) == 260);
    CHECK(cr_install_visual_part(&s, cd, 97, 0) == ST_OK);
    CHECK(cr_install_visual_part(&s, cd, 69, 0xb8bcbde2) == ST_OK);
    CHECK(cr_visual_points(&s, cd) == 265);
    CHECK(cr_install_visual_part(&s, cd, 69, 0) == ST_OK);

    memset(&s.config[0], 0, sizeof s.config[0]);
    strcpy(s.config[0].rim_brand, "SPINNER");
    s.config[0].rim_style = 1;
    CHECK(cr_visual_points(&s, cd) == 200);
    memset(&s.config[0], 0, sizeof s.config[0]);
    s.config[0].car.body_kit = 1;
    s.config[0].car.parts[N2_PART_AUDIO] = 4;
    s.stage = 5;
    int points = 300 + 180;
    int64_t bank = s.bank;
    unsigned expected = 0;
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        const CdVisualPart *part = cd_extra_visual_part(cd, parts[i].slot, parts[i].key);
        CHECK(part && part->name[0]);
        CHECK(cr_install_visual_part(&s, cd, parts[i].slot, parts[i].key) == ST_OK);
        if (parts[i].slot == 6) points -= 180;    /* retail suppresses bumpers and skirts */
        points += parts[i].points;
        CHECK(cr_visual_points(&s, cd) == points);
        for (int star = 7; star <= 10; star++) {
            unsigned bit = 1u << (star - 1);
            if (points >= 500 * star && !(expected & bit)) {
                CHECK(take_cover(&s, cd, CR_AWARD_DVD, star - 1));
                bank += 500 + points / 5;
                expected |= bit;
            }
        }
        CHECK(s.dvd_mask == expected && s.bank == bank);
    }
    CHECK(cr_visual_points(&s, cd) == 5000 && cr_star_rating(&s, cd) == 10);
    CHECK(cr_dvd_covers_met(&s, cd, 5));
    len = cr_serialize(&s, bytes, sizeof bytes);
    CHECK(len && cr_parse(&t, bytes, len) == ST_OK && state_eq(&s, &t));
    CHECK(cr_covers_sync(&t, cd) == 4 && t.bank == bank);
    CHECK(cr_install_visual_part(&t, cd, 39, 0) == ST_OK);
    CHECK(cr_visual_points(&t, cd) == 4940 && cr_dvd_won(&t, 9));
    const char *const installed[] = {"240SX", "COROLLA"};
    t.bank += cr_rule_car_price(cd, "COROLLA"); /* Fund the second car; this check isolates per-car visual state. */
    CHECK(cr_lot_buy(&t, cd, installed, 2, "COROLLA", NULL) == CR_LOT_OK);
    CHECK(t.extra_visual[0][161] == s.extra_visual[0][161] && t.extra_visual[1][161] == 0 && cr_visual_points(&t, cd) == 0);
}

static void test_retail_covers(const CareerData *cd)
{
    static const char *first_notice[] = {
        "SMS_MAG_S2_SHOW_1", "SMS_MAG_S2_SHOW_2", "SMS_MAG_STAGE_3_SHOW_1"
    };
    static const uint16_t magazine_seconds[] = {
        120, 120, 170, 105, 110, 120, 120, 155, 150, 110,
        80, 200, 105, 170, 90, 75, 75, 45, 75, 105
    };
    static const uint8_t dvd_stages[] = {2, 3, 3, 4, 4, 4, 5, 5, 5, 5};
    static CareerData fixture;
    fixture = *cd;
    for (int i = 0; i < cd->nstage; i++)
        CHECK(cd->stage[i].photo_multiplier == (cd->stage[i].index >= 2 ? 100 : 0));
    for (int i = 0; i < CR_DVD_COVERS; i++) {
        const CdAwardDestination *destination = &cd->dvd_destination[i];
        CHECK(cd->dvd_cash[i] == 500 && destination->award_hash);
        CHECK(destination->presentation == 2 || destination->presentation == 4);
        CHECK(cd_find_zone(cd, destination->zone_hash) >= 0);
    }
    CHECK(cd->dvd_destination[0].award_hash == 0x89540371u);
    CHECK(cd->dvd_destination[0].zone_hash == 0x0e9eb8aau);
    CHECK(cd->nunique == CD_UNIQUE_OPPORTUNITIES);
    for (int i = 0; i < cd->nunique; i++) {
        const CdUniqueOpportunity *row = &cd->unique[i];
        CHECK(row->invitation.event_hash && row->invitation.seconds && row->wins);
        CHECK(cd_find_sms(cd, row->sms_hash) >= 0);
        CHECK(cd_find_zone(cd, row->invitation.start_zone_hash) >= 0);
        CHECK(cd_find_zone(cd, row->destination.zone_hash) >= 0);
    }
    if (cd->nunique == CD_UNIQUE_OPPORTUNITIES) {
        const CdUniqueOpportunity *widebody = &cd->unique[cd->nunique - 1];
        CHECK(widebody->stage == 5 && widebody->wins == 11 && widebody->action == 1);
        CHECK(widebody->categories[0] == 22 && widebody->categories[1] == -1);
        CHECK(widebody->invitation.seconds == 120);
        CHECK(widebody->destination.zone_hash == 0xaa78b90fu);
    }
    {
        CareerState state, loaded;
        CrAwardFlow flow = {0};
        unsigned char bytes[16384];
        cr_new(&state, cd, "240SX");
        for (int i = 0; i < cd->nunique; i++) {
            const CdUniqueOpportunity *row = &cd->unique[i];
            state.stage = row->stage;
            state.outrun_wins[row->stage] = row->wins;
            int start = cd_find_zone(cd, row->invitation.start_zone_hash);
            int dest = cd_find_zone(cd, row->destination.zone_hash);
            CHECK(start >= 0 && dest >= 0);
            if (start < 0 || dest < 0) continue;
            const CdZone *origin = &cd->zone[start], *end = &cd->zone[dest];
            CrAward offer = cr_award_at(&state, cd, origin->cx, origin->cy);
            CHECK(offer.kind == CR_AWARD_UNIQUE && offer.index == i);
            CHECK(cr_award_start(&flow, &state, cd, offer));
            cr_award_tick(&flow, &state, cd, end->cx, end->cy, row->invitation.seconds);
            CHECK(flow.page == CR_AWARD_IDLE);
            CHECK(cr_award_start(&flow, &state, cd, offer));
            cr_award_tick(&flow, &state, cd, end->cx, end->cy, 0.25);
            CHECK(flow.page == CR_AWARD_CHOOSE);
            CHECK(!cr_award_confirm(&flow, &state, cd, CR_UNIQUE_CHOICES));
            CrUniqueChoice choices[CR_UNIQUE_CHOICES];
            int count = cr_unique_choices(&state, cd, i, choices);
            CHECK(count > 0);
            int64_t bank = state.bank;
            CHECK(cr_award_confirm(&flow, &state, cd, 0));
            CHECK(flow.page == CR_AWARD_IDLE && state.bank == bank);
            CHECK(state.unique_done[i] == row->invitation.event_hash);
            if (row->action == 2 && count > 0)
                CHECK(state.unique_perf[0] & (1u << choices[0].slot));
            if (count > 0 && choices[0].slot == 29) {
                /* Every offered rim names an archive with that style. */
                CHECK(state.config[0].rim_brand[0] && strcmp(state.config[0].rim_brand, "NFSU"));
                CHECK(state.config[0].rim_style > 0);
                CareerState old = state;
                strcpy(old.config[0].rim_brand, "NFSU"); old.config[0].rim_style = 5;
                size_t n = cr_serialize(&old, bytes, sizeof bytes);
                CHECK(n && cr_parse(&loaded, bytes, n) == ST_OK);
                CHECK(loaded.config[0].rim_style == 1);
            }
            CHECK(!cr_award_start(&flow, &state, cd, offer));
        }
        size_t len = cr_serialize(&state, bytes, sizeof bytes);
        CHECK(len && cr_parse(&loaded, bytes, len) == ST_OK);
        CHECK(!memcmp(state.unique_done, loaded.unique_done, sizeof state.unique_done));
        CHECK(!memcmp(state.unique_perf, loaded.unique_perf, sizeof state.unique_perf));
    }
    CHECK(cd->visual_points[18][0] == 60 && cd->visual_points[18][2] == 250);
    CHECK(cd->nmagazine == CR_MAG_COVERS);
    CHECK(!memcmp(cd->dvd_stage, dvd_stages, sizeof dvd_stages));
    CHECK(cd->dvd_required == (1u << CR_DVD_COVERS) - 1);
    for (int i = 0; i < cd->nmagazine; i++) {
        const CdMagazine *row = &cd->magazine[i];
        const CrCover *expected = cr_cover_magazine(i);
        CHECK(row->invitation.event_hash && row->destination.award_hash);
        CHECK(row->invitation.seconds == magazine_seconds[i]);
        CHECK(row->destination.presentation == 1 || row->destination.presentation == 3);
        CHECK(cd_find_zone(cd, row->invitation.start_zone_hash) >= 0);
        CHECK(cd_find_zone(cd, row->destination.zone_hash) >= 0);
        if (i == 0) {
            CHECK(row->invitation.start_zone_hash == cd_hash("TRIGGER_START_STAGE_2_SHOW_1"));
            CHECK(row->destination.zone_hash == 0x0e9eb8a9u);
            int start = cd_find_zone(cd, row->invitation.start_zone_hash);
            int finish = cd_find_zone(cd, row->destination.zone_hash);
            CHECK(start >= 0 && cd->zone[start].cx == 226 && cd->zone[start].cy == 53);
            CHECK(finish >= 0 && cd->zone[finish].cx == -606 && cd->zone[finish].cy == -766);
        }
        CHECK(row->stage == expected->stage && row->wins == expected->n && row->photo_cash == 500);
        int notice = cd_find_sms(cd, row->sms_hash);
        CHECK(notice >= 0);
        if (notice >= 0) CHECK(cd->sms[notice].trigger == 13);
        if (i < 3) CHECK(row->sms_hash == cd_hash(first_notice[i]));
    }

    CareerState s;
    cr_new(&s, cd, "240SX");
    CHECK(cr_star_rating(&s, cd) == 0);
    /* 240SX kit 1 supplies three body parts (180) and a trunk layout (75).
       Hood style 1 adds 100, spoiler style 1 adds 200, and ENKEI style 1 adds 150.
       The car-prefixed vinyl adds 20, for 725 points and a bonus of 145. */
    s.config[0].car.body_kit = 1;
    s.config[0].car.hood_style = 1;
    s.config[0].car.parts[N2_PART_SPOILER] = 1001;
    strcpy(s.config[0].rim_brand, "ENKEI");
    s.config[0].rim_style = 1;
    s.vinyl[0][0].design = cr_vinyl_hash("240SX_TEAR_002A");
    s.stage = 2;
    int64_t bank = s.bank;
    CHECK(cr_covers_sync(&s, cd) == 0 && s.bank == bank);
    CHECK(take_cover(&s, cd, CR_AWARD_DVD, 0) && s.bank == bank + 645);
    for (int stage = 2; stage <= 5; stage++) {
        s.stage = (uint8_t)stage;
        for (int i = 0; i < fixture.nstage; i++)
            fixture.stage[i].req_total = 255;
        int wins = 0;
        for (int i = 0; i < fixture.nrace; i++) {
            const CdRace *race = &fixture.race[i];
            if (race->stage != stage || race->category != CD_CAT_WORLD || race->suv == 1) continue;
            CrResult result = { .race_hash = race->name_hash, .place = 2 };
            uint32_t previous = s.mag_mask;
            CHECK(cr_apply(&s, &fixture, &result, NULL, NULL, NULL));
            CHECK(s.mag_mask == previous);
            result.place = 1;
            CHECK(cr_apply(&s, &fixture, &result, NULL, NULL, NULL));
            int slot = cr_mag_index(stage, ++wins);
            uint32_t earned = slot < 0 ? previous : previous | (1u << slot);
            CHECK(s.mag_mask == previous);
            for (int j = 0; slot >= 0 && j < fixture.nmagazine; j++)
                if (fixture.magazine[j].stage == stage && fixture.magazine[j].wins == wins)
                    CHECK(take_cover(&s, &fixture, CR_AWARD_MAGAZINE, j));
            CHECK(s.mag_mask == earned);
            int receipts = s.nsms;
            CHECK(cr_apply(&s, &fixture, &result, NULL, NULL, NULL));
            CHECK(s.mag_mask == earned && s.nsms == receipts);
        }
    }
    {
        CareerState photo;
        cr_new(&photo, &fixture, "240SX");
        photo.stage = 2;
        for (int i = 0, wins = 0; i < fixture.nrace && wins < 4; i++) {
            const CdRace *race = &fixture.race[i];
            if (race->stage != 2 || race->category != CD_CAT_WORLD || race->suv == 1) continue;
            CHECK(cr_apply(&photo, &fixture, &(CrResult){.race_hash = race->name_hash, .place = 1},
                           NULL, NULL, NULL));
            wins++;
        }
        const CdMagazine *row = &fixture.magazine[0];
        int start = cd_find_zone(&fixture, row->invitation.start_zone_hash);
        int dest = cd_find_zone(&fixture, row->destination.zone_hash);
        CHECK(start >= 0 && dest >= 0);
        if (start >= 0 && dest >= 0) {
            CrAward offer = cr_award_at(&photo, &fixture, fixture.zone[start].cx, fixture.zone[start].cy);
            CHECK(offer.kind == CR_AWARD_MAGAZINE && offer.index == 0);
            CrAwardFlow flow = {0};
            int64_t bank = photo.bank;
            CHECK(cr_award_start(&flow, &photo, &fixture, offer));
            CHECK(!cr_award_confirm(&flow, &photo, &fixture, 0));
            cr_award_tick(&flow, &photo, &fixture, fixture.zone[dest].cx, fixture.zone[dest].cy, 1);
            CHECK(flow.page == CR_AWARD_CONFIRM && photo.bank == bank);
            fixture.magazine[0].destination.presentation = 1;
            CHECK(cr_award_confirm(&flow, &photo, &fixture, 0));
            CHECK(flow.page == CR_AWARD_PREVIEW && photo.bank == bank && !photo.mag_mask);
            CHECK(cr_award_confirm(&flow, &photo, &fixture, 0));
            CHECK(flow.page == CR_AWARD_REWARD && photo.bank == bank + 500 && photo.mag_mask == 1);
            CHECK(!cr_award_confirm(&flow, &photo, &fixture, 0));
        }
    }
    CHECK(cr_mag_count(&s) == CR_MAG_COVERS && cr_dvd_count(&s) == 1);
}

/* Retail amounts from GLOBALB and the executable thresholds, documented in
 * docs/parity/CAREER-PAYOUTS.md. OPENUG2_DATA enables the installed-data oracle. */
static void test_retail_payouts(void)
{
    const char *root = getenv("OPENUG2_DATA");
    if (!root || !*root) {
        puts("career_test: SKIP installed payout fixtures (OPENUG2_DATA unset)");
        return;
    }
    static CareerData data;
    int loaded = cd_load(&data, root);
    if(loaded>0) {
        const CdVisualPart *spinner=cd_extra_visual_part(&data,31,0x9739d858);
        CHECK(spinner && spinner->model_a[0]==0x4d115ad8 && spinner->model_a[1]==0x37a1c571);
        CHECK(spinner && spinner->texture==0x693089cf && spinner->spinner_texture==0x996a175d);
        const CdVisualPart *mirror=cd_extra_visual_part(&data,32,0x99728718);
        CHECK(mirror && mirror->model_a[0]==0xfd7eaf82 && mirror->model_a[1]==0xd03a14f5);
        const CdVisualPart *tint=cd_extra_visual_part(&data,153,0xf8798275);
        CHECK(tint && tint->material==0xd51aaccd);
    }
    CHECK(loaded);
    if (!loaded) return;
    test_retail_covers(&data);
    test_retail_visual_parts(&data);
    test_retail_visual_shop(&data);

    static const struct {
        const char *event;
        double winner, runner_up;
        int cash, rep;
    } cases[] = {
        {"STAGE_0_CIRCUIT_0", 99.5, 100, 400, 0},
        {"STAGE_1_CIRCUIT_1", 99, 100, 250, 100},
        {"STAGE_1_DRAG_1", 98, 100, 250, 200},
        {"STAGE_1_SPRINT_1", 95, 100, 250, 300},
        {"STAGE_1_SHORT_1", 60, 0, 250, 300},
        {"STAGE_1_DRIFT_1", 109, 100, 250, 0},
        {"STAGE_1_DRIFT_1", 110, 100, 250, 100},
        {"STAGE_1_DRIFT_1", 120, 100, 250, 200},
        {"STAGE_1_DRIFT_1", 130, 100, 250, 300},
        {"S2_SPON_CIRCUIT_1", 100, 100, 900, 0},
        {"S2_URL_1", 97, 100, 1100, 200},
        {"S2_URL_3", 16, 12, 1100, 300},
        {"S2_URL_3", 14, 14, 1100, 0},
        {"S5_URL_1", 24, 18, 7000, 300},
        {"S5_SPRINT_21", 95, 100, 2000, 300},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const CdRace *race = NULL;
        for (int j = 0; j < data.nrace; ++j)
            if (!strcmp(cases[i].event, data.race[j].name)) { race = &data.race[j]; break; }
        CHECK(race != NULL);
        if (!race) continue;
        CareerState state;
        CrOutcome outcome;
        cr_new(&state, &data, "GOLF");
        state.stage = race->stage;
        state.sponsor[2] = cd_hash("STREETGLOW");
        CHECK(cr_race_purse(&state, &data, race) == (uint32_t)cases[i].cash);
        CrResult result = {.race_hash = race->name_hash, .place = 2,
                           .winner_metric = cases[i].winner, .runner_up_metric = cases[i].runner_up};
        CHECK(cr_apply(&state, &data, &result, NULL, NULL, &outcome) && !outcome.reward.cash && !outcome.reward.rep);
        result.place = 1;
        CHECK(cr_apply(&state, &data, &result, NULL, NULL, &outcome));
        CHECK(outcome.reward.cash == cases[i].cash && outcome.reward.rep == cases[i].rep);
        CHECK(cr_apply(&state, &data, &result, NULL, NULL, &outcome) && !outcome.reward.cash && !outcome.reward.rep);
        CHECK(state.bank == cases[i].cash && state.rep == (uint32_t)cases[i].rep);
    }
    static const int url_purses[] = {0, 0, 1100, 1400, 5000, 7000};
    static const int contract_purses[] = {0, 0, 900, 1150, 2250, 3225};
    static const char *const contracts[] = {NULL, NULL, "STREETGLOW", "BRIDE", "KENWOOD", "KONIG"};
    CHECK(data.nrace == 224);
    for (int i = 0; i < data.nrace; ++i) {
        const CdRace *race = &data.race[i];
        CHECK(race->stage < sizeof contracts / sizeof *contracts);
        if (race->stage >= sizeof contracts / sizeof *contracts) continue;
        CareerState state;
        cr_new(&state, &data, "GOLF");
        state.stage = race->stage;
        if (contracts[state.stage]) state.sponsor[state.stage] = cd_hash(contracts[state.stage]);
        const uint8_t *raw = race->raw + 0x30;
        uint32_t row_purse = raw[0] | (uint32_t)raw[1] << 8 |
            (uint32_t)raw[2] << 16 | (uint32_t)raw[3] << 24;
        uint32_t expected_cash = row_purse;
        if (race->category == CD_CAT_URL) expected_cash = url_purses[state.stage];
        if (race->category == CD_CAT_SPONSOR) expected_cash = contract_purses[state.stage];
        CrResult result = {.race_hash = race->name_hash, .place = 1};
        CrOutcome outcome;
        CHECK(cr_apply(&state, &data, &result, NULL, NULL, &outcome) && state.bank == expected_cash);
    }
    static const int stakes[] = {100, 100, 100, 100, 250, 400};
    for (int i = 0; i < (int)(sizeof stakes / sizeof *stakes); ++i) {
        CareerState state;
        cr_new(&state, &data, "GOLF");
        state.stage = i;
        CHECK(cr_apply_outrun(&state, &data, 1) == stakes[i] && state.bank == stakes[i]);
        CHECK(cr_apply_outrun(&state, &data, 0) == -stakes[i] && state.bank == 0);
        state.bank = stakes[i] - 1;
        CHECK(cr_apply_outrun(&state, &data, 0) == 1 - stakes[i] && state.bank == 0 && state.rep == 0);
    }
}

int main(void)
{
    static CareerState s, s2, s3;
    static uint8_t buf[16384], bad[16384];
    CrOutcome o;
    CrResult r;
    int cnt = 0, list[CD_MAX_RACES], n, i;
    size_t len;
    char root[256], prof[300], path[400];

    /* Event type byte -> saved tuning slot, from the race setup jump table. */
    static const unsigned race_slots[] = {0, 0, 3, 0, 1, 2};
    for (unsigned type = 0; type < sizeof race_slots / sizeof race_slots[0]; ++type)
        CHECK(cr_race_tuning_slot(type) == race_slots[type]);
    CHECK(cr_race_tuning_slot(6) == 0 && cr_race_tuning_slot(255) == 0);

    test_retail_payouts();
    test_sms();
    test_retail_gates();
    test_active_races();
    test_aero_from_visual_parts();
    test_perf();
    test_vinyl();
    build_data();
    cr_new(&s, &cd, "CAR_X");
    CHECK(s.started && s.stage == 1 && s.intro_done && s.bank == 0);
    CHECK(strcmp(s.car, "CAR_X") == 0);
    n = cr_list(&s, &cd, list, CD_MAX_RACES);
    CHECK(n == 3 && list[0] == 0 && list[1] == 1 && list[2] == 2);
    CHECK(cr_list(&s, &cd, list, 2) == 2);
    CHECK(!cr_available(&s, &cd, 3) && !cr_available(&s, &cd, 4) && !cr_available(&s, &cd, 5) && cr_available(&s, &cd, 6));   /* a hidden race can be entered, off the map */
    CHECK(!cr_available(&s, &cd, 7) && !cr_available(&s, &cd, -1) && !cr_available(&s, &cd, 99));

    /* zones */
    CHECK(cr_zone_hit(&s, &cd, 5, 5) == 0);
    CHECK(cr_zone_hit(&s, &cd, 105, 105) == 1);
    CHECK(cr_zone_hit(&s, &cd, 50, 50) == -1);
    CHECK(cr_zone_hit(&s, &cd, 11, 5) == -1);
    CHECK(cr_zone_hit(&s, &cd, 205, 205) == -1);   /* stage 2 race unavailable */

    /* win */
    r = res(H_A, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(o.first_win == 1 && o.reward.cash == 250 && o.reward.rep == 300 && o.stage_before == 1 && o.stage_after == 1);
    CHECK(s.bank == 250 && s.rep == 300 && s.won == 1 && s.entered == 1 && s.nrec == 1);
    CHECK(s.rec[0].hash == H_A && s.rec[0].best_place == 1 && s.rec[0].attempts == 1);
    CHECK(s.rec[0].flags == (CR_REC_WON | CR_REC_PAID));
    CHECK(!listed(&s, 0) && listed(&s, 1));
    CHECK(cr_zone_hit(&s, &cd, 5, 5) == -1);            /* won race hidden */
    CHECK(cr_available(&s, &cd, 3) == 1);               /* URL race unlocked by 1 win */
    CHECK(cr_stage_wins(&s, &cd, 1) == 1 && !cr_stage_complete(&s, &cd));
    /* repeat win pays nothing */
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(o.first_win == 0 && o.reward.cash == 0 && s.bank == 250 && s.rep == 300 && s.won == 1 && s.rec[0].attempts == 2);
    /* fail / abort */
    r = res(H_B, 3, 1, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    r = res(H_B, 1, 0, 1);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    r = res(H_B, 2, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(s.bank == 250 && s.won == 1 && s.rec[1].attempts == 3 && !(s.rec[1].flags & CR_REC_WON));
    CHECK(s.rec[1].best_place == 2 && s.entered == 5 && listed(&s, 1));
    /* unknown race */
    r = res(0xDEAD, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 0 && s.nrec == 2);

    /* serialize round trip mid-way, with an unknown TLV */
    s.pose[0] = 1.5f; s.pose[1] = -2.25f; s.pose[2] = 3.f; s.pose[3] = 0.5f;
    s.bank = -77;
    len = cr_serialize(&s, buf, sizeof buf);
    CHECK(len > 0 && cr_serialize(&s, buf, 10) == 0);
    memset(&s2, 0xAA, sizeof s2);
    CHECK(cr_parse(&s2, buf, len) == ST_OK);
    CHECK(state_eq(&s, &s2));
    s.bank = 250;

    /* unknown TLV: build from a re-wrapped container */
    {
        StContainerView v;
        uint8_t blk[8192], tmp[8192];
        size_t bl, tl;
        CHECK(cr_serialize(&s, buf, sizeof buf) > 0);
        CHECK(st_container_parse(buf, cr_serialize(&s, buf, sizeof buf), &v) == ST_OK);
        bl = v.size_b; memcpy(blk, v.b, bl);
        blk[bl + 0] = 0x99; blk[bl + 1] = 0; blk[bl + 2] = 0; blk[bl + 3] = 0;
        blk[bl + 4] = 3; blk[bl + 5] = blk[bl + 6] = blk[bl + 7] = 0;
        blk[bl + 8] = 7; blk[bl + 9] = 8; blk[bl + 10] = 9;
        bl += 11;
        tl = st_container_build(tmp, sizeof tmp, v.a, v.size_a, blk, (uint32_t)bl);
        CHECK(tl > 0);
        memset(&s2, 0, sizeof s2);
        CHECK(cr_parse(&s2, tmp, tl) == ST_OK);
        CHECK(s2.nextra == 11 && s2.extra[0] == 0x99 && s2.extra[10] == 9);
        len = cr_serialize(&s2, bad, sizeof bad);
        memset(&s3, 0, sizeof s3);
        CHECK(len == tl && memcmp(bad, tmp, tl) == 0);
        CHECK(cr_parse(&s3, bad, len) == ST_OK && state_eq(&s2, &s3));
        /* schema 2 */
        {
            uint8_t a2[8];
            memcpy(a2, v.a, 8); a2[4] = CR_SCHEMA + 1;   /* schema 3: newer than this build */
            tl = st_container_build(tmp, sizeof tmp, a2, 8, v.b, v.size_b);
            CHECK(cr_parse(&s3, tmp, tl) == ST_E_INCOMPATIBLE);
            a2[4] = 0;
            tl = st_container_build(tmp, sizeof tmp, a2, 8, v.b, v.size_b);
            CHECK(cr_parse(&s3, tmp, tl) == ST_E_CORRUPT);
            a2[4] = 1; a2[0] ^= 1;
            tl = st_container_build(tmp, sizeof tmp, a2, 8, v.b, v.size_b);
            CHECK(cr_parse(&s3, tmp, tl) == ST_E_CORRUPT);
            /* TLV length overrun */
            memcpy(blk, v.b, v.size_b); blk[4] = 0xFF; blk[5] = 0xFF;
            tl = st_container_build(tmp, sizeof tmp, v.a, 8, blk, v.size_b);
            CHECK(cr_parse(&s3, tmp, tl) == ST_E_CORRUPT);
        }
    }
    /* flipped byte and truncation */
    len = cr_serialize(&s, buf, sizeof buf);
    memcpy(bad, buf, len); bad[len - 3] ^= 0x40;
    CHECK(cr_parse(&s3, bad, len) == ST_E_CORRUPT);
    for (i = 0; i < (int)len; i++) CHECK(cr_parse(&s3, buf, (size_t)i) != ST_OK);
    CHECK(cr_parse(&s3, buf, len) == ST_OK);

    /* custom reward */
    cr_new(&s3, &cd, "C");
    r = res(H_B, 1, 0, 0);
    CHECK(cr_apply(&s3, &cd, &r, custom, &cnt, &o) == 1);
    CHECK(cnt == 1 && s3.bank == 1234 && s3.rep == 56 && o.reward.cash == 1234);
    CHECK(cr_apply(&s3, &cd, &r, custom, &cnt, &o) == 1 && s3.bank == 1234);

    /* stage advance: s has won H_A; win H_B, the stage's last race -> stage 2 (0x532c60) */
    r = res(H_B, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(o.stage_before == 1 && o.stage_after == 2 && s.stage == 2);
    CHECK(listed(&s, 7) && listed(&s, 8) && !listed(&s, 0) && !listed(&s, 1) && !listed(&s, 3));
    CHECK(cr_zone_hit(&s, &cd, 205, 205) == 7);
    /* stage 2 has no last race: all its events end it (0x5130a0); no stage 3 exists -> stays */
    r = res(H_H, 1, 0, 0); CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    r = res(H_I, 1, 0, 0); CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(s.stage == 2 && cr_stage_complete(&s, &cd) == 1);

    /* files */
    {
        const char *tmpbase = "build/scratch/career_test_XXXXXX";
        char tpl[64];
        strcpy(tpl, tmpbase);
        CHECK(mkdtemp(tpl) != NULL);
        snprintf(root, sizeof root, "%s", tpl);
        snprintf(prof, sizeof prof, "%s/ALICE", root);
        CHECK(mkdir(prof, 0700) == 0);
        snprintf(prof, sizeof prof, "%s/BOB", root);
        CHECK(mkdir(prof, 0700) == 0);
        CHECK(cr_load_file(root, "ALICE", &s3) == ST_E_NOTFOUND);
        CHECK(cr_save_file(root, "NOPE", &s) == ST_E_NOTFOUND);
        CHECK(cr_copy_file(root, "ALICE", "BOB") == ST_E_NOTFOUND);
        CHECK(cr_save_file(root, "ALICE", &s) == ST_OK);
        memset(&s3, 0, sizeof s3);
        CHECK(cr_load_file(root, "ALICE", &s3) == ST_OK && state_eq(&s, &s3));
        snprintf(path, sizeof path, "%s/ALICE/%s.tmp", root, CR_FILE_NAME);
        CHECK(access(path, F_OK) != 0);
        s.bank += 5;
        CHECK(cr_save_file(root, "ALICE", &s) == ST_OK);      /* replace */
        CHECK(cr_copy_file(root, "ALICE", "BOB") == ST_OK);
        memset(&s2, 0, sizeof s2);
        CHECK(cr_load_file(root, "BOB", &s2) == ST_OK && state_eq(&s, &s2));
        CHECK(cr_save_file(root, "a/b", &s) == ST_E_ARG);
        /* corrupt file on disk */
        snprintf(path, sizeof path, "%s/BOB/%s", root, CR_FILE_NAME);
        {
            FILE *f = fopen(path, "r+b");
            CHECK(f != NULL);
            if (f) { fseek(f, 40, SEEK_SET); fputc(0x5A, f); fputc(0xA5, f); fclose(f); }
        }
        CHECK(cr_load_file(root, "BOB", &s2) == ST_E_CORRUPT);
        {   /* saving over a career this version cannot read keeps it: a damaged one, then a newer one */
            char at[1200], kept[1200]; uint8_t was[16384], now[16384]; size_t nwas, nnow; FILE *k;
            for (int turn = 1; turn <= 2; turn++) {
                snprintf(at, sizeof at, "%s/BOB/%s", root, CR_FILE_NAME);
                snprintf(kept, sizeof kept, "%s/BOB/%s.kept%d", root, CR_FILE_NAME, turn);
                if (turn == 2) {
                    StContainerView nv; uint8_t head[8];
                    size_t whole = cr_serialize(&s, was, sizeof was);
                    CHECK(st_container_parse(was, whole, &nv) == ST_OK);
                    memcpy(head, nv.a, 8); head[4] = CR_SCHEMA + 1;
                    n = (int)st_container_build(bad, sizeof bad, head, 8, nv.b, nv.size_b);
                    k = fopen(at, "wb"); CHECK(k != NULL); if (!k) break;
                    fwrite(bad, 1, (size_t)n, k); fclose(k);
                    CHECK(cr_load_file(root, "BOB", &s2) == ST_E_INCOMPATIBLE);
                }
                k = fopen(at, "rb"); CHECK(k != NULL); if (!k) break;
                nwas = fread(was, 1, sizeof was, k); fclose(k);
                CHECK(cr_save_file(root, "BOB", &s) == ST_OK);
                CHECK(cr_load_file(root, "BOB", &s2) == ST_OK && state_eq(&s, &s2));
                k = fopen(kept, "rb"); CHECK(k != NULL); if (!k) break;
                nnow = fread(now, 1, sizeof now, k); fclose(k);
                CHECK(nwas == nnow && !memcmp(was, now, nwas));
                CHECK(cr_save_file(root, "BOB", &s) == ST_OK);   /* a readable one is simply replaced */
            }
        }
        { /* Every backup name is occupied. The unreadable primary remains byte-for-byte. */
            char at[1200],kept[1200]; FILE *k; unsigned char sample[]={1,2,3,4},readback[8];
            snprintf(at,sizeof at,"%s/BOB/%s",root,CR_FILE_NAME);
            k=fopen(at,"wb");CHECK(k!=NULL);if(k){CHECK(fwrite(sample,1,sizeof sample,k)==sizeof sample);fclose(k);}
            for(int j=3;j<=9;j++) { snprintf(kept,sizeof kept,"%s/BOB/%s.kept%d",root,CR_FILE_NAME,j);k=fopen(kept,"wb");CHECK(k!=NULL);if(k)fclose(k); }
            CHECK(cr_save_file(root,"BOB",&s)==ST_E_IO);
            k=fopen(at,"rb");CHECK(k!=NULL);if(k){CHECK(fread(readback,1,sizeof readback,k)==sizeof sample);CHECK(!memcmp(sample,readback,sizeof sample));fclose(k);}
            for(int j=3;j<=9;j++){snprintf(kept,sizeof kept,"%s/BOB/%s.kept%d",root,CR_FILE_NAME,j);CHECK(remove(kept)==0);}
        }
        /* cleanup */
        for (int k = 1; k <= 3; k++) {
            snprintf(path, sizeof path, "%s/BOB/%s.kept%d", root, CR_FILE_NAME, k);
            CHECK((remove(path) == 0) == (k <= 2));
        }
        snprintf(path, sizeof path, "%s/ALICE/%s", root, CR_FILE_NAME); remove(path);
        snprintf(path, sizeof path, "%s/BOB/%s", root, CR_FILE_NAME); remove(path);
        snprintf(path, sizeof path, "%s/ALICE", root); rmdir(path);
        snprintf(path, sizeof path, "%s/BOB", root); rmdir(path);
        rmdir(root);
    }

    test_covers();
    test_visual_preview_lookup();
    test_visual_slot_install();
    test_visual_shop();
    test_body_history_format();
    test_body_purchase_history();
    test_body_offers();
    test_rim_checkout();
    test_covered_hood();
    test_split_hood_shop();
    test_sponsors();
    test_shop_height();
    test_lot();
    test_save2();
    test_save3();
    test_rim_history();
    test_spinner_checkout();
    build_lot_data();
    cr_new(&s, &cd, "STARTER1");
    cd.shop[3].type = CD_SHOP_BODY;
    GarageConfig cfg = {0}; cfg.car.body_kit = 1;
    CHECK(cr_shop_install(&s, &cd, 3, &cfg) == ST_OK);
    CHECK(cr_car_config(&s)->car.body_kit == 1 && s.bank == 0);
    cfg.car.parts[N2_PART_AUDIO] = 101;
    CHECK(cr_shop_install(&s, &cd, 3, &cfg) == ST_E_ARG);
    cd.shop[3].type = CD_SHOP_SPECIALTY;
    CHECK(cr_shop_install(&s, &cd, 3, &cfg) == ST_OK);
    cfg.car.body_kit = 2;
    CHECK(cr_shop_install(&s, &cd, 3, &cfg) == ST_E_ARG);
    CHECK(!cr_shop_slot(CD_SHOP_PERF, N2_PART_ENGINE));
    CHECK(!cr_shop_slot(CD_SHOP_PAINT, GARAGE_KIT));
    CHECK(!cr_shop_slot(CD_SHOP_BODY, -1));
    len = cr_serialize(&s, buf, sizeof buf);
    CHECK(len && cr_parse(&s2, buf, len) == ST_OK);
    CHECK(s2.config[0].car.body_kit == 1 && s2.config[0].car.parts[N2_PART_AUDIO] == 101);
    cd.shop[3].open_stage = 2;
    CHECK(cr_shop_install(&s, &cd, 3, &cfg) == ST_E_ARG);

    /* ---- task AX: the retail career start sequence (see docs/parity/M6-CAREER.md) ---- */
    {
        /* A fixture in the retail shape, which the M6 car-lot data above is not: the retail table is in data
           order, so the drive row sits AFTER the two scripted objectives, the story car rides on the car-lot
           objective (its preset) and not on the drive row (retail's STAGE_0_CIRCUIT_0 has preset_hash 0), and
           the opening's locator names the CIRCUIT_0 zone. Indices mirror the retail rows (86 lot, 87 crib,
           64 drive) so a rule that keys off order is caught. */
        static CareerData rd;
        static const char *const intro_inst[] = { "350Z", "CAR_V", "CAR_W" };
        enum { H_CCT0 = 0x21e96a81 };            /* cd_hash("CIRCUIT_0") */
        char car[32];
        float sp[4];

        memset(&rd, 0, sizeof rd);
        mk_in(&rd, 0, "STAGE_0_SPRINT_0", 0x600, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 0, 0, 200, 4);
        rd.race[0].locator_hash = 0x600 + 0x1000;
        mk_in(&rd, 1, "STAGE_0_CIRCUIT_1", 0x601, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 0, 0, 300, 8);
        rd.race[1].locator_hash = 0x601 + 0x1000;
        mk_in(&rd, 2, "DDAY_EVENT_B", 0x602, CD_UNLOCK_SCRIPTED, CD_CAT_INTRO, 0, nh("DDAY_EVENT_A"), 0, 0);
        rd.race[2].type = CD_TYPE_SCRIPTED; rd.race[2].shop_hash = 0x901;
        rd.race[2].hidden = 1; rd.race[2].locator_hash = 0x602 + 0x1000;
        mk_in(&rd, 3, "S1_R", 0x603, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 1, 0x602, 300, 5);
        rd.race[3].locator_hash = 0x603 + 0x1000;
        mk_in(&rd, 4, "STAGE_0_CIRCUIT_0", H_CCT0, CD_UNLOCK_SCRIPTED, CD_CAT_WORLD, 0, 0, 400, 100);
        rd.race[4].hidden = 1;
        rd.race[4].locator_hash = H_CCT0;        /* the drive is parked on the CIRCUIT_0 zone */
        mk_in(&rd, 9, "DDAY_EVENT_A", nh("DDAY_EVENT_A"), CD_UNLOCK_SCRIPTED, CD_CAT_INTRO, 0, 0, 0, 0);
        rd.race[9].type = CD_TYPE_SCRIPTED; rd.race[9].hidden = 1;
        rd.race[9].shop_hash = 0x900;            /* opens the car lot */
        rd.race[9].preset_hash = 0x777;          /* retail's story car rides here, not on the drive */
        rd.race[9].locator_hash = 0x900;
        /* Rows 5..8 stand for the retail table's unrelated stages: cr_available keys only on the state's stage,
           so an unfilled row would be read as a Stage-0 race and join the map list (real tables have no holes). */
        for (i = 5; i <= 8; i++) { rd.race[i].stage = 4; rd.race[i].hidden = 1; }
        rd.nrace = 10;
        rd.stage[0].index = 0; rd.stage[0].req_total = 1;
        rd.stage[0].final_race = rd.race[2].name_hash;   /* the crib closes Stage 0, as retail's DDAY_EVENT_B */
        rd.nstage = 1;
        memset(rd.stage[0].active_limit, -1, sizeof rd.stage[0].active_limit);
        mkshop_in(&rd, 0, "CC_CAR_LOT_1", 0x900, CD_SHOP_CAR_LOT, 0);
        mkshop_in(&rd, 1, "CRIB_1", 0x901, CD_SHOP_CRIB, 0);
        rd.nshop = 2;
        strcpy(rd.preset[0].car, "350Z"); strcpy(rd.preset[0].name, "DDAY_PLAYER_CAR");
        rd.preset[0].car_hash = cd_hash("350Z"); rd.preset[0].name_hash = 0x777;
        rd.npreset = 1;
        /* mkzone writes polygons only; real zones get cx/cy from cd_parse_zones, so the fixture sets them too. */
        rd.zone[0].hash = 0x600 + 0x1000; rd.zone[0].poly[0][0] = 500; rd.zone[0].poly[0][1] = 500;
        rd.zone[0].poly[1][0] = 508; rd.zone[0].poly[1][1] = 500; rd.zone[0].poly[2][0] = 508;
        rd.zone[0].poly[2][1] = 508; rd.zone[0].poly[3][0] = 500; rd.zone[0].poly[3][1] = 508;
        rd.zone[0].cx = 504.0f; rd.zone[0].cy = 504.0f;
        rd.zone[1].hash = 0x900; rd.zone[1].poly[0][0] = -396; rd.zone[1].poly[0][1] = -900;
        rd.zone[1].poly[1][0] = -388; rd.zone[1].poly[1][1] = -900; rd.zone[1].poly[2][0] = -388;
        rd.zone[1].poly[2][1] = -892; rd.zone[1].poly[3][0] = -396; rd.zone[1].poly[3][1] = -892;
        rd.zone[1].cx = -392.0f; rd.zone[1].cy = -896.0f;   /* the car lot's own zone */
        rd.zone[2].hash = H_CCT0; rd.zone[2].poly[0][0] = 349; rd.zone[2].poly[0][1] = -489;
        rd.zone[2].poly[1][0] = 357; rd.zone[2].poly[1][1] = -489; rd.zone[2].poly[2][0] = 357;
        rd.zone[2].poly[2][1] = -481; rd.zone[2].poly[3][0] = 349; rd.zone[2].poly[3][1] = -481;
        rd.zone[2].cx = 353.0f; rd.zone[2].cy = -485.0f;    /* retail's CIRCUIT_0 centre */
        rd.nzone = 3;

        /* pre-prologue: the drive and the car-lot objective are both findable, and the drive is not on the map */
        cr_new_stage0(&s, &rd, 0);
        CHECK(cr_intro_race(&s, &rd) == 4);
        CHECK(cr_intro_lot(&s, &rd) == 9);
        CHECK(cr_intro_car(&rd, 9, &rd.race[4], intro_inst, 3, car) && !strcmp(car, "350Z"));
        CHECK(cr_intro_car(&rd, -1, &rd.race[4], intro_inst, 3, car) == 0 && !car[0]);
        CHECK(cr_intro_car(&rd, 9, &rd.race[9], intro_inst, 3, car) && !strcmp(car, "350Z"));
        /* A row with no preset of its own inherits the lot's: retail's drive row has preset_hash 0, so a rule
           that returned early on the empty drive preset would silently drop the whole prologue. */
        CHECK(cr_intro_car(&rd, 9, &rd.race[0], intro_inst, 3, car) && !strcmp(car, "350Z"));
        CHECK(cr_intro_car(&rd, -1, &rd.race[0], intro_inst, 3, car) == 0 && !car[0]);
        CHECK(cr_intro_car(&rd, 9, &rd.race[4], intro_inst, 3, NULL) == 0);
        CHECK(!cr_intro_car(&rd, 9, NULL, intro_inst, 3, car));
        CHECK(!cr_intro_car(&rd, 99, &rd.race[4], intro_inst, 3, car) && !car[0]);
        {   /* the preset car is not installed -> no prologue rather than a wrong car */
            static const char *const no350z[] = { "CAR_V" };
            CHECK(!cr_intro_car(&rd, 9, &rd.race[4], no350z, 1, car) && !car[0]);
        }
        CHECK(cr_intro_lot(&s, &rd) == 9);       /* still the lot after the drive row was walked over */
        /* The drive stays off the map on the hidden flag alone (not the scripted unlock). */
        s.nowned = 1;   /* stage 0 has no events at all before the purchase */
        CHECK(!cr_available(&s, &rd, 4));
        rd.race[4].hidden = 0; cr_refresh(&s, &rd);
        CHECK(cr_available(&s, &rd, 4));
        s.nowned = 0;
        CHECK(!cr_available(&s, &rd, 4));
        rd.race[4].hidden = 1;

        /* post-prologue: stage 0, nothing booked, the 350Z driven but NOT owned (it is lent), the lot objective
           still open because the purchase at the lot is what closes it, and the crib still behind that. */
        cr_new_intro(&s, &rd, "350Z", 0);
        CHECK(s.started && s.stage == 0 && s.intro_done && s.bank == 0);
        CHECK(s.nowned == 0 && !strcmp(s.car, "350Z"));      /* driven, not owned */
        CHECK(!cr_owns(&s, "350Z") && !cr_owns(&s, "CAR_V"));   /* so it cannot be sold, stored or upgraded */
        CHECK(s.nrec == 0);                              /* nothing is recorded as done by the hand-over */
        CHECK(cr_stage_wins(&s, &rd, 0) == 0 && !cr_stage_complete(&s, &rd));
        CHECK(cr_objective(&s, &rd) == 9);               /* the car lot is the live objective, not the crib */
        CHECK(cr_list(&s, &rd, list, CD_MAX_RACES) == 0);   /* nothing before the purchase (0x527d30) */
        CHECK(cr_intro_race(&s, &rd) == 4);      /* a retry stays open, not a dead end */
        len = cr_serialize(&s, buf, sizeof buf);
        CHECK(len && cr_parse(&s2, buf, len) == ST_OK && state_eq(&s, &s2));
        /* Buying the starter car is what hands the loan back: the purchased car replaces it and is owned. */
        CHECK(cr_lot_buy(&s, &rd, intro_inst, 3, "CAR_V", &o) == CR_LOT_OK);
        CHECK(!strcmp(s.car, "CAR_V") && s.nowned == 1 && cr_owns(&s, "CAR_V") && !cr_owns(&s, "350Z"));
        CHECK(cr_objective(&s, &rd) == 2);               /* lot objective closed, crib now live */
        n = cr_list(&s, &rd, list, CD_MAX_RACES);   /* cr_list walks the table in order */
        CHECK(n == 2 && list[0] == 0 && list[1] == 1);   /* the scripted rows and the drive stay off the map */
        /* no car to lend (data without presets) still yields a playable career */
        cr_new_intro(&s, &rd, "", 1);
        CHECK(s.intro_done && s.nowned == 0 && !s.car[0] && s.region == 1);

        /* The hand-over of a retail-shaped opening (a data set that has the scripted drive) is the airport car
           park, not the drive's own locator zone and not the car lot's zone. Data without that drive falls back
           to the min-corner zone, which is what the remaining checks below pin down. */
        CHECK(cr_intro_spawn(&rd, rd.zone, rd.nzone, sp) && sp[0] == CR_INTRO_PARK_X && sp[1] == CR_INTRO_PARK_Y &&
              sp[2] == CR_INTRO_PARK_Z && sp[3] == CR_INTRO_PARK_H);
        rd.race[4].locator_hash = 0x1234;   /* no drive: the corner rule, and it ignores the airport */
        CHECK(cr_intro_spawn(&rd, rd.zone, rd.nzone, sp) && sp[0] == -392.0f && sp[1] == -896.0f &&
              sp[2] == 0.0f && sp[3] == 0.0f);
        rd.race[4].locator_hash = H_CCT0;
        /* With the drive present the corner rule is not consulted at all, so when the locator zone itself is
           missing from the table the opening still has its car park - the pose never depends on zone count. */
        CHECK(cr_intro_spawn(&rd, rd.zone, 2, sp) && sp[0] == CR_INTRO_PARK_X && sp[1] == CR_INTRO_PARK_Y);
        CHECK(!cr_intro_spawn(&rd, rd.zone, 0, sp));
        CHECK(!cr_intro_spawn(&rd, NULL, rd.nzone, sp));
        CHECK(!cr_intro_spawn(&rd, rd.zone, rd.nzone, NULL));
    }

    {
        static CareerState a, b;
        static uint8_t bytes[16384];
        static const int slots[]={0,0,3,0,1,2};
        for (int type=0;type<6;type++) CHECK(cr_event_tuning_slot(type)==slots[type]);
        CHECK(cr_event_tuning_slot(-1)==0 && cr_event_tuning_slot(6)==0);
        cr_new(&a, &cd, "GOLF");
        CHECK(cr_physics_tuning(&a) && cr_physics_tuning(&a)[4][40] == 100);
        a.tuning[0][2][17] = 173;
        a.nowned = 2; strcpy(a.owned[1], "CIVIC"); a.active = 1;
        a.tuning[1][4][40] = 25;
        size_t n = cr_serialize(&a, bytes, sizeof bytes);
        CHECK(n && cr_parse(&b, bytes, n) == ST_OK && b.tuning[0][2][17] == 173);
        CHECK(b.tuning[0][4][40] == 100 && b.tuning[1][4][40] == 25);
        CHECK(cr_physics_tuning(&b) && cr_physics_tuning(&b)[4][40] == 25);
        StContainerView v; uint8_t header[8], body[16384], legacy[16384];
        CHECK(st_container_parse(bytes, n, &v) == ST_OK);
        memcpy(header, v.a, 8); header[4] = 10;
        memcpy(body, v.b, v.size_b);
        size_t old_len = st_container_build(legacy, sizeof legacy, header, 8, body, v.size_b);
        CHECK(old_len && cr_parse(&b, legacy, old_len) == ST_OK && b.tuning[0][2][17] == 100);
        for (int i = 0; i < CR_MAX_OWNED; i++)
            for (int j = 0; j < 5; j++)
                for (int k = 0; k < 41; k++) CHECK(b.tuning[i][j][k] == 100);
        a.tuning[0][2][17] = 201;
        CHECK(cr_serialize(&a, bytes, sizeof bytes) == 0);
    }

    {
        CrStageEvents events = {0};
        CdRace event = {.name_hash = 11, .category = 3};
        CHECK(cr_stage_event_count(&events) == 0 && cr_stage_event_count(NULL) == -1);
        cr_stage_event_record(&events, &event);
        cr_stage_event_record(&events, &event);
        CHECK(events.world[0] == 11 && cr_stage_event_count(&events) == 1);
        event.name_hash = 12; event.suv = 1;
        cr_stage_event_record(&events, &event);
        CHECK(cr_stage_event_count(&events) == 1);
        event.suv = 2;
        cr_stage_event_record(&events, &event);
        CHECK(events.world[1] == 12 && cr_stage_event_count(&events) == 2);
        events.world[0] = 0;
        cr_stage_event_record(&events, &event);
        CHECK(events.world[0] == 12 && events.world[1] == 12);
        event.category = 1;
        for (int i = 0; i < 5; ++i) {
            event.name_hash = 20 + i;
            cr_stage_event_record(&events, &event);
        }
        CHECK(events.sponsor[0] == 20 && events.sponsor[3] == 23);
        event.category = 2; event.name_hash = 42;
        cr_stage_event_record(&events, &event);
        CHECK(events.url[0] == 42 && cr_stage_event_count(&events) == 7);
        event.category = 0; event.name_hash = 99;
        cr_stage_event_record(&events, &event);
        CHECK(cr_stage_event_count(&events) == 7);
    }
    {
        CdStage row = {.opponent_threshold = 5, .opponent_low = 3.0f, .opponent_high = 4.0f};
        float value = -1.0f;
        CHECK(cr_stage_opponent_value(&row, 0, &value) && value == 4.0f);
        CHECK(cr_stage_opponent_value(&row, 4, &value) && value == 4.0f);
        CHECK(cr_stage_opponent_value(&row, 5, &value) && value == 4.0f);
        CHECK(cr_stage_opponent_value(&row, 10, &value) && value == 3.5f);
        CHECK(cr_stage_opponent_value(&row, 49, &value) && fabsf(value - (3.0f + 5.0f/49.0f)) < 1e-6f);
        CHECK(!cr_stage_opponent_value(&row, -1, &value) && !cr_stage_opponent_value(&row, 50, &value));
        row.opponent_threshold = -5;
        CHECK(cr_stage_opponent_value(&row, 10, &value) && value == 2.5f);
        row.opponent_low = NAN;
        CHECK(!cr_stage_opponent_value(&row, 1, &value));
    }
    {
        CdStage row = {.index = 2, .final_race = 10};
        CdRace events[] = {{.stage = 2, .name_hash = 11}, {.stage = 3, .name_hash = 12}};
        CrRequiredAward awards[] = {{20, 2, 1}, {21, 2, 0}, {22, 3, 1}};
        CrCompletionEntry entries[] = {{10, 1}, {20, 2}, {20, 1}, {11, 1}};
        uint8_t complete = 0;
        int current = 2;
        CHECK(cr_stage_completion_step(&row, events, 2, awards, 3, NULL, 0, &complete, &current) == 0);
        CHECK(cr_stage_completion_step(&row, events, 2, awards, 3, entries, 4, &complete, &current) == 0);
        CHECK(!complete && current == 2); /* first matching entry has status 2 */
        entries[1].status = 1;
        CHECK(cr_stage_completion_step(&row, events, 2, awards, 3, entries, 4, &complete, &current) == 1);
        CHECK(complete == 1 && current == 3);
        current = 2;
        CHECK(cr_stage_completion_step(&row, NULL, 0, NULL, 0, NULL, 0, &complete, &current) == 1 && current == 2);
        complete = 0; row.final_race = 0;
        CHECK(cr_stage_completion_step(&row, events, 2, awards, 3, entries, 4, &complete, &current) == 1);
        CHECK(complete && current == 3); /* only stage 2 events are checked */
        complete = 0; current = 4; entries[3].status = 2;
        CHECK(cr_stage_completion_step(&row, events, 2, NULL, 0, entries, 4, &complete, &current) == 0);
        entries[3].status = 1;
        CHECK(cr_stage_completion_step(&row, events, 2, NULL, 0, entries, 4, &complete, &current) == 1 && current == 4);
        CHECK(cr_stage_completion_step(&row, NULL, 1, NULL, 0, entries, 4, &complete, &current) == -1);
        complete = 0; row.index = 255; current = -1;
        CHECK(cr_stage_completion_step(&row, NULL, 0, NULL, 0, NULL, 0, &complete, &current) == 1 && current == 0);
    }
    printf("career_test: %d checks, %d failures\n", checks, fails);
    printf(fails ? "FAIL\n" : "PASS\n");
    return fails != 0;
}
