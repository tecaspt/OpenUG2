#include "nitro_flame.h"
#include <math.h>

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

static float flame_clamp(float x, float lo, float hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

int nitro_flame_sprite(float remaining, const float random_xyz[3],
                       NitroFlameSprite *sprite)
{
    static const float center[3] = {-1.11758709e-8f, 0.0f, 0.0239257775f};
    static const float width[3] = {0.0500000045f, 0.0499992408f, 6.51925802e-9f};
    static const float curve[4][4] = {
        {-198.316772f, 629.806946f, -281.490173f, 0.0f},
        {-473.557220f, 886.858337f, -378.301056f, 40.0f},
        {1704.325684f, -2985.254150f, 1260.928589f, 80.0f},
        {-1112.980225f, 1714.101685f, -661.121460f, 60.0f}
    };
    if (!sprite || !random_xyz || !isfinite(remaining) || !(remaining > 0.0f)) return 0;
    for (int i = 0; i < 3; ++i)
        if (!(random_xyz[i] >= 0.0f && random_xyz[i] < 1.0f)) return 0;
    for (int i = 0; i < 3; ++i)
        sprite->offset[i] = center[i] + (random_xyz[i] - 0.5f) * width[i];
    /* The renderer normalizes by the asset's base lifetime, not the sampled
     * lifetime. A short-lived particle therefore starts partway along curves. */
    float t = 1.0f - remaining / 0.2f;
    sprite->size = ((-1.754808068f * t + 1.516027093f) * t - 0.111218460f) * t + 0.35f;
    for (int i = 0; i < 4; ++i) {
        float c = ((curve[i][0] * t + curve[i][1]) * t + curve[i][2]) * t + curve[i][3];
        sprite->rgba[i] = flame_clamp(c, 0.0f, 255.0f) / 255.0f;
    }
    return 1;
}

int nitro_flame_particle(unsigned age_ticks, float lifetime_sample,
                         const float random_xyz[3], NitroFlameSprite *sprite)
{
    if (!(lifetime_sample >= 0.0f && lifetime_sample < 1.0f)) return 0;
    /* 0x492161/0x492195 form the variation and minimum; 0x49291e adds
     * the random part. 0x75bed4 truncates the scaled positive lifetime. */
    const float variation = 0.2f * 0.8f;
    const float minimum = 0.2f - variation;
    const float lifetime = minimum + lifetime_sample * variation;
    const unsigned lifetime_ticks = (unsigned)(lifetime * 1024.0f);
    if (age_ticks >= lifetime_ticks) return 0;
    return nitro_flame_sprite((lifetime_ticks - age_ticks) / 1024.0f,
                              random_xyz, sprite);
}
