/* career_walk -- plays the whole career on the installed data without rendering: every stage, sponsor, unlock, message,
 * outrun, unique part, magazine and DVD shoot, shop and save, up to the ending. It checks each step against the rules
 * read from the retail program (docs/parity/CAREER-WALK.md) and lists every dead end.
 * Usage: career_walk DATAROOT TMPDIR [-v | -s DIR]. -s also writes DIR/stageN for each stage, a data home (XDG_DATA_HOME)
 * whose career was saved when only the last race of the stage is missing, to look at the transitions in the game. Exit 0 ok, 1 failure, 77 data missing (SKIP). Prints names and counts only. */
#include "career.h"
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int fails, checks, verbose;
static const char *fixtures;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails <= 60) { \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

enum { WALK_ALL, WALK_SHORT, WALK_VISIBLE };   /* everything; shortest way; never looks for hidden races first */
static const char *const walk_name[] = {"everything", "shortest", "visible first"};
static CareerData cd;
static CareerState st;
static const char *data_dir;
static uint8_t opened[CD_MAX_RACES], offered[CD_MAX_RACES], shop_seen[CD_MAX_SHOPS], shop_found[CD_MAX_SHOPS];

static int is_done(uint32_t hash)
{
    for (int i = 0; i < st.nrec; i++) if (st.rec[i].hash == hash) return (st.rec[i].flags & CR_REC_WON) != 0;
    return 0;
}
/* The retail counters, counted here from the records and the data and not with the rules under test: world events
 * without the SUV ones (0x5004d0), sponsor events (0x5005a0) and URL events (0x500520). */
static int wins(int stage, int category)
{
    int n = 0;
    for (int i = 0; i < cd.nrace; i++) {
        const CdRace *r = &cd.race[i];
        n += r->stage == stage && r->category == category && r->suv != 1 && is_done(r->name_hash);
    }
    return n;
}
static const CdStage *stage_row(int stage)
{
    for (int i = 0; i < cd.nstage; i++) if (cd.stage[i].index == stage) return &cd.stage[i];
    return NULL;
}
static int awards_done(int stage)   /* 0x513490 */
{
    for (int i = 0; i < CR_DVD_COVERS; i++)
        if (cd.dvd_stage[i] == stage && (cd.dvd_required & (1u << i)) && !(st.dvd_mask & (1u << i))) return 0;
    return 1;
}
static int car_is_suv(void)
{
    int type = st.active < st.nowned ? cd_car_type(&cd, st.owned[st.active]) : -1;
    return type >= 8 && type <= 10;   /* 0x6103f0 */
}

/* Every offered event is allowed by the retail rules and can be entered at its place. */
static void check_offers(void)
{
    static int zone_used[CD_MAX_ZONES];
    memset(zone_used, 0, sizeof zone_used);
    int only_final = -1;
    const CdStage *row = stage_row(st.stage);
    int final_race = row && row->final_race ? cd_find(&cd, row->final_race) : -1;
    if (final_race >= 0 && cd.race[final_race].category == CD_CAT_WORLD && is_done(cd.race[final_race].unlock_arg) &&
        !is_done(row->final_race)) only_final = final_race;   /* 0x527dce */
    CHECK(st.races_ready && st.nactive <= CR_ACTIVE_MAX, "active list is not initialized or exceeds capacity");
    int counts[6] = {0}, hidden = 0;
    static const int discipline[] = {0, 4, 5, 1, 2};
    for (int i = 0; i < st.nactive; i++) {
        int at = cd_find(&cd, st.active_race[i]);
        CHECK(at >= 0, "unknown active event");
        for (int j = 0; j < i; j++) CHECK(st.active_race[j] != st.active_race[i], "duplicate active event");
        if (at < 0) continue;
        const CdRace *r = &cd.race[at];
        CHECK(r->stage == st.stage && !is_done(r->name_hash), "stale active event %s", r->name);
        hidden += r->hidden != 0;
        if (r->hidden || at == only_final) continue;
        if (r->suv == 1) counts[5]++;
        else if (r->category == CD_CAT_WORLD)
            for (int k = 0; k < 5; k++) counts[k] += r->type == discipline[k];
    }
    if (row && only_final < 0) {
        for (int k = 0; k < 6; k++)
            CHECK(row->active_limit[k] == -1 || counts[k] <= row->active_limit[k], "stage %d active type %d exceeds limit", st.stage, k);
        CHECK(row->hidden_limit == -1 || hidden <= row->hidden_limit, "stage %d hidden cap exceeded", st.stage);
    }
    for (int i = 0; i < cd.nrace; i++) {
        const CdRace *r = &cd.race[i];
        int member = 0;
        for (int j = 0; j < st.nactive; j++) member |= st.active_race[j] == r->name_hash;
        CHECK(cr_available(&st, &cd, i) == (member && cr_eligible(&st, &cd, i)), "%s differs from active list", r->name);
        if (!cr_available(&st, &cd, i)) continue;
        if (!offered[i] && verbose) printf("    offered %s\n", r->name);
        offered[i] = 1;
        CHECK(r->stage == st.stage, "%s offered in stage %d", r->name, st.stage);
        CHECK(!is_done(r->name_hash), "%s offered after its win", r->name);
        CHECK(r->nheat > 0, "%s has no course", r->name);
        CHECK(r->suv != 1 || car_is_suv(), "%s offered without an SUV", r->name);
        if (st.stage == 0) CHECK(st.nowned > 0, "%s offered before the car purchase", r->name);
        if (only_final >= 0) CHECK(i == only_final, "%s offered beside the last race", r->name);
        if (r->category == CD_CAT_WORLD && i == final_race)
            CHECK(only_final == i, "last race %s offered before its condition (world %d sponsor %d URL %d)", r->name,
                  wins(st.stage, CD_CAT_WORLD), wins(st.stage, CD_CAT_SPONSOR), wins(st.stage, CD_CAT_URL));
        if (r->unlock_mode == CD_UNLOCK_URL)       /* 0x513510 */
            CHECK(wins(st.stage, CD_CAT_WORLD) >= (int)(r->unlock_arg >> 16), "%s offered after %d of %u world wins",
                  r->name, wins(st.stage, CD_CAT_WORLD), r->unlock_arg >> 16);
        if (r->unlock_mode == CD_UNLOCK_URL_FINAL)
            CHECK(awards_done(st.stage) && wins(st.stage, CD_CAT_WORLD) >= (int)((r->unlock_arg >> 8) & 0xFF) &&
                  wins(st.stage, CD_CAT_SPONSOR) >= (int)((r->unlock_arg >> 16) & 0xFF) &&
                  wins(st.stage, CD_CAT_URL) >= (int)(r->unlock_arg >> 24),
                  "%s offered with world %d sponsor %d URL %d covers %d", r->name, wins(st.stage, CD_CAT_WORLD),
                  wins(st.stage, CD_CAT_SPONSOR), wins(st.stage, CD_CAT_URL), awards_done(st.stage));
        int z = cd_find_zone(&cd, r->locator_hash);
        CHECK(z >= 0, "%s has no place in the city", r->name);
        if (z < 0) continue;
        /* An SUV event may share a place with a normal one: the second opens when the first is won. */
        int first = zone_used[z] ? zone_used[z] - 1 : i;
        CHECK(first == i || (cd.race[first].suv == 1) != (r->suv == 1), "%s shares its place with %s", r->name, cd.race[first].name);
        zone_used[z] = first + 1;
        CHECK(cr_zone_hit(&st, &cd, cd.zone[z].cx, cd.zone[z].cy) == first, "%s cannot be entered at its place", r->name);
    }
}

static void check_shops(void)
{
    /* The player drives around: every hidden shop is closed until its place has been visited. */
    for (int i = 0; i < cd.nshop; i++) {
        int z = cd_find_zone(&cd, cd.shop[i].zone_hash);
        if (!cd.shop[i].hidden || cd.shop[i].open_stage > st.stage || z < 0 || shop_found[i]) continue;
        CHECK(!cr_shop_open(&st, &cd, i), "shop %s open before it was found", cd.shop[i].name);
        float shop_z = 0; cr_shop_height(&cd, i, &shop_z);
        CHECK(cr_shop_discover(&st, &cd, cd.zone[z].cx, cd.zone[z].cy, shop_z) == i, "shop %s cannot be found", cd.shop[i].name);
        CHECK(cr_shop_discover(&st, &cd, cd.zone[z].cx, cd.zone[z].cy, shop_z) == -1, "shop %s found twice", cd.shop[i].name);
        shop_found[i] = 1;
    }
    for (int i = 0; i < cd.nshop; i++) {
        if (!cr_shop_open(&st, &cd, i)) continue;
        if (!shop_seen[i] && verbose) printf("    shop open %s\n", cd.shop[i].name);
        shop_seen[i] = 1;
        CHECK(cd.shop[i].open_stage <= st.stage, "shop %s open in stage %d", cd.shop[i].name, st.stage);
    }
}

/* Write the save, read it back and write it again: nothing may be lost in any stage. */
static void save_reload(const char *tmp)
{
    static CareerState back;
    static uint8_t a[65536], b[65536];
    size_t na = cr_serialize(&st, a, sizeof a), nb;
    CHECK(na > 0, "stage %d save is empty", st.stage);
    CHECK(cr_save_file(tmp, "WALK", &st) == ST_OK && cr_load_file(tmp, "WALK", &back) == ST_OK, "stage %d save", st.stage);
    nb = cr_serialize(&back, b, sizeof b);
    CHECK(na == nb && !memcmp(a, b, na), "stage %d save differs after loading", st.stage);
    int l1[CD_MAX_RACES], l2[CD_MAX_RACES], n1 = cr_list(&st, &cd, l1, CD_MAX_RACES), n2 = cr_list(&back, &cd, l2, CD_MAX_RACES);
    CHECK(n1 == n2 && !memcmp(l1, l2, (size_t)n1 * sizeof *l1), "stage %d events differ after loading", st.stage);
    CHECK(st.shops_ready == back.shops_ready && st.nshop_seen == back.nshop_seen &&
          !memcmp(st.shop_seen, back.shop_seen, sizeof st.shop_seen), "found shops lost in the save");
    CHECK(st.nactive == back.nactive && st.race_seed == back.race_seed &&
          !memcmp(st.active_race, back.active_race, sizeof st.active_race), "stage %d active state differs after loading", st.stage);
    CHECK(cr_sponsor_pending(&st, &cd) == cr_sponsor_pending(&back, &cd), "stage %d sponsor offer differs after loading", st.stage);
    st = back;
}

static int new_messages;
static void messages(int shop)
{
    int from = st.nsms;
    cr_sms_deliver(&st, &cd, shop, 1000.0, 0);
    for (int i = from; i < st.nsms; i++) {
        int at = cd_find_sms(&cd, st.sms[i].hash);
        CHECK(at >= 0, "unknown message received");
        if (at >= 0 && verbose) printf("    message %s\n", cd.sms[at].name);
        new_messages++;
    }
}

static int race(int index, int lose_first)
{
    CrResult r = {.race_hash = cd.race[index].name_hash, .place = 2, .ncars = 4, .seconds = 100};
    CrOutcome o;
    if (lose_first) {
        int stage = st.stage;
        int64_t bank = st.bank;
        CHECK(cr_apply(&st, &cd, &r, NULL, NULL, &o) && st.stage == stage && st.bank == bank, "a lost race paid");
        CHECK(cr_available(&st, &cd, index), "%s cannot be tried again", cd.race[index].name);
    }
    r.place = 1;
    if (!cr_apply(&st, &cd, &r, NULL, NULL, &o)) { CHECK(0, "%s has no result", cd.race[index].name); return 0; }
    opened[index] = 1;
    if (verbose) printf("  won %s, bank %lld, stage %d\n", cd.race[index].name, (long long)st.bank, st.stage);
    return 1;
}

/* The game cannot load a career whose wheel is missing from the wheel archives. */
static int wheel_exists(const char *brand, int style)
{
    char path[1024], name[64];
    snprintf(path, sizeof path, "%s/CARS/WHEELS/GEOMETRY_%s.BIN", data_dir, brand);
    snprintf(name, sizeof name, "%s_STYLE%02d_", brand, style);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = strlen(name), at = 0;
    int c;
    while (at < n && (c = fgetc(f)) != EOF) at = c == name[at] ? at + 1 : c == name[0];
    fclose(f);
    return at == n;
}

/* The body shop's wheels and single parts, installed as the garage screen does it. Keeps a set that raises the rating. */
static int fit_config(int shop)
{
    static const char *const brands[] = {"ENKEI", "OZ", "BBS", "VOLK", "RACINGHART", "KONIG", "ADVAN", "5ZIGEN", "LOWENHART",
        "LEXANI", "GIANELLE", "MOMO", "AVUS", "GIOVANNA", "DAVIN", "OASIS"};
    static CareerState t, best;
    int have = cr_visual_points(&st, &cd), top = have;
    for (int i = 0; i < 16 * 10; i++) {
        t = st;
        GarageConfig c = t.config[t.active];
        snprintf(c.rim_brand, sizeof c.rim_brand, "%s", brands[i / 10]);
        c.rim_style = i % 10 + 1;
        if (cr_shop_install(&t, &cd, shop, &c) != ST_OK) continue;
        int p = cr_visual_points(&t, &cd);
        if (p > top && wheel_exists(c.rim_brand, c.rim_style)) { top = p; best = t; }
    }
    /* Single parts: kit pieces, own styles and the shared libraries, as far as the parts table lists them. */
    for (int slot = 0; slot < N2_PART_COUNT; slot++)
        for (int value = 2; value < 5300; value++) {
            CrVisualOffer offer;
            if (!cr_body_offer(&st, &cd, slot, value, NULL, &offer) || !offer.open || offer.installed) continue;
            t = st;
            GarageConfig c = t.config[t.active];
            c.car.parts[slot] = value;
            if (cr_shop_install(&t, &cd, shop, &c) != ST_OK) continue;
            int p = cr_visual_points(&t, &cd);
            if (p > top) { top = p; best = t; }
        }
    if (top == have) return 0;
    st = best;
    return 1;
}

/* The best open flame design on a free layer, in the first open vinyl colour. */
static int buy_vinyl(void)
{
    static CareerState t, best;
    int shop = -1, have = cr_visual_points(&st, &cd), top = have;
    uint32_t key = 0, colour[CR_VINYL_COLORS];
    int32_t paid;
    for (int i = 0; i < cd.nshop && shop < 0; i++) if (cr_vinyl_shop_open(&st, &cd, i)) shop = i;
    for (int i = 0; i < cd.npaint && !key; i++) if (cd.paint[i].group == CD_PAINT_VINYL && cr_paint_open(&st, &cd, i)) key = cd.paint[i].key;
    if (shop < 0 || !key) return 0;
    for (int layer = 0; layer < CR_VINYL_LAYERS; layer++) {
        if (st.vinyl[st.active][layer].design) continue;
        for (int n = 1; n < 100; n++) {
            char design[16];
            snprintf(design, sizeof design, "FLAME_%03d", n);
            const CdVisualPart *part = cr_vinyl_part(&cd, design, NULL);
            if (!part) continue;
            for (int i = 0; i < CR_VINYL_COLORS; i++) colour[i] = i < part->colours ? key : 0;
            t = st;
            if (cr_vinyl_buy(&t, &cd, shop, layer, NULL, design, colour, &paid) != CR_PERF_OK) continue;
            if (cr_visual_points(&t, &cd) > top) { top = cr_visual_points(&t, &cd); best = t; }
        }
        break;
    }
    if (top == have) return 0;
    st = best;
    return 1;
}

/* Buy visual parts in the open shops until the car has `stars` stars. */
static int raise_parts(int stars)
{
    static CrVisualOffer offer[CR_VIS_MAX_OFFERS];
    static const int roots[] = {CR_VIS_BODY, CR_VIS_SPECIALTY, CR_VIS_DECALS};
    static const int types[] = {CD_SHOP_BODY, CD_SHOP_SPECIALTY, CD_SHOP_PAINT};
    for (int guard = 0; guard < 400 && cr_star_rating(&st, &cd) < stars; guard++) {
        int have = cr_visual_points(&st, &cd), best = 0, bshop = -1, bgroup = 0, bslot = 0, bpaint = -1;
        uint32_t bkey = 0;
        for (int k = 0; k < 3; k++) {
            int shop = -1, group[64], ng = 0;
            for (int i = 0; i < cd.nshop && shop < 0; i++)
                if (cd.shop[i].type == types[k] && cr_shop_open(&st, &cd, i)) shop = i;
            if (shop < 0) continue;
            group[ng++] = roots[k];
            for (int g = 0; g < ng; g++) {
                CrVisualMenu rows[CR_VIS_MAX_MENU];
                int nr = cr_visual_menu(group[g], rows);
                for (int i = 0; i < nr; i++) {
                    if (rows[i].id >= CD_VISUAL_SLOTS) { if (ng < 64) group[ng++] = rows[i].id; continue; }
                    int no = cr_visual_offers(&st, &cd, group[g], (unsigned)rows[i].id, offer);
                    for (int j = 1; j < no; j++) {
                        if (!offer[j].open || offer[j].installed || offer[j].price > st.bank) continue;
                        static CareerState t;
                        t = st;
                        if (cr_visual_buy(&t, &cd, shop, group[g], (unsigned)rows[i].id, offer[j].part->key) != CR_PERF_OK) continue;
                        int gain = cr_visual_points(&t, &cd) - have;
                        if (gain > best) { best = gain; bshop = shop; bgroup = group[g]; bslot = rows[i].id; bkey = offer[j].part->key; }
                    }
                }
            }
        }
        /* Paint counts towards the rating and has its own purchase. */
        for (int i = 0; bshop < 0 && i < cd.nshop; i++) {
            if (cd.shop[i].type != CD_SHOP_PAINT || !cr_shop_open(&st, &cd, i)) continue;
            for (int j = 0; j < cd.npaint; j++) {
                static CareerState t;
                int32_t paid;
                if (!cr_paint_open(&st, &cd, j) || cr_paint_price(&cd, j) > st.bank) continue;
                t = st;
                if (cr_paint_buy(&t, &cd, i, j, &paid) != CR_PERF_OK) continue;
                int gain = cr_visual_points(&t, &cd) - have;
                if (gain > best) { best = gain; bpaint = j; bgroup = i; }
            }
            break;
        }
        if (bpaint >= 0) {
            int32_t paid;
            if (cr_paint_buy(&st, &cd, bgroup, bpaint, &paid) != CR_PERF_OK) break;
            continue;
        }
        if (bshop < 0) {
            int body = -1;
            for (int i = 0; i < cd.nshop && body < 0; i++) if (cd.shop[i].type == CD_SHOP_BODY && cr_shop_open(&st, &cd, i)) body = i;
            if ((body < 0 || !fit_config(body)) && !buy_vinyl()) break;
            continue;
        }
        if (cr_visual_buy(&st, &cd, bshop, bgroup, (unsigned)bslot, bkey) != CR_PERF_OK) break;
    }
    return cr_star_rating(&st, &cd) >= stars;
}

/* Another trunk layout can cost points at first and then hold more parts. Try each open one, as a player would. */
static int raise_stars(int stars)
{
    static CrVisualOffer offer[CR_VIS_MAX_OFFERS];
    static CareerState start, best;
    if (raise_parts(stars)) return 1;
    int shop = -1, top = cr_visual_points(&st, &cd);
    for (int i = 0; i < cd.nshop && shop < 0; i++) if (cd.shop[i].type == CD_SHOP_SPECIALTY && cr_shop_open(&st, &cd, i)) shop = i;
    start = best = st;
    int no = shop < 0 ? 0 : cr_visual_offers(&start, &cd, CR_VIS_AUDIO, 34, offer);
    for (int j = 1; j < no; j++) {
        if (!offer[j].open || offer[j].installed) continue;
        st = start;
        if (cr_visual_buy(&st, &cd, shop, CR_VIS_AUDIO, 34, offer[j].part->key) != CR_PERF_OK) continue;
        if (raise_parts(stars)) return 1;
        if (cr_visual_points(&st, &cd) > top) { top = cr_visual_points(&st, &cd); best = st; }
    }
    st = best;
    return 0;
}

/* Accept every invitation the player can answer now, by driving to it as the game does. */
static int answer_invitations(int stage)
{
    int n = 0;
    const int count[] = {0, cd.nmagazine, CR_DVD_COVERS, cd.nunique};
    for (int kind = CR_AWARD_MAGAZINE; kind <= CR_AWARD_UNIQUE; kind++) for (int i = 0; i < count[kind]; i++) {
        CrAward a = {(CrAwardKind)kind, i};
        CrAwardFlow f = {0};
        if (!cr_award_start(&f, &st, &cd, a)) continue;
        int z = cr_award_zone(&cd, a);
        if (f.page == CR_AWARD_DRIVE) cr_award_tick(&f, &st, &cd, cd.zone[z].cx, cd.zone[z].cy, 1.0);
        for (int guard = 0; guard < 3 && f.page >= CR_AWARD_CONFIRM && f.page != CR_AWARD_REWARD; guard++)
            if (!cr_award_confirm(&f, &st, &cd, 0)) break;
        if (kind == CR_AWARD_UNIQUE) {
            const GarageConfig *cfg = &st.config[st.active];
            CHECK(f.page == CR_AWARD_IDLE, "stage %d unique part %d cannot be taken", stage, i);
            CHECK(!cfg->rim_brand[0] || (!strcmp(cfg->rim_brand, "NFSU") && cfg->rim_style <= 2) || wheel_exists(cfg->rim_brand, cfg->rim_style),
                  "stage %d unique part %d gives wheel %s style %d without geometry", stage, i, cfg->rim_brand, cfg->rim_style);
        } else CHECK(f.page == CR_AWARD_REWARD, "stage %d shoot kind %d number %d cannot be finished", stage, kind, i);
        n++;
    }
    return n;
}

static int pick(int mode)
{
    int best = -1, score = -1;
    for (int i = 0; i < cd.nrace; i++) {
        const CdRace *r = &cd.race[i];
        if (!cr_available(&st, &cd, i)) continue;
        int s = 10;
        if (mode == WALK_ALL) s = r->unlock_mode == CD_UNLOCK_URL_FINAL ? 1 : r->category == CD_CAT_URL ? 5 : 10;
        else if (r->category == CD_CAT_URL) s = 30;
        else if (r->category == CD_CAT_SPONSOR) s = 20;
        if (mode == WALK_VISIBLE && r->hidden) s = 2;
        if (s > score) { score = s; best = i; }
    }
    return best;
}

static const char *inst[CD_MAX_UNLOCKS + 8];
static int ninst;

/* Change to the first owned car that is (or is not) an SUV; buy one when it is unlocked. */
static int drive_suv(int suv)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < st.nowned; i++) {
            int type = cd_car_type(&cd, st.owned[i]);
            if ((type >= 8 && type <= 10) != suv) continue;
            st.active = (uint8_t)i;
            snprintf(st.car, sizeof st.car, "%s", st.owned[i]);
            cr_refresh(&st, &cd);
            return 1;
        }
        CrOutcome o;
        if (suv && pass == 0) {
            int32_t price = cr_rule_car_price(&cd, "ESCALADE");
            int64_t purchase_bank = st.bank;
            int result = cr_lot_buy(&st, &cd, inst, ninst, "ESCALADE", &o);
            if (result == CR_LOT_E_LOCKED) return 0;
            if (result == CR_LOT_E_FUNDS) {
                int guard = 0;
                CHECK(price > st.bank, "SUV purchase reported insufficient funds despite balance");
                while (st.bank < price && guard++ < 10000) {
                    int64_t before = st.bank;
                    int32_t reward = cr_apply_outrun(&st, &cd, 1);
                    CHECK(reward > 0 && st.bank == before + reward, "SUV funding outrun did not pay correctly");
                    if (reward <= 0 || st.bank != before + reward) break;
                }
                CHECK(st.bank >= price, "SUV funding did not reach the car price");
                if (st.bank < price) return 0;
                purchase_bank = st.bank;
                result = cr_lot_buy(&st, &cd, inst, ninst, "ESCALADE", &o);
            }
            CHECK(result == CR_LOT_OK && cr_owns(&st, "ESCALADE"), "unlocked SUV purchase failed (%d)", result);
            if (result != CR_LOT_OK) return 0;
            CHECK(st.bank == purchase_bank - price, "SUV purchase charged an incorrect price");
        }
    }
    return 0;
}

static void begin(void)
{
    CrLotCar lot[64];
    CrOutcome o;
    static char names[64][32];
    int n = 0, list[CD_MAX_RACES], crib = cd_find_shop(&cd, cd_hash("CRIB_1")), dealer = cd_find_shop(&cd, cd_hash("CC_CAR_LOT_1"));
    static const char *const all[] = {"3000GT", "350Z", "A3", "CELICA", "CIVIC", "COROLLA", "ECLIPSE", "ESCALADE", "FOCUS",
        "G35", "GOLF", "GTO", "HUMMER", "IMPREZAWRX", "IS300", "LANCEREVO8", "MIATA", "MUSTANGGT", "NAVIGATOR", "NEON",
        "PEUGOT106", "PEUGOT", "CORSA", "RSX", "RX7", "RX8", "SENTRA", "SKYLINE", "SUPRA", "TIBURON", "TT", "240SX"};
    for (unsigned i = 0; i < sizeof all / sizeof all[0] && n < CD_MAX_UNLOCKS + 8; i++)
        if (cd_car_type(&cd, all[i]) >= 0) { snprintf(names[n], 32, "%s", all[i]); inst[n] = names[n]; n++; }
    ninst = n;
    cr_new_stage0(&st, &cd, cr_region_pick(&cd, inst, n));
    cr_new_intro(&st, &cd, "350Z", st.region);
    CHECK(cr_list(&st, &cd, list, CD_MAX_RACES) == 0, "events offered before the car purchase");
    CHECK(!cr_shop_open(&st, &cd, crib), "the garage is open before the car purchase");
    CHECK(cr_shop_open(&st, &cd, dealer), "the first car lot is closed");
    messages(-1);
    (void)0;
    int nl = cr_lot_list(&st, &cd, inst, n, lot, 64);
    CHECK(nl > 0, "the first car lot is empty");
    if (nl < 1) return;
    CHECK(cr_lot_buy(&st, &cd, inst, n, lot[0].name, &o) == CR_LOT_OK, "the first car cannot be bought");
    messages(dealer);
    CHECK(cr_list(&st, &cd, list, CD_MAX_RACES) == 2, "stage 0 offers %d events after the purchase", cr_list(&st, &cd, list, CD_MAX_RACES));
    CHECK(cr_shop_open(&st, &cd, crib), "the garage is closed after the car purchase");
    check_offers();
}

static void walk(int mode, const char *tmp)
{
    int stage = -1, finished = 0, lost = 0;
    int crib = cd_find_shop(&cd, cd_hash("CRIB_1"));
    memset(opened, 0, sizeof opened); memset(offered, 0, sizeof offered); memset(shop_seen, 0, sizeof shop_seen); memset(shop_found, 0, sizeof shop_found);
    new_messages = 0;
    printf("walk: %s\n", walk_name[mode]);
    begin();
    CrOutcome o;
    if (mode == WALK_ALL) for (int i; (i = pick(mode)) >= 0 && st.stage == 0;) { race(i, 0); messages(-1); }
    CHECK(cr_objective_done(&st, &cd, crib, &o) && st.stage == 1, "the garage does not start stage 1");
    messages(crib);
    for (int guard = 0; guard < 2000; guard++) {
        if (st.stage != stage) {
            stage = st.stage;
            save_reload(tmp);
            const CdStage *row = stage_row(stage);
            printf("  stage %d: bank %lld, %d messages, cars %d, stars %d\n", stage, (long long)st.bank, st.nsms, st.nowned,
                   cr_star_rating(&st, &cd));
            if (row && row->nsponsors)
                CHECK(!cr_sponsor_pending(&st, &cd), "stage %d offers its sponsors before a world win", stage);
            lost = 0;
        }
        messages(guard % 7 == 0 ? crib : -1);
        check_shops();
        check_offers();
        if (cr_sponsor_pending(&st, &cd)) {
            CHECK(wins(stage, CD_CAT_WORLD) >= 1, "stage %d sponsors offered before a world win", stage);
            int n = 0, first = -1;
            for (int i = 0; i < cd.nsponsor; i++) if (cr_sponsor_eligible(&st, &cd, i)) { if (first < 0) first = i; n++; }
            CHECK(cr_sponsor_choose(&st, &cd, first), "stage %d sponsor cannot be signed", stage);
            printf("  stage %d: %d sponsors offered, signed %s\n", stage, n, cd.sponsor[first].name);
        }
        if (mode == WALK_ALL && stage >= 1) for (int i = 0; i < 20; i++) if (st.outrun_wins[stage] < 12) cr_apply_outrun(&st, &cd, i != 1);
        if (mode == WALK_ALL) answer_invitations(stage);
        if (mode == WALK_ALL && stage >= 2 && drive_suv(1)) {
            check_offers();
            for (int guard = 0; guard < cd.nrace; guard++) {
                int next = -1;
                for (int i = 0; i < cd.nrace && next < 0; i++)
                    if (cd.race[i].suv == 1 && cr_available(&st, &cd, i)) next = i;
                if (next < 0) break;
                int world = wins(stage, CD_CAT_WORLD);
                race(next, 0);
                CHECK(wins(stage, CD_CAT_WORLD) == world && st.stage == stage, "%s counts as a world win", cd.race[next].name);
            }
            drive_suv(0);
        }
        /* The last race needs the covers: look at them when nothing but the last race is missing. */
        if (!awards_done(stage)) {
            int cap = cr_dvd_cap_stage(&cd, stage);
            if (raise_stars(cap)) { messages(-1); answer_invitations(stage); }
        }
        const CdStage *row = stage_row(st.stage);
        if (row && row->final_race && is_done(row->final_race) && awards_done(st.stage) && !stage_row(st.stage + 1)) { finished = 1; break; }
        int i = pick(mode);
        if (i < 0) {
            CHECK(0, "dead end in stage %d: world %d sponsor %d URL %d covers %d stars %d bank %lld", stage, wins(stage, CD_CAT_WORLD),
                  wins(stage, CD_CAT_SPONSOR), wins(stage, CD_CAT_URL), awards_done(stage), cr_star_rating(&st, &cd), (long long)st.bank);
            break;
        }
        if (fixtures && mode == WALK_SHORT && row && (cd.race[i].name_hash == row->final_race || (stage == 1 && st.won == 4))) {
            static StProfile profile;
            char root[600];
            snprintf(root, sizeof root, "%s/stage%d/OpenUG2/NFS Underground 2/OPENUG2", fixtures, stage);
            for (char *p = root + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(root, 0700); *p = '/'; }
            mkdir(root, 0700);
            *strrchr(root, '/') = 0;
            st_profile_defaults(&profile, 0);
            snprintf(profile.name, sizeof profile.name, "OPENUG2");
            CHECK(st_profile_save(root, &profile) == ST_OK && cr_save_file(root, "OPENUG2", &st) == ST_OK, "save in %s", root);
        }
        int before = st.stage, last = row && cd.race[i].name_hash == row->final_race;
        race(i, mode == WALK_VISIBLE && !cd.race[i].suv && lost++ % 2 == 0);
        if (row && row->final_race && st.stage != before) CHECK(is_done(row->final_race), "stage %d ended without its last race", before);
        if (last && awards_done(before) && stage_row(before + 1)) CHECK(st.stage == before + 1, "stage %d does not end with its last race", before);
    }
    CHECK(finished, "the career does not end");
    messages(-1);
    int list[CD_MAX_RACES];
    CHECK(cr_list(&st, &cd, list, CD_MAX_RACES) == 0, "%d events left after the ending", cr_list(&st, &cd, list, CD_MAX_RACES));
    save_reload(tmp);
    printf("  end: finished %d, bank %lld, reputation %u, %u wins, %d messages, magazines %d, DVDs %d\n", finished, (long long)st.bank,
           st.rep, st.won, st.nsms, cr_mag_count(&st), cr_dvd_count(&st));
    int miss = 0;
    for (int i = 0; i < cd.nsms; i++) {
        int have = 0;
        for (int j = 0; j < st.nsms; j++) have |= st.sms[j].hash == cd.sms[i].name_hash;
        if (!have) { miss++; if (verbose || (mode == WALK_ALL && cd.sms[i].kind != CD_SMS_TIP)) printf("  message never sent: %s\n", cd.sms[i].name); }
        if (cd.sms[i].name_hash == cd_hash("SMS_END_OF_GAME_MESSAGE")) CHECK(have, "the final message is missing");
    }
    printf("  messages never sent: %d of %d\n", miss, cd.nsms);
    if (mode != WALK_ALL) return;
    for (int i = 0; i < cd.nrace; i++) if (!opened[i] && cd.race[i].type != CD_TYPE_SCRIPTED && cd.race[i].category != CD_CAT_SPONSOR &&
        cd.race[i].stage > 0 && (fails++, 1)) printf("  event never offered: %s\n", cd.race[i].name);
    for (int i = 0; i < cd.nshop; i++) if (!shop_seen[i]) printf("  shop never open: %s\n", cd.shop[i].name);
    for (int i = 0; i < cd.nulk; i++) for (int l = 0; l < 3; l++)
        if (cd.ulk[i].l[l].type != CD_ULK_NEVER && !cr_unlock_ok(&st, &cd, cd.ulk[i].id, l + 1))
            printf("  part level never open: id %u level %d type %d value %u@%u\n", cd.ulk[i].id, l + 1, cd.ulk[i].l[l].type,
                   cd.ulk[i].l[l].value & 0xFFFF, cd.ulk[i].l[l].value >> 16);
}

int main(int argc, char **argv)
{
    char f[600];
    if (argc < 3) { fprintf(stderr, "usage: career_walk DATAROOT TMPDIR [-v]\n"); return 2; }
    verbose = argc > 3 && !strcmp(argv[3], "-v");
    if (argc > 4 && !strcmp(argv[3], "-s")) fixtures = argv[4];
    data_dir = argv[1];
    if (getenv("WALK_SEED")) cr_race_seed((uint32_t)strtoul(getenv("WALK_SEED"), NULL, 0));
    if (!cd_load(&cd, argv[1])) { printf("SKIP: %s\n", cd.error); return 77; }
    snprintf(f, sizeof f, "%s/WALK", argv[2]); mkdir(f, 0700);
    for (int mode = WALK_ALL; mode <= WALK_VISIBLE; mode++) walk(mode, argv[2]);
    printf("career_walk: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
