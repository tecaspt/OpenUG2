/* Opponent turbo controller. Updates occur at the game sound rate. */
#ifndef OPENUG2_RIVAL_TURBO_H
#define OPENUG2_RIVAL_TURBO_H
#include <math.h>

typedef struct { float raw, history[3]; unsigned next; } RivalTurboInput;
typedef struct {
    float spool, held_share, envelope, fade_time;
    int state, held_rpm, fading;
} RivalTurbo;
typedef struct {
    int release_start, high_release, held_rpm;
    float share, held_share, envelope;
} RivalTurboFrame;

/* 0x470ee0, 0x45c710. The engine's three samples start at zero. */
static inline int rival_turbo_input_step(RivalTurboInput *s, int demand_on, float *torque) {
    if (!s || !torque || (demand_on != 0 && demand_on != 1) || !isfinite(s->raw) ||
        s->raw < 0 || s->raw > 100 || s->next >= 3) return 0;
    RivalTurboInput v = *s;
    for (unsigned i = 0; i < 3; i++)
        if (!isfinite(v.history[i]) || v.history[i] < 0 || v.history[i] > 100) return 0;
    float target = demand_on ? 100.f : 0.f;
    v.raw += fminf(50.f, fmaxf(-50.f, target - v.raw));
    v.history[v.next] = v.raw; v.next = (v.next + 1) % 3;
    *torque = (v.history[0] + v.history[1] + v.history[2]) / 3.f;
    *s = v; return 1;
}

/* Shifts and acceleration transitions replace all three samples but leave raw demand alone. */
static inline int rival_turbo_input_override(RivalTurboInput *s, float value, float *torque) {
    if (!s || !torque || !isfinite(value) || value < 0 || value > 100) return 0;
    s->history[0] = s->history[1] = s->history[2] = value;
    *torque = value; return 1;
}

/* 0x472770, 0x47cad0, 0x4726e0. Use the sample player's completion flag. */
static inline int rival_turbo_step(RivalTurbo *s, float torque, int sound_rpm, float demand,
                                  int shifting, int sample_done, float dt, RivalTurboFrame *out) {
    if (!s || !out || !isfinite(torque) || torque < 0 || torque > 100 || sound_rpm < 0 ||
        !isfinite(demand) || demand < 0 || demand > 100 || !isfinite(dt) || dt < 0 ||
        (shifting != 0 && shifting != 1) || (sample_done != 0 && sample_done != 1) ||
        s->state < 0 || s->state > 2 || !isfinite(s->spool) || s->spool < 0 || s->spool > 40 ||
        !isfinite(s->envelope) || s->envelope < 0 || s->envelope > 1 ||
        !isfinite(s->held_share) || s->held_share < 0 || s->held_share > 1 ||
        !isfinite(s->fade_time) || s->fade_time < 0 ||
        (s->fading != 0 && s->fading != 1)) return 0;
    RivalTurbo v = *s; RivalTurboFrame f = {0};
    float factor = fminf(1, fmaxf(0, ((float)sound_rpm - 1000.f) / 100.f));
    float cap = 40.f * (.4f + .6f * factor);
    v.spool = fminf(cap, fmaxf(0, v.spool + (torque > 20 ? torque / 100.f : -.5f)));
    if (v.state == 0 && torque > 20) v.state = 1;
    else if (v.state == 1 && torque < 20) {
        /* The release holds this update's reduced share, then clears the spool. */
        v.state = 2; v.held_share = v.spool / 40.f; v.held_rpm = sound_rpm;
        v.spool = 0; v.envelope = 1; v.fading = 0; v.fade_time = 0; f.release_start = 1;
    } else if (v.state == 2) {
        /* Arming the ramp leaves the first output at full level. */
        if (v.fading) {
            v.fade_time += dt;
            v.envelope = fmaxf(0, 1 - v.fade_time / .15f);
        } else if (v.envelope == 1 && demand > 20 && !shifting) v.fading = 1;
        if (sample_done || v.envelope <= 0) { v.state = 0; v.envelope = 0; v.fading = 0; }
    }
    f.share = v.spool / 40.f; f.held_share = v.held_share; f.held_rpm = v.held_rpm;
    f.high_release = v.held_share > .75f; f.envelope = v.envelope;
    *s = v; *out = f; return 1;
}
#endif
