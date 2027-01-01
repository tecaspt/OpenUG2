#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include "scene_draw.h"

static void count_edges(void)
{
    for (unsigned count = 2; count <= 9; count++) {
        SceneDraw draw = {0x12345678u + count, {0, 0, 0, 0}};
        for (unsigned i = 0; i < 100; i++) {
            SceneDraw before = draw;
            unsigned take = scene_draw(&draw, count);
            assert(take < count);
            for (unsigned k = 0; k < count / 2; k++)
                assert(before.recent[k] != take + 1);
            assert(draw.recent[0] == take + 1);
        }
    }
}

static void mixed_history(void)
{
    SceneDraw draw = {0x31415926u, {0, 0, 0, 0}};
    const unsigned counts[] = {4, 6, 9, 4, 9, 6, 3, 8, 2, 7};
    for (unsigned i = 0; i < sizeof counts / sizeof counts[0]; i++) {
        unsigned count = counts[i];
        unsigned old[4];
        for (unsigned k = 0; k < 4; k++) old[k] = draw.recent[k];
        unsigned take = scene_draw(&draw, count);
        assert(take < count);
        for (unsigned k = 0; k < count / 2; k++) assert(old[k] != take + 1);
        assert(draw.recent[0] == take + 1);
        for (unsigned k = 1; k < 4; k++) assert(draw.recent[k] == old[k - 1]);
    }
}

static void old_four_way(void)
{
    uint32_t rng = 0x76543210u;
    SceneDraw draw = {0x76543210u, {0, 0, 0, 0}};
    unsigned last = UINT_MAX, prior = UINT_MAX;
    for (unsigned i = 0; i < 1000; i++) {
        unsigned old_take = 0;
        for (int attempt = 0; attempt < 32; ++attempt) {
            rng = rng * 1664525u + 1013904223u;
            old_take = rng >> 30;
            if (old_take != last && old_take != prior) break;
        }
        prior = last;
        last = old_take;
        unsigned take = scene_draw(&draw, 4);
        assert(take == old_take);
        assert(draw.rng == rng);
    }
}

/* The six-way case exercises the bounded retry limit. All 32 draws in
 * this window are recent. The final candidate plays, but the history
 * records the oldest of the proposed ordinals for the next event. */
static void bounded_retry(void)
{
    SceneDraw draw = {3777866316u, {3, 2, 4, 1}};
    unsigned seen = 0, last = 0;
    uint32_t rng = draw.rng;
    for (unsigned i = 0; i < 32; ++i) {
        rng = rng * 1664525u + 1013904223u;
        last = ((rng >> 16) * 6) >> 16;
        seen |= 1u << (last + 1);
    }
    assert(seen == ((1u << 3) | (1u << 2) | (1u << 4)));
    assert(last == 2 && rng == 1806544108u);
    assert(scene_draw(&draw, 6) == last);
    assert(draw.rng == rng);
    assert(draw.recent[0] == 4 && draw.recent[1] == 3);
    assert(draw.recent[2] == 2 && draw.recent[3] == 4);
}

static void invalid_inputs(void)
{
    SceneDraw draw = {7, {3, 2, 1, 4}}, before = draw;
    assert(scene_draw(&draw, 0) == UINT_MAX);
    assert(scene_draw(&draw, 1) == UINT_MAX);
    assert(scene_draw(&draw, 10) == UINT_MAX);
    assert(draw.rng == before.rng);
    for (unsigned i = 0; i < 4; i++) assert(draw.recent[i] == before.recent[i]);
    assert(scene_draw(NULL, 4) == UINT_MAX);
}

int main(void)
{
    count_edges();
    mixed_history();
    old_four_way();
    bounded_retry();
    invalid_inputs();
    puts("scene draw checks passed");
    return 0;
}
