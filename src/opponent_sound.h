/* Opponent engine sound rules (retail CARSFX_AIEngine, 0x4610f0). Every opponent has its own voice;
 * it plays the CAR_nn bank of its engine record and never the .gin recordings. All opponents
 * together use at most three different records (0x463f60), chosen from lists per car class.
 * The distance law and the base levels come from the user's SOUND/MIXMAPS/MAPOUTPUT.mxb. */
#ifndef OPENUG2_OPPONENT_SOUND_H
#define OPENUG2_OPPONENT_SOUND_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define OPS_VOICES 8            /* 0x485729: slots of the opponent-car sound manager */
#define OPS_RECORDS 3
#define OPS_CUTOFF_OPEN 24000.0f

typedef struct {
    int loaded, from_player;    /* distance measured from the player's car, else from the camera */
    int curve[4];               /* curve kind per quarter turn, starting straight ahead */
    float far_m[4], near_m[4];  /* ahead, side, behind, side */
    float level_db;             /* engine level relative to the player's */
} OpsMix;

static inline uint32_t ops_u32(const unsigned char *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
/* Section `slot` of car map `map`: its item list, the item count, and the words left in the file. */
static inline const unsigned char *ops_section(const unsigned char *d, size_t n, unsigned map, unsigned slot,
                                               uint32_t *items, size_t *words) {
    if (n < 0x34) return NULL;
    size_t base = ops_u32(d + 0x10 + 4 * map);
    if (base > n || n - base < 32 || (ops_u32(d + base) & 0xffff) != map) return NULL;
    size_t at = ops_u32(d + base + 4 * slot);
    if (at > n - base || n - base - at < 16) return NULL;
    *items = ops_u32(d + base + at); *words = (n - base - at - 16) / 4;
    return d + base + at + 16;
}
/* Attenuation in dB of the item that feeds output 0, the engine (0x479030). */
static inline int ops_engine_db(const unsigned char *d, size_t n, unsigned map, float *db) {
    uint32_t items; size_t left;
    const unsigned char *p = ops_section(d, n, map, 4, &items, &left);
    for (uint32_t i = 0; p && i < items; i++) {
        if (left < 3) return 0;
        uint32_t id = ops_u32(p), words = 3 + (id >> 16 & 0xff);
        if (id >> 28 != 0xc || words > left) return 0;
        if ((ops_u32(p + 8) >> 4 & 0x7f) == 0) {
            *db = -(float)(ops_u32(p + 4) >> 16) / 100;
            return *db >= -100 && *db <= 0;
        }
        p += words * 4; left -= words;
    }
    return 0;
}
/* A normal-driving distance variant occupies six words. Its four quadrants use packed curve IDs. */
static inline int ops_distance_variant(const unsigned char *p, OpsMix *m) {
    uint32_t source = ops_u32(p), kinds = ops_u32(p + 4);
    static const int shift[4] = {28, 16, 24, 20};   /* 0x468654..0x4687d7 */
    if (source >> 24 != 0x90) return 0;             /* the first variant serves normal driving */
    m->from_player = (source >> 12 & 15) == 1;
    for (int k = 0; k < 4; k++) {
        uint32_t w = ops_u32(p + 8 + 4 * k);
        m->near_m[k] = (float)(w & 0x7fff); m->far_m[k] = (float)(w >> 16 & 0x7fff);
        m->curve[k] = (int)(kinds >> shift[k] & 15);
        if (m->curve[k] > 9 || m->far_m[k] <= m->near_m[k]) return 0;
    }
    return 1;
}
/* map: sound-car class, 2 opponents or 3 traffic; level_db is relative to class 1, the player. */
static inline int ops_mix_parse(const unsigned char *d, size_t n, unsigned map, OpsMix *out) {
    OpsMix m = {.loaded = 1};
    uint32_t items; size_t left; float player, rival;
    const unsigned char *p = ops_section(d, n, map, 2, &items, &left);
    if (!p || !items || left < 7 || ops_u32(p) >> 28 != 8) return 0;
    if (!ops_distance_variant(p + 4, &m)) return 0;
    if (!ops_engine_db(d, n, 1, &player) || !ops_engine_db(d, n, map, &rival)) return 0;
    m.level_db = rival - player;
    *out = m;
    return 1;
}
/* Resolve the output's distance reference and its normal-driving variant. */
static inline int ops_output_distance_parse(const unsigned char *d, size_t n, unsigned map, unsigned output, OpsMix *out) {
    if (!d || !out || map >= 9 || output > 255) return 0;
    uint32_t count; size_t left;
    const unsigned char *p = ops_section(d, n, map, 4, &count, &left);
    unsigned target = 0, found = 0;
    for (uint32_t i = 0; p && i < count; i++) {
        if (left < 3) return 0;
        uint32_t id = ops_u32(p), refs = id >> 16 & 255, words = 3 + refs;
        if (id >> 28 != 0xc || (id >> 8 & 255) != map || words > left) return 0;
        if ((id & 255) == output) {
            if (++found > 1) return 0;
            unsigned distances = 0;
            for (unsigned r = 0; r < refs; r++) {
                uint32_t v = ops_u32(p + 12 + 4 * r);
                if (v >> 28 != 9) continue;
                if ((v >> 16 & 255) != map || ++distances > 1) return 0;
                target = v & 255;
            }
            if (distances != 1) return 0;
        }
        p += words * 4; left -= words;
    }
    if (!found) return 0;
    p = ops_section(d, n, map, 2, &count, &left);
    OpsMix result = {.loaded = 1}; found = 0;
    for (uint32_t i = 0; p && i < count; i++) {
        if (!left) return 0;
        uint32_t id = ops_u32(p), variants = id >> 24 & 15;
        size_t words = 1 + 6 * variants;
        if (id >> 28 != 8 || (id >> 16 & 255) != map || !variants || words > left) return 0;
        for (unsigned v = 0; v < variants; v++) {
            const unsigned char *q = p + 4 + 24 * v;
            uint32_t source = ops_u32(q);
            if (source >> 24 != 0x90 || (source & 255) != target) continue;
            if ((source >> 16 & 255) != map || ++found > 1) return 0;
            if (!ops_distance_variant(q, &result)) return 0;
        }
        p += words * 4; left -= words;
    }
    if (!found) return 0;
    *out = result; return 1;
}
/* 0x468160: gain at x = 0 (near) .. 1 (far). Even kinds fall; the odd ones are the same run backwards. */
static inline float ops_curve(int kind, float x) {
    static const signed char mirror[10] = {-1, 0, -1, 2, -1, 4, -1, 6, -1, 8};
    x = fminf(1, fmaxf(0, x));
    if (kind < 0 || kind > 9) return 0;
    if (mirror[kind] >= 0) { kind = mirror[kind]; x = 1 - x; }
    float c = cosf(x * 1.57079633f), s = 1 - sinf(x * 1.57079633f);
    return kind == 0 ? c : kind == 2 ? c * c : kind == 4 ? s : kind == 6 ? s * s : 1 - x;
}
/* 0x468580. bearing: radians off the camera's view direction, either side. */
static inline float ops_distance_gain(const OpsMix *m, float metres, float bearing) {
    float turn = fmodf(bearing / 1.57079633f, 4);
    if (turn < 0) turn += 4;
    int a = (int)turn & 3, b = (a + 1) & 3;
    float f = turn - floorf(turn);
    if (!m->loaded || (metres > m->far_m[a] && metres > m->far_m[b])) return 0;
    return (1 - f) * ops_curve(m->curve[a], (metres - m->near_m[a]) / (m->far_m[a] - m->near_m[a])) +
           f * ops_curve(m->curve[a], (metres - m->near_m[b]) / (m->far_m[b] - m->near_m[b]));
}
/* 0x46f460: low-pass over camera distance, open at 6.5 m and closed 22 m further. */
static inline float ops_cutoff(float camera_m) {
    float g = ops_curve(4, (camera_m - 6.5f) / 22);
    return 725 + (OPS_CUTOFF_OPEN - 725) * g * g;
}
/* 0x45e1f0 and 0x45e290: 60% of the Doppler shift, within 0.8..1.2. */
static inline float ops_doppler(float opening_mps) {
    if (opening_mps < -171) opening_mps = -171;
    return fminf(1.2f, fmaxf(.8f, 1 + .6f * (343 / (343 + opening_mps) - 1)));
}
/* 0x473ce0: successive opponents are detuned in six steps of 1/160, -3..+2. */
static inline float ops_detune(int serial) { return (16000 + (float)((serial + 1) % 6 * 100 - 300)) / 16000; }

/* Shares at most three engine records among n opponents: own record while there is room, then the
 * loaded ones in turn (0x4698d0). use[k] indexes record[]; -1 = no sound. Returns records used. */
static inline int ops_assign(const int *own, int n, int record[OPS_RECORDS], int *use) {
    int count = 0, turn = 0;
    for (int k = 0; k < n; k++) {
        use[k] = -1;
        if (own[k] < 0) continue;
        for (int i = 0; i < count; i++) if (record[i] == own[k]) use[k] = i;
        if (use[k] < 0 && count < OPS_RECORDS) { record[count] = own[k]; use[k] = count++; }
    }
    for (int k = 0; k < n && count; k++) if (use[k] < 0) use[k] = turn++ % count;
    return count;
}

/* The records opponents of each sound class may use: three lists at 0x7ecaa8, 0x7ecae4 and 0x7ecb14, each
 * ended by -1, in the user's own speed2.exe. loaded = 0 when that file keeps them protected. */
#define OPS_CLASSES 3
#define OPS_LIST_MAX 16
typedef struct { int loaded, count[OPS_CLASSES], record[OPS_CLASSES][OPS_LIST_MAX]; } OpsLists;

/* section[c] = up to OPS_LIST_MAX + 1 little-endian words of list c, NULL when out of the file. */
static inline int ops_lists_parse(const unsigned char *const section[OPS_CLASSES], int records, OpsLists *out) {
    OpsLists l = {.loaded = 1};
    for (int c = 0; c < OPS_CLASSES; c++) {
        if (!section[c]) return 0;
        for (int i = 0;; i++) {
            uint32_t v = ops_u32(section[c] + 4 * i);
            if (v == 0xffffffffu) break;
            if (i == OPS_LIST_MAX || v >= (uint32_t)records) return 0;
            for (int j = 0; j < i; j++) if (l.record[c][j] == (int)v) return 0;
            l.record[c][l.count[c]++] = (int)v;
        }
        if (!l.count[c]) return 0;
    }
    *out = l;
    return 1;
}
static inline int ops_listed(const OpsLists *l, int cls, int record) {   /* 0x458e70 */
    for (int i = 0; i < l->count[cls]; i++) if (l->record[cls][i] == record) return 1;
    return 0;
}
static inline int ops_taken(const int record[OPS_RECORDS], int r) {
    return record[0] == r || record[1] == r || record[2] == r;
}
/* A record of the class that is not loaded yet; retail gives up after 100 draws (0x464080). */
static inline int ops_draw(const OpsLists *l, int cls, const int record[OPS_RECORDS], uint32_t *seed) {
    int r = -1;
    for (int tries = 0; tries <= 100; tries++) {
        *seed = *seed * 1664525u + 1013904223u;
        r = l->record[cls][(*seed >> 16) % (uint32_t)l->count[cls]];
        if (!ops_taken(record, r)) break;
    }
    return r;
}
/* 0x463f60: three records for all opponents, from the lists.
 *  1. The first car of a class whose own record is on the class list brings that record.
 *  2. A class still without one gets a random record of its list.
 *  3. Free places go to further cars, classes in turn: own record if listed and new, else a random one.
 *  4. The rest take the loaded records in turn, skipping those not on their class list.
 * own[k] < 0 = no sound. Same result layout as ops_assign. */
static inline int ops_assign_listed(const OpsLists *l, const int *own, const int *cls, int n, uint32_t seed,
                                    int record[OPS_RECORDS], int *use) {
    int by_class[OPS_CLASSES] = {-1, -1, -1}, cars = 0, count = 0;
    for (int i = 0; i < OPS_RECORDS; i++) record[i] = -1;
    for (int k = 0; k < n; k++) { use[k] = -1; cars += own[k] >= 0; }
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < n && count < OPS_RECORDS; k++) {
            if (own[k] < 0 || by_class[cls[k]] >= 0) continue;
            if (!pass && (!ops_listed(l, cls[k], own[k]) || ops_taken(record, own[k]))) continue;
            record[count] = pass ? ops_draw(l, cls[k], record, &seed) : own[k];
            by_class[cls[k]] = record[count]; use[k] = count++;
        }
    for (int c = 0, idle = 0; count < OPS_RECORDS && count < cars && idle < OPS_CLASSES; c = (c + 1) % OPS_CLASSES) {
        int k = 0;
        while (k < n && (own[k] < 0 || cls[k] != c || use[k] >= 0)) k++;
        if (k == n) { idle++; continue; }
        idle = 0;
        int mine = ops_listed(l, c, own[k]) && !ops_taken(record, own[k]);
        int r = mine ? own[k] : ops_draw(l, c, record, &seed);
        record[count] = r; use[k] = count++;
    }
    for (int k = 0, turn = 0; k < n && count; k++) {
        if (own[k] < 0 || use[k] >= 0) continue;
        int skip = 0;
        while (skip < count && !ops_listed(l, cls[k], record[(turn + skip) % count])) skip++;
        use[k] = (turn + skip) % count; turn = (use[k] + 1) % count;
    }
    return count;
}

/* The game's opponents have no engine simulation, so revs follow road speed through the car's gears.
 * This part is the project's own. */
typedef struct { int gear, started; float speed, quiet, load, last_m, opening; } OpsDrive;
/* redline_mps: road speed at the redline in each gear. Returns revs, 0 idle .. 1 redline. */
static inline float ops_drive_step(OpsDrive *d, const float *redline_mps, int gears, float mps, int braking, float dt) {
    mps = fabsf(mps);
    if (gears < 1 || !isfinite(mps)) return 0;
    if (d->gear < 0 || d->gear >= gears) d->gear = 0;
    while (d->gear + 1 < gears && mps > redline_mps[d->gear]) d->gear++;
    while (d->gear > 0 && mps < .8f * redline_mps[d->gear - 1]) d->gear--;
    d->quiet += dt;
    if (!d->started || mps < .5f) d->load = 0;
    else if (mps != d->speed) d->load = !braking && (mps - d->speed) / fmaxf(d->quiet, 1e-3f) > -.5f;
    if (!d->started || mps != d->speed) { d->speed = mps; d->quiet = 0; }
    d->started = 1;
    return fminf(1, mps / redline_mps[d->gear]);
}
#endif
