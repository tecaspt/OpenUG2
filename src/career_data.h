/* career_data.h -- retail career database reader (OpenUG2 milestone M6, slice S1).
 *
 * Parses, from the player's own retail data:
 *   - GLOBAL/GLOBALB.BUN, chunk 0x80034A10 (the FIRST one; a second, smaller copy is a demo career and is ignored):
 *       0x34A11 races (136-byte records), 0x34A18 stages (80-byte records), 0x34A1D string blob,
 *       0x34A12 shops (160-byte records, optional), 0x34A1F car unlocks (12-byte records, optional).
 *   - TRACKS/ROUTESL4RA/PathsFreeRoam.bin, chunk 0x3414A: race-locator zones (bbox, name hash, 4 XY points).
 *   - TRACKS/ROUTESL4RA/TrackPosMarkersFreeRoam.bin, chunk 0x34146: named position markers (car lot, crib, ...).
 * Field meanings are tagged in docs/parity/M6-CAREER.md ([data] / [inferred]). Every record keeps its raw bytes so a
 * later decode never needs a re-parse. Pure C99: no SDL, no GL, no globals. Buffers in, structs out; every read is
 * bounds-checked, so corrupt input returns 0 and never crashes.
 * Clean room: derived from data files only, never from the game executable. */
#ifndef OPENUG2_CAREER_DATA_H
#define OPENUG2_CAREER_DATA_H
#include "car_region.h"
#include <stddef.h>
#include <stdint.h>

#define CD_MAX_RACES   256
#define CD_MAX_STAGES  8
#define CD_MAX_ZONES   256      /* retail race, shop and award zones total 196 */
#define CD_MAX_MARKERS 64
#define CD_RACE_BYTES  136
#define CD_STAGE_BYTES 80
#define CD_MAX_SHOPS   32
#define CD_MAX_UNLOCKS 48
#define CD_MAX_SMS     192
#define CD_SHOP_BYTES  160
#define CD_UNLOCK_BYTES 12
#define CD_SMS_BYTES   20
#define CD_RACE_ZONE_MAX 20.0f   /* [data] race locator zones are 8x8 m */
#define CD_SHOP_ZONE_MAX 32.0f   /* [data] shop zones are 15..21.1 m wide (CRIB_1) */

/* unlock_mode (+0x0C) [inferred names] */
enum { CD_UNLOCK_SCRIPTED = 0, CD_UNLOCK_STAGE = 1, CD_UNLOCK_SPONSOR = 2, CD_UNLOCK_URL = 3, CD_UNLOCK_URL_FINAL = 4 };
/* category (+0x34) [inferred names] */
enum { CD_CAT_INTRO = 0, CD_CAT_SPONSOR = 1, CD_CAT_URL = 2, CD_CAT_WORLD = 3 };
/* race type (+0x0F) 3 = scripted story event (DDAY_EVENT_A/B): no locator zone, resolved by a shop visit */
#define CD_TYPE_SCRIPTED 3
#define CD_TYPE_DRIFT 5
/* shop type (+0x50) [inferred names] */
enum { CD_SHOP_CRIB = 0, CD_SHOP_PAINT = 1, CD_SHOP_BODY = 2, CD_SHOP_PERF = 3, CD_SHOP_CAR_LOT = 4,
       CD_SHOP_SPECIALTY = 5, CD_SHOP_UNIQUES = 6 };

typedef struct CdHeat { uint16_t track; uint8_t dir, laps; } CdHeat;          /* track = event id, e.g. 4101 */
#define CD_MAX_OPPONENTS 5
typedef struct CdRace {
    char     name[32], locator[24];      /* strings from the 0x34A1D blob (+0 / +6 offsets) */
    char     movie[24], win_movie[24];   /* +2 played before the race (0x499b7e), +4 played after its win (0x513a50); "" = none */
    uint32_t name_hash, locator_hash;    /* +0x08 / +0x28 (ug_hash of the names) */
    uint32_t unlock_arg;                 /* +0x10 */
    uint32_t purse;                      /* +0x30 cash */
    uint32_t rep_base;                   /* +0x14 raw field, unused by retail race reputation */
    uint32_t preset_hash;                /* +0x2C ug_hash of a preset car (DDAY_EVENT_A: DDAY_PLAYER_CAR), else 0 */
    uint32_t shop_hash;                  /* +0x3C ug_hash of the shop that resolves a scripted event, else 0 */
    uint8_t  unlock_mode, suv, type, category, stage, nai, hidden, nheat;   /* +0x0C +0x0D +0x0F +0x34 +0x37 +0x7C +0x7F */
    CdHeat   heat[4];                    /* +0x18, 4 bytes each; nheat = entries with track != 0 */
    int      kind;                       /* N2_RACE_* from race.h, mapped from `type` */
    char     opponent[CD_MAX_OPPONENTS][16]; /* first name also supplies the sender when nai is zero */
    uint8_t  raw[CD_RACE_BYTES];
} CdRace;
#define CD_MAX_SPONSORS 20
/* GLOBALB 0x34A1A tuning range descriptors, 24 bytes each [RE 0x59ae40, 0x512d54]: part ref +0, signed grade +4,
 * tuning id +5, interval rule +6 (see reports/parity/tuning-setter-RE.md), floats +8 / +0xC. Retail data has 62. */
#define CD_TUNE_DESC_BYTES 24
#define CD_MAX_TUNE_DESC 96
#ifndef CD_TUNE_DESC_DEFINED
#define CD_TUNE_DESC_DEFINED
typedef struct CdTuneDesc { uint32_t part; int8_t grade; uint8_t id, rule; float a, b; } CdTuneDesc;
#endif
#define CD_SPONSOR_BYTES 16
typedef struct CdSponsor {
    char name[32];
    uint32_t hash;
    uint16_t race_purse, signing, reputation;
    uint8_t race[4], raw[CD_SPONSOR_BYTES]; /* +4..7 discipline selectors */
} CdSponsor;
typedef struct CdStage {
    uint8_t  index, nsponsors, req_total, req_sponsor, req_url, req_dvd;     /* +0 +1 +0x42 ? +0x2E +0x2F */
    int16_t photo_multiplier;                                               /* +0x04 */
    uint16_t outrun_stake;                                                    /* +0x02 */
    uint32_t sponsor[5];                                                       /* +0x08 hashes */
    uint16_t sponsor_wins[5];            /* +0x1C world wins of the stage before each contract is offered (0x50069a) */
    uint32_t final_race;                 /* +0x28 race hash [inferred] the stage's final event (0 = none) */
    int16_t opponent_threshold;          /* +0x42, mode-3 occupied-entry threshold */
    float opponent_low, opponent_high;    /* +0x44, +0x48 */
    int8_t active_limit[6], hidden_limit; /* +30,+31,+33,+34,+32,+37; +41; -1 unlimited */
    uint8_t  raw[CD_STAGE_BYTES];
} CdStage;
typedef struct CdShop {
    char     name[32];                   /* +0x00 char[0x20] */
    char     movie[24];                  /* +0x20 char[0x18] story movie for the visit (CC_CAR_LOT_1 SCENE05, CRIB_1 SCENE06), "" = none */
    uint32_t hash, zone_hash;            /* +0x38 ug_hash(name) = marker name; +0x3C zone hash in PathsFreeRoam */
    char     platform[16];               /* +0x40 platform file, e.g. CARLOT01.BIN */
    uint8_t  type, known, open_stage;    /* +0x50 CD_SHOP_*; +0x9C condition CD_SHOP_IF_*; +0x9D first stage (0x513129) */
    uint8_t  hidden;                     /* +0x51: closed and off the map until the player has driven into it (0x51313A) */
    uint32_t known_arg;                  /* +0x74 race hash or win count of the condition (0x512870) */
} CdShop;
/* CdShop.known: when a shop of an open stage is really open (0x512870). */
enum { CD_SHOP_IF_ALWAYS = 0, CD_SHOP_IF_RACE = 1, CD_SHOP_IF_URL = 2, CD_SHOP_IF_WORLD = 3, CD_SHOP_IF_SPONSOR = 4 };
typedef struct CdCarUnlock { uint32_t car_hash, race[2]; } CdCarUnlock;   /* ug_hash(car folder), race A/B (0 = none) */
/* SMS/message table (+0x05) [inferred names]; +0x03 is in 1:1 correspondence with it over all 167 retail records. */
enum { CD_SMS_MSG = 1, CD_SMS_MAG = 3, CD_SMS_UNLOCK = 5, CD_SMS_TIP = 9 };
/* 0x34A17: one retail career message (SMS), 20-byte record. Field meanings and their evidence are in
 * docs/parity/SMS-TABLE.md; only +0x00 and the three constant bytes are certain, the rest are named by what
 * they hold, not by a guessed use. arg keeps all four bytes because the same slot is a self hash in the 42 tip
 * records, another table's name hash in 4 records, and two u16 args in the other 121. */
typedef struct CdSms {
    char     name[40];                   /* +0x00 u16 offset into the 0x34A1D blob (empty if out of range) */
    uint32_t name_hash;                  /* cd_hash(name); the record itself carries no name hash */
    uint8_t  trigger, cls, flag, kind;   /* +0x02 (14 values, unknown) +0x03 +0x04 +0x05 CD_SMS_* */
    uint32_t arg;                        /* +0x08 self hash / entity hash / two u16 args */
    uint16_t weight;                     /* +0x0C 0, 25 or 50 (non-zero only for tips); unknown meaning */
    uint32_t sender;                     /* +0x10 language key of the sender name (Labels.bin SMS_FROM_*) */
    uint8_t  raw[CD_SMS_BYTES];
} CdSms;
#define CD_SMS_ARG_LO(a) ((uint16_t)((a) & 0xFFFFu))      /* the +0x08 u16 half, where the pair reading applies */
#define CD_SMS_ARG_HI(a) ((uint16_t)(((a) >> 16) & 0xFFFFu))
/* Performance shop data (docs/parity/PERF-PAINT.md). 0x34A15: 30 package records {i32 cat, i32 lvl, i32 n,
 * n x 92-byte component descriptor}; component index = descriptor +0 (0..67). 0x34A14: 68-byte brands. 0x34A1C:
 * 40-byte unlock records {u32 id, 3 x {u16 a, u16 b, u8 type, u8 level, u16, u32 value}}. [data] layouts; meanings of
 * a/b and of unlock types 1..4 are [inferred] (see the doc). */
#define CD_PERF_CATS     10      /* 0 weight 1 transmission 2 nitrous 3 engine 4 turbo 5 suspension 6 brakes 7 ECU 8 tires 9 aero [inferred] */
#define CD_PERF_LEVELS   3
#define CD_PERF_COMPS    68
#define CD_PERF_PKG_BYTES 380
#define CD_PERF_DESC_BYTES 92
#define CD_MAX_BRANDS    48
#define CD_BRAND_BYTES   68
#define CD_MAX_ULK       128
#define CD_ULK_BYTES     40
typedef struct CdPerfComp {
    uint8_t  valid, cat, lvl, nbrand;   /* cat/lvl of the package that lists it */
    uint32_t name_key;                  /* language key (descriptor +4) */
    int32_t  price;                     /* descriptor +8, dollars [inferred] */
    uint32_t brand[8];                  /* ug_hash of brand keys (0x34A14) */
    float    axis[4];                   /* share of the category upgrade fraction; -1 = unused */
    int8_t   excl[5];                   /* mutually exclusive component indices, -1 = none */
    uint8_t  require[2];                /* prerequisite component index + 1; zero = none */
} CdPerfComp;
typedef struct CdPerfPkg { uint8_t n; int8_t comp[4]; } CdPerfPkg;
typedef struct CdBrand { char key[32], display[32]; uint32_t hash; } CdBrand;
typedef struct CdUnlockLvl { uint16_t a, b; uint8_t type, level; uint32_t value; } CdUnlockLvl;
typedef struct CdUnlock { uint32_t id; CdUnlockLvl l[3]; } CdUnlock;
/* 0x5153a2, table 0x515450: 2 counts world wins (0x5004d0), 3 URL wins (0x500520), 4 sponsor wins (0x5005a0). */
enum { CD_ULK_NEVER = 0, CD_ULK_SHOP = 1, CD_ULK_WINS = 2, CD_ULK_URL_WINS = 3, CD_ULK_SPONSOR_WINS = 4, CD_ULK_START = 6 };
/* Paint colours from the GLOBALB parts database (top-level chunk 0x80034602: 0x34604 parts x 14 bytes
 * {u32 key, u8, u8 flags (level = flags >> 5), u16, u16 name/4 into 0x34606, u16 attribute list into 0x3460C, u16};
 * 0x3460C u16 {count, indices into 0x34605}; 0x34605 {u32 key, u32 value} pairs). A paint is a part with RED, GREEN,
 * BLUE and a group attribute (key 0xEBB03E66) naming GLOSS/METAL/PEARL/RIM/CALIPER/MUFFLER/HOSE/VINYL [data]. */
#define CD_MAX_PAINT 512
enum { CD_PAINT_GLOSS = 0, CD_PAINT_METAL, CD_PAINT_PEARL, CD_PAINT_RIM, CD_PAINT_CALIPER, CD_PAINT_MUFFLER,
       CD_PAINT_HOSE, CD_PAINT_VINYL, CD_PAINT_GROUPS };
/* material: light-material hash from attribute 0x6BA02C05 (e.g. GLOSS_L1_COLOR01 -> REGPAINTGRAY) [data]; 0 if absent */
typedef struct CdPaint { uint32_t key, material; uint8_t group, level, rgb[3], gloss; char name[32]; } CdPaint;
typedef struct CdVinylPart { uint32_t key; int remap; char texture[32]; } CdVinylPart;
int cd_parse_vinyl_parts(CdVinylPart *parts, int capacity, const uint8_t *buf, size_t len);
typedef struct CdZone   { uint32_t hash; float cx, cy, poly[4][2];
                          float z; /* authored type-13 trigger height, zero when absent */
                          int gps[3]; /* record +20/+24/+28: the GPS goal x,y,z (read at 0x5294bc) */
                        } CdZone;                                                     /* hash = locator hash */
/* PathsFreeRoam 0x3414D road closures named BARRIERS_CAREER<stage> (0x5d5010). */
#define CD_MAX_BARRIERS 128
typedef struct CdBarrier { float x0, y0, x1, y1; uint32_t stages; } CdBarrier;       /* bit n = stage n */
typedef struct CdMarker { uint32_t hash; float x, y, z, heading; } CdMarker;
/* Scripted race cars (GLOBALB chunk 0x80030220, 824-byte records): a race's preset_hash names one of these and
 * the record carries the car that race must be driven in. Each record is {u32, u32, char[32] car folder at
 * +0x08, char[32] preset name at +0x28, stock-car record}. [data] the DDAY intro rows: DDAY_PLAYER_CAR = 350Z,
 * DDAY_PLAYER_CAR_OLD = LANCEREVO8, DDAY_PLAYER_CAR_OLD_RX8 = RX8 (docs/parity/M6-CAREER.md). */
#define CD_MAX_PRESET 40
#define CD_PRESET_BYTES 824
#define CD_PRESET_CAR  0x08
#define CD_PRESET_NAME 0x28
typedef struct CdPreset { char car[32], name[32]; uint32_t car_hash, name_hash; } CdPreset;
#define CD_MAG_COVERS 20
#define CD_DVD_COVERS 10
#define CD_UNIQUE_OPPORTUNITIES 8
typedef struct CdAwardDestination {
    uint32_t award_hash, zone_hash;
    uint8_t presentation;
} CdAwardDestination;
typedef struct CdInvitation {
    uint32_t event_hash, start_zone_hash, seconds;
} CdInvitation;
typedef struct CdUniqueOpportunity {
    CdInvitation invitation;
    CdAwardDestination destination;
    uint32_t sms_hash;
    uint8_t stage, wins, action;
    int8_t categories[3];
} CdUniqueOpportunity;
typedef struct CdMagazine {
    CdInvitation invitation;
    CdAwardDestination destination;
    uint32_t sms_hash, title_key;
    uint8_t stage, wins;
    int16_t photo_cash;
} CdMagazine;
#define CD_MAX_VISUAL_PARTS 16384
#define CD_VISUAL_CATEGORIES 86
#define CD_VISUAL_SLOTS 170
enum { CD_VISUAL_WIDEBODY = 6 };
typedef struct { uint8_t rgba[4], rgba2[4]; } CdNeonColour;
typedef struct CdVisualPart {
    uint32_t key, group, texture, material, spinner_texture;
    uint32_t model_a[2]; /* model keys for the two highest-LOD objects */
    uint32_t family; /* parts-table prefix, even for direct model keys */
    CdNeonColour neon;
    uint8_t rgb[3];              /* bulb and gauge colour attributes */
    uint8_t hud_index;
    uint16_t order; /* original parts-database row */
    uint8_t slot, level, variant; /* slot is the parts-table type byte */
    uint8_t carbon, texture_length, spinner, anim_style, vertical_split;
    uint8_t inner_radius, outer_radius; /* wheel dimensions, zero if absent or invalid */
    uint8_t colours;             /* a vinyl's own colours the player picks: NUMREMAPCOLOURS, 0 without REMAP */
    uint8_t full;                /* a vinyl that takes all four layers: NUMCOLOURS 64 */
    uint32_t language;           /* LANGUAGEHASH: text key of the name, or 0 */
    char name[40]; /* display name from 0x34606 */
} CdVisualPart;
#define CD_RIM_COUNT (24 * 16 * 3)
typedef struct CdRimIdentity {
    const char *brand;
    int style, index, inner;
    uint32_t key;
} CdRimIdentity;
typedef struct CareerData {
    CarRegion car_region;
    CdSponsor sponsor[CD_MAX_SPONSORS]; int nsponsor;
    CdTuneDesc tune_desc[CD_MAX_TUNE_DESC]; int ntune_desc;
    uint8_t tune_default_display[CD_MAX_TUNE_DESC];
    uint8_t tune_ascending_display[CD_MAX_TUNE_DESC]; /* default or explicit ascending bounds */
    float tune_display_low[CD_MAX_TUNE_DESC], tune_display_high[CD_MAX_TUNE_DESC];
    CdRace   race[CD_MAX_RACES];   int nrace;
    CdStage  stage[CD_MAX_STAGES]; int nstage;
    CdZone   zone[CD_MAX_ZONES];   int nzone;
    CdBarrier barrier[CD_MAX_BARRIERS]; int nbarrier;
    /* Neighbourhood polygons (PathsFreeRoam 0x3414A records whose hash is one of the retail district names in the
     * static table at 0x800c38; retail queries zone type 0x11 at the car every 8 frames, 0x5eb060). */
    struct { uint32_t hash; char name[24]; int n; float poly[16][2]; } hood[16]; int nhood;
    CdMarker marker[CD_MAX_MARKERS]; int nmarker;
    CdShop   shop[CD_MAX_SHOPS];   int nshop;       /* 0 when the table is missing */
    CdCarUnlock unlock[CD_MAX_UNLOCKS]; int nunlock; /* 0 when the table is missing */
    CdSms    sms[CD_MAX_SMS];      int nsms;        /* 0 when the table is missing */
    CdPerfComp perf_comp[CD_PERF_COMPS]; int nperf_comp;           /* valid entries; 0 when the table is missing */
    CdPerfPkg  perf_pkg[CD_PERF_CATS][CD_PERF_LEVELS];
    CdBrand    brand[CD_MAX_BRANDS]; int nbrand;
    CdUnlock   ulk[CD_MAX_ULK];      int nulk;
    CdPaint    paint[CD_MAX_PAINT];  int npaint;           /* 0 when the parts database is missing */
    CdPreset   preset[CD_MAX_PRESET]; int npreset;         /* 0 when the table is missing */
    CdMagazine magazine[CD_MAG_COVERS]; int nmagazine;
    CdUniqueOpportunity unique[CD_UNIQUE_OPPORTUNITIES]; int nunique;
    CdAwardDestination dvd_destination[CD_DVD_COVERS];
    uint32_t dvd_title_key[CD_DVD_COVERS]; /* award +0x28, base for _TITLE and _BODY */
    CdVisualPart visual_part[CD_MAX_VISUAL_PARTS]; int nvisual_part;
    int16_t visual_points[CD_VISUAL_CATEGORIES + 1][3];
    uint8_t widebody_stage, widebody_wins;
    struct { uint32_t car, paint; int32_t price; float suspension[2]; uint8_t type, outer_radius; } stock_paint[64]; int nstock_paint;
    uint32_t mirror_default;
    struct { uint32_t car, family; } mirror_family[64], spoiler_family[64];
    int nmirror_family, nspoiler_family;
    uint32_t spoiler_default;
    int16_t dvd_cash[CD_DVD_COVERS];
    uint32_t dvd_required;
    uint8_t dvd_stage[CD_DVD_COVERS];     /* indexed by stars minus one; 0 = absent */
    char     error[96];
} CareerData;
/* Highest-grade descriptor for tuning `id` among those whose part is installed (installed(part) != 0);
 * NULL when none applies [RE 0x59ae40]. */
const CdTuneDesc *cd_tune_desc(const CareerData *cd, int id, int (*installed)(uint32_t part, void *ctx), void *ctx);
int cd_find_ulk(const CareerData *cd, uint32_t id);   /* index into ulk[] or -1 */
int cd_parse_paint(CdPaint paint[CD_MAX_PAINT], const uint8_t *buf, size_t len);
uint32_t cd_spoiler_family(const CareerData *cd, const char *car);
uint32_t cd_mirror_family(const CareerData *cd, const char *car);
const CdVisualPart *cd_mirror_part(const CareerData *cd, const char *car, uint32_t key);
const char *cd_mirror_library(uint32_t family);
const CdVisualPart *cd_visual_part(const CareerData *cd, uint32_t key);
/* An identity defines the row key. Check catalogue presence and car fit separately. */
int cd_rim_for_index(int outer, int index, CdRimIdentity *out);
int cd_rim_identity(const CdVisualPart *part, CdRimIdentity *out);
int cd_rim_outer(const CareerData *cd, const char *car);
/* Additional installed slots use retail slot IDs. Returns the scoring category
 * for a compatible catalogue entry, or zero. Pass NULL part to query slot support. */
int cd_extra_visual_category(unsigned slot, const CdVisualPart *part);
const CdVisualPart *cd_extra_visual_part(const CareerData *cd, unsigned slot, uint32_t key);
int cd_find_paint(const CareerData *cd, uint32_t key); /* index into paint[] or -1 */
int cd_find_preset(const CareerData *cd, uint32_t name_hash); /* index into preset[] or -1 */

/* Each returns the number of records parsed (>0), or 0 with cd->error set. cd_parse_globalb also reads the shop,
 * car-unlock and SMS tables when present (missing or malformed -> nshop / nunlock / nsms 0, not an error).
 * cd_parse_zones keeps race
 * locator zones up to CD_RACE_ZONE_MAX and shop zones (cd->shop[].zone_hash) up to CD_SHOP_ZONE_MAX; when no races
 * and no shops are loaded it keeps every zone up to CD_RACE_ZONE_MAX. */
int cd_parse_globalb(CareerData *cd, const uint8_t *buf, size_t len);
/* Index of the neighbourhood containing (x, y), or -1. */
int cd_hood_at(const CareerData *cd, float x, float y);
int cd_parse_zones(CareerData *cd, const uint8_t *paths_freeroam, size_t len);
/* Road closures of the career stages; returns the number kept (0 when the table is missing). */
int cd_parse_barriers(CareerData *cd, const uint8_t *buf, size_t len);
int cd_parse_markers(CareerData *cd, const uint8_t *trackpos, size_t len);
/* Loads all three files under dataroot (career city L4RA). 1 ok (races, stages and zones all > 0), 0 error. */
int cd_load(CareerData *cd, const char *dataroot);
int cd_car_type(const CareerData *cd, const char *car);
int cd_find(const CareerData *cd, uint32_t name_hash);          /* race index or -1 */
int cd_find_zone(const CareerData *cd, uint32_t locator_hash);  /* zone index or -1 */
int cd_find_marker(const CareerData *cd, uint32_t hash);        /* marker index or -1 */
int cd_find_shop(const CareerData *cd, uint32_t hash);          /* shop index (by name hash) or -1 */
int cd_find_sms(const CareerData *cd, uint32_t name_hash);      /* sms index (by cd_hash(name)) or -1; the empty
                                                                 * name's hash never matches */
uint32_t cd_hash_continue(uint32_t hash,const char *s);
uint32_t cd_hash(const char *s);                                /* ug_hash of the upper-cased string */
#endif
