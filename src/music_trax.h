#ifndef MUSIC_TRAX_H
#define MUSIC_TRAX_H
#include "settings.h"

typedef struct MusicTrax {
    StTraxEntry entries[ST_TRAX_COUNT];
    uint32_t configured[2], remaining[2];
    unsigned cursor[2];
    int random, initialized, first_pending;
} MusicTrax;
/* Returns nonzero when selection settings changed and both cycles were reset. */
int music_trax_configure(MusicTrax *t, const StProfile *profile);
int music_trax_next(MusicTrax *t, int in_game);
#endif
