/* career.c -- career state, rules and save (OpenUG2 M6-S1). See career.h. Pure C99 + stdio. */
#include "career.h"
#include "settings.h"
#include "save_atomic.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CR_BUF_MAX (17u * 1024u)
#define CR_TLV_RIM_BOUGHT 0x5250u
#define CR_RIM_ROW (4u + CR_RIM_BOUGHT_BYTES)
#define CR_TLV_BODY_BOUGHT 0x4250u  /* Optional extension, independent of the legacy schema number. */
/* Maximum known TLV payloads plus the unknown-TLV buffer. */
#define CR_B_MAX   (8u + 16u + 8u + 4u * CD_MAX_STAGES + 12u + 8u * CD_MAX_SMS + 8u + 48u * CR_MAX_OWNED + 8u + 88u * CR_MAX_OWNED + 8u + 24u + 8u + 4u * CD_MAX_RACES * 2u + 8u + 32u + 8u + 16u + 8u + 4u + 32u * CR_MAX_OWNED + 8u + 64u * CR_MAX_OWNED + 8u + 4u * CD_VISUAL_SLOTS * CR_MAX_OWNED + 8u + CD_MAX_STAGES + 8u + 4u * CD_UNIQUE_OPPORTUNITIES + 2u * CR_MAX_OWNED + 8u + 205u * CR_MAX_OWNED + 8u + 6u * CD_MAX_STAGES + 8u + 8u + 4u * CR_ACTIVE_MAX + 8u + 4u * CD_MAX_SHOPS + 8u + 4u * (CR_DECAL_ZONES + CR_DECAL_SLOTS) * CR_MAX_OWNED + 8u + 12u * CR_MAX_OWNED + 12u + CR_BODY_BOUGHT_BYTES * CR_MAX_OWNED + 12u + CR_RIM_ROW * CR_MAX_OWNED + 4096u)
typedef char CrFitsContainer[(ST_CONTAINER_HEADER + 8u + CR_B_MAX <= CR_BUF_MAX) ? 1 : -1];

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

uint32_t cr_race_purse(const CareerState *s, const CareerData *cd, const CdRace *race)
{
    int sponsor = cr_sponsor_current(s, cd);
    if (sponsor >= 0 && race->category == CD_CAT_SPONSOR)
        return cd->sponsor[sponsor].race_purse;
    return race->purse;
}

int cr_outrun_result_seen(const CareerState *s, const CareerData *cd)
{
    if (!s) return 0;
    if (s->outrun_result_seen || race_done(s, name_hash("DDAY_EVENT_A"))) return 1;
    for (int i = 0; i < CD_MAX_STAGES; ++i) if (s->outrun_wins[i]) return 1;
    if (cd) for (int i = 0; i < cd->nsms; ++i) {
        if (cd->sms[i].trigger != 5 && cd->sms[i].trigger != 6) continue;
        for (int j = 0; j < s->nsms; ++j)
            if (s->sms[j].hash == cd->sms[i].name_hash) return 1;
    }
    return 0;
}

int32_t cr_apply_outrun(CareerState *s, const CareerData *cd, int won)
{
    s->outrun_result_seen = 1;
    /* Messages 5 and 6 answer the first outrun won and lost (0x529bd0). */
    for (int i = 0; i < cd->nsms; i++)
        if (cd->sms[i].trigger == (won ? 5 : 6)) cr_sms_receive(s, cd->sms[i].name_hash, 0);
    const CdStage *stage = find_stage(cd, s->stage);
    int32_t stake = stage ? stage->outrun_stake : 0;
    int32_t delta = stake;
    if (!won) {
        if (s->bank <= 0) { cr_refresh(s, cd); return 0; }
        delta = s->bank >= stake ? -stake : -(int32_t)s->bank;
    }
    s->bank += delta;
    if (won && s->stage < CD_MAX_STAGES && s->outrun_wins[s->stage] < UINT8_MAX) {
        s->outrun_wins[s->stage]++;
        cr_covers_sync(s, cd);
    }
    cr_refresh(s, cd);
    return delta;
}

/* Retail compares the top two results, then buckets the percentage by race type.
 * See docs/parity/CAREER-PAYOUTS.md for the executable addresses. */
static int race_reputation(const CdRace *race, const CrResult *result)
{
    if (race->type == CD_TYPE_SCRIPTED || race->type > CD_TYPE_DRIFT ||
        (race->category != CD_CAT_URL && race->category != CD_CAT_WORLD &&
         race->category != CD_CAT_SPONSOR && race->suv != 1))
        return 0;

    float margin = 100.0f;
    if (isfinite(result->winner_metric) && isfinite(result->runner_up_metric) &&
        result->winner_metric > 0 && result->runner_up_metric > 0) {
        double ratio = result->winner_metric / result->runner_up_metric;
        int points = race->type == CD_TYPE_DRIFT || (race->category == CD_CAT_URL && race->nheat > 1);
        margin = 100.0f * (float)(points ? ratio - 1.0 : 1.0 - ratio);
    }
    int threshold = race->type == CD_TYPE_DRIFT && race->category != CD_CAT_URL ? 10 : 1;
    if (margin < threshold) return 0;
    if (margin < 2 * threshold) return 100;
    if (margin < (threshold == 10 ? 30 : 5)) return 200;
    return 300;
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
        if (cat == CD_CAT_WORLD && r->suv == 1) continue;   /* SUV wins are kept apart (0x5004d0, 0x513390) */
        n++;
    }
    return n;
}
int cr_stage_wins(const CareerState *s, const CareerData *cd, int stage) { return count_wins(s, cd, stage, -1); }

/* Event array insertion and occupancy count at 0x513390 and 0x5132e0. */
void cr_stage_event_record(CrStageEvents *events, const CdRace *race)
{
    uint32_t *array;
    int capacity;
    if (!events || !race) return;
    if (race->category == 3 && race->suv != 1) {
        array = events->world; capacity = 35;
    } else if (race->category == 1) {
        array = events->sponsor; capacity = 4;
    } else if (race->category == 2) {
        array = events->url; capacity = 10;
    } else return;
    for (int i = 0; i < capacity; ++i) {
        if (!array[i] || array[i] == race->name_hash) {
            array[i] = race->name_hash;
            return;
        }
    }
}

int cr_stage_event_count(const CrStageEvents *events)
{
    int count = 0;
    if (!events) return -1;
    for (int i = 0; i < 35; ++i) count += events->world[i] != 0;
    for (int i = 0; i < 4; ++i) count += events->sponsor[i] != 0;
    for (int i = 0; i < 10; ++i) count += events->url[i] != 0;
    return count;
}

int cr_stage_opponent_value(const CdStage *stage, int occupied, float *out)
{
    double value;
    if (!stage || !out || occupied < 0 || occupied > 49 ||
        !isfinite(stage->opponent_low) || !isfinite(stage->opponent_high)) return 0;
    value = stage->opponent_high;
    if (occupied && stage->opponent_threshold <= occupied)
        value = (double)stage->opponent_low +
                ((double)stage->opponent_high - stage->opponent_low) * stage->opponent_threshold / occupied;
    if (!isfinite(value) || value > FLT_MAX || value < -FLT_MAX) return 0;
    *out = (float)value;
    return 1;
}

static int completion_entry_done(const CrCompletionEntry *entries, size_t count, uint32_t id)
{
    for (size_t i = 0; i < count; ++i)
        if (entries[i].id == id) return entries[i].status == 1;
    return 0;
}

int cr_stage_completion_step(const CdStage *stage, const CdRace *events, size_t nevents,
                             const CrRequiredAward *awards, size_t nawards,
                             const CrCompletionEntry *entries, size_t nentries,
                             uint8_t *complete, int *current_stage)
{
    if (!stage || !complete || !current_stage || (nevents && !events) ||
        (nawards && !awards) || (nentries && !entries)) return -1;
    if (*complete) return 1;
    int number = (int8_t)stage->index;
    if (stage->final_race) {
        if (!completion_entry_done(entries, nentries, stage->final_race)) return 0;
        for (size_t i = 0; i < nawards; ++i)
            if (awards[i].stage == number && awards[i].required &&
                !completion_entry_done(entries, nentries, awards[i].id)) return 0;
    } else {
        for (size_t i = 0; i < nevents; ++i)
            if ((int8_t)events[i].stage == number &&
                !completion_entry_done(entries, nentries, events[i].name_hash)) return 0;
    }
    *complete = 1;
    if (*current_stage == number) ++*current_stage;
    return 1;
}

int cr_stage_complete(const CareerState *s, const CareerData *cd)
{
    const CdStage *st = find_stage(cd, s->stage);
    if (!st) return 0;
    /* 0x532c60: the last race and the required covers (0x513490); a stage without a last race needs all its
     * events (0x5130a0). The win counts are conditions of the last race itself (0x513510), not of the stage. */
    if (st->final_race && find_race(cd, st->final_race) >= 0)
        return race_done(s, st->final_race) && cr_dvd_covers_met(s, cd, s->stage);
    int events = 0;
    for (int i = 0; i < cd->nrace; i++) {
        if (cd->race[i].stage != s->stage) continue;
        if (!race_done(s, cd->race[i].name_hash)) return 0;
        events++;
    }
    return events > 0;
}

void cr_new(CareerState *s, const CareerData *cd, const char *car)
{
    memset(s, 0, sizeof *s);
    memset(s->tuning, 100, sizeof s->tuning);
    s->sms_ready = 1;
    s->shops_ready = 1;
    s->started = 1; s->stage = 1; s->intro_done = 1;
    s->region = CR_REGION_UNKNOWN;
    if (car) { strncpy(s->car, car, sizeof s->car - 1); s->car[sizeof s->car - 1] = 0; }
    if (s->car[0]) { set_name(s->owned[0], s->car); s->nowned = 1; }
    cr_refresh(s, cd);
}

void cr_new_stage0(CareerState *s, const CareerData *cd, int region)
{
    memset(s, 0, sizeof *s);
    memset(s->tuning, 100, sizeof s->tuning);
    s->sms_ready = 1;
    s->shops_ready = 1;
    s->started = 1; s->stage = 0; s->intro_done = 0;
    s->region = (region == 0 || region == 1) ? (uint8_t)region : (uint8_t)CR_REGION_UNKNOWN;
    cr_refresh(s, cd);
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
/* The contracts look at the average reputation per win of the stage before (0x4a465e, 0x5005e0). A save without
 * that record uses the average of the whole career. */
static double sponsor_reputation(const CareerState *s)
{
    if (s->stage > 0 && s->stage <= CD_MAX_STAGES && s->stage_wins[s->stage - 1])
        return (double)s->stage_rep[s->stage - 1] / s->stage_wins[s->stage - 1];
    return s->won ? (double)s->rep / s->won : 0.0;
}
int cr_sponsor_eligible(const CareerState *s, const CareerData *cd, int sponsor)
{
    if (!s || !cd || !s->started || s->stage >= CD_MAX_STAGES || sponsor < 0 || sponsor >= cd->nsponsor) return 0;
    const CdStage *st = find_stage(cd, s->stage);
    const CdSponsor *sp = &cd->sponsor[sponsor];
    if (!st || !sp->hash || !sp->name[0]) return 0;
    for (int i = 0; i < st->nsponsors && i < 5; i++) if (st->sponsor[i] == sp->hash)
        return count_wins(s, cd, s->stage, CD_CAT_WORLD) >= st->sponsor_wins[i] &&
               sponsor_reputation(s) >= sp->reputation;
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
    cr_refresh(s, cd);
    return 1;
}
static int sponsor_race(const CareerState *s, const CareerData *cd, int race)
{
    int sp = cr_sponsor_current(s, cd);
    static const int types[] = {-1, 0, 5, 4, 1, 2};
    if (sp < 0 || race < 0 || race >= cd->nrace) return 0;
    for (unsigned k = 0; k < sizeof cd->sponsor[sp].race; k++) {
        int selector = cd->sponsor[sp].race[k];
        if (selector >= 1 && selector <= 5 && cd->race[race].type == types[selector]) return 1;
    }
    return 0;
}

static int active_is_suv(const CareerState *s, const CareerData *cd)
{
    int type = s->active < s->nowned && s->active < CR_MAX_OWNED ? cd_car_type(cd, s->owned[s->active]) : -1;
    return type >= 8 && type <= 10;   /* 0x6103f0 */
}

/* The last race of the career opens by itself: from the win of the race it names until its own win, retail offers
 * nothing else (0x527dce). Returns its index then, -2 when it is won and the career is over (0x527e2a), else -1. */
static int last_race(const CareerState *s, const CareerData *cd)
{
    const CdStage *st = find_stage(cd, s->stage);
    int f = st && st->final_race ? find_race(cd, st->final_race) : -1, before;
    if (f < 0 || cd->race[f].type == CD_TYPE_SCRIPTED || cd->race[f].unlock_mode != CD_UNLOCK_SCRIPTED) return -1;
    before = find_race(cd, cd->race[f].unlock_arg);
    if (before < 0 || cd->race[before].stage != s->stage || !race_done(s, cd->race[before].name_hash)) return -1;
    return !race_done(s, st->final_race) ? f : cr_dvd_covers_met(s, cd, s->stage) ? -2 : -1;
}

int cr_eligible(const CareerState *s, const CareerData *cd, int race)
{
    const CdRace *r;
    int ri;
    if (!s || !cd || race < 0 || race >= cd->nrace) return 0;
    r = &cd->race[race];
    if (r->stage != s->stage || r->type == CD_TYPE_SCRIPTED) return 0;
    /* Stage 0 has no events until the car purchase (0x527d30); its hidden race is the scripted opening drive. */
    if (r->stage == 0 && (r->hidden || !s->nowned)) return 0;
    if (r->suv == 1 && !active_is_suv(s, cd)) return 0;   /* 0x527cab, 0x532c42 */
    int last = last_race(s, cd);
    if (last != -1 && last != race) return 0;
    if (r->category == CD_CAT_SPONSOR && !sponsor_race(s, cd, race)) return 0;
    ri = find_rec(s, r->name_hash);
    if (rule_hidden_by_win(ri >= 0 ? &s->rec[ri] : NULL)) return 0;
    switch (r->unlock_mode) {
    case CD_UNLOCK_SPONSOR:   return sponsor_race(s, cd, race);
    case CD_UNLOCK_STAGE:     return 1;
    case CD_UNLOCK_SCRIPTED:  /* the argument names the race before it; earlier stages are done (0x527c92) */
        ri = r->unlock_arg ? find_race(cd, r->unlock_arg) : -1;
        return ri < 0 || cd->race[ri].stage != s->stage || race_done(s, r->unlock_arg);
    /* 0x513510: world wins open a URL event; the last one also needs sponsor and URL wins and the covers. */
    case CD_UNLOCK_URL:       return count_wins(s, cd, s->stage, CD_CAT_WORLD) >= (int)(r->unlock_arg >> 16);
    case CD_UNLOCK_URL_FINAL:
        return cr_dvd_covers_met(s, cd, s->stage) &&
               count_wins(s, cd, s->stage, CD_CAT_WORLD) >= (int)((r->unlock_arg >> 8) & 0xFF) &&
               count_wins(s, cd, s->stage, CD_CAT_SPONSOR) >= (int)((r->unlock_arg >> 16) & 0xFF) &&
               count_wins(s, cd, s->stage, CD_CAT_URL) >= (int)((r->unlock_arg >> 24) & 0xFF);
    default:                  return 0;
    }
}

/* 0x513600: world disciplines, SUV, then sponsor disciplines. */
static int race_type_member(const CdRace *r, int type)
{
    static const int discipline[] = {0, 4, 5, 1, 2};
    if (type == 5) return r->suv == 1;
    if (type < 0 || type > 10) return 0;
    if (type < 5) return r->category == CD_CAT_WORLD && r->suv != 1 && r->type == discipline[type];
    return r->category == CD_CAT_SPONSOR && r->type == discipline[type - 6];
}

static int active_has(const CareerState *s, uint32_t hash)
{
    for (int i = 0; i < s->nactive; i++) if (s->active_race[i] == hash) return 1;
    return 0;
}

static int active_count(const CareerState *s, const CareerData *cd, int type)
{
    int n = 0;
    for (int i = 0; i < s->nactive; i++) {
        int r = find_race(cd, s->active_race[i]);
        if (r >= 0) n += type < 0 ? cd->race[r].hidden != 0 : race_type_member(&cd->race[r], type);
    }
    return n;
}

static int active_limit(const CareerState *s, const CareerData *cd, const CdStage *st, int type)
{
    static const int selector[] = {1, 3, 2, 4, 5};
    if (type < 6) return type == 5 && !active_is_suv(s, cd) ? 0 : st->active_limit[type];
    int sp = cr_sponsor_current(s, cd), n = 0;
    if (sp < 0) return 0;
    for (unsigned i = 0; i < sizeof cd->sponsor[sp].race; i++)
        n += cd->sponsor[sp].race[i] == selector[type - 6];
    for (int i = 0; i < cd->nrace; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage == s->stage && race_type_member(r, type) && race_done(s, r->name_hash)) n--;
    }
    return n > 0 ? n : 0;
}

static uint32_t start_seed;
void cr_race_seed(uint32_t seed) { start_seed = seed; }

static uint32_t race_random(CareerState *s, uint32_t bound)
{
    /* Small local generator; retail's global random stream is intentionally not shared. */
    s->race_seed = s->race_seed * 1664525u + 1013904223u;
    return s->race_seed % bound;
}

static void shops_sync(CareerState *s, const CareerData *cd);

void cr_refresh(CareerState *s, const CareerData *cd)
{
    if (!s || !cd) return;
    shops_sync(s, cd);
    uint32_t old[CR_ACTIVE_MAX];
    int count = s->nactive <= CR_ACTIVE_MAX ? s->nactive : 0;
    memcpy(old, s->active_race, (size_t)count * sizeof *old);
    memset(s->active_race, 0, sizeof s->active_race);
    s->nactive = 0;
    s->races_ready = 1;
    if (!s->race_seed) s->race_seed = start_seed;
    const CdStage *st = find_stage(cd, s->stage);
    if (!s->started || !st || (s->stage == 0 && !s->nowned)) return;
    int last = last_race(s, cd);
    if (last >= 0) { s->active_race[s->nactive++] = cd->race[last].name_hash; return; }
    if (last == -2) return;
    int suv = active_is_suv(s, cd);
    for (int i = 0; i < count; i++) {
        int at = find_race(cd, old[i]);
        if (at < 0) continue;
        const CdRace *r = &cd->race[at];
        if (r->stage == s->stage && !race_done(s, r->name_hash) &&
            (r->suv != 1 || suv) && !active_has(s, r->name_hash))
            s->active_race[s->nactive++] = r->name_hash;
    }
    for (int type = 0; type <= 10 && s->nactive < CR_ACTIVE_MAX; type++) {
        int limit = active_limit(s, cd, st, type);
        while (s->nactive < CR_ACTIVE_MAX && (limit == -1 || active_count(s, cd, type) < limit)) {
            int candidate[CD_MAX_RACES], n = 0;
            for (int i = 0; i < cd->nrace; i++) {
                const CdRace *r = &cd->race[i];
                if (r->stage != s->stage || r->category == CD_CAT_URL || r->hidden ||
                    r->type == CD_TYPE_SCRIPTED || race_done(s, r->name_hash) ||
                    active_has(s, r->name_hash) || !race_type_member(r, type) || (r->suv == 1 && !suv)) continue;
                /* The career finale is reserved for the exclusive branch (0x527c92). */
                if (r->name_hash == st->final_race && r->unlock_mode == CD_UNLOCK_SCRIPTED &&
                    find_race(cd, r->unlock_arg) >= 0 && cd->race[find_race(cd, r->unlock_arg)].stage == s->stage) continue;
                candidate[n++] = i;
            }
            if (!n) break;
            /* Retail swaps every candidate with an index from the full candidate range. */
            for (int i = 0; i < n; i++) {
                int j = (int)race_random(s, (uint32_t)n), swap = candidate[i];
                candidate[i] = candidate[j]; candidate[j] = swap;
            }
            s->active_race[s->nactive++] = cd->race[candidate[0]].name_hash;
        }
    }
    for (int i = 0; i < cd->nrace && s->nactive < CR_ACTIVE_MAX; i++) {
        const CdRace *r = &cd->race[i];
        if (r->stage != s->stage || r->type == CD_TYPE_SCRIPTED || race_done(s, r->name_hash) ||
            active_has(s, r->name_hash)) continue;
        if (r->hidden && (s->stage != 0) &&
            (st->hidden_limit == -1 || active_count(s, cd, -1) < st->hidden_limit))
            s->active_race[s->nactive++] = r->name_hash;
    }
    for (int i = 0; i < cd->nrace && s->nactive < CR_ACTIVE_MAX; i++)
        if (cd->race[i].category == CD_CAT_URL && !active_has(s, cd->race[i].name_hash) && cr_eligible(s, cd, i))
            s->active_race[s->nactive++] = cd->race[i].name_hash;
}

int cr_available(const CareerState *s, const CareerData *cd, int race)
{
    if (!s || !cd || race < 0 || race >= cd->nrace) return 0;
    return active_has(s, cd->race[race].name_hash) && cr_eligible(s, cd, race);
}

int cr_list(const CareerState *s, const CareerData *cd, int *out, int cap)
{
    int i, n = 0;
    /* Hidden races can be entered but are not on the map (0x532c25): the player finds them. */
    for (i = 0; i < cd->nrace && n < cap; i++) if (!cd->race[i].hidden && cr_available(s, cd, i)) out[n++] = i;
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
        cr_covers_sync(s, cd);
        if (!cr_stage_complete(s, cd) || !find_stage(cd, s->stage + 1)) break;
        s->stage++;
    }
    cr_refresh(s, cd);
}
int cr_advance(CareerState *s, const CareerData *cd)
{
    int before = s->stage;
    if (s->started && s->stage > 0) advance(s, cd);
    else cr_refresh(s, cd);
    return s->stage != before;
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
        const CdRace *race = &cd->race[ri];
        CrReward rw = fn ? fn(user, race, r, 1)
                         : (CrReward){(int32_t)cr_race_purse(s, cd, race), race_reputation(race, r)};
        s->bank += rw.cash;
        if (rw.rep >= 0) s->rep += (uint32_t)rw.rep;
        else s->rep = ((uint32_t)-rw.rep > s->rep) ? 0u : s->rep - (uint32_t)-rw.rep;
        if (s->stage < CD_MAX_STAGES && rw.rep >= 0) {   /* 0x513430: sum and count of the wins of the stage */
            s->stage_rep[s->stage] += (uint32_t)rw.rep;
            s->stage_wins[s->stage]++;
        }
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

static int shop_seen(const CareerState *s, uint32_t hash)
{
    for (int i = 0; i < s->nshop_seen; i++) if (s->shop_seen[i] == hash) return 1;
    return 0;
}

static void shop_see(CareerState *s, uint32_t hash)
{
    if (hash && !shop_seen(s, hash) && s->nshop_seen < CD_MAX_SHOPS) s->shop_seen[s->nshop_seen++] = hash;
}

/* Saves from before the discovery record: the shops the player could already use stay on the map. */
static void shops_sync(CareerState *s, const CareerData *cd)
{
    if (s->shops_ready || !s->started || !cd->nshop) return;
    for (int i = 0; i < cd->nshop; i++)
        if (cd->shop[i].hidden && cd->shop[i].open_stage <= s->stage) shop_see(s, cd->shop[i].hash);
    s->shops_ready = 1;
}

/* Markers often lie on the zone edge; tolerate their stored float rounding. */
static int shop_point_near_zone(const CdZone *zone, float x, float y)
{
    if (point_in_quad(zone->poly, x, y)) return 1;
    for (int i = 0, j = 3; i < 4; j = i++) {
        float ax = zone->poly[j][0], ay = zone->poly[j][1];
        float dx = zone->poly[i][0] - ax, dy = zone->poly[i][1] - ay;
        float len = dx * dx + dy * dy, t = len > 0 ? ((x-ax)*dx + (y-ay)*dy) / len : 0;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        dx = x - ax - t*dx; dy = y - ay - t*dy;
        if (dx*dx + dy*dy <= 0.25f*0.25f) return 1;
    }
    return 0;
}

int cr_shop_height(const CareerData *cd, int shop, float *height)
{
    int z, m, gps;
    const CdZone *zone;
    if (!cd || !height || shop < 0 || shop >= cd->nshop) return 0;
    z = find_zone(cd, cd->shop[shop].zone_hash);
    if (z < 0) return 0;
    zone = &cd->zone[z];
    gps = zone->gps[0] || zone->gps[1];  /* zero XYZ is an absent goal, not sea-level evidence */
    m = cd_find_marker(cd, cd->shop[shop].hash);
    if (m >= 0) {
        const CdMarker *marker = &cd->marker[m];
        if (!isfinite(marker->x) || !isfinite(marker->y) || !isfinite(marker->z) ||
            !shop_point_near_zone(zone, marker->x, marker->y)) return 0;
        /* The approach can be on another level. If it disagrees by the entire
         * entry tolerance, neither record proves the road height at this zone.
         * Do not turn a suspect marker into an unreachable shop. */
        if (gps && fabsf(marker->z - (float)zone->gps[2]) >= 8.f) return 0;
        *height = marker->z;
        return 1;
    }
    /* A distant GPS approach gives no safe height under the shop. */
    if (!gps || !point_in_quad(zone->poly, (float)zone->gps[0], (float)zone->gps[1])) return 0;
    *height = (float)zone->gps[2];
    return 1;
}

static int shop_height_matches(const CareerData *cd, int shop, float z)
{
    static uint32_t warned;
    float height;
    if (!isfinite(z)) return 0;
    if (cr_shop_height(cd, shop, &height)) {
        /* Upstream development's shop_site_near uses an 8 m vertical gate. */
        return fabsf(z - height) < 8.f;
    }
    if (shop < 32 && !(warned & (1u << shop))) {
        fprintf(stderr, "shop entry: %s has no consistent in-zone marker/GPS height; keeping XY-only checks\n", cd->shop[shop].name);
        warned |= 1u << shop;
    }
    return 1;
}

/* 0x512ff0: driving into the zone of a shop of an open stage puts it on the map, even while its own condition
 * still keeps it closed. No message is shown. */
int cr_shop_discover(CareerState *s, const CareerData *cd, float x, float y, float height)
{
    if (!s || !cd || !s->shops_ready) return -1;
    for (int i = 0; i < cd->nshop; i++) {
        const CdShop *p = &cd->shop[i];
        if (!p->hidden || p->open_stage > s->stage || shop_seen(s, p->hash)) continue;
        int z = find_zone(cd, p->zone_hash);
        if (z < 0 || !point_in_quad(cd->zone[z].poly, x, y)) continue;
        if (!shop_height_matches(cd, i, height)) continue;
        shop_see(s, p->hash);
        return i;
    }
    return -1;
}

int cr_shop_open(const CareerState *s, const CareerData *cd, int shop)
{
    if (shop < 0 || shop >= cd->nshop) return 0;
    const CdShop *p = &cd->shop[shop];
    if (p->open_stage > s->stage || !rule_shop_works(p)) return 0;
    if (p->hidden && s->shops_ready && !shop_seen(s, p->hash)) return 0;   /* 0x51313A */
    switch (p->known) {   /* 0x512870 */
    case CD_SHOP_IF_RACE: {
        int r = p->known_arg ? find_race(cd, p->known_arg) : -1;
        return r < 0 || cd->race[r].stage < s->stage || race_done(s, p->known_arg); }
    case CD_SHOP_IF_URL:     return count_wins(s, cd, p->open_stage, CD_CAT_URL) >= (int)p->known_arg;
    case CD_SHOP_IF_WORLD:   return count_wins(s, cd, p->open_stage, CD_CAT_WORLD) >= (int)p->known_arg;
    case CD_SHOP_IF_SPONSOR: return count_wins(s, cd, p->open_stage, CD_CAT_SPONSOR) >= (int)p->known_arg;
    default:                 return 1;
    }
}

int cr_shop_hit(const CareerState *s, const CareerData *cd, float x, float y, float height)
{
    int i;
    for (i = 0; i < cd->nshop; i++) {
        int z;
        if (!cr_shop_open(s, cd, i)) continue;
        z = find_zone(cd, cd->shop[i].zone_hash);
        if (z >= 0 && point_in_quad(cd->zone[z].poly, x, y) && shop_height_matches(cd, i, height)) return i;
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
/* Catalogue row of a body shop menu value. The part's key is the hash of its model name;
 * n2_car_part and n2_mod_catalog_chunk define the values. Categories from 0x501920. */
static const CdVisualPart *body_part(const CareerData *cd, const char *car, int slot,
                                     int value, const char *brand, int *category)
{
    static const struct { uint8_t category; const char *name; } part[N2_PART_COUNT] = {
        [N2_PART_FRONT] = {18, "FRONT_BUMPER"}, [N2_PART_REAR] = {17, "REAR_BUMPER"},
        [N2_PART_SKIRT] = {16, "SKIRT"}, [N2_PART_HOOD] = {11, "HOOD"},
        [N2_PART_HEADLIGHT] = {15, "HEADLIGHT"}, [N2_PART_TAILLIGHT] = {14, "BRAKELIGHT"},
        [N2_PART_SPOILER] = {12, "SPOILER"}, [N2_PART_EXHAUST] = {21, "EXHAUST"},
        [N2_PART_SCOOP] = {20, "ROOF"},
    };
    static const char *const library[] = {"", "", "_HATCH", "_SUV", "_LEVEL1"};
    static const char *const scoop[] = {"", "_DUAL", "_OFFSET"};
    char name[80];
    if (slot == GARAGE_RIM) {
        *category = 13;
        /* Every size of a style has its own row and they share the level. */
        for (int inch = 15; brand && brand[0] && inch <= 24; inch++)
            for (int width = 20; width <= 32; width++) {
                snprintf(name, sizeof name, "%s_STYLE%02d_%d_%d", brand, value, inch, width);
                const CdVisualPart *row = cd_visual_part(cd, cd_hash(name));
                if (row) return row;
            }
        return NULL;
    }
    if (slot < 0 || slot >= N2_PART_COUNT || !part[slot].name) return NULL;
    *category = part[slot].category;
    if (value >= 1000) {
        int lib = value / 1000, variant = value % 1000 / 100;
        if (lib > 5 || variant > 2) return NULL;
        snprintf(name, sizeof name, "%s_STYLE%02d%s", part[slot].name, value % 100,
                 lib == 5 ? scoop[variant] : library[lib]);
    } else {
        if (value < 2) return NULL; /* stock */
        snprintf(name, sizeof name, "%s_%s%02d_%s", car, value > 100 ? "STYLE" : "KIT",
                 (value - 1) % 100, part[slot].name);
    }
    return cd_visual_part(cd, cd_hash(name));
}
static int unlock_ok(const CareerState *s, const CareerData *cd, uint32_t id, int lvl, int pass_stage);
/* Career purchases belong to a car, independently of its fitted parts (0x521be0).
 * Version 1 uses the two-digit number in the model name. Keep the groups in save
 * order. A model and its carbon version, or different libraries, can share a number. */
enum {
    BP_FRONT, BP_REAR, BP_SKIRT, BP_HOOD, BP_HEADLIGHT, BP_TAILLIGHT, BP_CARBON_HOOD,
    BP_SPOILER, BP_SPOILER_HATCH, BP_SPOILER_SUV, BP_EXHAUST, BP_ROOF, BP_DUAL, BP_OFFSET, BP_COUNT
};
typedef char CrBodyGroupsFit[(BP_COUNT * 100 == 8 * CR_BODY_BOUGHT_BYTES) ? 1 : -1];
static int body_bit(int slot, int value)
{
    if (value >= 2 && value <= 100) {
        if (slot == N2_PART_FRONT) return BP_FRONT * 100 + value - 1;
        if (slot == N2_PART_REAR) return BP_REAR * 100 + value - 1;
        if (slot == N2_PART_SKIRT) return BP_SKIRT * 100 + value - 1;
    } else if (value >= 102 && value <= 200) {
        if (slot == N2_PART_HOOD) return BP_HOOD * 100 + value - 101;
        if (slot == N2_PART_HEADLIGHT) return BP_HEADLIGHT * 100 + value - 101;
        if (slot == N2_PART_TAILLIGHT) return BP_TAILLIGHT * 100 + value - 101;
    } else if (value >= 1000 && value <= 5299) {
        int library = value / 1000, model = value % 1000;
        if (slot == N2_PART_SPOILER && library <= 3 && model < 100)
            return (BP_SPOILER + library - 1) * 100 + model;
        if (slot == N2_PART_EXHAUST && library == 4 && model < 100) return BP_EXHAUST * 100 + model;
        if (slot == N2_PART_SCOOP && library == 5) return BP_ROOF * 100 + model;
    }
    return -1;
}

static int body_paid(const CareerState *s, int bit)
{
    return bit >= 0 && (s->body_bought[s->active][bit / 8] & (1u << (bit % 8)));
}
static void remember_body(CareerState *s, int bit)
{
    if (bit >= 0) s->body_bought[s->active][bit / 8] |= (uint8_t)(1u << (bit % 8));
}

static int visual_hood_style(const char *car, const CdVisualPart *part);
static int hood_bit(const CareerState *s, const CdVisualPart *part)
{
    if (!part || !part->level || part->level > 3) return -1;
    int style = visual_hood_style(s->owned[s->active], part);
    return style ? (part->carbon ? BP_CARBON_HOOD : BP_HOOD) * 100 + style : -1;
}

static void remember_model(CareerState *s, const CareerData *cd, int slot, int value)
{
    int bit = body_bit(slot, value), category = 0;
    if (bit < 0 || body_paid(s, bit)) return;
    const CdVisualPart *row = body_part(cd, s->owned[s->active], slot, value, NULL, &category);
    if (row && row->level && row->level <= 3) remember_body(s, bit);
}

static int body_config_value(const CareerState *s, const CareerData *cd, const GarageConfig *now, int slot)
{
    if (!now || !cd || slot < 0 || slot >= N2_PART_COUNT) return 0;
    if (now->car.parts[slot] || slot > N2_PART_HOOD) return now->car.parts[slot];
    if (slot == N2_PART_HOOD && now->car.hood_style > 0 && now->car.hood_style < 100)
        return 101 + now->car.hood_style;
    if (now->car.body_kit <= 0 || now->car.body_kit > 99) return 1;
    int category = 0, kit = now->car.body_kit + 1;
    return body_part(cd, s->owned[s->active], slot, kit, NULL, &category) ? kit : 1;
}
int cr_body_model_value(const CareerState *s, const CareerData *cd, int slot)
{
    return body_config_value(s, cd, cr_car_config(s), slot);
}
int cr_body_offer(const CareerState *s, const CareerData *cd, int slot, int value,
                  const char *brand, CrVisualOffer *out)
{
    const GarageConfig *now = cr_car_config(s);
    if (!now || !cd || !out) return 0;
    int category = 0;
    const CdVisualPart *row = body_part(cd, s->owned[s->active], slot, value, brand, &category);
    *out = (CrVisualOffer){.part = row, .open = 1};
    if (slot == GARAGE_RIM)
        out->installed = !strcmp(now->rim_brand[0] ? now->rim_brand : "NFSU", brand && brand[0] ? brand : "NFSU") &&
                         (now->rim_brand[0] ? now->rim_style : 1) == value;
    else if (slot >= N2_PART_FRONT && slot <= N2_PART_HOOD && value > 0)
        out->installed = cr_body_model_value(s, cd, slot) == value;
    else if (slot >= 0 && slot < N2_PART_COUNT)
        out->installed = now->car.parts[slot] == value || (now->car.parts[slot] < 2 && value < 2);
    /* A split hood in an older save may have been fitted from either menu. */
    if (slot == N2_PART_HOOD && row && row->key == s->extra_visual[s->active][9]) {
        out->installed = 1;
        return 1;
    }
    /* Carbon and split hoods take the same fitted slot as the ordinary hood (0x566da5).
     * The covered row is already owned, but can still be selected to remove the override. */
    if (slot == N2_PART_HOOD && out->installed && s->extra_visual[s->active][9]) {
        out->installed = 0;
        return row != NULL;
    }
    if (!row) return 0;
    /* 0x514280-0x5142dd price and 0x5153a2 gate, as for the other visual parts. */
    if (row->level > 3) out->open = out->installed;
    else if (row->level) {
        int u = cd_find_ulk(cd, (uint32_t)category);
        out->open = unlock_ok(s, cd, (uint32_t)category, row->level, 0);
        int16_t price = u < 0 ? 0 : (int16_t)cd->ulk[u].l[row->level - 1].b;
        if (price > 0 && !body_paid(s, body_bit(slot, value))) out->price = price;
    }
    return 1;
}
/* Cost of the slots that differ from the installed car, or a CR_PERF_E_* code. */
/* 0x546520 builds these two menus. The three SUV rows have the SUV flag
 * at +0x88a and are the only cars with a 32 or 34 inch outer diameter. */
static const char *const car_rim_brands[] = {
    "5ZIGEN", "AVUS", "BBS", "ENKEI", "GIANELLE", "KONIG", "LEXANI", "LOWENHART",
    "MOMO", "OZ", "NFSU", "RACINGHART", "ROTA", "VOLK", "WORK", "STOCK"
};
static const char *const suv_rim_brands[] = {
    "DONZ", "FOXX", "GIANELLE", "GIOVANNA", "KAIZER", "OZ", "NFSU", "DAVIN", "WELDWHEEL", "STOCK"
};
static int rim_brands(int outer, const char *const **names)
{
    if (outer == 32 || outer == 34) {
        *names = suv_rim_brands;
        return (int)(sizeof suv_rim_brands / sizeof *suv_rim_brands);
    }
    if (outer < 23 || outer > 26) return 0;
    *names = car_rim_brands;
    return (int)(sizeof car_rim_brands / sizeof *car_rim_brands);
}
static int rim_brand_index(int outer, const char *brand)
{
    const char *const *names = NULL;
    int count = rim_brands(outer, &names);
    for (int i = 0; i + 1 < count; ++i)
        if (!strcmp(brand, names[i])) return i;
    return -1;
}

static int rim_stock(const GarageConfig *c)
{
    return !c->rim_id && (!c->rim_brand[0] || (!strcmp(c->rim_brand, "NFSU") && c->rim_style == 1));
}
static int same_rims(const GarageConfig *a, const GarageConfig *b)
{
    return (rim_stock(a) && rim_stock(b)) || (a->rim_id == b->rim_id &&
        a->rim_style == b->rim_style && !strcmp(a->rim_brand, b->rim_brand));
}

/* A saved index on its own is insufficient. Verify the actual model, its
 * dimensions and brand before passing a key to the renderer or checkout. */
static const CdVisualPart *rim_lookup(const CareerData *cd, int outer, unsigned id, CdRimIdentity *rim)
{
    if (!id || id > CD_RIM_COUNT || !cd_rim_for_index(outer, (int)id - 1, rim)) return NULL;
    const CdVisualPart *part = cd_visual_part(cd, rim->key);
    if (!part || part->slot != 28 || !part->model_a[0] || !part->level || part->level > 4 ||
        part->group != cd_hash(rim->brand) || part->inner_radius != rim->inner ||
        part->outer_radius != outer) return NULL;
    return part;
}

const CdVisualPart *cr_rim_part(const CareerData *cd, const char *car, const GarageConfig *c)
{
    if (!c || !c->rim_id || !memchr(c->rim_brand, 0, sizeof c->rim_brand)) return NULL;
    CdRimIdentity rim;
    const CdVisualPart *part = rim_lookup(cd, cd_rim_outer(cd, car), c->rim_id, &rim);
    return part && !strcmp(rim.brand, c->rim_brand) && rim.style == c->rim_style ? part : NULL;
}

int cr_rim_price(const CareerData *cd, const CdVisualPart *part)
{
    if (!cd || !part || part->slot != 28 || !part->level || part->level > 3) return 0;
    int u = cd_find_ulk(cd, part->spinner ? 33 : 13);
    int16_t price = u < 0 ? 0 : (int16_t)cd->ulk[u].l[part->level - 1].b;
    return price > 0 ? price : 0;
}

static int rim_eligible(const CareerState *s, const CareerData *cd, int outer,
                        const CdVisualPart *part, int index, CrVisualOffer *out)
{
    int car = s->active;
    if (s->rim_outer[car] && s->rim_outer[car] != outer) return 0;
    int paid = !!(s->rim_bought[car][index / 8] & (1u << (index % 8)));
    uint32_t spinner = s->extra_visual[car][31];
    *out = (CrVisualOffer){.part = part, .installed = spinner ? part->spinner && spinner == part->key :
                           s->config[car].rim_id == index + 1};
    /* 0x51553d checks the exact row before the stage gate. A grade-four
     * award is never unlocked by a stage alone (0x515360). */
    if (paid || out->installed) out->open = 1;
    else if (part->level && part->level <= 3) {
        out->open = unlock_ok(s, cd, part->spinner ? 33 : 13, part->level, 0);
        out->price = cr_rim_price(cd, part);
    }
    return 1;
}

int cr_rim_offer(const CareerState *s, const CareerData *cd, unsigned id, CrVisualOffer *out)
{
    if (!s || !cd || !out || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return 0;
    *out = (CrVisualOffer){0};
    int outer = cd_rim_outer(cd, s->owned[s->active]);
    if (!id) {
        out->installed = !s->extra_visual[s->active][31] && rim_stock(&s->config[s->active]);
        out->open = 1;
        return 1;
    }
    CdRimIdentity rim;
    const CdVisualPart *part = rim_lookup(cd, outer, id, &rim);
    if (!part || part->spinner || rim_brand_index(outer, rim.brand) < 0) return 0;
    return rim_eligible(s, cd, outer, part, rim.index, out);
}

/* The dedicated Specialties browser uses the same slot-29 ownership map
 * as regular rims. Both the carrier and the rotating model must exist. */
int cr_spinner_offer(const CareerState *s, const CareerData *cd, unsigned id, CrVisualOffer *out)
{
    if (!s || !cd || !out || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return 0;
    *out = (CrVisualOffer){0};
    int outer = cd_rim_outer(cd, s->owned[s->active]);
    CdRimIdentity rim;
    const CdVisualPart *part = rim_lookup(cd, outer, id, &rim);
    if (!part || !part->spinner || strcmp(rim.brand, "SPINNER") || !part->model_a[1] ||
        !part->texture || !part->spinner_texture) return 0;
    return rim_eligible(s, cd, outer, part, rim.index, out);
}

int cr_spinner_catalogue(const CareerState *s, const CareerData *cd, GarageRims *r, CrRimBrands *brands)
{
    if (!s || !cd || !r || !brands || s->active >= s->nowned || s->active >= CR_MAX_OWNED ||
        !cd_rim_outer(cd, s->owned[s->active])) return 0;
    CrVisualOffer offers[CR_VIS_MAX_OFFERS];
    int n = cr_visual_offers(s, cd, CR_VIS_SPECIALTY, 31, offers);
    if (!n || n > GARAGE_MAX_RIMS) return 0;
    *brands = (CrRimBrands){.count = 1, .name = {"SPINNER"}};
    for (int i = 0; i < n; ++i) {
        CdRimIdentity rim;
        if (!cd_rim_identity(offers[i].part, &rim)) return 0;
        r->options[i] = (GarageRimOption){.brand = "SPINNER", .style = rim.style, .rim_id = rim.index+1};
    }
    r->count = n;
    return 1;
}

int cr_rim_catalogue(const CareerState *s, const CareerData *cd, GarageRims *r, CrRimBrands *brands)
{
    if (!s || !cd || !r || !brands || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return 0;
    int outer = cd_rim_outer(cd, s->owned[s->active]);
    const char *const *names = NULL;
    int n = rim_brands(outer, &names);
    if (!n || n > CR_RIM_BRANDS) return 0;
    /* The data reader sorts by key. Restore the authored order within each
     * brand (0x55f3ad), including separate sizes with the same display name. */
    struct Entry { uint16_t order, id; uint8_t brand, style; } rows[GARAGE_MAX_RIMS];
    int count = 0;
    for (int j = 0; j < cd->nvisual_part; ++j) {
        const CdVisualPart *part = &cd->visual_part[j];
        CdRimIdentity rim;
        if (part->slot != 28 || part->spinner || part->outer_radius != outer || !part->model_a[0] ||
            !cd_rim_identity(part, &rim)) continue;
        int b = rim_brand_index(outer, rim.brand);
        CrVisualOffer offer;
        if (b < 0 || !rim_eligible(s, cd, outer, part, rim.index, &offer) || !offer.open) continue;
        if (cd_visual_part(cd, part->key) != part || count >= GARAGE_MAX_RIMS - 1) return 0;
        int at = count++;
        while (at && (rows[at - 1].brand > b ||
                      (rows[at - 1].brand == b && rows[at - 1].order > part->order))) {
            rows[at] = rows[at - 1];
            --at;
        }
        rows[at] = (struct Entry){part->order, (uint16_t)(rim.index + 1), (uint8_t)b, (uint8_t)rim.style};
    }
    brands->count = n;
    int pos = 0;
    for (int b = 0; b < n; ++b) {
        brands->name[b] = names[b];
        brands->start[b] = pos;
        while (pos < count && rows[pos].brand == b) {
            GarageRimOption *p = &r->options[pos];
            *p = (GarageRimOption){.style = rows[pos].style, .rim_id = rows[pos].id};
            snprintf(p->brand, sizeof p->brand, "%s", names[b]);
            ++pos;
        }
    }
    /* Stock keeps the existing host sentinel. The real NFSU style 1 wheels
     * always have a nonzero id, including when their name matches the sentinel. */
    r->options[pos] = (GarageRimOption){.brand = "NFSU", .style = 1};
    r->count = pos + 1;
    return 1;
}

static int config_valid(const GarageConfig *c);
int cr_body_cost(const CareerState *s, const CareerData *cd, const GarageConfig *c)
{
    const GarageConfig *old = cr_car_config(s);
    if (!old || !cd || !config_valid(c)) return CR_PERF_E_ARG;
    int cost = 0;
    CrVisualOffer offer;
    for (int i = 0; i < N2_PART_COUNT; i++) {
        /* Changing a kit or a legacy hood style can replace a part with no explicit override. */
        int value = body_config_value(s, cd, c, i);
        if (value == cr_body_model_value(s, cd, i) || !cr_body_offer(s, cd, i, value, NULL, &offer)) continue;
        /* Leave a split hood fitted in an older save alone. Only Specialty can install one. */
        if (i == N2_PART_HOOD && offer.part->variant == 5) return CR_PERF_E_LOCKED;
        if (offer.installed) continue;
        if (!offer.open) return CR_PERF_E_LOCKED;
        cost += offer.price;
    }
    if (!same_rims(old, c)) {
        const char *car = s->owned[s->active];
        if (c->rim_id) {
            const CdVisualPart *p = cr_rim_part(cd, car, c);
            if (!p || !(p->spinner ? cr_spinner_offer(s, cd, c->rim_id, &offer) :
                                    cr_rim_offer(s, cd, c->rim_id, &offer))) return CR_PERF_E_ARG;
            if (!offer.open) return CR_PERF_E_LOCKED;
            cost += offer.price;
        } else if (!rim_stock(c)) {
            /* With the car data available, a new purchase must specify a size.
             * An unchanged legacy fit is still valid for unrelated work. */
            if (cd_rim_outer(cd, car)) return CR_PERF_E_ARG;
            if (cr_body_offer(s, cd, GARAGE_RIM, c->rim_style, c->rim_brand, &offer) && !offer.installed) {
                if (!offer.open) return CR_PERF_E_LOCKED;
                cost += offer.price;
            }
        }
    }
    return cost > s->bank ? CR_PERF_E_FUNDS : cost;
}
const GarageConfig *cr_car_config(const CareerState *s)
{
    return s && s->active < s->nowned && s->active < CR_MAX_OWNED ? &s->config[s->active] : NULL;
}
static int config_valid(const GarageConfig *c)
{
    if (!c || c->car.body_kit < 0 || c->car.body_kit > 99 ||
        c->car.hood_style < 0 || c->car.hood_style > 999 ||
        c->car.spoiler_style < 0 || c->car.spoiler_style > 999 ||
        c->car.wheel_style_id < 0 || c->car.wheel_style_id > 999 ||
        !memchr(c->rim_brand, 0, sizeof c->rim_brand) || c->rim_style < 0 || c->rim_style > 999) return 0;
    if ((!c->rim_brand[0] && (c->rim_style || c->rim_id)) || c->rim_id > CD_RIM_COUNT) return 0;
    for (const char *p = c->rim_brand; *p; p++)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_')) return 0;
    for (int i = 0; i < N2_PART_COUNT; i++) if (c->car.parts[i] < 0 || c->car.parts[i] > 5999) return 0;
    return 1;
}
static void clear_hood_decals(CareerState *s);
int cr_shop_install(CareerState *s, const CareerData *cd, int shop, const GarageConfig *c)
{
    return cr_shop_install_part(s, cd, shop, c, -1);
}
int cr_shop_install_part(CareerState *s, const CareerData *cd, int shop, const GarageConfig *c, int slot)
{
    const GarageConfig *old = cr_car_config(s);
    if (!old || !config_valid(c) || !cr_shop_open(s, cd, shop)) return ST_E_ARG;
    int type = cd->shop[shop].type;
    int rims_changed = !same_rims(old, c);
    const CdVisualPart *wheel = (rims_changed || slot == GARAGE_RIM) && c->rim_id ?
                                cr_rim_part(cd, s->owned[s->active], c) : NULL;
    int spinner = wheel && wheel->spinner;
    if (spinner && (type != CD_SHOP_SPECIALTY || slot != GARAGE_RIM)) return ST_E_ARG;
    if (slot >= 0 && !spinner && !cr_shop_slot(type, slot)) return ST_E_ARG;
    if (!cr_shop_slot(type, GARAGE_KIT) && old->car.body_kit != c->car.body_kit) return ST_E_ARG;
    if (!cr_shop_slot(type, N2_PART_HOOD) && old->car.hood_style != c->car.hood_style) return ST_E_ARG;
    if (!cr_shop_slot(type, N2_PART_SPOILER) && old->car.spoiler_style != c->car.spoiler_style) return ST_E_ARG;
    if (!cr_shop_slot(type, GARAGE_RIM) &&
        (old->car.wheel_style_id != c->car.wheel_style_id || (rims_changed && !spinner)))
        return ST_E_ARG;
    if (rims_changed && slot >= 0 && slot != GARAGE_RIM) return ST_E_ARG;
    for (int i = 0; i < N2_PART_COUNT; i++)
        if ((spinner || !cr_shop_slot(type, i)) && old->car.parts[i] != c->car.parts[i]) return ST_E_ARG;
    int cost = cr_body_cost(s, cd, c);
    if (cost < 0) return ST_E_ARG;
    s->bank -= cost;
    /* Both shops write the same axle pair (0x55c25e). Keep paint and history. */
    if (rims_changed || slot == GARAGE_RIM) s->extra_visual[s->active][31] = spinner ? wheel->key : 0;
    if (rims_changed && c->rim_id) {
        int index = c->rim_id - 1;
        s->rim_outer[s->active] = (uint8_t)cd_rim_outer(cd, s->owned[s->active]);
        s->rim_bought[s->active][index / 8] |= (uint8_t)(1u << (index % 8));
    }
    /* On the first change in an old save we still know the parts it came in wearing. */
    for (int i = 0; i < N2_PART_COUNT; i++) {
        int before = cr_body_model_value(s, cd, i), after = body_config_value(s, cd, c, i);
        if (before == after) continue;
        remember_model(s, cd, i, before);
        remember_model(s, cd, i, after);
    }
    if (old->car.parts[N2_PART_HOOD] != c->car.parts[N2_PART_HOOD] ||
        old->car.hood_style != c->car.hood_style ||
        (slot == N2_PART_HOOD && s->extra_visual[s->active][9])) {
        remember_body(s, hood_bit(s, cd_extra_visual_part(cd, 9, s->extra_visual[s->active][9])));
        s->extra_visual[s->active][9] = 0;
        clear_hood_decals(s);
    }
    if (old->car.parts[N2_PART_SPOILER] != c->car.parts[N2_PART_SPOILER] ||
        old->car.spoiler_style != c->car.spoiler_style) s->extra_visual[s->active][12] = 0;
    if (old->car.parts[N2_PART_SCOOP] != c->car.parts[N2_PART_SCOOP])
        s->extra_visual[s->active][7] = 0;
    if (old->car.parts[N2_PART_AUDIO] != c->car.parts[N2_PART_AUDIO]) {
        s->extra_visual[s->active][34] = 0;
        memset(&s->extra_visual[s->active][35], 0, 12 * sizeof(uint32_t));
    }
    s->config[s->active] = *c;
    cr_covers_sync(s, cd);
    return ST_OK;
}

/* ---- car lot ---- */
int32_t cr_rule_car_price(const CareerData *cd, const char *car)
{
    if (!cd || !car || !car[0]) return 0;
    uint32_t hash = name_hash(car);
    for (int i = 0; i < cd->nstock_paint; i++)
        if (cd->stock_paint[i].car == hash) {
            int32_t price = cd->stock_paint[i].price;
            return price > 0 && price < 10000000 ? price : 0;
        }
    return 0;
}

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
    if (!car_region_allows(cd->car_region, car)) return 0;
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
        out[k].price = s->nowned ? cr_rule_car_price(cd, inst[i]) : 0;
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
    if (cr_owns(s, car)) return CR_LOT_E_SAME;
    /* [inferred] Five garage slots: CR_MAX_OWNED is the career save's retail-facing bound. */
    if (s->nowned >= CR_MAX_OWNED) return CR_LOT_E_FULL;
    price = s->nowned ? cr_rule_car_price(cd, car) : 0;
    if (price > 0 && s->bank < price) return CR_LOT_E_FUNDS;
    s->bank -= price;
    int new_slot = s->nowned++;
    set_name(s->owned[new_slot], car);
    s->active = (uint8_t)new_slot;
    memset(&s->config[new_slot], 0, sizeof s->config[new_slot]);
    memset(s->perf[new_slot], 0, sizeof s->perf[new_slot]);
    memset(s->perf_bought[new_slot], 0, sizeof s->perf_bought[new_slot]);
    memset(s->body_bought[new_slot], 0, sizeof s->body_bought[new_slot]);
    s->rim_outer[new_slot] = 0;
    memset(s->rim_bought[new_slot], 0, sizeof s->rim_bought[new_slot]);
    memset(s->paint[new_slot], 0, sizeof s->paint[new_slot]);
    memset(s->vinyl[new_slot], 0, sizeof s->vinyl[new_slot]);
    memset(s->extra_visual[new_slot], 0, sizeof s->extra_visual[new_slot]);
    memset(s->decal_layout[new_slot], 0, sizeof s->decal_layout[new_slot]);
    memset(s->decal_colour[new_slot], 0, sizeof s->decal_colour[new_slot]);
    s->unique_perf[new_slot] = 0;
    memset(s->tuning[new_slot], 100, sizeof s->tuning[new_slot]);
    set_name(s->car, car);
    if (s->region >= 2) s->region = (uint8_t)col;
    memset(&o, 0, sizeof o);
    o.stage_before = o.stage_after = s->stage;
    ob = cr_objective(s, cd);
    if (ob >= 0) {   /* a story event resolved by a car lot (Stage 0: DDAY_EVENT_A) */
        int sh = find_shop(cd, cd->race[ob].shop_hash);
        if (sh >= 0 && cd->shop[sh].type == CD_SHOP_CAR_LOT) cr_objective_done(s, cd, sh, &o);
    }
    cr_covers_sync(s, cd);
    cr_refresh(s, cd);
    o.stage_after = s->stage;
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
/* Career race setup dispatch, 0x5323eb-0x532414. */
unsigned cr_race_tuning_slot(unsigned type)
{
    static const unsigned slot[] = {0, 0, 3, 0, 1, 2};
    return type < sizeof slot / sizeof slot[0] ? slot[type] : 0;
}

/* ---- performance shop ---- */
int cr_perf_unlock_id(int cat)
{
    static const int id[CD_PERF_CATS] = { 6, 5, 4, 1, 9, 3, 8, 2, 7, 10 };   /* [inferred] docs/parity/PERF-PAINT.md */
    return cat >= 0 && cat < CD_PERF_CATS ? id[cat] : -1;
}

static int unlock_ok(const CareerState *s, const CareerData *cd, uint32_t id, int lvl, int pass_stage)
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
        int cat = l->type == CD_ULK_WINS ? CD_CAT_WORLD :
                  l->type == CD_ULK_SPONSOR_WINS ? CD_CAT_SPONSOR : CD_CAT_URL;
        if (pass_stage && s->stage > stage) return 1;
        return s->stage >= stage && count_wins(s, cd, stage, cat) >= count; }
    default: return 0;
    }
}

int cr_unlock_ok(const CareerState *s, const CareerData *cd, uint32_t id, int lvl)
{
    return unlock_ok(s, cd, id, lvl, 1);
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

int cr_perf_bought(const CareerState *s, int comp)
{
    if (comp < 0 || comp >= CD_PERF_COMPS || s->nowned == 0 || s->active >= s->nowned) return 0;
    return cr_perf_owned(s, comp) || ((s->perf_bought[s->active][comp >> 5] >> (comp & 31)) & 1u);
}

static int perf_level(const CareerData *cd, int comp)
{
    for (int c = 0; c < CD_PERF_CATS; c++) for (int l = 1; l <= CD_PERF_LEVELS; l++)
        if (pkg_has(&cd->perf_pkg[c][l - 1], comp)) return l;
    return 0;
}

int cr_perf_worse(const CareerState *s, const CareerData *cd, int comp)
{
    if (comp < 0 || comp >= CD_PERF_COMPS) return 0;
    for (int j = 0; j < 5; j++) {
        int e = cd->perf_comp[comp].excl[j];
        if (e >= 0 && e != comp && cr_perf_owned(s, e)) return perf_level(cd, comp) < perf_level(cd, e);
    }
    return 0;
}

static int perf_megalow(const CareerData *cd, int shop)
{
    return shop >= 0 && shop < cd->nshop && cd->shop[shop].hash == 0x7fc8d0d0u;   /* CC_MEGALOW */
}
int cr_perf_shop_levels(const CareerData *cd, int shop) { return perf_megalow(cd, shop) ? 2 : CD_PERF_LEVELS; }
int cr_perf_shop_discount(const CareerData *cd, int shop) { return perf_megalow(cd, shop) ? 20 : 10; }

int32_t cr_perf_price(const CareerState *s, const CareerData *cd, int shop, int cat, int lvl, int comp)
{
    const CdPerfPkg *p;
    int64_t sum = 0;
    int wanted = 0;
    if (cat < 0 || cat >= CD_PERF_CATS || lvl < 1 || lvl > CD_PERF_LEVELS) return -1;
    p = &cd->perf_pkg[cat][lvl - 1];
    if (comp >= 0) return !pkg_has(p, comp) ? -1 : cr_perf_bought(s, comp) ? 0 : cd->perf_comp[comp].price;
    for (int i = 0; i < p->n; i++) if (!cr_perf_bought(s, p->comp[i])) { sum += cd->perf_comp[p->comp[i]].price; wanted++; }
    /* 0x5415e0: no discount on a single missing part; the price is rounded down. */
    return (int32_t)(wanted > 1 ? sum * (100 - cr_perf_shop_discount(cd, shop)) / 100 : sum);
}

static int pkg_all_owned(const CareerState *s, const CdPerfPkg *p)
{
    for (int i = 0; i < p->n; i++) if (!cr_perf_owned(s, p->comp[i])) return 0;
    return 1;
}
static int pkg_all_bought(const CareerState *s, const CdPerfPkg *p)
{
    for (int i = 0; i < p->n; i++) if (!cr_perf_bought(s, p->comp[i])) return 0;
    return 1;
}

static void perf_install(uint32_t m[3], const CareerData *cd, int comp)
{
    for (int j = 0; j < 5; j++) {
        int e = cd->perf_comp[comp].excl[j];
        if (e >= 0) m[e >> 5] &= ~(1u << (e & 31));
    }
    m[comp >> 5] |= 1u << (comp & 31);
}

static void perf_install_package(uint32_t m[3], const CareerData *cd, const CdPerfPkg *p)
{
    for (int i = 0; i < p->n; i++) perf_install(m, cd, p->comp[i]);
}

static void perf_effective_install(const CareerData *cd, uint32_t mask[3], int index);

void cr_perf_preview_package(const CareerState *s, const CareerData *cd, int cat, int lvl, uint32_t out[3])
{
    memcpy(out, s->perf[s->active], sizeof s->perf[s->active]);
    const CdPerfPkg *p = &cd->perf_pkg[cat][lvl - 1];
    if (!pkg_all_owned(s, p)) perf_install_package(out, cd, p);
}

void cr_perf_preview_effective_package(const CareerState *s, const CareerData *cd, int cat, int lvl, uint32_t out[3])
{
    if (!out) return;
    cr_perf_effective_mask(s, cd, out);
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED ||
        cat < 0 || cat >= CD_PERF_CATS || lvl < 1 || lvl > CD_PERF_LEVELS) return;
    const CdPerfPkg *p = &cd->perf_pkg[cat][lvl - 1];
    for (int i = 0; i < p->n && i < 4; ++i) perf_effective_install(cd, out, p->comp[i]);
}

void cr_perf_preview_effective_part(const CareerState *s, const CareerData *cd, int comp, uint32_t out[3])
{
    if (!out) return;
    cr_perf_effective_mask(s, cd, out);
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED || comp < 0 || comp >= CD_PERF_COMPS) return;
    perf_effective_install(cd, out, comp);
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
    if (lvl > cr_perf_shop_levels(cd, shop)) return CR_PERF_E_LOCKED;
    if (!cr_perf_level_open(s, cd, cat, lvl) && !(comp >= 0 ? cr_perf_bought(s, comp) : pkg_all_bought(s, p))) return CR_PERF_E_LOCKED;
    if (comp >= 0 ? cr_perf_owned(s, comp) : pkg_all_owned(s, p)) return CR_PERF_E_OWNED;
    price = cr_perf_price(s, cd, shop, cat, lvl, comp);
    if (price < 0) return CR_PERF_E_ARG;
    if (s->bank < price) return CR_PERF_E_FUNDS;
    s->bank -= price;
    uint32_t *bought = s->perf_bought[s->active];
    for (int j = 0; j < 3; j++) bought[j] |= s->perf[s->active][j];   /* parts of saves from before the record */
    if (comp >= 0) perf_install(s->perf[s->active], cd, comp);
    else perf_install_package(s->perf[s->active], cd, p);
    if (comp >= 0) bought[comp >> 5] |= 1u << (comp & 31);
    else for (int i = 0; i < p->n; i++) bought[p->comp[i] >> 5] |= 1u << (p->comp[i] & 31);
    cr_covers_sync(s, cd);
    if (charged) *charged = price;
    return CR_PERF_OK;
}

void cr_perf_fraction(const CareerState *s, const CareerData *cd, float u[CD_PERF_CATS][4])
{
    const uint32_t *mask = s && s->active < s->nowned && s->active < CR_MAX_OWNED ? s->perf[s->active] : NULL;
    cr_perf_mask_fraction(cd, mask, u);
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
    case CD_PAINT_GLOSS: return 37;   /* 0x501f1f-0x50201b */
    case CD_PAINT_METAL: return 38;
    case CD_PAINT_PEARL: return 39;
    case CD_PAINT_HOSE: return 40;
    case CD_PAINT_VINYL: return 76;   /* [inferred] the original's vinyl colour slots have no category */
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
    cr_covers_sync(s, cd);
    if (charged) *charged = price;
    return CR_PERF_OK;
}

/* ---- vinyl shop (graphics): docs/parity/VINYLS.md ----
 * Designs have no global id table (the list lives per car, inside CARS/<CAR>/VINYLS.BIN, and the texture keys do
 * not overlap between cars), so career state stores cd_hash of the upper-cased design token. */
uint32_t cr_vinyl_hash(const char *token) { return cd_hash(token); }

const CrVinyl *cr_vinyl_layer(const CareerState *s, int layer)
{
    if (!s || layer < 0 || layer >= CR_VINYL_LAYERS || s->nowned == 0 || s->active >= s->nowned) return NULL;
    return &s->vinyl[s->active][layer];
}

/* Price, unlock and points category of a vinyl group (0x501d8e-0x501e88). */
static const uint8_t vinyl_category[CR_VINYL_GROUPS] = {
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 56, 57, 58, 59,
    65, 66, 67, 60, 61, 64, 62, 55, 63, 68
};
static const CdVisualPart *visual_vinyl(const CareerData *cd, uint32_t key, const char *car);

const CdVisualPart *cr_vinyl_part(const CareerData *cd, const char *design, const char *car)
{
    const CdVisualPart *part = cd && design && design[0] ? visual_vinyl(cd, cr_vinyl_hash(design), car ? car : "") : NULL;
    return part && part->variant < CR_VINYL_GROUPS ? part : NULL;
}

/* 0x529d60: level 4 and the group of category 61 open only with a reward. */
int cr_vinyl_open(const CareerState *s, const CareerData *cd, const char *design, const char *car)
{
    const CdVisualPart *part = s ? cr_vinyl_part(cd, design, car) : NULL;
    if (!part || part->level < 1 || part->level > 3 || vinyl_category[part->variant] == 61) return 0;
    return unlock_ok(s, cd, vinyl_category[part->variant], part->level, 0);
}

int cr_vinyl_full_layer(const CareerState *s, const CareerData *cd)
{
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return -1;
    for (int i = 0; i < CR_VINYL_LAYERS; i++) {
        uint32_t key = s->vinyl[s->active][i].design;
        const CdVisualPart *part = key ? visual_vinyl(cd, key, s->owned[s->active]) : NULL;
        if (part && part->full) return i;
    }
    return -1;
}

int cr_vinyl_shop_open(const CareerState *s, const CareerData *cd, int shop)
{
    if (!s || !cd || shop < 0 || shop >= cd->nshop) return 0;
    return cd->shop[shop].type == CD_SHOP_PAINT && cr_shop_open(s, cd, shop);
}

/* 0x514280. Replacing a design charges the new one; recolouring [inferred] or removing is free. */
int32_t cr_vinyl_price(const CareerState *s, const CareerData *cd, const char *design, const char *car)
{
    if (!cr_vinyl_open(s, cd, design, car)) return -1;
    const CdVisualPart *part = cr_vinyl_part(cd, design, car);
    int u = cd_find_ulk(cd, vinyl_category[part->variant]);
    uint16_t b = u < 0 ? 0xFFFFu : cd->ulk[u].l[part->level - 1].b;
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
    int full = 0, worn_full = cr_vinyl_full_layer(s, cd);
    if (design && design[0]) {
        const CdVisualPart *part = cr_vinyl_part(cd, design, car);
        int idx;
        if (!part) return CR_PERF_E_ARG;
        full = part->full;
        int colors = part->colours;   /* a design with its own palette has none */
        for (int c = 0; c < CR_VINYL_COLORS; c++) {
            if (!colour[c]) continue;
            if (c >= colors) return CR_PERF_E_ARG;
            idx = cd_find_paint(cd, colour[c]);
            if (idx < 0 || cd->paint[idx].group != CD_PAINT_VINYL || !cr_paint_open(s, cd, idx))
                return CR_PERF_E_ARG;
            next.colour[c] = colour[c];
        }
        if (!cr_vinyl_open(s, cd, design, car)) return CR_PERF_E_LOCKED;
        if (cr_vinyl_refusal(s, cd, design, car)) return CR_PERF_E_ARG;
        next.design = cr_vinyl_hash(design);
    } else if (colour[0] || colour[1] || colour[2]) return CR_PERF_E_ARG;
    if (worn_full >= 0 && (!next.design || next.design == s->vinyl[s->active][worn_full].design)) layer = worn_full;
    if (!memcmp(&next, &s->vinyl[s->active][layer], sizeof next)) return CR_PERF_E_OWNED;
    price = next.design ? cr_vinyl_price(s, cd, design, car) : 0;
    if (next.design && s->vinyl[s->active][layer].design == next.design) price = 0;   /* recolour is free */
    if (price < 0) return CR_PERF_E_ARG;
    if (s->bank < price) return CR_PERF_E_FUNDS;
    s->bank -= price;
    if (full) memset(s->vinyl[s->active], 0, sizeof s->vinyl[s->active]);   /* it needs all four layers */
    else if (worn_full >= 0) memset(&s->vinyl[s->active][worn_full], 0, sizeof next);
    s->vinyl[s->active][layer] = next;
    cr_covers_sync(s, cd);
    if (charged) *charged = price;
    return CR_PERF_OK;
}

static uint8_t *tlv(uint8_t *p, unsigned tag, uint32_t len) { p16(p, tag); p16(p + 2, 0); p32(p + 4, len); return p + 8; }

/* Wheel ownership belongs to the exact size on one car. An older writer can
 * keep this extension verbatim while changing the brand/style in tag 6. */
static int rim_history_valid(const CareerState *s, int car, CdRimIdentity *fitted)
{
    const GarageConfig *c = &s->config[car];
    const uint8_t *paid = s->rim_bought[car];
    int outer = s->rim_outer[car];
    int any = 0;
    *fitted = (CdRimIdentity){0};
    for (int i = 0; i < CR_RIM_BOUGHT_BYTES; ++i) any |= paid[i];
    if (!outer) return !any && !c->rim_id;
    if (!any || !((outer >= 23 && outer <= 26) || outer == 32 || outer == 34)) return 0;
    if (outer == 34) {
        /* Only the first position of a size group exists for a 26-inch wheel. */
        for (int i = 0; i < CD_RIM_COUNT; ++i)
            if (i % 3 && (paid[i / 8] & (1u << (i % 8)))) return 0;
    }
    if (c->rim_id) {
        int index = c->rim_id - 1;
        if (!cd_rim_for_index(outer, index, fitted) || !(paid[index / 8] & (1u << (index % 8)))) return 0;
    }
    return 1;
}

size_t cr_serialize(const CareerState *s, uint8_t *out, size_t cap)
{
    uint8_t a[8], b[CR_B_MAX], *p = b;
    size_t carlen, n;
    int i;
    if (s->nrec < 0 || s->nrec > CD_MAX_RACES || s->nextra > sizeof s->extra || s->nowned > CR_MAX_OWNED) return 0;
    int have_decals = 0, old_tag19 = 0;
    for (i = 0; i < s->nowned; i++) {
        for (int j = 0; j < CR_DECAL_ZONES; j++) have_decals |= s->decal_layout[i][j] != 0;
        for (int j = 0; j < CR_DECAL_SLOTS; j++) have_decals |= s->decal_colour[i][j] != 0;
    }
    for (size_t pos = 0; pos < s->nextra;) {
        if (s->nextra - pos < 8) return 0;
        uint32_t len = g32(s->extra + pos + 4);
        if (len > s->nextra - pos - 8) return 0;
        if (g16(s->extra + pos) == 19) old_tag19 = 1;
        if (g16(s->extra + pos) == CR_TLV_BODY_BOUGHT || g16(s->extra + pos) == CR_TLV_RIM_BOUGHT) return 0;
        pos += 8u + len;
    }
    if (old_tag19 && have_decals) return 0;
    p32(a, CR_MAGIC); p32(a + 4, old_tag19 ? 12 : CR_SCHEMA);
    p = tlv(p, 1, 24);
    p[0] = s->started; p[1] = s->stage; p[2] = s->intro_done; p[3] = s->outrun_result_seen;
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
        /* Older readers recognize only two NFSU styles. Give them the same
         * fallback they would save, keeping the real size in the extension. */
        int alias = c->rim_id && !strcmp(c->rim_brand, "NFSU") && c->rim_style > 2;
        p32(p + 84, alias ? 1 : c->rim_style);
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
        if (!s->sms[i].hash || s->sms[i].read > 1 || s->sms[i].deleted > 1 ||
            (s->sms[i].deleted && !s->sms[i].read)) return 0;
        for (int j = 0; j < i; j++) if (s->sms[j].hash == s->sms[i].hash) return 0;
        p32(p, s->sms[i].hash); p[4] = s->sms[i].read; p[5] = s->sms[i].deleted; p[6] = p[7] = 0;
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
    p = tlv(p, 11, 16);
    p32(p, s->mag_mask); p32(p + 4, s->dvd_mask); p32(p + 8, s->stars); p32(p + 12, 0);
    p += 16;
    int have_visual = 0;
    for (i = 0; i < s->nowned && !have_visual; i++)
        for (unsigned slot = 0; slot < CD_VISUAL_SLOTS; slot++)
            if (s->extra_visual[i][slot]) { have_visual = 1; break; }
    if (have_visual) {
        p = tlv(p, 12, 4u * CD_VISUAL_SLOTS * s->nowned);
        for (i = 0; i < s->nowned; i++)
            for (unsigned slot = 0; slot < CD_VISUAL_SLOTS; slot++, p += 4) {
                uint32_t key = s->extra_visual[i][slot];
                if (key && !cd_extra_visual_category(slot, NULL)) return 0;
                p32(p, key);
            }
    }
    for (i = 0; i < CD_MAX_STAGES; i++)
        if (s->outrun_wins[i]) {
            p = tlv(p, 13, CD_MAX_STAGES);
            memcpy(p, s->outrun_wins, CD_MAX_STAGES);
            p += CD_MAX_STAGES;
            break;
        }
    int have_unique = 0;
    for (i = 0; i < CD_UNIQUE_OPPORTUNITIES; i++) have_unique |= s->unique_done[i] != 0;
    for (i = 0; i < s->nowned; i++) have_unique |= s->unique_perf[i] != 0;
    if (have_unique) {
        p = tlv(p, 14, 4u * CD_UNIQUE_OPPORTUNITIES + 2u * CR_MAX_OWNED);
        for (i = 0; i < CD_UNIQUE_OPPORTUNITIES; i++, p += 4) p32(p, s->unique_done[i]);
        for (i = 0; i < CR_MAX_OWNED; i++, p += 2) p16(p, s->unique_perf[i]);
    }
    int have_tuning = 0;
    for (i = 0; i < s->nowned; i++)
        for (int j = 0; j < 205; j++) {
            uint8_t value = ((const uint8_t *)s->tuning[i])[j];
            if (value > 200) return 0;
            have_tuning |= value != 100;
        }
    if (have_tuning) {
        p = tlv(p, 15, 205u * s->nowned);
        for (i = 0; i < s->nowned; i++) { memcpy(p, s->tuning[i], 205); p += 205; }
    }
    int have_rep = 0;
    for (i = 0; i < CD_MAX_STAGES; i++) have_rep |= s->stage_wins[i] != 0;
    if (have_rep) {
        p = tlv(p, 16, 6u * CD_MAX_STAGES);
        for (i = 0; i < CD_MAX_STAGES; i++, p += 6) { p32(p, s->stage_rep[i]); p16(p + 4, s->stage_wins[i]); }
    }
    if (s->races_ready) {
        if (s->nactive > CR_ACTIVE_MAX) return 0;
        p = tlv(p, 17, 8u + 4u * s->nactive);
        p32(p, s->race_seed); p32(p + 4, s->nactive); p += 8;
        for (i = 0; i < s->nactive; i++, p += 4) {
            if (!s->active_race[i]) return 0;
            for (int j = 0; j < i; j++) if (s->active_race[i] == s->active_race[j]) return 0;
            p32(p, s->active_race[i]);
        }
    }
    if (s->shops_ready) {
        if (s->nshop_seen > CD_MAX_SHOPS) return 0;
        p = tlv(p, 18, 4u * s->nshop_seen);
        for (i = 0; i < s->nshop_seen; i++, p += 4) p32(p, s->shop_seen[i]);
    }
    if (have_decals) {
        p = tlv(p, 19, 4u * (CR_DECAL_ZONES + CR_DECAL_SLOTS) * s->nowned);
        for (i = 0; i < s->nowned; i++) {
            for (int j = 0; j < CR_DECAL_ZONES; j++, p += 4) p32(p, s->decal_layout[i][j]);
            for (int j = 0; j < CR_DECAL_SLOTS; j++, p += 4) p32(p, s->decal_colour[i][j]);
        }
    }
    int have_bought = 0;   /* only written when a paid part is not on its car */
    for (i = 0; i < s->nowned; i++) for (int j = 0; j < 3; j++) have_bought |= (s->perf_bought[i][j] & ~s->perf[i][j]) != 0;
    if (have_bought) {
        p = tlv(p, 20, 12u * s->nowned);
        for (i = 0; i < s->nowned; i++) for (int j = 0; j < 3; j++, p += 4) p32(p, s->perf_bought[i][j]);
    }
    /* The garage only appends cars. Omit trailing empty rows to keep older readers' opaque
     * storage free. Record even the currently fitted purchase, which an older build can replace. */
    unsigned rows = s->nowned;
    const uint8_t empty[CR_BODY_BOUGHT_BYTES] = {0};
    while (rows && !memcmp(s->body_bought[rows - 1], empty, sizeof empty)) --rows;
    if (rows) {
        unsigned bytes = rows * CR_BODY_BOUGHT_BYTES;
        p = tlv(p, CR_TLV_BODY_BOUGHT, 4u + bytes);
        p[0] = 1; p[1] = (uint8_t)rows; p[2] = p[3] = 0;
        memcpy(p + 4, s->body_bought, bytes);
        p += 4u + bytes;
    }
    if (s->outrun_result_seen > 1) return 0;
    unsigned rim_rows = 0;
    for (i = 0; i < s->nowned; ++i) {
        CdRimIdentity fit;
        const GarageConfig *c = &s->config[i];
        if (!rim_history_valid(s, i, &fit) ||
            (c->rim_id && (strcmp(c->rim_brand, fit.brand) || c->rim_style != fit.style))) return 0;
        if (s->rim_outer[i]) rim_rows = (unsigned)i + 1;
    }
    if (rim_rows) {
        p = tlv(p, CR_TLV_RIM_BOUGHT, 4u + rim_rows * CR_RIM_ROW);
        p[0] = 1; p[1] = (uint8_t)rim_rows; p[2] = p[3] = 0;
        p += 4;
        for (unsigned j = 0; j < rim_rows; ++j, p += CR_RIM_ROW) {
            p[0] = s->rim_outer[j]; p[1] = 0;
            p16(p + 2, s->config[j].rim_id);
            memcpy(p + 4, s->rim_bought[j], CR_RIM_BOUGHT_BYTES);
        }
    }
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
    int have_rep = 0;
    int have_unique = 0;
    uint32_t schema;
    size_t pos = 0;
    int have_sponsor = 0, have_sms = 0, have_owned = 0, config_count = -1, perf_count = -1, vinyl_count = -1;
    int visual_count = -1, have_outrun = 0, tuning_count = -1, decal_count = -1, bought_count = -1;
    int body_rows = 0, rim_rows = 0;
    int rc = st_container_parse(buf, len, &v);
    if (rc != ST_OK) return ST_E_CORRUPT;
    if (v.size_a < 8 || g32(v.a) != CR_MAGIC) return ST_E_CORRUPT;
    schema = g32(v.a + 4);
    if (schema == 0) return ST_E_CORRUPT;
    if (schema > CR_SCHEMA) return ST_E_INCOMPATIBLE;
    memset(&t, 0, sizeof t);
    memset(t.tuning, 100, sizeof t.tuning);
    while (pos < v.size_b) {
        unsigned tag; uint32_t l; const uint8_t *d;
        if (v.size_b - pos < 8) return ST_E_CORRUPT;
        tag = g16(v.b + pos); l = g32(v.b + pos + 4);
        if (l > v.size_b - pos - 8) return ST_E_CORRUPT;
        d = v.b + pos + 8;
        switch (tag) {
        case 1:
            if (l < 24 || (schema >= 12 && d[3] > 1)) return ST_E_CORRUPT;
            t.outrun_result_seen = schema >= 12 ? d[3] : 0;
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
                ++have_owned;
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
                /* Preserve the legacy normalization of out-of-range NFSU styles.
                 * Resolve ordinary style numbers after both tags have loaded. */
                if (!strncmp(c->rim_brand, "NFSU", sizeof c->rim_brand) && c->rim_style > 999) c->rim_style = 999;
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
                if (q[4] > 1 || q[5] > (schema >= 12 ? 1 : 0) || (q[5] && !q[4]) || q[6] || q[7] ||
                    !cr_sms_receive(&t, g32(q), q[4])) return ST_E_CORRUPT;
                t.sms[t.nsms - 1].deleted = q[5];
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
            if (schema >= 8) {
                t.mag_mask = g32(d) & ((1u << CR_MAG_COVERS) - 1u);
                t.dvd_mask = g32(d + 4) & ((1u << CR_DVD_COVERS) - 1u);
                t.stars = g32(d + 8);
            }
            break;
        case 12:
            if (schema < 9 || visual_count >= 0 || !l ||
                l % (4u * CD_VISUAL_SLOTS) || l / (4u * CD_VISUAL_SLOTS) > CR_MAX_OWNED)
                return ST_E_CORRUPT;
            visual_count = (int)(l / (4u * CD_VISUAL_SLOTS));
            for (int i = 0; i < visual_count; i++)
                for (unsigned slot = 0; slot < CD_VISUAL_SLOTS; slot++, d += 4) {
                    uint32_t key = g32(d);
                    if (key && !cd_extra_visual_category(slot, NULL)) return ST_E_CORRUPT;
                    t.extra_visual[i][slot] = key;
                }
            break;
        case 13:
            if (l != CD_MAX_STAGES || have_outrun) return ST_E_CORRUPT;
            memcpy(t.outrun_wins, d, CD_MAX_STAGES);
            have_outrun = 1;
            break;
        case 14:
            if (schema < 10 || have_unique || l != 4u * CD_UNIQUE_OPPORTUNITIES + 2u * CR_MAX_OWNED)
                return ST_E_CORRUPT;
            have_unique = 1;
            for (int i = 0; i < CD_UNIQUE_OPPORTUNITIES; i++, d += 4) t.unique_done[i] = g32(d);
            for (int i = 0; i < CR_MAX_OWNED; i++, d += 2) t.unique_perf[i] = g16(d);
            break;
        case 15:
            if (schema < 11) break;
            if (tuning_count >= 0 || l % 205u || l / 205u > CR_MAX_OWNED) return ST_E_CORRUPT;
            tuning_count = (int)(l / 205u);
            for (uint32_t i = 0; i < l; i++) if (d[i] > 200) return ST_E_CORRUPT;
            memcpy(t.tuning, d, l);
            break;
        case 16:   /* optional: a save without it uses the career average for the sponsor offers */
            if (have_rep++ || l != 6u * CD_MAX_STAGES) return ST_E_CORRUPT;
            for (int i = 0; i < CD_MAX_STAGES; i++, d += 6) { t.stage_rep[i] = g32(d); t.stage_wins[i] = g16(d + 4); }
            break;
        case 18:   /* optional: discovered shops; without it cr_refresh keeps every shop of the open stages */
            if (t.shops_ready || l % 4u || l / 4u > CD_MAX_SHOPS) return ST_E_CORRUPT;
            t.shops_ready = 1;
            for (uint32_t i = 0; i < l; i += 4) shop_see(&t, g32(d + i));
            break;
        case 17:
            if (t.races_ready || l < 8 || g32(d + 4) > CR_ACTIVE_MAX ||
                l != 8u + 4u * g32(d + 4)) return ST_E_CORRUPT;
            t.races_ready = 1; t.race_seed = g32(d); t.nactive = (uint8_t)g32(d + 4);
            for (int i = 0; i < t.nactive; i++) {
                t.active_race[i] = g32(d + 8 + 4 * i);
                if (!t.active_race[i]) return ST_E_CORRUPT;
                for (int j = 0; j < i; j++) if (t.active_race[i] == t.active_race[j]) return ST_E_CORRUPT;
            }
            break;
        case 19:
            if (schema < 13) {
                if (8u + l > sizeof t.extra - t.nextra) return ST_E_CORRUPT;
                memcpy(t.extra + t.nextra, v.b + pos, 8u + l);
                t.nextra += 8u + l;
                break;
            }
            if (decal_count >= 0 || !l ||
                l % (4u * (CR_DECAL_ZONES + CR_DECAL_SLOTS)) ||
                l / (4u * (CR_DECAL_ZONES + CR_DECAL_SLOTS)) > CR_MAX_OWNED) return ST_E_CORRUPT;
            decal_count = (int)(l / (4u * (CR_DECAL_ZONES + CR_DECAL_SLOTS)));
            for (int i = 0; i < decal_count; i++) {
                for (int j = 0; j < CR_DECAL_ZONES; j++, d += 4) t.decal_layout[i][j] = g32(d);
                for (int j = 0; j < CR_DECAL_SLOTS; j++, d += 4) t.decal_colour[i][j] = g32(d);
            }
            break;
        case CR_TLV_RIM_BOUGHT:
            if (rim_rows || l < 4 || g16(v.b + pos + 2)) return ST_E_CORRUPT;
            if (d[0] != 1) return ST_E_INCOMPATIBLE;
            if (!d[1] || d[1] > CR_MAX_OWNED || d[2] || d[3] ||
                l != 4u + d[1] * CR_RIM_ROW) return ST_E_CORRUPT;
            rim_rows = d[1];
            for (int i = 0; i < rim_rows; ++i) {
                const uint8_t *row = d + 4 + i * CR_RIM_ROW;
                if (row[1]) return ST_E_CORRUPT;
                t.rim_outer[i] = row[0];
                t.config[i].rim_id = g16(row + 2);
                memcpy(t.rim_bought[i], row + 4, CR_RIM_BOUGHT_BYTES);
            }
            break;
        case CR_TLV_BODY_BOUGHT:
            if (body_rows || l < 4) return ST_E_CORRUPT;
            if (d[0] != 1) return ST_E_INCOMPATIBLE;
            if (!d[1] || d[1] > CR_MAX_OWNED || d[2] || d[3] ||
                l != 4u + d[1] * CR_BODY_BOUGHT_BYTES) return ST_E_CORRUPT;
            body_rows = d[1];
            memcpy(t.body_bought, d + 4, l - 4u);
            break;
        case 20:
            if (bought_count >= 0 || !l || l % 12u || l / 12u > CR_MAX_OWNED) return ST_E_CORRUPT;
            bought_count = (int)(l / 12u);
            for (int i = 0; i < bought_count; i++, d += 12) {
                for (int j = 0; j < 3; j++) t.perf_bought[i][j] = g32(d + 4 * j);
                if (t.perf_bought[i][2] >> (CD_PERF_COMPS - 64)) return ST_E_CORRUPT;
            }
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
    t.covers_migrate = schema < 8;
    if (vinyl_count >= 0 && vinyl_count != t.nowned) return ST_E_CORRUPT;
    if (tuning_count >= 0 && tuning_count != t.nowned) return ST_E_CORRUPT;
    if (visual_count >= 0 && visual_count != t.nowned) return ST_E_CORRUPT;
    if (decal_count >= 0 && decal_count != t.nowned) return ST_E_CORRUPT;
    if (bought_count >= 0 && bought_count != t.nowned) return ST_E_CORRUPT;
    if (body_rows && (have_owned != 1 || body_rows > t.nowned)) return ST_E_CORRUPT;
    if (rim_rows && (have_owned != 1 || rim_rows > t.nowned || config_count < 0)) return ST_E_CORRUPT;
    for (int i = 0; i < t.nowned; ++i) {
        CdRimIdentity fit;
        if (!rim_history_valid(&t, i, &fit)) return ST_E_CORRUPT;
        GarageConfig *c = &t.config[i];
        if (c->rim_id) {
            int alias = !strcmp(fit.brand, "NFSU") && fit.style > 2 && c->rim_style == 1;
            if (strcmp(c->rim_brand, fit.brand) || (c->rim_style != fit.style && !alias)) c->rim_id = 0;
            else c->rim_style = fit.style;
        }
        /* Legacy geometry only resolved two NFSU styles. Retain the old fallback
         * until an exact, purchased library row identifies another object. */
        if (!c->rim_id && !strcmp(c->rim_brand, "NFSU") && c->rim_style > 2) c->rim_style = 1;
    }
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

/* Copy an incompatible or damaged career to an unused .kept1 through .kept9.
 * Leave the primary in place until the complete new save can replace it. */
static int keep_unreadable(const char *root, const char *profile, const char *path)
{
    char kept[1024], suffix[] = ".kept1";
    uint8_t bytes[CR_BUF_MAX];
    int fd, rc;
    FILE *f;
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? ST_OK : ST_E_IO;
    }
    if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return ST_E_IO;
    fd = _open(path, _O_RDONLY | _O_BINARY);
    if (fd < 0) return ST_E_IO;
    struct _stat st;
    if (_fstat(fd, &st) || (st.st_mode & _S_IFMT) != _S_IFREG) { _close(fd); return ST_E_IO; }
    f = _fdopen(fd, "rb");
    if (!f) { _close(fd); return ST_E_IO; }
#else
    fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return errno == ENOENT ? ST_OK : ST_E_IO;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) { close(fd); return ST_E_IO; }
    f = fdopen(fd, "rb");
    if (!f) { close(fd); return ST_E_IO; }
#endif
    size_t n = fread(bytes, 1, sizeof bytes, f);
    int extra = fgetc(f), failed = ferror(f);
    if (fclose(f) != 0 || failed || extra != EOF || st.st_size < 0 || (uint64_t)st.st_size != n) return ST_E_IO;
    CareerState *old = malloc(sizeof *old);
    if (!old) return ST_E_IO;
    rc = cr_parse(old, bytes, n);
    free(old);
    if (rc == ST_OK) return ST_OK;
    if (rc != ST_E_CORRUPT && rc != ST_E_INCOMPATIBLE) return ST_E_IO;
    for (char digit = '1'; digit <= '9'; digit++) {
        suffix[sizeof suffix - 2] = digit;
        rc = cr_path(root, profile, suffix, kept, sizeof kept);
        if (rc != ST_OK) return rc;
#ifdef _WIN32
        fd = _open(kept, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
#else
        fd = open(kept, O_WRONLY | O_CREAT | O_EXCL, 0600);
#endif
        if (fd < 0) { if (errno == EEXIST) continue; return ST_E_IO; }
#ifdef _WIN32
        f = _fdopen(fd, "wb");
        if (!f) _close(fd);
#else
        f = fdopen(fd, "wb");
        if (!f) close(fd);
#endif
        if (!f) { remove(kept); return ST_E_IO; }
        int ok = fwrite(bytes, 1, n, f) == n && fflush(f) == 0;
#ifdef _WIN32
        if (ok && _commit(_fileno(f))) ok = 0;
#else
        if (ok && fsync(fileno(f))) ok = 0;
#endif
        if (fclose(f)) ok = 0;
        if (!ok) { remove(kept); return ST_E_IO; }
        fprintf(stderr, "career: unreadable save preserved as %s%s\n", CR_FILE_NAME, suffix);
        return ST_OK;
    }
    return ST_E_IO;
}

int cr_save_file(const char *root, const char *profile, const CareerState *s)
{
    char path[1024];
    uint8_t buf[CR_BUF_MAX];
    size_t n;
    int rc = cr_path(root, profile, "", path, sizeof path);
    if (rc != ST_OK) return rc;
    n = cr_serialize(s, buf, sizeof buf);
    if (n == 0) return ST_E_ARG;
    rc = keep_unreadable(root, profile, path);
    if (rc != ST_OK) return rc;
    SaveAtomic save;
    if (!save_atomic_begin(&save, path)) return errno == ENOENT ? ST_E_NOTFOUND : ST_E_IO;
    return save_atomic_end(&save, path, fwrite(buf, 1, n, save.file) == n) ? ST_OK : ST_E_IO;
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
    if (rc == ST_OK && cd) { cr_covers_sync(s, cd); cr_refresh(s, cd); }
    return rc;
}

int cr_copy_file(const char *root, const char *from, const char *to)
{
    char src[1024], dst[1024];
    uint8_t buf[CR_BUF_MAX];
    size_t n = 0;
    int rc = cr_path(root, from, "", src, sizeof src);
    if (rc == ST_OK) rc = cr_path(root, to, "", dst, sizeof dst);
    if (rc != ST_OK) return rc;
    rc = read_file(src, buf, sizeof buf, &n);
    if (rc != ST_OK) return rc;
    SaveAtomic save;
    if (!save_atomic_begin(&save, dst)) return errno == ENOENT ? ST_E_NOTFOUND : ST_E_IO;
    return save_atomic_end(&save, dst, fwrite(buf, 1, n, save.file) == n) ? ST_OK : ST_E_IO;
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

enum { CR_POINTS_PER_STAR = CR_STAR_POINTS, CR_MAX_VISUAL_POINTS = CR_POINTS_PER_STAR * CR_STARS_MAX };

/* 0x501860 and 0x5142E0. The installed part's level is separate from its score category. */
static int visual_part_points(const CareerData *cd, const CdVisualPart *part, int category)
{
    if (!part || !category) return 0;
    if (part->level == 4) {
        switch (category) {
        case 11: case 12: case 13: case 34: case 74: case 75: return 400;
        case 22: return 1000;
        case 62: return 100;
        default: return 0;
        }
    }
    if (part->level < 1 || part->level > 3) return 0;
    int score = cd->visual_points[category][part->level - 1];
    return score == -1 ? 0 : score;
}

static const CdVisualPart *visual_widebody(const CareerData *cd, const char *car, uint32_t key)
{
    if (!key) return NULL;
    char name[48];
    /* The retail parts database has four non-stock widebody kits per car. */
    for (int kit = 1; kit <= 4; kit++) {
        snprintf(name, sizeof name, "%s_KITW%02d_BODY", car, kit);
        if (key == cd_hash(name)) return cd_extra_visual_part(cd, CD_VISUAL_WIDEBODY, key);
    }
    return NULL;
}

static const CdVisualPart *extra_visual_part(const CareerData *cd, const char *car,
                                           unsigned slot, uint32_t key)
{
    if (!key) return NULL;
    if (slot == 32) return cd_mirror_part(cd, car, key);
    return slot == CD_VISUAL_WIDEBODY ? visual_widebody(cd, car, key) : cd_extra_visual_part(cd, slot, key);
}

/* Vinyls against carbon parts, 0x566c10-0x566d56: a carbon hood takes no hood vinyls (group 20), a carbon body none of
 * the flags, bodies, sponsors and own-palette groups, and a carbon wide body only hood vinyls. */
typedef struct CarbonParts { int hood, kit, wide; } CarbonParts;
static CarbonParts carbon_parts(const CareerState *s, const CareerData *cd)
{
    const uint32_t *x = s->extra_visual[s->active];
    const CdVisualPart *hood = extra_visual_part(cd, s->owned[s->active], 9, x[9]);
    const CdVisualPart *kit = extra_visual_part(cd, s->owned[s->active], 93, x[93]);
    const CdVisualPart *wide = visual_widebody(cd, s->owned[s->active], x[CD_VISUAL_WIDEBODY]);
    return (CarbonParts){ hood && hood->carbon, kit && kit->level, wide && wide->level };
}
static int carbon_allows(CarbonParts c, int group)
{
    if (group == 20) return !c.hood;
    if (!c.kit) return 1;
    return !c.wide && group != 14 && group != 15 && (group < 21 || group > 26);
}
static int worn_vinyl_group(const CareerState *s, const CareerData *cd, int layer)
{
    uint32_t key = s->vinyl[s->active][layer].design;
    const CdVisualPart *part = key ? visual_vinyl(cd, key, s->owned[s->active]) : NULL;
    return part ? part->variant : -1;
}
static int carbon_drops(const CareerState *s, const CareerData *cd, CarbonParts c)
{
    for (int i = 0; i < CR_VINYL_LAYERS; i++) {
        int group = worn_vinyl_group(s, cd, i);
        if (group >= 0 && !carbon_allows(c, group)) return 1;
    }
    return 0;
}
static int hood_decals(const CareerState *s)
{
    for (int i = 0; i < 8; i++) if (s->extra_visual[s->active][CR_DECAL_FIRST + i]) return 1;
    return 0;
}
static void clear_hood_decals(CareerState *s)
{
    memset(&s->extra_visual[s->active][CR_DECAL_FIRST], 0, 8 * sizeof(uint32_t));
    memset(s->decal_colour[s->active], 0, 8 * sizeof s->decal_colour[0][0]);
}

uint32_t cr_vinyl_refusal(const CareerState *s, const CareerData *cd, const char *design, const char *car)
{
    const CdVisualPart *part = s && s->active < s->nowned && s->active < CR_MAX_OWNED ? cr_vinyl_part(cd, design, car) : NULL;
    if (!part) return 0;
    CarbonParts c = carbon_parts(s, cd);
    if (carbon_allows(c, part->variant)) return 0;
    return part->variant == 20 ? 0x3706f93du : c.wide ? 0xd8b8402au : 0xeb587f14u;
}

/* The category is known before a particular part is selected (0x566776-0x566b44). */
uint32_t cr_hood_warning(const CareerState *s, const CareerData *cd, int carbon)
{
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return 0;
    int decals = hood_decals(s);
    if (carbon && carbon_drops(s, cd, (CarbonParts){ .hood = 1 }))
        return decals ? 0x9796dfb4u : 0xb3bbb11du;
    return decals ? 0x903854f0u : 0;
}

uint32_t cr_visual_warning(const CareerState *s, const CareerData *cd, unsigned slot, uint32_t key)
{
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return 0;
    const CdVisualPart *part = extra_visual_part(cd, s->owned[s->active], slot, key);
    if (slot == 9) return cr_hood_warning(s, cd, part && part->carbon);
    if (!part || !part->level) return 0;
    CarbonParts c = carbon_parts(s, cd);
    c.hood = 0;
    if (slot == 93) { c.kit = 1; return carbon_drops(s, cd, c) ? (uint32_t)CR_WARN_CARBON_KIT : 0; }
    if (slot == CD_VISUAL_WIDEBODY && c.kit) { c.wide = 1; return carbon_drops(s, cd, c) ? 0x82dfd62au : 0; }
    return 0;
}

int cr_install_visual_part(CareerState *s, const CareerData *cd, unsigned slot, uint32_t key)
{
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED ||
        !cd_extra_visual_category(slot, NULL) ||
        (key && !extra_visual_part(cd, s->owned[s->active], slot, key))) return ST_E_ARG;
    if (slot == 9 && s->extra_visual[s->active][9] != key) clear_hood_decals(s);
    s->extra_visual[s->active][slot] = key;
    if (slot == 9 || slot == 93 || slot == CD_VISUAL_WIDEBODY) {
        CarbonParts c = carbon_parts(s, cd);
        for (int i = 0; i < CR_VINYL_LAYERS; i++) {
            int group = worn_vinyl_group(s, cd, i);
            if (group >= 0 && !carbon_allows(c, group)) memset(&s->vinyl[s->active][i], 0, sizeof s->vinyl[0][0]);
        }
    }
    cr_covers_sync(s, cd);
    return ST_OK;
}

static int visual_hood_style(const char *car, const CdVisualPart *part)
{
    char name[64];
    for (int style = 1; style < 100; style++) {
        snprintf(name, sizeof name, "%s_STYLE%02d_HOOD%s", car, style, part->carbon ? "_CF" : "");
        if (part->key == cd_hash(name)) return style;
    }
    return 0;
}

uint32_t cr_visual_decal_texture(const CdVisualPart *part, unsigned slot)
{
    if (!part || !part->texture || slot < CR_DECAL_FIRST ||
        slot >= CR_DECAL_FIRST + CR_DECAL_SLOTS) return 0;
    unsigned zone = (slot - CR_DECAL_FIRST) / 8;
    /* 0x620436–0x62046b continues the NAME hash with the layout's shape. */
    const char *suffix = zone == 1 || zone == 2 ? "_WIDE" : "_RECT";
    return cd_hash_continue(part->texture,suffix);
}

int cr_decal_layout_set(CareerState *s, unsigned zone, uint32_t key)
{
    if (!s || s->active >= s->nowned || s->active >= CR_MAX_OWNED || zone >= CR_DECAL_ZONES)
        return ST_E_ARG;
    s->decal_layout[s->active][zone] = key;
    return ST_OK;
}

int cr_decal_colour_set(CareerState *s, unsigned placement, uint32_t key)
{
    if (!s || s->active >= s->nowned || s->active >= CR_MAX_OWNED || placement >= CR_DECAL_SLOTS)
        return ST_E_ARG;
    s->decal_colour[s->active][placement] = key;
    return ST_OK;
}

uint32_t cr_visual_decal_model(const char *car, unsigned zone, int widebody)
{
    static const char *const layouts[] = {
        "HOOD_RECT_SMALL", "FRONT_WINDOW_WIDE_MEDIUM", "REAR_WINDOW_WIDE_MEDIUM",
        "LEFT_DOOR_RECT_MEDIUM", "RIGHT_DOOR_RECT_MEDIUM",
        "LEFT_QUARTER_RECT_SMALL", "RIGHT_QUARTER_RECT_SMALL"
    };
    if (!car || zone >= sizeof layouts / sizeof *layouts || widebody < 0 || widebody > 5)
        return 0;
    char name[80];
    if (widebody > 1 && zone >= 3) {
        const char *layout = zone < 5 ? layouts[zone] :
                             zone == 5 ? "LEFT_QUARTER_RECT_MEDIUM" : "RIGHT_QUARTER_RECT_MEDIUM";
        snprintf(name, sizeof name, "%s_WIDE%d_DECAL_%s_A", car, widebody - 1, layout);
    }
    else
        snprintf(name, sizeof name, "%s_DECAL_%s_A", car, layouts[zone]);
    return cd_hash(name);
}

const CdVisualPart *cr_visual_preview_part(const CareerState *s, const CareerData *cd,
                                            unsigned slot, unsigned preview_slot, uint32_t preview_key)
{
    if (!s || !cd || slot >= CD_VISUAL_SLOTS || s->active >= s->nowned ||
        s->active >= CR_MAX_OWNED) return NULL;
    if (slot == 9 && preview_slot == CR_VIS_LEGACY + N2_PART_HOOD) return NULL;
    if (slot == 31 && preview_slot == CR_VIS_LEGACY + GARAGE_RIM) return NULL;
    uint32_t key = slot == preview_slot ? preview_key : s->extra_visual[s->active][slot];
    /* The exact paid fit can survive a writer that omitted the duplicate
     * overlay. Explicit previews and a later overlay still take priority. */
    if (slot == 31 && preview_slot != 31 && !key) {
        const GarageConfig *fit = &s->config[s->active];
        if (fit->rim_id && !strncmp(fit->rim_brand, "SPINNER", sizeof fit->rim_brand)) {
            const CdVisualPart *rim = cr_rim_part(cd, s->owned[s->active], fit);
            if (rim && rim->spinner) return rim;
        }
    }
    return extra_visual_part(cd, s->owned[s->active], slot, key);
}

/* Resolve the part key against the same model names the library indexes.
 * The catalogue encoding is local to n2_mod_attach. */
static int visual_model_library(const CdVisualPart *part, unsigned slot)
{
    static const char *const spoiler[] = {"", "_HATCH", "_SUV"};
    static const char *const scoop[] = {"", "_DUAL", "_OFFSET"};
    if (!part) return 0;
    for (int style = 1; style < 100; style++) {
        for (int form = 0; form < 3; form++) {
            char name[40];
            snprintf(name, sizeof name, "%s_STYLE%02d%s%s",
                     slot == 7 ? "ROOF" : "SPOILER", style,
                     slot == 7 ? scoop[form] : spoiler[form], part->carbon ? "_CF" : "");
            uint32_t key=cd_hash(name);
            if (part->model_a[0] ? part->model_a[0]==cd_hash_continue(key,"_A") : part->key==key)
                return slot == 7 ? 5000 + form * 100 + style : (form + 1) * 1000 + style;
        }
    }
    return 0;
}

void cr_visual_preview_config(const CareerState *s, const CareerData *cd,
                              unsigned preview_slot, uint32_t preview_key, N2CarConfig *cfg)
{
    if (!s || !cd || !cfg || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return;
    const N2CarConfig *base = &s->config[s->active].car;
    const CdVisualPart *wide = cr_visual_preview_part(s, cd, 6, preview_slot, preview_key);
    if (wide || preview_slot == 6) cfg->widebody = wide ? wide->variant + 1 : base->widebody;

    const CdVisualPart *hood = cr_visual_preview_part(s, cd, 9, preview_slot, preview_key);
    if (preview_slot == 9 || preview_slot == CR_VIS_LEGACY + N2_PART_HOOD)
        cfg->showroom_carbon &= ~(1u << N2_PART_HOOD);
    int hood_current = cfg->parts[N2_PART_HOOD] == base->parts[N2_PART_HOOD] &&
                       cfg->hood_style == base->hood_style;
    int style = hood ? visual_hood_style(s->owned[s->active], hood) : 0;
    if (preview_slot == 9 || hood_current || (style && cfg->parts[N2_PART_HOOD] == 101 + style)) {
        if (preview_slot == 9) cfg->parts[N2_PART_HOOD] = base->parts[N2_PART_HOOD];
        if (style) {
            cfg->parts[N2_PART_HOOD] = 101 + style;
            if (hood->carbon) cfg->showroom_carbon |= 1u << N2_PART_HOOD;
        }
    }

    const CdVisualPart *audio = cr_visual_preview_part(s, cd, 34, preview_slot, preview_key);
    if (preview_slot == 34 || (audio && cfg->parts[N2_PART_AUDIO] == base->parts[N2_PART_AUDIO]))
        cfg->parts[N2_PART_AUDIO] = audio ? audio->level + 1 : base->parts[N2_PART_AUDIO];

    if (cr_visual_preview_part(s, cd, 93, preview_slot, preview_key))
        cfg->showroom_carbon |= N2_CARBON_KIT;
    if (cr_visual_preview_part(s, cd, 96, preview_slot, preview_key))
        cfg->showroom_carbon |= N2_CARBON_TRUNK;

    const unsigned slots[] = {7, 12};
    const int parts[] = {N2_PART_SCOOP, N2_PART_SPOILER};
    for (int i = 0; i < 2; i++) {
        const CdVisualPart *part = cr_visual_preview_part(s, cd, slots[i], preview_slot, preview_key);
        int model = visual_model_library(part, slots[i]);
        if (model && (preview_slot == slots[i] || cfg->parts[parts[i]] == base->parts[parts[i]])) {
            cfg->parts[parts[i]] = model;
            if (part->carbon) cfg->showroom_carbon |= 1u << parts[i];
        }
    }
}

static void visual_config(const CareerState *s, const CareerData *cd, GarageConfig *config, int use_hood)
{
    if (!s || !cd || !config || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return;
    const CdVisualPart *wide = visual_widebody(cd, s->owned[s->active],
                                             s->extra_visual[s->active][CD_VISUAL_WIDEBODY]);
    if (wide) config->car.widebody = wide->variant + 1;
    const CdVisualPart *audio = cd_extra_visual_part(cd, 34, s->extra_visual[s->active][34]);
    if (audio && config->car.parts[N2_PART_AUDIO] == s->config[s->active].car.parts[N2_PART_AUDIO])
        config->car.parts[N2_PART_AUDIO] = audio->level + 1;
    const CdVisualPart *hood = cd_extra_visual_part(cd, 9, s->extra_visual[s->active][9]);
    if (use_hood && hood && config->car.parts[N2_PART_HOOD] == s->config[s->active].car.parts[N2_PART_HOOD] &&
        config->car.hood_style == s->config[s->active].car.hood_style) {
        int style = visual_hood_style(s->owned[s->active], hood);
        if (style) config->car.parts[N2_PART_HOOD] = style + 101;
        if (hood->carbon) config->car.showroom_carbon |= 1u << N2_PART_HOOD;
    }
    const CdVisualPart *spoiler = cd_extra_visual_part(cd, 12, s->extra_visual[s->active][12]);
    if (spoiler && spoiler->level == 4) {
        int model = visual_model_library(spoiler, 12);
        if (model) config->car.parts[N2_PART_SPOILER] = model;
        if (model && spoiler->carbon) config->car.showroom_carbon |= 1u << N2_PART_SPOILER;
    }
}

void cr_visual_config(const CareerState *s, const CareerData *cd, GarageConfig *config)
{
    visual_config(s, cd, config, 1);
}

/* A restore must show the saved hood, including after a failed keep. */
void cr_visual_request_config(const CareerState *s, const CareerData *cd, const GarageRequest *request,
                              GarageConfig *out)
{
    *out = request->config;
    visual_config(s, cd, out, request->slot != N2_PART_HOOD || request->action == GAR_RESTORE);
}

#define VM(id, label, icon, text) {id, label##u, icon##u, text}
#define VG(slot, label, icon, text) VM(CR_VIS_LEGACY + slot, label, icon, text)

int cr_visual_menu(int group, CrVisualMenu out[CR_VIS_MAX_MENU])
{
    /* Retail insertion order at 0x545B50, 0x559730, 0x548010, 0x546B50 and 0x53BE80. */
    static const CrVisualMenu body[] = {
        VG(N2_PART_FRONT, 0x739c4a1b, 0x739c4a1b, "Front Bumpers"),
        VG(N2_PART_REAR, 0x015c767c, 0x015c767c, "Rear Bumpers"),
        VG(N2_PART_SKIRT, 0x4e6c2af9, 0x4e6c2af9, "Side Skirts"),
        VG(N2_PART_SPOILER, 0xbb034ea6, 0xbb034ea6, "Spoilers"),
        VG(N2_PART_HOOD, 0x028f7092, 0x028f7092, "Hoods"),
        VG(N2_PART_SCOOP, 0x79165861, 0x79165861, "Roof Scoops"),
        VG(N2_PART_HEADLIGHT, 0x3dc6a111, 0xf69ac384, "Headlights"),
        VG(N2_PART_TAILLIGHT, 0x663437a9, 0x2cbb2d1c, "Taillights"),
        VM(32, 0x0dd35467, 0xc83de19a, "Side Mirrors"),
        VG(N2_PART_EXHAUST, 0x2aced725, 0xa434a006, "Muffler Tips"),
        VG(GARAGE_RIM, 0xe4504d8d, 0x0294d2a3, "Rims"),
        VM(CR_VIS_CARBON, 0x24911e04, 0x24911e04, "Carbon Fibre"),
        VM(6, 0x945e9bc5, 0x945e9bc5, "Wide Body Kits"),
    };
    static const CrVisualMenu specialty[] = {
        VM(CR_VIS_GAUGES, 0x1eb104c8, 0xc591c4b6, "Custom Gauges"),
        VM(CR_VIS_NEON, 0xa420be7c, 0x02929058, "Neon"),
        VM(153, 0xa42419ab, 0x3f23165c, "Window Tint"),
        VM(159, 0xef6679c9, 0x599c870f, "Headlights"),
        VM(162, 0x2981cd3e, 0xbded289a, "Nitrous Purge"),
        VM(161, 0xeac74624, 0x0c9e0d00, "Hydraulics"),
        VM(CR_VIS_AUDIO, 0x8b543f71, 0xe803e1cd, "Trunk Audio"),
        VM(31, 0x094a635e, 0x0dc9c33a, "Spinners"),
        VM(9, 0xa41d9eb6, 0x5a309b10, "Split Hoods"),
        VM(160, 0x27891593, 0xb2798bb4, "Doors"),
    };
    static const CrVisualMenu carbon[] = {
        VM(9, 0xf7363420, 0xf7363420, "Carbon Fibre Hoods"),
        VM(12, 0xc43176d4, 0xc43176d4, "Carbon Fibre Spoilers"),
        VM(7, 0x643bde3c, 0x643bde3c, "Carbon Fibre Roof Scoops"),
        VM(32, 0x10b5e8d1, 0x10b5e8d1, "Carbon Fibre Mirrors"),
        VM(96, 0xf8111a17, 0x24911e04, NULL),
        VM(93, 0xb229fa7e, 0x24911e04, NULL),
    };
    static const CrVisualMenu neon[] = {
        VM(154, 0xd8ea6d2f, 0x745ee753, "Undercar Neon"),
        VM(155, 0x437e4111, 0x05d41fac, "Engine Neon"),
        VM(157, 0x2225348f, 0x759c2bca, "Trunk Neon"),
    };
    static const CrVisualMenu cabin[] = {
        VM(158, 0, 0x02929058, "Cabin Neon Frame"),
        VM(156, 0, 0x02929058, "Cabin Neon Colour"),
    };
    static const CrVisualMenu gauges[] = {
        VM(163, 0x1eb104c8, 0xc591c4b6, "Custom Gauges"),
        VM(164, 0x3a9ccf4e, 0xc591c4b6, "Choose Backing Color"),
        VM(166, 0x6a0b254c, 0xc591c4b6, "Choose Needle Color"),
        VM(165, 0xded7ca79, 0xc591c4b6, "Choose Dial Color"),
    };
    static const CrVisualMenu audio[] = {
        VM(34, 0xc8d23393, 0xf7e5b04a, "Trunk Audio Layout"),
        VM(CR_VIS_COMPONENTS, 0x28bf66f6, 0x76167b7e, "Trunk Audio Components"),
    };
    static const CrVisualMenu decals[] = {
        VM(CR_VIS_WINDSHIELD, 0x52ded91d, 0x52ded91d, "Windshield"),
        VM(CR_VIS_REAR_WINDOW, 0xac7937b4, 0xac7937b4, "Rear Window"),
        VM(CR_VIS_LEFT_DOOR, 0xda88b711, 0xda88b711, "Left Door"),
        VM(CR_VIS_RIGHT_DOOR, 0xc9a967c4, 0xc9a967c4, "Right Door"),
        VM(CR_VIS_LEFT_QUARTER, 0x2c710c4d, 0x2c710c4d, "Left Quarter Panel"),
        VM(CR_VIS_RIGHT_QUARTER, 0xffa7d360, 0xffa7d360, "Right Quarter Panel"),
    };
    static const CrVisualMenu colours[] = {
        VM(69, 0xdda5b898, 0xa8d7e6ed, "Spoiler Paint"),
        VM(75, 0xef644b90, 0xd2241205, "Roof Scoop Paint"),
        VM(76, 0x4d90f415, 0xdf5c2bca, "Side Mirror Paint"),
        VM(74, 0xdd3bebf9, 0xd223f84a, "Spinner Paint"),
    };
    const CrVisualMenu *rows = NULL;
    int count = 0;
#define MENU(id, array) case id: rows = array; count = sizeof array / sizeof array[0]; break
    switch (group) {
    MENU(CR_VIS_BODY, body);
    MENU(CR_VIS_SPECIALTY, specialty);
    MENU(CR_VIS_CARBON, carbon);
    MENU(CR_VIS_NEON, neon);
    MENU(CR_VIS_CABIN, cabin);
    MENU(CR_VIS_GAUGES, gauges);
    MENU(CR_VIS_AUDIO, audio);
    MENU(CR_VIS_DECALS, decals);
    MENU(CR_VIS_COLOURS, colours);
    }
#undef MENU
    if (count) memcpy(out, rows, (size_t)count * sizeof *rows);
    if (group == CR_VIS_COMPONENTS) {
        for (int i = 0; i < 12; i++)
            out[i] = (CrVisualMenu)VM(35 + i, 0x3f4b9e43, 0xe803e1cd, "Trunk Audio Component");
        return 12;
    }
    if (group >= CR_VIS_WINDSHIELD && group <= CR_VIS_HOOD_DECALS) {
        static const uint8_t first[] = {105, 113, 121, 129, 137, 145, 97};
        static const uint8_t counts[] = {1, 1, 6, 6, 2, 2, 8};
        int zone = group - CR_VIS_WINDSHIELD;
        for (int i = 0; i < counts[zone]; i++)
            out[i] = (CrVisualMenu){first[zone] + i, 0x89bb9ceau + (uint32_t)i, 0, "Decal Slot"};
        return counts[zone];
    }
    return count;
}
#undef VM
#undef VG

int cr_visual_menu_state(int group, const CareerState *s, CrVisualMenu out[CR_VIS_MAX_MENU])
{
    int count = cr_visual_menu(group, out);
    if (group != CR_VIS_CARBON || !s || s->active >= s->nowned || s->active >= CR_MAX_OWNED)
        return count;
    for (int i = 0; i < count; i++) {
        int slot = out[i].id;
        if ((slot == 96 || slot == 93) && s->extra_visual[s->active][slot]) {
            out[i].label = slot == 96 ? 0x1036e38eu : 0xe170f115u;
        }
    }
    return count;
}

static int visual_shop_contains(int group, int wanted)
{
    CrVisualMenu rows[CR_VIS_MAX_MENU];
    int n = cr_visual_menu(group, rows);
    for (int i = 0; i < n; i++)
        if (rows[i].id == wanted ||
            (rows[i].id > CD_VISUAL_SLOTS && rows[i].id < CR_VIS_LEGACY &&
             visual_shop_contains(rows[i].id, wanted))) return 1;
    return 0;
}

static int visual_shop_part(const CareerState *s, const CdVisualPart *part, int group, unsigned slot)
{
    if (!cd_extra_visual_category(slot, part) || (slot == 31 && !part->spinner)) return 0;
    if ((slot == 32 || slot == 9) && !!part->carbon != (group == CR_VIS_CARBON)) return 0;
    if (!part->level && slot < 164) return 0;
    if (slot == 9 && (part->variant == 5) != (group == CR_VIS_SPECIALTY)) return 0;
    if (slot == 9) return visual_hood_style(s->owned[s->active], part) != 0;
    if (slot == 6 && (part->variant < 1 || part->variant > 4)) return 0;
    if (slot == 6 || slot == 34) {
        char name[64];
        snprintf(name, sizeof name, "%s_%s%02d_%s", s->owned[s->active],
                 slot == 6 ? "KITW" : "KIT", slot == 6 ? part->variant : part->level,
                 slot == 6 ? "BODY" : "TRUNK_AUDIO");
        return part->key == cd_hash(name);
    }
    if (slot == 74) return part->group == 0xda27u; /* RIM palette */
    if (slot == 69 || slot == 75 || slot == 76)
        return part->group == 0x02daab07u; /* GLOSS palette */
    return 1;
}

int cr_audio_mount_available(const CareerState *s,const CareerData *cd,unsigned slot)
{
    if(!s || !cd || slot<35 || slot>46 || s->active>=s->nowned || s->active>=CR_MAX_OWNED)
        return 0;
    const CdVisualPart *layout=cd_extra_visual_part(cd,34,s->extra_visual[s->active][34]);
    if(!layout)return 0;
    /* 0x6103f0–0x6104f0 gates the component menu by car type and layout. */
    int type=cd_car_type(cd,s->owned[s->active]);
    int suv=type>=8 && type<=10;
    unsigned count=0;
    switch(layout->level) {
    case 1: count=suv?4:2; break;
    case 2: count=suv?6:4; break;
    case 3: {
        static const uint8_t mounts[]={6,5,5,12,12,12,5,5,6,5,6,5,5,6,5,5,5,6,5,5,6,6,5,6,5,6};
        count=type>=5 && type<=30?mounts[type-5]:5;
        break;
    }
    }
    return slot-35<count;
}

static CrVisualOffer visual_offer(const CareerState *s, const CareerData *cd,
                                  unsigned slot, const CdVisualPart *part)
{
    CrVisualOffer offer = {.part = part, .open = 1,
                           .installed = s->extra_visual[s->active][slot] == (part ? part->key : 0)};
    if (!part) return offer;
    int category = cd_extra_visual_category(slot, part);
    if (part->level == 4) {
        offer.open = offer.installed;
    } else if (part->level) {
        int u = cd_find_ulk(cd, (uint32_t)category);
        offer.open = unlock_ok(s, cd, (uint32_t)category, part->level, 0);
        if (u >= 0 && part->level <= 3) {
            int16_t price = (int16_t)cd->ulk[u].l[part->level - 1].b;
            if (price > 0) offer.price = price;
        }
    }
    if (slot == 9) {
        int bit = hood_bit(s, part);
        if (bit >= 0 && bit == body_bit(N2_PART_HOOD, cr_body_model_value(s, cd, N2_PART_HOOD))) {
            offer.installed = !s->extra_visual[s->active][9] || offer.installed;
            offer.price = 0;
        } else if (body_paid(s, bit)) offer.price = 0;
    }
    if (slot >= 35 && slot <= 46)
        offer.open &= cr_audio_mount_available(s,cd,slot);
    if (slot == 74)
        offer.open &= s->extra_visual[s->active][31] != 0 ||
                      !strcmp(s->config[s->active].rim_brand, "SPINNER");
    if (slot >= 164 && slot <= 166) offer.open &= s->extra_visual[s->active][163] != 0;
    return offer;
}

static int visual_offer_order(const void *a, const void *b)
{
    const CrVisualOffer *x = a, *y = b;
    return (int)x->part->order - (int)y->part->order;
}

int cr_visual_offers(const CareerState *s, const CareerData *cd, int group, unsigned slot,
                     CrVisualOffer out[CR_VIS_MAX_OFFERS])
{
    if (!s || !cd || !out || s->active >= s->nowned || s->active >= CR_MAX_OWNED ||
        !cd_extra_visual_category(slot, NULL)) return 0;
    /* Ordinary Hoods supplies Stock. Carbon and Split Hoods list only matching models. */
    /* 0x560da2 filters compatible spinners before grouping styles. There
     * is no Stock spinner. Going back to regular rims uses the Body Shop. */
    int outer = slot == 31 ? cd_rim_outer(cd, s->owned[s->active]) : 0;
    const int first = slot == 9 || outer ? 0 : 1;
    int n = first;
    const CdVisualPart *installed_mirror = slot == 32 ?
        cd_mirror_part(cd, s->owned[s->active], s->extra_visual[s->active][slot]) : NULL;
    uint32_t mirror_family = slot == 32 ? cd_mirror_family(cd,s->owned[s->active]) : 0;
    if (first) out[0] = visual_offer(s, cd, slot, NULL);
    for (int i = 0; i < cd->nvisual_part && n < CR_VIS_MAX_OFFERS; i++) {
        const CdVisualPart *part = &cd->visual_part[i];
        if (!visual_shop_part(s, part, group, slot)) continue;
        if (mirror_family && part->family != mirror_family) continue;
        if (outer) {
            CdRimIdentity rim;
            if (part->outer_radius == outer && cd_rim_identity(part, &rim) &&
                cr_spinner_offer(s, cd, rim.index+1, &out[n]) && out[n].part == part && out[n].open) ++n;
            continue;
        }
        int other = first;
        for (; other < n; other++) {
            const CdVisualPart *p = out[other].part;
            if (p->key == part->key || ((slot == 31 || slot == 32 || (slot >= 97 && slot <= 152)) &&
                                         !strcmp(p->name, part->name))) break;
        }
        if (other == n) n++;
        else if (out[other].installed || (part->key != s->extra_visual[s->active][slot] &&
                 part->order >= out[other].part->order)) continue;
        out[other] = visual_offer(s, cd, slot, part);
        if (part == installed_mirror) out[other].installed = 1;
    }
    qsort(out + first, (size_t)(n - first), sizeof *out, visual_offer_order);
    return n;
}

int cr_visual_menu_locked(const CareerState *s, const CareerData *cd, int group, unsigned slot)
{
    /* The other lists count their stock row as open and never lock (byte table 0x539f1c). */
    int counted = slot == 9 || slot == 31 || slot == 34 || (slot >= 97 && slot <= 152) ||
                  (slot >= 153 && slot <= 163 && slot != 158);
    if (!counted || group == CR_VIS_CARBON) return 0;
    CrVisualOffer offers[CR_VIS_MAX_OFFERS];
    int n = cr_visual_offers(s, cd, group, slot, offers);
    int no_stock = slot == 9 || (slot == 31 && s && cd && s->active < s->nowned && s->active < CR_MAX_OWNED &&
                                 cd_rim_outer(cd, s->owned[s->active]));
    for (int i = no_stock ? 0 : 1; i < n; i++) if (offers[i].open) return 0;
    return no_stock || n > 0;
}

int cr_visual_buy(CareerState *s, const CareerData *cd, int shop, int group, unsigned slot, uint32_t key)
{
    if (!s || !cd || !cr_shop_open(s, cd, shop) || slot >= CD_VISUAL_SLOTS ||
        s->active >= s->nowned || s->active >= CR_MAX_OWNED) return CR_PERF_E_ARG;
    int type = cd->shop[shop].type;
    int root = type == CD_SHOP_BODY ? CR_VIS_BODY : type == CD_SHOP_SPECIALTY ? CR_VIS_SPECIALTY :
               type == CD_SHOP_PAINT ? CR_VIS_DECALS : -1;
    CrVisualMenu rows[CR_VIS_MAX_MENU];
    int n = cr_visual_menu(group, rows), allowed = 0;
    for (int i = 0; i < n; i++) if (rows[i].id == (int)slot) allowed = 1;
    int in_shop = group == root || visual_shop_contains(root, group) ||
                  (type == CD_SHOP_PAINT && group == CR_VIS_COLOURS);
    if (!allowed || !in_shop || (slot == 9 && !key)) return CR_PERF_E_ARG;
    const CdVisualPart *part = extra_visual_part(cd, s->owned[s->active], slot, key);
    if (key && (!part || !visual_shop_part(s, part, group, slot))) return CR_PERF_E_ARG;
    if (slot == 31 && cd_rim_outer(cd, s->owned[s->active])) {
        CdRimIdentity rim;
        CrVisualOffer row;
        if (!cd_rim_identity(part, &rim) || !cr_spinner_offer(s, cd, rim.index+1, &row) || row.part != part)
            return CR_PERF_E_ARG;
        if (row.installed) return CR_PERF_E_OWNED;
        if (!row.open) return CR_PERF_E_LOCKED;
        if (row.price > s->bank) return CR_PERF_E_FUNDS;
        GarageConfig fit = s->config[s->active];
        snprintf(fit.rim_brand, sizeof fit.rim_brand, "%s", rim.brand);
        fit.rim_style = rim.style;
        fit.rim_id = rim.index + 1;
        return cr_shop_install_part(s, cd, shop, &fit, GARAGE_RIM) == ST_OK ? CR_PERF_OK : CR_PERF_E_ARG;
    }
    CrVisualOffer offer = visual_offer(s, cd, slot, part);
    if (offer.installed || (slot == 32 && part &&
        part == cd_mirror_part(cd,s->owned[s->active],s->extra_visual[s->active][slot])))
        return CR_PERF_E_OWNED;
    if (!offer.open) return CR_PERF_E_LOCKED;
    if (offer.price > 0 && s->bank < offer.price) return CR_PERF_E_FUNDS;
    if (slot == 34) {
        memset(&s->extra_visual[s->active][35], 0, 12 * sizeof(uint32_t));
        s->config[s->active].car.parts[N2_PART_AUDIO] = 0;
    }
    s->bank -= offer.price;
    if (slot == 9) {
        remember_body(s, hood_bit(s, cd_extra_visual_part(cd, 9, s->extra_visual[s->active][9])));
        remember_body(s, hood_bit(s, part));
    }
    cr_install_visual_part(s, cd, slot, key);
    return CR_PERF_OK;
}

static int visual_geometry_points(const CareerData *cd, const char *car, const GarageConfig *cfg,
                                  const CdVisualPart *wide, const uint32_t *extra)
{
    static const char *const suffix[N2_PART_COUNT] = {
        "FRONT_BUMPER", "REAR_BUMPER", "SKIRT", "HOOD", "HEADLIGHT", "BRAKELIGHT",
        "ENGINE", "TRUNK_AUDIO", "SPOILER", "EXHAUST", "ROOF"
    };
    static const uint8_t category[N2_PART_COUNT] = {18, 17, 16, 11, 15, 14, 0, 30, 12, 21, 20};
    const N2CarConfig *c = &cfg->car;
    char name[96];
    int points = 0;
    if (!wide && c->widebody > 0) {
        snprintf(name, sizeof name, "%s_KITW%02d_BODY", car, c->widebody - 1);
        wide = cd_visual_part(cd, cd_hash(name));
    }
    points += visual_part_points(cd, wide, 22);
    for (int i = 0; i < N2_PART_COUNT; i++) {
        if ((wide && i <= N2_PART_SKIRT) ||
            (extra[9] && i == N2_PART_HOOD) || (extra[12] && i == N2_PART_SPOILER) ||
            (extra[7] && i == N2_PART_SCOOP) || (extra[34] && i == N2_PART_AUDIO)) continue;
        int choice = c->parts[i];
        if (choice >= 1000) {
            int library = choice / 1000, style = choice % 100, variant = choice / 100 % 10;
            if (i == N2_PART_SPOILER && library <= 3)
                snprintf(name, sizeof name, "SPOILER_STYLE%02d%s", style,
                         library == 2 ? "_HATCH" : library == 3 ? "_SUV" : "");
            else if (i == N2_PART_EXHAUST && library == 4)
                snprintf(name, sizeof name, "EXHAUST_STYLE%02d_LEVEL1", style);
            else if (i == N2_PART_SCOOP && library == 5 && variant < 3)
                snprintf(name, sizeof name, "ROOF_STYLE%02d%s", style,
                         variant == 1 ? "_DUAL" : variant == 2 ? "_OFFSET" : "");
            else continue;
        } else if (choice > 100) {
            snprintf(name, sizeof name, "%s_STYLE%02d_%s", car, choice - 101, suffix[i]);
        } else if (choice || i != N2_PART_SPOILER) {
            int style = choice ? choice - 1 : c->body_kit;
            if (!choice && i == N2_PART_HOOD && c->hood_style > 0)
                snprintf(name, sizeof name, "%s_STYLE%02d_HOOD", car, c->hood_style);
            else
                snprintf(name, sizeof name, "%s_KIT%02d_%s", car, style, suffix[i]);
        } else {
            if (c->spoiler_style <= 0) continue;
            snprintf(name, sizeof name, "SPOILER_STYLE%02d", c->spoiler_style);
        }
        const CdVisualPart *part = cd_visual_part(cd, cd_hash(name));
        int score_category = category[i];
        if (part && part->carbon) {
            if (i == N2_PART_HOOD) score_category = 75;
            if (i == N2_PART_SPOILER) score_category = 74;
            if (i == N2_PART_SCOOP) score_category = 70;
        }
        if (part && i == N2_PART_HOOD && !part->carbon && part->variant == 5) score_category = 34;
        points += visual_part_points(cd, part, score_category);
    }

    /* Slot 29 scores once and 30 is skipped (0x523530). A legacy spinner
     * is already counted by the host overlay loop, instead of this pair. */
    const CdVisualPart *spin = cd_extra_visual_part(cd, 31, extra[31]);
    if (spin && spin->slot == 28 && spin->spinner) return points;
    if (cfg->rim_id) {
        const CdVisualPart *rim = cr_rim_part(cd, car, cfg);
        if (rim)
            points += visual_part_points(cd, rim, rim->spinner ? 33 : 13);
        return points;
    }
    /* Old saves identify a style but no wheel size. */
    const char *brand = cfg->rim_brand[0] ? cfg->rim_brand : "NFSU";
    int style = cfg->rim_brand[0] ? cfg->rim_style : c->wheel_style_id;
    if (style > 0 && (style != 1 || strcmp(brand, "NFSU"))) {
        /* Each retail style has one level across sizes. The two keys cover
         * the standard and oversized size families in the retail data. */
        static const char *const sizes[] = {"15_23", "20_32"};
        for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
            snprintf(name, sizeof name, "%s_STYLE%02d_%s", brand, style, sizes[i]);
            const CdVisualPart *part = cd_visual_part(cd, cd_hash(name));
            if (!part) continue;
            points += visual_part_points(cd, part, part->spinner ? 33 : 13);
            break;
        }
    }
    return points;
}

/* Retail rebuilds category 9 from visual part levels (0x639a92-0x639ba7).
 * The saved performance mask alone does not reflect the installed body parts. */
/* Nonrecursive component installation, including the descriptor's dependencies. */
static void perf_effective_install(const CareerData *cd, uint32_t mask[3], int index)
{
    if (index < 0 || index >= CD_PERF_COMPS || !cd->perf_comp[index].valid ||
        (mask[index >> 5] & (1u << (index & 31)))) return;
    const CdPerfComp *p = &cd->perf_comp[index];
    for (int i = 0; i < 2; ++i) {
        int required = (int)p->require[i] - 1;
        if (required >= 0 && (required >= CD_PERF_COMPS ||
            !(mask[required >> 5] & (1u << (required & 31))))) return;
    }
    for (int i = 0; i < 5; ++i) {
        int excluded = p->excl[i];
        if (excluded >= 0 && excluded < CD_PERF_COMPS && cd->perf_comp[excluded].valid)
            mask[excluded >> 5] &= ~(1u << (excluded & 31));
    }
    mask[index >> 5] |= 1u << (index & 31);
}

void cr_perf_effective_mask(const CareerState *s, const CareerData *cd, uint32_t out[3])
{
    static const int visual[] = {N2_PART_FRONT, N2_PART_REAR, N2_PART_SKIRT, N2_PART_SPOILER};
    static const int first[] = {56, 62, 59, 65};
    static const char *const suffix[] = {"FRONT_BUMPER", "REAR_BUMPER", "SKIRT", "SPOILER"};
    if (!out) return;
    memset(out, 0, 3 * sizeof *out);
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return;
    unsigned car = s->active;
    memcpy(out, s->perf[car], 3 * sizeof *out);
    for (int level = 0; level < CD_PERF_LEVELS; ++level) {
        const CdPerfPkg *pkg = &cd->perf_pkg[9][level];
        for (int i = 0; i < pkg->n && i < 4; ++i) {
            int part = pkg->comp[i];
            if (part >= 0 && part < CD_PERF_COMPS)
                out[part >> 5] &= ~(1u << (part & 31));
        }
    }
    const N2CarConfig *cfg = &s->config[car].car;
    const CdVisualPart *wide = visual_widebody(cd, s->owned[car], s->extra_visual[car][CD_VISUAL_WIDEBODY]);
    char name[96];
    if (!wide && cfg->widebody > 0) {
        snprintf(name, sizeof name, "%s_KITW%02d_BODY", s->owned[car], cfg->widebody - 1);
        wide = cd_visual_part(cd, cd_hash(name));
    }
    if (wide && wide->level) {
        for (int level = 0; level < CD_PERF_LEVELS; ++level) {
            const CdPerfPkg *pkg = &cd->perf_pkg[9][level];
            for (int i = 0; i < pkg->n && i < 4; ++i)
                perf_effective_install(cd, out, pkg->comp[i]);
        }
        return;
    }
    for (int i = 0; i < 4; i++) {
        int choice = cfg->parts[visual[i]];
        const CdVisualPart *part = NULL;
        if (visual[i] == N2_PART_SPOILER && s->extra_visual[car][12])
            part = cd_extra_visual_part(cd, 12, s->extra_visual[car][12]);
        else if (choice >= 1000) {
            int lib = choice / 1000, style = choice % 100;
            if (visual[i] != N2_PART_SPOILER || lib > 3) continue;
            snprintf(name, sizeof name, "SPOILER_STYLE%02d%s", style,
                     lib == 2 ? "_HATCH" : lib == 3 ? "_SUV" : "");
            part = cd_visual_part(cd, cd_hash(name));
        } else if (choice > 100) {
            snprintf(name, sizeof name, "%s_STYLE%02d_%s", s->owned[car], choice - 101, suffix[i]);
            part = cd_visual_part(cd, cd_hash(name));
        } else if (choice || visual[i] != N2_PART_SPOILER) {
            snprintf(name, sizeof name, "%s_KIT%02d_%s", s->owned[car], choice ? choice - 1 : cfg->body_kit, suffix[i]);
            part = cd_visual_part(cd, cd_hash(name));
        } else if (cfg->spoiler_style > 0) {
            snprintf(name, sizeof name, "SPOILER_STYLE%02d", cfg->spoiler_style);
            part = cd_visual_part(cd, cd_hash(name));
        }
        if (part && part->level) {
            int level = part->level > 3 ? 3 : part->level;
            int comp = first[i] + level - 1;
            perf_effective_install(cd, out, comp);
        }
    }
}

void cr_perf_mask_fraction(const CareerData *cd, const uint32_t mask[3], float u[CD_PERF_CATS][4])
{
    memset(u, 0, sizeof(float) * CD_PERF_CATS * 4);
    if (!cd || !mask) return;
    for (int c = 0; c < CD_PERF_COMPS; c++) {
        const CdPerfComp *p = &cd->perf_comp[c];
        if (!p->valid || p->cat >= CD_PERF_CATS || !(mask[c >> 5] & (1u << (c & 31)))) continue;
        for (int a = 0; a < 4; a++) if (p->axis[a] > 0) u[p->cat][a] += p->axis[a];
    }
    for (int c = 0; c < CD_PERF_CATS; c++)
        for (int a = 0; a < 4; a++) if (u[c][a] > 1) u[c][a] = 1;
}

static const CdVisualPart *visual_vinyl(const CareerData *cd, uint32_t key, const char *car)
{
    const CdVisualPart *part = cd_visual_part(cd, key);
    if (part && part->slot == 50) return part;
    if (!key || !car[0]) return NULL;

    /* Saved artwork hashes include the car prefix. Strip its contribution to
     * the 33-based hash to recover the parts database's TEXTURE key. */
    char prefix[33];
    snprintf(prefix, sizeof prefix, "%s_", car);
    uint32_t contribution = cd_hash(prefix) + 1u;
    size_t prefix_length = strlen(prefix);
    if (prefix_length >= 31) return NULL;
    size_t max_length = 31 - prefix_length;
    for (size_t length = 1; length <= max_length; length++) {
        contribution *= 33u;
        part = cd_visual_part(cd, key - contribution);
        if (part && part->slot == 50 && part->texture_length == length) return part;
    }
    return NULL;
}

int cr_visual_points(const CareerState *s, const CareerData *cd)
{
    if (!s || !cd || s->active >= s->nowned || s->active >= CR_MAX_OWNED) return 0;
    unsigned car = s->active;
    const CdVisualPart *wide = visual_widebody(cd, s->owned[car],
                                             s->extra_visual[car][CD_VISUAL_WIDEBODY]);
    int points = visual_geometry_points(cd, s->owned[car], &s->config[car], wide,
                                        s->extra_visual[car]);
    for (unsigned slot = 0; slot < CD_VISUAL_SLOTS; slot++) {
        uint32_t key = s->extra_visual[car][slot];
        if (!key || slot == CD_VISUAL_WIDEBODY) continue;
        const CdVisualPart *part = cd_extra_visual_part(cd, slot, key);
        points += visual_part_points(cd, part, cd_extra_visual_category(slot, part));
    }
    uint32_t car_key = cd_hash(s->owned[car]), stock_paint = 0;
    for (int i = 0; i < cd->nstock_paint; i++)
        if (cd->stock_paint[i].car == car_key) {
            stock_paint = cd->stock_paint[i].paint;
            break;
        }
    for (int i = 0; i < CR_PAINT_SLOTS; i++) {
        uint32_t key = s->paint[car][i];
        int index = cd_find_paint(cd, key);
        if (index < 0 || (i == 0 && key == stock_paint)) continue;
        const CdPaint *paint = &cd->paint[index];
        if (cr_paint_slot(paint->group) != i) continue;
        const CdVisualPart part = {.level = paint->level};
        points += visual_part_points(cd, &part, paint->group == CD_PAINT_VINYL ? 0 : cr_paint_unlock_id(paint->group));
    }
    for (int i = 0; i < CR_VINYL_LAYERS; i++) {
        uint32_t key = s->vinyl[car][i].design;
        const CdVisualPart *part = visual_vinyl(cd, key, s->owned[car]);
        if (part && part->variant < CR_VINYL_GROUPS)
            points += visual_part_points(cd, part, vinyl_category[part->variant]);
    }
    return points < 0 ? 0 : points > CR_MAX_VISUAL_POINTS ? CR_MAX_VISUAL_POINTS : points;
}
int cr_visual_points_paint(const CareerState *s, const CareerData *cd, int slot, uint32_t key)
{
    int points = cr_visual_points(s, cd);
    if (!s || !cd || s->active >= CR_MAX_OWNED || slot < 0 || slot >= CR_PAINT_SLOTS) return points;
    CareerState *with = malloc(sizeof *with);
    if (!with) return points;
    *with = *s;
    with->paint[s->active][slot] = key;
    points = cr_visual_points(with, cd);
    free(with);
    return points;
}
int cr_visual_points_vinyl(const CareerState *s, const CareerData *cd, int layer, const char *design, int full)
{
    int points = cr_visual_points(s, cd);
    if (!s || !cd || !design || s->active >= CR_MAX_OWNED || layer < 0 || layer >= CR_VINYL_LAYERS) return points;
    CareerState *with = malloc(sizeof *with);
    if (!with) return points;
    *with = *s;
    /* A design for the whole car stands alone, before and after. */
    if (full || cr_vinyl_full_layer(s, cd) >= 0) memset(with->vinyl[s->active], 0, sizeof with->vinyl[s->active]);
    with->vinyl[s->active][full ? 0 : layer].design = cr_vinyl_hash(design);
    points = cr_visual_points(with, cd);
    free(with);
    return points;
}

int cr_star_rating(const CareerState *s, const CareerData *cd)
{
    return cr_visual_points(s, cd) / CR_POINTS_PER_STAR;
}

static int cover_cash(const CareerData *cd, int stage, int base, int points)
{
    const CdStage *row = find_stage(cd, stage);
    int multiplier = row ? row->photo_multiplier : 0;
    return base + (int)((double)points * multiplier / CR_POINTS_PER_STAR + 0.005f);
}

static int magazine_eligible(const CareerState *s, const CareerData *cd, int index)
{
    const CdMagazine *row = &cd->magazine[index];
    if (row->stage > s->stage || cr_mag_won(s, cr_mag_index(row->stage, row->wins))) return 0;
    int wins = 0;
    for (int i = 0; i < cd->nrace; i++) {
        const CdRace *race = &cd->race[i];
        if (race->stage == row->stage && race->category == CD_CAT_WORLD &&
            race->suv != 1 && race_done(s, race->name_hash)) wins++;
    }
    return wins >= row->wins;
}

static int dvd_eligible(const CareerState *s, const CareerData *cd, int index, int stars)
{
    return cd->dvd_stage[index] && cd->dvd_stage[index] == s->stage &&
           s->active < s->nowned && stars >= index + 1 && !cr_dvd_won(s, index);
}

static int unique_eligible(const CareerState *s, const CdUniqueOpportunity *row)
{
    if (!row->invitation.event_hash || row->stage >= CD_MAX_STAGES ||
        row->stage > s->stage || s->outrun_wins[row->stage] < row->wins) return 0;
    for (int i = 0; i < CD_UNIQUE_OPPORTUNITIES; i++)
        if (s->unique_done[i] == row->invitation.event_hash) return 0;
    return 1;
}

int cr_covers_sync(CareerState *s, const CareerData *cd)
{
    if (!s || !cd || !s->started) return 0;
    int stars = cr_star_rating(s, cd);
    for (int i = 0; i < cd->nmagazine; i++) {
        const CdMagazine *row = &cd->magazine[i];
        int slot = cr_mag_index(row->stage, row->wins);
        if (slot < 0 || !magazine_eligible(s, cd, i)) continue;
        if (s->covers_migrate) s->mag_mask |= 1u << slot;
        if (cd_find_sms(cd, row->sms_hash) >= 0)
            cr_sms_receive(s, row->sms_hash, s->covers_migrate);
    }
    for (int i = 0; i < CR_DVD_COVERS; i++) {
        int stage = cd->dvd_stage[i];
        int past_gate = s->covers_migrate && stage && stage < s->stage;
        if (!past_gate && !dvd_eligible(s, cd, i, stars)) continue;
        if (s->covers_migrate) s->dvd_mask |= 1u << i;
        for (int j = 0; j < cd->nsms; j++) {
            const CdSms *sms = &cd->sms[j];
            if (sms->trigger == 14 && sms->arg == (uint32_t)(i + 1))
                cr_sms_receive(s, sms->name_hash, s->covers_migrate);
        }
    }
    for (int i = 0; i < cd->nunique; i++)
        if (unique_eligible(s, &cd->unique[i]) && cd_find_sms(cd, cd->unique[i].sms_hash) >= 0)
            cr_sms_receive(s, cd->unique[i].sms_hash, s->covers_migrate);
    s->stars = (uint32_t)stars;
    s->covers_migrate = 0;
    return cr_mag_count(s) + cr_dvd_count(s);
}

static const CdAwardDestination *award_destination(const CareerData *cd, CrAward award)
{
    if (award.index < 0) return NULL;
    switch (award.kind) {
    case CR_AWARD_MAGAZINE:
        if (award.index < cd->nmagazine) return &cd->magazine[award.index].destination;
        break;
    case CR_AWARD_DVD:
        if (award.index < CR_DVD_COVERS) return &cd->dvd_destination[award.index];
        break;
    case CR_AWARD_UNIQUE:
        if (award.index < cd->nunique) return &cd->unique[award.index].destination;
        break;
    default: break;
    }
    return NULL;
}

int cr_award_has_preview(const CareerData *cd, CrAward award)
{
    const CdAwardDestination *dest = award_destination(cd, award);
    return dest && (dest->presentation == 1 || dest->presentation == 2);
}

int cr_award_zone(const CareerData *cd, CrAward award)
{
    const CdAwardDestination *dest = award_destination(cd, award);
    return dest && dest->zone_hash ? cd_find_zone(cd, dest->zone_hash) : -1;
}

static int award_eligible(const CareerState *s, const CareerData *cd, CrAward award)
{
    if (!s->started || s->active >= s->nowned || !award_destination(cd, award)) return 0;
    switch (award.kind) {
    case CR_AWARD_MAGAZINE: return magazine_eligible(s, cd, award.index);
    case CR_AWARD_DVD: return dvd_eligible(s, cd, award.index, cr_star_rating(s, cd));
    case CR_AWARD_UNIQUE: return unique_eligible(s, &cd->unique[award.index]);
    default: return 0;
    }
}

static uint32_t award_start_zone(const CareerData *cd, CrAward award)
{
    switch (award.kind) {
    case CR_AWARD_MAGAZINE: return cd->magazine[award.index].invitation.start_zone_hash;
    case CR_AWARD_UNIQUE: return cd->unique[award.index].invitation.start_zone_hash;
    case CR_AWARD_DVD: return cd->dvd_destination[award.index].zone_hash;
    default: return 0;
    }
}

CrAward cr_award_at(const CareerState *s, const CareerData *cd, float x, float y)
{
    const int count[] = {0, cd->nmagazine, CR_DVD_COVERS, cd->nunique};
    for (int kind = CR_AWARD_MAGAZINE; kind <= CR_AWARD_UNIQUE; kind++) {
        for (int i = 0; i < count[kind]; i++) {
            CrAward award = {(CrAwardKind)kind, i};
            int z = cd_find_zone(cd, award_start_zone(cd, award));
            if (z >= 0 && point_in_quad(cd->zone[z].poly, x, y) && award_eligible(s, cd, award))
                return award;
        }
    }
    return (CrAward){0};
}

int cr_award_start(CrAwardFlow *flow, const CareerState *s, const CareerData *cd, CrAward award)
{
    if (flow->page != CR_AWARD_IDLE || cr_award_zone(cd, award) < 0 ||
        !award_eligible(s, cd, award)) return 0;
    *flow = (CrAwardFlow){.award = award, .page = CR_AWARD_DRIVE};
    if (award.kind == CR_AWARD_DVD) flow->page = CR_AWARD_CONFIRM;
    else if (award.kind == CR_AWARD_MAGAZINE) flow->remaining = cd->magazine[award.index].invitation.seconds;
    else flow->remaining = cd->unique[award.index].invitation.seconds;
    return 1;
}

void cr_award_tick(CrAwardFlow *flow, const CareerState *s, const CareerData *cd, float x, float y, double dt)
{
    if (flow->page != CR_AWARD_DRIVE) return;
    if (dt > 0) flow->remaining -= dt;
    int z = cr_award_zone(cd, flow->award);
    if (flow->remaining <= 0 || z < 0 || !award_eligible(s, cd, flow->award)) {
        *flow = (CrAwardFlow){0};
        return;
    }
    if (point_in_quad(cd->zone[z].poly, x, y))
        flow->page = flow->award.kind == CR_AWARD_UNIQUE ? CR_AWARD_CHOOSE : CR_AWARD_CONFIRM;
}

/* Wheel archive and style of a rim part. NFSU_STYLEnn part names have no
 * geometry of that name in the wheel archives, so they are not selectable. */
static int unique_rim_style(uint32_t key, const char **brand)
{
    static const char *const brands[] = {"5ZIGEN", "ADVAN", "AVUS", "BBS", "DAVIN", "DONZ",
        "ENKEI", "FOXX", "GIANELLE", "GIOVANNA", "KAIZER", "KONIG", "LEXANI", "LOWENHART",
        "MOMO", "OASIS", "OZ", "RACINGHART", "ROTA", "SPINNER", "VOLK", "WELDWHEEL", "WORK"};
    for (unsigned b = 0; b < sizeof brands / sizeof brands[0]; b++)
        for (int style = 1; style < 100; style++) {
            char name[32];
            snprintf(name, sizeof name, "%s_STYLE%02d_15_23", brands[b], style);
            if (cd_hash(name) == key) {
                if (brand) *brand = brands[b];
                return style;
            }
        }
    return 0;
}

int cr_unique_choices(const CareerState *s, const CareerData *cd, int index,
                      CrUniqueChoice out[CR_UNIQUE_CHOICES])
{
    static const char *const perf[] = {"Weight Reduction", "Transmission", "Nitrous", "Engine",
        "Turbo", "Suspension", "Brakes", "ECU", "Tires", "Aerodynamics"};
    /* Retail performance category jump table at 0x502290. */
    static const uint8_t perf_category[] = {3, 7, 5, 2, 1, 0, 8, 6, 4, 9};
    if (index < 0 || index >= cd->nunique || s->active >= s->nowned) return 0;
    const CdUniqueOpportunity *row = &cd->unique[index];
    int count = 0;
    for (unsigned i = 0; i < sizeof row->categories; i++) {
        int category = row->categories[i];
        if (row->action == 2) {
            if (category < 1 || category > CD_PERF_CATS) continue;
            int slot = perf_category[category - 1];
            if (!(s->unique_perf[s->active] & (1u << slot)))
                out[count++] = (CrUniqueChoice){0, slot, perf[slot]};
            continue;
        }
        int slot, type;
        switch (category) {
        case 11: slot = type = 9; break;
        case 12: slot = type = 12; break;
        case 13: slot = 29; type = 28; break;
        case 22: slot = type = 6; break;
        case 62: slot = 64; type = 50; break;
        default: continue;
        }
        for (int j = 0; j < cd->nvisual_part && count < CR_UNIQUE_CHOICES; j++) {
            const CdVisualPart *part = &cd->visual_part[j];
            if (part->level != 4 || part->slot != type) continue;
            if (slot == 6 && !visual_widebody(cd, s->owned[s->active], part->key)) continue;
            if (slot == 9 && !visual_hood_style(s->owned[s->active], part)) continue;
            if (slot == 64 && part->variant != 24) continue;
            if (slot == 29 && !unique_rim_style(part->key, NULL)) continue;
            if (slot == 12 && (part->family != cd_spoiler_family(cd, s->owned[s->active]) ||
                              !visual_model_library(part, 12))) continue;
            out[count++] = (CrUniqueChoice){part->key, slot, part->name};
        }
    }
    return count;
}

int cr_award_confirm(CrAwardFlow *flow, CareerState *s, const CareerData *cd, int choice)
{
    CrAward award = flow->award;
    if (!award_eligible(s, cd, award)) return 0;
    if (flow->page == CR_AWARD_CHOOSE && award.kind == CR_AWARD_UNIQUE) {
        CrUniqueChoice choices[CR_UNIQUE_CHOICES];
        int count = cr_unique_choices(s, cd, award.index, choices);
        if (choice < 0 || choice >= count) return 0;
        int i = 0;
        while (i < CD_UNIQUE_OPPORTUNITIES && s->unique_done[i]) i++;
        if (i == CD_UNIQUE_OPPORTUNITIES) return 0;
        CrUniqueChoice selected = choices[choice];
        if (cd->unique[award.index].action == 2) s->unique_perf[s->active] |= 1u << selected.slot;
        else if (selected.slot == 64) s->vinyl[s->active][0] = (CrVinyl){.design = selected.key};
        else if (selected.slot == 29) {
            GarageConfig *cfg = &s->config[s->active];
            const char *brand = "NFSU";
            s->extra_visual[s->active][31] = 0;
            cfg->rim_id = 0;
            cfg->rim_style = unique_rim_style(selected.key, &brand);
            snprintf(cfg->rim_brand, sizeof cfg->rim_brand, "%s", brand);
        } else s->extra_visual[s->active][selected.slot] = selected.key;
        s->unique_done[i] = cd->unique[award.index].invitation.event_hash;
        cr_covers_sync(s, cd);
        *flow = (CrAwardFlow){0};
        return 1;
    }
    if (award.kind != CR_AWARD_MAGAZINE && award.kind != CR_AWARD_DVD) return 0;
    if (flow->page == CR_AWARD_CONFIRM && cr_award_has_preview(cd, award)) {
        flow->page = CR_AWARD_PREVIEW;
        return 1;
    }
    if (flow->page != CR_AWARD_CONFIRM && flow->page != CR_AWARD_PREVIEW) return 0;
    int base;
    if (award.kind == CR_AWARD_MAGAZINE) {
        const CdMagazine *row = &cd->magazine[award.index];
        int slot = cr_mag_index(row->stage, row->wins);
        if (slot < 0) return 0;
        s->mag_mask |= 1u << slot;
        base = row->photo_cash;
    } else {
        s->dvd_mask |= 1u << award.index;
        base = cd->dvd_cash[award.index];
    }
    flow->cash = cover_cash(cd, s->stage, base, cr_visual_points(s, cd));
    s->bank += flow->cash;
    flow->page = CR_AWARD_REWARD;
    advance(s, cd);
    return 1;
}

int cr_mag_won(const CareerState *s, int i) { return s && i >= 0 && i < CR_MAG_COVERS ? (int)((s->mag_mask >> i) & 1u) : 0; }
int cr_dvd_won(const CareerState *s, int i) { return s && i >= 0 && i < CR_DVD_COVERS ? (int)((s->dvd_mask >> i) & 1u) : 0; }
int cr_mag_count(const CareerState *s) { int i, n = 0; if (s) for (i = 0; i < CR_MAG_COVERS; i++) n += cr_mag_won(s, i); return n; }
int cr_dvd_count(const CareerState *s) { int i, n = 0; if (s) for (i = 0; i < CR_DVD_COVERS; i++) n += cr_dvd_won(s, i); return n; }

int cr_dvd_cap_stage(const CareerData *cd, int stage)
{
    if (cd && stage > 0)
        for (int i = CR_DVD_COVERS - 1; i >= 0; i--)
            if (cd->dvd_stage[i] == stage) return i + 1;
    return 0;
}

int cr_dvd_covers_met(const CareerState *s, const CareerData *cd, int stage)
{
    if (!s || !cd || stage <= 0) return 1;
    for (int i = 0; i < CR_DVD_COVERS; i++)
        if (cd->dvd_stage[i] == stage && (cd->dvd_required & (1u << i)) && !cr_dvd_won(s, i))
            return 0;
    return 1;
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
    s->sms[s->nsms].hash = hash; s->sms[s->nsms].read = read != 0;
    s->sms[s->nsms++].deleted = 0;
    return 1;
}
int cr_sms_read(CareerState *s, uint32_t hash)
{
    if (!s) return 0;
    for (int i = 0; i < s->nsms; i++) if (s->sms[i].hash == hash && !s->sms[i].deleted) { s->sms[i].read = 1; return 1; }
    return 0;
}
int cr_sms_delete(CareerState *s, uint32_t hash)
{
    if (!s) return 0;
    for (int i = 0; i < s->nsms; i++) if (s->sms[i].hash == hash && !s->sms[i].deleted) {
        s->sms[i].read = 1; s->sms[i].deleted = 1; return 1;
    }
    return 0;
}
int cr_sms_unread(const CareerState *s)
{
    int n = 0;
    if (s) for (int i = 0; i < s->nsms; i++) n += !s->sms[i].read;
    return n;
}
/* Message triggers 12, 10 and 9 count the world, URL and sponsor wins of the stage in the upper half of the
 * argument (0x501370); the part tables are not consulted. */
static int sms_condition(const CareerState *s, const CareerData *cd, int i, int shop, double elapsed, int migrate)
{
    const CdSms *m = &cd->sms[i];
    if (m->kind == CD_SMS_TIP) return 0; /* collected at its world locator */
    if ((m->trigger == 12 || m->trigger == 10 || m->trigger == 9) && CD_SMS_ARG_HI(m->arg) > 0) {
        int cat = m->trigger == 12 ? CD_CAT_WORLD : m->trigger == 10 ? CD_CAT_URL : CD_CAT_SPONSOR;
        return count_wins(s, cd, CD_SMS_ARG_HI(m->arg), cat) >= CD_SMS_ARG_LO(m->arg);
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

const uint8_t (*cr_physics_tuning(const CareerState *s))[41]
{
    return s && s->active < s->nowned && s->active < CR_MAX_OWNED ? s->tuning[s->active] : NULL;
}

int cr_event_tuning_slot(int event_type)
{
    static const uint8_t slots[6] = {0, 0, 3, 0, 1, 2};
    return event_type >= 0 && event_type < 6 ? slots[event_type] : 0;
}
