#include "game_catalog.h"
#include "race.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    const uint32_t expected[]={0xb5a633a0u,0x79cead40u,0x4b938e3cu,0x4fde6febu,0x6ba31820u};
    for(int i=0;i<5;i++)assert(gcat_track_icon(i,N2_RACE_CIRCUIT)==expected[i]);
    assert(gcat_track_icon(5,N2_RACE_DRAG)==0x9574fa59u);
    assert(gcat_track_icon(5,N2_RACE_DRIFT)==0x441467b4u);
    assert(gcat_track_icon(5,N2_RACE_URL)==0xc5fa3835u);
    assert(gcat_track_icon(5,N2_RACE_STREETX)==0x2b36255fu);
    assert(gcat_track_icon(5,N2_RACE_CIRCUIT)==0x74ce8c0bu);
    assert(gcat_track_icon(-1,N2_RACE_DRAG)==0x74ce8c0bu);
    assert(gcat_track_icon(6,N2_RACE_DRAG)==0x74ce8c0bu);
    puts("track icons PASS");return 0;
}
