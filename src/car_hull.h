#ifndef OPENUG2_CAR_HULL_H
#define OPENUG2_CAR_HULL_H

#include "asset_chunks.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    char name[32];
    uint32_t hash, count;
    int found, invalid;
    float width;
} CarHullRead;

static float car_hull_float(const unsigned char *p) {
    uint32_t bits = asset_chunk_u32(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static int car_hull_vertices(const unsigned char *data, long bytes, CarHullRead *read) {
    if ((uint64_t)read->count * 48 != (uint64_t)bytes) return 0;
    double low = DBL_MAX, high = -DBL_MAX;
    for (long i = 0; i < bytes; i += 48) {
        const unsigned char *v = data + i + 16;
        float x = car_hull_float(v), y = car_hull_float(v + 4), z = car_hull_float(v + 8);
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
        low = fmin(low, y);
        high = fmax(high, y);
    }
    double width = (high - low) * 0.5;
    if (!(width > 0) || width > FLT_MAX || (float)width == 0) return 0;
    read->width = (float)width;
    return 1;
}

static int car_hull_part(const unsigned char *data, uint32_t tag,
                         long body, long end, void *context) {
    CarHullRead *read = context;
    /* The shape registry returns its first match. CIVIC has two chassis
     * entries under the same name and their dimensions differ. */
    if (read->invalid || read->found) return 0;
    if (read->count) {
        if (read->width > 0) {
            if (tag != 0x39202u) read->invalid = 1;
            else read->found = 1;
        } else if (tag != 0x39201u || !car_hull_vertices(data + body, end - body, read)) {
            read->invalid = 1;
        }
        return 0;
    }
    if (tag != 0x39200u) return 0;
    long h = body;
    while (h - body < 12 && end - h >= 4 && asset_chunk_u32(data + h) == 0x11111111u) h += 4;
    if (end - h < 60 || !memchr(data + h + 28, 0, 32) ||
        strcmp((const char *)data + h + 28, read->name) != 0) return 0;
    if (end - h != 88 || asset_chunk_u32(data + h) != 3 || asset_chunk_u32(data + h + 4) != 3 ||
        asset_chunk_u32(data + h + 16) != 1 || asset_chunk_u32(data + h + 24) != read->hash)
        read->invalid = 1;
    read->count = asset_chunk_u32(data + h + 20);
    if (!read->count) read->invalid = 1;
    return 0;
}

static int car_hull_container(const unsigned char *data, uint32_t tag,
                              long payload, long end, void *context) {
    CarHullRead *read = context;
    if (tag == 0x80034020u && !read->invalid &&
        (!asset_chunks_walk(data, payload, end, car_hull_part, read) ||
         (read->count && !read->found))) read->invalid = 1;
    return 0;
}

/* Return the stock collision half-width in metres. Leave the caller's
 * value alone if the named chassis is absent or malformed. */
static int car_hull_half_width(const unsigned char *data, long len, const char *car, float *half_width) {
    if (!data || len < 0 || !car || !half_width || sizeof(float) != 4) return 0;
    CarHullRead read = { .hash = UINT32_MAX };
    size_t i = 0;
    while (car[i]) {
        unsigned char c = (unsigned char)car[i];
        if (i >= sizeof read.name - 4 || c >= 128) return 0;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
        read.name[i++] = (char)c;
    }
    if (!i) return 0;
    memcpy(read.name + i, "_CV", 4);
    for (size_t j = 0; read.name[j]; j++) read.hash = read.hash * 33u + (unsigned char)read.name[j];
    if (!asset_chunks_walk(data, 0, len, car_hull_container, &read) || read.invalid || read.found != 1) return 0;
    *half_width = read.width;
    return 1;
}
#endif
