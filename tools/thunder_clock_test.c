/* Weather timer, stream occupancy and the two intensity thresholds. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "../src/thunder_clock.h"

static void cadence(void)
{
    ThunderClock s = {0};
    uint32_t seed = 11;
    assert(thunder_clock_tick(&s, &seed, 140, 0, 0, 0) == THUNDER_NONE);
    assert(thunder_clock_tick(&s, &seed, .02f, .25f, 0, 0) == THUNDER_NONE);
    assert(s.elapsed > 140 && !s.count && seed == 11);
    assert(thunder_clock_tick(&s, &seed, .02f, nextafterf(.25f, 1), 0, 0) == THUNDER_LIGHT);
    assert(!s.elapsed && s.count == 1 && s.delay == 36);
    uint32_t advanced = seed;
    assert(thunder_clock_tick(&s, &seed, 36, .7f, 0, 0) == THUNDER_NONE);
    assert(s.elapsed == 36 && s.count == 1);
    assert(thunder_clock_tick(&s, &seed, 1, .7f, 1, 0) == THUNDER_NONE);
    assert(thunder_clock_tick(&s, &seed, 290, 0, 0, 0) == THUNDER_NONE);
    assert(s.elapsed == 327 && s.count == 1);
    for (unsigned j = 0; j < 32; ++j) {
        assert(s.count == j + 1);
        assert(thunder_clock_tick(&s, &seed, .025f, .7f, 0, 0) == THUNDER_NONE);
    }
    assert(!s.count && seed == advanced);
    assert(thunder_clock_tick(&s, &seed, .025f, .5f, 0, 0) == THUNDER_HEAVY);
    assert(!s.elapsed && s.count == 1 && s.delay == 25 + advanced % 20);
}

static void busy(void)
{
    ThunderClock s = {.elapsed = 27, .delay = 27};
    uint32_t seed = 19;
    assert(!thunder_clock_tick(&s, &seed, .025f, .3f, 0, 1));
    assert(!s.elapsed && !s.count && seed == 19 && s.delay == 27);
    assert(!thunder_clock_tick(&s, &seed, 27, .3f, 0, 0));
    assert(thunder_clock_tick(&s, &seed, .025f, nextafterf(.5f, 0), 0, 0) == THUNDER_LIGHT);
    assert(s.delay == 44);
    /* A busy first attempt has no previous wait to repeat. */
    s = (ThunderClock){0};
    seed = 0;
    assert(!thunder_clock_tick(&s, &seed, .025f, .6f, 0, 1));
    assert(!s.elapsed && !s.delay && !s.count && !seed);
    assert(thunder_clock_tick(&s, &seed, .025f, .6f, 0, 0) == THUNDER_HEAVY);
    assert(s.delay == 25);
}

static void held(void)
{
    ThunderClock s = {.elapsed = 12};
    uint32_t seed = 72;
    assert(!thunder_clock_tick(&s, &seed, 0, 1, 0, 0));
    assert(!thunder_clock_tick(&s, &seed, -1, 1, 0, 0));
    assert(!thunder_clock_tick(&s, &seed, NAN, 1, 0, 0));
    assert(!thunder_clock_tick(&s, &seed, INFINITY, 1, 0, 0));
    assert(!thunder_clock_tick(NULL, &seed, .02f, 1, 0, 0));
    assert(!thunder_clock_tick(&s, NULL, .02f, 1, 0, 0));
    assert(s.elapsed == 12 && !s.count && seed == 72);
    assert(!thunder_clock_tick(&s, &seed, 1, NAN, 0, 0));
    assert(!thunder_clock_tick(&s, &seed, 1, INFINITY, 0, 0));
    assert(s.elapsed == 14 && !s.count && seed == 72);
}

int main(void)
{
    cadence();
    busy();
    held();
    puts("thunder clock passed");
    return 0;
}
