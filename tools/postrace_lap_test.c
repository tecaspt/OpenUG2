/* Synthetic two-gate course: exercise real progression, including the clamped final lap. */
#include "world.h"
#include "postrace_stats.h"
#include "style_host.h"
#include <assert.h>
#include <stdio.h>
static int checks,points,popups;
void hud_style_row(Hud *hud,int row,int score,int multiplier,int phase,double now) {
    (void)hud;(void)now;
    assert(row==23 && score==100 && multiplier==1 && phase==HUD_STYLE_SHOW);
    popups++;
}
void hud_style_award(Hud *hud,int delta,double now) {
    (void)hud;(void)now;points+=delta;
}
#define CHECK(x) do {assert(x);checks++;} while(0)
int main(void) {
    WRace r={.active=1,.kind=N2_RACE_CIRCUIT,.maxlaps=2,.ngate=2,
        .gate={{.x=0,.dx=1,.half=2},{.x=10,.dx=-1,.half=2}}};
    PrRaceStats s={0};world_race_begin(&r,1,0);pr_stats_start(&s,1);
    StyleHost host;style_host_reset(&host);
    StyleConfig config={.valid=1};
    config.row[23]=(StyleRow){.id=23,.modes=1,.rate=100,.max_multiplier=1,.flags={255}};
    StyleHostInput in={.enabled=1,.racing=1,.grounded=4};
    const float x[]={11,9,-1,1};
    int tick=0;
    for(int round=0;round<2;round++)for(int step=0;step<4;step++) {
        int gate=r.next,lap=r.lap;double dt=round?.25:.5;
        double speed=fabs(x[step]-r.px)/dt*3.6;
        int crossed=world_race_progress_update(&r,1,x[step],0);
        int complete=pr_stats_lap_crossed(1,crossed,gate,lap);
        CHECK(complete==(step==3));CHECK(pr_stats_step(&s,speed,dt,complete));
        tick+=(int)(dt*PHYS_TICKRATE);
        in.dt=dt;in.lap_end_tick=complete?tick:0;
        style_host_step(&host,&config,1,NULL,NULL,0,&in);
        CHECK(points==(r.finished?100:0) && popups==!!r.finished);
    }
    /* The final gate pulse made it through even though lap stayed at two. */
    CHECK(host.best_lap_ticks==(int)PHYS_TICKRATE && host.row[23].occurrences==1);
    CHECK(!world_race_progress_update(&r,1,1,0));
    in.lap_end_tick=0;style_host_step(&host,&config,1,NULL,NULL,0,&in);
    CHECK(points==100 && popups==1);
    CHECK(r.finished && r.lap==2);CHECK(s.laps==2);CHECK(fabs(s.best_lap-1)<1e-12);
    CHECK(fabs(s.top_speed_kmh-144)<1e-9);CHECK(fabs(pr_stats_average(&s)-57.6)<1e-9);
    /* Artificial finish/knockout does not cross a gate or complete a lap. */
    world_race_begin(&r,1,0);pr_stats_start(&s,1);r.finished=1;
    int crossed=world_race_progress_update(&r,1,11,0);
    CHECK(!pr_stats_lap_crossed(1,crossed,r.next,r.lap));
    CHECK(pr_stats_step(&s,0,.5,0));CHECK(!s.laps && !s.best_lap);
    CHECK(!pr_stats_lap_crossed(0,1,0,1));CHECK(!pr_stats_lap_crossed(1,1,0,0));
    printf("postrace_lap_test: %d checks PASS\n",checks);return 0;
}
