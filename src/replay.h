#ifndef OPENUG2_REPLAY_H
#define OPENUG2_REPLAY_H
#include <stddef.h>
#include <stdint.h>

#define REPLAY_MAX_CARS 26
#define REPLAY_HZ 60
#define REPLAY_FIVE_MINUTES (5 * 60 * REPLAY_HZ)
enum { REPLAY_BRAKING = 1, REPLAY_NITROUS = 2, REPLAY_PRESENT = 4, REPLAY_LIGHTS = 8 };
/* Millimetre offsets, centimetres/second, 1/100 kN; axes and utilisation in 1/127 and 1/255. */
typedef struct ReplayWheelFx {
    int16_t point[3], centre[3], velocity[3], slip, lateral, load;
    int8_t axis[3];
    uint8_t surface, flags, utilisation, width, pad;
} ReplayWheelFx;
enum { REPLAY_FX_MARKS = 1, REPLAY_FX_LEGACY = 2, REPLAY_FX_DRIFT = 4 };
typedef struct ReplayFx {
    ReplayWheelFx wheel[4];
    int16_t origin[3], velocity[3], throttle;
    uint16_t skid, scrape, tyre[3];   /* tyre: spin, limit and side sounds, mean of both sides */
    uint8_t flags, pop;
    uint32_t purge;
    float flame, impact;
} ReplayFx;
typedef struct ReplayCar {
    float pos[3], heading, pitch, roll, steer, spin, speed;
    uint16_t rpm;
    int8_t gear;
    uint8_t flags;
    float ride_z;
    int16_t body_roll, travel[4], load;   /* 1/10000 rad; 1/10 mm of each wheel's travel; engine load 1/10000 */
    ReplayFx fx;
} ReplayCar;
typedef struct ReplayFrame {
    double time;
    uint32_t race_state;
    uint8_t lap_marker;
    float nitro_glow;          /* player screen effect, once per frame */
    float spinner_phase[4];    /* player hubs, unwrapped radians */
    ReplayCar cars[REPLAY_MAX_CARS];
} ReplayFrame;
typedef struct Replay {
    unsigned char *data;
    size_t capacity, count, head, cursor, stride;
    unsigned cars, phase;
    uint32_t fx_mask;
    double origin;
    int playing, slow;
} Replay;
/* Frames must be pushed in nondecreasing race-time order. cars is 1..REPLAY_MAX_CARS. */
int replay_init(Replay *r, size_t capacity, unsigned cars);
/* Omit effect payloads for cars without live effects; the mask stays fixed for the recording. */
int replay_init_effects(Replay *r, size_t capacity, unsigned cars, uint32_t fx_mask);
/* A diagnostic flame is triggered by rendering after the simulation has recorded its tick. */
void replay_tail_flame(Replay *r, unsigned car, float burst);
void replay_free(Replay *r);
void replay_clear(Replay *r);
int replay_push(Replay *r, const ReplayFrame *frame);
size_t replay_count(const Replay *r);
size_t replay_bytes(const Replay *r);
int replay_range(const Replay *r, double *start, double *end);
int replay_seek(Replay *r, double time);
void replay_play(Replay *r, int playing);
void replay_slow(Replay *r, int slow);
void replay_advance(Replay *r, unsigned ticks);
/* alpha interpolates cursor to next tick; discrete values come from the earlier tick. */
int replay_sample(const Replay *r, float alpha, ReplayFrame *out);
/* Discrete tick access for effects: each consumed tick is dispatched once, including catch-up frames. */
int replay_tick(const Replay *r, size_t tick, ReplayFrame *out);
/* 0..1: how far slow motion has advanced from the cursor tick to the next, alpha being the fraction of the current tick. */
float replay_fraction(const Replay *r, float alpha);
/* Writes up to capacity marker times and returns the total number available. */
size_t replay_markers(const Replay *r, double *times, size_t capacity);
/* Evenly thin chronological markers into caller-owned storage, without allocation. */
size_t replay_timeline(const Replay *r, double *times, size_t capacity);
int replay_skip_back(Replay *r);
int replay_skip_forward(Replay *r);
#endif
