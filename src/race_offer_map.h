#ifndef OPENUG2_RACE_OFFER_MAP_H
#define OPENUG2_RACE_OFFER_MAP_H

#include "ugui/ugui_bundle.h"
#include <stdint.h>
#include <stdio.h>

typedef struct OfferTrackRead {
    uint32_t id, length;
    int matches, bad;
} OfferTrackRead;

static uint32_t offer_track_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static int offer_track_chunk(void *context, const UgChunkRef *chunk) {
    OfferTrackRead *r = context;
    if (chunk->id != 0x34201u) return 0;
    if (chunk->size % 296) { r->bad = 1; return 1; }
    for (size_t i = 0; i < chunk->size; i += 296) {
        const uint8_t *p = chunk->payload + i;
        int id = (int16_t)((uint16_t)p[138] | (uint16_t)p[139] << 8);
        if (id == (int16_t)r->id) {
            r->length = offer_track_u32(p + 152);
            r->matches++;
        }
    }
    return 1;
}
static int offer_track_length(const char *root, unsigned id, uint32_t *length) {
    char path[768], err[160]; UgBuf data = {0};
    if (!root || !id || !length || snprintf(path, sizeof path, "%s/GLOBAL/GLOBALB.BUN", root) >= (int)sizeof path ||
        !ug_bundle_read(path, &data, err, sizeof err)) return 0;
    OfferTrackRead read = {id, 0, 0, 0};
    int ok = ug_chunks_walk(data.data, data.len, offer_track_chunk, &read, err, sizeof err);
    ug_buf_free(&data);
    if (!ok || read.bad || read.matches != 1 || !read.length) return 0;
    *length = read.length;
    return 1;
}
#endif
