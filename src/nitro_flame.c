#include "nitro_flame.h"

NitroFlameResult nitro_flame_trigger(NitroFlameInput input)
{
    NitroFlameResult result = {0, 0, input.gearbox_engaged, 0.0f};
    double level = input.turbo_level + (input.bonus ? 0.5 : 0.0);
    int armed;

    result.gear_changed = input.gear != input.previous_gear;
    armed = result.gear_changed && (input.mode == 1 || input.elapsed_seconds > 0.5);
    if (input.mode == 1 && input.gear > 2)
        armed = !input.previous_gearbox_engaged && input.gearbox_engaged;
    if (armed && level >= 2.0) {
        result.fire = 1;
        result.effect_value = (float)(level * 0.2857142984867096);
    }
    return result;
}

int nitro_flame_tick(NitroFlameState *state, int mode, int gear,
                     int engaged, int turbo_level, int bonus, double dt)
{
    if (!state->initialized) {
        state->initialized = 1;
        state->previous_gear = gear;
        state->engaged = engaged;
        state->elapsed_seconds = 0;
        return 0;
    }
    if (dt > 0) state->elapsed_seconds += dt;
    NitroFlameInput input = {mode, gear, state->previous_gear, engaged,
                             state->engaged, turbo_level, bonus, state->elapsed_seconds};
    NitroFlameResult result = nitro_flame_trigger(input);
    state->engaged = result.next_engaged_latch;
    if (result.gear_changed) {
        state->previous_gear = gear;
        state->elapsed_seconds = 0;
    }
    if (result.fire) {
        ++state->count;
        state->last_value = result.effect_value;
    }
    return result.fire;
}
