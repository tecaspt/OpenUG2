/* Levels of the in-game sound buses, from the user's own SOUND/MIXMAPS/MAPOUTPUT.mxb.
 *
 * Every retail sound object reads its volume from an output of its mix map (0x45e390): the output's
 * own attenuation, the sum of the buses it lists (parser 0x480270, items 0x479030), and a gain per voice
 * slot, all in 1/100 dB. A bus holds no level of its own: it adds up modifiers from 0 dB, and its second
 * word limits that sum, high half above and low half below (0x47909a, 0x467460). At rest it adds nothing.
 * The port keeps the player's engine at its full scale, so each output is expressed relative to it. Not modelled: the map's moving modifiers (nitrous, tunnels, speech
 * ducking, collisions). Also here: the tyre and road noise rules that feed those buses. */
#ifndef OPENUG2_MIX_LEVELS_H
#define OPENUG2_MIX_LEVELS_H
#include "opponent_sound.h"

/* linear, engine = 1; engine: its own level in the map; tyre: wheelspin, limit and side sounds relative to skid */
typedef struct { int loaded; float music, skid, road, engine, tyre[3]; } MixLevels;
/* Without the file: the project's own round values. */
#define MIX_LEVELS_BUILTIN {0, .65f, .60f, .40f, 1, {.7f, 1, .75f}}

/* Static level in dB of output `out` of map `map`: its own item, with every bus it refers to present and at rest. */
static inline int mix_output_db(const unsigned char *d, size_t n, unsigned map, unsigned out, float *db) {
    uint32_t items, buses = 0; size_t left, bleft = 0;
    const unsigned char *p = ops_section(d, n, map, 4, &items, &left);
    for (uint32_t i = 0; p && i < items; i++) {
        if (left < 3) return 0;
        uint32_t id = ops_u32(p), refs = id >> 16 & 0xff, words = 3 + refs;
        if (id >> 28 != 0xc || words > left) return 0;
        if ((id & 0xff) != out) { p += words * 4; left -= words; continue; }
        float sum = -(float)(ops_u32(p + 4) >> 16) / 100;
        for (uint32_t r = 0; r < refs; r++) {
            uint32_t ref = ops_u32(p + 12 + 4 * r);
            if (ref >> 28 != 3) continue;           /* the others are modifiers and distance laws */
            if ((ref >> 16 & 0xff) != map) return 0;
            const unsigned char *b = ops_section(d, n, map, 3, &buses, &bleft);
            if (!b) return 0;
            uint32_t k = 0;
            for (; k < buses; k++) {
                if (bleft < 2) return 0;
                uint32_t bid = ops_u32(b), bw = 2 + (bid >> 16 & 0xff);
                if (bid >> 28 != 0xd || bw > bleft) return 0;
                if ((bid & 0xff) == (ref & 0xff)) break;
                b += bw * 4; bleft -= bw;
            }
            if (k == buses) return 0;  /* a missing bus means a damaged file */
        }
        *db = sum;
        return sum >= -100 && sum <= 0;
    }
    return 0;
}
/* Power sum of the first two voices (left and right tyres) of an output, relative to one voice at 0 dB. */
static inline int mix_pair_gain(const unsigned char *d, size_t n, unsigned map, unsigned out, float *gain) {
    if (n < 0x34) return 0;
    size_t base = ops_u32(d + 0x10 + 4 * map);
    if (base > n || n - base < 32) return 0;
    size_t at = ops_u32(d + base + 4 * 5);
    if (at > n - base) return 0;
    const unsigned char *p = d + base + at; size_t left = (n - base - at) / 4;
    while (left > 0) {
        uint32_t id = ops_u32(p), count = id & 15;
        if (id >> 28 != 0xe || (id >> 16 & 0xff) != map || count + 1 > left) return 0;
        if ((id >> 8 & 15) == out) {
            float power = 0;
            for (uint32_t k = 0; k < count && k < 2; k++)
                power += powf(10, (float)(int16_t)(ops_u32(p + 4 + 4 * k) & 0xffff) / 1000);
            *gain = sqrtf(power);
            return count >= 2 && *gain <= 2;
        }
        p += 4 * (count + 1); left -= count + 1;
    }
    return 0;
}
/* Map voice lists are packed. The list position and the destination
 * at bits 16..19 need not agree (0x48067e..0x480698). */
static inline const unsigned char *mix_voice_list(const unsigned char *d, size_t n,
                                                 unsigned map, unsigned out, unsigned *length) {
    if (!d || n < 0x34 || map >= 9) return NULL;
    size_t base = ops_u32(d + 0x10 + 4 * map);
    if (base > n || n - base < 32) return NULL;
    size_t at = ops_u32(d + base + 4 * 5);
    if (at > n - base) return NULL;
    const unsigned char *p = d + base + at; size_t left = (n - base - at) / 4;
    while (left > 0) {
        uint32_t id = ops_u32(p), count = id & 15;
        if (id >> 28 != 0xe || (id >> 16 & 0xff) != map || count + 1 > left) return NULL;
        if ((id >> 8 & 15) == out) {
            *length = count;
            return p + 4;
        }
        p += 4 * (count + 1); left -= count + 1;
    }
    return NULL;
}
/* Voice k of an output, relative to 0 dB. */
static inline int mix_voice_gain(const unsigned char *d, size_t n, unsigned map, unsigned out, unsigned voice, float *gain) {
    unsigned count;
    const unsigned char *p = mix_voice_list(d, n, map, out, &count);
    if (!p || voice >= count) return 0;
    *gain = powf(10, (float)(int16_t)(ops_u32(p + 4 * voice) & 0xffff) / 2000);
    return *gain <= 2;
}
/* Gain by destination tag. Reject malformed or duplicate tags across the whole list. */
static inline int mix_destination_gain(const unsigned char *d, size_t n, unsigned map, unsigned out, unsigned destination, float *gain) {
    unsigned count, seen = 0, found = 0; float result = 0;
    if (!gain || destination >= 16) return 0;
    const unsigned char *p = mix_voice_list(d, n, map, out, &count);
    if (!p) return 0;
    for (unsigned i = 0; i < count; i++) {
        uint32_t v = ops_u32(p + 4 * i); unsigned tag = v >> 16 & 15;
        if (v >> 28 != 14 || (seen & (1u << tag))) return 0;
        seen |= 1u << tag;
        if (tag == destination) { result = powf(10, (float)(int16_t)(v & 65535) / 2000); found = 1; }
    }
    if (!found || !isfinite(result) || result > 2) return 0;
    *gain = result; return 1;
}
/* Type 8 uses global output 8, destination 3. Apply the scene player's
 * integer percent and 127-step conversion, then normalize to the engine. */
static inline int mix_blown_engine_gain(const unsigned char *d, size_t n, float *gain) {
    unsigned count;
    float scene, engine;
    const unsigned char *p = mix_voice_list(d, n, 0, 8, &count);
    if (!p || !mix_output_db(d, n, 0, 8, &scene) || !mix_output_db(d, n, 1, 0, &engine)) return 0;
    int found = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t v = ops_u32(p + 4 * i);
        if ((v >> 16 & 15) != 3) continue;
        if (found++) return 0;
        scene += (int16_t)(v & 0xffff) / 100.f;
    }
    if (!found || scene < -100 || scene > 0) return 0;
    int q15 = (int)fminf(32767, 32768 * powf(10, scene / 20));
    float level = (q15 * 100 / 32768) / (127.f * powf(10, engine / 20));
    if (level > 2) return 0;
    *gain = level;
    return 1;
}
/* Keeps *out when anything is missing or out of shape. Map 0 = globals (output 1: music in the game),
 * map 1 = the player's car (0 engine, 6 skids, 7 road noise). */
static inline int mix_levels_parse(const unsigned char *d, size_t n, MixLevels *out) {
    float engine, music, skid, road, skids, roads;
    if (!mix_output_db(d, n, 1, 0, &engine) || !mix_output_db(d, n, 0, 1, &music) ||
        !mix_output_db(d, n, 1, 6, &skid) || !mix_output_db(d, n, 1, 7, &road) ||
        !mix_pair_gain(d, n, 1, 6, &skids) || !mix_pair_gain(d, n, 1, 7, &roads)) return 0;
    out->music = powf(10, (music - engine) / 20);
    out->skid = skids * powf(10, (skid - engine) / 20);
    out->road = roads * powf(10, (road - engine) / 20);
    out->engine = fminf(1, powf(10, engine / 20));
    static const unsigned voice[3] = {0, 2, 1};      /* 0x460da7..0x460e0c: wheelspin, limit, side */
    float tyre[3]; int all = skids > 0;
    for (int k = 0; k < 3; k++) all &= mix_voice_gain(d, n, 1, 6, voice[k], &tyre[k]);
    for (int k = 0; k < 3 && all; k++) out->tyre[k] = tyre[k] / skids;
    out->loaded = 1;
    return 1;
}

/* Tyre noise (SFXCTL_Skid 0x46dfe0 on the sums of SFXCTL_Wheel 0x46ea60), for each side of the car.
 * A sliding wheel reports its slip and side speeds, a gripping one no slip and its side speed (0x5a85f0,
 * 0x5a8691). Three controls come out, one for each group of tyre sounds:
 *  - spin: the slip sum when it is positive;
 *  - limit: a tyre close to its limit, by how far the acceleration points sideways, plus the body slip angle on
 *    its own; full on the side the car slides to, half on the other (0x46e3fb..0x46e4b3);
 *  - side: side speed while the tyres of that side drag (slip sum negative), blended with a tyre close to its
 *    limit under braking (0x46e4c8, 0x46e61c..0x46e743).
 * "Close to its limit" is grip use (0x59d72f) above a threshold, held for a moment; it rises slowly.
 * The limits are this project's round values. 0x604740 supplies world acceleration at car +0x80.
 * Wheels: 0 front left, 1 front right, 2 rear, 3 rear, sides {0,3} and {1,2}. */
typedef struct { int contact, gripping; float spin, side, use; } TyreSlip;   /* m/s; use 0..1 of the grip */
typedef struct {
    float speed, angle, lateral, braking; /* m/s, rad, sideways and braking shares of acceleration */
    float pedal;                         /* greater processed service or handbrake input */
    int tune;                            /* TYRE_TUNE_*: which settings this car and event use */
} TyreBody;
/* One set of settings per event and car class (0x45bd4e picks a row at 0x7f2f20). In Drift a tyre counts
 * as close to its limit earlier, wheelspin and dragging sound later, and the body angle weighs more but
 * needs more angle. Round values. */
enum { TYRE_TUNE_ROAD, TYRE_TUNE_DRIFT, TYRE_TUNE_ROAD_HEAVY, TYRE_TUNE_DRIFT_HEAVY };
typedef struct { float spin, spin_from, spin_full, side, side_from, side_full, brake, use, hold, corner, angle, angle_full; } TyreTune;
static inline const TyreTune *tyre_tune(int k) {
    static const TyreTune t[4] = {
        {1.25f, .4f, 11, 1.25f, .4f, 12, .65f, .6f, .15f, .6f, .1f, .5f},
        {.65f, 2, 12, .75f, 1.75f, 13.5f, .8f, .5f, .12f, .4f, .3f, .4f},
        {.85f, .65f, 11, 1.2f, .4f, 9, .65f, .6f, .15f, .5f, .1f, .4f},
        {.65f, 2, 12, .75f, 1.75f, 13.5f, .8f, .5f, .12f, .4f, .25f, .4f},
    };
    return &t[k >= 0 && k < 4 ? k : 0];
}
static inline int tyre_tune_pick(int drift, int heavy) { return (drift ? 1 : 0) + (heavy ? 2 : 0); }
/* 0x5fbbe0, 0x604740 and 0x46e21f. The fixed positive time step cancels
 * when normalizing the velocity change in the car's orthonormal frame. */
static inline void tyre_acceleration(TyreBody *b, const float previous[3], const float current[3],
                                     const float forward[3], const float lateral[3]) {
    float norm2 = 0, along = 0, across = 0;
    for (int i = 0; i < 3; i++) {
        float change = current[i] - previous[i];
        norm2 += change * change;
        along += change * forward[i];
        across += change * lateral[i];
    }
    float norm = sqrtf(norm2);
    b->lateral = norm > 0 ? fabsf(across) / norm : 0;
    b->braking = norm > 0 && along < 0 ? -along / norm : 0;
}
/* control: spin, limit, side of each side, 0..1. level: one figure for all, for the synthesized stand-in. */
typedef struct { float level, held[2], corner[2], brake[2], control[2][3]; } TyreNoise;
static inline float tyre_unit(float v) { return v > 0 ? fminf(1, v) : 0; }    /* also NaN -> 0 */
static inline float tyre_toward(float v, float to, float up, float down) { return fminf(v + up, fmaxf(v - down, to)); }
/* Drift without wheel telemetry can still drive the independent body-angle
 * term at 0x46e39a. Angle is body heading minus velocity bearing in radians.
 * Bank instance 0 is the left pair. The bank does its own smoothing. */
static inline float tyre_drift_body(TyreNoise *n, float forward_mps, float angle, int heavy) {
    *n = (TyreNoise){0};
    if (!isfinite(forward_mps) || forward_mps < 1 || !isfinite(angle)) return 0;
    float start = heavy ? .25f : .31f;
    float ramp = tyre_unit((fabsf(angle) - start) / (.40f - start));
    int full = (int)(1024 * (1 - .419f) * ramp);
    int strong = angle > 0;
    n->control[strong][1] = full / 1024.f;
    n->control[!strong][1] = (full / 2) / 1024.f;
    n->level = ((full + full / 2) / 2) / 1024.f;
    return n->level;
}
/* One 60 Hz update. */
static inline float tyre_noise_step(TyreNoise *n, const TyreSlip w[4], const TyreBody *b) {
    static const int side[2][2] = {{0, 3}, {1, 2}};
    /* 0x46e61c..0x46e6a3 gates both side inputs before the brake slew. */
    int braking = b->pedal > .15f;
    const TyreTune *t = tyre_tune(b->tune);
    float level = 0;
    for (int s = 0; s < 2; s++) {
        float spin = 0, slide = 0, use = 0; int contact = 0;
        for (int k = 0; k < 2; k++) {
            const TyreSlip *x = &w[side[s][k]];
            if (!x->contact) continue;
            contact = 1;
            if (!x->gripping) spin += x->spin;
            slide += x->side; use = fmaxf(use, tyre_unit(x->use));
        }
        float *c = n->control[s];
        float dragging = braking && spin < 0 ? tyre_unit((t->side * fabsf(slide) - t->side_from) / (t->side_full - t->side_from)) : 0;
        n->held[s] = use > t->use && fabsf(b->speed) > .5f ? n->held[s] + 1 / 60.f : 0;
        float near_limit = n->held[s] > t->hold ? tyre_unit((use - t->use) / (1 - t->use)) : 0;
        n->corner[s] = tyre_toward(n->corner[s], near_limit * t->corner * tyre_unit(b->lateral), .02f, .045f);
        n->brake[s] = tyre_toward(n->brake[s], braking ? near_limit * t->brake * tyre_unit(b->braking) : 0, .035f, .04f);
        c[0] = spin > 0 ? tyre_unit((t->spin * spin - t->spin_from) / (t->spin_full - t->spin_from)) : 0;
        c[1] = (n->corner[s] + (1 - t->corner) * tyre_unit((fabsf(b->angle) - t->angle) / (t->angle_full - t->angle))) * ((b->angle > 0) == (s == 0) ? 1 : .5f);
        c[2] = (1 - t->brake) * dragging + t->brake * n->brake[s];
        if (!contact) c[0] = c[1] = c[2] = 0;
        level += .5f * fmaxf(c[0], fmaxf(c[1], c[2]));
    }
    n->level += (level - n->level) * .33f;
    if (n->level < .001f) n->level = 0;
    return n->level;
}
/* Road noise 0..1 over speed (0x4735e0): loudest around motorway speed, then giving way to the wind.
 * Round values; .75 is an ordinary asphalt surface against the loudest one. */
static inline float road_noise_level(float mps) {
    static const float mph[5] = {0, 60, 100, 150, 175}, level[5] = {0, .85f, 1, .75f, .55f};
    float v = fabsf(mps) * 2.237f;
    for (int k = 1; k < 5; k++)
        if (v < mph[k]) return .75f * (level[k-1] + (level[k] - level[k-1]) * (v - mph[k-1]) / (mph[k] - mph[k-1]));
    return v >= mph[4] ? .75f * level[4] : 0;
}
#endif
