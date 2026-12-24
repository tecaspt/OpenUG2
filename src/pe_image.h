/* Read-only access to the user's own speed2.exe by virtual address. */
#ifndef OPENUG2_PE_IMAGE_H
#define OPENUG2_PE_IMAGE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint32_t pe_u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline float pe_f32(const unsigned char *p) {
    uint32_t bits = pe_u32(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

/* Offset of a virtual address through the PE section table; 0 when outside the file. */
static inline size_t pe_offset(const unsigned char *p, size_t n, uint32_t va) {
    if (n < 64 || p[0] != 'M' || p[1] != 'Z') return 0;
    size_t pe = pe_u32(p + 60);
    if (pe > n - 64 || memcmp(p + pe, "PE\0\0", 4)) return 0;
    unsigned ns = p[pe+6] | p[pe+7] << 8, os = p[pe+20] | p[pe+21] << 8;
    size_t sec = pe + 24 + os;
    if (sec + (size_t)ns * 40 > n) return 0;
    uint32_t base = pe_u32(p + pe + 24 + 28);
    if (va < base) return 0;
    uint32_t rva = va - base;
    for (unsigned i = 0; i < ns; i++) {
        const unsigned char *s = p + sec + i * 40;
        uint32_t v = pe_u32(s + 12), size = pe_u32(s + 16), off = pe_u32(s + 20);
        if (rva >= v && rva - v < size && (size_t)off + (rva - v) < n) return (size_t)off + (rva - v);
    }
    return 0;
}

/* `len` bytes at `va`, or NULL. */
static inline const unsigned char *pe_at(const unsigned char *p, size_t n, uint32_t va, size_t len) {
    size_t o = pe_offset(p, n, va);
    return o && o + len <= n ? p + o : NULL;
}
#endif
