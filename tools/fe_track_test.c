#include "fe_menu.h"
#include "race.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    {
        GameCatalog tracks={0};
        tracks.nev=3;
        tracks.ev[0]=(GcEvent){.id=4174,.kind=N2_RACE_DRIFT,.downhill=1};
        tracks.ev[1]=(GcEvent){.id=4175,.kind=N2_RACE_DRIFT,.downhill=1};
        tracks.ev[2]=(GcEvent){.id=4100,.kind=N2_RACE_DRIFT};
        FeChoice selection={.cat=&tracks,.kind=N2_RACE_DRIFT};
        assert(fet_build_events(&selection) && selection.nevents==3);
        selection.split_session=1;
        assert(fet_build_events(&selection) && selection.nevents==2);
        for(int i=0;i<selection.nevents;i++)assert(tracks.ev[selection.event_indices[i]].downhill);
        selection.network=1;
        assert(fet_build_events(&selection) && selection.nevents==3);
    }
    GameCatalog cat={0};
    cat.nev=16;
    cat.ev[15]=(GcEvent){.id=4011,.kind=N2_RACE_CIRCUIT,.allows_reverse=1};
    FeChoice c={.cat=&cat};c.nevents=3;c.event_indices[0]=8;c.event_indices[1]=12;c.event_indices[2]=15;
    fet_move(&c,-1,0,0);assert(c.selected==0 && c.event_index==8);
    fet_move(&c,1,0,0);assert(c.selected==1 && c.event_index==12);
    fet_move(&c,1,0,0);fet_move(&c,1,0,0);assert(c.selected==2 && c.event_index==15);
    /* Circuit: Direction, Lap KO, Laps, Traffic, Opponents, Difficulty, Catch Up; every value wraps. */
    c.kind=1;c.laps=3;c.difficulty=1;c.rules=rr_options_default();
    assert(c.rules.opponents==-1 && c.rules.reverse==0 && c.rules.lap_knockout==0);
    assert(fet_race_options(c.rules,1,4011,0,1).traffic==1 && fet_race_options(c.rules,1,4011,0,1).opponents==3);
    assert(fet_row_count(&c)==7);
    fet_move(&c,1,0,1);assert(c.rules.reverse==1);fet_move(&c,1,0,1);assert(c.rules.reverse==0);
    fet_move(&c,1,1,1);assert(c.option==1);
    c.laps=5;c.rules.opponents=1;
    fet_move(&c,-1,0,1);assert(c.rules.lap_knockout==1 && c.rules.opponents==3 && c.laps==3);
    assert(!fet_row_enabled(&c,2) && fet_row_enabled(&c,3) && !fet_row_enabled(&c,4));
    fet_move(&c,1,1,1);assert(c.option==3);fet_move(&c,1,1,1);assert(c.option==5);   /* held rows skipped */
    c.option=1;fet_move(&c,-1,0,1);assert(c.rules.lap_knockout==0 && fet_row_enabled(&c,2));
    fet_move(&c,1,1,1);assert(c.option==2);
    c.laps=1;fet_move(&c,-1,0,1);assert(c.laps==10);fet_move(&c,1,0,1);assert(c.laps==1);
    fet_move(&c,1,1,1);fet_move(&c,1,0,1);assert(c.rules.traffic==2);
    fet_move(&c,1,0,1);fet_move(&c,1,0,1);assert(c.rules.traffic==0);
    fet_move(&c,1,1,1);fet_move(&c,1,0,1);assert(c.rules.opponents==0);
    fet_move(&c,-1,0,1);assert(c.rules.opponents==3);
    fet_move(&c,1,1,1);fet_move(&c,1,0,1);assert(c.difficulty==2);
    fet_move(&c,1,0,1);assert(c.difficulty==0);
    fet_move(&c,1,1,1);assert(c.option==6);fet_move(&c,-1,0,1);assert(c.rules.catch_up==0);
    fet_move(&c,-1,0,1);assert(c.rules.catch_up==1);
    fet_move(&c,1,1,1);assert(c.option==0);
    /* Direction is listed only when the event can be reversed. */
    cat.ev[15].allows_reverse=0;assert(fet_row_count(&c)==6);
    c.kind=2;assert(fet_row_count(&c)==4);
    c.kind=3;cat.ev[15].id=4201;assert(fet_row_count(&c)==4);
    cat.ev[15].id=4211;assert(fet_row_count(&c)==3);
    c.kind=4;assert(fet_row_count(&c)==3);
    assert(fet_race_options(rr_options_default(),4,4011,0,0).traffic==2);
    cat.ev[15]=(GcEvent){.id=4174,.kind=N2_RACE_DRIFT,.downhill=1};assert(fet_row_count(&c)==2);
    c.kind=5;assert(fet_row_count(&c)==4);
    c.kind=6;assert(fet_row_count(&c)==4);
    c.option=0;
    c.ncars=2;c.cars[0]=2;c.cars[1]=4;c.car_index=2;c.preview_wait=1;
    fec_move(&c,-1);assert(c.car_index==2);
    fec_move(&c,1);assert(c.car_index==4 && c.preview_wait==0);
    fec_move(&c,1);assert(c.car_index==4);
    puts("fe_track_test: all checks PASS");return 0;
}
