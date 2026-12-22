#include "music_trax.h"
#include <stdlib.h>

int music_trax_configure(MusicTrax *t, const StProfile *p)
{
    int random = p->audio.trax_order != 0;
    if (!t->initialized) t->first_pending = 1;
    int changed = !t->initialized || t->random != random;
    for (int i = 0; i < ST_TRAX_COUNT; i++)
        if (t->entries[i].track != p->trax[i].track || t->entries[i].mode != p->trax[i].mode)
            changed = 1;
    if (!changed) return 0;
    t->configured[0] = t->configured[1] = 0;
    for (int i = 0; i < ST_TRAX_COUNT; i++) {
        t->entries[i] = p->trax[i];
        unsigned track = p->trax[i].track, mode = p->trax[i].mode;
        if (track >= ST_TRAX_COUNT || mode > 3) continue;
        if (mode & 1) t->configured[0] |= 1u << track;
        if (mode & 2) t->configured[1] |= 1u << track;
    }
    for (int i = 0; i < 2; i++) { t->remaining[i] = t->configured[i]; t->cursor[i] = 0; }
    t->random = random; t->initialized = 1;
    return 1;
}

int music_trax_next(MusicTrax *t, int in_game)
{
    int list = !!in_game;
    if (!t->configured[list]) return -1;
    if (!t->remaining[list]) { t->remaining[list] = t->configured[list]; t->cursor[list] = 0; }
    int track = -1;
    /* Boot Save/Load reference: track 0 plays first when enabled. */
    if (t->first_pending) {
        t->first_pending = 0;
        if (!list && (t->remaining[list] & 1u)) track = 0;
    }
    if (track < 0 && t->random) {
        unsigned count = 0;
        for (unsigned i = 0; i < ST_TRAX_COUNT; i++) if (t->remaining[list] & (1u << i)) count++;
        unsigned pick = (unsigned)rand() % count;
        for (unsigned i = 0; i < ST_TRAX_COUNT; i++) if (t->remaining[list] & (1u << i)) {
            if (!pick--) { track = (int)i; break; }
        }
    } else if (track < 0) {
        while (t->cursor[list] < ST_TRAX_COUNT) {
            unsigned candidate = t->entries[t->cursor[list]++].track;
            if (candidate < ST_TRAX_COUNT && (t->remaining[list] & (1u << candidate))) { track = (int)candidate; break; }
        }
    }
    if (track >= 0) t->remaining[list] &= ~(1u << track);
    return track;
}
