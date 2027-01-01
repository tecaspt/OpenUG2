/* Borrowed view of the interactive audio metadata in SDATA/sdat.viv. */
#ifndef OPENUG2_MUSIC_INDEX_H
#define OPENUG2_MUSIC_INDEX_H
#include "music.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const uint8_t *data;
    unsigned nodes;
    size_t events_at, sections_at;
} MusicIndex;

static inline unsigned music_index_u16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static inline const uint8_t *music_index_node(const MusicIndex *index, unsigned i)
{
    if (i >= index->nodes) return NULL;
    return index->data + 4 * music_index_u16(index->data + 32 + i * 2);
}

/* The final node ends where the event offset list begins. The section
 * directory at the far end of the file has one entry per physical stream. */
static inline int music_index_open(MusicIndex *out, const uint8_t *d, size_t n, int streams)
{
    if (!d || n < 36 || n > 65536 || memcmp(d, "xDFP", 4) || d[4] != 4 ||
        streams < 1 || streams > MUSIC_MAX_STREAMS || (size_t)streams > (n - 32) / 8) return 0;
    size_t table = n - 8 * (size_t)streams;
    unsigned nodes = music_index_u16(d + 18);
    if (!nodes || nodes > (table - 32) / 2) return 0;
    size_t end = 32 + 2 * nodes;
    for (unsigned i = 0; i < nodes; i++) {
        size_t at = 4 * music_index_u16(d + 32 + 2 * i);
        if (at < end || at > table || table - at < 16) return 0;
        unsigned extra = (music_index_u16(d + at + 5) >> 4) & 31;
        end = at + 16 + 4 * extra;
        if (end > table) return 0;
    }
    if (d[15] > (table - end) / 2) return 0;
    *out = (MusicIndex){d, nodes, end, table};
    return 1;
}
#endif
