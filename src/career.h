/* career.h -- career state, rules and save (OpenUG2 milestone M6, slice S1).
 * Pure C99 over career_data.h: no SDL, no GL, no globals. Every rule that is not settled by data is one small
 * function marked [inferred], so owner captures of the real game can replace it in one place.
 * Win counters are always recomputed from rec[] + the data, never stored, so they cannot drift. */
#ifndef OPENUG2_CAREER_H
#define OPENUG2_CAREER_H
#include "career_data.h"
#include "garage.h"

#define CR_SCHEMA       13u           /* 13: decal layouts and colours */
#define CR_PAINT_SLOTS  9             /* 0 body, 1 rims, 2 calipers, 3 muffler, 4..8 reserved; value = part key, 0 = stock */
#define CR_STARS_MAX    10            /* [data] "Every car is rated on a ten-star visual system" (LOADING_GAMEPLAY_VISUAL_RATING) */
#define CR_MAG_COVERS   CD_MAG_COVERS
#define CR_DVD_COVERS   CD_DVD_COVERS
#define CR_MAGIC        0x5243554Fu   /* 'OUCR' little-endian */
#define CR_FILE_NAME    "openug2_career.bin"
#define CR_HIDE_WON     1             /* [inferred] won races disappear from the map */
#define CR_MAX_OWNED    5 /* [inferred] career garage slot cap */
#define CR_REGION_UNKNOWN 0xFFu       /* car-unlock column not chosen yet (schema 1 saves) */
#define CR_VINYL_LAYERS 4             /* [data] language keys VINYL_LAYER_1..4 exist and nothing beyond 4 */
#define CR_VINYL_COLORS 3             /* [data] every design ships colour layers A/B/C with it (VINYLS.BIN names) */
#define CR_ACTIVE_MAX 64
#define CR_RIM_BOUGHT_BYTES (CD_RIM_COUNT / 8)
#define CR_BODY_BOUGHT_BYTES 175  /* 14 stable groups of 100 part numbers, packed into bits */
enum { CR_DECAL_FIRST = 97, CR_DECAL_ZONES = 7, CR_DECAL_SLOTS = 56 };
enum { CR_REC_WON = 1, CR_REC_PAID = 2 };

/* One graphics-shop vinyl layer of an owned car (docs/parity/VINYLS.md). */
typedef struct CrVinyl {
    uint32_t design;                  /* ug_hash(upper design token, e.g. "FLAME_128"), 0 = empty */
    uint32_t colour[CR_VINYL_COLORS]; /* VINYL-group paint part keys, 0 = stock (uncoloured) */
} CrVinyl;

typedef struct CrRaceRec { uint32_t hash; uint8_t best_place, flags; uint16_t attempts; } CrRaceRec;
typedef struct CareerState {
    uint8_t  started, stage, intro_done;
    int64_t  bank;
    uint32_t rep, entered, won;          /* entered/won: lifetime attempt and win counts (statistics only) */
    CrRaceRec rec[CD_MAX_RACES]; int nrec;
    char     car[32];
    float    pose[4];                    /* x, y, z, heading of the last free-roam position */
    uint8_t  extra[4096]; uint32_t nextra;   /* unknown TLVs from a newer writer, written back verbatim */
    uint32_t sponsor[CD_MAX_STAGES]; /* TLV 9; zero = unsigned, signing credit and selection saved together */
    /* schema 2 */
    uint8_t  nowned, active, region;     /* owned cars, index of the driven one, unlock column 0 = A, 1 = B */
    GarageConfig config[CR_MAX_OWNED]; /* schema 3: career-only installed configurations */
    char     owned[CR_MAX_OWNED][32];    /* car folder names */
    uint16_t nsms; uint8_t sms_ready; /* false: host must migrate after loading CareerData */
    struct { uint32_t hash; uint8_t read, deleted; } sms[CD_MAX_SMS];
    /* schema 4 (TLV 7): per owned car, installed performance components (bit i = CareerData.perf_comp[i]) and paint */
    uint32_t perf[CR_MAX_OWNED][3];
    uint32_t perf_bought[CR_MAX_OWNED][3];   /* parts paid for, also when another one replaced them (0x590 of the car) */
    uint8_t  rim_outer[CR_MAX_OWNED];       /* zero until an exact wheel purchase */
    uint8_t  rim_bought[CR_MAX_OWNED][CR_RIM_BOUGHT_BYTES];
    uint8_t  body_bought[CR_MAX_OWNED][CR_BODY_BOUGHT_BYTES];  /* v1 accessory purchase record */
    uint32_t paint[CR_MAX_OWNED][CR_PAINT_SLOTS];
    /* TLV 11: earned magazine bits in career order, earned DVD bits by star level,
     * and the current car rating. The migration flag is only used while loading. */
    uint32_t mag_mask, dvd_mask, stars;
    uint8_t covers_migrate;
    /* Task AP (TLV 10): per owned car, the four graphics-shop vinyl layers. design = ug_hash of the upper-cased
     * design token (0 = empty layer); colour[] = part keys into cd->paint[] of the VINYL group (0 = stock). */
    CrVinyl vinyl[CR_MAX_OWNED][CR_VINYL_LAYERS];
    uint8_t outrun_wins[CD_MAX_STAGES]; /* TLV 13, wins per stage */
    uint8_t outrun_result_seen; /* CORE byte 3 from schema 12, previously reserved */
    uint32_t stage_rep[CD_MAX_STAGES];  /* TLV 16, reputation and number of the race wins of each stage */
    uint16_t stage_wins[CD_MAX_STAGES];
    uint32_t extra_visual[CR_MAX_OWNED][CD_VISUAL_SLOTS]; /* TLV 12, retail slot to part key */
    uint32_t decal_layout[CR_MAX_OWNED][CR_DECAL_ZONES]; /* zero retains the earlier layout */
    uint32_t decal_colour[CR_MAX_OWNED][CR_DECAL_SLOTS]; /* zero uses the original texture */
    uint32_t unique_done[CD_UNIQUE_OPPORTUNITIES];
    uint16_t unique_perf[CR_MAX_OWNED];
    uint8_t tuning[CR_MAX_OWNED][5][41]; /* retail normalized tuning records, neutral = 100 */
    uint32_t active_race[CR_ACTIVE_MAX], race_seed; /* optional TLV 17: hashes and repeatable PRNG state */
    uint8_t nactive, races_ready;
    uint32_t shop_seen[CD_MAX_SHOPS];   /* optional TLV 18: hashes of the shops the player has found */
    uint8_t nshop_seen, shops_ready;
} CareerState;

/* Physics-facing snapshot; consumers remain untraced (docs/parity/CRIB-DYNO.md). */
const uint8_t (*cr_physics_tuning(const CareerState *s))[41];
/* Saved-car slot selected by the career event type; unknown types use slot 0. */
int cr_event_tuning_slot(int event_type);

typedef struct CrResult {
    uint32_t race_hash;
    int place, ncars, failed, aborted;
    double seconds;
    /* Winner and runner-up times, drift scores or multi-heat URL points.
     * Zero runner-up means the result has no positive second-place metric. */
    double winner_metric, runner_up_metric;
} CrResult;
typedef struct CrReward { int32_t cash, rep; } CrReward;
/* Optional replacement for the default career reward. */
typedef CrReward (*CrRewardFn)(void *user, const CdRace *race, const CrResult *res, int first_win);
typedef struct CrOutcome { CrReward reward; int first_win, stage_before, stage_after; } CrOutcome;

uint32_t cr_race_purse(const CareerState *s, const CareerData *cd, const CdRace *race);
int32_t cr_apply_outrun(CareerState *s, const CareerData *cd, int won);
int cr_outrun_result_seen(const CareerState *s, const CareerData *cd);

/* started=1, stage=1, intro_done=1 (Stage 0 skipped); owned = {car}, region unknown. */
void cr_new(CareerState *s, const CareerData *cd, const char *car);
/* New career at Stage 0 (story start): started=1, stage=0, no car owned, bank 0 (Defaults: starting cash 0). region is
 * the car-unlock column (0 A, 1 B; anything else stores CR_REGION_UNKNOWN). */
void cr_new_stage0(CareerState *s, const CareerData *cd, int region);
/* ---- retail career start sequence (docs/parity/M6-CAREER.md) ---- */
/* [inferred] The scripted drive of the opening is the current stage's first playable (non-scripted), hidden,
 * scripted-unlocked race with no unlock argument ([data] Stage 0: STAGE_0_CIRCUIT_0, event 4011, 2 laps).
 * Race index, or -1 when the stage has none. */
int  cr_intro_race(const CareerState *s, const CareerData *cd);
/* [data] The stage's scripted opening: the car-lot objective row - a scripted objective with no unlock argument
 * that opens a car lot (retail DDAY_EVENT_A, which opens CC_CAR_LOT_1). Race index, or -1 when the stage has
 * none. Retail rides the opening's story car on this row, not on the drive row cr_intro_race finds. */
int  cr_intro_lot(const CareerState *s, const CareerData *cd);
/* [data] The car the scripted drive must be driven in: the opening's preset_hash names a GLOBALB 0x80030220 row
 * (cd->preset[]), and that row carries the car folder (DDAY_PLAYER_CAR = 350Z). Retail names it on the car-lot
 * objective rather than on the drive row, so the preset is the race's when it carries one, else the lot row's
 * (lot, a cr_intro_lot index). Writes the car into out when it is installed (inst, car folder names); 0 (out
 * emptied) when neither row has a preset, the table is missing, or the car is not installed. */
int  cr_intro_car(const CareerData *cd, int lot, const CdRace *race, const char *const *inst, int n, char out[32]);
/* Retail state after the prologue: Stage 0 with intro_done=1, bank 0, the scripted car *lent* - driven as s->car but
 * NOT in owned[], so it cannot be stored, upgraded or sold and the player still has to buy a starter car - and the
 * car-lot objective left open for that purchase to close (cr_lot_buy resolves an objective whose shop is a car lot). */
void cr_new_intro(CareerState *s, const CareerData *cd, const char *car, int region);
/* [data] Post-prologue spawn: the opening's own locator zone ([data] Stage 0: CIRCUIT_0, the zone the drive race
 * is parked on) at its centre; data without that locator falls back to the corner of the zone grid. out =
 * {x, y, 0, 0} (the host picks the nearest road and its heading). 0 when no zone names a spot. */
/* The hand-over pose cr_intro_spawn writes for a retail-shaped opening, exposed so the host can name it in
 * its log line instead of restating numbers that belong to the rule. See career.c for the measurement. */
#define CR_INTRO_PARK_X  1690.0f
#define CR_INTRO_PARK_Y  -940.0f
#define CR_INTRO_PARK_Z    24.4f
#define CR_INTRO_PARK_H 1.5707963f
/* The hand-over pose: [data] the ForwardStartingPosition marker's slot 0 (TrackPosMarkersFreeRoam), heading in
 * radians as every other marker; CR_INTRO_PARK_* only when the data has no such marker. Returns 1 for the marker. */
int  cr_intro_park(const CareerData *cd, float out[4]);
int  cr_intro_spawn(const CareerData *cd, const CdZone *zone, int nzone, float out[4]);
/* [inferred] car-unlock column for the installed cars (car folder names): the column whose every unlockable car
 * (non-zero race) is installed; both or neither -> 0 (A). */
int  cr_region_pick(const CareerData *cd, const char *const *inst, int n);
/* Active events of the current stage that can be entered (0x527d30, 0x513510): not won yet, SUV events only in an SUV,
 *   mode URL after arg >> 16 world wins, mode URL_FINAL also after the required covers and the sponsor and URL wins in
 *   its argument, mode SCRIPTED after the race of the same stage it names. When the last race of the career is open it
 *   is the only event. Sponsor events require a signed contract. Hidden events count too: cr_list leaves them out.
 * Scripted story events (type CD_TYPE_SCRIPTED, DDAY_EVENT_A/B) are objectives (cr_objective), never map races. */
int  cr_available(const CareerState *s, const CareerData *cd, int race);
/* Entry conditions alone; availability also requires membership in the saved active list. */
int  cr_eligible(const CareerState *s, const CareerData *cd, int race);
/* Retain unfinished current-stage events and replenish the retail type/hidden limits. */
void cr_refresh(CareerState *s, const CareerData *cd);
/* Start value of the race choice for careers without one yet. 0 (the default) gives the same races every time. */
void cr_race_seed(uint32_t seed);
int  cr_list(const CareerState *s, const CareerData *cd, int *out, int cap);          /* available race indices for the map, without the hidden ones */
/* Race whose locator zone contains (x, y) and that is available, or -1. Inside = point in the zone's 4-point polygon. */
int  cr_zone_hit(const CareerState *s, const CareerData *cd, float x, float y);
/* Move on when the stage is already complete (a save written under older rules). 1 when the stage changed. */
int  cr_advance(CareerState *s, const CareerData *cd);
/* Applies one finished attempt. Unknown race -> 0. Always bumps attempts/entered; a win sets CR_REC_WON, best_place,
 * won++; the reward (from fn, or the retail policy if fn is NULL) is added to bank/rep only once per race
 * (CR_REC_PAID). Advances s->stage while cr_stage_complete holds and the next stage exists. Returns 1. */
int  cr_apply(CareerState *s, const CareerData *cd, const CrResult *r, CrRewardFn fn, void *user, CrOutcome *out);
/* [inferred] a stage whose final_race is a scripted event (Stage 0: DDAY_EVENT_B) completes when that event is done.
 * Otherwise first wins (world + sponsor + URL) in the current stage >= req_total && URL wins >= req_url &&
 * (nsponsors == 0 || sponsor wins >= req_sponsor). DVD covers are not tracked in S1 and count as met. */
int  cr_stage_complete(const CareerState *s, const CareerData *cd);
int  cr_stage_wins(const CareerState *s, const CareerData *cd, int stage);           /* first wins in that stage */
/* Mode-3 opponent value from the stage row and the number of occupied entries
 * in retail's three progression arrays. The caller supplies that count. */
/* Event ID arrays read by the stage opponent calculation. These are separate
 * from the host's win records and require the retail insertion sources. */
typedef struct CrStageEvents {
    uint32_t world[35], sponsor[4], url[10];
} CrStageEvents;
void cr_stage_event_record(CrStageEvents *events, const CdRace *race);
int cr_stage_event_count(const CrStageEvents *events);
int cr_stage_opponent_value(const CdStage *stage, int occupied, float *out);

/* Explicit retail completion entries and required award rows. These are not
 * the host's win records; callers must supply the actual completion state. */
typedef struct CrCompletionEntry { uint32_t id; uint8_t status; } CrCompletionEntry;
typedef struct CrRequiredAward { uint32_t id; uint8_t stage, required; } CrRequiredAward;
/* Returns 1 if complete, 0 if incomplete, -1 for invalid arguments. On a
 * new completion advances *current_stage only when it equals stage->index. */
int cr_stage_completion_step(const CdStage *stage, const CdRace *events, size_t nevents,
                             const CrRequiredAward *awards, size_t nawards,
                             const CrCompletionEntry *entries, size_t nentries,
                             uint8_t *complete, int *current_stage);

/* Sponsors: index into cd->sponsor, -1 when unsigned. A stage offers only its own hashes.
 * [inferred] reputation is the average earned points per entered race; no style field was found.
 * Race selectors 1..5 map to circuit/drift/drag/sprint/Street X. Each contract selector requests
 * one active race; completed sponsor races reduce that discipline's request. Signing is paid once per stage. */
int cr_sponsor_current(const CareerState *, const CareerData *);
int cr_sponsor_eligible(const CareerState *, const CareerData *, int sponsor);
int cr_sponsor_pending(const CareerState *, const CareerData *);
int cr_sponsor_choose(CareerState *, const CareerData *, int sponsor);

/* ---- story objectives and shops (M6 car lot) ---- */
/* Current story objective: the first scripted event of the current stage that is not done and whose unlock_arg
 * (a race hash, 0 = none) is done. Race index or -1. Its shop_hash names the shop that resolves it. */
int  cr_objective(const CareerState *s, const CareerData *cd);
/* Marks the current objective done when shop is -1 or the objective's shop_hash is cd->shop[shop].hash, records it
 * (CR_REC_WON | CR_REC_PAID, no reward, not counted in won/entered), then advances stages like cr_apply.
 * 1 when an objective was completed. out (may be NULL) gets first_win=1 and stage_before/after. */
int  cr_objective_done(CareerState *s, const CareerData *cd, int shop, CrOutcome *out);
/* Shop of an open stage, found by the player if the data hides it (0x51313A), and its own condition met (0x512870). */
int  cr_shop_open(const CareerState *s, const CareerData *cd, int shop);
/* Safe height from the linked in-zone marker or GPS goal; 0 when absent/ambiguous. */
int  cr_shop_height(const CareerData *cd, int shop, float *height);
/* Marks the hidden shop whose zone contains (x, y, z) as found; its index when it is new, else -1. */
int  cr_shop_discover(CareerState *s, const CareerData *cd, float x, float y, float z);
/* Open shop at (x, y, z), within 8 m vertically when a safe height exists; else XY-only. */
int  cr_shop_hit(const CareerState *s, const CareerData *cd, float x, float y, float z);

/* Supported geometry categories, independent of yet-undecoded retail unlock tiers. */
int cr_shop_slot(int type, int slot);
/* Validates shop availability and changed categories before updating the active owned car.
 * Returns ST_OK / ST_E_ARG; the host saves transactionally after renderer acknowledgement. */
int cr_shop_install(CareerState *, const CareerData *, int shop, const GarageConfig *);
/* An explicit hood choice replaces an extra hood even when the underlying geometry matches. */
int cr_shop_install_part(CareerState *, const CareerData *, int shop, const GarageConfig *, int slot);
const GarageConfig *cr_car_config(const CareerState *);

/* Saved tuning slot for a career event's retail type byte. */
unsigned cr_race_tuning_slot(unsigned type);

/* ---- performance shop (docs/parity/PERF-PAINT.md) ---- */
enum { CR_PERF_OK = 0, CR_PERF_E_ARG = -1, CR_PERF_E_LOCKED = -2, CR_PERF_E_FUNDS = -3, CR_PERF_E_OWNED = -4 };
/* Unlock record 0x34A1C `id`, level 1..3: type 6 start, 0 never, 1 shop open (found by the player),
 * 2/3/4 {u16 count, u16 stage}: past that stage, or in it with count wins / sponsor wins / URL wins [inferred]. */
int  cr_unlock_ok(const CareerState *s, const CareerData *cd, uint32_t id, int lvl);
int  cr_perf_unlock_id(int cat);                                           /* category -> 0x34A1C id [inferred] */
int  cr_perf_level_open(const CareerState *s, const CareerData *cd, int cat, int lvl);
int  cr_perf_owned(const CareerState *s, int comp);                        /* on the active car */
/* comp >= 0: one component; comp < 0: the whole cat/lvl package (components not owned yet, 10% off [inferred]). */
int32_t cr_perf_price(const CareerState *s, const CareerData *cd, int shop, int cat, int lvl, int comp);
int  cr_perf_bought(const CareerState *s, int comp);                       /* installed or in the garage */
int  cr_perf_worse(const CareerState *s, const CareerData *cd, int comp);  /* it replaces a part of a higher level (0x521c10) */
/* CC_MEGALOW sells Street and Pro at 20% off the package (0x541641, 0x5627c3), the others all three at 10%. */
int  cr_perf_shop_levels(const CareerData *cd, int shop);
int  cr_perf_shop_discount(const CareerData *cd, int shop);
/* Projects the package onto the installed bits. Requires an active owned car and a valid category and level. */
void cr_perf_preview_package(const CareerState *s, const CareerData *cd, int cat, int lvl, uint32_t out[3]);
/* Projects a package onto the rebuilt installed mask, including visual aero. */
void cr_perf_preview_effective_package(const CareerState *s, const CareerData *cd, int cat, int lvl, uint32_t out[3]);
/* The same for one component. */
void cr_perf_preview_effective_part(const CareerState *s, const CareerData *cd, int comp, uint32_t out[3]);
/* Validates shop (an open performance shop), unlock, funds and ownership; installs (exclusive components are
 * replaced), debits the bank. Returns CR_PERF_*; *charged = amount paid. */
int  cr_perf_buy(CareerState *s, const CareerData *cd, int shop, int cat, int lvl, int comp, int32_t *charged);
/* Upgrade fraction per category/axis in [0,1]: clamped sum of the installed components' axis shares [data]. */
void cr_perf_fraction(const CareerState *s, const CareerData *cd, float u[CD_PERF_CATS][4]);
/* Rebuilds the aero component flags from the active car's visual parts. */
void cr_perf_effective_mask(const CareerState *s, const CareerData *cd, uint32_t out[3]);
void cr_perf_mask_fraction(const CareerData *cd, const uint32_t mask[3], float u[CD_PERF_CATS][4]);
int  cr_perf_level_of(float u);                                            /* 0..3 at 0.325/0.655/0.995 [inferred] */

/* ---- paint (graphics) shop ---- */
/* Slot per paint group: GLOSS/METAL/PEARL -> 0 body, RIM 1, CALIPER 2, MUFFLER 3, HOSE 4, VINYL 5 (vinyl colour). */
int  cr_paint_slot(int group);
/* 0x34A1C unlock id per group [inferred, docs/parity/PERF-PAINT.md]: 76 body (also hose/vinyl), 77 rims,
 * 78 muffler, 79 calipers. Level = the paint's own level. */
int  cr_paint_unlock_id(int group);
int  cr_paint_open(const CareerState *s, const CareerData *cd, int paint);   /* paint = index into cd->paint[] */
int32_t cr_paint_price(const CareerData *cd, int paint);   /* 0x34A1C level `b` field (0x514280); 0 when absent */
/* Shop must be an open paint shop; installs the colour in its slot on the active car and debits the bank.
 * Returns CR_PERF_* codes (OWNED = that colour is already in the slot). */
int  cr_paint_buy(CareerState *s, const CareerData *cd, int shop, int paint, int32_t *charged);
uint32_t cr_paint_installed(const CareerState *s, int slot);   /* part key or 0 (stock) on the active car */

/* ---- career status: covers, star rating, per-stage progress (docs/parity/CAREER-STATUS.md) ---- */
/* Retail cover indices used by save slots and front-end artwork. */
typedef struct CrCover { uint8_t stage, n; } CrCover;                 /* magazine: Nth world win in stage S */
const CrCover *cr_cover_magazine(int i);                              /* i in 0..CR_MAG_COVERS-1, else NULL */
int  cr_cover_dvd_stars(int i);                                       /* i in 0..CR_DVD_COVERS-1 -> 1..10, else 0 */
int  cr_mag_index(int stage, int nth_win);                            /* mask index or -1 (no such cover) */
/* Install or clear a catalogue part in a supported retail slot on the active
 * car. This is a data-layer operation, with no shop purchase or unlock checks. */
/* Retail visual shop tree. Legacy geometry leaves use a GARAGE_* slot. */
enum {
    CR_VIS_BODY = CD_VISUAL_SLOTS, CR_VIS_SPECIALTY, CR_VIS_DECALS, CR_VIS_COLOURS,
    CR_VIS_CARBON, CR_VIS_NEON, CR_VIS_GAUGES, CR_VIS_AUDIO, CR_VIS_COMPONENTS,
    CR_VIS_WINDSHIELD, CR_VIS_REAR_WINDOW, CR_VIS_LEFT_DOOR, CR_VIS_RIGHT_DOOR,
    CR_VIS_LEFT_QUARTER, CR_VIS_RIGHT_QUARTER, CR_VIS_HOOD_DECALS,
    CR_VIS_CABIN, CR_VIS_LEGACY
};
typedef struct CrVisualMenu {
    int id;
    uint32_t label, icon;
    const char *fallback;
} CrVisualMenu;
typedef struct CrVisualOffer {
    const CdVisualPart *part;
    int price, open, installed;
} CrVisualOffer;
#define CR_VIS_MAX_MENU 16
#define CR_VIS_MAX_OFFERS 256
enum { CR_VIS_E_SAVE = -5 };
int cr_visual_menu(int group, CrVisualMenu out[CR_VIS_MAX_MENU]);
int cr_visual_menu_state(int group, const CareerState *s, CrVisualMenu out[CR_VIS_MAX_MENU]);
/* Resolve an old kit preset to its individual garage model, beneath any hood overlay. */
int cr_body_model_value(const CareerState *, const CareerData *, int slot);
/* Body shop entry: `value` is a garage menu value, or a rim style of `brand`. Fills price, gate and
 * catalogue row; returns 0 for stock and for values the parts table does not list (free, open). */
int cr_body_offer(const CareerState *, const CareerData *, int slot, int value, const char *brand,
                  CrVisualOffer *out);
/* Ordinary rim styles and sizes occupy different lists in the original.
 * Empty brands remain in the menu. The final brand is always Stock. */
#define CR_RIM_BRANDS 16
typedef struct CrRimBrands {
    int count, start[CR_RIM_BRANDS];
    const char *name[CR_RIM_BRANDS];
} CrRimBrands;
int cr_rim_catalogue(const CareerState *, const CareerData *, GarageRims *, CrRimBrands *);
/* The browser displays the nominal amount even when refitting is free. */
int cr_rim_price(const CareerData *, const CdVisualPart *);
int cr_spinner_catalogue(const CareerState *, const CareerData *, GarageRims *, CrRimBrands *);
int cr_spinner_offer(const CareerState *, const CareerData *, unsigned rim_id, CrVisualOffer *out);
int cr_rim_offer(const CareerState *, const CareerData *, unsigned rim_id, CrVisualOffer *out);
/* Resolve a precise career choice for preview or driving, independent of price. */
const CdVisualPart *cr_rim_part(const CareerData *, const char *car, const GarageConfig *);
int cr_body_cost(const CareerState *, const CareerData *, const GarageConfig *);
/* 0x539d00: the category shows the lock because nothing but its stock part is open. */
int cr_visual_menu_locked(const CareerState *, const CareerData *, int group, unsigned slot);
int cr_audio_mount_available(const CareerState *, const CareerData *, unsigned slot);
int cr_visual_offers(const CareerState *, const CareerData *, int group, unsigned slot,
                     CrVisualOffer out[CR_VIS_MAX_OFFERS]);
enum { CR_DECAL_LAYOUT_FIRST = CD_VISUAL_SLOTS + 64,
       CR_DECAL_COLOUR_FIRST = CR_DECAL_LAYOUT_FIRST + CR_DECAL_ZONES };
int cr_decal_layout_set(CareerState *, unsigned zone, uint32_t key);
int cr_decal_colour_set(CareerState *, unsigned placement, uint32_t key);
uint32_t cr_visual_decal_texture(const CdVisualPart *,unsigned slot);
uint32_t cr_visual_decal_model(const char *car,unsigned zone,int widebody);
const CdVisualPart *cr_visual_preview_part(const CareerState *,const CareerData *,
                                            unsigned slot,unsigned preview_slot,uint32_t preview_key);
void cr_visual_preview_config(const CareerState *,const CareerData *,unsigned preview_slot,
                              uint32_t preview_key,N2CarConfig *);
void cr_visual_config(const CareerState *, const CareerData *, GarageConfig *);
void cr_visual_request_config(const CareerState *, const CareerData *, const GarageRequest *, GarageConfig *);
int cr_visual_buy(CareerState *, const CareerData *, int shop, int group, unsigned slot, uint32_t key);
int cr_install_visual_part(CareerState *s, const CareerData *cd, unsigned slot, uint32_t key);
enum { CR_STAR_POINTS = 500 };   /* one star of the visual rating, 0x7fa230 */
int cr_visual_points(const CareerState *s, const CareerData *cd);
/* The same with a paint, or a vinyl on a layer, tried on the active car. */
int cr_visual_points_paint(const CareerState *s, const CareerData *cd, int slot, uint32_t key);
int cr_visual_points_vinyl(const CareerState *s, const CareerData *cd, int layer, const char *design, int full);
/* Whole stars from the installed retail visual part points, for DVD gates and status. */
int  cr_star_rating(const CareerState *s, const CareerData *cd);
/* Queues eligibility messages and refreshes the current rating. Returns the earned total.
 * Legacy saves can restore previously earned covers without issuing a payout. */
int  cr_covers_sync(CareerState *s, const CareerData *cd);
typedef enum { CR_AWARD_NONE, CR_AWARD_MAGAZINE, CR_AWARD_DVD, CR_AWARD_UNIQUE } CrAwardKind;
typedef enum { CR_AWARD_IDLE, CR_AWARD_DRIVE, CR_AWARD_CONFIRM, CR_AWARD_PREVIEW,
               CR_AWARD_CHOOSE, CR_AWARD_REWARD } CrAwardPage;
typedef struct { CrAwardKind kind; int index; } CrAward;
typedef struct { CrAward award; CrAwardPage page; double remaining; int cash; } CrAwardFlow;
typedef struct { uint32_t key; int slot; const char *name; } CrUniqueChoice;
#define CR_UNIQUE_CHOICES 67
CrAward cr_award_at(const CareerState *, const CareerData *, float x, float y);
int cr_award_start(CrAwardFlow *, const CareerState *, const CareerData *, CrAward);
void cr_award_tick(CrAwardFlow *, const CareerState *, const CareerData *, float x, float y, double dt);
int cr_award_zone(const CareerData *, CrAward);
int cr_award_has_preview(const CareerData *, CrAward);
int cr_award_confirm(CrAwardFlow *, CareerState *, const CareerData *, int choice);
int cr_unique_choices(const CareerState *, const CareerData *, int index, CrUniqueChoice out[CR_UNIQUE_CHOICES]);
int  cr_mag_won(const CareerState *s, int i);                         /* 0/1, i out of range -> 0 */
int  cr_dvd_won(const CareerState *s, int i);
int  cr_mag_count(const CareerState *s);
int  cr_dvd_count(const CareerState *s);
/* DVD stage requirements use earned covers from that stage. */
int  cr_dvd_cap_stage(const CareerData *cd, int stage);               /* highest star level stage S offers, 0 = none */
int  cr_dvd_covers_met(const CareerState *s, const CareerData *cd, int stage);
/* Progress lines for UI_Status_Region / UI_Status_Career. Wins in a category for a stage (-1 = all counted
 * categories, CD_CAT_* otherwise); the world counter counts CD_CAT_WORLD only, which is what the magazine
 * condition and the retail "World Event Wins:" row both mean. */
int  cr_wins_in(const CareerState *s, const CareerData *cd, int stage, int cat);
int  cr_world_wins_stage(const CareerState *s, const CareerData *cd, int stage);
/* Lifetime World Event wins across every stage, for statistics. */
int  cr_world_wins_total(const CareerState *s, const CareerData *cd);
/* Region completion percent for stage S (0..100+): wins in the stage over req_total, the same ratio the stage
 * requirement uses; 100 when req_total is 0. [inferred] retail's own sample is "120.00%", i.e. uncapped. */
int  cr_region_percent(const CareerState *s, const CareerData *cd, int stage);
/* Win percent for the "Win Percent:" row: lifetime wins over lifetime entries, 0..100 (0 when nothing entered). */
int  cr_win_percent(const CareerState *s);
/* ---- vinyl shop (graphics): docs/parity/VINYLS.md ----
 * Designs have no global id table (the list lives per car, inside CARS/<CAR>/VINYLS.BIN, and the texture keys do
 * not overlap between cars), so career state stores cd_hash of the upper-cased design token. The four layer slots
 * are retail's VINYL_LAYER_1..4; colours are VINYL-group paint part keys of the design's A/B/C channels. */
enum { CR_VINYL_GROUPS = 28 };   /* CdVisualPart.variant of a vinyl the shop knows */
/* The parts-list entry of a design, by its full name with or without the car's; NULL = not a shop design. */
const CdVisualPart *cr_vinyl_part(const CareerData *cd, const char *design, const char *car);
uint32_t cr_vinyl_hash(const char *token);                       /* cd_hash of the upper-cased token */
const CrVinyl *cr_vinyl_layer(const CareerState *s, int layer);  /* active car's layer, or NULL */
/* Unlocked for the shop: category of its group and level (docs/parity/VINYLS.md); rewards never are. */
int  cr_vinyl_open(const CareerState *s, const CareerData *cd, const char *design, const char *car);
/* Layer slots trade at a paint shop (the retail graphics shop sells paint and vinyls together). */
int  cr_vinyl_shop_open(const CareerState *s, const CareerData *cd, int shop);
/* Layer that wears a design taking all four (CdVisualPart.full), -1 = none. */
int  cr_vinyl_full_layer(const CareerState *s, const CareerData *cd);
/* Language key of why this car cannot wear the design (carbon parts), 0 = it can. */
uint32_t cr_vinyl_refusal(const CareerState *s, const CareerData *cd, const char *design, const char *car);
/* One notice upon entering the Hoods list, before selecting a part. */
uint32_t cr_hood_warning(const CareerState *s, const CareerData *cd, int carbon);
/* Language key of what fitting this visual part would take off the car, 0 = nothing. Slot 9 with key 0 is any plain hood.
 * CR_WARN_CARBON_KIT is itself the purchase question. */
enum { CR_WARN_CARBON_KIT = (int)0xee2c85bbu };
uint32_t cr_visual_warning(const CareerState *s, const CareerData *cd, unsigned slot, uint32_t key);
/* Price of a design, -1 = locked. */
int32_t cr_vinyl_price(const CareerState *s, const CareerData *cd, const char *design, const char *car);
/* Validates shop, design, colour channels (open VINYL-group colours), funds and a real change; installs the layer
 * and debits the bank. design "" or NULL removes the layer (free). Returns CR_PERF_* (OWNED = no change). */
int  cr_vinyl_buy(CareerState *s, const CareerData *cd, int shop, int layer, const char *car,
                  const char *design, const uint32_t colour[CR_VINYL_COLORS], int32_t *charged);

/* Ordered, unique receipts keyed by name hash, stable across table reorderings.
 * Receive returns 1 only for a new receipt. Read returns 1 only for a held message. */
int cr_sms_receive(CareerState *, uint32_t hash, int read);
int cr_sms_read(CareerState *, uint32_t hash);
int cr_sms_delete(CareerState *, uint32_t hash);
int cr_sms_unread(const CareerState *);
/* Evaluate progress-backed conditions. shop is a discovered shop index, or -1.
 * migrate marks implied receipts read; elapsed is seconds in this roam session.
 * Timing and trigger mappings are [inferred], documented in SMS-MAILBOX.md. */
int cr_sms_deliver(CareerState *, const CareerData *, int shop, double elapsed, int migrate);

/* ---- car lot ---- */
typedef struct CrLotCar { char name[32]; int32_t price; uint8_t owned, starter; } CrLotCar;
enum { CR_LOT_OK = 0, CR_LOT_E_SAME = -1, CR_LOT_E_LOCKED = -2, CR_LOT_E_FUNDS = -3, CR_LOT_E_ARG = -4, CR_LOT_E_FULL = -5, CR_LOT_E_SAVE = -6 };
/* Stock-car cost from GLOBAL 0x34600 +0x87c; 0 when absent/invalid. The first lot choice is free. */
int32_t cr_rule_car_price(const CareerData *cd, const char *car);
int  cr_owns(const CareerState *s, const char *car);
/* Cars on sale (same inventory at every lot): installed cars (inst, car folder names, in that order) that are
 * starters (no unlock race in the region column) or whose unlock race is won. Region: s->region, or
 * cr_region_pick when unknown. Returns the count written (<= cap). */
int  cr_lot_list(const CareerState *s, const CareerData *cd, const char *const *inst, int n, CrLotCar *out, int cap);
/* Buys car: CR_LOT_E_ARG (null / not installed), E_LOCKED (not on sale), E_SAME (already owned),
 * E_FULL (garage slots exhausted), E_FUNDS (bank < price); CR_LOT_OK appends car, makes it active and sets s->car,
 * region fixed when unknown, and a current objective resolved by a car lot (Stage 0: DDAY_EVENT_A) is completed.
 * out (may be NULL) is filled on OK (first_win = 1 when an objective was completed). */
int  cr_lot_buy(CareerState *s, const CareerData *cd, const char *const *inst, int n, const char *car, CrOutcome *out);

/* Save: st_container (settings.h) with block A = {u32 CR_MAGIC, u32 schema} and block B = TLV list
 * {u16 tag, u16 0, u32 len, data}: 1 CORE, 2 RACES, 3 CAR, 4 POSE, 5 OWNED {u8 n<=5, u8 active, u8 region, u8 0,
 * n x char[32]} (schema 2); unknown tags kept in extra[] and rewritten. Schema 1 (or a missing TLV 5) migrates to
 * owned = {car} (none when car is empty), active 0, region CR_REGION_UNKNOWN. Schema > CR_SCHEMA -> INCOMPATIBLE.
 * TLV 8 = ordered SMS receipts (schema 5); TLV 11 = {u32 mag_mask, u32 dvd_mask, u32 stars, u32 0}.
 * Schema 8 stores earned masks. Optional TLV 17 = {u32 seed, u32 count, count x u32 race hash}.
 * Optional TLV 0x4250 stores body purchases in garage order. See docs/parity/CAREER-SHOPS.md.
 * An absent active record is rebuilt by cr_load_sync or the host's Continue refresh using career data. */
size_t cr_serialize(const CareerState *s, uint8_t *out, size_t cap);   /* 0 if cap too small */
int  cr_parse(CareerState *s, const uint8_t *buf, size_t len);         /* ST_OK / ST_E_CORRUPT / ST_E_INCOMPATIBLE */
/* Files live at <root>/<profile>/CR_FILE_NAME. Save writes a temp file then renames it (atomic replace). */
int  cr_save_file(const char *root, const char *profile, const CareerState *s);   /* ST_OK or ST_E_* */
int  cr_load_file(const char *root, const char *profile, CareerState *s);         /* ST_E_NOTFOUND = no career yet */
/* Loads, reconciles older cover state, and refreshes the active races. cd NULL -> plain load. */
int  cr_load_sync(const char *root, const char *profile, CareerState *s, const CareerData *cd);
int  cr_copy_file(const char *root, const char *from, const char *to);            /* for profile rename; NOTFOUND ok */
#endif
