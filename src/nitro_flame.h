#ifndef NITRO_FLAME_H
#define NITRO_FLAME_H

/* Inputs at 0x5ebe00. turbo_level is the integer returned by 0x5995e0;
 * elapsed_seconds is the signed tick difference scaled by 0.00025. */
typedef struct {
    int mode, gear, previous_gear;
    int gearbox_engaged, previous_gearbox_engaged;
    int turbo_level, bonus;
    double elapsed_seconds;
} NitroFlameInput;

typedef struct {
    int fire;
    int gear_changed; /* caller updates the gear and timestamp on this event */
    int next_engaged_latch;
    float effect_value;
} NitroFlameResult;

NitroFlameResult nitro_flame_trigger(NitroFlameInput input);

/* Persistent host tick history and renderer-visible event. */
typedef struct {
    unsigned count;
    float last_value;
    int initialized, previous_gear, engaged;
    double elapsed_seconds;
} NitroFlameState;

int nitro_flame_tick(NitroFlameState *state, int mode, int gear,
                     int engaged, int turbo_level, int bonus, double dt);

/* Resource-space values for XES_NOS_FlameA, before the attachment transform.
 * random_xyz are independent samples in [0,1); remaining is particle time
 * remaining in seconds, after the renderer's 1/1024-second quantization.
 * The emitter's lifetime sample lies in [0.04, 0.20) seconds before
 * quantization. This function does not enforce the sampled range or tick
 * quantization. Invalid
 * pointers, non-finite or non-positive remaining time, and samples outside
 * [0,1) return zero without modifying the output. */
typedef struct {
    float offset[3];
    float size;
    float rgba[4]; /* normalized, before any renderer-specific modulation */
} NitroFlameSprite;

int nitro_flame_sprite(float remaining, const float random_xyz[3],
                       NitroFlameSprite *sprite);

/* Sample the record's lifetime once and evaluate at an accumulated age in
 * 1/1024-second ticks. Keep lifetime_sample and random_xyz fixed for a particle.
 * lifetime_sample is in [0,1); lifetime is truncated to ticks as at 0x492bd3.
 * Returns zero on expiration or invalid input, leaving the output unchanged.
 * The caller accumulates quantized update ticks (0x492e23), not frame count.
 * Output is the same local, pre-motion sprite as nitro_flame_sprite. */
int nitro_flame_particle(unsigned age_ticks, float lifetime_sample,
                         const float random_xyz[3], NitroFlameSprite *sprite);

#endif
