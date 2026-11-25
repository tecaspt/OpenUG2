/* career_test.c -- synthetic unit test for career.c (no retail data). */
#include "career.h"
#include "settings.h"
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
    mk(2, "S1_C", H_C, CD_UNLOCK_SCRIPTED, CD_CAT_INTRO,   1, 0, 100, 5);
    mk(3, "S1_U", H_D, CD_UNLOCK_URL,      CD_CAT_URL,     1, 1u << 16, 500, 20);   /* needs 1 stage win */
    mk(4, "S1_SPON", H_E, CD_UNLOCK_SPONSOR, CD_CAT_SPONSOR, 1, 0, 400, 15);
    mk(5, "S1_SUV", H_F, CD_UNLOCK_STAGE,  CD_CAT_WORLD,   1, 0, 999, 99);
    cd.race[5].suv = 1;
    mk(6, "S1_HID", H_G, CD_UNLOCK_STAGE,  CD_CAT_WORLD,   1, 0, 999, 99);
    cd.race[6].hidden = 1;
    mk(7, "S2_A", H_H, CD_UNLOCK_STAGE,    CD_CAT_WORLD,   2, 0, 600, 30);
    mk(8, "S2_B", H_I, CD_UNLOCK_STAGE,    CD_CAT_WORLD,   2, 0, 700, 35);
    cd.nrace = 9;
    cd.stage[0].index = 1; cd.stage[0].req_total = 2; cd.stage[0].req_url = 0;
    cd.stage[1].index = 2; cd.stage[1].req_total = 2; cd.stage[1].req_url = 1; cd.stage[1].nsponsors = 0;
    cd.nstage = 2;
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
    CHECK(n == 1 && list[0] == 0);                   /* SCRIPTED optional race in stage 0; DDAY events never listed */
    CHECK(cr_shop_open(&s, &cd, 0) && cr_shop_open(&s, &cd, 1) && !cr_shop_open(&s, &cd, 2) && cr_shop_open(&s, &cd, 3));
    CHECK(!cr_shop_open(&s, &cd, -1) && !cr_shop_open(&s, &cd, 9));
    CHECK(cr_shop_hit(&s, &cd, 105, 5) == 0 && cr_shop_hit(&s, &cd, 220, 20) == 1);
    CHECK(cr_shop_hit(&s, &cd, 305, 5) == -1 && cr_shop_hit(&s, &cd, 405, 5) == 3 && cr_shop_hit(&s, &cd, 50, 50) == -1);
    /* lot inventory, region A */
    n = cr_lot_list(&s, &cd, inst, 4, lot, 16);
    CHECK(n == 2 && !strcmp(lot[0].name, "STARTER1") && !strcmp(lot[1].name, "CAR_V"));
    CHECK(lot[0].starter && lot[1].starter && !lot[0].owned && lot[0].price == 0 && cr_rule_car_price(&cd, "CAR_V") == 0);
    CHECK(cr_lot_list(&s, &cd, inst, 4, lot, 1) == 1);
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
    /* second car: one slot, replaced */
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "CAR_V", &o) == CR_LOT_OK && o.first_win == 0 && o.stage_after == 1);
    CHECK(s.nowned == 1 && !strcmp(s.owned[0], "CAR_V") && !strcmp(s.car, "CAR_V"));
    /* unlock race won -> CAR_U and CAR_W on sale (region A) */
    s.stage = 5;   /* shop 0x9103 opens at stage 5 */
    r = res(H_URL, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    n = cr_lot_list(&s, &cd, inst, 4, lot, 16);
    CHECK(n == 4 && lot_has(lot, n, "CAR_U") >= 0 && !lot[lot_has(lot, n, "CAR_U")].starter);
    CHECK(cr_lot_buy(&s, &cd, inst, 4, "CAR_W", &o) == CR_LOT_OK && !strcmp(s.car, "CAR_W"));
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
    if (a->mag_mask != b->mag_mask || a->dvd_mask != b->dvd_mask || a->stars != b->stars) return 0;
    for (i = 0; i < a->nowned; i++) {
        if (strcmp(a->owned[i], b->owned[i]) || memcmp(&a->config[i], &b->config[i], sizeof a->config[i]) ||
            memcmp(a->perf[i], b->perf[i], sizeof a->perf[i]) || memcmp(a->paint[i], b->paint[i], sizeof a->paint[i]) ||
            memcmp(a->vinyl[i], b->vinyl[i], sizeof a->vinyl[i])) return 0;
    }
    for (i = 0; i < a->nrec; i++)
        if (a->rec[i].hash != b->rec[i].hash || a->rec[i].best_place != b->rec[i].best_place ||
            a->rec[i].flags != b->rec[i].flags || a->rec[i].attempts != b->rec[i].attempts) return 0;
    return 1;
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
    pd.perf_comp[15] = (CdPerfComp){ .valid = 1, .cat = 3, .lvl = 1, .price = 500,  .axis = { 0.1f, -1, -1, -1 }, .excl = { -1, -1, -1, -1, -1 } };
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
    CHECK(cr_perf_price(&s, &pd, 3, 1, -1) == 675);     /* (500 + 250) * 0.9 */
    CHECK(cr_perf_price(&s, &pd, 3, 1, 16) == 250 && cr_perf_price(&s, &pd, 3, 1, 19) == -1);
    s.bank = 600;
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_E_FUNDS && paid == 0 && s.bank == 600);
    CHECK(cr_perf_buy(&s, &pd, 2, 3, 1, 16, &paid) == CR_PERF_E_ARG);    /* body shop does not sell engines */
    CHECK(cr_perf_buy(&s, &pd, 1, 3, 1, 16, &paid) == CR_PERF_E_ARG);    /* shop not open yet */
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, 16, &paid) == CR_PERF_OK && paid == 250 && s.bank == 350 && cr_perf_owned(&s, 16));
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, 16, &paid) == CR_PERF_E_OWNED);
    CHECK(cr_perf_price(&s, &pd, 3, 1, -1) == 450);     /* only comp 15 left: 500 * 0.9 */
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_E_FUNDS && s.bank == 350);
    s.bank = 450;
    CHECK(cr_perf_buy(&s, &pd, 0, 3, 1, -1, &paid) == CR_PERF_OK && paid == 450 && s.bank == 0);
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
    s.stage = 4;
    CHECK(cr_unlock_ok(&s, &pd, 1, 2) && cr_unlock_ok(&s, &pd, 1, 3));   /* past stage 3; gated shop open */
    CHECK(cr_perf_level_of(0.33f) == 1 && cr_perf_level_of(0.66f) == 2 && cr_perf_level_of(0.1f) == 0);

    /* paint: two gloss colours (L1, open from start via id 76), one pearl (L3, gated on shop 0x9002) */
    pd.shop[3].hash = 0x9004; pd.shop[3].type = CD_SHOP_PAINT; pd.shop[3].open_stage = 0; pd.nshop = 4;
    pd.paint[0] = (CdPaint){ .key = 0xA1, .group = CD_PAINT_GLOSS, .level = 1, .rgb = { 10, 20, 30 } };
    pd.paint[1] = (CdPaint){ .key = 0xA2, .group = CD_PAINT_GLOSS, .level = 1, .rgb = { 40, 50, 60 } };
    pd.paint[2] = (CdPaint){ .key = 0xA3, .group = CD_PAINT_PEARL, .level = 3 };
    pd.paint[3] = (CdPaint){ .key = 0xA4, .group = CD_PAINT_RIM, .level = 1 };
    pd.npaint = 4;
    pd.ulk[1].id = 76;
    pd.ulk[1].l[0] = (CdUnlockLvl){ 0, 25, CD_ULK_START, 1, 0 };
    pd.ulk[1].l[1] = (CdUnlockLvl){ 0, 60, CD_ULK_START, 2, 0 };
    pd.ulk[1].l[2] = (CdUnlockLvl){ 0, 100, CD_ULK_SHOP, 3, 0x9009 };   /* shop that does not exist: never */
    pd.nulk = 2;
    CHECK(cr_paint_slot(CD_PAINT_METAL) == 0 && cr_paint_slot(CD_PAINT_RIM) == 1 && cr_paint_slot(99) == -1);
    CHECK(cr_paint_unlock_id(CD_PAINT_CALIPER) == 79 && cr_paint_unlock_id(CD_PAINT_PEARL) == 76);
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
    CHECK(cr_sms_deliver(&t,&cd,-1,0,1)==2 && t.sms_ready && !cr_sms_unread(&t));
    cr_new(&s,&cd,"CAR_X");
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==1 && s.sms[0].hash==456);
    CHECK(cr_sms_deliver(&s,&cd,-1,9,0)==0);
    CHECK(cr_sms_deliver(&s,&cd,-1,10,0)==1 && s.sms[1].hash==123);
    s.rec[0].hash=H_A; s.rec[0].flags=CR_REC_WON; s.nrec=1;
    CHECK(cr_sms_deliver(&s,&cd,-1,10,0)==1 && s.sms[2].hash==789);
    CHECK(cr_sms_deliver(&s,&cd,-1,1000,0)==0);
    /* Car messages follow actual regional URL unlock groups, independently of
     * sponsor wins. Two cars in one event must not consume two ordinals. */
    memset(&cd,0,sizeof cd);
    mk(0,"S2_URL_3",H_A,CD_UNLOCK_STAGE,CD_CAT_URL,2,0,0,0);
    mk(1,"S2_URL_1",H_B,CD_UNLOCK_STAGE,CD_CAT_URL,2,0,0,0);
    mk(2,"S2_URL_2",H_C,CD_UNLOCK_STAGE,CD_CAT_URL,2,0,0,0);cd.nrace=3;
    cd.nunlock=4;
    cd.unlock[0].race[0]=H_A;cd.unlock[1].race[0]=H_B;
    cd.unlock[2].race[0]=H_B;cd.unlock[3].race[0]=H_C;
    cd.unlock[0].race[1]=H_C;cd.unlock[1].race[1]=H_A;
    cd.nsms=3;
    for(int j=0;j<3;j++) {
        snprintf(cd.sms[j].name,sizeof cd.sms[j].name,"SMS_CAR_UNLOCK_%d",j+1);
        cd.sms[j].name_hash=800+j;cd.sms[j].kind=CD_SMS_MSG;cd.sms[j].arg=0x20001+j;
    }
    cr_new(&s,&cd,"CAR_X");s.stage=2;s.region=0;
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==0);
    s.nrec=1;s.rec[0].hash=H_B;s.rec[0].flags=CR_REC_WON;
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==1 && s.sms[0].hash==800);
    CHECK(s.won==0 && cr_sms_deliver(&s,&cd,-1,0,0)==0);
    s.nrec=2;s.rec[1].hash=H_A;s.rec[1].flags=CR_REC_WON;
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==1 && s.sms[1].hash==802);
    s.nrec=3;s.rec[2].hash=H_C;s.rec[2].flags=CR_REC_WON;
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==1 && s.sms[2].hash==801);
    cr_new(&s,&cd,"CAR_X");s.stage=2;s.region=1;
    s.nrec=1;s.rec[0].hash=H_B;s.rec[0].flags=CR_REC_WON;
    CHECK(cr_sms_deliver(&s,&cd,-1,0,0)==0); /* region B does not unlock cars at URL 1 */
    s.nrec=2;s.rec[1].hash=H_C;s.rec[1].flags=CR_REC_WON;
    CHECK(cr_sms_deliver(&s,&cd,-1,0,1)==1 && s.sms[0].hash==800 && !cr_sms_unread(&s));
}

/* ---- career status: covers, star rating, req_dvd gate, progress (docs/parity/CAREER-STATUS.md) ---- */

/* Synthetic tables shaped like the retail ones: world races laid out CV_PER_STAGE per stage across stages
 * 1..5, and the real req_dvd sequence (0x34A18 +0x2F) of 0,0,1,2,3,4 over stages 0..5. A race can only be won
 * once, so the per-stage count caps how many career world wins a stage can contribute - it has to exceed the
 * 27 the last stage-4 cover wants and the 34 the last stage-5 row wants, minus what earlier stages give. */
#define CV_PER_STAGE 12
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
}
/* Wins are planted as records; races are laid out CV_PER_STAGE per stage (race i is stage i/CV_PER_STAGE + 1),
 * so a stage's races are a contiguous slice and a stage can never show more wins than it has races - exactly
 * as in the retail tables. plant_stage(s, st, n) wins the first n races of stage st and keeps whatever records
 * are already planted, so a career can sweep stage 1 and then race in stage 2 the way the real tables allow. */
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

    /* star rating: no car / stock car / paint slots / maxed performance */
    memset(&s, 0, sizeof s);
    CHECK(cr_star_rating(&s, &d) == 1);            /* nothing owned */
    s.nowned = 1; s.active = 0; strcpy(s.owned[0], "240SX");
    CHECK(cr_star_rating(&s, &d) == 1);            /* stock */
    s.active = 4;
    CHECK(cr_star_rating(&s, &d) == 1);            /* inconsistent active index falls back to 1 */
    s.active = 0;
    /* one point per installed paint slot; thresholds 0,2,4,6,8,11,... */
    s.paint[0][1] = 7;                       CHECK(cr_star_rating(&s, &d) == 1);   /* 1 point < the 2-star 2 */
    s.paint[0][2] = 7;                       CHECK(cr_star_rating(&s, &d) == 2);   /* 2 */
    s.paint[0][3] = 7; s.paint[0][4] = 7;    CHECK(cr_star_rating(&s, &d) == 3);   /* 4 */
    s.paint[0][5] = 7;                       CHECK(cr_star_rating(&s, &d) == 3);   /* 5 */
    s.paint[0][0] = 7;                       CHECK(cr_star_rating(&s, &d) == 4);   /* 6; body paint counts */
    CHECK(cr_star_rating(&s, NULL) == 4);          /* cd NULL: paints alone still rate the car */
    {
        /* A component table that maxes every category. Scoped so the later cover assertions run against
         * the stock tables again. */
        static CareerData maxed;
        build_cover_data(&maxed);
        for (i = 0; i < CD_PERF_COMPS; i++) {
            maxed.perf_comp[i].valid = 1; maxed.perf_comp[i].cat = (uint8_t)(i % CD_PERF_CATS);
            maxed.perf_comp[i].axis[0] = 1.0f;
        }
        maxed.nperf_comp = CD_PERF_COMPS;
        for (i = 0; i < CD_PERF_COMPS; i++) s.perf[0][i >> 5] |= 1u << (i & 31);
        CHECK(cr_perf_owned(&s, 0) && cr_perf_owned(&s, CD_PERF_COMPS - 1));
        CHECK(cr_star_rating(&s, &maxed) == CR_STARS_MAX);   /* 6 paints + 10 maxed cats -> 10 */
        memset(s.perf, 0, sizeof s.perf);
        CHECK(cr_star_rating(&s, &maxed) == 4);              /* performance drops out with the parts */
    }
    memset(s.paint, 0, sizeof s.paint);

    /* magazine covers follow the world-win count and the stage the career reached */
    memset(&s, 0, sizeof s);
    s.started = 1; s.stage = 2; s.nowned = 1; s.active = 0; strcpy(s.owned[0], "240SX");
    CHECK(cr_world_wins_total(&s, &d) == 0);
    CHECK(cr_covers_sync(&s, &d) == 1 && s.mag_mask == 0 && s.dvd_mask == 1 && s.stars == 1);   /* the 1-star DVD only */
    CHECK(cr_dvd_count(&s) == 1 && cr_mag_count(&s) == 0);
    plant_stage(&s, 1, 4);                              /* 4 world wins, all inside stage 1 */
    CHECK(cr_world_wins_total(&s, &d) == 4 && cr_world_wins_stage(&s, &d, 1) == 4);
    CHECK(cr_covers_sync(&s, &d) == 2 && cr_mag_won(&s, 0) && !cr_mag_won(&s, 1));
    plant_stage(&s, 1, CV_PER_STAGE);                   /* stage 1 swept: 12 career world wins */
    cr_covers_sync(&s, &d);
    CHECK(cr_mag_count(&s) == 2);                       /* both stage-2 covers */
    plant_stage(&s, 2, 6);                              /* 18 career wins */
    CHECK(cr_world_wins_total(&s, &d) == 18 && cr_world_wins_stage(&s, &d, 2) == 6);
    cr_covers_sync(&s, &d);
    CHECK(cr_mag_count(&s) == 2);                       /* stage-3 covers stay locked below stage 3 */
    s.stage = 3;
    cr_covers_sync(&s, &d);
    CHECK(cr_mag_count(&s) == 6 && cr_mag_won(&s, 5) && !cr_mag_won(&s, 6));   /* 18 wins: (3,18) yes, (4,3) needs stage 4 */
    CHECK(cr_covers_sync(&s, &d) == 7 && cr_dvd_count(&s) == 1);   /* 6 magazines + the 1-star DVD */
    plant_stage(&s, 3, 12);                             /* 30 career wins */
    s.stage = 4;
    cr_covers_sync(&s, &d);
    CHECK(cr_world_wins_total(&s, &d) == 30 && cr_mag_count(&s) == 12);   /* through (4,27); (4,32) wants 32+ */
    plant_stage(&s, 4, 2);                              /* 32 */
    cr_covers_sync(&s, &d);
    CHECK(cr_world_wins_total(&s, &d) == 32 && cr_mag_count(&s) == 12);   /* (4,27) reached */
    plant_stage(&s, 4, 4);                              /* 34 career wins */
    s.stage = 5;
    cr_covers_sync(&s, &d);
    CHECK(cr_world_wins_total(&s, &d) == 34 && cr_mag_count(&s) == CR_MAG_COVERS);
    CHECK(s.mag_mask == (1u << CR_MAG_COVERS) - 1u);    /* the last row is exactly the 34th career win */

    /* the pool cap is the cumulative req_dvd, matching the award rows' star levels */
    CHECK(cr_dvd_cap_stage(&d, 0) == 0 && cr_dvd_cap_stage(&d, 1) == 0);
    CHECK(cr_dvd_cap_stage(&d, 2) == 1 && cr_dvd_cap_stage(&d, 3) == 3);
    CHECK(cr_dvd_cap_stage(&d, 4) == 6 && cr_dvd_cap_stage(&d, 5) == 10);
    CHECK(cr_dvd_cap_stage(&d, 9) == 0);
    /* req_dvd == 0 never gates; a stage with req_dvd > 0 does */
    CHECK(cr_dvd_covers_met(&s, &d, 0) == 1 && cr_dvd_covers_met(&s, &d, 1) == 1);
    memset(s.paint, 0, sizeof s.paint);                          /* a stock car is 1 star */
    CHECK(cr_star_rating(&s, &d) == 1);
    CHECK(cr_dvd_covers_met(&s, &d, 2) == 1 && cr_dvd_covers_met(&s, &d, 3) == 0);   /* cap 1 vs cap 3 */
    s.paint[0][0] = 3; s.paint[0][1] = 3; s.paint[0][2] = 3; s.paint[0][3] = 3;
    s.paint[0][4] = 3;                                           /* 5 points -> 3 stars */
    CHECK(cr_star_rating(&s, &d) == 3);
    CHECK(cr_dvd_covers_met(&s, &d, 3) == 1 && cr_dvd_covers_met(&s, &d, 4) == 0);   /* cap 3 vs cap 6 */
    CHECK(cr_dvd_covers_met(&s, &d, 5) == 0);                    /* stage 5 wants all 10 */
    CHECK(cr_dvd_covers_met(NULL, &d, 2) == 1 && cr_dvd_covers_met(&s, NULL, 2) == 1);

    /* the stage gate itself: the same wins pass or fail purely on the car's star level */
    memset(&s, 0, sizeof s);
    s.started = 1; s.stage = 3; s.nowned = 1; s.active = 0; strcpy(s.owned[0], "240SX"); strcpy(s.car, "240SX");
    plant_stage(&s, 3, 2);                                       /* req_total 2 met, req_url 0 */
    CHECK(cr_stage_complete(&s, &d) == 0);                       /* stage 3 wants 3 stars, car has 1 */
    s.stage = 2;
    plant_stage(&s, 2, 2);
    CHECK(cr_stage_complete(&s, &d) == 1);                       /* stage 2 wants 1 star: met by a stock car */
    s.stage = 3;
    s.paint[0][0] = 3; s.paint[0][1] = 3; s.paint[0][2] = 3; s.paint[0][3] = 3; s.paint[0][4] = 3;
    CHECK(cr_star_rating(&s, &d) == 3);                          /* 5 points clears the 3-star threshold of 4 */
    CHECK(cr_stage_complete(&s, &d) == 1);
    /* and through cr_apply: the star level, not just the win count, releases the stage */
    {
        CrResult r; CrOutcome o;
        memset(&s, 0, sizeof s);
        s.started = 1; s.stage = 2; s.nowned = 1; s.active = 0;
        strcpy(s.owned[0], "240SX"); strcpy(s.car, "240SX");
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(CV_PER_STAGE); r.place = 1;   /* a stage-2 race */
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 2);
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(CV_PER_STAGE + 1); r.place = 1;
        /* req_total 2 met, and stage 2's req_dvd of 1 is covered by a 1-star car: the stage releases. */
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 3);
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(2 * CV_PER_STAGE); r.place = 1;
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 3);   /* stage 3: wins met, 3 stars not */
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(2 * CV_PER_STAGE + 1); r.place = 1;
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 3);   /* req_total met, still 1 star */
        s.paint[0][0] = 3; s.paint[0][1] = 3; s.paint[0][2] = 3; s.paint[0][3] = 3; s.paint[0][4] = 3;
        CHECK(cr_star_rating(&s, &d) == 3);                                  /* now the car carries stage 3 */
        memset(&r, 0, sizeof r); r.race_hash = cv_hash(2 * CV_PER_STAGE); r.place = 1;   /* re-run a won race: an attempt */
        CHECK(cr_apply(&s, &d, &r, NULL, NULL, &o) == 1 && s.stage == 4);    /* the gate released it */
        CHECK(cr_mag_count(&s) >= 2 && cr_dvd_count(&s) == 3);               /* stage-2 covers banked, 3-star DVDs too */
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
    s.stage = 5; plant_stage(&s, 1, 8); plant_stage(&s, 2, 4);
    s.entered = 20; s.won = 12; s.bank = 5000;
    s.paint[0][0] = 3; s.paint[0][1] = 3; s.paint[0][2] = 3; s.paint[0][3] = 3; s.paint[0][4] = 3;
    cr_covers_sync(&s, &d);
    CHECK(s.mag_mask != 0 && s.dvd_mask != 0 && s.stars == 3);
    n = cr_serialize(&s, buf, sizeof buf);
    CHECK(n != 0);
    memset(&t, 0xAA, sizeof t);
    CHECK(cr_parse(&t, buf, n) == ST_OK);
    CHECK(t.mag_mask == s.mag_mask && t.dvd_mask == s.dvd_mask && t.stars == s.stars);
    CHECK(state_eq(&s, &t));
    /* A save from before schema 7 stores no TLV 11. Rewriting the container with that block dropped and the
     * schema stamped back to 5 must still load, and cr_load_sync() must hand back the covers the records
     * already earned - that is the old-save migration. */
    {
        char root[96], path[192];
        static const char *base = "build/career_test_cv_XXXXXX";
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
            CHECK(found == 1);                       /* schema 7 always writes TLV 11 */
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
        /* the plain load plus an explicit sync reaches the same state as the schema-7 save */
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
    data.stage[0].req_total = 4; data.stage[0].req_sponsor = 3; data.stage[0].req_url = 1;
    data.stage[1].index = 3; data.stage[1].req_total = 20;
    data.nsponsor = 3;
    for (int i = 0; i < 3; i++) {
        strcpy(data.sponsor[i].name, "CONTRACT"); data.sponsor[i].hash = 1001+i;
        data.sponsor[i].signing = 1275; data.sponsor[i].url_bonus = 900;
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
    state.rep = 150; state.entered = 2;
    CHECK(cr_sponsor_eligible(&state, &data, 1));
    CHECK(cr_sponsor_choose(&state, &data, 0));
    CHECK(state.bank == 1275 && cr_sponsor_current(&state, &data) == 0);
    CHECK(!cr_sponsor_choose(&state, &data, 1) && state.bank == 1275);
    CHECK(!cr_sponsor_pending(&state, &data));
    CHECK(cr_available(&state, &data, 0) && cr_available(&state, &data, 1));
    CHECK(!cr_available(&state, &data, 3)); /* only the three selected events */
    size_t length = cr_serialize(&state, bytes, sizeof bytes);
    CHECK(length && cr_parse(&loaded, bytes, length) == ST_OK);
    CHECK(loaded.sponsor[2] == 1001 && loaded.bank == 1275);
    CHECK(!cr_sponsor_choose(&loaded, &data, 0));
    CrResult result = {2005, 2, 4, 0, 0, 20};
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out));
    CHECK(!out.sponsor_bonus && state.bank == 1275);
    result.place = 1; result.failed = 1;
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out) && !out.sponsor_bonus);
    result.failed = 0; result.aborted = 1;
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out) && !out.sponsor_bonus);
    result.aborted = 0;
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out));
    CHECK(out.sponsor_bonus == 900 && out.reward.cash == 1900 && state.bank == 3175);
    CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out) && !out.sponsor_bonus && !out.reward.cash);
    for (int i = 0; i < 3; i++) {
        result.race_hash = 2001+i;
        CHECK(cr_apply(&state, &data, &result, NULL, NULL, &out));
        CHECK(!out.sponsor_bonus && out.reward.cash == 1000);
    }
    CHECK(state.stage == 3 && out.stage_after == 3 && state.bank == 6175);
    CHECK(state.sponsor[2] == 1001 && cr_sponsor_current(&state, &data) == -1);
    /* Previous schema has no selection and must offer a contract without phantom credit. */
    StContainerView view;
    CHECK(st_container_parse(bytes, length, &view) == ST_OK);
    uint8_t header[8], oldbody[16384]; memcpy(header, view.a, 8); header[4] = 5;
    memcpy(oldbody, view.b, view.size_b);
    size_t oldlength = st_container_build(bytes, sizeof bytes, header, 8, oldbody, view.size_b - 40 - 24);   /* drop TLV 9 (sponsors, 8+32) and the trailing TLV 11 (covers, 8+16) */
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

    /* name rules (no career data needed) */
    CHECK(cr_vinyl_design_colors("FLAME_005") == 3 && cr_vinyl_design_colors("SKYLINE_ART_F_1") == 1 &&
          cr_vinyl_design_colors("BENZ300SL_VINYL_HOOD_ART") == 3 && cr_vinyl_design_colors("HOOD_GOLF_001") == 3);
    CHECK(cr_vinyl_design_colors("TEAR_012A") == 3 && cr_vinyl_design_colors("") == -1 &&
          cr_vinyl_design_colors("FLAME.005") == -1 &&
          cr_vinyl_design_colors("bad-name") == -1 && cr_vinyl_design_colors(NULL) == -1);
    CHECK(cr_vinyl_color_channel("FLAME_005", 0) == 0 && cr_vinyl_color_channel("FLAME_005", 2) == 2);
    CHECK(cr_vinyl_color_channel("SKYLINE_ART_F_1", 0) == 0 && cr_vinyl_color_channel("SKYLINE_ART_F_1", 1) == -1 &&
          cr_vinyl_color_channel("SKYLINE_ART_F_1", 2) == -1 && cr_vinyl_color_channel("DEBUG_001", 0) == 0);
    CHECK(cr_vinyl_category("FLAME_005", NULL) == CR_VINYL_CAT_FLAMES);
    CHECK(cr_vinyl_category("STRIPE_MODERNS_001", NULL) == CR_VINYL_CAT_STRIPE);
    CHECK(cr_vinyl_category("MODERN_TEARS_010", NULL) == CR_VINYL_CAT_MODERN);   /* head token decides */
    CHECK(cr_vinyl_category("TEAR_LIGHTNG_LIQUIDS_002", NULL) == CR_VINYL_CAT_TEAR);
    CHECK(cr_vinyl_category("SKYLINE_ART_F_1", NULL) == CR_VINYL_CAT_ARTFACTORY && cr_vinyl_category("arts_9", NULL) == CR_VINYL_CAT_ARTFACTORY);
    CHECK(cr_vinyl_category("HOOD_GOLF_001", NULL) == CR_VINYL_CAT_HOODS);
    CHECK(cr_vinyl_category("TOP_NOSESUCKER_001", NULL) == CR_VINYL_CAT_AFTERMARKET && cr_vinyl_category("TOP_001", NULL) == CR_VINYL_CAT_TOP);
    CHECK(cr_vinyl_category("BODY_SKYLINE_002", NULL) == CR_VINYL_CAT_BODY);
    CHECK(cr_vinyl_category("UNIQUE_POOLBALL", NULL) == CR_VINYL_CAT_UNIQUE);
    CHECK(cr_vinyl_category("FLAG_CONTEST_003", NULL) == CR_VINYL_CAT_FLAG);
    CHECK(cr_vinyl_category("CONTEST_001", NULL) == CR_VINYL_CAT_CONTEST);
    CHECK(cr_vinyl_category("CHINGY_MEXIHAT", NULL) == CR_VINYL_CAT_MANUFACTURER &&
          cr_vinyl_category("TOP_STANZA_STANZA", NULL) == CR_VINYL_CAT_MANUFACTURER &&
          cr_vinyl_category("BENZ300SL_VINYL_HOOD_ART", NULL) == CR_VINYL_CAT_MANUFACTURER);
    CHECK(cr_vinyl_category("DEBUG_001", NULL) == -1 && cr_vinyl_category("", NULL) == -1 && cr_vinyl_category(NULL, NULL) == -1 &&
          cr_vinyl_category("bad-name", NULL) == -1);
    /* Real VINYLS.BIN names carry the car folder first (every one of GOLF's 1783 slots does), so
     * with no car argument the head token is "GOLF" and nothing categorises -- which silently sold
     * 63 designs instead of the car's set. These are the spellings the shop actually feeds it. */
    CHECK(cr_vinyl_category("GOLF_TEAR_002", "GOLF") == CR_VINYL_CAT_TEAR);
    CHECK(cr_vinyl_category("GOLF_FLAME_014", "GOLF") == CR_VINYL_CAT_FLAMES);
    CHECK(cr_vinyl_category("SKYLINE_WILD_059", "SKYLINE") == CR_VINYL_CAT_WILD);
    CHECK(cr_vinyl_category("GOLF_TOP_NOSESUCKER_001", "GOLF") == CR_VINYL_CAT_AFTERMARKET);
    CHECK(cr_vinyl_category("BENZ300SL_VINYL_HOOD_ART", "BENZ300SL") == CR_VINYL_CAT_MANUFACTURER);
    CHECK(cr_vinyl_category("GOLF_ART_F_10", "GOLF") == CR_VINYL_CAT_ARTFACTORY);
    /* The strip must be a whole leading segment, not a letter count: a car whose folder name is a
     * prefix of the family token has to keep categorising from the family. */
    CHECK(cr_vinyl_category("FLAME_005", "FL") == CR_VINYL_CAT_FLAMES);
    CHECK(cr_vinyl_category("FLAME_005", "GOLF") == CR_VINYL_CAT_FLAMES);   /* wrong car: no strip, no harm */
    CHECK(cr_vinyl_category("GOLF_TEAR_002", "") == -1);                    /* no car given: retail name cannot resolve */
    CHECK(cr_vinyl_category("GOLF_AD_BESTBUY", "GOLF") == -1 &&              /* not a sellable family */
          cr_vinyl_category("GOLF_NFSU2", "GOLF") == -1 &&
          cr_vinyl_category("GOLF_DEBUG_MASK", "GOLF") == -1);
    CHECK(cr_vinyl_hash("flame_005") == cr_vinyl_hash("FLAME_005"));   /* case-insensitive like cd_hash */

    /* shop data: one open paint shop, one perf shop, one closed paint shop; vinyl gates 80 (L1 start, $150) and
     * 83 (L1 never, L2 shop-gated, $400); colours: two open VINYL colours (L1/L2), one locked (L3), one gloss. */
    memset(&vd, 0, sizeof vd);
    vd.shop[0] = (CdShop){ .hash = 0x9101, .type = CD_SHOP_PAINT, .known = 1, .open_stage = 0 };
    vd.shop[1] = (CdShop){ .hash = 0x9102, .type = CD_SHOP_PERF, .known = 1, .open_stage = 0 };
    vd.shop[2] = (CdShop){ .hash = 0x9103, .type = CD_SHOP_PAINT, .known = 1, .open_stage = 5 };
    vd.nshop = 3;
    vd.ulk[0] = (CdUnlock){ .id = 76, .l = { { 0xFFFF, 25, CD_ULK_START, 1, 0 }, { 0xFFFF, 60, CD_ULK_START, 2, 0 },
                                             { 0xFFFF, 100, CD_ULK_NEVER, 3, 0 } } };
    vd.ulk[1] = (CdUnlock){ .id = 80, .l = { { 0xFFFF, 150, CD_ULK_START, 1, 0 }, { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 2, 0 },
                                             { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 3, 0 } } };
    vd.ulk[2] = (CdUnlock){ .id = 83, .l = { { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 1, 0 }, { 0xFFFF, 400, CD_ULK_SHOP, 2, 0x9103 },
                                             { 0xFFFF, 0xFFFF, CD_ULK_NEVER, 3, 0 } } };
    vd.nulk = 3;
    vd.paint[0] = (CdPaint){ .key = 0xC010, .group = CD_PAINT_VINYL, .level = 1, .name = "VINYL_A" };
    vd.paint[1] = (CdPaint){ .key = 0xC020, .group = CD_PAINT_VINYL, .level = 2, .name = "VINYL_B" };
    vd.paint[2] = (CdPaint){ .key = 0xC030, .group = CD_PAINT_VINYL, .level = 3, .name = "VINYL_C" };
    vd.paint[3] = (CdPaint){ .key = 0xC040, .group = CD_PAINT_GLOSS, .level = 1, .name = "GLOSS_A" };
    vd.npaint = 4;

    memset(&s, 0, sizeof s);
    s.started = 1; s.stage = 1; s.nowned = 1; s.active = 0;
    strcpy(s.owned[0], "SKYLINE"); strcpy(s.car, "SKYLINE"); s.bank = 1000;
    CHECK(cr_vinyl_shop_open(&s, &vd, 0) && !cr_vinyl_shop_open(&s, &vd, 1) && !cr_vinyl_shop_open(&s, &vd, 2) &&
          !cr_vinyl_shop_open(&s, &vd, 9));
    CHECK(cr_vinyl_open(&s, &vd, "FLAME_005", NULL) && !cr_vinyl_open(&s, &vd, "SKYLINE_ART_F_1", NULL) && !cr_vinyl_open(&s, &vd, "DEBUG_001", NULL));
    CHECK(cr_vinyl_price(&s, &vd, "FLAME_005", NULL) == 150 && cr_vinyl_price(&s, &vd, "SKYLINE_ART_F_1", NULL) == -1);

    /* validation errors first (no money moves) */
    c3[0] = 0xC010; c3[1] = 0; c3[2] = 0;
    CHECK(cr_vinyl_buy(&s, &vd, 1, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* perf shop */
    CHECK(cr_vinyl_buy(&s, &vd, 2, 0, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* closed */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 4, NULL, "FLAME_005", c3, &paid) == CR_PERF_E_ARG);                      /* layer */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "DEBUG_001", c3, &paid) == CR_PERF_E_ARG);                      /* not a design */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "SKYLINE_ART_F_1", c3, &paid) == CR_PERF_E_LOCKED);              /* tier 2 locked */
    CHECK(cr_vinyl_buy(&s, &vd, 0, 0, NULL, "SKYLINE_ART_F_1", c3, &paid) == CR_PERF_E_LOCKED);              /* tier 2 locked even with a valid colour */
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
    CHECK(cr_vinyl_buy(&s, &vd, 0, 1, NULL, "TOP_CIRCUIT_001", c3, &paid) == CR_PERF_E_LOCKED);
    s.stage = 5;   /* shop 0x9103 opens at stage 5 */
    CHECK(cr_vinyl_open(&s, &vd, "TOP_CIRCUIT_001", NULL) && cr_vinyl_open(&s, &vd, "HOOD_SKYLINE_001", NULL));
    c3[0] = 0xC010; c3[1] = 0xC020; c3[2] = 0;
    s.bank = 1100;
    CHECK(cr_vinyl_buy(&s, &vd, 0, 1, NULL, "TOP_CIRCUIT_001", c3, &paid) == CR_PERF_OK && paid == 400 && s.bank == 700);
    CHECK(cr_vinyl_buy(&s, &vd, 0, 3, NULL, "HOOD_SKYLINE_001", c3, &paid) == CR_PERF_OK && paid == 400 && s.bank == 300);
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

int main(void)
{
    static CareerState s, s2, s3;
    static uint8_t buf[16384], bad[16384];
    CrOutcome o;
    CrResult r;
    int cnt = 0, list[CD_MAX_RACES], n, i;
    size_t len;
    char root[256], prof[300], path[400];

    test_sms();
    test_perf();
    test_vinyl();
    build_data();
    cr_new(&s, &cd, "CAR_X");
    CHECK(s.started && s.stage == 1 && s.intro_done && s.bank == 0);
    CHECK(strcmp(s.car, "CAR_X") == 0);
    n = cr_list(&s, &cd, list, CD_MAX_RACES);
    CHECK(n == 3 && list[0] == 0 && list[1] == 1 && list[2] == 2);
    CHECK(cr_list(&s, &cd, list, 2) == 2);
    CHECK(!cr_available(&s, &cd, 3) && !cr_available(&s, &cd, 4) && !cr_available(&s, &cd, 5) && !cr_available(&s, &cd, 6));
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
    CHECK(o.first_win == 1 && o.reward.cash == 250 && o.reward.rep == 10 && o.stage_before == 1 && o.stage_after == 1);
    CHECK(s.bank == 250 && s.rep == 10 && s.won == 1 && s.entered == 1 && s.nrec == 1);
    CHECK(s.rec[0].hash == H_A && s.rec[0].best_place == 1 && s.rec[0].attempts == 1);
    CHECK(s.rec[0].flags == (CR_REC_WON | CR_REC_PAID));
    CHECK(!listed(&s, 0) && listed(&s, 1));
    CHECK(cr_zone_hit(&s, &cd, 5, 5) == -1);            /* won race hidden */
    CHECK(cr_available(&s, &cd, 3) == 1);               /* URL race unlocked by 1 win */
    CHECK(cr_stage_wins(&s, &cd, 1) == 1 && !cr_stage_complete(&s, &cd));
    /* repeat win pays nothing */
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(o.first_win == 0 && o.reward.cash == 0 && s.bank == 250 && s.rep == 10 && s.won == 1 && s.rec[0].attempts == 2);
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

    /* stage advance: s has won H_A; win H_B -> req_total 2 met -> stage 2 */
    r = res(H_B, 1, 0, 0);
    CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(o.stage_before == 1 && o.stage_after == 2 && s.stage == 2);
    CHECK(listed(&s, 7) && listed(&s, 8) && !listed(&s, 0) && !listed(&s, 1) && !listed(&s, 3));
    CHECK(cr_zone_hit(&s, &cd, 205, 205) == 7);
    /* stage 2 needs a URL win and total 2; no stage 3 exists -> stays */
    r = res(H_H, 1, 0, 0); CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    r = res(H_I, 1, 0, 0); CHECK(cr_apply(&s, &cd, &r, NULL, NULL, &o) == 1);
    CHECK(s.stage == 2 && cr_stage_complete(&s, &cd) == 0);   /* req_url 1 unmet */

    /* files */
    {
        const char *tmpbase = "build/career_test_XXXXXX";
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
        /* cleanup */
        snprintf(path, sizeof path, "%s/ALICE/%s", root, CR_FILE_NAME); remove(path);
        snprintf(path, sizeof path, "%s/BOB/%s", root, CR_FILE_NAME); remove(path);
        snprintf(path, sizeof path, "%s/ALICE", root); rmdir(path);
        snprintf(path, sizeof path, "%s/BOB", root); rmdir(path);
        rmdir(root);
    }

    test_covers();
    test_sponsors();
    test_lot();
    test_save2();
    test_save3();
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
    CHECK(cr_rule_part_price(&cd, 3, N2_PART_AUDIO, 101) == 0);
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
        CHECK(!cr_available(&s, &rd, 4));
        rd.race[4].hidden = 0;
        CHECK(cr_available(&s, &rd, 4));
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
        n = cr_list(&s, &rd, list, CD_MAX_RACES);   /* cr_list walks the table in order */
        CHECK(n == 2 && list[0] == 0 && list[1] == 1);   /* the scripted rows and the drive stay off the map */
        CHECK(cr_intro_race(&s, &rd) == 4);      /* a retry stays open, not a dead end */
        len = cr_serialize(&s, buf, sizeof buf);
        CHECK(len && cr_parse(&s2, buf, len) == ST_OK && state_eq(&s, &s2));
        /* Buying the starter car is what hands the loan back: the purchased car replaces it and is owned. */
        CHECK(cr_lot_buy(&s, &rd, intro_inst, 3, "CAR_V", &o) == CR_LOT_OK);
        CHECK(!strcmp(s.car, "CAR_V") && s.nowned == 1 && cr_owns(&s, "CAR_V") && !cr_owns(&s, "350Z"));
        CHECK(cr_objective(&s, &rd) == 2);               /* lot objective closed, crib now live */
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

    printf("career_test: %d checks, %d failures\n", checks, fails);
    printf(fails ? "FAIL\n" : "PASS\n");
    return fails != 0;
}
