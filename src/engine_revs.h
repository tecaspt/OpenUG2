/* The revs and throttle the engine sound follows (docs/parity/AUDIO.md, "Gear changes and the pedal"). They are the
 * car's own except around a gear change and when the pedal goes down: then ramps take over, so that the
 * note glides instead of snapping. Revs here run from 1000 (idle) to 10000 (redline). Pure. */
#ifndef OPENUG2_ENGINE_REVS_H
#define OPENUG2_ENGINE_REVS_H
#include <math.h>
#include <stdint.h>
#include <string.h>

/* Revs and milliseconds. Up: fall with the throttle cut, then settle from `over` above the new revs. Down: dip, blip above the new revs, ease back, settle. */
typedef struct {
    float fall, fall_ms, over, over_ms, dip, dip_ms, blip, blip_ms, back, back_ms, settle;   /* settle: ms per rev */
} ShiftFeel;
typedef struct { float rise, rise_ms, fall_ms, lift_ms; } PedalFeel;     /* pulling away, and lifting off again */

/* The original has a row per kind of car and transmission level and reads them at 0x7f2860 and 0x7f3248; a better
 * gearbox changes faster. These are the project's round values, for when that program keeps them protected. */
static inline ShiftFeel shift_feel_builtin(int level) {
    static const ShiftFeel t[4] = {
        {1600, 550, 1400, 500, 1000, 300, 1000, 450, 500, 400, .7f}, {1300, 450, 1400, 400, 900, 250, 1200, 400, 500, 350, .7f},
        {1000, 300, 1000, 300, 800, 200, 1500, 300, 400, 250, .7f}, {900, 200, 1000, 200, 700, 150, 1500, 250, 400, 200, .7f},
    };
    return t[level < 0 ? 0 : level > 3 ? 3 : level];
}
static inline PedalFeel pedal_feel_builtin(int level) {
    level = level < 0 ? 0 : level > 3 ? 3 : level;
    return (PedalFeel){4000 + 1000.f * (float)level, 500 - 50.f * (float)level, 900 + 500.f * (float)level, 1200};
}
static inline float revs_float(const unsigned char *p) { float f; memcpy(&f, p, 4); return f; }
static inline float revs_int(const unsigned char *p) { return (float)(int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
/* One 96 byte row; 0 when it holds something else. */
static inline int shift_feel_read(const unsigned char *p, ShiftFeel *out) {
    static const unsigned char at[10] = {0xc, 0x10, 0x14, 0x18, 0x44, 0x48, 0x4c, 0x50, 0x54, 0x58};
    ShiftFeel f; float *v = &f.fall;
    if (!p) return 0;
    for (int k = 0; k < 10; k++) { v[k] = revs_int(p + at[k]); if (!(v[k] >= 50 && v[k] <= 9000)) return 0; }
    f.settle = revs_float(p + 0x5c);
    if (!(f.settle > 0 && f.settle < 10)) return 0;
    *out = f;
    return 1;
}
static inline int pedal_feel_read(const unsigned char *p, PedalFeel *out) {
    PedalFeel f; float *v = &f.rise;
    if (!p) return 0;
    for (int k = 0; k < 4; k++) { v[k] = revs_int(p + 4 + 4 * k); if (!(v[k] >= 50 && v[k] <= 9000)) return 0; }
    *out = f;
    return 1;
}

typedef struct { float t, ms, from, to, value; int smooth, done; } RevRamp;     /* 0x459990, 0x46b100 */
static inline void rev_ramp(RevRamp *r, float from, float to, float ms, int smooth) { *r = (RevRamp){0, fmaxf(10, ms), from, to, from, smooth, 0}; }
static inline void rev_ramp_step(RevRamp *r, float ms) {
    if (r->done) return;
    r->t += ms;
    if (r->t > r->ms) { r->value = r->to; r->done = 1; return; }
    float x = r->t / r->ms;
    if (r->smooth) x = .5f - .5f * cosf(3.14159265f * x);
    r->value = r->from + (r->to - r->from) * x;
}
/* Towards something that moves (0x47bf88, 0x47aaa0). */
static inline void rev_ramp_chase(RevRamp *r, float to, float ms) { r->to = to; rev_ramp_step(r, ms); if (r->done) r->value = to; }

#define SHIFT_OVER_CHANGE .2f            /* 0x788620 */
enum { REV_LIVE, REV_FALL, REV_OVER, REV_DIP, REV_BLIP, REV_BACK, REV_SETTLE };         /* shift */
enum { PEDAL_LIVE, PEDAL_TAP, PEDAL_RISE, PEDAL_FALL, PEDAL_LIFT };                                /* pedal */
typedef struct {
    int started, gear, shift, pedal, down;
    float revs, load;                   /* what the sound follows */
    float change; int change_now;       /* revs gained this update, for the mix; now: do not average it */
    RevRamp shift_revs, shift_load, pedal_revs;
    float foot, live, since, past[3]; int next;      /* foot: pedal before; since: ms since the pedal last took over */
} EngineRevs;

/* Once per update of `ms`. revs: the car's, 1000..10000. gear: 1 first, 0 neutral, below 0 reverse. Speed in m/s.
 * 0x483130, 0x482d50 (gearbox), 0x4831a0, 0x47c290 (pedal), 0x46f7d0, 0x45c530 (what is heard), 0x45d0a0 (change). */
static inline void engine_revs_step(EngineRevs *s, const ShiftFeel *f, const PedalFeel *p, float revs, float load, int gear, float speed, float ms) {
    revs = isfinite(revs) ? fmaxf(1000, revs) : 1000; load = isfinite(load) ? fminf(1, fmaxf(0, load)) : 0;
    int down = load > .3f, press = down && !s->down && load - s->foot >= .3f, was = s->gear;     /* 0x46fec7, 0x45cd59 */
    if (!s->started) { *s = (EngineRevs){.started = 1, .revs = revs, .live = revs, .since = 1e6f, .past = {load, load, load}}; press = 0; was = gear; }
    s->down = down; s->foot = load; s->gear = gear; s->since = fminf(1e6f, s->since + ms);
    float before = s->revs;

    /* The pedal goes down with a stab. Standing: the revs flare up, then come down to the car's. On the move: a short flare. */
    if (press && !s->pedal && !s->shift) {
        if (gear == 1 && fabsf(speed) * 2.237f <= 15 && revs <= 1500) {
            s->pedal = PEDAL_RISE; s->since = 0; rev_ramp(&s->pedal_revs, revs, revs + p->rise, p->rise_ms, 1);
        } else if (gear >= 2 && revs >= 3000 && revs <= 9750 && s->since >= 2000) {
            s->pedal = PEDAL_TAP; s->since = 0; rev_ramp(&s->pedal_revs, revs + 1000, revs, 500, 1);
        }
    }
    if (s->pedal == PEDAL_RISE) rev_ramp_step(&s->pedal_revs, ms); else if (s->pedal) rev_ramp_chase(&s->pedal_revs, revs, ms);
    if (s->pedal && s->pedal != PEDAL_LIFT && !down) { s->pedal = PEDAL_LIFT; rev_ramp(&s->pedal_revs, s->revs, revs, p->lift_ms, 1); }
    else if (s->pedal && s->pedal_revs.done) {
        if (s->pedal == PEDAL_RISE) { s->pedal = PEDAL_FALL; rev_ramp(&s->pedal_revs, s->pedal_revs.value, revs, p->fall_ms, 0); }
        else s->pedal = PEDAL_LIVE;
    }

    /* the gearbox */
    RevRamp *r = &s->shift_revs, *l = &s->shift_load;
    int over = 0;
    if (gear > was) {
        s->shift = REV_LIVE;
        if (revs >= 3000) { s->shift = REV_FALL; rev_ramp(r, before, before - f->fall, f->fall_ms, 0); rev_ramp(l, load, 0, 100, 0); }
    } else if (gear < was && gear >= 1) {
        s->shift = REV_DIP; rev_ramp(r, before, fminf(10000, fmaxf(1000, before - f->dip)), f->dip_ms, 0); rev_ramp(l, load, 0, 50, 0);
    } else if (gear < was) s->shift = REV_LIVE;
    if (s->shift) {
        if (s->shift == REV_OVER || s->shift == REV_SETTLE) rev_ramp_chase(r, revs, ms); else rev_ramp_step(r, ms);
        if (s->shift == REV_OVER || s->shift == REV_SETTLE) rev_ramp_chase(l, load, ms); else rev_ramp_step(l, ms);
        if (r->done) {
            float first = gear == 1 ? .7f : 1;       /* into first gear it goes quicker */
            switch (s->shift) {
            case REV_FALL: s->shift = REV_OVER; over = 1; rev_ramp(r, fminf(10000, revs + f->over), revs, f->over_ms, 0); rev_ramp(l, load, load, 0, 0); break;
            case REV_DIP: s->shift = REV_BLIP; rev_ramp(r, r->value, fminf(10000, revs + f->blip), f->blip_ms * first, 1); rev_ramp(l, l->value, 1, 215, 0); break;
            case REV_BLIP: s->shift = REV_BACK; rev_ramp(r, r->value, fmaxf(1000, r->value - f->back), f->back_ms, 0); rev_ramp(l, 1, 0, 215, 0); break;
            case REV_BACK: s->shift = REV_SETTLE; rev_ramp(r, r->value, revs, fminf(800, fabsf(r->value - revs) * f->settle), 1); rev_ramp(l, 0, load, 60, 0); break;
            default: s->shift = REV_LIVE;
            }
        }
    }
    s->revs = fmaxf(1000, s->shift ? r->value : s->pedal ? s->pedal_revs.value : revs);
    float gained = s->revs - before, own = revs - s->live;
    s->change = !s->shift && s->pedal > PEDAL_TAP ? gained : s->shift == REV_BLIP ? gained : over ? own * SHIFT_OVER_CHANGE : own;
    s->change_now = s->shift == REV_BLIP || over || s->pedal == PEDAL_TAP;
    s->live = revs;
    s->past[s->next] = load; s->next = (s->next + 1) % 3;
    s->load = s->shift ? l->value : s->pedal ? load : (s->past[0] + s->past[1] + s->past[2]) / 3;
}
#endif
