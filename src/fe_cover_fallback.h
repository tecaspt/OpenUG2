#ifndef FE_COVER_FALLBACK_H
#define FE_COVER_FALLBACK_H
#include <stdint.h>

/* A lost capture has no saved RNG state. This deterministic host policy is
 * distinct from the shared, clock-seeded retail state (0x57ecb0-0x57ed07). */
static inline uint32_t fe_cover_fallback_seed(uint32_t title) { return title; }
#endif
