#include "race_position.h"
#include "style_host.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int rows[STYLE_ROW_COUNT],points[STYLE_ROW_COUNT];
void hud_style_row(Hud *hud,int row,int score,int multiplier,int phase,double now) {
    (void)hud;(void)multiplier;(void)now;
    if(phase==HUD_STYLE_SHOW){rows[row]++;points[row]+=score;}
}
void hud_style_award(Hud *hud,int score,double now) {(void)hud;(void)score;(void)now;}
float world_race_progress_value(const WRace *race,float x,float y) {(void)race;(void)y;return x;}
typedef struct {
    RrDriftRoute route;
    float points[11][2],controls[13][2],distances[13];
    RrDriftRouteNode nodes[11];
    RrDriftRouteBounds bounds;
    RrDriftTrackerSegment segment;
} Fixture;
static void fixture_init(Fixture *f) {
    memset(f,0,sizeof *f);
    for(int i=0;i<11;i++) {
        f->points[i][0]=i*100.0f;
        f->nodes[i].segment=0;f->nodes[i].lower_gate=255;
        for(int j=0;j<3;j++)f->nodes[i].links[j]=-1;
    }
    assert(rr_drift_route_prepare((const float (*)[2])f->points,11,f->points[0],f->points[10],
                                  NULL,NULL,f->controls,13));
    assert(rr_drift_route_distances((const float (*)[2])f->controls,13,16,f->distances));
    f->bounds=(RrDriftRouteBounds){.start=0,.end=11,.active=1,.maximum={1000,0}};
    f->segment=(RrDriftTrackerSegment){(const float (*)[2])f->controls,f->distances,13,0,1};
    f->route=(RrDriftRoute){.node_count=11,.segment_count=1,.length=1000,.points=f->points,
        .nodes=f->nodes,.bounds=&f->bounds,.segments=&f->segment};
}
static void configure(StyleConfig *c) {
    *c=(StyleConfig){.valid=1};
    const int numbers[]={18,24,30,31};const float values[]={150,100,50,100};
    for(int i=0;i<4;i++)c->row[numbers[i]]=(StyleRow){.id=(unsigned char)numbers[i],.modes=8,
        .max_multiplier=3,.multiplier_step=1,.rate=values[i],.flags={255}};
    c->row[24].flags[0]=1;
}
static int legacy_place(const RaceResultsProjection *p) {
    int place=1;
    for(int i=1;i<p->count;i++)if(p->initialized[i] && p->progress[i]>p->progress[0])place++;
    return place;
}
static int update(RaceResultsProjection *p,StyleHost *host,const StyleConfig *c,
                  const float x[4],double elapsed,int legacy) {
    float xy[RR_MAX_CARS][2]={{0}},player[3]={x[0],0,0};
    AiCar cars[3]={0};AiRace drivers[3]={0};WRace race={.active=1,.kind=N2_RACE_SPRINT};
    for(int i=0;i<4;i++){xy[i][0]=x[i];if(i)cars[i-1].pos[0]=x[i];}
    assert(race_results_projection_step(p,(const float (*)[2])xy));
    int place=legacy?legacy_place(p):race_live_place(p,&race,player,cars,drivers,3,-1);
    StyleHostInput input={.enabled=1,.racing=1,.position=place,.entrants=4,
        .section=p->crossing[0].new_marker,.lap=p->crossing[0].new_lap,
        .dt=.1,.elapsed=elapsed,.speed=3,.grounded=4};
    style_host_step(host,c,8,NULL,NULL,0,&input);
    return place;
}
static void scenario(int old_marker,int old_count) {
    Fixture f;fixture_init(&f);
    RaceResultsProjection p={.route=&f.route,.count=old_count?1:4,.laps=1,.point_to_point=1,
        .markers={.percentage={20,40,65,90},.count=4,.start_index=0,.finish_index=3}};
    StyleConfig config;configure(&config);StyleHost host;style_host_reset(&host);
    memset(rows,0,sizeof rows);memset(points,0,sizeof points);
    race_results_projection_start(&p);
    if(old_marker)p.crossing[0].maximum_marker=-1;
    const float grid[]={150,180,170,160},start[]={210,230,220,215};
    const float overtake1[]={240,260,250,235},overtake2[]={270,290,265,260};
    const float section[]={410,450,400,390};
    assert(update(&p,&host,&config,grid,0,old_count)==(old_count?1:4));
    assert(update(&p,&host,&config,start,.5,old_count)==(old_count?1:4));
    assert(rows[18]==old_marker && points[18]==150*old_marker);
    assert(update(&p,&host,&config,start,1.6,old_count)==(old_count?1:4));
    assert(update(&p,&host,&config,overtake1,2.0,old_count)==(old_count?1:3));
    assert(update(&p,&host,&config,overtake2,2.5,old_count)==(old_count?1:2));
    assert(rows[30]==!old_count && points[30]==50*!old_count);
    assert(rows[31]==!old_count && points[31]==100*!old_count);
    assert(update(&p,&host,&config,section,3.0,old_count)==(old_count?1:2));
    assert(rows[18]==1+old_marker && points[18]==(old_marker?450:150));
    assert(rows[24]==0);
    if(!old_count && !old_marker) {
        RrRound round={.count=4,.seconds=20,.progress={1,2,3,4},.done={1},.finish_time={20}};
        RaceResultsSnapshot snapshot={0};RrRound result={0};
        assert(race_results_capture(&snapshot,&round,&p));
        assert(race_results_project(&snapshot,1,&result));
        assert(!memcmp(result.progress,round.progress,sizeof round.progress));
        assert(result.finish_time[0]==20 && result.finish_time[1]>20);
        assert(fabs(result.finish_time[1]-20/snapshot.progress[1])<.001);
    }
}
static void head_start(void) {
    Fixture f;fixture_init(&f);
    RaceResultsProjection p={.route=&f.route,.count=4,.laps=1,.point_to_point=1,
        .markers={.percentage={20,40,65,90},.count=4,.start_index=0,.finish_index=3}};
    race_results_projection_start(&p);
    const float x[]={300,260,250,240};float xy[RR_MAX_CARS][2]={{0}},player[3]={300,0,0};
    AiCar cars[3]={0};AiRace drivers[3]={0};WRace race={.active=1,.kind=N2_RACE_SPRINT};
    for(int i=0;i<4;i++){xy[i][0]=x[i];if(i)cars[i-1].pos[0]=x[i];}
    assert(race_results_projection_step(&p,(const float (*)[2])xy));
    int place=race_live_place(&p,&race,player,cars,drivers,3,-1);assert(place==1);
    StyleConfig config;configure(&config);StyleHost host;style_host_reset(&host);
    memset(rows,0,sizeof rows);memset(points,0,sizeof points);
    const float threshold=2.2351362705230713f;
    StyleHostInput in={.enabled=1,.racing=1,.position=place,.entrants=4,.dt=.1,
        .elapsed=1.2,.speed=threshold,.grounded=4};
    style_host_step(&host,&config,8,NULL,NULL,0,&in);assert(rows[24]==0);
    in.speed=nextafterf(threshold,INFINITY);
    style_host_step(&host,&config,8,NULL,NULL,0,&in);assert(rows[24]==1 && points[24]==100);
    style_host_step(&host,&config,8,NULL,NULL,0,&in);assert(rows[24]==1);
    assert(!style_head_start(1,4,1,1,3) && !style_head_start(1,4,1.5,1,3));
    assert(!style_head_start(1,1,1.2,1,3) && !style_head_start(1,4,1.2,2,3));
}
static void drift_place(void) {
    WRace race={.kind=N2_RACE_DRIFT};
    float pos[3]={0};
    AiCar cars[2]={0};
    AiRace rivals[2]={0};
    race.drift.bank=100;race.drift.chain=500;
    rivals[0].progress.drift.bank=200;
    rivals[1].progress.drift.chain=1000;
    assert(race_live_place(NULL,&race,pos,cars,rivals,2,-1)==2);
    assert(race_live_place(NULL,&race,pos,cars,rivals,2,0)==1);
    assert(race_live_place(NULL,&race,pos,cars,rivals,2,1)==3);
    race.drift.initialized=1;race.drift.state=RR_DRIFT_ACTIVE;
    rr_drift_bank(&race.drift);
    assert(race_live_place(NULL,&race,pos,cars,rivals,2,-1)==1);
    assert(race_live_place(NULL,&race,pos,cars,rivals,2,0)==2);
}
int main(void) {
    drift_place();
    scenario(0,0);scenario(1,0);scenario(0,1);head_start();
    puts("style projection integration: PASS");return 0;
}
