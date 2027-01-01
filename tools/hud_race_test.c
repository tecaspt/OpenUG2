#include "hud_asset.h"
#include "hud_race.h"
#include "race_clock.h"
#include "race.h"
#include "drift_panel.h"
#include <assert.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void timing(void) {
    HudTrackTime p={.lap_time=100};double t=-1;
    for(int i=0;i<256;i++){p.rate[i]=.01f;p.elapsed[i]=100.0f*i/256;}
    assert(hud_race_track_time(&p,1.501,&t)&&fabs(t-150.1)<1e-4);
    assert(hud_race_track_time(&p,-1,&t)&&t==0);
    p.rate[128]=0;assert(!hud_race_track_time(&p,.5,&t));
    assert(!hud_race_track_time(&p,NAN,&t));
    assert(!hud_race_leaderboard_names(0));
    assert(!hud_race_leaderboard_names(9.999));
    assert(hud_race_leaderboard_names(10));
    assert(hud_race_leaderboard_names(11.999));
    assert(!hud_race_leaderboard_names(12));
    assert(hud_race_leaderboard_names(22));
    assert(!hud_race_leaderboard_names(NAN));
    HudState downhill={.leaderboard_drift=1,.leaderboard_downhill=1,
        .leaderboard_name={"Player","Rival"},.leaderboard_sort_value={630,950}};
    char drift[64];
    hud_race_leaderboard_text(NULL,&downhill,0,drift);assert(!strcmp(drift,"630"));
    hud_race_leaderboard_text(NULL,&downhill,1,drift);assert(!strcmp(drift,"950"));
    downhill.elapsed_seconds=10;
    hud_race_leaderboard_text(NULL,&downhill,1,drift);assert(!strcmp(drift,"Rival"));
    hud_race_drift_gap(&downhill,0,drift);assert(!strcmp(drift,"-320"));
    hud_race_drift_gap(&downhill,1,drift);assert(!strcmp(drift,"+320"));
    assert(hud_race_leaderboard_script(1)==0x213d4fb7u);
    assert(hud_race_leaderboard_script(0)==0x001744b3u);
    HudRaceClock c={0};
    for(int i=0;i<180;i++)hud_race_clock_step(&c,4083,0,1./60);
    assert(c.elapsed==0);
    for(int i=0;i<600;i++)hud_race_clock_step(&c,4083,1,1./60);
    assert(fabs(c.elapsed-10)<1e-9);
    double saved=c.elapsed;
    for(int i=0;i<60;i++)hud_race_clock_step(&c,4083,2,1./60);
    assert(c.elapsed==saved);
    hud_race_clock_step(&c,4083,0,1./60);assert(c.elapsed==0);
    hud_race_clock_step(&c,4083,1,.25);assert(c.elapsed==.25);
    hud_race_clock_step(&c,4084,1,.125);assert(c.elapsed==.125);
    hud_race_clock_step(&c,4084,1,NAN);assert(c.elapsed==.125);
    hud_race_clock_lap(&c,0);assert(c.lap==1 && !c.lap_start);
    hud_race_clock_step(&c,4084,1,.25);hud_race_clock_lap(&c,1);assert(!c.lap_start);
    hud_race_clock_step(&c,4084,1,.25);hud_race_clock_lap(&c,2);assert(c.lap_start==.625);
    hud_race_clock_step(&c,4084,1,.125);hud_race_clock_lap(&c,2);assert(c.elapsed-c.lap_start==.125);
    hud_race_clock_step(&c,4084,2,.25);hud_race_clock_lap(&c,3);assert(c.lap==2 && c.elapsed==.75);
    hud_race_clock_step(&c,4084,0,.25);assert(!c.lap && !c.lap_start && !c.elapsed);
    hud_race_clock_step(&c,-1,3,.1);assert(!c.active && c.elapsed==0);
    char out[64];assert(hud_race_time(123.45,out)&&!strcmp(out,"02:03.45"));
    assert(hud_race_time(0,out)&&!strcmp(out,"00:00.00"));
    assert(!hud_race_time(NAN,out)&&!out[0]);assert(!hud_race_time(-1,out));
    assert(!hud_race_time(1e30,out));
}
static void drift_slot_order(void) {
    HudState s={.leaderboard_count=3,.leaderboard_drift=1,
        .leaderboard_sort_value={100,100,100},.leaderboard_place={1,1,1},
        .leaderboard_slot={3,1,2}};
    int order[6];
    hud_race_leaderboard_order(&s,order);assert(order[0]==1&&order[1]==2&&order[2]==0);
    s.leaderboard_slot[0]=2;s.leaderboard_slot[1]=3;s.leaderboard_slot[2]=1;
    hud_race_leaderboard_order(&s,order);assert(order[0]==2&&order[1]==0&&order[2]==1);
    s.leaderboard_count=2;s.leaderboard_slot[0]=2;s.leaderboard_slot[1]=1;
    hud_race_leaderboard_order(&s,order);assert(order[0]==1&&order[1]==0);
    s.leaderboard_slot[1]=0;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==1);
    s.leaderboard_count=3;
    s.leaderboard_slot[0]=0;s.leaderboard_slot[1]=0;s.leaderboard_slot[2]=0;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==1&&order[2]==2);
    s.leaderboard_slot[0]=3;s.leaderboard_slot[1]=1;s.leaderboard_slot[2]=2;
    s.leaderboard_drift=0;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==1&&order[2]==2);
    s.leaderboard_drift=1;s.network_outrun=1;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==1&&order[2]==2);
    s.network_outrun=0;s.leaderboard_sort_value[0]=101;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==1&&order[2]==2);
    s.leaderboard_sort_value[0]=100;s.leaderboard_place[0]=2;
    hud_race_leaderboard_order(&s,order);assert(order[0]==1&&order[1]==2&&order[2]==0);
    s.leaderboard_place[0]=1;s.leaderboard_out[1]=1;
    hud_race_leaderboard_order(&s,order);assert(order[0]==2&&order[1]==0&&order[2]==1);
}
static void gaps(void) {
    HudRaceGaps g={0};
    HudState s={.leaderboard_count=3,.leaderboard_event=4011,.race_phase=HUD_RACE_RUNNING,
        .leaderboard_progress={.206f,.412f,0},
        .leaderboard_name={"No Profile","Rival A","Rival B"}};
    char out[64];double seconds;
    hud_race_gaps_step(&g,&s);
    hud_race_leaderboard_text(&g,&s,1,out);assert(!strcmp(out,"+0.00"));
    s.elapsed_seconds=4;
    s.leaderboard_progress[0]=.606f;s.leaderboard_progress[1]=.812f;s.leaderboard_progress[2]=.4f;
    hud_race_gaps_step(&g,&s);
    assert(hud_race_gap(&g,1,&seconds)&&fabs(seconds+2.06)<1e-5);
    assert(hud_race_gap(&g,2,&seconds)&&fabs(seconds-2.06)<1e-5);
    hud_race_leaderboard_text(&g,&s,1,out);assert(!strcmp(out,"-2.06"));
    hud_race_leaderboard_text(&g,&s,0,out);assert(!strcmp(out,"No Profile"));
    s.leaderboard_name[0]="Test Profile";
    hud_race_leaderboard_text(&g,&s,0,out);assert(!strcmp(out,"Test Profile"));
    s.leaderboard_drift=1;s.elapsed_seconds=0;
    hud_race_leaderboard_text(&g,&s,1,out);assert(!strcmp(out,"Rival A"));
    s.leaderboard_sort_value[0]=10;s.leaderboard_sort_value[1]=30;s.leaderboard_sort_value[2]=20;
    int order[6];hud_race_leaderboard_order(&s,order);assert(order[0]==1&&order[1]==2&&order[2]==0);
    s.leaderboard_place[0]=s.leaderboard_place[1]=1;
    hud_race_leaderboard_order(&s,order);assert(order[0]==1&&order[1]==0&&order[2]==2);
    s.leaderboard_place[1]=0;
    s.leaderboard_drift=0;s.leaderboard_place[0]=1;s.leaderboard_out[1]=1;s.leaderboard_place[1]=3;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==2&&order[2]==1);
    s.leaderboard_out[2]=1;s.leaderboard_place[2]=2;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==2&&order[2]==1);
    s.network_outrun=1;s.leaderboard_progress[0]=0;s.leaderboard_progress[1]=-1;s.leaderboard_progress[2]=-2;
    hud_race_leaderboard_order(&s,order);assert(order[0]==0&&order[1]==1&&order[2]==2);
    s.network_outrun=0;
    s.leaderboard_finished[1]=1;s.leaderboard_finished_text="Finished";
    hud_race_leaderboard_text(&g,&s,1,out);assert(!strcmp(out,"Finished"));
    s.elapsed_seconds=10;
    hud_race_leaderboard_text(&g,&s,1,out);assert(!strcmp(out,"Rival A"));
    assert(hud_race_gap_format(-1.77,out)&&!strcmp(out,"-1.77"));
    assert(hud_race_gap_format(0,out)&&!strcmp(out,"+0.00"));
    assert(hud_race_gap_format(62.349,out)&&!strcmp(out,"+1:02.34"));
    assert(hud_race_gap_format(3602.349,out)&&!strcmp(out,"+1h:00:02"));
    assert(!hud_race_gap_format(NAN,out)&&!out[0]);
    assert(!hud_race_gap_format(360000,out));
    /* Restart, missing samples, same-event countdown reset and event change. */
    s.elapsed_seconds=0;memset(s.leaderboard_progress,0,sizeof s.leaderboard_progress);
    hud_race_gaps_step(&g,&s);assert(g.count==1&&g.live.time==0);
    assert(hud_race_gap(&g,1,&seconds)&&seconds==0);
    s.elapsed_seconds=1;s.leaderboard_progress[0]=2;s.leaderboard_progress[1]=4;
    hud_race_gaps_step(&g,&s);
    assert(hud_race_gap(&g,1,&seconds)&&fabs(seconds+.5)<1e-9); /* skipped gates */
    s.elapsed_seconds=1.05;s.leaderboard_progress[0]=2.1f;s.leaderboard_progress[1]=4.2f;
    hud_race_gaps_step(&g,&s);assert(g.count==2); /* live sample between stored samples */
    assert(hud_race_gap(&g,1,&seconds)&&fabs(seconds+.525)<1e-6);
    s.race_phase=HUD_RACE_COUNTDOWN;hud_race_gaps_step(&g,&s);assert(g.count==1);
    s.leaderboard_event++;hud_race_gaps_step(&g,&s);assert(g.count==1);
    s.elapsed_seconds=NAN;hud_race_gaps_step(&g,&s);assert(isfinite(g.live.time));
    /* More than 512 course gates; circular history and a continuously changing gap. */
    memset(&g,0,sizeof g);s.elapsed_seconds=0;s.race_phase=HUD_RACE_RUNNING;
    s.leaderboard_progress[0]=0;s.leaderboard_progress[1]=0;
    hud_race_gaps_step(&g,&s);
    for(int i=1;i<3000;i++) {
        s.elapsed_seconds=i*.125;
        s.leaderboard_progress[0]=(float)i;s.leaderboard_progress[1]=(float)(i*2);
        hud_race_gaps_step(&g,&s);
    }
    assert(g.count==HUD_GAP_SAMPLES&&g.begin>0);
    assert(hud_race_gap(&g,1,&seconds)&&fabs(seconds+187.4375)<1e-9);
    s.leaderboard_progress[0]=NAN;hud_race_gaps_step(&g,&s);
    assert(isfinite(g.live.progress[0]));
}
static void fields(void) {
    assert(!strcmp(hud_race_package(N2_RACE_CIRCUIT),"HUD_SingleRace.fng"));
    assert(!strcmp(hud_race_package(N2_RACE_SPRINT),"HUD_SingleRace.fng"));
    assert(!strcmp(hud_race_package(N2_RACE_STREETX),"HUD_Short_Track.fng"));
    assert(!strcmp(hud_race_package(N2_RACE_DRAG),"HUD_Drag.fng"));
    assert(!strcmp(hud_race_package(N2_RACE_DRIFT),"HUD_Drift.fng"));
    HudState s={0};char out[64];assert(!hud_race_text(&s,HR_POSITION,out));
    s.racing=1;s.position=2;s.cars=4;
    assert(hud_race_text(&s,HR_POSITION,out)&&!strcmp(out,"2"));
    assert(hud_race_text(&s,HR_ORDINAL,out)&&!strcmp(out,"nd"));
    s.hide_position=1;assert(!hud_race_text(&s,HR_POSITION,out)&&!hud_race_text(&s,HR_CARS,out));s.hide_position=0;
    s.position=11;s.cars=12;assert(hud_race_text(&s,HR_ORDINAL,out)&&!strcmp(out,"th"));
    s.position=13;s.cars=12;assert(!hud_race_text(&s,HR_POSITION,out));
    s.circuit=1;s.lap=2;s.laps=3;assert(hud_race_text(&s,HR_LAP,out)&&!strcmp(out,"2"));
    s.hide_laps=1;assert(!hud_race_text(&s,HR_LAP,out)&&!hud_race_text(&s,HR_LAPS,out)&&hud_race_text(&s,HR_POSITION,out)==0);s.hide_laps=0;
    s.lap=4;assert(hud_race_text(&s,HR_LAP,out)&&!strcmp(out,"3"));
    s.circuit=0;s.sprint_progress=.426f;
    assert(hud_race_text(&s,HR_LAP_LABEL,out)&&!strcmp(out,"Complete"));
    assert(hud_race_text(&s,HR_LAP,out)&&!strcmp(out,"42%"));
    assert(!hud_race_text(&s,HR_LAPS,out));
    s.sprint_progress=NAN;assert(!hud_race_text(&s,HR_LAP,out));
    s.race_kind=N2_RACE_DRIFT;s.drift_chain=123;s.drift_score=456;
    assert(hud_race_text(&s,HR_DRIFT_CHAIN,out)&&!strcmp(out,"123"));
    assert(hud_race_text(&s,HR_DRIFT_TOTAL,out)&&!strcmp(out,"456"));
    s.race_kind=N2_RACE_CIRCUIT;assert(!hud_race_text(&s,HR_DRIFT_CHAIN,out));
    float phase=-1;s.race_phase=HUD_RACE_COUNTDOWN;s.countdown_seconds=2.7;
    assert(hud_race_text(&s,HR_COUNT,out)&&!strcmp(out,"3")&&!hud_race_text(&s,HR_BANNER,out));
    assert(hud_race_count(&s,&phase)==3&&phase<1e-4f);
    s.countdown_seconds=1.35;assert(hud_race_count(&s,&phase)==2&&fabsf(phase-.5f)<1e-4f);
    s.countdown_seconds=1.8;assert(hud_race_count(&s,&phase)==2&&phase<1e-4f);
    s.countdown_seconds=.09;assert(hud_race_count(&s,&phase)==1&&fabsf(phase-.9f)<1e-4f);
    s.countdown_seconds=3;assert(!hud_race_text(&s,HR_COUNT,out));   /* the count has not begun */
    s.race_phase=HUD_RACE_RUNNING;s.have_race_time=1;s.elapsed_seconds=.45;
    assert(hud_race_text(&s,HR_COUNT,out)&&!strcmp(out,"GO!")&&hud_race_count(&s,&phase)==4&&fabsf(phase-.5f)<1e-4f);
    s.intro_scene=1;assert(!hud_race_text(&s,HR_COUNT,out));s.intro_scene=0;   /* the flag girl counts */
    s.elapsed_seconds=1;assert(!hud_race_text(&s,HR_COUNT,out));
    s.notice="OUTRUN WON";assert(hud_race_text(&s,HR_BANNER,out)&&!strcmp(out,"OUTRUN WON")); /* outrun banner */
    s.notice="";assert(!hud_race_text(&s,HR_BANNER,out));s.notice=NULL;
    s.race_phase=HUD_RACE_FINISHED;s.position=1;s.cars=4;
    s.elapsed_seconds=65.72;
    assert(hud_race_text(&s,HR_BANNER,out)&&!strcmp(out,"Winner!\nYour time: 1:05.72"));
    s.position=4;assert(hud_race_text(&s,HR_BANNER,out)&&!strcmp(out,"FINISHED\nYour time: 1:05.72"));
    s.position=s.cars=1;assert(hud_race_text(&s,HR_BANNER,out)&&!strcmp(out,"Your time: 1:05.72"));
    s.cars=4;
    assert(race_split_text(7.13,out)&&!strcmp(out,"+7.13"));
    assert(race_split_text(11.12,out)&&!strcmp(out,"+11.1"));
    assert(race_split_text(-23.21,out)&&!strcmp(out,"-23.2"));
    assert(race_split_text(62.5,out)&&!strcmp(out,"+1:02.50"));
    s.race_phase=HUD_RACE_FAILED;s.engine_failed=1;
    assert(hud_race_text(&s,HR_BANNER,out)&&!strcmp(out,"ENGINE BLOWN"));
    s.have_race_time=0;assert(!hud_race_text(&s,HR_TIME,out));
    /* M9: drag shift grade (host-resolved caption) and drift multiplier */
    HudState g={0};g.racing=1;g.race_kind=N2_RACE_DRAG;g.shift_quality_key=0x0598b065u;g.shift_quality_text="Perfect Shift!";
    assert(!hud_race_text(&g,HR_SHIFT_GRADE,out));                       /* no feedback time left */
    g.shift_quality_seconds=.5f;assert(hud_race_text(&g,HR_SHIFT_GRADE,out)&&!strcmp(out,"Perfect Shift!"));
    g.shift_quality_key=0;assert(!hud_race_text(&g,HR_SHIFT_GRADE,out));  /* key hidden */
    g.shift_quality_key=1;g.shift_quality_text=NULL;assert(!hud_race_text(&g,HR_SHIFT_GRADE,out));
    g.shift_quality_text="Good Shift!";g.shift_quality_seconds=NAN;assert(!hud_race_text(&g,HR_SHIFT_GRADE,out));
    g.shift_quality_seconds=1;g.race_kind=N2_RACE_CIRCUIT;assert(!hud_race_text(&g,HR_SHIFT_GRADE,out));
    HudState d={0};d.racing=1;d.race_kind=N2_RACE_DRIFT;d.drift_multiplier=3.7f;
    assert(!hud_race_text(&d,HR_DRIFT_MULTIPLIER,out));                  /* no live chain */
    d.drift_chain=10;assert(hud_race_text(&d,HR_DRIFT_MULTIPLIER,out)&&!strcmp(out,"X3"));
    d.drift_multiplier=0;assert(hud_race_text(&d,HR_DRIFT_MULTIPLIER,out)&&!strcmp(out,"X1"));
    d.drift_multiplier=99;assert(hud_race_text(&d,HR_DRIFT_MULTIPLIER,out)&&!strcmp(out,"X5"));
    d.drift_multiplier=NAN;assert(!hud_race_text(&d,HR_DRIFT_MULTIPLIER,out));
    d.drift_multiplier=2;d.race_kind=N2_RACE_DRAG;assert(!hud_race_text(&d,HR_DRIFT_MULTIPLIER,out));
    assert(hud_race_field_key(N2_RACE_DRAG,HR_SHIFT_GRADE)==0x66842662u);
    assert(hud_race_field_key(N2_RACE_DRIFT,HR_DRIFT_MULTIPLIER)==0xe5d37182u);
    const int panel_fields[]={HR_DRIFT_CHAIN,HR_DRIFT_TITLE,HR_DRIFT_BEST,HR_DRIFT_BEST_LABEL,HR_DRIFT_NEXT,HR_DRIFT_GAIN,HR_DRIFT_COMMENT};
    const uint32_t panel_keys[]={0x39972fa3u,0x39dc75dbu,0x6fd8b266u,0x06e9a0feu,0x6a4beef0u,0x9a2d54c6u,0xd555b3abu};
    for(size_t i=0;i<sizeof panel_fields/sizeof panel_fields[0];i++)assert(hud_drift_field_key(panel_fields[i])==panel_keys[i]);
    assert(!hud_drift_field_key(HR_DRIFT_TOTAL) && hud_race_field_key(N2_RACE_DRIFT,HR_DRIFT_CHAIN)==0x6a4beef0u);
    d=(HudState){0};d.racing=1;d.race_kind=N2_RACE_DRIFT;d.drift_panel=1;d.drift_multiplier=1;d.drift_next=200;
    assert(hud_race_text(&d,HR_DRIFT_TOTAL,out)&&!strcmp(out,"0"));
    assert(hud_race_text(&d,HR_DRIFT_BEST,out)&&!strcmp(out,"0"));
    d.have_race_time=1;d.race_phase=HUD_RACE_COUNTDOWN;
    assert(hud_race_text(&d,HR_TIME_LABEL,out)&&!strcmp(out,"Time:"));
    assert(hud_race_text(&d,HR_TIME,out)&&!strcmp(out,"--:--.--"));
    d.race_phase=HUD_RACE_RUNNING;d.elapsed_seconds=180;d.lap_seconds=3.109;
    assert(hud_race_text(&d,HR_TIME,out)&&!strcmp(out,"3.10"));
    d.lap_seconds=127.1;assert(hud_race_text(&d,HR_TIME,out)&&!strcmp(out,"2:07.10"));
    d.sprint_progress=.559f;
    assert(hud_race_text(&d,HR_LAP_LABEL,out)&&!strcmp(out,"Completed"));
    assert(!hud_race_text(&d,HR_LAP,out)&&hud_race_text(&d,HR_LAPS,out)&&!strcmp(out," 55%"));
    d.hide_laps=1;assert(!hud_race_text(&d,HR_LAPS,out)&&!hud_race_text(&d,HR_LAP_LABEL,out));
    d.hide_laps=0;d.circuit=1;d.lap=2;d.laps=3;
    assert(hud_race_text(&d,HR_LAP,out)&&!strcmp(out,"2"));
    assert(hud_race_text(&d,HR_LAPS,out)&&!strcmp(out,"/3"));
    d.drift_panel=0;assert(!hud_race_text(&d,HR_TIME,out)&&!hud_race_text(&d,HR_TIME_LABEL,out));
    d.drift_panel=1;
    assert(hud_race_text(&d,HR_DRIFT_BEST_LABEL,out)&&!strcmp(out,"Best:"));
    assert(hud_race_text(&d,HR_DRIFT_MULTIPLIER,out)&&!strcmp(out,"X1"));
    assert(hud_race_text(&d,HR_DRIFT_NEXT,out)&&!strcmp(out,"200"));
    assert(hud_race_text(&d,HR_DRIFT_GAIN,out)&&!strcmp(out,"Gain 2X with:"));
    assert(!hud_race_text(&d,HR_DRIFT_TITLE,out)&&!hud_race_text(&d,HR_DRIFT_CHAIN,out));
    d.drift_chain=12345.9f;d.drift_score=1234567.9f;d.drift_best=9876.9f;d.drift_multiplier=2;d.drift_next=800;
    assert(hud_race_text(&d,HR_DRIFT_TITLE,out)&&!strcmp(out,"DRIFT"));
    assert(hud_race_text(&d,HR_DRIFT_CHAIN,out)&&!strcmp(out,"12,345"));
    assert(hud_race_text(&d,HR_DRIFT_TOTAL,out)&&!strcmp(out,"1,234,567"));
    assert(hud_race_text(&d,HR_DRIFT_BEST,out)&&!strcmp(out,"9,876"));
    assert(hud_race_text(&d,HR_DRIFT_GAIN,out)&&!strcmp(out,"Gain 3X with:"));
    d.drift_multiplier=3;d.drift_next=2400;
    assert(hud_race_text(&d,HR_DRIFT_NEXT,out)&&!strcmp(out,"2,400"));
    d.leaderboard_drift=1;d.leaderboard_name[1]="Other";d.leaderboard_sort_value[1]=9876.5f;
    hud_race_leaderboard_text(NULL,&d,1,out);assert(!strcmp(out,"9,876"));
    d.elapsed_seconds=10.5;
    hud_race_leaderboard_text(NULL,&d,1,out);assert(!strcmp(out,"Other"));
    d.drift_multiplier=5;assert(hud_race_text(&d,HR_DRIFT_GAIN,out)&&!strcmp(out,"MAX"));
    assert(hud_race_text(&d,HR_DRIFT_NEXT,out)&&!strcmp(out,"----"));
    d.drift_multiplier=NAN;assert(!hud_race_text(&d,HR_DRIFT_MULTIPLIER,out)&&!hud_race_text(&d,HR_DRIFT_GAIN,out));
    d.drift_chain=NAN;d.drift_score=-1;d.drift_best=INFINITY;
    assert(!hud_race_text(&d,HR_DRIFT_CHAIN,out)&&!hud_race_text(&d,HR_DRIFT_TOTAL,out)&&!hud_race_text(&d,HR_DRIFT_BEST,out));
    d.drift_score=2e9f;assert(hud_race_text(&d,HR_DRIFT_TOTAL,out)&&!strcmp(out,"1,000,000,000"));
    d.drift_multiplier=1;d.hide_score=1;
    for(size_t i=0;i<sizeof panel_fields/sizeof panel_fields[0];i++)assert(!hud_race_text(&d,panel_fields[i],out));
    assert(!hud_race_text(&d,HR_DRIFT_MULTIPLIER,out)&&!hud_race_text(&d,HR_DRIFT_TOTAL,out));
    d.hide_score=0;d.race_kind=N2_RACE_DRAG;assert(!hud_race_text(&d,HR_DRIFT_BEST,out));
    assert(!hud_race_field_key(N2_RACE_DRIFT,HR_FIELD_COUNT));
}
static void put32(unsigned char*p,unsigned x){for(int i=0;i<4;i++)p[i]=(unsigned char)(x>>(8*i));}
static void packages(void){
 /* Entirely synthetic, empty named package: no retail bytes in fixtures. */
 unsigned char raw[128]={0};memcpy(raw,"FEn\xe7",4);memcpy(raw+8,"PkHd",4);
 const char name[]="SYNTH.fng";unsigned body=24+sizeof name,total=16+body;
 put32(raw+4,total-8);put32(raw+12,body);put32(raw+32,sizeof name);memcpy(raw+40,name,sizeof name);
 unsigned char chunk[512]={0};put32(chunk,0x30203);put32(chunk+4,total);memcpy(chunk+8,raw,total);
 HaPackage p={0};assert(hud_race_package_read(chunk,total+8,name,&p));ha_free(&p);
 assert(!hud_race_package_read(chunk,total+8,"OTHER.fng",&p));
 memcpy(chunk+total+8,chunk,total+8);assert(!hud_race_package_read(chunk,(total+8)*2,name,&p));
 /* Encode literals using the existing JDLZ format's two flag streams. */
 unsigned char encoded[256]={0};memcpy(encoded,"JDLZ",4);encoded[4]=2;encoded[5]=16;put32(encoded+8,total);
 unsigned at=16;for(unsigned i=0;i<total;i++){if(i%8==0)encoded[at++]=0;if(i==0)encoded[at++]=0;encoded[at++]=raw[i];}
 put32(encoded+12,at);memset(chunk,0,sizeof chunk);put32(chunk,0x30210);put32(chunk+4,at+4);memcpy(chunk+12,encoded,at);
 assert(hud_race_package_read(chunk,at+12,name,&p));ha_free(&p);
 assert(!hud_race_package_read(chunk,at+11,name,&p));
 encoded[8]=255;encoded[9]=255;encoded[10]=255;memcpy(chunk+12,encoded,at);
 assert(!hud_race_package_read(chunk,at+12,name,&p));
}
static void map_inverse(void){
 for(int aspect=0;aspect<2;aspect++)for(int h=0;h<16;h++){
  HaMapFrame f={.enabled=1,.width=aspect?1280:960,.height=720,.center={-240,140},.basis={.9,.1,-.1,.9},.size={128,128},.world={-200,30},.window=500,.heading=h*.4};
  double point[2],world[2];assert(hud_race_map_point(&f,-190,45,point));
  double scale=fmin(f.width/640.,f.height/480.);
  assert(ha_map_pick(&f,f.width*.5+point[0]*scale,f.height*.5+point[1]*scale,1,world));
  assert(fabs(world[0]+190)<1e-8&&fabs(world[1]-45)<1e-8);
 }
 HaMapFrame f={0};double out[2];assert(!hud_race_map_point(&f,0,0,out));f.enabled=1;f.window=NAN;assert(!hud_race_map_point(&f,0,0,out));
}
static void package_rejections(void) {
    HaPackage p={0};unsigned char bytes[32]={0};
    for(size_t n=0;n<sizeof bytes;n++)assert(!hud_race_package_read(bytes,n,"SYNTH.fng",&p));
    unsigned char bad[]={0x10,2,3,0,20,0,0,0,0,0,0,0,'J','D','L','Z',2,0x10,0,0,255,255,255,127,16,0,0,0};
    assert(!hud_race_package_read(bad,sizeof bad,"SYNTH.fng",&p));
    memset(bad,0,sizeof bad);put32(bad,0x30210);put32(bad+4,20);memcpy(bad+12,"HUFF",4);
    assert(!hud_race_package_read(bad,sizeof bad,"SYNTH.fng",&p));
    unsigned char huff[36]={0};put32(huff,0x30210);put32(huff+4,28);memcpy(huff+12,"HUFF",4);
    huff[28]=0x30;huff[29]=0xfb;huff[30]=huff[31]=huff[32]=255;
    assert(!hud_race_package_read(huff,sizeof huff,"SYNTH.fng",&p));
    assert(!p.nodes && !p.resources);
}
/* M9: BoxLaps gate, outrun bar/text, and the rival icon rotation agreeing with
 * hud_minimap_place (an opponent driving straight away from the player points
 * away from the map centre whatever the map heading). */
static void m9(void){
 HudState s={0};assert(!hud_race_box_laps(&s));
 s.racing=1;s.circuit=1;s.laps=3;assert(hud_race_box_laps(&s));
 s.hide_laps=1;assert(!hud_race_box_laps(&s));s.hide_laps=0;
 s.race_kind=N2_RACE_DRAG;assert(!hud_race_box_laps(&s));s.race_kind=N2_RACE_CIRCUIT;
 s.circuit=0;assert(!hud_race_box_laps(&s));s.circuit=1;s.laps=0;assert(!hud_race_box_laps(&s));
 double f=-1;char t[64];HudState o={0};
 assert(hud_race_outrun(&o,&f,t)==0&&f==0&&!t[0]);
 o.have_outrun=1;o.outrun_lead_m=125.4f;o.outrun_goal_m=500;
 assert(hud_race_outrun(&o,&f,t)==1&&fabs(f-.2508)<1e-6&&!strcmp(t,"125"));
 o.outrun_lead_m=-40.6f;assert(hud_race_outrun(&o,&f,t)==1&&fabs(f-.0812)<1e-6&&!strcmp(t,"40"));
 o.outrun_lead_m=900;assert(hud_race_outrun(&o,&f,t)==1&&f==1&&!strcmp(t,"900"));
 o.imperial_units=1;o.outrun_lead_m=-40.6f;
 assert(hud_race_outrun(&o,&f,t)==1&&fabs(f-.0812)<1e-6&&!strcmp(t,"133"));
 o.imperial_units=0;o.outrun_lead_m=0;
 assert(hud_race_outrun(&o,&f,t)==1&&f==0&&!strcmp(t,"0"));
 o.racing=1;o.race_kind=N2_RACE_SPRINT;o.sprint_progress=NAN;
 assert(!hud_race_text(&o,HR_LAP_LABEL,t) && !hud_race_text(&o,HR_LAP,t));
 o.outrun_goal_m=0;assert(hud_race_outrun(&o,&f,t)==-1&&!t[0]);
 o.outrun_goal_m=500;o.outrun_lead_m=NAN;assert(hud_race_outrun(&o,&f,t)==-1);
 o.outrun_lead_m=1e9f;assert(hud_race_outrun(&o,&f,t)==1&&!strcmp(t,"1000000000"));
 assert(hud_race_outrun_bar(1.0/256,256)==0);
 assert(hud_race_outrun_bar(79.0/256,256)==.5);
 assert(hud_race_outrun_bar(157.0/256,256)==1);
 assert(hud_race_icon_angle(NAN,0)==0&&hud_race_icon_angle(0,INFINITY)==0);
 assert(fabs(hud_race_icon_angle(0,M_PI/2))<1e-12);           /* north on a north-up map: up */
 for(int k=0;k<24;k++)for(int j=0;j<12;j++){
  double car=k*.27-3,theta=j*.55-3,map=M_PI*.5-car;
  HaMapFrame fr={.enabled=1,.width=640,.height=480,.basis={1,0,0,1},.size={100,100},.world={10,20},.window=500,.heading=map};
  double at[2];assert(hud_minimap_place(&fr,10+100*cos(theta),20+100*sin(theta),1e9,at)==1);
  double dx=at[0]-320,dy=at[1]-240,a=hud_race_icon_angle(map,theta),d=hypot(dx,dy);
  assert(fabs(dx/d-sin(a))<1e-9&&fabs(dy/d+cos(a))<1e-9);
  assert(a>-M_PI-1e-12&&a<=M_PI+1e-12);
 }
}
/* Run a constant-slip scenario at 60 Hz. Returns banked score; shown_at is the SHOW time. */
typedef struct { double shown_at; int shown_score, banked, crash; } PsRun;
static PsRun ps_run(float speed,float slip,double on,double gap0,double gap1,double total) {
 HudPowerSlide s={0}; PsRun r={-1,0,-1,0}; const float dt=1.0f/60;
 for(int i=0;i<(int)(total*60+0.5);i++) {
  double now=i*(double)dt; int g=now<on&&!(now>=gap0&&now<gap1);
  int ev=hud_powerslide_step(&s,now,dt,1,speed,g?slip:0,4,0);
  if(ev==HUD_PS_EV_SHOW&&r.shown_at<0) r.shown_at=now;
  if(s.state==HUD_PS_SHOW) r.shown_score=(int)s.score;
  if(ev==HUD_PS_EV_BANK) r.banked=s.banked;
 }
 return r;
}
static void powerslide(void) {
 PsRun r=ps_run(25,0.30f,3.0,9,9,6.0);
 assert(fabs(r.shown_at-1.10)<0.03 && r.banked==135);
 r=ps_run(40,0.60f,1.0,9,9,4.0); assert(fabs(r.shown_at-0.40)<0.03 && r.banked==122);
 r=ps_run(30,15*(float)M_PI/180,2.0,9,9,4.0); assert(fabs(r.shown_at-1.05)<0.03 && r.banked==95);
 r=ps_run(20,10*(float)M_PI/180,1.5,9,9,4.0); assert(r.shown_at<0 && r.banked<0);
 r=ps_run(15,0.5f,3.0,9,9,5.0); assert(r.shown_at<0);
 r=ps_run(25,0.3f,3.0,1.5,1.75,6.0); assert(r.shown_at>0 && r.banked==125);
 /* UPDATE text is "+%d" of the live score: first show frame reads 50. */
 HudPowerSlide s={0};
 for(int i=0;i<200;i++) if(hud_powerslide_step(&s,i/60.0,1/60.0f,1,25,0.3f,4,0)==HUD_PS_EV_SHOW){assert((int)s.score==50);break;}
 /* crash: shown -> CRASH, no banking; building -> idle */
 assert(hud_powerslide_step(&s,2.0,1/60.0f,1,25,0.3f,4,9)==HUD_PS_EV_CRASH && s.state==HUD_PS_CRASH);
 assert(hud_powerslide_step(&s,2.02,1/60.0f,0,25,0.3f,4,0)==HUD_PS_EV_NONE && s.state==HUD_PS_IDLE);
 HudPowerSlide b={0};
 for(int i=0;i<20;i++) hud_powerslide_step(&b,i/60.0,1/60.0f,1,40,0.6f,4,0);
 assert(b.state==HUD_PS_BUILD);
 hud_powerslide_step(&b,0.34,1/60.0f,1,40,0.6f,4,6); assert(b.state==HUD_PS_IDLE);
 /* vetoes: wheels<4, not enabled, slip below 5 degrees, speed below 17.88 */
 HudPowerSlide v={0};
 hud_powerslide_step(&v,0,1/60.0f,1,25,0.3f,3,0); assert(v.state==HUD_PS_IDLE);
 hud_powerslide_step(&v,0,1/60.0f,0,25,0.3f,4,0); assert(v.state==HUD_PS_IDLE);
 hud_powerslide_step(&v,0,1/60.0f,1,25,0.08f,4,0); assert(v.state==HUD_PS_IDLE);
 hud_powerslide_step(&v,0,1/60.0f,1,17.5f,0.5f,4,0); assert(v.state==HUD_PS_IDLE);
 assert(hud_powerslide_slip(0.5f,3)==0 && fabsf(hud_powerslide_slip(10,10)-(float)M_PI/4)<1e-5);
}
static void nearmiss(void) {
 HudNearMiss n={0}; HudAccidentChain ch={1}; double t;
 {
  /* A shop scene cut or recovery can move an armed candidate far away. */
  HudNearMiss stale[2]={{.active=1},{.active=1,.invalid=1}};
  HudPowerSlide slide={.state=HUD_PS_SHOW,.score=200};
  double contact=12;
  hud_style_detectors_reset(stale,2,&slide,NULL);
  assert(!stale[0].active && !stale[1].active && !stale[1].invalid);
  assert(!slide.state && !slide.score && contact==12);
  assert(!hud_nearmiss_step(&stale[0],1,2.0f,37,25,15,contact,0));
  hud_style_detectors_reset(stale,2,&slide,&contact);
  assert(contact==-1e9);
 }
 /* 25 m/s player vs oncoming 12 m/s: relative 37 > 35.76 */
 assert(!hud_nearmiss_step(&n,1,1.0f,37,25,10,-9,0));
 assert(!hud_nearmiss_step(&n,1,1.5f,37,25,10.02,-9,0));
 assert(hud_nearmiss_step(&n,1,2.0f,37,25,10.04,-9,0));
 assert(hud_accident_chain_award(&ch)==1);
 assert(!hud_nearmiss_step(&n,1,1.0f,37,25,11,-9,0));
 assert(hud_nearmiss_step(&n,1,2.0f,37,25,11.1,-9,0));
 assert(hud_accident_chain_award(&ch)==2);
 for(int i=0;i<6;i++) hud_accident_chain_award(&ch);
 assert(hud_accident_chain_award(&ch)==5);
 hud_accident_chain_reset(&ch); assert(hud_accident_chain_award(&ch)==1);
 /* overtaking 30 vs 12: relative 18, no entry */
 HudNearMiss o={0};
 assert(!hud_nearmiss_step(&o,1,0.5f,18,30,20,-9,0));
 assert(!hud_nearmiss_step(&o,1,3.0f,18,30,20.1,-9,0));
 /* contact cancels and blocks for 0.2 s */
 HudNearMiss c={0};
 assert(!hud_nearmiss_step(&c,1,1.0f,37,25,30,-9,0));
 assert(!hud_nearmiss_step(&c,1,2.0f,37,25,30.01,30.01,1));
 assert(!hud_nearmiss_step(&c,1,1.0f,37,25,30.1,30.01,0));
 assert(!hud_nearmiss_step(&c,1,2.0f,37,25,30.12,30.01,0));
 /* slow player: precondition fails */
 HudNearMiss sl={0};
 assert(!hud_nearmiss_step(&sl,1,1.0f,37,13,40,-9,0) && !sl.active);
 /* text anchor (HUD_SingleRace caption justification 6): -0.5*line*size_y */
 assert(ha_text_anchor_y(6,40,0.9f)==-.5f*40*0.9f && ha_text_anchor_y(2,40,0.9f)==0);
 {
  /* Synthetic metrics (line 36, size_y 1, cell tops 3.6 and 24.1) that reproduce the
     expected FE-space tops: 'P' -14.4, '1' +6.1. Exercises the quad path end to end. */
  HaGlyph P={.code='P',.width=8,.height=10,.top=4},one={.code='1',.width=8,.height=10,.top=24};
  HaGlyphQuad q; double ay=ha_text_anchor_y(6,36,1);
  assert(ha_glyph_quad(&P,1,1,0,ay,1,1,0,&q)&&fabs(q.y0+14.0)<0.6);
  assert(ha_glyph_quad(&one,1,1,0,ay,1,1,0,&q)&&fabs(q.y0-6.0)<0.2);
 }
 assert(hud_popup_phase(0,600,900,&t)==1 && t==0);
 assert(hud_popup_phase(599,600,900,&t)==1 && t==599);
 assert(hud_popup_phase(600,600,900,&t)==2 && t==0);
 assert(hud_popup_phase(1499,600,900,&t)==2 && t==899);
 assert(!hud_popup_phase(1500,600,900,&t));
 assert(!hud_popup_phase(-1,600,900,&t));
}
static void drift_panel_lifetimes(void) {
    DriftPanel p={0};
    RrDrift d={.initialized=1,.state=RR_DRIFT_IDLE};
    StyleConfig cfg={.valid=1};
    for(int i=8;i<=14;i++){cfg.row[i].delay=(float)((i-7)*100);cfg.row[i].language=1000u+i;}
    assert(!rr_drift_next_target(-1,1)&&!rr_drift_next_target(0,0)&&!rr_drift_next_target(0,5));
    assert(rr_drift_next_target(0,1)>rr_drift_next_target(3,1));
    assert(drift_panel_age(&p,0,60)<0);
    for(int i=0;i<30;i++)drift_panel_step(&p,&d,3,&cfg,60);
    assert(p.level==1 && !p.bright && !p.score);
    drift_panel_step(&p,&d,3,&cfg,60);assert(p.bright);
    d.state=RR_DRIFT_STARTING;d.chain=75;
    drift_panel_step(&p,&d,3,&cfg,60);assert(!p.score && !p.comment);
    d.state=RR_DRIFT_ACTIVE;d.chain=100;
    drift_panel_step(&p,&d,3,&cfg,60);assert(p.score==100 && !p.comment);
    d.chain=350;d.speed_multiplier=2;
    drift_panel_step(&p,&d,3,&cfg,60);
    assert(p.score==350 && p.comment==1008 && drift_panel_age(&p,p.gain_at,60)==0);
    drift_panel_step(&p,&d,3,&cfg,60);assert(p.comment==1009 && drift_panel_age(&p,p.gain_at,60)>0);
    drift_panel_step(&p,&d,3,&cfg,60);assert(p.comment==1010);
    rr_drift_bank(&d);drift_panel_step(&p,&d,3,&cfg,60);
    assert(p.comment==1010 && p.score==350 && drift_panel_age(&p,p.bank_at,60)==0);
    d.state=RR_DRIFT_IDLE;d.chain=0;
    for(int i=0;i<119;i++)drift_panel_step(&p,&d,3,&cfg,60);
    assert(!p.score && p.comment==1010);
    drift_panel_step(&p,&d,3,&cfg,60);assert(!p.comment);
    d.state=RR_DRIFT_ACTIVE;d.chain=125;
    drift_panel_step(&p,&d,3,&cfg,60);assert(p.comment==1008);
    rr_drift_cancel(&d);d.chain=150;
    drift_panel_step(&p,&d,3,&cfg,60);
    assert(!p.comment && p.cancelled_at && p.score==125 && p.level==1);
    d.state=RR_DRIFT_IDLE;d.chain=0;
    for(int i=0;i<60;i++)drift_panel_step(&p,&d,3,&cfg,60);
    assert(p.score==125 && p.cancelled_at);
    drift_panel_step(&p,&d,3,&cfg,60);assert(!p.score && !p.cancelled_at);
    d.state=RR_DRIFT_ACTIVE;d.chain=222;d.speed_multiplier=5;
    drift_panel_step(&p,&d,3,NULL,60);assert(!p.bright && !p.comment && p.score==222);
    rr_drift_cancel(&d);drift_panel_step(&p,&d,3,NULL,60);
    d.state=RR_DRIFT_ACTIVE;d.chain=80;drift_panel_step(&p,&d,3,NULL,60);
    assert(p.score==80 && !p.cancelled_at);
}
int main(void) { drift_panel_lifetimes();powerslide();nearmiss();timing();drift_slot_order();gaps();fields();packages();package_rejections();map_inverse();m9();puts("hud_race_test: PASS"); }
