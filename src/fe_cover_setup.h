#ifndef FE_COVER_SETUP_H
#define FE_COVER_SETUP_H
#include <stddef.h>
#include <stdint.h>
#include "fe_cover_fallback.h"

/* 0x510790, 0x5105c0, 0x43c1c0. The state belongs to the caller. */
static uint32_t fe_cover_word(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned fe_cover_random(uint32_t *state, unsigned count) {
    uint32_t old = *state, x = old ^ 0x1d872b41u;
    unsigned result = old % count;
    uint32_t y = x ^ (x >> 5);
    *state = (y << 27) ^ y ^ x;
    return result;
}
/* 0x5105d9-0x510674 returns six selections; the last two are used for
 * subsequent setup lookups at 0x523d5c and 0x523e32. */
static int fe_cover_choices(const uint8_t *payload, size_t size, uint32_t title,
                            uint32_t *state, uint32_t out[6]) {
    static const unsigned offsets[] = {0x20,0x2c,0x34,0x48,0x54,0x60};
    static const unsigned capacities[] = {3,2,5,3,3,2};
    if (!payload || !state || !out || size < 0x110c) return 0;
    uint32_t count = fe_cover_word(payload + 8);
    if (!count || count > (size - 0x110c) / 0x68) return 0;
    const uint8_t *rec = payload + 0x110c;
    for (uint32_t i = 0; i < count; i++)
        if (fe_cover_word(payload + 0x110c + (size_t)i * 0x68) == title) {
            rec = payload + 0x110c + (size_t)i * 0x68; break;
        }
    for (int i = 0; i < 6; i++) {
        unsigned n = fe_cover_word(rec + 8 + 4*i);
        if (n > capacities[i]) return 0;
    }
    for (int i = 0; i < 6; i++) {
        unsigned n = fe_cover_word(rec + 8 + 4*i);
        unsigned choice = n > (i < 4 ? 1u : 0u) ? fe_cover_random(state,n) : 0;
        out[i] = fe_cover_word(rec + offsets[i] + 4*choice);
    }
    return 1;
}
/* 0x523d50-0x523db4: choice 4 identifies a 0x38-byte camera setup.
 * Its flags and twelve words are consumed by the camera routines at
 * 0x4c2070/0x4c1860; their interpretation remains unresolved. */
static inline int fe_cover_camera(const uint8_t *payload, size_t size, uint32_t key,
                           uint32_t *flags, uint32_t words[12]) {
    if (!payload || !flags || !words || size < 12) return 0;
    uint32_t count = fe_cover_word(payload);
    if (count > (size - 12) / 0x38) return 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *rec = payload + 12 + (size_t)i * 0x38;
        if (fe_cover_word(rec) != key) continue;
        *flags = fe_cover_word(rec + 4);
        for (int j = 0; j < 12; j++) words[j] = fe_cover_word(rec + 8 + 4*j);
        return 1;
    }
    return 0;
}
static int fe_cover_layers(const uint8_t *payload, size_t size, uint32_t title,
                           uint32_t *state, uint32_t out[4]) {
    uint32_t choices[6];
    if (!out || !fe_cover_choices(payload, size, title, state, choices)) return 0;
    for (int i = 0; i < 4; i++) out[i] = choices[i];
    return 1;
}
#endif
