/* career.c -- career state, rules and save (OpenUG2 M6-S1). See career.h. Pure C99 + stdio. */
#include "career.h"
#include "settings.h"
#include <stdio.h>
#include <string.h>

#define CR_BUF_MAX 16384u
/* TLV 11 (schema 7 cover snapshot) adds 8 + 16. */
#define CR_B_MAX   (8u + 16u + 8u + 4u * CD_MAX_STAGES + 12u + 8u * CD_MAX_SMS + 8u + 48u * CR_MAX_OWNED + 8u + 88u * CR_MAX_OWNED + 8u + 24u + 8u + 4u * CD_MAX_RACES * 2u + 8u + 32u + 8u + 16u + 8u + 4u + 32u * CR_MAX_OWNED + 8u + 64u * CR_MAX_OWNED + 4096u)  /* + TLV 10 vinyls */

/* ---- lookups (static; no dependency on career_data.c) ---- */
static int find_race(const CareerData *cd, uint32_t hash)
{
    int i;
    for (i = 0; i < cd->nrace; i++) if (cd->race[i].name_hash == hash) return i;
    return -1;
}
static int find_zone(const CareerData *cd, uint32_t hash)
{
    int i;
    for (i = 0; i < cd->nzone; i++) if (cd->zone[i].hash == hash) return i;
    return -1;
}
static int find_rec(const CareerState *s, uint32_t hash)
{
    int i;
    for (i = 0; i < s->nrec; i++) if (s->rec[i].hash == hash) return i;
    return -1;
}
static const CdStage *find_stage(const CareerData *cd, int index)
{
    int i;
    for (i = 0; i < cd->nstage; i++) if (cd->stage[i].index == index) return &cd->stage[i];
    return NULL;
}
static int find_shop(const CareerData *cd, uint32_t hash)
{
    int i;
    for (i = 0; i < cd->nshop; i++) if (cd->shop[i].hash == hash) return i;
    return -1;
}
/* ug_hash of the upper-cased name (same as cd_hash; kept local like the lookups above) */
static uint32_t name_hash(const char *s)
{
    uint32_t h = 0xFFFFFFFFu;
    for (; *s; s++) {
        uint8_t c = (uint8_t)*s;
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32);
        h = h * 33u + c;
    }
    return h;
}
static int race_done(const CareerState *s, uint32_t hash)
{
    int k = find_rec(s, hash);
    return k >= 0 && (s->rec[k].flags & CR_REC_WON);
}
static void set_name(char dst[32], const char *src)
{
    size_t i;
    for (i = 0; i < 31 && src && src[i]; i++) dst[i] = src[i];
    for (; i < 32; i++) dst[i] = 0;
}

/* ---- [inferred] rules, one small function each ---- */
CrReward cr_reward_placeholder(void *user, const CdRace *race, const CrResult *res, int first_win)
{
    CrReward r = {0, 0};
    (void)user;
    if (race && res && first_win && res->place == 1 && !res->failed && !res->aborted) {
        r.cash = (int32_t)race->purse;
        r.rep = (int32_t)race->rep_base;
    }
    return r;
}
/* career status helpers are defined below the save code; the stage gate and advance() use them. */
int cr_covers_sync(CareerState *s, const CareerData *cd);
int cr_dvd_covers_met(const CareerState *s, const CareerData *cd, int stage);
int cr_world_wins_total(const CareerState *s, const CareerData *cd);
int cr_star_rating(const CareerState *s, const CareerData *cd);
static int rule_is_win(const CrResult *r) { return r->place == 1 && !r->failed && !r->aborted; }
/* [inferred] which categories count toward stage completion: everything except the intro/scripted category. */
static int rule_counts_for_stage(const CdRace *r) { return r->category != CD_CAT_INTRO; }
/* [inferred] visibility of a won race on the map. */
static int rule_hidden_by_win(const CrRaceRec *rec) { return CR_HIDE_WON && rec && (rec->flags & CR_REC_WON); }

/* first wins in `stage`, optionally restricted to a category (cat < 0 = all counted categories) */
static int count_wins(const CareerState *s, const CareerData *cd, int stage, int cat)
{
    int i, n = 0;
    for (i = 0; i < s->nrec; i++) {
        int ri;
        const CdRace *r;
        if (!(s->rec[i].flags & CR_REC_WON)) continue;
        ri = find_race(cd, s->rec[i].hash);
        if (ri < 0) continue;
        r = &cd->race[ri];
        if (r->stage != stage || !rule_counts_for_stage(r)) continue;
        if (cat >= 0 && r->category != cat) continue;
        n++;
    }
    return n;
}
int cr_stage_wins(const CareerState *s, const CareerData *cd, int stage) { return count_wins(s, cd, stage, -1); }

int cr_stage_complete(const CareerState *s, const CareerData *cd)
{
    const CdStage *st = find_stage(cd, s->stage);
    if (!st) return 0;
    if (st->final_race) {   /* [inferred] story stage: done when its final scripted event is done */
        int f = find_race(cd, st->final_race);
        if (f >= 0 && cd->race[f].type == CD_TYPE_SCRIPTED) return race_done(s, st->final_race);
    }
    if (count_wins(s, cd, s->stage, -1) < st->req_total) return 0;
    if (count_wins(s, cd, s->stage, CD_CAT_URL) < st->req_url) return 0;
    if (st->nsponsors != 0 && count_wins(s, cd, s->stage, CD_CAT_SPONSOR) < st->req_sponsor) return 0;
    /* [data] A stage also requires req_dvd (0x34A18 +0x2F) DVD covers: 0,0,1,2,3,4. The stage's own award
     * rows offer exactly that many star levels (docs/parity/CAREER-STATUS.md 4), so the test is the car's
     * visual rating against the pool boundary - see cr_dvd_covers_met. Reads the rating straight from the
     * state, so this getter stays const; the cached masks are refreshed by advance()/load via cr_covers_sync. */
    if (!cr_dvd_covers_met(s, cd, s->stage)) return 0;
    return 1;
}

void cr_new(CareerState *s, const CareerData *cd, const char *car)
{
    (void)cd;
    memset(s, 0, sizeof *s);
    s->sms_ready = 1;
    s->started = 1; s->stage = 1; s->intro_done = 1;
    s->region = CR_REGION_UNKNOWN;
    if (car) { strncpy(s->car, car, sizeof s->car - 1); s->car[sizeof s->car - 1] = 0; }
    if (s->car[0]) { set_name(s->owned[0], s->car); s->nowned = 1; }
}

void cr_new_stage0(CareerState *s, const CareerData *cd, int region)
{
    (void)cd;
    memset(s, 0, sizeof *s);
    s->sms_ready = 1;
    s->started = 1; s->stage = 0; s->intro_done = 0;
    s->region = (region == 0 || region == 1) ? (uint8_t)region : (uint8_t)CR_REGION_UNKNOWN;
}

/* ---- retail career start (docs/parity/M6-CAREER.md "Career start sequence") ----
 * installed()/set_name() are declared below with the other helpers. */
static int installed(const char *const *inst, int n, uint32_t hash);
static void set_name(char dst[32], const char *src);

/* [inferred] The scripted drive of the sequence is Stage 0's first playable (non-scripted) race, which is
 * `hidden` and unlocks scripted with no argument ([data] STAGE_0_CIRCUIT_0, event 4011, 2 laps): it is the only
 * Stage-0 race a Stage-0 career could not otherwise reach. The no-shop clause keeps the car-lot objective - also
 * hidden, scripted and argument-free, but it opens CC_CAR_LOT_1 - from posing as the drive.
 * -1 when the data has none. */
int cr_intro_race(const CareerState *s, const CareerData *cd)
{
    int i;
    if (!s || !cd) return -1;
    for (i = 0; i < cd->nrace; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage == s->stage && r->type != CD_TYPE_SCRIPTED && r->hidden &&
            r->unlock_mode == CD_UNLOCK_SCRIPTED && !r->unlock_arg && !r->shop_hash) return i;
    }
    return -1;
}

/* [data] Stage 0's opening is the scripted objective with no unlock argument (retail DDAY_EVENT_A, which opens the
 * CC_CAR_LOT_1 car lot); the objective gated behind it (DDAY_EVENT_B) is not the opening. -1 when the stage has
 * none. */
int cr_intro_lot(const CareerState *s, const CareerData *cd)
{
    int i;
    if (!s || !cd) return -1;
    for (i = 0; i < cd->nrace; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage == s->stage && r->type == CD_TYPE_SCRIPTED &&
            r->unlock_mode == CD_UNLOCK_SCRIPTED && !r->unlock_arg && r->shop_hash) return i;
    }
    return -1;
}

/* [data] The story car of the opening rides on the car-lot objective (DDAY_EVENT_A's preset_hash names the
 * GLOBALB 0x80030220 row DDAY_PLAYER_CAR, which carries the 350Z), while the drive row's preset stays empty; so
 * the race's own preset wins and the lot row's (lot, a cr_intro_lot index) is the fallback. out is emptied and 0
 * returned when neither has a preset, the preset table is missing, or its car is not installed (inst). */
int cr_intro_car(const CareerData *cd, int lot, const CdRace *race, const char *const *inst, int n, char out[32])
{
    uint32_t ph = 0;
    int p, k;
    if (out) out[0] = 0;
    if (!cd || !race || !out) return 0;
    if (race->preset_hash) ph = race->preset_hash;
    else if (lot >= 0 && lot < cd->nrace && cd->race[lot].preset_hash) ph = cd->race[lot].preset_hash;
    if (!ph) return 0;
    p = cd_find_preset(cd, ph);
    if (p < 0 || !cd->preset[p].car[0]) return 0;
    k = installed(inst, n, cd->preset[p].car_hash);
    if (k < 0 || !inst[k] || !inst[k][0]) return 0;
    set_name(out, inst[k]);
    return 1;
}

/* The retail state after the prologue: Stage 0, intro done, the scripted car *lent* (driven, not owned - see the
 * body), the car-lot objective still open because the lot purchase is what closes it. Keeps the region column. */
void cr_new_intro(CareerState *s, const CareerData *cd, const char *car, int region)
{
    cr_new_stage0(s, cd, region);
    s->intro_done = 1;
    /* The opening car is lent, not given: it is what the player drives (s->car) and nothing more. It stays out of
     * owned[], which is what keeps it unstorable, un-upgradeable and unsellable - every one of those paths indexes
     * owned[] through the active car - and it is why the player still has to buy a starter car (nowned is 0, so the
     * host's must-buy lot is still a must-buy lot). cr_lot_buy replaces s->car with the purchased car, which is the
     * loan being handed back; nothing has to revoke it. */
    if (car && car[0]) set_name(s->car, car);
    /* The car-lot objective (DDAY_EVENT_A) is deliberately left open: the purchase that closes it is a real one
     * made at the lot, and cr_lot_buy already resolves an objective whose shop is a car lot. */
}

/* Retail spawns the player at the airport after the opening (owner report). The spot is derived, not invented: the
 * opening's own locator zone - [data] Stage 0: CIRCUIT_0, the zone STAGE_0_CIRCUIT_0 is parked on - at its centre
 * (353 -485), which is not the car lot's shop marker (-720 -876) or any other shop marker. Data without that
 * locator falls back to [inferred] the free-roam zone centre closest to the airport corner (the smallest x and y
 * in the city - the airport is L4RA's north-west cluster [data] STREAML4RA.BUN). z/heading stay 0 so the host
 * picks the nearest road and its stored heading. Returns 0 when there is no zone. */
/* [inferred: retail gameplay, from an owner capture of the opening] After the drive, the player is left
 * *parked* in the airport car park: in a marked bay, squared up to the terminal facade, with the departures
 * road and the glass front 40-80 m ahead and the car lot objective off to the left. The shipped data has no
 * airport marker or zone to place that (docs/parity/M6-CAREER.md "Career start sequence"), so the pose is
 * derived from the airport's own geometry, measured in the frame the engine draws it (--career-airport-survey,
 * reports/parity/ax/survey/survey.log):
 *   - XB_IP_AIRPORTPARKBLD_1A_00, the airport car park building, X[1738.6..1829.7] Y[-817.8..-634.2];
 *   - XB_AIRPORTENTB_1A_GH_00, the terminal entrance facade, its front edge at Y=-835.1, X[1663.5..1700.5];
 *   - the deck every airport mesh stands on, Z 23.8..46.1 (so 24.4 is the standing surface, not a guess).
 * The pose below is the open apron in front of that facade, ~105 m of road (45 m straight ahead) from the
 * glass, inside the IP area code the engine fuses onto the nav nodes out there, with CC_CAR_LOT_1 2976 m of
 * road away on a 108-node A* route - a route that leaves to the west and then south, so the GPS arrow from
 * this bay points left of the terminal, which is what the owner's capture of the retail hand-over shows.
 *
 * It is a pose, not a placeable rule: it is only used once, at the hand-over, and it is stored exactly like
 * any other free-roam pose (so an older save, which never sets intro_done, still resumes where it was left).
 * Data without the airport at all cannot be detected from here, so this is the one hand-over pose for every
 * catalogue - if a data set's airport is elsewhere, this constant is where the change goes.
 */
/* [data] case-sensitive 33-hash of "ForwardStartingPosition" (cd_hash upcases, so it cannot name this marker). */
#define CR_HASH_FWD_START 0x8e55c895u

int cr_intro_park(const CareerData *cd, float out[4])
{
    int m = cd ? cd_find_marker(cd, CR_HASH_FWD_START) : -1;
    if (m >= 0) {
        out[0] = cd->marker[m].x; out[1] = cd->marker[m].y; out[2] = cd->marker[m].z; out[3] = cd->marker[m].heading;
        return 1;
    }
    out[0] = CR_INTRO_PARK_X; out[1] = CR_INTRO_PARK_Y; out[2] = CR_INTRO_PARK_Z; out[3] = CR_INTRO_PARK_H;
    return 0;
}

int cr_intro_spawn(const CareerData *cd, const CdZone *zone, int nzone, float out[4])
{
    uint32_t want = cd_hash("CIRCUIT_0");
    float ax = 1e30f, ay = 1e30f, best = 1e30f;
    int i, at = -1, drive = -1;
    if (!out) return 0;
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (!cd || !zone || nzone <= 0) return 0;
    for (i = 0; i < cd->nrace; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage == 0 && r->type != CD_TYPE_SCRIPTED && r->hidden &&
            r->unlock_mode == CD_UNLOCK_SCRIPTED && !r->unlock_arg && r->locator_hash == want) { drive = i; break; }
    }
    /* The min-corner rule needs both minima of the same table, so each axis gets its own sweep - a single
     * if/else-if would skip the y axis for exactly the zones that set the x minimum, and the corner it
     * reported would then depend on zone order. */
    for (i = 0; i < nzone; i++) if (zone[i].cx < ax) ax = zone[i].cx;
    for (i = 0; i < nzone; i++) if (zone[i].cy < ay) ay = zone[i].cy;
    if (drive >= 0) {
        /* The drive exists in this data, so this is a retail-shaped opening and the player is parked at the
         * airport. The zone the drive names is deliberately NOT used as the spot: it is a 8x8 m locator for
         * the race, on the track the drive just ran, and the retail hand-over is a car park, not a start line. */
        cr_intro_park(cd, out);
        return 1;
    }
    for (i = 0; i < nzone; i++) {
        float dx = zone[i].cx - ax, dy = zone[i].cy - ay, d = dx * dx + dy * dy;
        if (d < best) { best = d; at = i; }
    }
    if (at < 0) return 0;
    out[0] = zone[at].cx; out[1] = zone[at].cy;
    return 1;
}

static int installed(const char *const *inst, int n, uint32_t hash)
{
    int i;
    for (i = 0; i < n; i++) if (inst && inst[i] && name_hash(inst[i]) == hash) return i;
    return -1;
}

int cr_region_pick(const CareerData *cd, const char *const *inst, int n)
{
    int ok[2], col, i;
    for (col = 0; col < 2; col++) {
        ok[col] = cd->nunlock > 0;
        for (i = 0; i < cd->nunlock; i++)
            if (cd->unlock[i].race[col] && installed(inst, n, cd->unlock[i].car_hash) < 0) ok[col] = 0;
    }
    return (ok[1] && !ok[0]) ? 1 : 0;   /* tie -> A */
}

int cr_sponsor_current(const CareerState *s, const CareerData *cd)
{
    if (!s || !cd || s->stage >= CD_MAX_STAGES || !s->sponsor[s->stage]) return -1;
    for (int i = 0; i < cd->nsponsor; i++) if (cd->sponsor[i].hash == s->sponsor[s->stage]) return i;
    return -1;
}
int cr_sponsor_eligible(const CareerState *s, const CareerData *cd, int sponsor)
{
    if (!s || !cd || !s->started || s->stage >= CD_MAX_STAGES || sponsor < 0 || sponsor >= cd->nsponsor) return 0;
    const CdStage *st = find_stage(cd, s->stage);
    const CdSponsor *sp = &cd->sponsor[sponsor];
    if (!st || !sp->hash || !sp->name[0]) return 0;
    for (int i = 0; i < st->nsponsors && i < 5; i++) if (st->sponsor[i] == sp->hash)
        return (s->entered ? s->rep / s->entered : 0) >= sp->reputation;
    return 0;
}
int cr_sponsor_pending(const CareerState *s, const CareerData *cd)
{
    if (!s || s->stage >= CD_MAX_STAGES || s->sponsor[s->stage]) return 0;
    for (int i = 0; i < cd->nsponsor; i++) if (cr_sponsor_eligible(s, cd, i)) return 1;
    return 0;
}
int cr_sponsor_choose(CareerState *s, const CareerData *cd, int sponsor)
{
    if (!cr_sponsor_eligible(s, cd, sponsor) || s->sponsor[s->stage]) return 0;
    s->sponsor[s->stage] = cd->sponsor[sponsor].hash;
    s->bank += cd->sponsor[sponsor].signing;
    return 1;
}
static int sponsor_race(const CareerState *s, const CareerData *cd, int race)
{
    int sp = cr_sponsor_current(s, cd), used[CD_MAX_RACES] = {0};
    static const int types[] = {-1, 0, 5, 4, 1, 2};
    if (sp < 0) return 0;
    for (int k = 0; k < 3; k++) {
        int selector = cd->sponsor[sp].race[k];
        if (selector < 1 || selector > 5) continue;
        for (int j = 0; j < cd->nrace; j++) {
            const CdRace *r = &cd->race[j];
            if (!used[j] && r->stage == s->stage && r->category == CD_CAT_SPONSOR &&
                !r->suv && !r->hidden && r->type == types[selector]) {
                used[j] = 1;
                if (j == race) return 1;
                break;
            }
        }
    }
    return 0;
}

int cr_available(const CareerState *s, const CareerData *cd, int race)
{
    const CdRace *r;
    int ri;
    if (race < 0 || race >= cd->nrace) return 0;
    r = &cd->race[race];
    if (r->stage != s->stage || r->suv || r->hidden || r->type == CD_TYPE_SCRIPTED) return 0;
    if (r->category == CD_CAT_SPONSOR && !sponsor_race(s, cd, race)) return 0;
    ri = find_rec(s, r->name_hash);
    if (rule_hidden_by_win(ri >= 0 ? &s->rec[ri] : NULL)) return 0;
    switch (r->unlock_mode) {
    case CD_UNLOCK_SPONSOR:   return sponsor_race(s, cd, race);
    case CD_UNLOCK_STAGE:     return 1;
    case CD_UNLOCK_SCRIPTED:  return 1;   /* [inferred] stage already matched above */
    case CD_UNLOCK_URL:       return count_wins(s, cd, s->stage, -1) >= (int)((r->unlock_arg >> 16) & 0xFF);
    case CD_UNLOCK_URL_FINAL: return count_wins(s, cd, s->stage, CD_CAT_URL) >= (int)((r->unlock_arg >> 24) & 0xFF);
    default:                  return 0;
    }
}

int cr_list(const CareerState *s, const CareerData *cd, int *out, int cap)
{
    int i, n = 0;
    for (i = 0; i < cd->nrace && n < cap; i++) if (cr_available(s, cd, i)) out[n++] = i;
    return n;
}

static int point_in_quad(const float p[4][2], float x, float y)
{
    int i, j, in = 0;
    for (i = 0, j = 3; i < 4; j = i++) {
        float xi = p[i][0], yi = p[i][1], xj = p[j][0], yj = p[j][1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}

int cr_zone_hit(const CareerState *s, const CareerData *cd, float x, float y)
{
    int i;
    for (i = 0; i < cd->nrace; i++) {
        int z;
        if (!cr_available(s, cd, i)) continue;
        z = find_zone(cd, cd->race[i].locator_hash);
        if (z >= 0 && point_in_quad(cd->zone[z].poly, x, y)) return i;
    }
    return -1;
}

static void advance(CareerState *s, const CareerData *cd)
{
    int guard;
    for (guard = 0; guard < CD_MAX_STAGES + 1; guard++) {
        cr_covers_sync(s, cd);   /* [inferred] covers before the gate: cr_stage_complete tests them */
        if (!cr_stage_complete(s, cd) || !find_stage(cd, s->stage + 1)) break;
        s->stage++;
    }
}

int cr_apply(CareerState *s, const CareerData *cd, const CrResult *r, CrRewardFn fn, void *user, CrOutcome *out)
{
    int ri = find_race(cd, r->race_hash), k, win, first;
    CrRaceRec *rec;
    CrOutcome o;
    memset(&o, 0, sizeof o);
    if (ri < 0) return 0;
    k = find_rec(s, r->race_hash);
    if (k < 0) {
        if (s->nrec >= CD_MAX_RACES) return 0;
        k = s->nrec++;
        memset(&s->rec[k], 0, sizeof s->rec[k]);
        s->rec[k].hash = r->race_hash;
    }
    rec = &s->rec[k];
    o.stage_before = s->stage;
    if (rec->attempts < 65535u) rec->attempts++;
    s->entered++;
    win = rule_is_win(r);
    first = win && !(rec->flags & CR_REC_WON);
    if (!r->failed && !r->aborted && r->place >= 1) {
        uint8_t pl = (uint8_t)(r->place > 255 ? 255 : r->place);
        if (rec->best_place == 0 || pl < rec->best_place) rec->best_place = pl;
    }
    if (win) { rec->flags |= CR_REC_WON; if (first) s->won++; }
    o.first_win = first;
    if (first && !(rec->flags & CR_REC_PAID)) {
        CrReward rw = (fn ? fn : cr_reward_placeholder)(user, &cd->race[ri], r, 1);
        int sp = cr_sponsor_current(s, cd);
        if (sp >= 0 && cd->race[ri].stage == s->stage && cd->race[ri].category == CD_CAT_URL) {
            o.sponsor_bonus = cd->sponsor[sp].url_bonus;
            rw.cash += o.sponsor_bonus;
        }
        s->bank += rw.cash;
        if (rw.rep >= 0) s->rep += (uint32_t)rw.rep;
        else s->rep = ((uint32_t)-rw.rep > s->rep) ? 0u : s->rep - (uint32_t)-rw.rep;
        rec->flags |= CR_REC_PAID;
        o.reward = rw;
    }
    advance(s, cd);
    o.stage_after = s->stage;
    if (out) *out = o;
    return 1;
}

/* ---- story objectives and shops ---- */
int cr_objective(const CareerState *s, const CareerData *cd)
{
    int i;
    for (i = 0; i < cd->nrace; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage != s->stage || r->type != CD_TYPE_SCRIPTED || race_done(s, r->name_hash)) continue;
        if (r->unlock_arg && find_race(cd, r->unlock_arg) >= 0 && !race_done(s, r->unlock_arg)) continue;
        return i;
    }
    return -1;
}

static int mark_done(CareerState *s, uint32_t hash)
{
    int k = find_rec(s, hash);
    if (k < 0) {
        if (s->nrec >= CD_MAX_RACES) return 0;
        k = s->nrec++;
        memset(&s->rec[k], 0, sizeof s->rec[k]);
        s->rec[k].hash = hash;
    }
    s->rec[k].flags |= CR_REC_WON | CR_REC_PAID;
    s->rec[k].best_place = 1;
    if (s->rec[k].attempts < 65535u) s->rec[k].attempts++;
    return 1;
}

int cr_objective_done(CareerState *s, const CareerData *cd, int shop, CrOutcome *out)
{
    int r = cr_objective(s, cd);
    CrOutcome o;
    memset(&o, 0, sizeof o);
    o.stage_before = o.stage_after = s->stage;
    if (r < 0) { if (out) *out = o; return 0; }
    if (shop >= 0 && (shop >= cd->nshop || cd->race[r].shop_hash != cd->shop[shop].hash)) { if (out) *out = o; return 0; }
    if (!mark_done(s, cd->race[r].name_hash)) { if (out) *out = o; return 0; }
    if (cd->race[r].stage == 0) s->intro_done = cr_objective(s, cd) < 0;
    advance(s, cd);
    o.first_win = 1; o.stage_after = s->stage;
    if (out) *out = o;
    return 1;
}

/* [inferred] M6 scope: only car lots and the crib (Garage hub) have a working screen. */
static int rule_shop_works(const CdShop *p) { return p->type <= CD_SHOP_UNIQUES; }

int cr_shop_open(const CareerState *s, const CareerData *cd, int shop)
{
    if (shop < 0 || shop >= cd->nshop) return 0;
    return cd->shop[shop].open_stage <= s->stage && rule_shop_works(&cd->shop[shop]);
}

int cr_shop_hit(const CareerState *s, const CareerData *cd, float x, float y)
{
    int i;
    for (i = 0; i < cd->nshop; i++) {
        int z;
        if (!cr_shop_open(s, cd, i)) continue;
        z = find_zone(cd, cd->shop[i].zone_hash);
        if (z >= 0 && point_in_quad(cd->zone[z].poly, x, y)) return i;
    }
    return -1;
}

/* Geometry availability is separate from retail stage unlocks, which remain undecoded. */
int cr_shop_slot(int type, int slot)
{
    if (slot < 0 || slot > GARAGE_RIM) return 0;
    if (type == CD_SHOP_CRIB) return 1;
    if (type == CD_SHOP_SPECIALTY) return slot == N2_PART_ENGINE || slot == N2_PART_AUDIO;
    return type == CD_SHOP_BODY && slot != N2_PART_ENGINE && slot != N2_PART_AUDIO;
}
int32_t cr_rule_part_price(const CareerData *cd, int shop, int slot, int value)
{
    (void)cd; (void)shop; (void)slot; (void)value;
    return 0; /* [inferred] no decoded price table */
}
const GarageConfig *cr_car_config(const CareerState *s)
{
    return s && s->nowned && s->active < s->nowned ? &s->config[s->active] : NULL;
}
static int config_valid(const GarageConfig *c)
{
    if (!c || c->car.body_kit < 0 || c->car.body_kit > 99 ||
        c->car.hood_style < 0 || c->car.hood_style > 999 ||
        c->car.spoiler_style < 0 || c->car.spoiler_style > 999 ||
        c->car.wheel_style_id < 0 || c->car.wheel_style_id > 999 ||
        !memchr(c->rim_brand, 0, sizeof c->rim_brand) || c->rim_style < 0 || c->rim_style > 999) return 0;
    if (!c->rim_brand[0] && c->rim_style) return 0;
    for (const char *p = c->rim_brand; *p; p++)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_')) return 0;
    for (int i = 0; i < N2_PART_COUNT; i++) if (c->car.parts[i] < 0 || c->car.parts[i] > 5999) return 0;
    return 1;
}
int cr_shop_install(CareerState *s, const CareerData *cd, int shop, const GarageConfig *c)
{
    const GarageConfig *old = cr_car_config(s);
    if (!old || !config_valid(c) || !cr_shop_open(s, cd, shop)) return ST_E_ARG;
    int type = cd->shop[shop].type;
    if (!cr_shop_slot(type, GARAGE_KIT) && old->car.body_kit != c->car.body_kit) return ST_E_ARG;
    if (!cr_shop_slot(type, N2_PART_HOOD) && old->car.hood_style != c->car.hood_style) return ST_E_ARG;
    if (!cr_shop_slot(type, N2_PART_SPOILER) && old->car.spoiler_style != c->car.spoiler_style) return ST_E_ARG;
    if (!cr_shop_slot(type, GARAGE_RIM) && (old->car.wheel_style_id != c->car.wheel_style_id ||
        strcmp(old->rim_brand[0]?old->rim_brand:"NFSU", c->rim_brand[0]?c->rim_brand:"NFSU") ||
        (old->rim_brand[0]?old->rim_style:1) != (c->rim_brand[0]?c->rim_style:1))) return ST_E_ARG;
    for (int i = 0; i < N2_PART_COUNT; i++)
        if (!cr_shop_slot(type, i) && old->car.parts[i] != c->car.parts[i]) return ST_E_ARG;
    s->config[s->active] = *c;
    return ST_OK;
}

/* ---- car lot ---- */
int32_t cr_rule_car_price(const CareerData *cd, const char *car) { (void)cd; (void)car; return 0; }   /* [inferred] */

int cr_owns(const CareerState *s, const char *car)
{
    int i;
    if (!car || !car[0]) return 0;
    for (i = 0; i < s->nowned && i < CR_MAX_OWNED; i++) if (!strcmp(s->owned[i], car)) return 1;
    return 0;
}

static int lot_region(const CareerState *s, const CareerData *cd, const char *const *inst, int n)
{
    return s->region < 2 ? s->region : cr_region_pick(cd, inst, n);
}
/* 1 starter, 2 unlocked by a won race, 0 locked */
static int car_status(const CareerState *s, const CareerData *cd, int col, const char *car)
{
    uint32_t h = name_hash(car);
    int i;
    for (i = 0; i < cd->nunlock; i++) {
        uint32_t race = cd->unlock[i].race[col];
        if (cd->unlock[i].car_hash != h || !race) continue;
        return race_done(s, race) ? 2 : 0;
    }
    return 1;
}

int cr_lot_list(const CareerState *s, const CareerData *cd, const char *const *inst, int n, CrLotCar *out, int cap)
{
    int col = lot_region(s, cd, inst, n), i, k = 0;
    if (!inst || !out) return 0;
    for (i = 0; i < n && k < cap; i++) {
        int st;
        if (!inst[i] || !inst[i][0]) continue;
        st = car_status(s, cd, col, inst[i]);
        if (!st) continue;
        memset(&out[k], 0, sizeof out[k]);
        set_name(out[k].name, inst[i]);
        out[k].price = cr_rule_car_price(cd, inst[i]);
        out[k].owned = (uint8_t)cr_owns(s, out[k].name);
        out[k].starter = st == 1;
        k++;
    }
    return k;
}

int cr_lot_buy(CareerState *s, const CareerData *cd, const char *const *inst, int n, const char *car, CrOutcome *out)
{
    int col, ob;
    int32_t price;
    CrOutcome o;
    if (!s || !cd || !car || !car[0] || strlen(car) > 31 || installed(inst, n, name_hash(car)) < 0) return CR_LOT_E_ARG;
    col = lot_region(s, cd, inst, n);
    if (!car_status(s, cd, col, car)) return CR_LOT_E_LOCKED;
    if (!strcmp(s->car, car) && cr_owns(s, car)) return CR_LOT_E_SAME;
    price = cr_rule_car_price(cd, car);
    if (price > 0 && s->bank < price) return CR_LOT_E_FUNDS;
    s->bank -= price;
    memset(s->owned, 0, sizeof s->owned);
    set_name(s->owned[0], car); s->nowned = 1; s->active = 0; memset(s->config, 0, sizeof s->config); memset(s->perf, 0, sizeof s->perf); memset(s->paint, 0, sizeof s->paint);   /* Defaults: 1 car slot */
    set_name(s->car, car);
    if (s->region >= 2) s->region = (uint8_t)col;
    memset(&o, 0, sizeof o);
    o.stage_before = o.stage_after = s->stage;
    ob = cr_objective(s, cd);
    if (ob >= 0) {   /* a story event resolved by a car lot (Stage 0: DDAY_EVENT_A) */
        int sh = find_shop(cd, cd->race[ob].shop_hash);
        if (sh >= 0 && cd->shop[sh].type == CD_SHOP_CAR_LOT) cr_objective_done(s, cd, sh, &o);
    }
    if (out) *out = o;
    return CR_LOT_OK;
}

/* ---- little-endian packing ---- */
static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }
static void p64(uint8_t *p, uint64_t v) { p32(p, (uint32_t)v); p32(p + 4, (uint32_t)(v >> 32)); }
static uint32_t g16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t g32(const uint8_t *p) { return g16(p) | (g16(p + 2) << 16); }
static uint64_t g64(const uint8_t *p) { return (uint64_t)g32(p) | ((uint64_t)g32(p + 4) << 32); }
static void pf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); p32(p, u); }
static float gf(const uint8_t *p) { uint32_t u = g32(p); float f; memcpy(&f, &u, 4); return f; }
/* ---- performance shop ---- */
int cr_perf_unlock_id(int cat)
{
    static const int id[CD_PERF_CATS] = { 6, 5, 4, 1, 9, 3, 8, 2, 7, 10 };   /* [inferred] docs/parity/PERF-PAINT.md */
    return cat >= 0 && cat < CD_PERF_CATS ? id[cat] : -1;
}

int cr_unlock_ok(const CareerState *s, const CareerData *cd, uint32_t id, int lvl)
{
    int u = cd_find_ulk(cd, id), i;
    const CdUnlockLvl *l;
    if (u < 0 || lvl < 1 || lvl > 3) return 0;
    l = &cd->ulk[u].l[lvl - 1];
    switch (l->type) {
    case CD_ULK_START: return 1;
    case CD_ULK_SHOP:
        for (i = 0; i < cd->nshop; i++) if (cd->shop[i].hash == l->value) return cr_shop_open(s, cd, i);
        return 0;
    case CD_ULK_WINS: case CD_ULK_SPONSOR_WINS: case CD_ULK_URL_WINS: {
        int count = (int)(l->value & 0xFFFFu), stage = (int)(l->value >> 16);
        int cat = l->type == CD_ULK_WINS ? -1 : l->type == CD_ULK_SPONSOR_WINS ? CD_CAT_SPONSOR : CD_CAT_URL;
        if (s->stage > stage) return 1;
        return s->stage == stage && count_wins(s, cd, stage, cat) >= count; }
    default: return 0;
    }
}

int cr_perf_level_open(const CareerState *s, const CareerData *cd, int cat, int lvl)
{
    int id = cr_perf_unlock_id(cat);
    return id > 0 && lvl >= 1 && lvl <= CD_PERF_LEVELS && cd->perf_pkg[cat][lvl - 1].n > 0 && cr_unlock_ok(s, cd, (uint32_t)id, lvl);
}

int cr_perf_owned(const CareerState *s, int comp)
{
    if (comp < 0 || comp >= CD_PERF_COMPS || s->nowned == 0 || s->active >= s->nowned) return 0;
    return (s->perf[s->active][comp >> 5] >> (comp & 31)) & 1u;
}

static int pkg_has(const CdPerfPkg *p, int comp) { for (int i = 0; i < p->n; i++) if (p->comp[i] == comp) return 1; return 0; }

int32_t cr_perf_price(const CareerState *s, const CareerData *cd, int cat, int lvl, int comp)
{
    const CdPerfPkg *p;
    int64_t sum = 0;
    if (cat < 0 || cat >= CD_PERF_CATS || lvl < 1 || lvl > CD_PERF_LEVELS) return -1;
    p = &cd->perf_pkg[cat][lvl - 1];
    if (comp >= 0) return pkg_has(p, comp) ? cd->perf_comp[comp].price : -1;
    for (int i = 0; i < p->n; i++) if (!cr_perf_owned(s, p->comp[i])) sum += cd->perf_comp[p->comp[i]].price;
    return (int32_t)((sum * 9 + 5) / 10);   /* package discount 10% ("LABEL_DISCOUNT") [inferred formula] */
}

static int pkg_all_owned(const CareerState *s, const CdPerfPkg *p)
{
    for (int i = 0; i < p->n; i++) if (!cr_perf_owned(s, p->comp[i])) return 0;
    return 1;
}

static void perf_install(CareerState *s, const CareerData *cd, int comp)
{
    uint32_t *m = s->perf[s->active];
    for (int j = 0; j < 5; j++) {
        int e = cd->perf_comp[comp].excl[j];
        if (e >= 0) m[e >> 5] &= ~(1u << (e & 31));
    }
    m[comp >> 5] |= 1u << (comp & 31);
}

int cr_perf_buy(CareerState *s, const CareerData *cd, int shop, int cat, int lvl, int comp, int32_t *charged)
{
    const CdPerfPkg *p;
    int32_t price;
    if (charged) *charged = 0;
    if (!s || !cd || s->nowned == 0 || s->active >= s->nowned) return CR_PERF_E_ARG;
    if (shop < 0 || shop >= cd->nshop || cd->shop[shop].type != CD_SHOP_PERF || !cr_shop_open(s, cd, shop)) return CR_PERF_E_ARG;
    if (cat < 0 || cat >= CD_PERF_CATS || lvl < 1 || lvl > CD_PERF_LEVELS) return CR_PERF_E_ARG;
    p = &cd->perf_pkg[cat][lvl - 1];
    if (!p->n || (comp >= 0 && !pkg_has(p, comp))) return CR_PERF_E_ARG;
    if (!cr_perf_level_open(s, cd, cat, lvl)) return CR_PERF_E_LOCKED;
    if (comp >= 0 ? cr_perf_owned(s, comp) : pkg_all_owned(s, p)) return CR_PERF_E_OWNED;
    price = cr_perf_price(s, cd, cat, lvl, comp);
    if (price < 0) return CR_PERF_E_ARG;
    if (s->bank < price) return CR_PERF_E_FUNDS;
    s->bank -= price;
    if (comp >= 0) perf_install(s, cd, comp);
    else for (int i = 0; i < p->n; i++) perf_install(s, cd, p->comp[i]);
    if (charged) *charged = price;
    return CR_PERF_OK;
}

void cr_perf_fraction(const CareerState *s, const CareerData *cd, float u[CD_PERF_CATS][4])
{
    memset(u, 0, sizeof(float) * CD_PERF_CATS * 4);
    for (int c = 0; c < CD_PERF_COMPS; c++) {
        const CdPerfComp *k = &cd->perf_comp[c];
        if (!k->valid || !cr_perf_owned(s, c)) continue;
        for (int a = 0; a < 4; a++) if (k->axis[a] > 0.0f) u[k->cat][a] += k->axis[a];
    }
    for (int c = 0; c < CD_PERF_CATS; c++) for (int a = 0; a < 4; a++) if (u[c][a] > 1.0f) u[c][a] = 1.0f;
}

int cr_perf_level_of(float u) { return u >= 0.995f ? 3 : u >= 0.655f ? 2 : u >= 0.325f ? 1 : 0; }

/* ---- paint shop ---- */
int cr_paint_slot(int group)
{
    switch (group) {
    case CD_PAINT_GLOSS: case CD_PAINT_METAL: case CD_PAINT_PEARL: return 0;
    case CD_PAINT_RIM: return 1;
    case CD_PAINT_CALIPER: return 2;
    case CD_PAINT_MUFFLER: return 3;
    case CD_PAINT_HOSE: return 4;
    case CD_PAINT_VINYL: return 5;
    default: return -1;
    }
}

int cr_paint_unlock_id(int group)
{
    switch (group) {
    case CD_PAINT_RIM: return 77;
    case CD_PAINT_MUFFLER: return 78;
    case CD_PAINT_CALIPER: return 79;
    case CD_PAINT_GLOSS: case CD_PAINT_METAL: case CD_PAINT_PEARL: case CD_PAINT_HOSE: case CD_PAINT_VINYL: return 76;
    default: return -1;
    }
}

int cr_paint_open(const CareerState *s, const CareerData *cd, int paint)
{
    const CdPaint *p;
    int id;
    if (!s || !cd || paint < 0 || paint >= cd->npaint) return 0;
    p = &cd->paint[paint];
    id = cr_paint_unlock_id(p->group);
    return id > 0 && p->level >= 1 && p->level <= 3 && cr_unlock_ok(s, cd, (uint32_t)id, p->level);
}

int32_t cr_paint_price(const CareerData *cd, int paint)
{
    int u, id;
    if (!cd || paint < 0 || paint >= cd->npaint) return -1;
    id = cr_paint_unlock_id(cd->paint[paint].group);
    u = id > 0 ? cd_find_ulk(cd, (uint32_t)id) : -1;
    if (u < 0 || cd->paint[paint].level < 1 || cd->paint[paint].level > 3) return 0;
    {
        uint16_t b = cd->ulk[u].l[cd->paint[paint].level - 1].b;
        return b == 0xFFFFu ? 0 : (int32_t)b;
    }
}

uint32_t cr_paint_installed(const CareerState *s, int slot)
{
    if (!s || slot < 0 || slot >= CR_PAINT_SLOTS || s->nowned == 0 || s->active >= s->nowned) return 0;
    return s->paint[s->active][slot];
}

int cr_paint_buy(CareerState *s, const CareerData *cd, int shop, int paint, int32_t *charged)
{
    int slot;
    int32_t price;
    if (charged) *charged = 0;
    if (!s || !cd || s->nowned == 0 || s->active >= s->nowned || paint < 0 || paint >= cd->npaint) return CR_PERF_E_ARG;
    if (shop < 0 || shop >= cd->nshop || cd->shop[shop].type != CD_SHOP_PAINT || !cr_shop_open(s, cd, shop)) return CR_PERF_E_ARG;
    slot = cr_paint_slot(cd->paint[paint].group);
    if (slot < 0) return CR_PERF_E_ARG;
    if (s->paint[s->active][slot] == cd->paint[paint].key) return CR_PERF_E_OWNED;
    if (!cr_paint_open(s, cd, paint)) return CR_PERF_E_LOCKED;
    price = cr_paint_price(cd, paint);
    if (price < 0) return CR_PERF_E_ARG;
    if (s->bank < price) return CR_PERF_E_FUNDS;
    s->bank -= price;
    s->paint[s->active][slot] = cd->paint[paint].key;
    if (charged) *charged = price;
    return CR_PERF_OK;
}

/* ---- vinyl shop (graphics): docs/parity/VINYLS.md ----
 * Designs have no global id table (the list lives per car, inside CARS/<CAR>/VINYLS.BIN, and the texture keys do
 * not overlap between cars), so career state stores cd_hash of the upper-cased design token. The token rules are
 * [data] from the slot names of all 29 cars (census in docs/parity/VINYLS.md): FAMILY_NUMBER[SET][STYLE], car art
 * inserts the car folder name, sponsor art carries the sponsor name, the art factory styles are ART_<letter>_<n>. */
uint32_t cr_vinyl_hash(const char *token) { return cd_hash(token); }

const CrVinyl *cr_vinyl_layer(const CareerState *s, int layer)
{
    if (!s || layer < 0 || layer >= CR_VINYL_LAYERS || s->nowned == 0 || s->active >= s->nowned) return NULL;
    return &s->vinyl[s->active][layer];
}

/* Colour channels a design offers: art factory styles share one colour; every other family ships the three
 * colour layers A/B/C [data]. -1 when the name is not a design token at all. */
int cr_vinyl_design_colors(const char *design)
{
    char up[32];
    size_t n;
    if (!design || !design[0] || strlen(design) > 31) return -1;
    for (n = 0; design[n]; n++) {
        char c = design[n];
        if (c >= 'a' && c <= 'z') c -= 32;
        else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return -1;
        up[n] = c;
    }
    up[n] = 0;
    /* the art factory styles ("ART_F_<n>" and the per-car "_ART_F_<n>" variants) ship one shared colour;
     * every other family - including the per-car hood art ("*_VINYL_HOOD_ART_A/B/C", where the colour
     * suffix proves A/B/C are colour layers) - ships the three colour channels [data]. */
    if (strstr(up, "_ART_F_") || !strncmp(up, "ART_F_", 6)) return 1;
    return CR_VINYL_COLORS;
}

int cr_vinyl_color_channel(const char *design, int ch)
{
    int layers = cr_vinyl_design_colors(design);
    if (layers < 0 || ch < 0) return -1;
    if (layers == 1) return ch == 0 ? 0 : -1;
    return ch < layers ? ch : -1;
}

/* Retail category of a design token (docs/parity/VINYLS.md). Returns CR_VINYL_CAT_* or -1 for names no retail
 * category admits (DEBUG, ...). The head token decides; sponsor/unique art is decided by its marker. */
int cr_vinyl_category(const char *design, const char *car)
{
    static const struct { const char *key; int cat; } head[] = {
        {"FLAME", CR_VINYL_CAT_FLAMES}, {"FLAMES", CR_VINYL_CAT_FLAMES},
        {"STRIPE", CR_VINYL_CAT_STRIPE}, {"STRIPES", CR_VINYL_CAT_STRIPE},
        {"MODERN", CR_VINYL_CAT_MODERN}, {"MODERNS", CR_VINYL_CAT_MODERN},
        {"TEAR", CR_VINYL_CAT_TEAR}, {"TEARS", CR_VINYL_CAT_TEAR},
        {"LIGHTNG", CR_VINYL_CAT_LIGHTNING}, {"LIGHTNING", CR_VINYL_CAT_LIGHTNING},
        {"LIQUID", CR_VINYL_CAT_SPLASH}, {"LIQUIDS", CR_VINYL_CAT_SPLASH},
        {"TRIBAL", CR_VINYL_CAT_TRIBAL}, {"WILD", CR_VINYL_CAT_WILD},
        {"FLAG", CR_VINYL_CAT_FLAG}, {"FLAGS", CR_VINYL_CAT_FLAG},
        {"CONTEST", CR_VINYL_CAT_CONTEST}, {"ART", CR_VINYL_CAT_ARTFACTORY}, {"ARTS", CR_VINYL_CAT_ARTFACTORY},
        {"BODY", CR_VINYL_CAT_BODY}, {"UNIQUE", CR_VINYL_CAT_UNIQUE},
        {"TOP", CR_VINYL_CAT_TOP}, {"HOOD", CR_VINYL_CAT_HOODS},
        {"CHINGY", CR_VINYL_CAT_MANUFACTURER}, {"CAPONE", CR_VINYL_CAT_MANUFACTURER},
        {"KENWOOD", CR_VINYL_CAT_MANUFACTURER}, {"STANZA", CR_VINYL_CAT_MANUFACTURER},
        {"GIANELLE", CR_VINYL_CAT_MANUFACTURER}, {"SCORPION", CR_VINYL_CAT_MANUFACTURER},
        {"TOMMY", CR_VINYL_CAT_AFTERMARKET}, {"GUMUT", CR_VINYL_CAT_AFTERMARKET},
        {"BENSON", CR_VINYL_CAT_AFTERMARKET}, {"ROSSI", CR_VINYL_CAT_AFTERMARKET},
        {"NOSESUCKER", CR_VINYL_CAT_AFTERMARKET}
    };
    char tok[32], head_tok[32];
    const char *fam;                    /* token with the leading "<CAR>_" segment skipped */
    size_t i = 0, n;
    if (!design || !design[0] || strlen(design) > 31) return -1;
    for (n = 0; design[n]; n++) tok[n] = (design[n] >= 'a' && design[n] <= 'z') ? (char)(design[n] - 32) : design[n];
    tok[n] = 0;
    /* sponsor-marked art ("AEM_" anywhere, or a bare _HOOD_ART suffix) is manufacturer art; art factory
     * designs are named "<CAR>_ART_F_<n>", so the ART token needs no leading position */
    if (strstr(tok, "ART_F_")) return CR_VINYL_CAT_ARTFACTORY;
    if (strstr(tok, "AEM_") || strstr(tok, "_HOOD_ART")) return CR_VINYL_CAT_MANUFACTURER;
    /* Retail names every design "<CAR>_<family>_<n>" (GOLF_TEAR_002, SKYLINE_FLAME_014), so the
     * leading segment is usually the car folder rather than the family, and a token built from
     * the family alone (FLAME_005) has no such prefix. The caller therefore supplies the car
     * folder it loaded the catalogue from; strip it when it matches, so both spellings land on
     * the same category. Design families never collide with a car folder name (the census over
     * all 64 CARS/ folders in docs/parity/VINYLS.md checks this), and VINYL is a wrapper segment
     * some names carry (GOLF_VINYL_HOOD_ART). Without the strip, only the two substring rules
     * above ever fire on real data and the shop sells 63 of a car's designs instead of its set. */
    fam = tok;
    {
        const char *p = fam;
        if (car && car[0]) {
            size_t cl = strlen(car), j = 0;
            for (j = 0; j < cl && p[j]; j++) {
                char a = p[j], b = car[j];
                if (a >= 'a' && a <= 'z') a -= 32;
                if (b >= 'a' && b <= 'z') b -= 32;
                if (a != b) break;
            }
            if (j == cl && (p[j] == '_' || !p[j])) p += j ? j + 1 : j;
        }
        if (!strncmp(p, "VINYL_", 6)) p += 6;
        /* A sponsor mark can hide behind the car segment (SKYLINE_AEM_DONZ): the substring
         * rules above saw the whole token, so re-check the one that matters at the head. */
        if (!strncmp(p, "AEM_", 4)) return CR_VINYL_CAT_MANUFACTURER;
        fam = p;
        for (i = 0; i < sizeof head_tok - 1 && p[i] && p[i] != '_'; i++) head_tok[i] = p[i];
        head_tok[i] = 0;
    }
    if (!i) return -1;
    /* aftermarket brands name their tops "TOP_<brand>_..." (TOP_NOSESUCKER_001): check the second token.
     * Read it from p, the car-stripped name, or a retail "GOLF_TOP_NOSESUCKER_001" would look for a
     * brand four characters in and find "TEAR"-style offsets instead. */
    if (!strcmp(head_tok, "TOP")) {
        char sub[32];
        size_t m = 0, q = 4;
        while (fam[q] && fam[q] != '_' && m < sizeof sub - 1) sub[m++] = fam[q++];
        sub[m] = 0;
        for (unsigned k = 0; k < sizeof head / sizeof head[0]; k++)
            if (sub[0] && !strcmp(sub, head[k].key)) return head[k].cat;
    }
    for (unsigned k = 0; k < sizeof head / sizeof head[0]; k++)
        if (!strcmp(head_tok, head[k].key)) return head[k].cat;
    return -1;
}

/* Which of the four graphics unlock gates (table 0x34A1C [data], ids 76/80/83/86) admits a design.
 * [inferred, docs/parity/VINYLS.md] gate 80 tier 1 = buyable categories, gate 83 tier 2 = the exclusive-art
 * branch (art factory, hoods/tops, unique, manufacturer). 76 admits buying vinyl colours (paint rule),
 * 85/86 gate a late-race branch with no matching category names. */
static int cr_vinyl_gate(const char *design, const char *car)
{
    switch (cr_vinyl_category(design, car)) {
    case CR_VINYL_CAT_ARTFACTORY: case CR_VINYL_CAT_UNIQUE: case CR_VINYL_CAT_HOODS:
    case CR_VINYL_CAT_TOP: case CR_VINYL_CAT_MANUFACTURER:
        return 83;
    default:
        return 80;
    }
}

int cr_vinyl_open(const CareerState *s, const CareerData *cd, const char *design, const char *car)
{
    int gate;
    if (!s || !cd || cr_vinyl_category(design, car) < 0) return 0;
    gate = cr_vinyl_gate(design, car);
    return cr_unlock_ok(s, cd, (uint32_t)gate, gate == 83 ? 2 : 1);
}

int cr_vinyl_shop_open(const CareerState *s, const CareerData *cd, int shop)
{
    if (!s || !cd || shop < 0 || shop >= cd->nshop) return 0;
    return cd->shop[shop].type == CD_SHOP_PAINT && cr_shop_open(s, cd, shop);
}

/* [inferred] one price per design: the `b` field of the gate that admits it - the same price source the paint
 * shop uses (cd_find_ulk + level `b`). Replacing a design charges the new one; recolouring or removing is free. */
int32_t cr_vinyl_price(const CareerState *s, const CareerData *cd, const char *design, const char *car)
{
    int gate = cr_vinyl_gate(design, car), u;
    uint16_t b;
    if (!s || !cd || cr_vinyl_category(design, car) < 0) return -1;
    if (!cr_vinyl_open(s, cd, design, car)) return -1;
    u = cd_find_ulk(cd, (uint32_t)gate);
    if (u < 0) return 0;
    b = cd->ulk[u].l[gate == 83 ? 1 : 0].b;
    return b == 0xFFFFu ? 0 : (int32_t)b;
}

/* The layer's colours must be open VINYL-group colours of the design's channels; then funds, then install.
 * design NULL/"" removes the layer (free). Returns CR_PERF_* codes (OWNED = the layer already stores this). */
int cr_vinyl_buy(CareerState *s, const CareerData *cd, int shop, int layer, const char *car,
                 const char *design, const uint32_t colour[CR_VINYL_COLORS], int32_t *charged)
{
    CrVinyl next;
    int32_t price;
    if (charged) *charged = 0;
    if (!s || !cd || !colour || layer < 0 || layer >= CR_VINYL_LAYERS) return CR_PERF_E_ARG;
    if (s->nowned == 0 || s->active >= s->nowned) return CR_PERF_E_ARG;
    if (!cr_vinyl_shop_open(s, cd, shop)) return CR_PERF_E_ARG;
    memset(&next, 0, sizeof next);
    if (design && design[0]) {
        int colors = cr_vinyl_design_colors(design);
        int idx;
        if (cr_vinyl_category(design, car) < 0 || colors < 0) return CR_PERF_E_ARG;
        /* an installed design carries its channel-0 colour (its own for artFactory, A otherwise); B/C may
         * only be set on designs that ship those channels [data: every design except artFactory ships A/B/C] */
        if (colour[0]) {
            idx = cd_find_paint(cd, colour[0]);
            if (idx < 0 || cd->paint[idx].group != CD_PAINT_VINYL || !cr_paint_open(s, cd, idx))
                return CR_PERF_E_ARG;
            next.colour[0] = colour[0];
        }
        for (int c = 1; c < CR_VINYL_COLORS; c++) {
            if (!colour[c]) continue;
            if (c >= colors) return CR_PERF_E_ARG;                 /* 1-colour designs reject B/C */
            idx = cd_find_paint(cd, colour[c]);
            if (idx < 0 || cd->paint[idx].group != CD_PAINT_VINYL || !cr_paint_open(s, cd, idx))
                return CR_PERF_E_ARG;
            next.colour[c] = colour[c];
        }
        if (!cr_vinyl_open(s, cd, design, car)) return CR_PERF_E_LOCKED;
        next.design = cr_vinyl_hash(design);
    } else if (colour[0] || colour[1] || colour[2]) return CR_PERF_E_ARG;
    if (!memcmp(&next, &s->vinyl[s->active][layer], sizeof next)) return CR_PERF_E_OWNED;
    price = next.design ? cr_vinyl_price(s, cd, design, car) : 0;
    if (next.design && s->vinyl[s->active][layer].design == next.design) price = 0;   /* recolour is free */
    if (price < 0) return CR_PERF_E_ARG;
    if (s->bank < price) return CR_PERF_E_FUNDS;
    s->bank -= price;
    s->vinyl[s->active][layer] = next;
    if (charged) *charged = price;
    return CR_PERF_OK;
}

static uint8_t *tlv(uint8_t *p, unsigned tag, uint32_t len) { p16(p, tag); p16(p + 2, 0); p32(p + 4, len); return p + 8; }

size_t cr_serialize(const CareerState *s, uint8_t *out, size_t cap)
{
    uint8_t a[8], b[CR_B_MAX], *p = b;
    size_t carlen, n;
    int i;
    if (s->nrec < 0 || s->nrec > CD_MAX_RACES || s->nextra > sizeof s->extra || s->nowned > CR_MAX_OWNED) return 0;
    p32(a, CR_MAGIC); p32(a + 4, CR_SCHEMA);
    p = tlv(p, 1, 24);
    p[0] = s->started; p[1] = s->stage; p[2] = s->intro_done; p[3] = 0;
    p64(p + 4, (uint64_t)s->bank); p32(p + 12, s->rep); p32(p + 16, s->entered); p32(p + 20, s->won);
    p += 24;
    p = tlv(p, 2, 8u * (uint32_t)s->nrec);
    for (i = 0; i < s->nrec; i++, p += 8) {
        p32(p, s->rec[i].hash); p[4] = s->rec[i].best_place; p[5] = s->rec[i].flags; p16(p + 6, s->rec[i].attempts);
    }
    for (carlen = 0; carlen < 31 && s->car[carlen]; carlen++) {}
    p = tlv(p, 3, (uint32_t)carlen);
    memcpy(p, s->car, carlen); p += carlen;
    p = tlv(p, 4, 16);
    for (i = 0; i < 4; i++) pf(p + 4 * i, s->pose[i]);
    p += 16;
    p = tlv(p, 5, 4u + 32u * s->nowned);
    p[0] = s->nowned; p[1] = s->active; p[2] = s->region; p[3] = 0;
    p += 4;
    for (i = 0; i < s->nowned; i++, p += 32) {
        size_t l;
        for (l = 0; l < 31 && s->owned[i][l]; l++) {}
        memset(p, 0, 32); memcpy(p, s->owned[i], l);
    }
    p = tlv(p, 6, 88u * s->nowned);
    for (i = 0; i < s->nowned; i++, p += 88) {
        const GarageConfig *c = &s->config[i];
        if (!config_valid(c)) return 0;
        p32(p, c->car.body_kit); p32(p + 4, c->car.hood_style);
        p32(p + 8, c->car.spoiler_style); p32(p + 12, c->car.wheel_style_id);
        for (int j = 0; j < N2_PART_COUNT; j++) p32(p + 16 + 4*j, c->car.parts[j]);
        memset(p + 60, 0, 24); memcpy(p + 60, c->rim_brand, strlen(c->rim_brand));
        p32(p + 84, c->rim_style);
    }
    p = tlv(p, 7, 48u * s->nowned);
    for (i = 0; i < s->nowned; i++, p += 48) {
        for (int j = 0; j < 3; j++) p32(p + 4*j, s->perf[i][j]);
        for (int j = 0; j < CR_PAINT_SLOTS; j++) p32(p + 12 + 4*j, s->paint[i][j]);
    }
    if (s->nsms > CD_MAX_SMS || s->sms_ready > 1) return 0;
    p = tlv(p, 8, 4u + 8u * s->nsms);
    p16(p, s->nsms); p[2] = s->sms_ready; p[3] = 0; p += 4;
    for (i = 0; i < s->nsms; i++, p += 8) {
        if (!s->sms[i].hash || s->sms[i].read > 1) return 0;
        for (int j = 0; j < i; j++) if (s->sms[j].hash == s->sms[i].hash) return 0;
        p32(p, s->sms[i].hash); p[4] = s->sms[i].read; memset(p + 5, 0, 3);
    }
    p = tlv(p, 9, 4u * CD_MAX_STAGES);
    for (i = 0; i < CD_MAX_STAGES; i++) { p32(p, s->sponsor[i]); p += 4; }
    /* TLV 10 (vinyls) is omitted while no owned car carries a vinyl, keeping old-format blobs byte-identical
     * (the INV gate shots and every pre-vinyl save); it appears as soon as any layer is non-empty. */
    {
        int any = 0;
        for (i = 0; i < s->nowned && !any; i++)
            for (int l = 0; l < CR_VINYL_LAYERS && !any; l++)
                any = s->vinyl[i][l].design != 0;
        if (any) {
            p = tlv(p, 10, 16u * CR_VINYL_LAYERS * s->nowned);
            for (i = 0; i < s->nowned; i++)
                for (int l = 0; l < CR_VINYL_LAYERS; l++, p += 16) {
                    p32(p, s->vinyl[i][l].design);
                    for (int c = 0; c < CR_VINYL_COLORS; c++) p32(p + 4 + 4 * c, s->vinyl[i][l].colour[c]);
                }
        }
    }
    /* [inferred] TLV 11 (schema 7): the cover snapshot the status screens show. Derived state
     * (cr_covers_sync), so an older save simply recomputes it on load instead of needing a migration table. */
    p = tlv(p, 11, 16);
    p32(p, s->mag_mask); p32(p + 4, s->dvd_mask); p32(p + 8, s->stars); p32(p + 12, 0);
    p += 16;
    /* The unknown-TLV buffer is the only path whose length is not derived from a count that is
     * itself bounded above (nrec, nowned, nsms all are). nextra can only be non-zero in a state
     * that was cr_parse()d from a file a newer writer produced, but the bound is still checked
     * here, because exceeding it would walk `p` past b[] and st_container_build would be handed
     * a size computed from a pointer outside the buffer. */
    if (s->nextra > (uint32_t)(sizeof b - (p - b))) return 0;
    memcpy(p, s->extra, s->nextra); p += s->nextra;
    n = st_container_build(out, cap, a, 8, b, (uint32_t)(p - b));
    return n;
}

int cr_parse(CareerState *dst, const uint8_t *buf, size_t len)
{
    StContainerView v;
    CareerState t;
    uint32_t schema;
    size_t pos = 0;
    int have_sponsor = 0, have_sms = 0, have_owned = 0, config_count = -1, perf_count = -1, vinyl_count = -1;
    int rc = st_container_parse(buf, len, &v);
    if (rc != ST_OK) return ST_E_CORRUPT;
    if (v.size_a < 8 || g32(v.a) != CR_MAGIC) return ST_E_CORRUPT;
    schema = g32(v.a + 4);
    if (schema == 0) return ST_E_CORRUPT;
    if (schema > CR_SCHEMA) return ST_E_INCOMPATIBLE;
    memset(&t, 0, sizeof t);
    while (pos < v.size_b) {
        unsigned tag; uint32_t l; const uint8_t *d;
        if (v.size_b - pos < 8) return ST_E_CORRUPT;
        tag = g16(v.b + pos); l = g32(v.b + pos + 4);
        if (l > v.size_b - pos - 8) return ST_E_CORRUPT;
        d = v.b + pos + 8;
        switch (tag) {
        case 1:
            if (l < 24) return ST_E_CORRUPT;
            t.started = d[0]; t.stage = d[1]; t.intro_done = d[2];
            t.bank = (int64_t)g64(d + 4); t.rep = g32(d + 12); t.entered = g32(d + 16); t.won = g32(d + 20);
            break;
        case 2: {
            uint32_t i, n;
            if (l % 8 != 0 || l / 8 > CD_MAX_RACES) return ST_E_CORRUPT;
            n = l / 8;
            for (i = 0; i < n; i++) {
                const uint8_t *q = d + 8 * i;
                t.rec[i].hash = g32(q); t.rec[i].best_place = q[4]; t.rec[i].flags = q[5];
                t.rec[i].attempts = (uint16_t)g16(q + 6);
            }
            t.nrec = (int)n;
            break; }
        case 3:
            if (l > 31) return ST_E_CORRUPT;
            memset(t.car, 0, sizeof t.car); memcpy(t.car, d, l);
            break;
        case 4: {
            int i;
            if (l < 16) return ST_E_CORRUPT;
            for (i = 0; i < 4; i++) t.pose[i] = gf(d + 4 * i);
            break; }
        case 5:
            if (schema < 2) break;   /* not defined in schema 1: dropped, rebuilt by the migration below */
            {
                uint32_t i, n;
                if (l < 4 || d[0] > CR_MAX_OWNED || l != 4u + 32u * d[0]) return ST_E_CORRUPT;
                n = d[0];
                if (n ? d[1] >= n : d[1] != 0) return ST_E_CORRUPT;
                t.nowned = (uint8_t)n; t.active = d[1]; t.region = d[2];
                for (i = 0; i < n; i++) { memcpy(t.owned[i], d + 4 + 32 * i, 31); t.owned[i][31] = 0; }
                have_owned = 1;
            }
            break;
        case 6:
            if (schema < 3) break;
            if (config_count >= 0 || l % 88 || l / 88 > CR_MAX_OWNED) return ST_E_CORRUPT;
            config_count = (int)(l / 88);
            for (int i = 0; i < config_count; i++) {
                const uint8_t *q = d + 88*i; GarageConfig *c = &t.config[i];
                c->car.body_kit = (int32_t)g32(q); c->car.hood_style = (int32_t)g32(q + 4);
                c->car.spoiler_style = (int32_t)g32(q + 8); c->car.wheel_style_id = (int32_t)g32(q + 12);
                for (int j = 0; j < N2_PART_COUNT; j++) c->car.parts[j] = (int32_t)g32(q + 16 + 4*j);
                memcpy(c->rim_brand, q + 60, 24); c->rim_style = (int32_t)g32(q + 84);
                if (!config_valid(c)) return ST_E_CORRUPT;
            }
            break;
        case 7:
            if (schema < 4) break;
            if (perf_count >= 0 || l % 48 || l / 48 > CR_MAX_OWNED) return ST_E_CORRUPT;
            perf_count = (int)(l / 48);
            for (int i = 0; i < perf_count; i++) {
                const uint8_t *q = d + 48*i;
                for (int j = 0; j < 3; j++) t.perf[i][j] = g32(q + 4*j);
                for (int j = 0; j < CR_PAINT_SLOTS; j++) t.paint[i][j] = g32(q + 12 + 4*j);
                if (t.perf[i][2] >> (CD_PERF_COMPS - 64)) return ST_E_CORRUPT;   /* bits past component 67 */
            }
            break;
        case 8:
            if (schema < 5) break;
            if (have_sms++ || l < 4 || g16(d) > CD_MAX_SMS ||
                l != 4u + 8u * g16(d) || d[2] > 1 || d[3]) return ST_E_CORRUPT;
            t.sms_ready = d[2];
            for (unsigned i = 0; i < g16(d); i++) {
                const uint8_t *q = d + 4 + 8*i;
                if (q[4] > 1 || q[5] || q[6] || q[7] || !cr_sms_receive(&t, g32(q), q[4])) return ST_E_CORRUPT;
            }
            break;
        case 9:
            if (schema < 6) break;
            if (have_sponsor++ || l != 4u * CD_MAX_STAGES) return ST_E_CORRUPT;
            for (int i = 0; i < CD_MAX_STAGES; i++) t.sponsor[i] = g32(d + 4*i);
            break;
        case 10:
            /* Task AP: the per-car vinyl layers (16 bytes per layer, 4 layers per owned car). A missing TLV
             * (any writer before this change, or one with no vinyl installed) simply means no vinyls. */
            if (vinyl_count >= 0 || l % (16u * CR_VINYL_LAYERS) || l / (16u * CR_VINYL_LAYERS) > CR_MAX_OWNED)
                return ST_E_CORRUPT;
            vinyl_count = (int)(l / (16u * CR_VINYL_LAYERS));
            for (int i = 0; i < vinyl_count; i++)
                for (int j = 0; j < CR_VINYL_LAYERS; j++) {
                    const uint8_t *q = d + 16u * CR_VINYL_LAYERS * i + 16*j;
                    t.vinyl[i][j].design = g32(q);
                    for (int c = 0; c < CR_VINYL_COLORS; c++) t.vinyl[i][j].colour[c] = g32(q + 4 + 4*c);
                }
            break;
        case 11:
            if (schema < 7) break;   /* older saves carry no cover block: the loader derives it (cr_covers_sync) */
            if (l != 16 || g32(d + 12)) return ST_E_CORRUPT;
            t.mag_mask = g32(d); t.dvd_mask = g32(d + 4); t.stars = g32(d + 8);
            break;
        default:
            if (8u + l > sizeof t.extra - t.nextra) return ST_E_CORRUPT;
            memcpy(t.extra + t.nextra, v.b + pos, 8u + l);
            t.nextra += 8u + l;
            break;
        }
        pos += 8u + l;
    }
    if (!have_owned) {   /* schema 1 migration: the one car driven so far is the one owned */
        t.region = CR_REGION_UNKNOWN; t.active = 0; t.nowned = 0;
        if (t.car[0]) { set_name(t.owned[0], t.car); t.nowned = 1; }
    }
    if (config_count >= 0 && config_count != t.nowned) return ST_E_CORRUPT;
    if (perf_count >= 0 && perf_count != t.nowned) return ST_E_CORRUPT;   /* schema < 4 / missing: all stock (zeroed) */
    /* Old-save migration: TLV 11 is a snapshot of cr_covers_sync, and pre-7 saves carry none. cr_parse has no
     * CareerData here, so the loader (cr_load_file -> cr_covers_sync) recomputes the masks from the race
     * records right after this returns; a stored snapshot is only ever a cache of the same result. */
    if (vinyl_count >= 0 && vinyl_count != t.nowned) return ST_E_CORRUPT;
    *dst = t;
    return ST_OK;
}

/* ---- files ---- */
static int cr_path(const char *root, const char *profile, const char *suffix, char *out, size_t cap)
{
    int n;
    if (!root || !profile || !st_profile_name_valid(profile)) return ST_E_ARG;
    n = snprintf(out, cap, "%s/%s/%s%s", root, profile, CR_FILE_NAME, suffix);
    return (n < 0 || (size_t)n >= cap) ? ST_E_ARG : ST_OK;
}
static int write_atomic(const char *path, const char *tmp, const uint8_t *buf, size_t n)
{
    FILE *f = fopen(tmp, "wb");
    int ok;
    if (!f) return ST_E_NOTFOUND;
    ok = fwrite(buf, 1, n, f) == n;
    if (fflush(f) != 0) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok) { remove(tmp); return ST_E_IO; }
    if (rename(tmp, path) != 0) {
        remove(path);                       /* Windows rename does not replace */
        if (rename(tmp, path) != 0) { remove(tmp); return ST_E_IO; }
    }
    return ST_OK;
}
static int read_file(const char *path, uint8_t *buf, size_t cap, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return ST_E_NOTFOUND;
    *n = fread(buf, 1, cap, f);
    if (ferror(f)) { fclose(f); return ST_E_IO; }
    if (*n == cap && fgetc(f) != EOF) { fclose(f); return ST_E_CORRUPT; }   /* too large */
    fclose(f);
    return ST_OK;
}

int cr_save_file(const char *root, const char *profile, const CareerState *s)
{
    char path[1024], tmp[1032];
    uint8_t buf[CR_BUF_MAX];
    size_t n;
    int rc = cr_path(root, profile, "", path, sizeof path);
    if (rc == ST_OK) rc = cr_path(root, profile, ".tmp", tmp, sizeof tmp);
    if (rc != ST_OK) return rc;
    n = cr_serialize(s, buf, sizeof buf);
    if (n == 0) return ST_E_ARG;
    return write_atomic(path, tmp, buf, n);
}

int cr_load_file(const char *root, const char *profile, CareerState *s)
{
    char path[1024];
    uint8_t buf[CR_BUF_MAX];
    size_t n = 0;
    int rc = cr_path(root, profile, "", path, sizeof path);
    if (rc != ST_OK) return rc;
    rc = read_file(path, buf, sizeof buf, &n);
    if (rc != ST_OK) return rc;
    return cr_parse(s, buf, n);
}

int cr_load_sync(const char *root, const char *profile, CareerState *s, const CareerData *cd)
{
    int rc = cr_load_file(root, profile, s);
    if (rc == ST_OK && cd) cr_covers_sync(s, cd);
    return rc;
}

int cr_copy_file(const char *root, const char *from, const char *to)
{
    char src[1024], dst[1024], tmp[1032];
    uint8_t buf[CR_BUF_MAX];
    size_t n = 0;
    int rc = cr_path(root, from, "", src, sizeof src);
    if (rc == ST_OK) rc = cr_path(root, to, "", dst, sizeof dst);
    if (rc == ST_OK) rc = cr_path(root, to, ".tmp", tmp, sizeof tmp);
    if (rc != ST_OK) return rc;
    rc = read_file(src, buf, sizeof buf, &n);
    if (rc != ST_OK) return rc;
    return write_atomic(dst, tmp, buf, n);
}

/* ---- career status: covers, star rating, progress (docs/parity/CAREER-STATUS.md) ---- */

/* [data] The 20 magazine award rows of chunk 0x34A16, in career order (stage, then the Nth world win of the
 * condition). career_data.c does not read that chunk and career.c must not open files, so the rows are carried
 * here; tools/career_status_probe.py re-derives them from GLOBALB.BUN and prints the same table. */
static const CrCover cr_mag[CR_MAG_COVERS] = {
    {2, 4}, {2, 8},
    {3, 2}, {3, 6}, {3, 11}, {3, 18},
    {4, 3}, {4, 7}, {4, 11}, {4, 16}, {4, 20}, {4, 27},
    {5, 4}, {5, 9}, {5, 16}, {5, 20}, {5, 25}, {5, 28}, {5, 32}, {5, 34}
};

const CrCover *cr_cover_magazine(int i) { return i >= 0 && i < CR_MAG_COVERS ? &cr_mag[i] : NULL; }
int cr_cover_dvd_stars(int i) { return i >= 0 && i < CR_DVD_COVERS ? i + 1 : 0; }   /* [data] star levels 1..10, one each */

int cr_mag_index(int stage, int nth_win)
{
    int i;
    for (i = 0; i < CR_MAG_COVERS; i++)
        if (cr_mag[i].stage == stage && cr_mag[i].n == nth_win) return i;
    return -1;
}

/* [inferred] Upgrades needed per star level. Every car is rated on a ten-star visual system and "the hotter the
 * parts, the higher your rating gets" (LOADING_GAMEPLAY_VISUAL_RATING), but no formula or star table exists in
 * the data, so this is ours. It is calibrated against the retail unlock tiers (0x34A1C: level 2 of most
 * categories opens around stage 3, level 3 around stage 4) so the star level a stage's own purchases can reach
 * always covers that stage's DVD pool - otherwise cr_stage_complete's DVD test would gate progress on parts the
 * stage has not unlocked yet. */
static const int cr_star_threshold[CR_STARS_MAX + 1] = { 0, 0, 2, 4, 6, 8, 11, 14, 17, 20, 24 };

int cr_star_rating(const CareerState *s, const CareerData *cd)
{
    int i, lvl, n = 0, stars;
    unsigned used = 0;
    if (!s || s->nowned == 0 || s->active >= s->nowned) return 1;
    /* [inferred] one visual upgrade per installed paint slot: body, rims, calipers, muffler, hoses, vinyl.
     * cr_paint_slot maps a paint *group* to a slot (groups gloss/metal/pearl all fill slot 0), so iterate the
     * groups and mark slots rather than comparing group to slot. */
    for (i = 0; i < CD_PAINT_GROUPS; i++) {
        int slot = cr_paint_slot(i);
        if (slot >= 0 && s->paint[s->active][slot]) used |= 1u << slot;
    }
    for (i = 0; i < CR_PAINT_SLOTS; i++) if ((used >> i) & 1u) n++;
    if (cd) {
        float u[CD_PERF_CATS][4];
        cr_perf_fraction(s, cd, u);
        for (i = 0; i < CD_PERF_CATS; i++)
            if ((lvl = cr_perf_level_of(u[i][0])) > 0) n += lvl;   /* [inferred] a maxed category counts its level */
    }
    for (stars = CR_STARS_MAX; stars >= 1; stars--)
        if (n >= cr_star_threshold[stars]) break;
    return stars;
}

int cr_covers_sync(CareerState *s, const CareerData *cd)
{
    int i, n = 0, wins = cr_world_wins_total(s, cd);
    uint32_t mv = 0, dv = 0;
    int stars = cr_star_rating(s, cd);
    /* [inferred] The retail award condition is the Nth world win of the cover's stage; the only counter the
     * save keeps is career-wide, and stages are sequential, so a career-wide world count is the closest
     * faithful reading. The cover's own stage must already be reached, so a career that somehow has many wins
     * in an early stage cannot collect later covers early. */
    for (i = 0; i < CR_MAG_COVERS; i++)
        if (cr_mag[i].stage <= s->stage && wins >= (int)cr_mag[i].n) mv |= 1u << i, n++;
    for (i = 0; i < CR_DVD_COVERS; i++)
        if (stars >= i + 1) dv |= 1u << i, n++;
    s->mag_mask = mv; s->dvd_mask = dv; s->stars = (uint32_t)stars;
    return n;
}

int cr_mag_won(const CareerState *s, int i) { return s && i >= 0 && i < CR_MAG_COVERS ? (int)((s->mag_mask >> i) & 1u) : 0; }
int cr_dvd_won(const CareerState *s, int i) { return s && i >= 0 && i < CR_DVD_COVERS ? (int)((s->dvd_mask >> i) & 1u) : 0; }
int cr_mag_count(const CareerState *s) { int i, n = 0; if (s) for (i = 0; i < CR_MAG_COVERS; i++) n += cr_mag_won(s, i); return n; }
int cr_dvd_count(const CareerState *s) { int i, n = 0; if (s) for (i = 0; i < CR_DVD_COVERS; i++) n += cr_dvd_won(s, i); return n; }

/* [data] Chunk 0x34A16 offers exactly req_dvd DVD rows per stage, in rising star level. The award rows carry a
 * stage field of their own (1..4) while the stage table reads req_dvd on stages 0..5 = 0,0,1,2,3,4, and the two
 * line up one-for-one: the career stage that requires N DVDs is the one whose pool has N levels. Pool per
 * stage: 2 -> {1}, 3 -> {2,3}, 4 -> {4,5,6}, 5 -> {7,8,9,10} (docs/parity/CAREER-STATUS.md 4). career.c cannot
 * read that chunk, so the pool boundary is derived from the stage table, which carries the same numbers: the
 * highest star level a stage can hand out is the cumulative req_dvd up to and including it. */
int cr_dvd_cap_stage(const CareerData *cd, int stage)
{
    const CdStage *st = cd ? find_stage(cd, stage) : NULL;
    int i, cap = 0;
    if (!st || st->req_dvd == 0) return 0;
    /* Stage indexes in the table are the array order (stage[i].index), not the loop counter, so this cannot
     * use find_stage(s) to walk them. */
    for (i = 0; i < cd->nstage; i++) {
        cap += cd->stage[i].req_dvd;
        if (cd->stage[i].index == stage) break;
    }
    return cap > CR_DVD_COVERS ? CR_DVD_COVERS : cap;
}

int cr_dvd_covers_met(const CareerState *s, const CareerData *cd, int stage)
{
    const CdStage *st = cd ? find_stage(cd, stage) : NULL;
    int cap;
    if (!s || !st || st->req_dvd == 0) return 1;
    cap = cr_dvd_cap_stage(cd, stage);
    /* [inferred] A requirement with no offer in that stage cannot gate anything: do not invent one. */
    if (cap <= 0) return 1;
    return cr_star_rating(s, cd) >= cap;
}

int cr_wins_in(const CareerState *s, const CareerData *cd, int stage, int cat)
{
    return s && cd ? count_wins(s, cd, stage, cat) : 0;
}
int cr_world_wins_stage(const CareerState *s, const CareerData *cd, int stage)
{
    return cr_wins_in(s, cd, stage, CD_CAT_WORLD);
}
int cr_world_wins_total(const CareerState *s, const CareerData *cd)
{
    int st, n = 0;
    if (!s || !cd) return 0;
    /* Stage indexes are not contiguous (0 is the intro), so walk the array bounds, not find_stage(). */
    for (st = 0; st < CD_MAX_STAGES; st++) n += cr_world_wins_stage(s, cd, st);
    return n;
}

int cr_region_percent(const CareerState *s, const CareerData *cd, int stage)
{
    const CdStage *st = cd ? find_stage(cd, stage) : NULL;
    int w;
    /* [inferred] cd->stage[i].index is the stage number; callers of this UI row pass that number. Anything
     * else (0 = the intro, a position in the array, an unreachable stage) has no region row to show: 100. */
    if (!st || stage < 1 || st->index != stage || st->req_total == 0) return 100;
    w = cr_wins_in(s, cd, stage, -1);
    /* [data] retail's own sample row reads "120.00%", so the figure is not clamped at 100. */
    return (int)((100 * (int64_t)w + st->req_total / 2) / st->req_total);
}

int cr_win_percent(const CareerState *s)
{
    if (!s || s->entered == 0) return 0;
    return (int)(100 * (int64_t)s->won / s->entered);
}

int cr_sms_receive(CareerState *s, uint32_t hash, int read)
{
    if (!s || !hash || s->nsms >= CD_MAX_SMS) return 0;
    for (int i = 0; i < s->nsms; i++) if (s->sms[i].hash == hash) return 0;
    s->sms[s->nsms].hash = hash; s->sms[s->nsms++].read = read != 0;
    return 1;
}
int cr_sms_read(CareerState *s, uint32_t hash)
{
    if (!s) return 0;
    for (int i = 0; i < s->nsms; i++) if (s->sms[i].hash == hash) { s->sms[i].read = 1; return 1; }
    return 0;
}
int cr_sms_unread(const CareerState *s)
{
    int n = 0;
    if (s) for (int i = 0; i < s->nsms; i++) n += !s->sms[i].read;
    return n;
}
/* [inferred] SMS trigger 12 = world wins, 10 = sponsor wins, 9 = URL wins.
 * Match the exact 0x34A1C type/value before consulting the common unlock rule. */
static int sms_condition(const CareerState *s, const CareerData *cd, int i, int shop, double elapsed, int migrate)
{
    const CdSms *m = &cd->sms[i];
    if (m->kind == CD_SMS_UNLOCK) {
        int type = m->trigger == 12 ? CD_ULK_WINS : m->trigger == 10 ? CD_ULK_SPONSOR_WINS :
                   m->trigger == 9 ? CD_ULK_URL_WINS : -1;
        for (int u = 0; u < cd->nulk; u++) for (int l = 0; l < 3; l++)
            if (cd->ulk[u].l[l].type == type && cd->ulk[u].l[l].value == m->arg &&
                cr_unlock_ok(s, cd, cd->ulk[u].id, l+1)) return 1;
        return 0;
    }
    if (!strncmp(m->name, "SMS_CAR_UNLOCK_", 15)) {
        /* [data] Cars reference URL races. [inferred] A notice's per-stage
         * ordinal enumerates distinct regional unlock races in numeric URL order;
         * multiple cars unlocked by one event share one notice. */
        int race[CD_MAX_UNLOCKS], ordinal[CD_MAX_UNLOCKS], n = 0;
        int stage = CD_SMS_ARG_HI(m->arg), which = CD_SMS_ARG_LO(m->arg);
        for (int u = 0; u < cd->nunlock && n < CD_MAX_UNLOCKS; u++) {
            int r = find_race(cd, cd->unlock[u].race[s->region == 1 ? 1 : 0]);
            int named_stage, number, duplicate = 0; char tail;
            if (r < 0 || cd->race[r].stage != stage ||
                sscanf(cd->race[r].name,"S%d_URL_%d%c",&named_stage,&number,&tail) != 2 ||
                named_stage != stage || number < 1) continue;
            for (int k = 0; k < n; k++) if (race[k] == r) duplicate = 1;
            if (!duplicate) {race[n] = r; ordinal[n++] = number;}
        }
        for (int j = 0; j < n; j++) for (int k = j+1; k < n; k++) if (ordinal[k] < ordinal[j]) {
            int tmp = ordinal[j]; ordinal[j] = ordinal[k]; ordinal[k] = tmp;
            tmp = race[j]; race[j] = race[k]; race[k] = tmp;
        }
        return which > 0 && which <= n && race_done(s,cd->race[race[which-1]].name_hash);
    }
    if (m->kind == CD_SMS_TIP) {
        int ordinal = 0;
        for (int k = 0; k < i; k++) if (cd->sms[k].kind == CD_SMS_TIP) ordinal++;
        return s->stage >= 1 && s->won >= (unsigned)ordinal;
    }
    if (m->trigger == 3 && m->kind == CD_SMS_MSG) return migrate || elapsed >= m->arg;
    if (!strcmp(m->name, "SMS_OUTRUN_INTRO")) return s->stage >= 1;
    if (!strcmp(m->name, "SMS_GPS_INTRO")) return s->nowned > 0;
    if (!strcmp(m->name, "SMS_LOC_GO_TO_CAR_LOT_NOW")) return !s->nowned;
    if (!strcmp(m->name, "SMS_LOC_GO_TO_GARAGE")) return s->nowned > 0;
    if (!strcmp(m->name, "SMS_LOC_EVENTS_OUT_THERE")) return s->stage >= 1 &&
        (migrate || (shop >= 0 && shop < cd->nshop && cd->shop[shop].type == CD_SHOP_CRIB));
    if (!strcmp(m->name, "SMS_END_OF_GAME_MESSAGE")) return race_done(s, m->arg);
    return 0;
}
int cr_sms_deliver(CareerState *s, const CareerData *cd, int shop, double elapsed, int migrate)
{
    int n = 0;
    if (!s || !cd || !s->started) return 0;
    for (int i = 0; i < cd->nsms; i++) if (sms_condition(s, cd, i, shop, elapsed, migrate))
        n += cr_sms_receive(s, cd->sms[i].name_hash, migrate);
    s->sms_ready = 1;
    return n;
}
