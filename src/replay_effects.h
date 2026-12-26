/* Replay owns transient state separately from the paused race. */
#ifndef OPENUG2_REPLAY_EFFECTS_H
#define OPENUG2_REPLAY_EFFECTS_H
#include "replay_fx.h"
#define REPLAY_SKIDS 700
typedef struct {
    float segment[REPLAY_SKIDS][7], left[3], right[3];
    int count, head, pen;
} ReplaySkids;
/* Shared legacy ribbon path. The full drivetrain uses tm_vehicle_update instead. */
static inline void replay_skids_tick(ReplaySkids *s, const float pos[3], const float forward[2], int drifting, int legacy) {
    if (drifting) {
        float c = forward[0], n = forward[1];
        float rx = pos[0]-c*1.6f, ry = pos[1]-n*1.6f;
        float left[3] = {rx+n, ry-c, pos[2]+.05f};
        float right[3] = {rx-n, ry+c, pos[2]+.05f};
        if (legacy && s->pen) for (int i = 0; i < 2; i++) {
            float *seg = s->segment[s->head];
            memcpy(seg, i ? s->right : s->left, 3*sizeof(float));
            memcpy(seg+3, i ? right : left, 3*sizeof(float)); seg[6] = 1;
            s->head = (s->head+1)%REPLAY_SKIDS; if (s->count < REPLAY_SKIDS) s->count++;
        }
        memcpy(s->left, left, sizeof left); memcpy(s->right, right, sizeof right); s->pen = legacy;
    } else s->pen = 0;
}
typedef struct {
    TyreFxCar tyre;
    TmStore marks;
    TmVehicle vehicle;
    ReplaySkids skids;
    long ticks;
} ReplayEffects;
static inline void replay_effects_clear(ReplayEffects *e) {
    memset(e, 0, sizeof *e); tm_init(&e->marks, 128);
}
static inline void replay_effects_tick(ReplayEffects *e, const ReplayCar *car,
                                       const NosPurge effects[TYRE_FX_SURFACES], const TmGround *ground) {
    TyreFxWheel wheel[4]; TmWheelIn marks[4]; float origin[3], velocity[3];
    const ReplayFx *f = &car->fx;
    replay_fx_unpack(f, car->pos, wheel, marks, origin, velocity);
    tyre_fx_update(&e->tyre, effects, wheel, velocity, car->heading, 1, 1.f/REPLAY_HZ);
    tm_set_frame(&e->marks, ++e->ticks);
    if (f->flags & REPLAY_FX_MARKS) tm_vehicle_update(&e->marks, &e->vehicle, marks, origin, 0, ground);
    float forward[2] = {cosf(car->heading), sinf(car->heading)};
    replay_skids_tick(&e->skids, origin, forward, f->flags & REPLAY_FX_DRIFT, f->flags & REPLAY_FX_LEGACY);
    for (int i = 0; i < e->skids.count; i++) e->skids.segment[i][6] -= .0018f;
}
#endif
