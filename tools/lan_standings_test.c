#include "lan_standings.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void ordering(void) {
    LanStandings s={0};
    lan_standings_begin(&s,9,(1u<<LAN_PLAYERS)-1u);
    assert(lan_standings_valid(&s,0));
    assert(!lan_standings_valid(&s,1));
    assert(lan_standings_record(&s,9,1,LAN_ROW_FINISHED,0x80000010u));
    assert(lan_standings_record(&s,9,2,LAN_ROW_FINISHED,0x80000010u));
    assert(lan_standings_record(&s,9,0,LAN_ROW_FINISHED,4));
    assert(lan_standings_record(&s,9,3,LAN_ROW_ENGINE,0));
    assert(lan_standings_record(&s,9,4,LAN_ROW_QUIT,0));
    assert(lan_standings_record(&s,9,5,LAN_ROW_CRASH,0));
    assert(lan_standings_valid(&s,1));
    assert(lan_standings_after(&s,2,0));
    assert(!lan_standings_after(&s,0,2));
    assert(lan_standings_after(&s,1,0)); /* smaller integer tick wins, even above signed range */
    assert(lan_standings_after(&s,2,1)); /* same high tick: original slot breaks tie */
    assert(lan_standings_after(&s,3,1));
    assert(!lan_standings_after(&s,1,3));
    assert(lan_standings_after(&s,5,3)); /* engine and crash rank equally; original slot breaks tie */
    assert(lan_standings_after(&s,4,5)); /* failures precede quits */

    /* A terminal result is immutable, including after a later departure. */
    assert(!lan_standings_record(&s,9,2,LAN_ROW_QUIT,0));
    assert(s.row[2].status==LAN_ROW_FINISHED && s.row[2].tick==0x80000010u);
    const int order[]={0,1,2,3,5,4};
    for(int a=0;a<LAN_PLAYERS;a++)for(int b=0;b<LAN_PLAYERS;b++)
        assert(lan_standings_after(&s,order[a],order[b])==(a>b));
    /* A guest who drops before finishing remains a quit. */
    lan_standings_begin(&s,10,0x3fu);
    assert(lan_standings_record(&s,10,4,LAN_ROW_QUIT,0));
    assert(!lan_standings_record(&s,10,4,LAN_ROW_FINISHED,77));
    assert(s.row[4].status==LAN_ROW_QUIT && s.row[4].tick==0);
}

static void revision_and_sparse_slots(void) {
    LanStandings s={0};
    lan_standings_begin(&s,0,(1u<<0)|(1u<<4)); /* wrapped revision and sparse guests */
    assert(s.revision==0 && s.row[0].status==LAN_ROW_RACING && s.row[4].status==LAN_ROW_RACING);
    assert(s.row[1].status==LAN_ROW_EMPTY && s.row[5].status==LAN_ROW_EMPTY);
    assert(!lan_standings_record(&s,1,4,LAN_ROW_QUIT,0));
    assert(!lan_standings_record(&s,0,3,LAN_ROW_QUIT,0));
    assert(!lan_standings_record(&s,0,4,LAN_ROW_RACING,0));
    assert(!lan_standings_record(&s,0,4,LAN_ROW_FINISHED,0));
    assert(!lan_standings_record(&s,0,4,LAN_ROW_ENGINE,1));
    assert(lan_standings_record(&s,0,4,LAN_ROW_FINISHED,0x80000011u));
    assert(lan_standings_record(&s,0,0,LAN_ROW_QUIT,0));
    assert(lan_standings_valid(&s,1));

    lan_standings_begin(&s,11,1u); /* host alone is a valid active race */
    assert(lan_standings_valid(&s,0) && !lan_standings_valid(&s,1));
    assert(lan_standings_record(&s,11,0,LAN_ROW_ENGINE,0));
    assert(lan_standings_valid(&s,1));
    lan_standings_begin(&s,12,1u<<5); /* host must be present */
    assert(!lan_standings_valid(&s,0));
}

static void malformed_rows(void) {
    LanStandings s={0};
    lan_standings_begin(&s,3,3u);
    assert(!lan_standings_record(&s,3,1,LAN_ROW_FINISHED,0));
    assert(!lan_standings_record(&s,3,1,LAN_ROW_EMPTY,0));
    assert(!lan_standings_record(&s,3,1,LAN_ROW_RACING,0));
    assert(!lan_standings_record(&s,3,1,99,0));
    assert(lan_standings_valid(&s,0));
    s.row[1].status=99;assert(!lan_standings_valid(&s,0));
    lan_standings_begin(&s,4,3u);s.row[1].status=LAN_ROW_FINISHED;s.row[1].tick=0;
    assert(!lan_standings_valid(&s,0));
    s.row[1].status=LAN_ROW_ENGINE;s.row[1].tick=2;
    assert(!lan_standings_valid(&s,0));
    s.row[0].status=LAN_ROW_EMPTY;
    assert(!lan_standings_valid(&s,0));
    lan_standings_begin(&s,5,3u);
    s.row[1].status=LAN_ROW_QUIT;s.row[1].tick=1;
    assert(!lan_standings_valid(&s,0));
    lan_standings_begin(&s,6,3u);
    assert(!lan_standings_after(&s,0,1));
    assert(!lan_standings_after(&s,-1,1));
    assert(!lan_standings_after(&s,0,LAN_PLAYERS));
}

static void drift_scores(void) {
    LanStandings s={0};
    lan_standings_begin(&s,44,(1u<<LAN_PLAYERS)-1u);
    assert(!s.by_score);
    assert(!lan_standings_record_score(&s,44,0,LAN_ROW_FINISHED,1,1));
    s.by_score=1;
    assert(!lan_standings_record(&s,44,0,LAN_ROW_FINISHED,1));
    assert(!lan_standings_record_score(&s,45,0,LAN_ROW_FINISHED,1,1));
    assert(!lan_standings_record_score(&s,44,-1,LAN_ROW_FINISHED,1,1));
    assert(!lan_standings_record_score(&s,44,LAN_PLAYERS,LAN_ROW_FINISHED,1,1));
    assert(!lan_standings_record_score(&s,44,0,LAN_ROW_FINISHED,0,1));
    assert(!lan_standings_record_score(&s,44,0,LAN_ROW_QUIT,1,1));
    assert(!lan_standings_record_score(&s,44,0,LAN_ROW_FINISHED,1,LAN_SCORE_MAX+1u));
    assert(lan_standings_record_score(&s,44,0,LAN_ROW_FINISHED,50,100));
    assert(lan_standings_record_score(&s,44,1,LAN_ROW_FINISHED,100,200));
    assert(lan_standings_record_score(&s,44,2,LAN_ROW_FINISHED,200,200));
    assert(lan_standings_record_score(&s,44,3,LAN_ROW_ENGINE,0,100));
    assert(lan_standings_record_score(&s,44,4,LAN_ROW_QUIT,0,LAN_SCORE_MAX));
    assert(lan_standings_record_score(&s,44,5,LAN_ROW_CRASH,0,200));
    assert(!lan_standings_record_score(&s,44,1,LAN_ROW_QUIT,0,500));
    assert(s.row[1].status==LAN_ROW_FINISHED && s.row[1].score==200);
    assert(lan_standings_valid(&s,1));
    assert(lan_standings_after(&s,0,1)); /* higher points win despite later finish */
    assert(lan_standings_after(&s,2,1)); /* equal points retain slot ordering */
    assert(lan_standings_after(&s,3,5)); /* score orders within failures */
    assert(lan_standings_after(&s,4,3)); /* failures precede withdrawals */
    assert(lan_standings_place(&s,0)==3);
    assert(lan_standings_place(&s,1)==1 && lan_standings_place(&s,2)==1);
    assert(lan_standings_place(&s,3)==0 && lan_standings_place(&s,4)==0);
    assert(lan_standings_place(&s,-1)==0 && lan_standings_place(&s,LAN_PLAYERS)==0);
    const int order[]={1,2,0,5,3,4};
    for(int a=0;a<LAN_PLAYERS;a++)for(int b=0;b<LAN_PLAYERS;b++)
        assert(lan_standings_after(&s,order[a],order[b])==(a>b));
}

static void score_validation(void) {
    LanStandings s={0};
    lan_standings_begin(&s,1,3u);
    assert(!lan_standings_place(&s,0));
    s.by_score=2;assert(!lan_standings_valid(&s,0));
    s.by_score=-1;assert(!lan_standings_valid(&s,0));
    s.by_score=1;s.row[0].score=1;assert(!lan_standings_valid(&s,0));
    s.row[0].score=0;s.row[2].score=1;assert(!lan_standings_valid(&s,0));
    s.row[2].score=0;
    assert(lan_standings_record_score(&s,1,0,LAN_ROW_FINISHED,7,10));
    assert(lan_standings_record_score(&s,1,1,LAN_ROW_QUIT,0,11));
    assert(lan_standings_valid(&s,1));
    s.row[1].score=LAN_SCORE_MAX+1u;assert(!lan_standings_valid(&s,1));
    s.row[1].score=11;s.by_score=0;assert(!lan_standings_valid(&s,1));

    lan_standings_begin(&s,2,7u);
    assert(lan_standings_record(&s,2,0,LAN_ROW_FINISHED,20));
    assert(lan_standings_record(&s,2,1,LAN_ROW_FINISHED,20));
    assert(lan_standings_record(&s,2,2,LAN_ROW_FINISHED,10));
    assert(lan_standings_place(&s,0)==2 && lan_standings_place(&s,1)==3);
    assert(lan_standings_place(&s,2)==1);
}

int main(void) {
    ordering();
    revision_and_sparse_slots();
    malformed_rows();
    drift_scores();
    score_validation();
    puts("lan_standings_test: PASS");
    return 0;
}
