#include "nitro_flame.h"
#include <assert.h>
#include <math.h>

int main(void)
{
    NitroFlameInput in = {1, 3, 3, 1, 0, 2, 0, 0.0};
    NitroFlameResult out = nitro_flame_trigger(in);
    assert(out.fire && !out.gear_changed && out.next_engaged_latch == 1);
    assert(fabsf(out.effect_value - 2.0f / 3.5f) < 0.000001f);
    in.previous_gearbox_engaged = 1;
    in.previous_gear = 2;
    assert(!nitro_flame_trigger(in).fire);
    in.gear = 2; in.previous_gear = 1;
    assert(nitro_flame_trigger(in).fire);
    in.previous_gear = 2;
    assert(!nitro_flame_trigger(in).fire); /* Low gears still require a change. */
    in.previous_gear = 1;
    in.turbo_level = 1; in.bonus = 1;
    assert(!nitro_flame_trigger(in).fire);
    in.turbo_level = 2;
    out = nitro_flame_trigger(in);
    assert(out.fire && fabsf(out.effect_value - 2.5f / 3.5f) < 0.000001f);
    in.mode = 0; in.elapsed_seconds = 0.5;
    assert(!nitro_flame_trigger(in).fire);
    in.elapsed_seconds = 0.50025;
    assert(nitro_flame_trigger(in).fire);
    in.gear = 3; in.previous_gear = 2;
    in.previous_gearbox_engaged = 1;
    assert(nitro_flame_trigger(in).fire); /* Other modes use the timer, not the latch. */
    in.previous_gear = in.gear;
    in.gearbox_engaged = 0;
    out = nitro_flame_trigger(in);
    assert(!out.fire && !out.gear_changed && !out.next_engaged_latch);
    in.mode = 1; in.gear = 3; in.previous_gear = 3;
    in.gearbox_engaged = -7; in.previous_gearbox_engaged = 0;
    out = nitro_flame_trigger(in);
    assert(out.fire && out.next_engaged_latch == -7);
    in.previous_gearbox_engaged = -1;
    assert(!nitro_flame_trigger(in).fire);
    in.previous_gearbox_engaged = 0;
    in.gearbox_engaged = 0;
    in.previous_gear = 2;
    out = nitro_flame_trigger(in);
    assert(out.gear_changed && !out.fire && out.next_engaged_latch == 0);
    in.previous_gearbox_engaged = 1;
    assert(!nitro_flame_trigger(in).fire); /* Disengagement is a falling edge. */
    in.previous_gearbox_engaged = 0;
    in.gearbox_engaged = 1;
    in.turbo_level = 1;
    out = nitro_flame_trigger(in);
    assert(!out.fire && out.next_engaged_latch == 1);
    NitroFlameState state = {0};
    assert(!nitro_flame_tick(&state, 0, 1, 1, 2, 0, 0));
    for (int i = 0; i < 31; ++i)
        assert(!nitro_flame_tick(&state, 0, 1, 1, 2, 0, 1.0 / 60));
    assert(nitro_flame_tick(&state, 0, 2, 0, 2, 0, 1.0 / 60));
    assert(state.count == 1 && fabsf(state.last_value - 2.0f / 3.5f) < 0.000001f);
    assert(!nitro_flame_tick(&state, 0, 3, 0, 2, 0, 1.0 / 60));
    for (int i = 0; i < 31; ++i)
        assert(!nitro_flame_tick(&state, 0, 3, 1, 2, 0, 1.0 / 60));
    assert(!nitro_flame_tick(&state, 0, 4, 1, 1, 0, 1.0 / 60));
    assert(state.count == 1);
    NitroFlameState manual = {0};
    assert(!nitro_flame_tick(&manual, 1, 3, 1, 3, 0, 0));
    assert(!nitro_flame_tick(&manual, 1, 3, 0, 3, 0, 1.0 / 60));
    assert(nitro_flame_tick(&manual, 1, 3, 1, 3, 0, 1.0 / 60));
    assert(!nitro_flame_tick(&manual, 1, 3, 1, 3, 0, 1.0 / 60));
    assert(manual.count == 1);
    return 0;
}
