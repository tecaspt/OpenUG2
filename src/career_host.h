/* career_host.h -- glue between the career rules (career.h) and the game loop (OpenUG2 M6, slice S1).
 * Pure C99: no SDL, no GL, no globals. main.c owns one CareerHost and calls these at fixed hook points:
 *   startup ch_init; Main->Career ch_begin; Enter Race in free roam ch_engage; results ch_on_result;
 *   post-race Continue ch_return; HUD ch_icons / ch_prompt; quit to Main ch_suspend;
 *   M6 car lot: ch_shop_zone in free roam, ch_lot_list / ch_lot_buy on the lot screen, ch_crib_done leaving the
 *   career Garage (crib). Installed cars = the catalogue's non-traffic cars. Status lines go to ch->last.
 * Policies not settled by data are marked [inferred] (see docs/parity/M6-CAREER.md). */
#ifndef OPENUG2_CAREER_HOST_H
#define OPENUG2_CAREER_HOST_H
#include "career.h"
#include "game_catalog.h"
#include "game_flow.h"
#include "hud_minimap.h"
#include "preset_car.h"

#define CH_CITY_TRACK   "STREAML4RA"   /* [data] career free roam city (race locators live in ROUTESL4RA) */
#define CH_ENGAGE_KMH   30.0f          /* [inferred] race engagement speed limit; shops have no speed gate */
#define CH_INTRO_MOVIE  "Scene01"      /* [inferred] career start cinematic = MOVIES/Scene01_en.vp6 (see career_intro_movie) */
#define CH_HANDOVER_MOVIE "Scene05"      /* [data] the movie list (GLOBALB chunk 0x39020) runs Scene01, Scene05,
                                            Scene06... with no Scene02-04 shipped; [inferred: retail order] the
                                            second of them is Rachel at the airport, the scene that ends the
                                            prologue and starts the car-lot errand. MOVIES/Scene05_en.vp6. */
#define CH_MAX_INST     64

/* ch_begin results */
enum { CH_BEGIN_FAIL = 0, CH_BEGIN_ROAM = 1, CH_BEGIN_LOT = 2, CH_BEGIN_INTRO = 3 };

typedef struct CareerHost {
    CareerData cd;
    CareerState st;
    const GameCatalog *cat;
    double sms_elapsed;
    int  loaded;          /* career data parsed */
    int  active;          /* a career is being played (free roam or a career race) */
    int  suspend_save_pending;  /* failed final write, still bound to root/profile */
    int  race;            /* race index of the engaged career event, -1 when none */
    int  resolved;        /* ch_on_result already applied for the engaged event */
    int  spawn_valid;     /* ch_return/ch_begin set a spawn the host should use */
    float spawn[4];       /* x, y, z, heading (z/heading 0 = host picks nearest road) */
    char root[256], profile[32];   /* root = the save root */
    char dataroot[256];            /* the game data root ch_init loaded the career data from */
    char last[128];       /* last human-readable status line (also printed by the host) */
    CrOutcome outcome;    /* outcome of the last applied result / lot buy / crib visit */
    int  at_shop;         /* shop the player is in (host sets it from ch_shop_zone on entering), -1 unknown */
    int  lot_rc;          /* CR_LOT_* of the last ch_lot_buy */
    int  intro;           /* career start sequence: CH_BEGIN_INTRO while the scripted drive runs, else 0 */
    int  dev_auto;        /* --career-dev is on: the whole career loop is automated, so the hand-over opens the lot */
    int  no_prologue;     /* main.c sets it unless --career-prologue-race: a new career skips the scripted drive and starts at the hand-over */
    int  loaded_pose;     /* ch_begin took the pose from the save: main.c checks it is not shut in */
    int  airport_start;   /* ch_begin put a new career straight at the hand-over (no prologue drive): main.c plays the two movies */
    int  intro_lot_open;  /* the developer ended the prologue drive on its own tick (main.c's --career-dev path,
                           * which automates the whole opening). The hand-over then opens the must-buy lot itself,
                           * because that path never steers to the lot. --career-end-drive alone does NOT set this:
                           * it ends the drive cleanly and leaves the lot to the player's own keys. See the flag's
                           * entry in main.c and docs/parity/M6-CAREER.md. */
    int  lot_pending;     /* ch_intro_finish set: the hand-over left the player in a borrowed car and the lot
                           * still has to open - the host opens it once the free-roam launch is actually live */
    int  post_intro_shown;/* the hand-over's first instruction (ch_post_intro) has been announced for this
                           * career start, by whichever path got there - ch_begin's resume or ch_intro_finish */
    int  first_msg_armed; /* task CH: this career start has yet to show its first message over the airport scene
                           * (ch_first_message). Armed by ch_begin - by whichever path reached the hand-over - and
                           * consumed by main.c when the mailbox really opens there, so a run that never gets that
                           * far (a quit to Main first) still opens the message on the next Continue. */
    int  first_msg_seen;  /* task CH: that first message has been put in front of the player this run. A save
                           * records receipts, not whether the player ever watched them, so the arm above cannot
                           * tell a first-ever opening from a later session that merely still has the row unread -
                           * main.c declines to interrupt a later one (buying a car, buying a part) with a
                           * message it already showed. Reset by ch_begin, like the arm. */
    int  place_shop;      /* shop index armed by ch_place_at_shop, waiting for the next hand-over to apply it;
                           * -1 when nothing is armed. Placement only: never a purchase, objective or answer. */
} CareerHost;

/* Loads the career data. 1 ok, 0 (host keeps Career disabled; ch->last says why). */
int  ch_init(CareerHost *ch, const char *dataroot, const GameCatalog *cat);
/* [inferred] The opening cinematic of a new career is the first story scene, MOVIES/Scene01_en.vp6
 * (docs/parity/M6-CAREER.md "Career start sequence"). VP6 playback is milestone M3, so this hook only reports the
 * movie retail plays here; it logs "career: intro movie <name> (not played)". NULL/"" reports the default. */
void career_intro_movie(const char *name);
/* Starts the retail career start sequence: logs the movie hook, then fills the launch of the scripted prologue
 * drive in its [data] preset car (DDAY_PLAYER_CAR = 350Z). CH_BEGIN_INTRO when the prologue runs (out is its race
 * launch, car_out - optional - gets the car); CH_BEGIN_LOT when the data offers no prologue, and ch_begin then
 * hands the career to the car lot at its marker. */
int  ch_intro_start(CareerHost *ch, const char *const *inst, int n, GfLaunch *out, char car_out[32]);
/* Ends the prologue after its race result: the retail post-prologue state (Stage 0, intro done, the preset car
 * lent - driven, not owned) and a free-roam launch at the opening's own locator zone; logs the spawn position.
 * When the drive came back without a place (the developer ended it rather than racing it, see ch->intro_lot_open)
 * ch->lot_pending is left set, because the hand-over leaves the player in a borrowed car and the lot is where
 * that ends - retail never strands a borrower with no way to a car of their own. 1 when applied. */
int  ch_intro_finish(CareerHost *ch, GfLaunch *out);
int  ch_intro_finish_deferred(CareerHost *ch, GfLaunch *out);
/* 1 while the career start sequence still waits for its scripted drive to end (ch->race is that race). */
int  ch_intro_pending(const CareerHost *ch);
/* Developer/test placement aid, and placement only: ch_shop_by_name resolves a shop the way the data spells its
 * hash-name ("CC_CAR_LOT_1") and -1 when the name is empty, unknown, or a shop type this host does not open;
 * ch_place_at_shop then points the pending spawn and the saved pose at that shop's marker. Neither buys a car,
 * completes an objective, nor answers a dialog - a caller that uses them still has to do all of that itself. */
int  ch_shop_by_name(const CareerHost *ch, const char *name);
/* ch_place_at_shop arms a placement for the next hand-over instead of moving the car out from under a race that
 * is still running (ch->place_shop): a step that ends the scripted drive and then walks onto the lot gets the car
 * parked at the marker exactly once, at that hand-over. Like ch_shop_by_name it buys nothing, completes nothing
 * and answers nothing - ch->at_shop stays -1, so the caller still has to drive onto the zone and answer the
 * retail question itself. 1 when the shop has a usable marker. */
int  ch_place_at_shop(CareerHost *ch, int shop);
/* Applies (and consumes) that armed placement, if any. Called by ch_intro_finish, and by the host after any
 * other career launch, so a data set with no prologue is placed the same way. 1 when a placement was applied. */
int  ch_apply_place_shop(CareerHost *ch);
/* Old save inside a district that is closed now: move to the crib marker (stage 1 on) or the airport
 * spawn (stage 0). Updates sp and the saved pose. */
void ch_relocate_open(CareerHost *ch, float sp[4]);
/* Post-race Continue: free-roam launch back to the career city at the pre-race pose (spawn_valid set).
 * The prologue drive is the exception - the hand-over spot is not the pre-race pose, so ch_begin/
 * ch_intro_finish have already queued that spawn and it is used as-is. */
int  ch_return(CareerHost *ch, const char *car, GfLaunch *out);
/* Leave an unfinished race without a result and return to its city marker. */
int  ch_explore(CareerHost *ch, const char *car, GfLaunch *out);
/* Starts a new career (new_career=1) or continues the saved one for profile under root. Fills a free-roam launch
 * into the career city. CH_BEGIN_FAIL (0) when there is no saved career to continue or the save fails/refuses.
 * New career: Stage 0, region picked from the installed cars, no car -> CH_BEGIN_LOT (open the car lot at once,
 * must buy; out is a free roam at the lot marker with `car` as preview, at_shop = the lot). Continue: CH_BEGIN_LOT
 * when a Stage 0 career owns no car yet, else CH_BEGIN_ROAM. Logs "career: new stage 0 ..." / "career: continue ...". */
int  ch_begin(CareerHost *ch, int new_career, const char *root, const char *profile, const char *car, GfLaunch *out);
/* Race index whose locator zone contains (x, y), available, and engageable at this speed; else -1. */
int  ch_zone(const CareerHost *ch, float x, float y, float kmh);
/* Engage the event at (x, y): fills the race launch (first heat: event id, region track, laps, current car).
 * Remembers the free-roam pose for the return. Race index, or -1. */
int  ch_engage(CareerHost *ch, float x, float y, float z, float heading, float kmh, const char *car, GfLaunch *out);
/* Saved tuning slot selected for the current career event, or free roam. */
unsigned ch_tuning_slot(const CareerHost *ch);
/* Apply the finished engaged event once (later calls are ignored until the next engage), then save.
 * Returns 1 when applied. ch->outcome / ch->last describe it. */
int  ch_on_result(CareerHost *ch, CrResult result);
int  ch_on_result_deferred(CareerHost *ch, CrResult result);
int32_t ch_on_outrun(CareerHost *ch, int won);
/* Post-race Continue: free-roam launch back to the career city at the pre-race pose (spawn_valid set). */
int  ch_return(CareerHost *ch, const char *car, GfLaunch *out);
/* Free-roam pose update + save (call on quit to Main). Leaves the career inactive. */
/* Story movies of the race entered with ch_engage, as MOVIES file names without extension. `after` = 0: before the race
 * (0x499b7e; Scene20 is followed by the drift lesson, 0x53d6a1). 1: on leaving its results, before ch_return (0x513a50):
 * the movie of its win, else the one of the stage change 1 -> 2, else the ending. Returns the count, missing files are
 * left out. */
#define CH_MAX_MOVIES 2
int  ch_race_movies(const CareerHost *ch, int after, char out[CH_MAX_MOVIES][40]);
/* A crib exit without autosave releases the session without a write or retry. */
void ch_suspend(CareerHost *ch, float x, float y, float z, float heading, int save);
/* Application Quit after the menu's autosave and existing-save checks.
 * Save only a matching live owner or its failed suspension. Otherwise return ST_OK. */
int ch_save_on_quit(CareerHost *ch, const char *root, const char *profile);
/* Map icons for available career events, then open shops (HMI_SHOP). Returns count. */
int  ch_icons(const CareerHost *ch, HudMapIcon *out, int cap);
/* Notice text when the player is in an engageable race zone ("<label>: <name>  $purse") or open shop zone
 * ("<label>: <shop name>"), else NULL. */
const char *ch_prompt(const CareerHost *ch, float x, float y, float z, float kmh, const char *label, char *buf, int cap);
/* Open shop (index into ch->cd.shop) at (x, y, z), not while racing; else -1.
 * Uses the safe shop height when present (cr_shop_height).
 * Speed does not hide shop entry; kmh is retained for caller compatibility. */
int  ch_shop_zone(const CareerHost *ch, float x, float y, float z, float kmh);
/* Lot inventory (cr_lot_list over the installed cars). Count. ch is const, so the log line comes from ch_lot_line. */
int  ch_lot_list(const CareerHost *ch, CrLotCar *out, int cap);
/* Formats "career: lot N cars: A B* ..." (* = owned) into buf (truncated to cap) for the host to print. */
const char *ch_lot_line(const CrLotCar *c, int n, char *buf, int cap);
/* Buys car (cr_lot_buy) and saves. 1 ok: out = free roam in the new car at the lot marker (at_shop if it is a car
 * lot, else the Stage 0 lot, else the first open lot; spawn_valid set, pose saved); logs "career: bought X".
 * 0: refused, ch->lot_rc = CR_LOT_E_*, ch->last says why. */
int  ch_lot_buy(CareerHost *ch, const char *car, GfLaunch *out);
/* Prepare the proposed purchase before it is saved; return nonzero on success. */
typedef int (*ChLotPrepare)(void *ctx, const CareerState *proposed, int index);
/* Back from a preview. Validate the owned model and prepare its saved
 * configuration even on the same model. The caller owns any partial load. */
int ch_lot_restore_for_load(const CareerHost *ch, char models[][64],
                            int count, ChLotPrepare prepare, void *ctx);
/* The callback is required and runs once for an eligible, uniquely resolved model.
 * A successful save replaces any pending showroom preview. */
int  ch_lot_buy_for_load(CareerHost *ch, const char *car, char models[][64],
                         int count, ChLotPrepare prepare, void *ctx, GfLaunch *out, int *pending);
/* Leaving the career Garage at the crib: completes a crib objective (Stage 0: DDAY_EVENT_B -> stage 1, logs
 * "career: stage 0 -> 1"), saves, and fills a free roam at the crib marker in the career car. 1 ok, 0 no career. */
int  ch_crib_done(CareerHost *ch, GfLaunch *out);
/* Renderer-acknowledged career installation; rolls state back if the save fails. */
int ch_visual_buy(CareerHost *,int group,unsigned slot,uint32_t key);
int ch_shop_install(CareerHost *,const char *car,const GarageRequest *);
/* Roam delivery/discovery and transactional read + save. */
int ch_sponsor_choose(CareerHost *, int sponsor);
int ch_award_confirm(CareerHost *, CrAwardFlow *, int choice);
int ch_sms_tick(CareerHost *, float x, float y, float z, double seconds);
int ch_sms_read(CareerHost *, uint32_t hash);
int ch_sms_delete(CareerHost *, uint32_t hash);
/* Takes a pending spawn (1) and clears it. */
int  ch_take_spawn(CareerHost *ch, float spawn[4]);
/* Read-only view of the same pending pose, which consumes nothing (an operator surveying a hand-over
 * spot still wants the ordinary spawn to happen afterwards). Returns 0 when none is pending. */
int  ch_peek_spawn(const CareerHost *ch, float spawn[4]);
/* The first message the hand-over sends - in the retail order it arrives AFTER the player is left at the
 * airport, not during it. The SMS queue itself is a later slice, so this names the objective the message has
 * to announce (the car-lot shop, e.g. "CC_CAR_LOT_1") and writes it into `to`, which must hold CD_NAME_NAME
 * bytes. Returns 1 when it wrote one and 0 when the career has nothing to announce (a career that is not
 * past its prologue, or one whose objective names no shop). */
int  ch_post_intro(CareerHost *ch, char to[32]);
/* Task CH: the record name of the first message the hand-over has to put in front of the player, written into
 * `to` (40 bytes at least, the width of CdSms.name), with `hash_out` - optional - getting that record's name hash.
 * [data] With nothing owned yet the career holds the "go to the car lot" notice SMS_LOC_GO_TO_CAR_LOT_NOW
 * (career.c's sms_condition), which is the retail instruction Rachel sends the moment the loan is handed over.
 * Returns 1 when such a message is held and has not been read, 0 when there is none or `ch->first_msg_armed` is
 * already spent; it consumes nothing, so a caller that cannot open the mailbox this frame simply asks again next
 * frame. */
int  ch_first_message(CareerHost *ch, char to[40], uint32_t *hash_out);
/* Marks the first message as shown (ch->first_msg_seen) and spends the arm (ch->first_msg_armed). main.c calls
 * it the frame it really opens the mailbox over the hand-over scene - never before, or the message is lost. */
void ch_first_message_shown(CareerHost *ch);
/* [data] The loaned car of the opening is the preset GLOBALB DDAY_PLAYER_CAR (Rachel's custom 350Z). Returns its
 * decoded look, already converted to OpenUG2's encodings (cfg.body_kit = raw kit number, spoiler = library value,
 * cfg.widebody), while the prologue drive runs and while the car is lent (intro done, nothing owned yet) and `car`
 * is that preset's car folder; NULL for owned cars, quick race and every other car. */
const PresetCar *ch_loan_look(const CareerHost *ch, const char *car);
/* Build the borrowed car's temporary performance state from its preset package. */
int ch_loan_performance(const CareerHost *ch, const char *car, CareerState *out);
/* Selects the driving state and installed physics mask. Loan storage is caller-owned;
 * the returned state is either that storage or ch->st, or NULL for another car. */
const CareerState *ch_physics_performance(const CareerHost *ch, const char *car,
                                        CareerState *loan, uint32_t mask[3]);
/* The one-line log of the loan look (no newline). */
const char *ch_loan_line(const PresetCar *pc, char *buf, size_t cap);
/* The retail preset table's first row (`car` folder and preset name), read with no profile and
 * no save: [data] row 0 is 350Z / DDAY_PLAYER_CAR, the same row the career prologue drives in.
 * Returns 0 when the table is unreadable. */
int  ch_preset_row_zero(const char *dataroot, char car[32], char preset[32]);
/* The preset named by `preset`, with its customisation converted to OpenUG2's encodings exactly as
 * ch_loan_look does (kit number, spoiler library value, widebody). Cached per data root and preset
 * name; returns NULL when the row cannot be decoded. Ownership: the returned row is process-lifetime. */
const PresetCar *ch_preset_look(const char *dataroot, const char *preset);
#endif
