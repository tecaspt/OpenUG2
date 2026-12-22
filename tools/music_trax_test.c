#include "music_trax.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    StProfile p = {0}; MusicTrax t = {0};
    StProfile boot = {0}; MusicTrax initial = {0};
    for (int i = 0; i < ST_TRAX_COUNT; i++) boot.trax[i] = (StTraxEntry){(unsigned)i, 3};
    boot.audio.trax_order = 1;
    assert(music_trax_configure(&initial, &boot));
    assert(music_trax_next(&initial, 0) == 0);
    for (int i = 1; i < ST_TRAX_COUNT; i++) assert(music_trax_next(&initial, 0) != 0);
    MusicTrax sequential = {0};
    boot.audio.trax_order = 0;
    boot.trax[0] = (StTraxEntry){1, 3};
    boot.trax[1] = (StTraxEntry){0, 3};
    assert(music_trax_configure(&sequential, &boot));
    assert(music_trax_next(&sequential, 0) == 0);
    assert(music_trax_next(&sequential, 0) == 1);
    for (int i = 0; i < ST_TRAX_COUNT; i++) p.trax[i].track = i;
    p.trax[0] = (StTraxEntry){5, 1};
    p.trax[1] = (StTraxEntry){3, 2};
    p.trax[2] = (StTraxEntry){8, 3};
    p.trax[3] = (StTraxEntry){9, 0};
    assert(music_trax_configure(&t, &p));
    assert(music_trax_next(&t, 0) == 5);
    assert(music_trax_next(&t, 1) == 3);
    assert(music_trax_next(&t, 0) == 8);
    assert(music_trax_next(&t, 1) == 8);
    assert(music_trax_next(&t, 0) == 5);
    assert(!music_trax_configure(&t, &p));
    p.audio.trax_order = 1;
    assert(music_trax_configure(&t, &p));
    srand(1);
    for (int cycle = 0; cycle < 30; cycle++) {
        int a = music_trax_next(&t, 0), b = music_trax_next(&t, 0);
        assert((a == 5 && b == 8) || (a == 8 && b == 5));
    }
    memset(p.trax, 0, sizeof p.trax);
    assert(music_trax_configure(&t, &p));
    assert(music_trax_next(&t, 0) == -1 && music_trax_next(&t, 1) == -1);
    puts("music trax: ok");
    return 0;
}
