/* Game-thread random draw shared by the sound controls. Callers keep
 * independent sequences so adding a voice cannot change a collision. */
#ifndef OPENUG2_SFX_RANDOM_H
#define OPENUG2_SFX_RANDOM_H
#include <stdint.h>

static inline unsigned sfx_game_random(uint32_t *seed,unsigned limit) {
    if (!limit) return 0;
    unsigned r=*seed%limit;
    uint32_t x=*seed^0x1d872b41u,y=(x>>5)^x;
    *seed=(y<<27)^y^x;
    return r;
}
#endif
