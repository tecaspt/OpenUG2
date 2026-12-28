#include <math.h>
#include "race_rules.h"
#include "career_url_result.h"
#include <assert.h>
#include "race.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Grid slots (0x5264a0), fixtures for a field of four and six. */
static void check_grid(void) {
    static const int want[4][6]={{RR_GRID_RANDOM,4,2,3,2,1},{RR_GRID_RANDOM,4,0,1,2,3},
                                 {RR_GRID_LAST,4,0,4,1,2},{RR_GRID_LAST,6,0,6,1,2}};
    int s[RR_MAX_CARS];
    for(int i=0;i<4;i++){
        rr_grid(want[i][0],want[i][1],(uint32_t)want[i][2],0,s);
        assert(s[0]==want[i][3] && s[1]==want[i][4] && s[2]==want[i][5]);
    }
    rr_grid(RR_GRID_RANDOM,4,2,0,s);assert(s[3]==4);
    rr_grid(RR_GRID_RANDOM,4,2,1,s);assert(s[0]==1 && s[1]==2 && s[2]==3 && s[3]==4);
    unsigned seen=0;for(uint32_t d=0;d<4;d++){rr_grid(RR_GRID_RANDOM,4,d,0,s);seen|=1u<<s[0];}
    assert(seen==0x1e);
    assert(rr_grid_order(N2_RACE_DRAG)==RR_GRID_RANDOM && rr_grid_order(N2_RACE_URL)==RR_GRID_LAST);
    assert(rr_grid_order_career(3)==RR_GRID_FIRST && rr_grid_order_career(2)==RR_GRID_LAST &&
           rr_grid_order_career(0)==RR_GRID_RANDOM);
}
static void check_finish_places(void) {
    RrRound r;int finished[RR_MAX_CARS]={0},failed[RR_MAX_CARS]={0};
    float progress[RR_MAX_CARS]={0};int places[RR_MAX_CARS]={0};
    assert(!rr_round_finish_place(NULL,0));
    assert(rr_round_init(&r,5));
    assert(!rr_round_finish_place(&r,-1) && !rr_round_finish_place(&r,5));
    assert(!rr_round_finish_place(&r,0));
    /* The tick before GO never enters the collector. P1 wins equal clocks by slot. */
    const int crossings[][2]={{1,1},{5,6},{6,5}};
    for(int test=0;test<3;test++) {
        assert(rr_round_init(&r,2));
        int a=crossings[test][0],b=crossings[test][1];
        for(int tick=1;tick<=a || tick<=b;tick++) {
            finished[0]=tick>=a;finished[1]=tick>=b;
            int both=finished[0] && finished[1];
            assert(rr_round_step_grace(&r,finished,failed,progress,1.0/60,0)==both);
            assert(rr_round_finish_place(&r,0)==(finished[0] ? 1+(a>b) : 0));
            assert(rr_round_finish_place(&r,1)==(finished[1] ? 1+(b>=a) : 0));
            assert(rr_round_places(&r,places)==both);
        }
        assert(places[0]==1+(a>b) && places[1]==1+(b>=a));
        assert(fabs(r.finish_time[0]-a/60.0)<1e-10 && fabs(r.finish_time[1]-b/60.0)<1e-10);
    }
    /* A prior finisher, tied AI, failure, and trailing car in one field. */
    assert(rr_round_init(&r,6));
    finished[0]=finished[1]=0;finished[2]=1;failed[4]=1;
    assert(!rr_round_step_grace(&r,finished,failed,progress,1.0/60,0));
    finished[0]=finished[1]=finished[3]=1;
    assert(!rr_round_step_grace(&r,finished,failed,progress,1.0/60,0));
    assert(rr_round_finish_place(&r,2)==1 && rr_round_finish_place(&r,0)==2);
    assert(rr_round_finish_place(&r,1)==3 && rr_round_finish_place(&r,3)==4);
    assert(!rr_round_finish_place(&r,4) && !rr_round_finish_place(&r,5));
    assert(!rr_round_places(&r,places));
    finished[5]=1;
    assert(rr_round_step_grace(&r,finished,failed,progress,1.0/60,0));
    assert(rr_round_finish_place(&r,5)==5 && rr_round_places(&r,places));
    for(int k=0;k<6;k++) assert(places[k]==rr_round_finish_place(&r,k));
    /* A recorded zero time is valid; an unfinished zero time is not a finish. */
    assert(rr_round_init(&r,3));r.done[1]=1;r.finish_time[1]=0;
    assert(rr_round_finish_place(&r,1)==1 && !rr_round_finish_place(&r,0));
    r.done[0]=1;assert(rr_round_finish_place(&r,0)==1 && rr_round_finish_place(&r,1)==2);
    r.count=0;assert(!rr_round_finish_place(&r,0));
    r.count=RR_MAX_CARS+1;assert(!rr_round_finish_place(&r,0));
}
int main(void) {
    check_grid();check_finish_places();
    RrKnockout ko;assert(rr_knockout_init(&ko,4));float progress[RR_MAX_CARS]={10,8,6,4};
    assert(rr_knockout_lap(&ko,1,progress)==3 && ko.place[3]==4 && ko.remaining==3);
    assert(rr_knockout_lap(&ko,1,progress)==-1 && ko.remaining==3);
    progress[2]=9;assert(rr_knockout_lap(&ko,2,progress)==1 && ko.place[1]==3);
    progress[0]=9;assert(rr_knockout_lap(&ko,3,progress)==2 && rr_knockout_winner(&ko)==0);
    assert(ko.place[0]==1 && ko.place[2]==2);assert(rr_knockout_lap(&ko,4,progress)==-1);
    int events[3]={11,22,33},selected[RR_MAX_URL_RACES];
    assert(rr_url_select_events(events,3,22,3,selected)==3 && selected[0]==22 && selected[1]==33 && selected[2]==11);
    RrUrl url;assert(rr_url_init(&url,3,events,3,NULL));assert(rr_url_next_event(&url)==11);
    int a[RR_MAX_CARS]={2,1,3},bad[RR_MAX_CARS]={1,1,2},b[RR_MAX_CARS]={1,2,0};
    assert(!rr_url_record(&url,22,a) && url.completed==0);
    assert(!rr_url_record(&url,11,bad) && url.completed==0);
    assert(rr_url_record(&url,11,a));uint32_t initial=url.points[0];assert(rr_url_place(&url,0)==2);
    assert(!rr_url_record(&url,11,a) && url.completed==1);
    assert(rr_url_record(&url,22,b));assert(url.points[0]>initial && rr_url_next_event(&url)==33);
    assert(rr_url_undo_last(&url) && url.completed==1 && url.points[0]==initial);
    assert(rr_url_record(&url,22,b));assert(rr_url_record(&url,33,b));assert(rr_url_winner(&url)==0);
    assert(!rr_url_record(&url,33,b) && rr_url_next_event(&url)==0);
    assert(rr_url_undo_last(&url) && rr_url_winner(&url)==-1);
    assert(rr_url_undo_last(&url) && rr_url_undo_last(&url));assert(!rr_url_undo_last(&url));
    for(int k=0;k<3;k++)assert(url.points[k]==0 && url.wins[k]==0 && url.finishes[k]==0);
    /* The executable favors the player when tied for the highest total. */
    assert(rr_url_init(&url,3,events,1,NULL));
    assert(rr_url_record(&url,11,a));
    url.points[0]=url.points[1];assert(rr_url_winner(&url)==0);
    url.points[0]=0;url.points[2]=url.points[1];assert(rr_url_winner(&url)==-1);
    int order_a[3]={1,2,0},order_b[3]={2,1,0},invalid_order[3]={1,1,0};
    assert(rr_url_winner_ordered(&url,order_a)==1);
    assert(rr_url_winner_ordered(&url,order_b)==2);
    assert(rr_url_winner_ordered(&url,invalid_order)==-1);
    url.points[0]=url.points[1];assert(rr_url_winner_ordered(&url,order_a)==0);
    url.points[0]=0;
    url.points[1]=url.points[2]=0;assert(rr_url_winner(&url)==-1);
    assert(rr_url_winner_ordered(&url,order_a)==-1);
    {   /* rows: by total, a tied player last, tied opponents in order; the winner still prefers the player */
        RrUrl rows={.count=4,.races=1,.completed=1,.points={8,8,3,8},.finishes={1,1,1,1}};
        assert(rr_url_row(&rows,1)==1 && rr_url_row(&rows,3)==2 && rr_url_row(&rows,0)==3 && rr_url_row(&rows,2)==4);
        assert(rr_url_winner(&rows)==0 && !rr_url_row(&rows,4));
    }
    /* Career wins require a resolved series winner and all player finishes. */
    CrResult result={0};career_url_result(&result,&url);
    assert(result.place==1 && result.failed);
    url.points[0]=url.points[1]=8;career_url_result(&result,&url);
    assert(!result.failed && result.winner_metric==8 && result.runner_up_metric==8);
    url.finishes[0]=0;career_url_result(&result,&url);assert(result.failed);
    url.finishes[0]=1;url.points[1]=10;career_url_result(&result,&url);
    assert(result.place==2 && result.failed);
    url.completed=0;career_url_result(&result,&url);assert(result.failed);
    RrRound round;int finished[RR_MAX_CARS]={1,0,0},failed[RR_MAX_CARS]={0};
    float progress2[RR_MAX_CARS]={100,50,40};int places[RR_MAX_CARS]={0};
    assert(rr_round_init(&round,3));assert(!rr_round_step(&round,finished,failed,progress2,.1));
    assert(!rr_round_places(&round,places));finished[1]=1;
    assert(!rr_round_step(&round,finished,failed,progress2,.1));finished[2]=1;
    assert(rr_round_step(&round,finished,failed,progress2,.1));assert(rr_round_places(&round,places));
    assert(places[0]==1 && places[1]==2 && places[2]==3);
    assert(rr_round_init(&round,3));finished[1]=finished[2]=0;
    assert(!rr_round_step(&round,finished,failed,progress2,.1));
    assert(rr_round_step(&round,finished,failed,progress2,RR_URL_FINISH_GRACE_SECONDS));
    assert(rr_round_places(&round,places) && places[0]==1 && places[1]==0 && places[2]==0);
    assert(rr_round_step(&round,finished,failed,progress2,NAN)==-1);
    assert(rr_round_init(&round,3));
    assert(!rr_round_step_grace(&round,finished,failed,progress2,31,0));
    assert(!round.done[1] && !round.done[2]);
    finished[1]=1;assert(!rr_round_step_grace(&round,finished,failed,progress2,1,0));
    finished[2]=1;assert(rr_round_step_grace(&round,finished,failed,progress2,1,0));
    assert(rr_round_places(&round,places) && places[0]==1 && places[1]==2 && places[2]==3);
    assert(rr_round_init(&round,3));finished[1]=finished[2]=0;
    progress2[0]=100;progress2[1]=50;progress2[2]=0;
    assert(!rr_round_step_grace(&round,finished,failed,progress2,60,0));
    assert(rr_round_project(&round,100) && round.ready);
    assert(round.finish_time[0]==60 && round.finish_time[1]==120 && round.finish_time[2]==6000);
    assert(rr_round_places(&round,places) && places[0]==1 && places[1]==2 && places[2]==3);
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) {
        char names[RR_RACER_NAME_COUNT][32],selected[RR_MAX_CARS][32];
        assert(rr_racer_names_load(root,names));
        assert(!strcmp(names[0],"Phil") && !strcmp(names[2],"Kristian"));
        rr_racer_names_select(names,123,RR_MAX_CARS,selected);
        for(int i=0;i<RR_MAX_CARS;i++)for(int j=0;j<i;j++)assert(strcmp(selected[i],selected[j]));
    }
    puts("race_series_rules_test: PASS (KO elimination/ties/URL progression/DNF/undo/no duplicate awards)");
    return 0;
}
