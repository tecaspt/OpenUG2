#include "nitro_flame.h"
#include <assert.h>
#include <math.h>
#include <limits.h>

static void particle_all_lifetimes_test(void)
{
    const float xyz[3] = {0.5f, 0.5f, 0.5f};
    NitroFlameSprite last;
    assert(nitro_flame_sprite(1.0f / 1024.0f, xyz, &last));
    /* Choose a sample inside each attainable tick bin, away from rounding
     * boundaries. The endpoints occupy only part of their bins. Invert the
     * asset's mathematical [0.04, 0.20) distribution in double precision. */
    for (unsigned ticks = 40; ticks <= 204; ++ticks) {
        float sample = ticks == 40 ? 0.0f : ticks == 204 ? 0x1.fffffep-1f
                     : (float)(((ticks + 0.5) / 1024.0 - 0.04) / 0.16);
        NitroFlameSprite actual, first;
        assert(nitro_flame_particle(0, sample, xyz, &actual));
        assert(nitro_flame_sprite(ticks / 1024.0f, xyz, &first));
        assert(fabsf(actual.size - first.size) < 0.000001f);
        for (int c = 0; c < 4; ++c)
            assert(fabsf(actual.rgba[c] - first.rgba[c]) < 0.000001f);
        assert(nitro_flame_particle(ticks - 1, sample, xyz, &actual));
        assert(fabsf(actual.size - last.size) < 0.000001f);
        for (int c = 0; c < 4; ++c)
            assert(fabsf(actual.rgba[c] - last.rgba[c]) < 0.000001f);
        assert(!nitro_flame_particle(ticks, sample, xyz, &actual));
        assert(!nitro_flame_particle(ticks + 1, sample, xyz, &actual));
        assert(actual.size == last.size);
        for (int c = 0; c < 4; ++c)
            assert(actual.rgba[c] == last.rgba[c]);
    }
}

static void particle_full_curve_test(void)
{
    /* Resource coefficient vectors at 0x747dc0, in file order. Evaluate
     * expanded powers in double precision independently of the helper's
     * single-precision Horner evaluation. Cover every possible live tick. */
    static const double rgba[4][4] = {
        {-198.3167724609375, -473.5572204589844, 1704.32568359375, -1112.980224609375},
        {629.8069458007812, 886.8583374023438, -2985.254150390625, 1714.1016845703125},
        {-281.49017333984375, -378.3010559082031, 1260.9285888671875, -661.1214599609375},
        {0, 40, 80, 60}
    };
    const float xyz[3] = {0.5f, 0.5f, 0.5f};
    for (unsigned remaining = 1; remaining <= 204; ++remaining) {
        NitroFlameSprite sprite;
        assert(nitro_flame_particle(204 - remaining, 0x1.fffffep-1f, xyz, &sprite));
        double t = 1.0 - remaining / (1024.0 * 0.20000000298023224);
        double t2 = t * t, t3 = t2 * t;
        double size = -1.7548080682754517 * t3 + 1.5160270929336548 * t2
                      - 0.11121845990419388 * t + 0.3499999940395355;
        assert(fabs(sprite.size - size) < 0.000001);
        for (int c = 0; c < 4; ++c) {
            double value = rgba[0][c] * t3 + rgba[1][c] * t2 + rgba[2][c] * t + rgba[3][c];
            double expected = fmin(255.0, fmax(0.0, value)) / 255.0;
            assert(fabs(sprite.rgba[c] - expected) < 0.000003);
            assert(sprite.rgba[c] >= 0.0f && sprite.rgba[c] <= 1.0f);
        }
    }
}

static void particle_position_box_test(void)
{
    /* Independent bounds from record +0x60/+0x70. Keep the very small Z
     * width: flattening it to zero loses the resource's sampled offsets. */
    const float lower[3] = {-0.0250000134f, -0.0249996204f, 0.0239257743f};
    const float upper[3] = {0.0249999881f, 0.0249996174f, 0.0239257808f};
    const float middle[3] = {0.5f, 0.5f, 0.5f};
    NitroFlameSprite reference;
    assert(nitro_flame_particle(61, 0.5f, middle, &reference));
    for (unsigned corner = 0; corner < 8; ++corner) {
        float xyz[3];
        for (int axis = 0; axis < 3; ++axis)
            xyz[axis] = corner & (1u << axis) ? 0x1.fffffep-1f : 0.0f;
        NitroFlameSprite actual;
        assert(nitro_flame_particle(61, 0.5f, xyz, &actual));
        for (int axis = 0; axis < 3; ++axis) {
            float expected = corner & (1u << axis) ? upper[axis] : lower[axis];
            assert(fabsf(actual.offset[axis] - expected) < 0.000000002f);
        }
        /* Position sampling must not change the lifetime's size or colour. */
        assert(actual.size == reference.size);
        for (int channel = 0; channel < 4; ++channel)
            assert(actual.rgba[channel] == reference.rgba[channel]);
    }
}

static void particle_curve_fixture_test(void)
{
    /* Independent evaluations of the 0x35021 record at 0x747cc0, using
     * remaining ticks 122, 61 and 1. These check the complete age API
     * without deriving expected values from the raw sprite helper. */
    static const struct {
        unsigned age;
        float size, rgba[4];
    } fixtures[] = {
        {0, 0.43687236f, {0, 0.00282920f, 0.84102668f, 0}},
        {61, 0.41187009f, {0.17334849f, 0.18697403f, 0.32774311f, 0.21800000f}},
        {121, 0.01135470f, {0.58090153f, 0.29455180f, 0.22776839f, 0.01079870f}}
    };
    const float xyz[3] = {0.25f, 0.75f, 0.5f};
    for (unsigned i = 0; i < sizeof fixtures / sizeof fixtures[0]; ++i) {
        NitroFlameSprite sprite;
        assert(nitro_flame_particle(fixtures[i].age, 0.5f, xyz, &sprite));
        assert(fabsf(sprite.size - fixtures[i].size) < 0.000002f);
        for (int c = 0; c < 4; ++c)
            assert(fabsf(sprite.rgba[c] - fixtures[i].rgba[c]) < 0.000002f);
        assert(fabsf(sprite.offset[0] + 0.012500012f) < 0.0000001f);
        assert(fabsf(sprite.offset[1] - 0.012499810f) < 0.0000001f);
        assert(fabsf(sprite.offset[2] - 0.023925778f) < 0.0000001f);
    }
}

static void particle_lifetime_test(void)
{
    const float xyz[3] = {0.25f, 0.75f, 0.5f};
    /* Minimum, midpoint and greatest representable sample below one.
     * Quantized lives are 40, 122 and 204 ticks, respectively. */
    const float samples[] = {0.0f, 0.5f, 0x1.fffffep-1f};
    const unsigned lives[] = {40, 122, 204};
    for (unsigned i = 0; i < 3; ++i) {
        NitroFlameSprite first, actual, expected;
        assert(nitro_flame_particle(0, samples[i], xyz, &first));
        for (unsigned age = 0; age < lives[i]; ++age) {
            assert(nitro_flame_particle(age, samples[i], xyz, &actual));
            assert(nitro_flame_sprite((lives[i] - age) / 1024.0f, xyz, &expected));
            assert(fabsf(actual.size - expected.size) < 0.000001f);
            for (int c = 0; c < 4; ++c)
                assert(fabsf(actual.rgba[c] - expected.rgba[c]) < 0.000001f);
            for (int axis = 0; axis < 3; ++axis)
                assert(actual.offset[axis] == first.offset[axis]);
        }
        actual.size = 123.0f;
        actual.offset[0] = 456.0f;
        actual.rgba[3] = 789.0f;
        assert(!nitro_flame_particle(lives[i], samples[i], xyz, &actual));
        assert(!nitro_flame_particle(UINT_MAX, samples[i], xyz, &actual));
        assert(actual.size == 123 && actual.offset[0] == 456 && actual.rgba[3] == 789);
    }
    NitroFlameSprite sprite = {{1, 2, 3}, 123, {4, 5, 6, 7}};
    const float invalid[] = {-0.01f, 1.0f, INFINITY, -INFINITY, NAN};
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        assert(!nitro_flame_particle(0, invalid[i], xyz, &sprite));
    assert(!nitro_flame_particle(0, 0.5f, 0, &sprite));
    assert(!nitro_flame_particle(0, 0.5f, xyz, 0));
    const float bad_xyz[3] = {0.5f, NAN, 0.5f};
    assert(!nitro_flame_particle(0, 0.5f, bad_xyz, &sprite));
    assert(sprite.size == 123 && sprite.offset[0] == 1 && sprite.rgba[3] == 7);
}

int main(void)
{
    particle_all_lifetimes_test();
    particle_full_curve_test();
    particle_position_box_test();
    particle_curve_fixture_test();
    particle_lifetime_test();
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
    NitroFlameSprite sprite;
    const float midpoint[3] = {0.5f, 0.5f, 0.5f};
    const float corner[3] = {0.0f, 0x1.fffffep-1f, 0.5f};
    assert(!nitro_flame_sprite(0.0f, midpoint, &sprite));
    assert(!nitro_flame_sprite(-0.01f, midpoint, &sprite));
    assert(!nitro_flame_sprite(0.1f, 0, &sprite));
    assert(!nitro_flame_sprite(0.1f, midpoint, 0));
    sprite.size = 123.0f;
    const float bad_samples[][3] = {{-0.01f, 0.5f, 0.5f},
                                    {0.5f, 1.0f, 0.5f},
                                    {0.5f, 0.5f, NAN}};
    for (unsigned i = 0; i < sizeof bad_samples / sizeof bad_samples[0]; ++i) {
        assert(!nitro_flame_sprite(0.1f, bad_samples[i], &sprite));
        assert(sprite.size == 123.0f);
    }
    assert(!nitro_flame_sprite(INFINITY, midpoint, &sprite));
    assert(!nitro_flame_sprite(NAN, midpoint, &sprite));
    assert(sprite.size == 123.0f);
    assert(nitro_flame_sprite(0.2f, midpoint, &sprite));
    assert(fabsf(sprite.offset[0]) < 0.000001f);
    assert(fabsf(sprite.offset[2] - 0.02392578f) < 0.000001f);
    assert(fabsf(sprite.size - 0.35f) < 0.000001f);
    assert(fabsf(sprite.rgba[0]) < 0.000001f);
    assert(fabsf(sprite.rgba[1] - 40.0f / 255.0f) < 0.000001f);
    assert(fabsf(sprite.rgba[3] - 60.0f / 255.0f) < 0.000001f);
    assert(nitro_flame_sprite(0.1f, corner, &sprite));
    assert(fabsf(sprite.offset[0] + 0.025f) < 0.000001f);
    assert(fabsf(sprite.offset[1] - 0.025f) < 0.000001f);
    assert(fabsf(sprite.size - 0.45404655f) < 0.00001f);
    assert(sprite.rgba[0] == 0.0f); /* Negative red is clamped. */
    assert(fabsf(sprite.rgba[1] - 13.369404f / 255.0f) < 0.00001f);
    assert(fabsf(sprite.rgba[2] - 177.191468f / 255.0f) < 0.00001f);
    assert(fabsf(sprite.rgba[3] - 18.842163f / 255.0f) < 0.00001f);
    /* A short sampled lifetime starts partway through the base-life curve. */
    assert(nitro_flame_sprite(0.04f, midpoint, &sprite));
    assert(fabsf(sprite.size - 0.33282084f) < 0.00002f);
    assert(fabsf(sprite.rgba[3] - 58.2820352f / 255.0f) < 0.00001f);
    /* A live particle can reach the last quantized tick before expiration. */
    assert(nitro_flame_sprite(1.0f / 1024.0f, midpoint, &sprite));
    assert(fabsf(sprite.size - 0.01135470f) < 0.00002f);
    assert(fabsf(sprite.rgba[3] - 2.75367f / 255.0f) < 0.00001f);
    /* Three live ticks of the same sampled particle: alpha is not linear. */
    assert(nitro_flame_sprite(179.0f / 1024.0f, midpoint, &sprite));
    assert(fabsf(sprite.size - 0.35654026f) < 0.00002f);
    assert(fabsf(sprite.rgba[3] - 1.69201f / 255.0f) < 0.00001f);
    assert(nitro_flame_sprite(90.0f / 1024.0f, midpoint, &sprite));
    assert(fabsf(sprite.size - 0.45493585f) < 0.00002f);
    assert(fabsf(sprite.rgba[3] - 31.97280f / 255.0f) < 0.00001f);
    return 0;
}
