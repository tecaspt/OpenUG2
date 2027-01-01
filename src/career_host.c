/* career_host.c -- see career_host.h. */
#include "career_host.h"
#include "world_tips.h"
#include "settings.h"
#include "decal_shop.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

unsigned ch_tuning_slot(const CareerHost *ch)
{
    if (!ch || !ch->active || ch->race < 0 || ch->race >= ch->cd.nrace) return 0;
    return cr_race_tuning_slot(ch->cd.race[ch->race].type);
}

/* Same legend mapping as hud_host_event_variant (hud_host_map.h). race.h is not included because its static
 * helpers trip -Wunused-function here; the kind values are N2_RACE_* (race.h): CIRCUIT 1, SPRINT 2, DRAG 3, DRIFT 4,
 * STREETX 5, URL 6. */
static unsigned char ch_variant(int kind)
{
    if (kind == 1) return 0;                 /* circuit */
    if (kind >= 2 && kind <= 6) return (unsigned char)kind;
    return 7;
}

static const GcEvent *ch_event(const CareerHost *ch, int id)
{
    if (!ch->cat) return NULL;
    for (int i = 0; i < ch->cat->nev; i++) if (ch->cat->ev[i].id == id) return &ch->cat->ev[i];
    return NULL;
}

/* Installed cars: the catalogue's non-traffic cars (read at call time so catalogue build order does not matter). */
static int inst_list(const CareerHost *ch, const char **p)
{
    int n = 0;
    if (!ch->cat) return 0;
    for (int i = 0; i < ch->cat->ncar && n < CH_MAX_INST; i++)
        if (!ch->cat->car[i].traffic && ch->cat->car[i].name[0]) p[n++] = ch->cat->car[i].name;
    return n;
}

/* [inferred] minimap legend variant of a shop type (hud_minimap.h HMI_SHOP 0 car lot .. 4 interiors) */
static unsigned char shop_variant(int type)
{
    switch (type) {
    case CD_SHOP_PAINT: return 1;
    case CD_SHOP_PERF: return 2;
    case CD_SHOP_BODY: return 3;
    case CD_SHOP_SPECIALTY: case CD_SHOP_UNIQUES: return 4;
    default: return 0;   /* car lot, crib */
    }
}

static void zone_centre(const CdZone *z, float *x, float *y)
{
    *x = 0.25f * (z->poly[0][0] + z->poly[1][0] + z->poly[2][0] + z->poly[3][0]);
    *y = 0.25f * (z->poly[0][1] + z->poly[1][1] + z->poly[2][1] + z->poly[3][1]);
}

int ch_init(CareerHost *ch, const char *dataroot, const GameCatalog *cat)
{
    if (!ch) return 0;
    memset(ch, 0, sizeof *ch);
    /* Every shop-index field's empty value is -1, not the 0 memset leaves: 0 is a real shop (index 0 would be a
     * valid lot/crib), so leaving place_shop at 0 would arm a placement on the very first hand-over. */
    ch->race = -1; ch->cat = cat; ch->at_shop = -1; ch->place_shop = -1;
    if (dataroot) snprintf(ch->dataroot, sizeof ch->dataroot, "%s", dataroot);
    if (!dataroot || !cd_load(&ch->cd, dataroot)) {
        snprintf(ch->last, sizeof ch->last, "career data unavailable: %s", ch->cd.error[0] ? ch->cd.error : "no data root");
        return 0;
    }
    ch->loaded = 1;
    snprintf(ch->last, sizeof ch->last, "career data: %d races, %d stages, %d zones, %d shops, %d car unlocks",
             ch->cd.nrace, ch->cd.nstage, ch->cd.nzone, ch->cd.nshop, ch->cd.nunlock);
    return 1;
}

/* [inferred] The opening cinematic of a new career is the first story scene (docs/parity/M6-CAREER.md "Career start
 * sequence"). VP6 playback is milestone M3, so this hook only reports which MOVIES/<name>_en.vp6 retail plays. */
void career_intro_movie(const char *name)
{
    printf("career: intro movie %s (not played)\n", name && name[0] ? name : CH_INTRO_MOVIE);
}

static int ch_save_state(CareerHost *ch, const CareerState *state)
{
    int rc = cr_save_file(ch->root, ch->profile, state);
    if (rc != ST_OK) {
        snprintf(ch->last, sizeof ch->last, "career: save failed (%d) for profile %s", rc, ch->profile);
        fprintf(stderr, "%s\n", ch->last);
    }
    return rc == ST_OK;
}

static int ch_save(CareerHost *ch)
{
    return ch_save_state(ch, &ch->st);
}

static void free_roam_launch(const char *car, GfLaunch *out)
{
    memset(out, 0, sizeof *out);
    out->free_run = 1;
    snprintf(out->track, sizeof out->track, "%s", CH_CITY_TRACK);
    snprintf(out->car, sizeof out->car, "%s", car ? car : "");
}

/* Car lot the player is at: at_shop when it is a car lot; else the lot that resolves the current objective (Stage 0:
 * CC_CAR_LOT_1); else the first open car lot. -1 when none. */
static int lot_shop(const CareerHost *ch)
{
    const CareerData *cd = &ch->cd;
    if (ch->at_shop >= 0 && ch->at_shop < cd->nshop && cd->shop[ch->at_shop].type == CD_SHOP_CAR_LOT) return ch->at_shop;
    int ob = cr_objective(&ch->st, cd);
    if (ob >= 0) {
        int sh = cd_find_shop(cd, cd->race[ob].shop_hash);
        if (sh >= 0 && cd->shop[sh].type == CD_SHOP_CAR_LOT) return sh;
    }
    for (int i = 0; i < cd->nshop; i++) if (cd->shop[i].type == CD_SHOP_CAR_LOT && cr_shop_open(&ch->st, cd, i)) return i;
    return -1;
}

/* The pending spawn is the hand-over pose cr_intro_park names (marker or fallback). */
static int is_park_pose(const CareerHost *ch)
{
    float p[4];
    cr_intro_park(&ch->cd, p);
    return ch->spawn[0] == p[0] && ch->spawn[1] == p[1];
}

static int crib_shop(const CareerHost *ch)
{
    const CareerData *cd = &ch->cd;
    if (ch->at_shop >= 0 && ch->at_shop < cd->nshop && cd->shop[ch->at_shop].type == CD_SHOP_CRIB) return ch->at_shop;
    for (int i = 0; i < cd->nshop; i++) if (cd->shop[i].type == CD_SHOP_CRIB) return i;
    return -1;
}

/* Pending spawn + saved pose at the shop's marker (falls back to its zone centre with z/heading 0). 1 when set. */
static int spawn_at_shop(CareerHost *ch, int shop)
{
    if (shop < 0 || shop >= ch->cd.nshop) return 0;
    int m = cd_find_marker(&ch->cd, ch->cd.shop[shop].hash);
    if (m >= 0) {
        const CdMarker *k = &ch->cd.marker[m];
        ch->spawn[0] = k->x; ch->spawn[1] = k->y; ch->spawn[2] = k->z; ch->spawn[3] = k->heading;
    } else {
        int z = cd_find_zone(&ch->cd, ch->cd.shop[shop].zone_hash);
        if (z < 0) return 0;
        zone_centre(&ch->cd.zone[z], &ch->spawn[0], &ch->spawn[1]);
        ch->spawn[2] = ch->spawn[3] = 0.0f;
    }
    memcpy(ch->st.pose, ch->spawn, sizeof ch->st.pose);
    ch->spawn_valid = 1;
    return 1;
}

void ch_relocate_open(CareerHost *ch, float sp[4])
{
    if (ch->st.stage < 1 || !spawn_at_shop(ch, crib_shop(ch))) {
        cr_intro_park(&ch->cd, ch->spawn);
        memcpy(ch->st.pose, ch->spawn, sizeof ch->st.pose);
    }
    ch->spawn_valid = 0;   /* taken by the caller */
    memcpy(sp, ch->spawn, sizeof ch->spawn);
}

int ch_begin(CareerHost *ch, int new_career, const char *root, const char *profile, const char *car, GfLaunch *out)
{
    if (!ch || !ch->loaded || !root || !profile || !out) return CH_BEGIN_FAIL;
    /* A failed start must not leave the previous session active under a new name. */
    ch->active = 0;
    ch->suspend_save_pending = 0;
    snprintf(ch->root, sizeof ch->root, "%s", root);
    snprintf(ch->profile, sizeof ch->profile, "%s", profile);
    ch->sms_elapsed = 0;
    ch->race = -1; ch->resolved = 0; ch->spawn_valid = 0; ch->at_shop = -1;
    ch->intro_lot_open = 0; ch->lot_pending = 0; ch->post_intro_shown = 0; ch->airport_start = 0;
    ch->loaded_pose = 0;
    ch->first_msg_armed = 0;   /* re-armed below, once per career start, by ch_first_message's own gate */
    ch->first_msg_seen = 0;
    ch->place_shop = -1;   /* a fresh career starts with no armed placement (0 would be a real shop) */
    int ret = CH_BEGIN_ROAM;
    char intro_car[32];
    intro_car[0] = 0;
    if (new_career) {
        /* Retail opens a new career with the story movie, then a scripted drive in a preset car, and puts the
         * player at the opening's location afterwards (docs/parity/M6-CAREER.md "Career start sequence"). */
        const char *inst[CH_MAX_INST];
        int n = inst_list(ch, inst);
        cr_new_stage0(&ch->st, &ch->cd, cr_region_pick(&ch->cd, inst, n));
        if (!ch->no_prologue) career_intro_movie(CH_INTRO_MOVIE);   /* the default path plays the real movies (main.c) */
        intro_car[0] = 0;
        ret = ch_intro_start(ch, inst, n, out, intro_car);
        if (ret == CH_BEGIN_INTRO && ch->no_prologue) {
            /* Owner order: movie, then straight to the airport in the loaned car; the scripted drive is not played. */
            ch->intro = 0; ch->race = -1; ch->resolved = 1;
            ret = CH_BEGIN_LOT;
            ch->airport_start = intro_car[0] != 0;
        }
        if (ret != CH_BEGIN_INTRO) {   /* no prologue in this data set: the retail post-prologue spawn, lot still to buy from */
            ret = CH_BEGIN_LOT;
            if (intro_car[0]) {
                /* The drive itself could not launch (its track is not in the catalogue) but its car is
                 * installed, so the retail post-prologue state stands: the career owns that car. */
                cr_new_intro(&ch->st, &ch->cd, intro_car, ch->st.region);
                ret = CH_BEGIN_ROAM;
                cr_intro_spawn(&ch->cd, ch->cd.zone, ch->cd.nzone, ch->st.pose);
                memcpy(ch->spawn, ch->st.pose, sizeof ch->spawn);
                ch->spawn_valid = 1;
            }
            free_roam_launch(ch->airport_start ? intro_car : car, out);   /* the loaned car, as the hand-over launches it */
            if (!ch_save(ch)) return CH_BEGIN_FAIL;
        } else if (!ch_save(ch)) {
            /* The prologue launch is live but the Stage-0 save failed: keep playing the sequence; the save is
             * retried when it ends. [inferred] A lost save here costs the sequence nothing. */
            fprintf(stderr, "career: prologue running without a save\n");
        }
    } else {
        int rc = cr_load_file(root, profile, &ch->st);
        if (rc != ST_OK || !ch->st.started) {
            snprintf(ch->last, sizeof ch->last, "career: no saved career to continue (%d)", rc);
            return CH_BEGIN_FAIL;
        }
        /* A save written at the start of the sequence (no car yet) resumes at the hand-over spot, the retail one after
         * the opening; anything else resumes where the player left the car. */
        int pre_intro = ch->st.stage == 0 && ch->st.nowned == 0 && !ch->st.intro_done;
        if (pre_intro) {
            char lent[32] = "";
            char pose_name[24] = "derived corner";
            int ob = cr_objective(&ch->st, &ch->cd), shop = ob >= 0 ? cd_find_shop(&ch->cd, ch->cd.race[ob].shop_hash) : -1;

            if (!cr_intro_spawn(&ch->cd, ch->cd.zone, ch->cd.nzone, ch->spawn)) {
                ch->spawn[0] = ch->spawn[1] = ch->spawn[2] = ch->spawn[3] = 0.0f;
                snprintf(pose_name, sizeof pose_name, "unknown");
            } else if (is_park_pose(ch)) {
                snprintf(pose_name, sizeof pose_name, "airport car park");
            }
            ch->spawn_valid = 1;
            /* The drive was cut short before the hand-over could run, so Continue picks the sequence up at that
             * step: the same line it would have printed, from the same numbers. It has to be the host that says
             * it - the save already has the scripted car as the one being driven, so by here nothing else in the
             * program knows the prologue ever happened. [inferred: retail order] The loan is announced before the
             * instruction that follows it (cr_sms_deliver below, and ch_post_intro on the live path). */
            {
                /* The preset row is the last word on which car the prologue ran in; the save's own `car` is
                 * what the state already carries when that row is gone from this data set. */
                int lot = cr_intro_lot(&ch->st, &ch->cd);
                int pp = lot >= 0 ? cd_find_preset(&ch->cd, ch->cd.race[lot].preset_hash) : -1;
                const CdPreset *pr = pp >= 0 ? &ch->cd.preset[pp] : NULL;
                if (pr && pr->car[0]) snprintf(lent, sizeof lent, "%s", pr->car);
                else if (ch->st.car[0]) snprintf(lent, sizeof lent, "%s", ch->st.car);
            }
            {
                int head = snprintf(ch->last, sizeof ch->last,
                                    "career: prologue done, car %s (lent), spawn %s (%.1f %.1f head %.2f)",
                                    lent[0] ? lent : "?", pose_name, ch->spawn[0], ch->spawn[1], ch->spawn[3]);
                if (head > 0 && (size_t)head < sizeof ch->last)
                    snprintf(ch->last + head, sizeof ch->last - (size_t)head, ", %s next, stage %d",
                             shop >= 0 ? ch->cd.shop[shop].name : "no objective shop", ch->st.stage);
            }
            /* Continue has to announce the loan before the instruction that follows it, so the sequence is said
               once rather than twice: this prints it and cr_sms_deliver below has no new message to queue. */
            /* The armed placement lands on top of that derived pose, exactly as it does on the live hand-over. */
            ch_apply_place_shop(ch);
            printf("%s\n", ch->last);
            ch->post_intro_shown = 1;
        } else if (ch->st.pose[0] != 0.0f || ch->st.pose[1] != 0.0f) {
            memcpy(ch->spawn, ch->st.pose, sizeof ch->spawn); ch->spawn_valid = 1;
            ch->loaded_pose = 1;
        }
        if (ch->st.car[0]) car = ch->st.car;   /* [inferred] continue in the career car */
        cr_advance(&ch->st, &ch->cd);          /* a stage that the present rules call complete ends at once */
        if (ch->st.stage == 0 && ch->st.nowned == 0) ret = CH_BEGIN_LOT;   /* Stage 0 car not chosen yet */
    }
    int migrate = ch->st.covers_migrate || !ch->st.sms_ready;
    if (!ch->st.sms_ready) cr_sms_deliver(&ch->st, &ch->cd, -1, 0, 1);
    if (migrate) {
        cr_covers_sync(&ch->st, &ch->cd);
        if (!ch_save(ch)) return CH_BEGIN_FAIL;
    }
    /* Task CH: retail does not wait for a key here - the first message opens by itself over the dimmed airport
     * scene, the moment the loan is handed over. Armed once per career start, on whichever path reached the
     * hand-over: the fresh career whose prologue is still to run, the no-prologue opening that lands at the
     * airport directly, and the Continue that resumes at the hand-over spot (its pre_intro branch above). A
     * career that already owns a car is well past that sequence and gets nothing armed. main.c consumes the arm
     * when the mailbox really opens, so an opening interrupted before it - a quit to Main - still owes it. */
    ch->first_msg_armed = !new_career && ch->st.nowned > 0 ? 0 : 1;
    int sponsor = cr_sponsor_current(&ch->st, &ch->cd);
    if (sponsor >= 0) printf("career: sponsor restored %s stage %d bank %lld\n",
        ch->cd.sponsor[sponsor].name, ch->st.stage, (long long)ch->st.bank);
    ch->active = 1;
    if (ret != CH_BEGIN_INTRO) free_roam_launch(ch->airport_start ? intro_car : car, out);
    /* The prologue fallback already placed the career at the hand-over spot; only a career with no spawn at all
     * is parked on the lot marker (that is the pre-task-AX behaviour the tests still check). */
    if (ret == CH_BEGIN_LOT && !ch->spawn_valid) {
        ch->at_shop = lot_shop(ch);
        spawn_at_shop(ch, ch->at_shop);
    }
    int nav[CD_MAX_RACES];
    /* The prologue launch line that ch_intro_start wrote is the one that names the drive (the race row, its
     * event, the car the preset names), and nothing else says the sequence started - so it is carried through
     * the [inferred] summary below rather than overwritten. One line each, in sequence order. */
    char intro_line[sizeof ch->last];
    intro_line[0] = 0;
    if (ret == CH_BEGIN_INTRO) snprintf(intro_line, sizeof intro_line, "%s", ch->last);
    snprintf(ch->last, sizeof ch->last, "career: %s stage %d bank %lld rep %u, %d events available, region %c%s",
             new_career ? "new" : "continue", ch->st.stage, (long long)ch->st.bank, ch->st.rep,
             cr_list(&ch->st, &ch->cd, nav, CD_MAX_RACES), ch->st.region < 2 ? 'A' + ch->st.region : '?',
             ret == CH_BEGIN_LOT ? ", car lot" : ret == CH_BEGIN_INTRO ? ", prologue" : "");
    if (intro_line[0]) printf("%s\n", intro_line);
    fflush(stdout);
    return ret;
}

int ch_intro_pending(const CareerHost *ch) { return ch && ch->intro == CH_BEGIN_INTRO; }

/* The scripted drive: [data] the race's preset row names the car (DDAY_PLAYER_CAR = 350Z), the race itself is
 * Stage 0's hidden scripted circuit ([data] STAGE_0_CIRCUIT_0, event 4011). Fills out as ch_engage does. */
int ch_intro_start(CareerHost *ch, const char *const *inst, int n, GfLaunch *out, char car_out[32])
{
    const CareerData *cd;
    const GcEvent *ev;
    char car[32];
    int r, lot;
    if (car_out) car_out[0] = 0;
    if (!ch || !ch->loaded || !out) return CH_BEGIN_FAIL;
    cd = &ch->cd;
    r = cr_intro_race(&ch->st, cd);
    lot = cr_intro_lot(&ch->st, cd);
    if (r < 0 || !cd->race[r].nheat || !cr_intro_car(cd, lot, &cd->race[r], inst, n, car)) return CH_BEGIN_LOT;
    if (car_out) snprintf(car_out, 32, "%s", car);   /* the named car, even when the track is missing */
    ev = ch_event(ch, cd->race[r].heat[0].track);
    if (!ev) return CH_BEGIN_LOT;
    memset(out, 0, sizeof *out);
    out->event_id = ev->id;
    snprintf(out->track, sizeof out->track, "STREAM%s", ev->region);
    snprintf(out->car, sizeof out->car, "%s", car);
    out->laps = cd->race[r].heat[0].laps;
    out->difficulty = 1;                       /* placeholder: the host applies the Career Difficulty option */
    ch->race = r; ch->resolved = 0; ch->intro = CH_BEGIN_INTRO;
    snprintf(ch->last, sizeof ch->last, "career: prologue %s (event %d, %s, car %s)",
             cd->race[r].name, ev->id, out->track, car);
    /* Gate specs grep these lines while stdout is a pipe: flush at the source, so every caller
       (the ch_begin success print, ch_status, the continue path) lands in the log in order. */
    fflush(stdout);
    return CH_BEGIN_INTRO;
}

/* The hand-over: the state the prologue leaves behind (cr_new_intro), the scene retail plays at that moment
 * (career_intro_movie, which M3 will play), and the pose it leaves the player in (cr_intro_spawn). */
static int ch_finish_intro(CareerHost *ch, GfLaunch *out, int save)
{
    const char *inst[CH_MAX_INST];
    int n, r = ch->race, stage = ch->st.stage, lot;
    char car[32];
    if (!ch || !ch->loaded || !ch->active || !out || !ch_intro_pending(ch) || r < 0 || r >= ch->cd.nrace) return 0;
    car[0] = 0;
    n = inst_list(ch, inst);
    lot = cr_intro_lot(&ch->st, &ch->cd);
    if (!cr_intro_car(&ch->cd, lot, &ch->cd.race[r], inst, n, car)) {
        /* The scripted car is no longer installed (a catalogue that changed mid-run): drop the sequence and let
         * the ordinary Stage-0 flow (the car lot) take the career from here. */
        const CdPreset *pr = NULL;
        uint32_t ph = ch->cd.race[r].preset_hash;
        int pp;

        if (!ph && lot >= 0) ph = ch->cd.race[lot].preset_hash;
        pp = ph ? cd_find_preset(&ch->cd, ph) : -1;
        if (pp >= 0) pr = &ch->cd.preset[pp];
        ch->intro = 0; ch->race = -1; ch->resolved = 1;
        snprintf(ch->last, sizeof ch->last, "career: prologue skipped, car %s not installed",
                 pr && pr->car[0] ? pr->car : "?");
        return 0;
    }
    /* [inferred: retail order] The drive ends, then Rachel's airport scene plays, and only then is the player
     * left in the car park. Playback is milestone M3, so this names the scene and moves on. */
    /* Scene05 is not an airport movie: it is the car lot shop record's (+0x20), played at the first lot visit. */
    cr_new_intro(&ch->st, &ch->cd, car, ch->st.region);
    cr_intro_spawn(&ch->cd, ch->cd.zone, ch->cd.nzone, ch->st.pose);
    memcpy(ch->spawn, ch->st.pose, sizeof ch->spawn);
    ch->spawn_valid = 1;
    ch->intro = 0; ch->race = -1; ch->resolved = 1; ch->at_shop = -1;
    free_roam_launch(car, out);
    /* The hand-over pose is also the saved pose: a Continue has to resume in that car park, not at whatever grid
     * slot the drive left behind. */
    memcpy(ch->st.pose, ch->spawn, sizeof ch->st.pose);
    if(save)ch_save(ch);
    /* The hand-over leaves the player in the loaned car in the airport car park, in free roam, with the car lot
     * as the objective (docs/parity/M6-CAREER.md, "The hand-over: the loaned 350Z"); the lot screen is not opened
     * from there - the lot is ~3 km away. It is owed only to a player who is really at a lot: the developer's
     * word (--career-dev, armed by main.c through ch->intro_lot_open) or a --career-place-shop placement on
     * top of the hand-over, which moves the car to a shop marker. ch->lot_pending is consumed by main.c once the
     * free-roam launch is live. A step that armed placement while the drive was still running is placed here,
     * once, on top of the pose the hand-over just derived - the only thing the flag moves is the car. */
    {
        int placed = ch_apply_place_shop(ch);
        if (ch->intro_lot_open || ch->dev_auto || placed) { ch->intro_lot_open = 0; ch->lot_pending = 1; }
    }
    /* Names where the player was left, and names the car as lent: it is what the player drives but not what
     * the player owns, and the objective that follows is the car lot where the loan is handed back for a
     * starter car of their own. The scene hook above already logged itself, so the log reads movie, hand-over,
     * then - only after the hand-over - whatever the career sends next (ch_post_intro). */
    {
        const char *where = "derived corner";
        int ob = cr_objective(&ch->st, &ch->cd), shop = ob >= 0 ? cd_find_shop(&ch->cd, ch->cd.race[ob].shop_hash) : -1;

        if (is_park_pose(ch)) where = "airport car park";
        /* Built in place, at ch->last's own size: every variable piece is short (a car folder, a place name, a
         * shop name) but the line names three of them, so it is composed once and its length is checked rather
         * than trusted - a cut tail would hide the objective the player is meant to drive to. */
        {
            int head = snprintf(ch->last, sizeof ch->last,
                                "career: prologue done, car %s (lent), spawn %s (%.1f %.1f head %.2f)",
                                car, where, ch->spawn[0], ch->spawn[1], ch->spawn[3]);
            if (head > 0 && (size_t)head < sizeof ch->last)
                snprintf(ch->last + head, sizeof ch->last - (size_t)head, ", %s next, stage %d",
                         shop >= 0 ? ch->cd.shop[shop].name : "no objective shop", stage);
        }
    }
    return 1;
}
int ch_intro_finish(CareerHost *ch, GfLaunch *out){return ch_finish_intro(ch,out,1);}
int ch_intro_finish_deferred(CareerHost *ch, GfLaunch *out){return ch_finish_intro(ch,out,0);}

int ch_post_intro(CareerHost *ch, char to[32])
{
    /* The first thing the retail hand-over does is tell the player where to drive. Until the SMS queue exists,
     * this names the objective that message has to announce - the same car-lot row the GPS arrow points at -
     * rather than inventing a message id, and it says it once per career start (the Continue path has already
     * said it from ch_begin). Returns 0 when there is nothing left to announce, so a caller can say so honestly
     * instead of printing a fixed line. */
    int ob, shop;
    if (to) to[0] = 0;
    if (!ch || !ch->loaded || !ch->active || !to) return 0;
    if (ch->intro || ch->post_intro_shown) return 0;   /* not handed over yet, or already announced */
    ob = cr_objective(&ch->st, &ch->cd);
    if (ob < 0 || !ch->cd.race[ob].shop_hash) return 0;
    shop = cd_find_shop(&ch->cd, ch->cd.race[ob].shop_hash);
    if (shop < 0) return 0;
    snprintf(to, 32, "%s", ch->cd.shop[shop].name);
    ch->post_intro_shown = 1;
    return 1;
}

int ch_first_message(CareerHost *ch, char to[40], uint32_t *hash_out)
{
    /* Retail explicitly resolves SMS_INSTRUCTION at 0x534322. */
    if (to) to[0] = 0;
    if (hash_out) *hash_out = 0;
    if (!ch || !ch->loaded || !ch->active || !to || !ch->first_msg_armed) return 0;
    uint32_t instruction=cd_hash("SMS_INSTRUCTION");
    if (cd_find_sms(&ch->cd,instruction)<0) return 0;
    cr_sms_receive(&ch->st,instruction,0);
    for (int i = 0; i < ch->st.nsms; i++) {
        if (ch->st.sms[i].read || ch->st.sms[i].hash != instruction) continue;
        int at = cd_find_sms(&ch->cd, ch->st.sms[i].hash);
        if (at < 0) continue;   /* not in this data set: nothing to show */
        snprintf(to, 40, "%s", ch->cd.sms[at].name);
        if (hash_out) *hash_out = ch->st.sms[i].hash;
        return 1;
    }
    return 0;
}

void ch_first_message_shown(CareerHost *ch)
{
    if (!ch) return;
    ch->first_msg_seen = 1;
    ch->first_msg_armed = 0;
}

int ch_zone(const CareerHost *ch, float x, float y, float kmh)
{
    if (!ch || !ch->active || ch->race >= 0 || fabsf(kmh) > CH_ENGAGE_KMH) return -1;
    return cr_zone_hit(&ch->st, &ch->cd, x, y);
}

int ch_shop_by_name(const CareerHost *ch, const char *name)
{
    if (!ch || !ch->loaded || !name || !name[0]) return -1;
    return cd_find_shop(&ch->cd, cd_hash(name));
}

int ch_place_at_shop(CareerHost *ch, int shop)
{
    if (!ch || !ch->loaded || !ch->active || shop < 0 || shop >= ch->cd.nshop) return 0;
    /* Armed, not applied: a step that asks for placement is usually still inside the scripted drive, and moving
     * the saved pose now would be moved straight back by the hand-over a moment later. The marker is resolved
     * here, where a bad name can still be reported, and the pose is written by ch_apply_place_shop. */
    if (!cd_find_marker(&ch->cd, ch->cd.shop[shop].hash) &&
        cd_find_zone(&ch->cd, ch->cd.shop[shop].zone_hash) < 0) return 0;
    ch->place_shop = shop;
    printf("career-dev: placement armed for shop %s\n", ch->cd.shop[shop].name);
    return 1;
}

int ch_apply_place_shop(CareerHost *ch)
{
    if (!ch || ch->place_shop < 0 || ch->place_shop >= ch->cd.nshop) return 0;
    int shop = ch->place_shop;
    ch->place_shop = -1;
    /* Deliberately not ch->at_shop: that field means "the player is standing in this shop", which is what arms lot
     * entry and the shop prompts. Being placed near one is not being in one, so a caller that uses this still has to
     * drive onto the lot and answer the retail question itself. */
    if (!spawn_at_shop(ch, shop)) return 0;
    printf("career-dev: placed at shop %s (%.1f %.1f)\n", ch->cd.shop[shop].name, ch->spawn[0], ch->spawn[1]);
    return 1;
}

int ch_engage(CareerHost *ch, float x, float y, float z, float heading, float kmh, const char *car, GfLaunch *out)
{
    int r = ch_zone(ch, x, y, kmh);
    if (r < 0 || !out) return -1;
    const CdRace *race = &ch->cd.race[r];
    if (race->nheat < 1) return -1;
    const GcEvent *ev = ch_event(ch, race->heat[0].track);
    if (!ev) {
        snprintf(ch->last, sizeof ch->last, "career: event %u of %s is not in the catalogue", race->heat[0].track, race->name);
        return -1;
    }
    memset(out, 0, sizeof *out);
    out->event_id = ev->id;
    snprintf(out->track, sizeof out->track, "STREAM%s", ev->region);
    snprintf(out->car, sizeof out->car, "%s", car ? car : "");
    out->laps = race->heat[0].laps;   /* 0 lets the host keep the event default */
    out->difficulty = 1;              /* placeholder: the host applies the Career Difficulty option */
    ch->st.pose[0] = x; ch->st.pose[1] = y; ch->st.pose[2] = z; ch->st.pose[3] = heading;
    if (car && car[0]) snprintf(ch->st.car, sizeof ch->st.car, "%s", car);
    ch->race = r; ch->resolved = 0;
    snprintf(ch->last, sizeof ch->last, "career: engage %s (event %d, %s, %d heat(s))",
             race->name, ev->id, out->track, race->nheat);
    return r;
}

static int ch_apply_result(CareerHost *ch, CrResult res, int save)
{
    if (!ch || !ch->active || ch->race < 0 || ch->resolved) return 0;
    res.race_hash = ch->cd.race[ch->race].name_hash;
    memset(&ch->outcome, 0, sizeof ch->outcome);
    if (!cr_apply(&ch->st, &ch->cd, &res, NULL, NULL, &ch->outcome)) return 0;
    ch->resolved = 1;
    /* The prologue drive is the one race whose result is not the end of the matter: it is still waiting for its
     * hand-over. The hand-over owes a must-buy lot back only when the developer ended the drive on the drive's
     * own tick (--career-dev, which automates the whole opening and never steers to the lot). A hand-ended drive
     * (--career-end-drive) or a real finish leaves the lot to the player's own keys, so the caller says which by
     * arming ch->intro_lot_open before this call; a genuine race out is never confused with the dev cut. */
    if(save)ch_save(ch);
    snprintf(ch->last, sizeof ch->last, "career: %s place %d%s +%d cash +%d rep -> bank %lld rep %u stage %d%s",
             ch->cd.race[ch->race].name, res.place, res.failed ? " (failed)" : res.aborted ? " (aborted)" : "",
             ch->outcome.reward.cash, ch->outcome.reward.rep, (long long)ch->st.bank, ch->st.rep, ch->st.stage,
             ch->outcome.stage_after != ch->outcome.stage_before ? " (stage complete)" : "");
    return 1;
}
int ch_on_result(CareerHost *ch, CrResult res){return ch_apply_result(ch,res,1);}
int ch_on_result_deferred(CareerHost *ch, CrResult res){return ch_apply_result(ch,res,0);}

int32_t ch_on_outrun(CareerHost *ch, int won)
{
    if (!ch || !ch->active || ch->race >= 0 || !ch->st.intro_done) return 0;
    CareerState before = ch->st;
    int32_t delta = cr_apply_outrun(&ch->st, &ch->cd, won);
    if ((delta || won || ch->st.nsms != before.nsms ||
         ch->st.outrun_result_seen != before.outrun_result_seen) && !ch_save(ch)) {
        ch->st = before;
        return 0;
    }
    return delta;
}

int ch_explore(CareerHost *ch, const char *car, GfLaunch *out)
{
    if (!ch || !ch->active || !out || ch->race < 0 || ch->race >= ch->cd.nrace || ch->resolved) return 0;
    const CdRace *race = &ch->cd.race[ch->race];
    int marker = cd_find_marker(&ch->cd, race->name_hash);
    int zone = cd_find_zone(&ch->cd, race->locator_hash);
    if (marker >= 0) {
        const CdMarker *m = &ch->cd.marker[marker];
        ch->st.pose[0] = m->x; ch->st.pose[1] = m->y;
        ch->st.pose[2] = m->z; ch->st.pose[3] = m->heading;
    } else if (zone >= 0) {
        ch->st.pose[0] = ch->cd.zone[zone].cx; ch->st.pose[1] = ch->cd.zone[zone].cy;
        ch->st.pose[2] = ch->cd.zone[zone].z;
    }
    ch->resolved = 1; /* ch_return must not apply an aborted result or count an attempt. */
    return ch_return(ch, car, out);
}

int ch_return(CareerHost *ch, const char *car, GfLaunch *out)
{
    if (!ch || !ch->active || !out) return 0;
    if (ch->race >= 0 && !ch->resolved) ch_on_result(ch, (CrResult){.aborted = 1});   /* left without a result: aborted */
    ch->race = -1;
    free_roam_launch(car, out);
    memcpy(ch->spawn, ch->st.pose, sizeof ch->spawn);
    ch->spawn_valid = ch->st.pose[0] != 0.0f || ch->st.pose[1] != 0.0f;
    return 1;
}

/* The race table writes movie names in capitals and without the language; the files have both. */
static int movie_file(const char *dataroot, const char *name, char out[40])
{
    char path[1100], want[2][48];
    int found = 0;
    snprintf(path, sizeof path, "%s/MOVIES", dataroot);
    snprintf(want[0], sizeof want[0], "%s.vp6", name);
    snprintf(want[1], sizeof want[1], "%s_en.vp6", name);
    DIR *d = opendir(path);
    for (struct dirent *e; d && found < 2 && (e = readdir(d)) != NULL;)
        for (int k = 1; k >= found; k--) {
            size_t n = strlen(e->d_name);
            if (strcasecmp(e->d_name, want[k]) || n < 5 || n - 4 >= 40) continue;
            memcpy(out, e->d_name, n - 4); out[n - 4] = 0;
            found = k + 1;
            break;
        }
    if (d) closedir(d);
    return found != 0;
}

int ch_race_movies(const CareerHost *ch, int after, char out[CH_MAX_MOVIES][40])
{
    const char *name[CH_MAX_MOVIES] = {NULL, NULL};
    int n = 0;
    if (!ch || !ch->active || ch->race < 0 || ch->race >= ch->cd.nrace || ch_intro_pending(ch)) return 0;
    const CdRace *r = &ch->cd.race[ch->race];
    if (!after) {
        name[0] = r->movie;
        if (!strcasecmp(r->movie, "Scene20")) name[1] = "DriftTut";
    } else {
        int won = 0;
        if (!ch->resolved) return 0;   /* left without a result */
        for (int i = 0; i < ch->st.nrec; i++)
            if (ch->st.rec[i].hash == r->name_hash) won = (ch->st.rec[i].flags & CR_REC_WON) != 0;
        if (won && r->win_movie[0]) name[0] = r->win_movie;
        else if (r->stage != ch->st.stage && ch->st.stage == 2) {   /* 0x513aac; the district follows at 0x53d82e */
            name[0] = "Scene07"; name[1] = "UpperClass";
        } else if (r->name_hash == cd_hash("S5_CIRCUIT_36")) name[0] = won ? "Scene15" : "Scene16";   /* 0x513ad8 */
    }
    for (int i = 0; i < CH_MAX_MOVIES; i++)
        if (name[i] && name[i][0] && movie_file(ch->dataroot, name[i], out[n])) n++;
    return n;
}

void ch_suspend(CareerHost *ch, float x, float y, float z, float heading, int save)
{
    if (!ch || !ch->active) return;
    if (save && ch->race >= 0) {
        if (!ch->resolved) ch_on_result(ch, (CrResult){.aborted = 1});
    } else if (save) {
        ch->st.pose[0] = x; ch->st.pose[1] = y; ch->st.pose[2] = z; ch->st.pose[3] = heading;
    }
    ch->suspend_save_pending = save && !ch_save(ch);
    ch->active = 0; ch->race = -1; ch->spawn_valid = 0;
}

int ch_save_on_quit(CareerHost *ch, const char *root, const char *profile)
{
    /* The menu may show a different profile or only a loaded catalogue. A
     * successful return to Main has already saved the suspended career. */
    if (!ch || !ch->loaded || (!ch->active && !ch->suspend_save_pending) ||
        !ch->st.started || !root || !profile ||
        strcmp(root, ch->root) || strcmp(profile, ch->profile)) return ST_OK;
    int rc = cr_save_file(root, profile, &ch->st);
    if (rc == ST_OK) ch->suspend_save_pending = 0;
    return rc;
}

int ch_icons(const CareerHost *ch, HudMapIcon *out, int cap)
{
    if (!ch || !ch->active || ch->race >= 0 || !out || cap <= 0) return 0;
    int idx[CD_MAX_RACES], n = cr_list(&ch->st, &ch->cd, idx, CD_MAX_RACES), k = 0;
    for (int i = 0; i < n && k < cap; i++) {
        const CdRace *r = &ch->cd.race[idx[i]];
        int z = cd_find_zone(&ch->cd, r->locator_hash);
        if (z < 0) continue;
        HudMapIcon *o = &out[k++];
        zone_centre(&ch->cd.zone[z], &o->x, &o->y);
        o->heading = 0.0f; o->kind = HMI_EVENT; o->variant = ch_variant(r->kind);
    }
    for (int i = 0; i < ch->cd.nshop && k < cap; i++) {
        if (!cr_shop_open(&ch->st, &ch->cd, i)) continue;
        int z = cd_find_zone(&ch->cd, ch->cd.shop[i].zone_hash);
        if (z < 0) continue;
        HudMapIcon *o = &out[k++];
        zone_centre(&ch->cd.zone[z], &o->x, &o->y);
        o->heading = 0.0f; o->kind = HMI_SHOP; o->variant = shop_variant(ch->cd.shop[i].type);
    }
    return k;
}

const char *ch_prompt(const CareerHost *ch, float x, float y, float z, float kmh, const char *label, char *buf, int cap)
{
    int r = ch_zone(ch, x, y, kmh);
    if (!buf || cap <= 0) return NULL;
    if (r < 0) {
        int sh = ch_shop_zone(ch, x, y, z, kmh);
        if (sh < 0) return NULL;
        snprintf(buf, (size_t)cap, "%s: %s", label && *label ? label : "Enter Shop", ch->cd.shop[sh].name);
        return buf;
    }
    const CdRace *race = &ch->cd.race[r];
    /* label: the host's retail "Enter Race / Shop" caption; the name/purse layout is [inferred] */
    snprintf(buf, (size_t)cap, "%s: %s  $%u", label && *label ? label : "Enter Race", race->name, cr_race_purse(&ch->st, &ch->cd, race));
    return buf;
}

int ch_take_spawn(CareerHost *ch, float spawn[4])
{
    if (!ch || !ch->spawn_valid || !spawn) return 0;
    memcpy(spawn, ch->spawn, sizeof ch->spawn);
    ch->spawn_valid = 0;
    return 1;
}

int ch_peek_spawn(const CareerHost *ch, float spawn[4])
{
    if (!ch || !ch->spawn_valid || !spawn) return 0;
    memcpy(spawn, ch->spawn, sizeof ch->spawn);
    return 1;
}

int ch_shop_zone(const CareerHost *ch, float x, float y, float z, float kmh)
{
    (void)kmh; /* Shop entry remains discoverable while driving through the zone. */
    if (!ch || !ch->active || ch->race >= 0) return -1;
    return cr_shop_hit(&ch->st, &ch->cd, x, y, z);
}

int ch_lot_list(const CareerHost *ch, CrLotCar *out, int cap)
{
    if (!ch || !ch->loaded || !out || cap <= 0) return 0;
    const char *inst[CH_MAX_INST];
    int ni = inst_list(ch, inst);
    return cr_lot_list(&ch->st, &ch->cd, inst, ni, out, cap);
}

const char *ch_lot_line(const CrLotCar *c, int n, char *buf, int cap)
{
    if (!buf || cap <= 0) return NULL;
    int k = snprintf(buf, (size_t)cap, "career: lot %d cars:", n);
    for (int i = 0; c && i < n && k >= 0 && k < cap; i++)
        k += snprintf(buf + k, (size_t)(cap - k), " %s%s", c[i].name, c[i].owned ? "*" : "");
    /* The lot list is gate evidence; a piped stdout must not hold it until the next block fills. */
    fflush(stdout);
    return buf;
}

static const char *lot_err(int rc)
{
    switch (rc) {
    case CR_LOT_E_SAME: return "same car";
    case CR_LOT_E_LOCKED: return "locked";
    case CR_LOT_E_FUNDS: return "not enough money";
    case CR_LOT_E_FULL: return "garage full";
    default: return "not installed";
    }
}

static int lot_buy(CareerHost *ch, const char *car, GfLaunch *out,
                   ChLotPrepare prepare, void *ctx, int index)
{
    const char *inst[CH_MAX_INST];
    int ni = inst_list(ch, inst), lot = lot_shop(ch), before = ch->st.stage;
    CareerState proposed = ch->st;
    CrOutcome purchase = {0};
    int rc = cr_lot_buy(&proposed, &ch->cd, inst, ni, car, &purchase);
    if (rc != CR_LOT_OK) {
        ch->lot_rc = rc;
        snprintf(ch->last, sizeof ch->last, "career: lot refused %s (%s)", car ? car : "(null)", lot_err(ch->lot_rc));
        return 0;
    }
    if (prepare && !prepare(ctx, &proposed, index)) {
        ch->lot_rc = CR_LOT_E_ARG;
        snprintf(ch->last, sizeof ch->last, "career: selected car is unavailable");
        return 0;
    }
    if (!ch_save_state(ch, &proposed)) {
        ch->lot_rc = CR_LOT_E_SAVE;
        snprintf(ch->last, sizeof ch->last, "career: lot purchase could not be saved");
        return 0;
    }
    int64_t previous_bank = ch->st.bank;
    ch->lot_rc = CR_LOT_OK;
    ch->st = proposed;
    ch->outcome = purchase;
    ch->at_shop = lot;
    free_roam_launch(ch->st.car, out);
    spawn_at_shop(ch, lot);
    snprintf(ch->last, sizeof ch->last, "career: bought %s for $%d at %s, bank %lld stage %d%s", ch->st.car,
             (int)(previous_bank - ch->st.bank), lot >= 0 ? ch->cd.shop[lot].name : "?", (long long)ch->st.bank,
             ch->st.stage, ch->outcome.first_win ? (before == 0 ? " (DDAY_A done)" : " (objective done)") : "");
    return 1;
}

static int lot_model_index(const char *car, char models[][64], int count)
{
    int index = -1;
    if (!car || !car[0] || !models) return -1;
    for (int i = 0; i < count; ++i) {
        if (strcmp(models[i], car)) continue;
        if (index >= 0) return -1;
        index = i;
    }
    return index;
}

int ch_lot_restore_for_load(const CareerHost *ch, char models[][64],
                            int count, ChLotPrepare prepare, void *ctx)
{
    if (!ch || !ch->loaded || !ch->active ||
        !cr_car_config(&ch->st) || strcmp(ch->st.car, ch->st.owned[ch->st.active])) return 0;
    int index = lot_model_index(ch->st.car, models, count);
    if (index < 0) return 0;
    return prepare && prepare(ctx, &ch->st, index);
}

int ch_lot_buy_for_load(CareerHost *ch, const char *car, char models[][64],
                        int count, ChLotPrepare prepare, void *ctx, GfLaunch *out, int *pending)
{
    if (!ch) return 0;
    if (prepare && pending && out && ch->loaded && ch->active) {
        int index = lot_model_index(car, models, count);
        if (index >= 0) {
            if (!lot_buy(ch, car, out, prepare, ctx, index)) return 0;
            *pending = index;
            return 1;
        }
    }
    ch->lot_rc = CR_LOT_E_ARG;
    snprintf(ch->last, sizeof ch->last, "career: selected car is unavailable");
    return 0;
}

int ch_lot_buy(CareerHost *ch, const char *car, GfLaunch *out)
{
    if (!ch || !ch->loaded || !ch->active || !out) return 0;
    return lot_buy(ch, car, out, NULL, NULL, -1);
}

int ch_crib_done(CareerHost *ch, GfLaunch *out)
{
    if (!ch || !ch->loaded || !ch->active || !out) return 0;
    int crib = crib_shop(ch), before = ch->st.stage;
    memset(&ch->outcome, 0, sizeof ch->outcome);
    if (crib >= 0) cr_objective_done(&ch->st, &ch->cd, crib, &ch->outcome);
    ch->at_shop = crib;
    free_roam_launch(ch->st.car, out);
    spawn_at_shop(ch, crib);
    ch_save(ch);
    if (ch->st.stage != before)
        /* The promotion is the news, so it says where the player stands and what the objective was worth: the
         * crib it happened at, and the Stage-1 purse the career starts its second stage with. */
        snprintf(ch->last, sizeof ch->last, "career: stage %d -> %d at %s, +%d cash +%d rep, stage complete",
                 before, ch->st.stage, crib >= 0 ? ch->cd.shop[crib].name : "no crib",
                 ch->outcome.reward.cash, ch->outcome.reward.rep);
    else
        snprintf(ch->last, sizeof ch->last, "career: garage left, stage %d", ch->st.stage);
    return 1;
}

int ch_visual_buy(CareerHost *ch,int group,unsigned slot,uint32_t key)
{
    if (!ch || !ch->active || ch->race >= 0) return CR_PERF_E_ARG;
    CareerState before = ch->st;
    int rc = decal_group_zone(group)>=0
        ? decal_shop_buy(&ch->st,&ch->cd,ch->dataroot,ch->at_shop,group,slot,key)
        : cr_visual_buy(&ch->st, &ch->cd, ch->at_shop, group, slot, key);
    if (rc != CR_PERF_OK) return rc;
    if (cr_save_file(ch->root, ch->profile, &ch->st) != ST_OK) {
        ch->st = before;
        return CR_VIS_E_SAVE;
    }
    return CR_PERF_OK;
}

int ch_shop_install(CareerHost *ch,const char *car,const GarageRequest *request)
{
    if (!ch || !ch->active || ch->race >= 0 || !car || strcmp(car,ch->st.car) ||
        !request || request->action != GAR_KEEP || request->slot < 0 || request->slot > GARAGE_RIM) return ST_E_ARG;
    const GarageConfig *cfg = &request->config;
    CareerState before = ch->st;
    int cost = cr_body_cost(&ch->st,&ch->cd,cfg);
    int rc = cr_shop_install_part(&ch->st,&ch->cd,ch->at_shop,cfg,request->slot);
    if (rc == ST_OK) rc = cr_save_file(ch->root,ch->profile,&ch->st);
    if (rc != ST_OK) ch->st = before;
    snprintf(ch->last,sizeof ch->last,"career: installation %s car %s shop %d price %d",
             rc == ST_OK ? "saved" : "refused",car,ch->at_shop,cost);
    return rc;
}


int ch_sms_tick(CareerHost *ch, float x, float y, float z, double seconds)
{
    if (!ch || !ch->active || ch->race >= 0) return 0;
    if (seconds > 0 && seconds < 1) ch->sms_elapsed += seconds;
    CareerState before = ch->st;
    int first = ch->st.nsms;
    int n = cr_sms_deliver(&ch->st, &ch->cd, ch_shop_zone(ch,x,y,z,0), ch->sms_elapsed, 0);
    if (world_tip_collect(&ch->cd, &ch->st, x, y) >= 0) n++;
    if (n && !ch_save(ch)) { ch->st = before; return 0; }
    for (int i = first; i < ch->st.nsms; i++) {
        int at = cd_find_sms(&ch->cd, ch->st.sms[i].hash);
        if (at >= 0) printf("career: sms received %s\n",ch->cd.sms[at].name);
    }
    return n;
}
int ch_sms_read(CareerHost *ch, uint32_t hash)
{
    if (!ch || !ch->active) return 0;
    CareerState before = ch->st;
    if (!cr_sms_read(&ch->st,hash)) return 0;
    if (!ch_save(ch)) { ch->st = before; return 0; }
    int at = cd_find_sms(&ch->cd,hash);
    if (at >= 0) printf("career: sms read %s unread %d\n",ch->cd.sms[at].name,cr_sms_unread(&ch->st));
    return 1;
}

int ch_sms_delete(CareerHost *ch, uint32_t hash)
{
    if (!ch || !ch->active) return 0;
    CareerState before = ch->st;
    if (!cr_sms_delete(&ch->st, hash)) return 0;
    if (!ch_save(ch)) { ch->st = before; return 0; }
    return 1;
}

int ch_sponsor_choose(CareerHost *ch, int sponsor)
{
    if (!ch || !ch->active || ch->race >= 0) return 0;
    CareerState before = ch->st;
    if (!cr_sponsor_choose(&ch->st, &ch->cd, sponsor)) return 0;
    if (!ch_save(ch)) { ch->st = before; return 0; }
    snprintf(ch->last, sizeof ch->last, "career: sponsor %s signing %u bank %lld stage %d",
             ch->cd.sponsor[sponsor].name, ch->cd.sponsor[sponsor].signing, (long long)ch->st.bank, ch->st.stage);
    printf("%s\n", ch->last);
    return 1;
}

/* ---- the loaned car's retail look (preset DDAY_PLAYER_CAR) ---- */
static const char *loan_slot(const PresetCar *pc, int off) {
    for (int i = 0; i < pc->nslot; i++) if (pc->slot[i].off == off) return pc->slot[i].name;
    return "";
}
/* Preserve the decoded record and translate its selectors for runtime assembly. */
static void preset_look_apply(PresetCar *pc) {
    N2CarConfig config;
    pc_runtime_config(pc, &config);
    pc->cfg = config;
}
const PresetCar *ch_preset_look(const char *dataroot, const char *preset) {
    static PresetCar pc;
    static char root[256], name[32];
    static int state;   /* 0 not tried, 1 loaded, -1 failed */
    if (!dataroot || !preset || !preset[0]) return NULL;
    if (state == 0 || strcmp(root, dataroot) || strcmp(name, preset)) {
        snprintf(root, sizeof root, "%s", dataroot);
        snprintf(name, sizeof name, "%s", preset);
        state = pc_load(dataroot, preset, &pc) ? 1 : -1;
        if (state > 0) preset_look_apply(&pc);
    }
    return state > 0 ? &pc : NULL;
}
int ch_preset_row_zero(const char *dataroot, char car[32], char preset[32]) {
    char names[1][32];
    if (!dataroot || !car || !preset) return 0;
    car[0] = preset[0] = 0;
    /* pc_list keeps the table's stored order, so index 0 is the retail first row. */
    if (pc_list(dataroot, names, 1) != 1) return 0;
    PresetCar pc;
    if (!pc_load(dataroot, names[0], &pc)) return 0;
    snprintf(preset, 32, "%s", pc.preset[0] ? pc.preset : names[0]);
    snprintf(car, 32, "%s", pc.car);
    return car[0] ? 1 : 0;
}
const PresetCar *ch_loan_look(const CareerHost *ch, const char *car)
{
    static PresetCar pc;
    static char root[256];
    static int state;   /* 0 not tried, 1 loaded, -1 failed */
    if (!ch || !ch->loaded || !ch->active || !car) return NULL;
    if (!(ch_intro_pending(ch) || (ch->st.intro_done && ch->st.nowned == 0 && ch->st.car[0]))) return NULL;
    if (state == 0 || strcmp(root, ch->dataroot)) {
        snprintf(root, sizeof root, "%s", ch->dataroot);
        state = pc_load(ch->dataroot, "DDAY_PLAYER_CAR", &pc) ? 1 : -1;
        if (state > 0) preset_look_apply(&pc);
    }
    if (state < 0 || strcasecmp(car, pc.car)) return NULL;
    return &pc;
}
int ch_loan_performance(const CareerHost *ch, const char *car, CareerState *out)
{
    const PresetCar *pc = ch_loan_look(ch, car);
    int level = 0;
    if (!pc || !out) return 0;
    for (int i = 0; i < pc->nslot; i++)
        if (pc->slot[i].off == 0x48) level = (int)pc->slot[i].hash;
    if (level < 1 || level > CD_PERF_LEVELS) return 0;
    memset(out, 0, sizeof *out);
    out->nowned = 1;
    for (int l = 1; l <= level; l++) for (int c = 0; c < CD_PERF_CATS; c++) {
        uint32_t mask[3];
        cr_perf_preview_package(out, &ch->cd, c, l, mask);
        memcpy(out->perf[0], mask, sizeof mask);
    }
    return 1;
}
const CareerState *ch_physics_performance(const CareerHost *ch, const char *car,
                                        CareerState *loan, uint32_t mask[3])
{
    if (!ch || !ch->active || !car || !loan || !mask) return NULL;
    if (ch_loan_performance(ch, car, loan)) {
        /* Preset loading builds physics directly (0x6373c7-0x6373d6),
         * without the visual aero rebuild at 0x6399d0. */
        memcpy(mask, loan->perf[0], sizeof loan->perf[0]);
        return loan;
    }
    const CareerState *s = &ch->st;
    if (!s->nowned || s->active >= s->nowned || s->active >= CR_MAX_OWNED ||
        strcmp(s->owned[s->active], car)) return NULL;
    cr_perf_effective_mask(s, &ch->cd, mask);
    return s;
}

const char *ch_loan_line(const PresetCar *pc, char *buf, size_t cap)
{
    snprintf(buf, cap, "career: loan car %s kit=KIT%02d widebody=KITW%02d paint=%s vinyl=%s spoiler=STYLE%02d",
             pc->preset, pc->cfg.body_kit, pc->widebody, loan_slot(pc, 328), loan_slot(pc, 332),
             pc->cfg.spoiler_style ? pc->cfg.spoiler_style - 101 : pc->cfg.parts[N2_PART_SPOILER] - 1000);
    return buf;
}


int ch_award_confirm(CareerHost *ch, CrAwardFlow *flow, int choice)
{
    if (!ch->active || ch->race >= 0) return 0;
    CareerState before = ch->st;
    CrAwardFlow next = *flow;
    if (!cr_award_confirm(&next, &ch->st, &ch->cd, choice)) return 0;
    if (next.page != CR_AWARD_PREVIEW && !ch_save(ch)) {
        ch->st = before;
        return 0;
    }
    *flow = next;
    return 1;
}
