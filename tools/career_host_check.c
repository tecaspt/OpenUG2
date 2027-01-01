/* career_host_check -- drives a new career through Stage 0 (car lot, crib) and Stage 1 via career_host.h on the
 * installed data (M6). Usage: career_host_check DATAROOT TMPDIR. Exit 0 ok, 1 failure, 77 data missing (SKIP).
 * The game catalogue is a small stand-in (event id -> region; cars scanned from DATAROOT/CARS like gcat_build) so this
 * check does not link the world code; the in-game scenario covers the real catalogue. Prints no retail bytes beyond
 * names and counts. */
#include "career_host.h"
#include "settings.h"
#include "drive_stage1.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void loan_aero_check(CareerHost *ch)
{
    char path[512];
    snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", ch->dataroot);
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL, "loan aero car data available");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    rewind(f);
    unsigned char *data = length > 0 ? malloc((size_t)length) : NULL;
    int ok = data && fread(data, 1, (size_t)length, f) == (size_t)length;
    fclose(f);
    CHECK(ok, "loan aero car data read");
    if (!ok) { free(data); return; }

    /* Preset physics consumes installed flags directly (0x6373d6), unlike
     * the visual rebuild used for an owned car (0x639a92-0x639ba7). */
    float u[CD_PERF_CATS][4];
    static CareerState loan;
    uint32_t mask[3] = {0};
    CHECK(ch_physics_performance(ch, "350Z", &loan, mask) == &loan, "physics selects the loan state");
    CHECK(!memcmp(mask, loan.perf[0], sizeof mask), "loan physics preserves the installed component mask");
    cr_perf_mask_fraction(&ch->cd, mask, u);
    CHECK(fabsf(u[9][0] - .66f) < 1e-6f && fabsf(u[9][1] - .66f) < 1e-6f,
          "loan aero fractions %.6f %.6f", u[9][0], u[9][1]);
    DrvUpgrade up = {.aero_front = u[9][0], .aero_rear = u[9][1]};
    ResCar stock = {0}, upgraded = {0};
    CHECK(stage2_car_read(data, length, "350Z", &stock) &&
          stage2_car_read_upgraded(data, length, "350Z", &up, &upgraded), "loan aero physics read");
    CHECK(fabsf(stock.front - .145f) < 1e-6f && fabsf(stock.rear - .150f) < 1e-6f &&
          fabsf(upgraded.front - .17107f) < 1e-6f && fabsf(upgraded.rear - .19455f) < 1e-6f,
          "loan downforce %.6f/%.6f -> %.6f/%.6f", stock.front, stock.rear, upgraded.front, upgraded.rear);

    static CareerState before;
    before = ch->st;
    int intro = ch->intro;
    ch->intro = 0;
    cr_new(&ch->st, &ch->cd, "350Z");
    CHECK(ch_physics_performance(ch, "350Z", &loan, mask) == &ch->st, "physics selects the owned state");
    cr_perf_mask_fraction(&ch->cd, mask, u);
    CHECK(u[9][0] == 0 && u[9][1] == 0, "owned stock aero stays zero");
    up = (DrvUpgrade){.aero_front = u[9][0], .aero_rear = u[9][1]};
    CHECK(stage2_car_read_upgraded(data, length, "350Z", &up, &upgraded) &&
          upgraded.front == stock.front && upgraded.rear == stock.rear, "owned stock downforce unchanged");
    /* A package mask must still yield to the stock visual parts on an owned
     * car: retail clears and rebuilds category 9 at 0x639b44-0x639ba7. */
    memcpy(ch->st.perf[0], loan.perf[0], sizeof mask);
    CHECK(ch_physics_performance(ch, "350Z", &loan, mask) == &ch->st,
          "owned package mask still selects owned physics");
    cr_perf_mask_fraction(&ch->cd, mask, u);
    CHECK(u[9][0] == 0 && u[9][1] == 0, "owned stock visuals still replace package aero");
    ch->st = before;
    ch->intro = intro;
    free(data);
}

static void add_ev(GameCatalog *c, int id, const char *reg)
{
    GcEvent *e = &c->ev[c->nev++];
    memset(e, 0, sizeof *e); e->id = id; snprintf(e->region, sizeof e->region, "%s", reg);
}

/* gcat_build's car list: CARS/<name>/GEOMETRY.BIN, not a parts folder; traffic = empty TEXTURES.BIN */
static void add_cars(GameCatalog *c, const char *root)
{
    static const char *const parts[] = { "AUDIO", "BRAKES", "EXHAUST", "PLATES", "ROOF", "WHEELS", "SPOILER",
        "SPOILER_HATCH", "SPOILER_SUV", "MIRRORS_BODY", "MIRRORS_HUMMER", "MIRRORS_POST", "MIRRORS_SUV" };
    char p[1100];
    snprintf(p, sizeof p, "%s/CARS", root);
    DIR *d = opendir(p);
    struct dirent *e;
    while (d && (e = readdir(d)) && c->ncar < 64) {
        struct stat g, t;
        char q[1400];
        unsigned k;
        if (e->d_name[0] == '.' || strlen(e->d_name) > 31) continue;
        for (k = 0; k < sizeof parts / sizeof parts[0]; k++) if (!strcmp(e->d_name, parts[k])) break;
        if (k < sizeof parts / sizeof parts[0]) continue;
        snprintf(q, sizeof q, "%s/%s/GEOMETRY.BIN", p, e->d_name);
        if (stat(q, &g) != 0) continue;
        snprintf(q, sizeof q, "%s/%s/TEXTURES.BIN", p, e->d_name);
        GcCar *car = &c->car[c->ncar++];
        memcpy(car->name, e->d_name, strlen(e->d_name) + 1);
        car->traffic = stat(q, &t) == 0 && t.st_size == 0;
    }
    if (d) closedir(d);
}

static int marker_of(const CareerHost *ch, const char *name, float *x, float *y)
{
    uint32_t h = 0xFFFFFFFFu;
    for (const char *q = name; *q; q++) h = h * 33u + (uint8_t)*q;
    int m = cd_find_marker(&ch->cd, h);
    if (m < 0) return 0;
    *x = ch->cd.marker[m].x; *y = ch->cd.marker[m].y;
    return 1;
}

static int zone_of(const CareerHost *ch, int race, float *x, float *y)
{
    int z = cd_find_zone(&ch->cd, ch->cd.race[race].locator_hash);
    if (z < 0) return 0;
    const CdZone *q = &ch->cd.zone[z];
    *x = 0.25f * (q->poly[0][0] + q->poly[1][0] + q->poly[2][0] + q->poly[3][0]);
    *y = 0.25f * (q->poly[0][1] + q->poly[1][1] + q->poly[2][1] + q->poly[3][1]);
    return 1;
}

/* Centre of the free-roam locator zone with this hash (the same mean of the four corners cd_parse_zones uses). */
static int zone_centre_of(const CareerHost *ch, uint32_t zone_hash, float *x, float *y)
{
    int z = cd_find_zone(&ch->cd, zone_hash);
    if (z < 0) return 0;
    *x = ch->cd.zone[z].cx; *y = ch->cd.zone[z].cy;
    return 1;
}

typedef struct {
    CareerHost *host;
    const CareerState *before;
    const char *car;
    int price, calls, valid, succeed;
} LotPreparation;

static int prepare_lot(void *ctx, const CareerState *proposed, int index)
{
    LotPreparation *p = ctx;
    p->calls++;
    p->valid = index == 1 && !memcmp(&p->host->st, p->before, sizeof *p->before) &&
               proposed->bank == p->before->bank - p->price &&
               proposed->nowned == p->before->nowned + 1 &&
               cr_owns(proposed, p->car) && !strcmp(proposed->car, p->car);
    return p->succeed;
}

typedef struct {
    CareerHost *host;
    const CareerState *expected;
    int calls, index, state_ok, succeed;
} LotRestore;

static int prepare_restore(void *ctx, const CareerState *current, int index)
{
    LotRestore *p = ctx;
    p->calls++;
    p->index = index;
    p->state_ok = current == &p->host->st && !memcmp(current, p->expected, sizeof *current);
    return p->succeed;
}

/* Exercise a failed save on an isolated copy, then retry at the same lot.
 * A missing directory exercises host rollback, not replacement of an existing file. */
static void paid_lot_check(const CareerHost *original, const char *tmp, float lx, float ly)
{
    static CareerHost purchase;
    static CareerState before, loaded;
    CrLotCar paid[64];
    GfLaunch retry, unchanged;
    char root[256], profile_dir[288], missing[256];
    purchase = *original;
    purchase.st.bank = 20000000;
    int count = ch_lot_list(&purchase, paid, 64), chosen = -1;
    for (int i = 0; i < count; i++)
        if (!paid[i].owned && paid[i].price > 0 && paid[i].price <= purchase.st.bank) {
            chosen = i;
            break;
        }
    CHECK(chosen >= 0, "an eligible paid car is available for the save-failure test");
    if (chosen < 0) return;
    int n = snprintf(root, sizeof root, "%s/lot-save-XXXXXX", tmp);
    if (n <= 0 || (size_t)n + sizeof "/missing/subdir" > sizeof root || !mkdtemp(root)) {
        CHECK(0, "create isolated lot-purchase save root");
        return;
    }
    snprintf(profile_dir, sizeof profile_dir, "%s/LOTTEST", root);
    if (mkdir(profile_dir, 0700) != 0) {
        CHECK(0, "create isolated lot-purchase profile");
        CHECK(!rmdir(root), "remove empty test root");
        return;
    }
    memcpy(missing, root, (size_t)n);
    memcpy(missing+n, "/missing/subdir", sizeof "/missing/subdir");
    snprintf(purchase.root, sizeof purchase.root, "%s", root);
    snprintf(purchase.profile, sizeof purchase.profile, "LOTTEST");
    before = purchase.st;
    int baseline = cr_save_file(root, purchase.profile, &before);
    CHECK(baseline == ST_OK, "save the original paid-lot state");
    if (baseline == ST_OK) {
        CrOutcome prior = {{17, 19}, 23, 29, 31}, accepted;
        float prior_spawn[] = {23.f, 19.f, 17.f, 11.f};
        purchase.outcome = prior;
        purchase.spawn_valid = 1;
        purchase.at_shop = -1;
        memcpy(purchase.spawn, prior_spawn, sizeof prior_spawn);
        memset(&retry, 0xa5, sizeof retry);
        memcpy(&unchanged, &retry, sizeof unchanged);
        char models[2][64];
        snprintf(models[0], sizeof models[0], "%s", before.car);
        snprintf(models[1], sizeof models[1], "%s", paid[chosen].name);
        int pending = 0;
        LotPreparation prep = {&purchase, &before, paid[chosen].name, paid[chosen].price, 0, 0, 1};
        CHECK(!ch_lot_buy_for_load(&purchase, paid[chosen].name, models, 1, prepare_lot, &prep, &retry, &pending) &&
              purchase.lot_rc == CR_LOT_E_ARG && pending == 0 &&
              !memcmp(&before, &purchase.st, sizeof before) && !memcmp(&retry, &unchanged, sizeof retry),
              "a car missing from the load list cannot be bought");
        CHECK(prep.calls == 0, "missing model does not invoke preparation");
        snprintf(models[0], sizeof models[0], "%s", paid[chosen].name);
        CHECK(!ch_lot_buy_for_load(&purchase, paid[chosen].name, models, 2, prepare_lot, &prep, &retry, &pending) &&
              purchase.lot_rc == CR_LOT_E_ARG && prep.calls == 0 && pending == 0 &&
              !memcmp(&before, &purchase.st, sizeof before) && !memcmp(&retry, &unchanged, sizeof retry),
              "duplicate models cannot be selected");
        snprintf(models[0], sizeof models[0], "%s", before.car);
        CHECK(!ch_lot_buy_for_load(&purchase, paid[chosen].name, models, 2, NULL, &prep, &retry, &pending) &&
              purchase.lot_rc == CR_LOT_E_ARG && prep.calls == 0, "preparation callback is required");
        prep.succeed = 0;
        CHECK(!ch_lot_buy_for_load(&purchase, paid[chosen].name, models, 2, prepare_lot, &prep, &retry, &pending) &&
              purchase.lot_rc == CR_LOT_E_ARG && prep.calls == 1 && prep.valid && pending == 0 &&
              !memcmp(&before, &purchase.st, sizeof before) && !memcmp(&retry, &unchanged, sizeof retry) &&
              !memcmp(&purchase.outcome, &prior, sizeof prior) && purchase.spawn_valid == 1 &&
              purchase.at_shop == -1 && !memcmp(purchase.spawn, prior_spawn, sizeof prior_spawn) &&
              !strcmp(purchase.last, "career: selected car is unavailable"),
              "failed preparation leaves live state and outputs unchanged");
        CHECK(cr_load_file(root, purchase.profile, &loaded) == ST_OK &&
              loaded.bank == before.bank && loaded.nowned == before.nowned &&
              !strcmp(loaded.car, before.car), "failed preparation leaves the save unchanged");
        prep.succeed = 1;
        prep.calls = 0;
        snprintf(purchase.root, sizeof purchase.root, "%s", missing);
        CHECK(!ch_lot_buy_for_load(&purchase, paid[chosen].name, models, 2, prepare_lot, &prep, &retry, &pending) &&
              pending == 0 && prep.calls == 1 && prep.valid &&
              purchase.lot_rc == CR_LOT_E_SAVE &&
              !memcmp(&before, &purchase.st, sizeof before) &&
              !memcmp(&unchanged, &retry, sizeof retry),
              "failed paid purchase restores state and does not launch a new car");
        CHECK(!strcmp(purchase.last, "career: lot purchase could not be saved") &&
              purchase.outcome.reward.cash == prior.reward.cash &&
              purchase.outcome.reward.rep == prior.reward.rep &&
              purchase.outcome.first_win == prior.first_win &&
              purchase.outcome.stage_before == prior.stage_before &&
              purchase.outcome.stage_after == prior.stage_after &&
              purchase.spawn_valid == 1 && purchase.at_shop == -1 &&
              !memcmp(purchase.spawn, prior_spawn, sizeof prior_spawn),
              "save failure retains the prior outcome and spawn, with a specific diagnostic");
        CHECK(cr_load_file(root, purchase.profile, &loaded) == ST_OK &&
              loaded.bank == before.bank && loaded.nowned == before.nowned &&
              !strcmp(loaded.car, before.car) && !cr_owns(&loaded, paid[chosen].name),
              "the separate baseline still reloads after the failed purchase");
        purchase.at_shop = original->at_shop;
        snprintf(purchase.root, sizeof purchase.root, "%s", root);
        prep.calls = 0;
        int bought = ch_lot_buy_for_load(&purchase, paid[chosen].name, models, 2, prepare_lot, &prep, &retry, &pending);
        CHECK(bought && prep.calls == 1 && prep.valid && pending == 1 && !strcmp(models[pending], retry.car) &&
              purchase.st.bank == before.bank - paid[chosen].price &&
              purchase.st.nowned == before.nowned + 1 &&
              cr_owns(&purchase.st, paid[chosen].name) &&
              !strcmp(purchase.st.car, paid[chosen].name) &&
              retry.free_run && !strcmp(retry.car, paid[chosen].name) &&
              purchase.outcome.stage_before == before.stage &&
              purchase.outcome.stage_after == purchase.st.stage,
              "retry buys the selected car and charges once");
        float sp[4];
        CHECK(bought && !strcmp(retry.track, CH_CITY_TRACK) && purchase.at_shop == original->at_shop &&
              ch_take_spawn(&purchase, sp) && sp[0] == lx && sp[1] == ly,
              "successful retry launches in the city at the original lot");
        accepted = purchase.outcome;
        CHECK(!ch_lot_buy(&purchase, paid[chosen].name, &retry) &&
              purchase.lot_rc == CR_LOT_E_SAME &&
              purchase.st.bank == before.bank - paid[chosen].price &&
              purchase.outcome.reward.cash == accepted.reward.cash &&
              purchase.outcome.reward.rep == accepted.reward.rep &&
              purchase.outcome.first_win == accepted.first_win &&
              purchase.outcome.stage_before == accepted.stage_before &&
              purchase.outcome.stage_after == accepted.stage_after,
              "repeating the accepted purchase cannot charge again");
        CHECK(cr_load_file(root, purchase.profile, &loaded) == ST_OK &&
              loaded.bank == before.bank - paid[chosen].price &&
              loaded.nowned == before.nowned + 1 &&
              cr_owns(&loaded, before.car) && cr_owns(&loaded, paid[chosen].name) &&
              !strcmp(loaded.car, paid[chosen].name),
              "the purchased car and single charge survive reload");
        {
            static CareerState stable, saved_before;
            stable = purchase.st;
            saved_before = loaded;
            CrOutcome outcome = purchase.outcome;
            float spawn[4]; memcpy(spawn, purchase.spawn, sizeof spawn);
            int spawn_valid = purchase.spawn_valid, at_shop = purchase.at_shop, pending_before = purchase.lot_pending;
            LotRestore restore = {&purchase, &stable, 0, -1, 0, 0};
            int restore_ok = ch_lot_restore_for_load(&purchase, models, 2, NULL, &restore);
            CHECK(!restore_ok && restore.calls == 0 && !memcmp(&purchase.st, &stable, sizeof stable),
                  "missing restoration callback cannot close the lot");
            restore_ok = ch_lot_restore_for_load(&purchase, models, 1,
                                                  prepare_restore, &restore);
            CHECK(!restore_ok && restore.calls == 0, "missing career model index is rejected");
            char duplicate[2][64];
            snprintf(duplicate[0], sizeof duplicate[0], "%s", paid[chosen].name);
            snprintf(duplicate[1], sizeof duplicate[1], "%s", paid[chosen].name);
            restore_ok = ch_lot_restore_for_load(&purchase, duplicate, 2,
                                                  prepare_restore, &restore);
            CHECK(!restore_ok && restore.calls == 0, "duplicate career model is rejected");

            restore_ok = ch_lot_restore_for_load(&purchase, models, 2,
                                                  prepare_restore, &restore);
            CHECK(!restore_ok && restore.calls == 1 && restore.index == 1 && restore.state_ok &&
                  !memcmp(&purchase.st, &stable, sizeof stable),
                  "even a matching stock preview must load the owned configuration");

            restore.succeed = 0;
            restore_ok = ch_lot_restore_for_load(&purchase, models, 2,
                                                  prepare_restore, &restore);
            CHECK(!restore_ok && restore.calls == 2 && restore.index == 1 && restore.state_ok,
                  "unavailable preview restoration leaves the current career intact");
            restore.succeed = 1;
            restore_ok = ch_lot_restore_for_load(&purchase, models, 2,
                                                  prepare_restore, &restore);
            CHECK(restore_ok && restore.calls == 3 && restore.index == 1 && restore.state_ok,
                  "restore can retry immediately after callback failure");
            CHECK(!memcmp(&purchase.st, &stable, sizeof stable) &&
                  !memcmp(&purchase.outcome, &outcome, sizeof outcome) &&
                  !memcmp(purchase.spawn, spawn, sizeof spawn) && purchase.spawn_valid == spawn_valid &&
                  purchase.at_shop == at_shop && purchase.lot_pending == pending_before,
                  "restore preparation does not alter career, outcome, spawn or pending lot");
            CHECK(cr_load_file(root, purchase.profile, &loaded) == ST_OK &&
                  !memcmp(&loaded, &saved_before, sizeof loaded),
                  "restore preparation does not save or change the purchased profile");
        }
        char file[384];
        snprintf(file, sizeof file, "%s/%s", profile_dir, CR_FILE_NAME);
        CHECK(!remove(file), "remove test purchase");
    }
    CHECK(!rmdir(profile_dir), "remove empty lot profile");
    CHECK(!rmdir(root), "remove empty test root");
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: career_host_check DATAROOT TMPDIR\n"); return 2; }
    static CareerHost ch;
    static GameCatalog cat;
    add_ev(&cat, 4011, "L4RA");   /* [data] the prologue's scripted drive (STAGE_0_CIRCUIT_0) */
    add_ev(&cat, 4013, "L4RA"); add_ev(&cat, 4101, "L4RA"); add_ev(&cat, 4201, "L4RB");
    add_ev(&cat, 4311, "L4RC"); add_ev(&cat, 4602, "L4RF");
    add_cars(&cat, argv[1]);
    if (!ch_init(&ch, argv[1], &cat)) { printf("SKIP: %s\n", ch.last); return 77; }
    printf("%s\n", ch.last);
    {
        static CareerHost msg;
        char name[40]; uint32_t hash=0;
        msg=ch; msg.active=1; msg.first_msg_armed=1;
        cr_sms_receive(&msg.st,cd_hash("SMS_LOC_GO_TO_CAR_LOT_NOW"),0);
        CHECK(ch_first_message(&msg,name,&hash) && hash==cd_hash("SMS_INSTRUCTION") &&
              !strcmp(name,"SMS_INSTRUCTION"), "startup selects instruction over other unread messages");
        CHECK(ch_first_message(&msg,name,&hash) && msg.st.nsms==2, "startup receipt is idempotent");
        ch_first_message_shown(&msg);
        CHECK(!ch_first_message(&msg,name,&hash), "startup message opens only once");
    }
    {
        static CareerHost failure;
        failure=ch; failure.active=1;
        snprintf(failure.root,sizeof failure.root,"%s/nonexistent/subdir",argv[2]);
        snprintf(failure.profile,sizeof failure.profile,"SMSFAIL");
        CHECK(cr_sms_receive(&failure.st,0x12345678u,0), "seed receipt for failed save");
        CareerState before=failure.st;
        CHECK(!ch_sms_delete(&failure,0x12345678u) && !memcmp(&before,&failure.st,sizeof before),
              "failed deletion save rolls back receipt and unrelated state");
    }
    CHECK(ch.cd.nshop == 24 && ch.cd.nunlock == 24, "shops %d unlocks %d", ch.cd.nshop, ch.cd.nunlock);
    char prof[512]; snprintf(prof, sizeof prof, "%s/CAREERT", argv[2]); mkdir(prof, 0700);
    { char f[640]; snprintf(f, sizeof f, "%s/%s", prof, CR_FILE_NAME); remove(f); }   /* start without a save */

    GfLaunch gl;
    CrLotCar lot[64];
    float lx=0, ly=0, cx=0, cy=0, sp[4];
    HudMapIcon ic[64];
    CareerState quit_saved;
    CHECK(ch_save_on_quit(&ch, argv[2], "CAREERT") == ST_OK &&
          cr_load_file(argv[2], "CAREERT", &quit_saved) == ST_E_NOTFOUND,
          "quit before a career starts leaves no save");
    CHECK(!ch_begin(&ch, 0, argv[2], "CAREERT", "GOLF", &gl), "continue without a save must fail");
    CHECK(ch_save_on_quit(&ch, argv[2], "CAREERT") == ST_OK &&
          cr_load_file(argv[2], "CAREERT", &quit_saved) == ST_E_NOTFOUND,
          "quit after failed continue leaves no save");

    /* Task AX, the sequence itself, on its own profile: a new career answers with the prologue launch in the
     * car the data names (the 350Z, event 4011), and closing that drive leaves the career owning it and placed
     * at the opening's own locator zone, with the crib as the objective that follows. */
    {
        CrLotCar drive_lot[64];
        float ax, ay, sx, sy, lx, ly, dp[4];
        char f[640];
        snprintf(prof, sizeof prof, "%s/CAREERP", argv[2]); mkdir(prof, 0700);
        snprintf(f, sizeof f, "%s/%s", prof, CR_FILE_NAME); remove(f);
        CHECK(ch_begin(&ch, 1, argv[2], "CAREERP", "GOLF", &gl) == CH_BEGIN_INTRO, "new career: %s", ch.last);
        CHECK(!gl.free_run && gl.event_id == 4011 && !strcmp(gl.car, "350Z") && gl.laps == 2,
              "prologue launch event %d car %s laps %d", gl.event_id, gl.car, gl.laps);
        {
            CareerState loan;
            const PresetCar *look = ch_loan_look(&ch, "350Z");
            PresetCar raw;
            int raw_ok = pc_load(ch.dataroot, "DDAY_PLAYER_CAR", &raw);
            CHECK(look && raw_ok, "loan preset available");
            CHECK(ch.st.nowned == 0 && look, "prologue loan look applies without an owned car");
            CHECK(!ch_loan_look(&ch, "GOLF"), "other model does not get the loan look");
            if (look && raw_ok) {
                int populated = 0;
                for (int i = 0; i < CR_VINYL_LAYERS; i++) {
                    populated += raw.vinyl[i].design != 0;
                    CHECK(look->vinyl[i].design == raw.vinyl[i].design,
                          "loan vinyl design %d matches player preset", i);
                    for (int c = 0; c < CR_VINYL_COLORS; c++)
                        CHECK(look->vinyl[i].colour[c] == raw.vinyl[i].colour[c],
                              "loan vinyl colour %d/%d matches player preset", i, c);
                }
                CHECK(populated > 0, "player preset has a populated vinyl slot");
                CHECK(look->nslot == raw.nslot, "all preset words retained");
                for (int i = 0; i < look->nslot && i < raw.nslot; i++)
                    CHECK(look->slot[i].off == raw.slot[i].off && look->slot[i].hash == raw.slot[i].hash,
                          "preset word %d retained", i);
                CHECK(look->cfg.widebody == 3 && look->cfg.parts[N2_PART_HOOD] == 108 &&
                      look->cfg.parts[N2_PART_HEADLIGHT] == 103 && look->cfg.parts[N2_PART_TAILLIGHT] == 105 &&
                      look->cfg.parts[N2_PART_SPOILER] == 1002 && look->cfg.parts[N2_PART_EXHAUST] == 4008,
                      "loan geometry selections");
                CHECK(!strcmp(look->rim_brand, "RACINGHART") && look->rim_style == 7, "loan wheels");
            }
            float u[CD_PERF_CATS][4];
            CHECK(ch_loan_performance(&ch, "350Z", &loan), "loan performance available");
            CHECK(loan.perf[0][0] == 0xc83f26cfu && loan.perf[0][1] == 0x9247e691u && loan.perf[0][2] == 4,
                  "loan component mask %08x %08x %08x", loan.perf[0][0], loan.perf[0][1], loan.perf[0][2]);
            cr_perf_fraction(&loan, &ch.cd, u);
            loan_aero_check(&ch);
            CHECK(u[2][0] > 0.6f && u[4][0] > 0.6f && u[7][0] > 0.6f,
                  "loan nitrous %.3f turbo %.3f ECU %.3f", u[2][0], u[4][0], u[7][0]);
            CHECK(!ch_loan_performance(&ch, "GOLF", &loan), "other cars do not get loan performance");
        }
        CHECK(ch_intro_pending(&ch) && !ch.st.intro_done && ch.st.nowned == 0, "the drive is still open mid-drive");
        /* The installed catalogue includes the stage-0 starters, so the lot stays readable; what the drive
         * holds back is the state: Stage 0, no car, no objective answered. */
        CHECK(ch.st.stage == 0 && ch.st.nowned == 0 && !ch.st.intro_done && ch.st.nrec == 0 &&
              ch_lot_list(&ch, drive_lot, 64) > 0, "Stage 0 waits behind the drive (%d lot cars)",
              ch_lot_list(&ch, drive_lot, 64));
        /* The hand-over into a must-buy Stage 0 always owes the lot back, whoever ended the drive: the
         * --career-dev path arms ch->intro_lot_open at its DNF hook, and the player's own race-pause
         * "Return to Explore Mode" arms nothing, yet that run is equally stuck - no results page, a
         * borrowed car, 3 km of route to the lot. Stage 0 with no owned car IS the must-buy condition,
         * so the host queues the lot for both. Armed here the way main.c's dev path does. */
        ch.intro_lot_open = 1;   /* this is what main.c's --career-dev path does at its DNF hook */
        CHECK(ch_intro_finish_deferred(&ch, &gl) && gl.free_run && !strcmp(gl.car, "350Z"), "prologue closes: %s", ch.last);
        { CareerState loan; CHECK(ch_loan_performance(&ch, "350Z", &loan), "loan performance persists after prologue"); }
        loan_aero_check(&ch);
        { static CareerState before_handover;
          int rc=cr_load_file(argv[2],"CAREERP",&before_handover);
          CHECK(rc!=ST_OK || !before_handover.intro_done,"declined save does not write handover");
          CHECK(cr_save_file(ch.root,ch.profile,&ch.st)==ST_OK,"confirmed handover can be saved"); }
        printf("%s\n", ch.last);
        CHECK(ch.lot_pending, "the hand-over queues the must-buy lot");
        CHECK(!ch_intro_pending(&ch) && ch.st.intro_done && !cr_owns(&ch.st, "350Z") && !strcmp(ch.st.car, "350Z"),
              "the post-prologue career drives the scripted car without owning it (it is lent)");
        CHECK(ch.st.nowned == 0 && ch_loan_look(&ch, "350Z"),
              "handover loan look applies without an owned car");
        CHECK(!ch_loan_look(&ch, "GOLF"), "handover loan look excludes another model");
        {
            static CareerState before_owned;
            before_owned = ch.st;
            cr_new(&ch.st, &ch.cd, "350Z");
            CHECK(cr_owns(&ch.st, "350Z") && !ch_loan_look(&ch, "350Z"),
                  "loan look ends when the same model is owned");
            ch.st = before_owned;
        }
        CHECK(ch_take_spawn(&ch, dp), "the hand-over spawn is offered");
        ax = dp[0]; ay = dp[1];
        CHECK(marker_of(&ch, "CC_CAR_LOT_1", &lx, &ly) && marker_of(&ch, "CRIB_1", &sx, &sy), "lot / crib markers");
        CHECK(ax != lx || ay != ly, "the hand-over pose (%.1f %.1f) is not the lot marker (%.1f %.1f)", ax, ay, lx, ly);
        /* [data] The hand-over is the free-roam ForwardStartingPosition marker (slot 0, the deck in front of the
         * terminal); CR_INTRO_PARK_* is only the fallback when the data has no such marker. */
        {
            float px = CR_INTRO_PARK_X, py = CR_INTRO_PARK_Y;
            int have = marker_of(&ch, "ForwardStartingPosition", &px, &py);
            CHECK(ax == px && ay == py, "the hand-over pose (%.1f %.1f) is the %s (%.1f %.1f)",
                  ax, ay, have ? "ForwardStartingPosition marker" : "fallback car park", px, py);
        }
        CHECK(zone_centre_of(&ch, cd_hash("CIRCUIT_0"), &sx, &sy), "the CIRCUIT_0 locator zone is present");
        CHECK(ax != sx || ay != sy, "the car park is not the start line (%.1f %.1f vs %.1f %.1f)", ax, ay, sx, sy);
        CHECK(cr_intro_spawn(&ch.cd, ch.cd.zone, ch.cd.nzone, dp) && dp[0] == ax && dp[1] == ay,
              "the pose is the one cr_intro_spawn derives (%.1f %.1f)", dp[0], dp[1]);
        {
            int ob = cr_objective(&ch.st, &ch.cd);
            int sh = ob >= 0 ? cd_find_shop(&ch.cd, ch.cd.race[ob].shop_hash) : -1;
            /* The loan is not a purchase, so the car-lot objective stays open: driving to the lot and buying a
             * starter car is what closes it (and what hands the lent car back). */
            CHECK(ob >= 0 && sh >= 0 && ch.cd.shop[sh].type == CD_SHOP_CAR_LOT,
                  "the car lot is the objective after the prologue (objective %d)", ob);
        }
        CHECK(cr_stage_wins(&ch.st, &ch.cd, 0) == 0 && ch.st.stage == 0,
              "the hand-over does not advance Stage 0 by itself");
        CHECK(ch_begin(&ch, 0, argv[2], "CAREERP", "GOLF", &gl) != CH_BEGIN_FAIL &&
              ch.st.intro_done && ch.st.nowned == 0 && !strcmp(ch.st.car, "350Z"),
              "a save made before the purchase resumes in the lent car");
        snprintf(f, sizeof f, "%s/%s", prof, CR_FILE_NAME); remove(f);
    }
    snprintf(prof, sizeof prof, "%s/CAREERT", argv[2]);

    /* Stage 0 with the car lot (must buy) - the flow that stays for a data set the prologue cannot run in (no
     * preset car installed, or the drive's track missing). The prologue needs event 4011 and the 350Z; drop both
     * from a catalogue and ch_begin takes its documented no-prologue branch, answering CH_BEGIN_LOT and parking
     * the career on the lot marker exactly as before task AX.
     * The trimmed catalogue is a copy: `cat` itself must stay intact for the later blocks, which re-init from it
     * and expect event 4602 and the full installed car list. CAREERT is the profile this block plays on through
     * stage 2 (its save is column A, and the blocks that follow read it back through this same host). */
    static GameCatalog nocat;
    nocat = cat;
    for (int k = 0; k < nocat.nev; k++) if (nocat.ev[k].id == 4011) { nocat.ev[k] = nocat.ev[nocat.nev - 1]; nocat.nev--; break; }
    for (int k = 0; k < nocat.ncar; k++) if (!strcmp(nocat.car[k].name, "350Z")) { nocat.car[k] = nocat.car[nocat.ncar - 1]; nocat.ncar--; break; }
    { char f[640]; snprintf(f, sizeof f, "%s/CAREERT", argv[2]); mkdir(f, 0700);
      snprintf(f, sizeof f, "%s/CAREERT/%s", argv[2], CR_FILE_NAME); remove(f); }
    CHECK(ch_init(&ch, argv[1], &nocat), "re-init without the prologue's event/car");
    CHECK(ch_begin(&ch, 1, argv[2], "CAREERT", "GOLF", &gl) == CH_BEGIN_LOT, "no prologue available: %s", ch.last);
    printf("%s\n", ch.last);
    CHECK(gl.free_run == 1 && !strcmp(gl.track, CH_CITY_TRACK), "free roam launch %d %s", gl.free_run, gl.track);
    /* A missing 350Z sends the new career to unlock column A. The build region
     * still determines which of that column's starters can appear. */
    CHECK(ch.st.stage == 0 && ch.st.region == 0 && ch.st.nowned == 0 && ch.st.bank == 0,
          "stage 0 region A with the 350Z missing (region %d)", ch.st.region);
    CHECK(ch.at_shop >= 0 && !strcmp(ch.cd.shop[ch.at_shop].name, "CC_CAR_LOT_1"), "lot opens at CC_CAR_LOT_1");
    CHECK(marker_of(&ch, "CC_CAR_LOT_1", &lx, &ly) && marker_of(&ch, "CRIB_1", &cx, &cy), "lot / crib markers");
    CHECK(ch_take_spawn(&ch, sp) && sp[0] == lx && sp[1] == ly, "new career spawns at the lot marker");
    int nlot = ch_lot_list(&ch, lot, 64);
    char line[512];
    printf("%s\n", ch_lot_line(lot, nlot, line, sizeof line));
    {
        static const char *const want[] = { "PEUGOT", "FOCUS", "COROLLA", "240SX", "MIATA", "CIVIC", "PEUGOT106", "CORSA" };
        int expected = 0;
        for (size_t w = 0; w < sizeof want / sizeof want[0]; w++) {
            int present = 0;
            for (int k = 0; k < nocat.ncar; k++)
                if (!nocat.car[k].traffic && !strcmp(nocat.car[k].name, want[w])) present = 1;
            int allowed = w < 5 || (ch.cd.car_region == CAR_REGION_US ? w == 5 : w > 5);
            int wanted = allowed && (w < 5 || present);
            int f = 0;
            for (int k = 0; k < nlot; k++) if (!strcmp(lot[k].name, want[w]) && lot[k].starter && lot[k].price == 0) f = 1;
            CHECK(f == wanted, "starter %s on the lot (expected %d, got %d)", want[w], wanted, f);
            expected += wanted;
            if (present && !allowed)
                CHECK(!ch_lot_buy(&ch, want[w], &gl) && ch.lot_rc == CR_LOT_E_LOCKED,
                      "region-excluded car %s refused", want[w]);
        }
        CHECK(nlot == expected, "lot cars %d (want %d)", nlot, expected);
    }
    CHECK(!ch_lot_buy(&ch, "SKYLINE", &gl) && ch.lot_rc == CR_LOT_E_LOCKED, "locked car refused (%s)", ch.last);
    CHECK(!ch_lot_buy(&ch, "BUS", &gl) && ch.lot_rc == CR_LOT_E_ARG, "traffic car refused");
    CHECK(ch_lot_buy(&ch, "FOCUS", &gl), "buy FOCUS: %s", ch.last);
    { CareerState loan; CHECK(!ch_loan_performance(&ch, "350Z", &loan), "loan performance ends after purchase"); }
    printf("%s\n", ch.last);
    CHECK(!strncmp(ch.last, "career: bought FOCUS", 20), "bought log");
    CHECK(gl.free_run && !strcmp(gl.car, "FOCUS") && !strcmp(ch.st.car, "FOCUS") && cr_owns(&ch.st, "FOCUS"), "now FOCUS");
    paid_lot_check(&ch, argv[2], lx, ly);
    CHECK(ch_take_spawn(&ch, sp) && sp[0] == lx && sp[1] == ly, "spawn at the lot marker after buying");
    CHECK(ch.st.stage == 0, "still stage 0 after the lot (stage %d)", ch.st.stage);
    CHECK(!ch_lot_buy(&ch, "FOCUS", &gl) && ch.lot_rc == CR_LOT_E_SAME, "same car refused");
    nlot = ch_lot_list(&ch, lot, 64);
    printf("%s\n", ch_lot_line(lot, nlot, line, sizeof line));
    int nicon = ch_icons(&ch, ic, 64), nshopicon = 0;
    for (int k = 0; k < nicon; k++) nshopicon += ic[k].kind == HMI_SHOP;
    printf("stage 0: %d icons (%d shops)\n", nicon, nshopicon);
    CHECK(nshopicon == 2, "stage 0 shop icons %d (lot + crib)", nshopicon);
    /* [data] the CC_CAR_LOT_1 marker lies on its zone's edge (inside the bbox, see career_data_check), so the zone is
     * probed at its centre; the CRIB_1 marker is well inside its zone. */
    int lz = cd_find_zone(&ch.cd, ch.cd.shop[ch.at_shop].zone_hash);
    float zx = 0.0f, zy = 0.0f;
    if (lz >= 0)
        for (int k = 0; k < 4; k++) { zx += 0.25f * ch.cd.zone[lz].poly[k][0]; zy += 0.25f * ch.cd.zone[lz].poly[k][1]; }
    float lot_height=0, cz=0;
    cr_shop_height(&ch.cd,ch.at_shop,&lot_height);
    cr_shop_height(&ch.cd,cd_find_shop(&ch.cd,cd_hash("CRIB_1")),&cz);
    int lotidx = ch_shop_zone(&ch, zx, zy, lot_height, 0.0f), cribidx = ch_shop_zone(&ch, cx, cy, cz, 0.0f);
    CHECK(lz >= 0 && lotidx >= 0 && !strcmp(ch.cd.shop[lotidx].name, "CC_CAR_LOT_1"), "lot zone hit");
    CHECK(fabsf(zx - lx) < 10.0f && fabsf(zy - ly) < 10.0f, "lot marker near its zone (%.1f %.1f vs %.1f %.1f)", lx, ly, zx, zy);
    CHECK(cribidx >= 0 && !strcmp(ch.cd.shop[cribidx].name, "CRIB_1"), "crib marker inside its zone");
    CHECK(ch_shop_zone(&ch, cx, cy, cz, 80.0f) == cribidx, "shop entry remains visible at speed");
    {
        char buf[96];
        CHECK(ch_prompt(&ch, cx, cy, cz, 0.0f, NULL, buf, sizeof buf) && strstr(buf, "CRIB_1"), "crib prompt");
    }
    /* optional stage-0 races must not end stage 0 */
    {
        int l0[CD_MAX_RACES], n0 = cr_list(&ch.st, &ch.cd, l0, CD_MAX_RACES);
        printf("stage 0 optional races: %d\n", n0);
        for (int k = 0; k < n0; k++) {
            CrResult rr; CrOutcome oo; memset(&rr, 0, sizeof rr);
            rr.race_hash = ch.cd.race[l0[k]].name_hash; rr.place = 1; rr.ncars = 4;
            CHECK(cr_apply(&ch.st, &ch.cd, &rr, NULL, NULL, &oo) && ch.st.stage == 0, "optional win keeps stage 0");
        }
    }
    ch.at_shop = cribidx;
    CHECK(ch_crib_done(&ch, &gl), "crib");
    printf("%s\n", ch.last);
    CHECK(!strncmp(ch.last, "career: stage 0 -> 1", 20) && ch.st.stage == 1 && ch.st.intro_done,
          "stage 0 -> 1 at the crib (%s)", ch.last);
    CHECK(strstr(ch.last, "stage complete") != NULL, "the promotion line names the promotion it is: %s", ch.last);
    CHECK(gl.free_run && !strcmp(gl.car, "FOCUS") && ch_take_spawn(&ch, sp) && sp[0] == cx && sp[1] == cy, "crib spawn");
    CHECK(ch_crib_done(&ch, &gl) && ch.st.stage == 1, "second crib visit changes nothing");
    nicon = ch_icons(&ch, ic, 64);
    nshopicon = 0;
    for (int k = 0; k < nicon; k++) nshopicon += ic[k].kind == HMI_SHOP;
    CHECK(nicon - nshopicon == 5, "stage 1 event icons %d (want 5)", nicon - nshopicon);

    CHECK(nshopicon == 3, "stage 1 shop icons before any was found %d",nshopicon);
    /* All retail stage boundaries, including the normally unreachable uniques shop. */
    {
        const int counts[]={2,8,13,15,20,23};
        HudMapIcon all[CD_MAX_RACES+CD_MAX_SHOPS];
        int saved_stage=ch.st.stage;
        for(int stage=0;stage<6;stage++) {
            ch.st.stage=(uint8_t)stage;
            for(int i=0;i<ch.cd.nshop;i++) {
                int zone=cd_find_zone(&ch.cd,ch.cd.shop[i].zone_hash);
                if(zone>=0) { float height=0; cr_shop_height(&ch.cd,i,&height);
                    cr_shop_discover(&ch.st,&ch.cd,ch.cd.zone[zone].cx,ch.cd.zone[zone].cy,height); }
            }
            int total=ch_icons(&ch,all,CD_MAX_RACES+CD_MAX_SHOPS),shops=0;
            for(int i=0;i<total;i++)if(all[i].kind==HMI_SHOP)shops++;
            CHECK(shops==counts[stage],"stage %d shop icons %d expected %d",stage,shops,counts[stage]);
            for(int shop=0;shop<ch.cd.nshop;shop++)if(cr_shop_open(&ch.st,&ch.cd,shop)) {
                int zone=cd_find_zone(&ch.cd,ch.cd.shop[shop].zone_hash);
                if(zone<0)continue;
                const CdZone *q=&ch.cd.zone[zone];float x=0,y=0;
                for(int j=0;j<4;j++){x+=q->poly[j][0]*.25f;y+=q->poly[j][1]*.25f;}
                float height=0; int safe_height=cr_shop_height(&ch.cd,shop,&height);
                CHECK(ch_shop_zone(&ch,x,y,height,0)==shop,"stage %d enterable shop %s",stage,ch.cd.shop[shop].name);
                CHECK(ch_shop_zone(&ch,x,y,height,80)==shop,"stage %d visible shop at speed %s",stage,ch.cd.shop[shop].name);
                if(safe_height) {
                    CHECK(ch_shop_zone(&ch,x,y,height+8.25f,0)==-1,"bridge above shop %s",ch.cd.shop[shop].name);
                    CHECK(ch_shop_zone(&ch,x,y,height-8.25f,0)==-1,"road below shop %s",ch.cd.shop[shop].name);
                }
                CHECK(ch_zone(&ch,x,y,0)<0,"stage %d shop %s not masked by race",stage,ch.cd.shop[shop].name);
            }
        }
        ch.st.stage=(uint8_t)saved_stage;
    }
    int body = cd_find_shop(&ch.cd,cd_hash("CC_BODYSHOP_1"));
    ch.at_shop = body;
    GarageRequest request = {.action=GAR_KEEP,.slot=GARAGE_KIT};
    request.config.car.body_kit=1;
    /* The Focus kit selects two bumpers and skirts even with zero overrides. */
    int64_t start_cash=ch.st.bank;
    ch.st.bank+=1000;
    CHECK(cr_body_cost(&ch.st,&ch.cd,&request.config)==1000,"first kit price");
    CHECK(ch_shop_install(&ch,"FOCUS",&request)==ST_OK && ch.st.bank==start_cash,"body installation saved");
    CHECK(ch_shop_install(&ch,"OTHER",&request)==ST_E_ARG,"wrong car refused");
    request.config.car.parts[N2_PART_AUDIO]=1;
    CHECK(ch_shop_install(&ch,"FOCUS",&request)==ST_E_ARG,"body cannot install specialty part");
    CareerState loaded;
    CHECK(cr_load_file(argv[2],"CAREERT",&loaded)==ST_OK && loaded.config[0].car.body_kit==1 &&
          loaded.bank==start_cash && !memcmp(loaded.body_bought,ch.st.body_bought,sizeof loaded.body_bought),
          "installation, balance and purchases survive load");
    char saved_root[256];snprintf(saved_root,sizeof saved_root,"%s",ch.root);
    snprintf(ch.root,sizeof ch.root,"%s/nonexistent",argv[2]);
    request.config=ch.st.config[0];request.config.car.body_kit=2;
    ch.st.bank+=1000;
    CHECK(cr_body_cost(&ch.st,&ch.cd,&request.config)==1000,"second kit affordable before save failure");
    CHECK(ch_shop_install(&ch,"FOCUS",&request)!=ST_OK && ch.st.config[0].car.body_kit==1 &&
          ch.st.bank==start_cash+1000 && !memcmp(loaded.body_bought,ch.st.body_bought,sizeof loaded.body_bought),
          "save failure rolls back the second kit, payment and ownership");
    ch.st.bank=start_cash;
    snprintf(ch.root,sizeof ch.root,"%s",saved_root);

    {
        CareerState before=ch.st;
        GarageConfig baseline=ch.st.config[0];
        int64_t bank=ch.st.bank;
        CrVisualOffer offers[CR_VIS_MAX_OFFERS];
        int count=cr_visual_offers(&ch.st,&ch.cd,CR_VIS_CARBON,9,offers);
        uint32_t hood=0;
        /* Seed the fitted part directly. The first district need not offer it for sale yet. */
        for(int i=0;i<count;i++)if(offers[i].part && offers[i].part->carbon && offers[i].part->level==1) {
            hood=offers[i].part->key;break;
        }
        CHECK(hood!=0,"compatible carbon hood available");
        if(hood) {
            CHECK(cr_install_visual_part(&ch.st,&ch.cd,9,hood)==ST_OK && ch.st.extra_visual[0][9]==hood,
                  "install temporary carbon hood");
            GarageConfig stock=baseline;
            stock.car.parts[N2_PART_HOOD]=1; /* Explicit KIT00 even with a kit preset. */
            request=(GarageRequest){.action=GAR_KEEP,.slot=N2_PART_HOOD,.config=stock};
            snprintf(ch.root,sizeof ch.root,"%s/nonexistent",argv[2]);
            CHECK(ch_shop_install(&ch,"FOCUS",&request)!=ST_OK && ch.st.extra_visual[0][9]==hood &&
                  ch.st.bank==bank && !memcmp(&ch.st.config[0],&baseline,sizeof baseline),
                  "failed hood save preserves hood, balance and configuration");
            CHECK(!memcmp(ch.st.body_bought,before.body_bought,sizeof before.body_bought),
                  "failed save does not credit the displaced hood");
            snprintf(ch.root,sizeof ch.root,"%s",saved_root);
            request.slot=GARAGE_KIT;request.config=baseline;
            CHECK(ch_shop_install(&ch,"FOCUS",&request)==ST_OK && ch.st.extra_visual[0][9]==hood,
                  "unrelated kit keep preserves hood");
            request.slot=N2_PART_HOOD;request.action=GAR_PREVIEW;request.config=stock;
            CHECK(ch_shop_install(&ch,"FOCUS",&request)!=ST_OK && ch.st.extra_visual[0][9]==hood,
                  "hood preview cannot commit");
            request.action=GAR_KEEP;
            CHECK(ch_shop_install(&ch,"FOCUS",&request)==ST_OK && !ch.st.extra_visual[0][9] &&
                  ch.st.bank==bank && !memcmp(&ch.st.config[0],&stock,sizeof stock),
                  "explicit hood keep clears carbon hood without charge");
            CHECK(cr_load_file(argv[2],"CAREERT",&loaded)==ST_OK && !loaded.extra_visual[0][9] &&
                  loaded.bank==bank && !memcmp(&loaded.config[0],&stock,sizeof stock),
                  "hood removal survives load");
            CHECK(memcmp(loaded.body_bought[0],before.body_bought[0],sizeof before.body_bought[0]) &&
                  !memcmp(loaded.body_bought,ch.st.body_bought,sizeof loaded.body_bought),
                  "old carbon purchase retained when refitting stock");
        }
        ch.st=before;
        CHECK(cr_save_file(ch.root,ch.profile,&ch.st)==ST_OK,"restore career after hood check");
    }

    int list[CD_MAX_RACES], n = cr_list(&ch.st, &ch.cd, list, CD_MAX_RACES), done = 0;
    CHECK(n == 5, "stage 1 available %d", n);
    for (int k = 0; k < n; k++) {
        int r = list[k]; float x, y; char buf[96];
        CHECK(zone_of(&ch, r, &x, &y), "zone for %s", ch.cd.race[r].name);
        CHECK(ch_zone(&ch, x, y, 50.0f) < 0, "too fast must not engage");
        CHECK(ch_prompt(&ch, x, y, 0.0f, 0.0f, NULL, buf, sizeof buf) != NULL, "prompt in zone %s", ch.cd.race[r].name);
        CHECK(strstr(buf, ch.cd.race[r].name) != NULL, "prompt names career race independently of loaded city");
        CHECK(ch_prompt(&ch, x + 500.0f, y + 500.0f, 0.0f, 0.0f, NULL, buf, sizeof buf) == NULL, "no prompt far away");
        /* Retail copies the vehicle pose (0x5411dc), so supply a nonzero vehicle height at this data event. */
        const float vehicle_z = 37.25f, vehicle_heading = 1.0f;
        int e = ch_engage(&ch, x, y, vehicle_z, vehicle_heading, 0.0f, "GOLF", &gl);
        CHECK(e == r, "engage %s -> %d (%s)", ch.cd.race[r].name, e, ch.last);
        CHECK(ch_tuning_slot(&ch)==cr_race_tuning_slot(ch.cd.race[r].type), "event tuning slot");
        if (k==0) {
            unsigned char type=ch.cd.race[r].type;
            ch.cd.race[r].type=2;CHECK(ch_tuning_slot(&ch)==3,"street event selects street slot");
            ch.cd.race[r].type=4;CHECK(ch_tuning_slot(&ch)==1,"drag event selects drag slot");
            ch.cd.race[r].type=5;CHECK(ch_tuning_slot(&ch)==2,"drift event selects drift slot");
            ch.cd.race[r].type=type;
        }
        printf("%s\n", ch.last);
        CHECK(!gl.free_run && gl.event_id == ch.cd.race[r].heat[0].track, "launch event %d", gl.event_id);
        CHECK(ch_icons(&ch, ic, 64) == 0, "no icons while racing");
        int64_t bank = ch.st.bank;
        if (k == 0) {
            int nrec = ch.st.nrec;
            unsigned entered = ch.st.entered, won = ch.st.won;
            int marker = cd_find_marker(&ch.cd, ch.cd.race[r].name_hash);
            int zone = cd_find_zone(&ch.cd, ch.cd.race[r].locator_hash);
            CHECK(ch_explore(&ch, "GOLF", &gl) && gl.free_run, "pause explore leaves race");
            CHECK(ch.st.nrec == nrec && ch.st.entered == entered && ch.st.won == won && ch.st.bank == bank,
                  "pause explore records no attempt, win or reward");
            float sp[4]; CHECK(ch_take_spawn(&ch, sp), "pause explore has a city spawn");
            CHECK(marker >= 0 ? sp[0] == ch.cd.marker[marker].x && sp[1] == ch.cd.marker[marker].y &&
                  sp[2] == ch.cd.marker[marker].z : zone >= 0 && sp[0] == ch.cd.zone[zone].cx && sp[1] == ch.cd.zone[zone].cy,
                  "pause explore stands at event marker");
            CHECK(ch_engage(&ch, x, y, vehicle_z, vehicle_heading, 0.0f, "GOLF", &gl) == r,
                  "pause explore leaves event available");
        }
        if (k == 0) {   /* first attempt lost: no pay, still available */
            CHECK(ch_on_result(&ch, (CrResult){.place = 3, .ncars = 4, .seconds = 100.0}), "apply loss");
            CHECK(ch.st.bank == bank, "loss pays nothing");
            CHECK(!ch_on_result(&ch, (CrResult){.place = 1, .ncars = 4, .seconds = 100.0}), "second apply ignored");
            CHECK(ch_return(&ch, "GOLF", &gl) && gl.free_run, "return");
            float sp[4]; CHECK(ch_take_spawn(&ch, sp) && sp[0] == x && sp[1] == y && sp[2] == vehicle_z && sp[3] == vehicle_heading, "spawn preserves vehicle pose at real event");
            e = ch_engage(&ch, x, y, vehicle_z, vehicle_heading, 0.0f, "GOLF", &gl);
            CHECK(e == r, "re-engage after loss");
        }
        if(k==0) {
            CHECK(ch_on_result_deferred(&ch, (CrResult){.place = 1, .ncars = 4, .seconds = 90.0}), "apply deferred win");
            CHECK(cr_load_file(argv[2],"CAREERT",&loaded)==ST_OK && loaded.bank==bank,
                  "deferred result leaves saved bank unchanged");
            CHECK(cr_save_file(ch.root,ch.profile,&ch.st)==ST_OK &&
                  cr_load_file(argv[2],"CAREERT",&loaded)==ST_OK && loaded.bank==ch.st.bank,
                  "confirmed result saves the new bank");
        } else CHECK(ch_on_result(&ch, (CrResult){.place = 1, .ncars = 4, .seconds = 90.0}), "apply win");
        printf("%s\n", ch.last);
        CHECK(ch.st.bank == bank + (int64_t)ch.cd.race[r].purse, "win pays purse %u", ch.cd.race[r].purse);
        CHECK(ch_return(&ch, "GOLF", &gl), "return");
        CHECK(ch_tuning_slot(&ch)==0, "free-roam tuning slot");
        done++;
    }
    CHECK(done == 5, "five races");
    CHECK(ch.st.stage == 2, "stage 2 after five wins (stage %d)", ch.st.stage);
    nicon = ch_icons(&ch, ic, 64);
    printf("stage %d: %d icons, bank %lld rep %u\n", ch.st.stage, nicon, (long long)ch.st.bank, ch.st.rep);
    CHECK(nicon > 0, "stage 2 has events");
    ch_suspend(&ch, 10.0f, 20.0f, 0.0f, 0.5f, 1);
    {
        static CareerHost probe;
        CareerState saved;
        int64_t bank = ch.st.bank;
        char alternate_root[512];
        snprintf(alternate_root, sizeof alternate_root, "%s/.", argv[2]);
        probe = ch;
        probe.st.bank = bank + 1;
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank,
              "quit while suspended leaves the saved bank unchanged");
        probe.active = 1;
        ch_suspend(&probe, 30.0f, 40.0f, 0.0f, 1.0f, 0);
        CHECK(!probe.active && !probe.suspend_save_pending &&
              ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK &&
              saved.bank == bank && saved.pose[0] == 10.0f && saved.pose[1] == 20.0f,
              "leaving the crib without autosave detaches without a write or retry");
        probe.active = 1;
        probe.loaded = 0;
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank,
              "quit without loaded career data leaves the save unchanged");
        probe.loaded = 1;
        probe.st.started = 0;
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank,
              "quit with an unstarted career leaves the save unchanged");
        probe.st.started = 1;
        CHECK(ch_save_on_quit(&probe, alternate_root, "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank,
              "quit with a different root leaves the save unchanged");
        snprintf(probe.profile, sizeof probe.profile, "OTHER");
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank,
              "quit with a different profile leaves the save unchanged");
        snprintf(probe.profile, sizeof probe.profile, "CAREERT");
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank + 1,
              "quit saves the matching live career");
        probe.st.bank = bank;
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK,
              "restore the saved bank for the continue checks");
        snprintf(probe.root, sizeof probe.root, "%s/nonexistent/subdir", argv[2]);
        CHECK(ch_save_on_quit(&probe, probe.root, probe.profile) != ST_OK,
              "quit reports a matching career save failure");
        probe.st.bank = bank + 2;
        ch_suspend(&probe, 30.0f, 40.0f, 0.0f, 1.0f, 1);
        CHECK(!probe.active && probe.suspend_save_pending,
              "failed suspension leaves an inactive career pending save");
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              probe.suspend_save_pending && cr_load_file(argv[2], "CAREERT", &saved) == ST_OK &&
              saved.bank == bank && saved.pose[0] == 10.0f && saved.pose[1] == 20.0f,
              "a different owner does not consume the pending suspension");
        snprintf(probe.root, sizeof probe.root, "%s", argv[2]);
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              !probe.suspend_save_pending && cr_load_file(argv[2], "CAREERT", &saved) == ST_OK &&
              saved.bank == bank + 2 && saved.pose[0] == 30.0f && saved.pose[1] == 40.0f &&
              saved.pose[3] == 1.0f, "matching quit retries the suspended state");
        probe.st.bank = bank + 3;
        CHECK(ch_save_on_quit(&probe, argv[2], "CAREERT") == ST_OK &&
              cr_load_file(argv[2], "CAREERT", &saved) == ST_OK && saved.bank == bank + 2,
              "a second quit does not rewrite a completed suspension");
        CHECK(cr_save_file(argv[2], "CAREERT", &ch.st) == ST_OK,
              "restore the original suspension for the continue checks");
        probe.active = 1;
        snprintf(probe.root, sizeof probe.root, "%s/nonexistent/subdir", argv[2]);
        ch_suspend(&probe, 30.0f, 40.0f, 0.0f, 1.0f, 1);
        CHECK(!probe.active && probe.suspend_save_pending, "seed pending suspension before failed begin");
        CHECK(ch_begin(&probe, 0, argv[2], "NOSAVE", "GOLF", &gl) == CH_BEGIN_FAIL &&
              !probe.active && !probe.suspend_save_pending &&
              ch_save_on_quit(&probe, argv[2], "NOSAVE") == ST_OK,
              "failed switch clears the pending suspension and active session");
    }

    /* Reads the CAREERT save back through the *full* catalogue (that is the point: a save made on a data set
     * without the prologue still continues), so the stage/bank/owned-car assertions below hold. */
    static CareerHost again;
    CHECK(ch_init(&again, argv[1], &cat), "reinit");
    CHECK(ch_begin(&again, 0, argv[2], "CAREERT", "COROLLA", &gl), "continue: %s", again.last);
    printf("%s\n", again.last);
    CHECK(again.st.stage == 2 && again.st.bank == ch.st.bank, "continue restores stage/bank");
    CHECK(!strcmp(gl.car, "GOLF"), "continue uses career car (%s)", gl.car);
    CHECK(again.st.nowned == 1 && !strcmp(again.st.owned[0], "FOCUS") && again.st.region == 0,
          "owned car kept, still column A (region %d)", again.st.region);
    CHECK(ch_take_spawn(&again, sp) && sp[0] == 10.0f && sp[1] == 20.0f, "continue spawns at saved pose");

    /* a Stage 0 career saved before the lot choice continues into the lot */
    { char f[640]; snprintf(f, sizeof f, "%s/CAREER0", argv[2]); mkdir(f, 0700);
      snprintf(f, sizeof f, "%s/CAREER0/%s", argv[2], CR_FILE_NAME); remove(f); }
    /* On the full catalogue a new career now answers with the prologue, so the save is written here by hand: the
     * state of a career stopped before the lot choice (Stage 0, nothing owned, no intro) is what must resume. */
    static CareerHost z;
    static CareerState fresh;
    CHECK(ch_init(&z, argv[1], &cat), "reinit 0");
    cr_new_stage0(&fresh, &z.cd, 0);
    CHECK(cr_save_file(argv[2], "CAREER0", &fresh) == ST_OK, "write a pre-lot Stage-0 save");
    CHECK(ch_begin(&z, 0, argv[2], "CAREER0", "GOLF", &gl) == CH_BEGIN_LOT, "continue stage 0 without a car -> lot (%s)", z.last);
    CHECK(ch_lot_buy(&z, "PEUGOT", &gl), "buy PEUGOT");
    ch_suspend(&z, 1.0f, 2.0f, 0.0f, 0.0f, 1);
    CHECK(ch_begin(&z, 0, argv[2], "CAREER0", "GOLF", &gl) == CH_BEGIN_ROAM && !strcmp(gl.car, "PEUGOT") && z.st.stage == 0,
          "continue stage 0 with a car -> roam in it");

    /* story movies around a race: 0x499b7e before it, 0x513a50 after it */
    {
        static const struct { const char *race; int stage_after, won, before, after; const char *first[2], *last[2]; } want[] = {
            {"STAGE_1_DRIFT_1", 1, 1, 2, 0, {"Scene20_en", "DriftTut_en"}, {"", ""}},
            {"STAGE_1_DRAG_1", 2, 1, 1, 2, {"DragTut_en", ""}, {"Scene07_en", "UpperClass"}},
            {"S2_URL_1", 2, 1, 1, 1, {"Scene17_en", ""}, {"Scene08_en", ""}},
            {"S2_URL_1", 2, 0, 1, 0, {"Scene17_en", ""}, {"", ""}},
            {"S4_URL_7", 5, 1, 0, 1, {"", ""}, {"IndustWest", ""}},
            {"S5_CIRCUIT_36", 5, 1, 1, 1, {"Scene14_en", ""}, {"Scene15_en", ""}},
            {"S5_CIRCUIT_36", 5, 0, 1, 1, {"Scene14_en", ""}, {"Scene16_en", ""}},
        };
        char mv[CH_MAX_MOVIES][40];
        for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
            z.race = cd_find(&z.cd, cd_hash(want[i].race));
            z.resolved = 0;
            z.st.stage = (uint8_t)want[i].stage_after;
            z.st.nrec = 1;
            z.st.rec[0] = (CrRaceRec){.hash = cd_hash(want[i].race), .flags = want[i].won ? CR_REC_WON : 0};
            memset(mv, 0, sizeof mv);
            int n = ch_race_movies(&z, 0, mv);
            CHECK(n == want[i].before && !strcmp(mv[0], want[i].first[0]) && !strcmp(mv[1], want[i].first[1]),
                  "%s first movies %d %s %s", want[i].race, n, mv[0], mv[1]);
            CHECK(ch_race_movies(&z, 1, mv) == 0, "%s left without a result shows a movie", want[i].race);
            z.resolved = 1;
            memset(mv, 0, sizeof mv);
            n = ch_race_movies(&z, 1, mv);
            CHECK(n == want[i].after && !strcmp(mv[0], want[i].last[0]) && !strcmp(mv[1], want[i].last[1]),
                  "%s last movies %d %s %s", want[i].race, n, mv[0], mv[1]);
        }
    }

    printf("career_host_check: %d checks, %d failures\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
