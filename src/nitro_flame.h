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

#endif
