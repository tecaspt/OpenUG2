#ifndef FE_COVER_CLOCK_H
#define FE_COVER_CLOCK_H
#include <stdint.h>
/* 0x43bd90/0x43bdf0: scale the counter before 0x57ecd8 seeds the generator. */
static inline uint32_t fe_cover_seed(uint64_t counter, uint64_t frequency) {
    unsigned shift=0;
    if (frequency) {
        long double rate=2147483648.0L*1000.0L/(long double)frequency;
        while (rate<60000.0L && shift<63) { rate*=2; ++shift; }
    }
    return (uint32_t)(counter >> shift)+0x12345678u;
}
#endif
