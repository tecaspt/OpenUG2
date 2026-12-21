#ifndef STREET_FLARES_H
#define STREET_FLARES_H
/* Track flare records (pack 0x80135100, child 0x135102, 0x30-byte records
 * after 16-byte alignment; read by 0x48e110-0x48e16c). Position at +0x10,
 * type +0x2c, flags +0x2d, section +0x2e. The shipped STREAML4R* bundles hold
 * only type 9 (STREET-FLARES.md): drawn with layer 0x7f3b90 by the builder
 * at 0x490920. */
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef struct { float pos[3]; unsigned char type, flags; uint16_t section; } N2StreetFlare;

static inline uint32_t sf_u32(const unsigned char *p) { uint32_t v; memcpy(&v, p, 4); return v; }

static int n2_street_flare_walk(const unsigned char *d, long base, long beg, long end,
                                N2StreetFlare *out, int cap, int *count) {
    for (long o = beg; o < end;) {
        if (end - o < 8) return 1;
        uint32_t magic = sf_u32(d + o), size = sf_u32(d + o + 4);
        long payload = o + 8;
        if ((uint64_t)size > (uint64_t)(end - payload)) return 1;
        long next = payload + (long)size;
        if (magic == 0x00135102u) {
            long first = base + ((payload - base + 15) & ~15L);
            for (long r = first; r + 0x30 <= next; r += 0x30) {
                N2StreetFlare f;
                memcpy(f.pos, d + r + 0x10, 12);
                f.type = d[r + 0x2c]; f.flags = d[r + 0x2d];
                memcpy(&f.section, d + r + 0x2e, 2);
                if (!isfinite(f.pos[0]) || !isfinite(f.pos[1]) || !isfinite(f.pos[2]) ||
                    fabsf(f.pos[0]) > 60000.0f || fabsf(f.pos[1]) > 60000.0f ||
                    fabsf(f.pos[2]) > 60000.0f) continue;
                if (*count >= cap) return 0;
                out[(*count)++] = f;
            }
        } else if (magic && (magic >> 28) == 8) {
            if (!n2_street_flare_walk(d, base, payload, next, out, cap, count)) return 0;
        }
        o = next;
    }
    return 1;
}

/* Returns the number of records stored (all, including duplicates across
 * overlapping bundles: the caller dedupes when appending). */
static int n2_load_street_flares(const unsigned char *d, long len, N2StreetFlare *out, int cap) {
    int count = 0;
    if (!d || len <= 0 || !out || cap <= 0) return 0;
    n2_street_flare_walk(d, 0, 0, len, out, cap, &count);
    return count;
}
#endif
