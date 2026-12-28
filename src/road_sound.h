/* Data links for the continuous road player. */
#ifndef OPENUG2_ROAD_SOUND_H
#define OPENUG2_ROAD_SOUND_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define ROAD_SOUND_LOOPS 7
typedef struct { int sample[ROAD_SOUND_LOOPS]; } RoadSound;
static inline uint32_t road_u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static inline int road_sound_parse(const unsigned char *d, size_t n, int samples, RoadSound *out) {
    RoadSound result;
    if (!d || !out || samples <= 0 || n < 0x40 || memcmp(d, "ABKC", 4)) return 0;
    size_t refs = road_u32(d + 0x34);
    if (refs > n || n - refs < 44 || road_u32(d + refs) != 10) return 0;
    size_t slot = road_u32(d + refs + 4 + 7 * 4);
    if (slot > n || n - slot < 4) return 0;
    size_t list = road_u32(d + slot);
    if (list > n || n - list < 4 + ROAD_SOUND_LOOPS * 12 || road_u32(d + list) != ROAD_SOUND_LOOPS) return 0;
    for (int i = 0; i < ROAD_SOUND_LOOPS; i++) {
        const unsigned char *entry = d + list + 4 + i * 12;
        uint32_t id = road_u32(entry + 4);
        if (road_u32(entry) != 0xff00 || road_u32(entry + 8) != 0 || !id || id > (uint32_t)samples) return 0;
        result.sample[i] = (int)id - 1;
    }
    *out = result;
    return 1;
}
static inline int road_sound_type(int surface) {
    switch (surface) {
    case 1: case 3: return 5;
    case 2: case 13: return 4;
    case 8: case 26: return 7;
    case 9: case 10: case 15: return 0;
    case 11: case 12: case 17: return 2;
    case 14: return 3;
    case 16: return 1;
    case 25: return 6;
    default: return -1;
    }
}
static inline int road_sound_sample(const RoadSound *bank, int surface) {
    int type = road_sound_type(surface);
    if (!bank || type < 0) return -1;
    if (type >= ROAD_SOUND_LOOPS) type = ROAD_SOUND_LOOPS - 1;
    return bank->sample[type];
}
#endif
