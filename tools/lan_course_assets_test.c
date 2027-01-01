/* Installed LAN courses through the ordinary checkpoint progression. */
#include "lan_course.h"
#include "lan_drift_replay.h"
#include "lan_event.h"
#include "resource.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Drive the scoring rule independently of the checkpoint replay. The crossing
 * positions are the same centre segments used for the geometry sweep. */
static void drift_gate(LanDriftReplay *replay,LanCourse *course,WRace *reference,
                       int circuit,const LanCrossing *crossing) {
    const LanDriftProfile profile={.reference_speed=100,.vehicle_class=2};
    const float velocity[2]={.4f,.3f};
    for(int step=0;step<16;step++) {
        RrDriftInputs input=rr_drift_inputs_default();
        input.vehicle_class=profile.vehicle_class;
        input.wheel_reference_speed=profile.reference_speed;
        input.wheel_nonunit_count=4;
        race_drift_step_supplied(&reference->drift,velocity,0,1.0f/PHYS_TICKRATE,&input);
        LanDriftSample s={.speed=input.speed,.angle=input.angle,
            .negative=(uint8_t)input.directional_trigger,.wheels=4};
        if(step==15) {
            s.crossed=1;
            memcpy(s.from,crossing->from,sizeof s.from);
            memcpy(s.to,crossing->to,sizeof s.to);
            world_race_rebase(reference,s.from[0],s.from[1]);
            assert(world_race_progress_update(reference,circuit,s.to[0],s.to[1]));
        }
        uint32_t tick=replay->tick+1;
        int result=lan_drift_replay_step(replay,course,&profile,&s,tick,tick);
        assert(result==(reference->finished?2:1));
        assert(course->race.drift.state==reference->drift.state);
        assert(course->race.drift.chain==reference->drift.chain);
        assert(course->race.drift.raw_chain==reference->drift.raw_chain);
        assert(course->race.drift.bank==reference->drift.bank);
        assert(course->race.drift.banked_chains==reference->drift.banked_chains);
    }
    assert(course->number==crossing->number && course->race.next==reference->next);
    assert(course->race.lap==reference->lap && course->race.cleared==reference->cleared);
    assert(course->race.finished==reference->finished);
    if(reference->finished)assert(reference->drift.bank>0);
}

static int replay(const char *root,const WEvent *event,int reverse,unsigned *crossings) {
    World *w=calloc(1,sizeof *w);assert(w);
    char region[64];snprintf(region,sizeof region,"STREAM%s",event->reg);
    w->neighborhood.nreg=1;snprintf(w->neighborhood.rgn[0].name,64,"%s",region);
    if(!world_city_load(&w->city,&w->neighborhood,root,region)) {
        printf("SKIP %d reverse=%d region unavailable\n",event->id,reverse);free(w);return 0;
    }
    int id=-1;for(int i=0;i<w->city.nev;i++)if(w->city.ev[i].id==event->id){id=i;break;}
    assert(id>=0);
    int circuit=event->circuit, laps=circuit?LAN_COURSE_LAPS:1;
    char error[256]={0};
    if(!world_race_start_direction(w,root,id,laps,reverse,error,sizeof error)) {
        printf("SKIP %d reverse=%d start rejected %s\n",event->id,reverse,error);
        world_city_free(&w->city);free(w);world_props_reset();return 0;
    }
    WRace expected=w->city.race;
    LanCourse course,drift_course;
    LanDriftReplay drift_replay={0};
    WRace drift_reference=expected;
    float x=expected.grid[0][0],y=expected.grid[0][1];
    assert(lan_course_begin(&course,&expected,circuit,x,y));
    world_race_begin(&expected,x,y);
    if(event->info.kind==N2_RACE_DRIFT) {
        assert(lan_course_begin(&drift_course,&drift_reference,circuit,x,y));
        world_race_begin(&drift_reference,x,y);
    }
    unsigned n=0;
    while(!expected.finished) {
        assert(n<LAN_CROSSING_LIMIT);
        WGate *g=&expected.gate[expected.next];
        float length=hypotf(g->dx,g->dy);assert(length>0);
        float dx=g->dx/length,dy=g->dy/length;
        LanCrossing e={.number=n+1,.tick=n+1,
            .from={g->x-dx,g->y-dy},.to={g->x+dx,g->y+dy}};
        if(event->info.kind==N2_RACE_DRIFT)
            drift_gate(&drift_replay,&drift_course,&drift_reference,circuit,&e);
        LanCourse before=course;
        LanCrossing future=e;future.number++;
        int next_status=future.number>LAN_CROSSING_LIMIT?-1:0;
        assert(lan_course_cross(&course,&future,e.tick)==next_status && !memcmp(&course,&before,sizeof course));
        assert(lan_course_cross(&course,&e,e.tick-1)==0 && !memcmp(&course,&before,sizeof course));
        LanCrossing back=e;back.from[0]=e.to[0];back.from[1]=e.to[1];back.to[0]=e.from[0];back.to[1]=e.from[1];
        assert(lan_course_cross(&course,&back,e.tick)==-1 && !memcmp(&course,&before,sizeof course));
        world_race_rebase(&expected,e.from[0],e.from[1]);
        assert(world_race_progress_update(&expected,circuit,e.to[0],e.to[1]));
        int result=lan_course_cross(&course,&e,e.tick);
        assert(result==(expected.finished?2:1));
        assert(course.number==e.number && course.tick==e.tick && course.race.next==expected.next &&
               course.race.lap==expected.lap && course.race.cleared==expected.cleared && course.race.finished==expected.finished);
        before=course;assert(lan_course_cross(&course,&e,e.tick)==0 && !memcmp(&course,&before,sizeof course));
        n++;
    }
    assert(course.number==n && course.tick==n);
    assert(n==(unsigned)(circuit?expected.ngate*laps:expected.ngate-1));
    *crossings+=n;
    world_city_free(&w->city);free(w);world_props_reset();return 1;
}
int main(int argc,char **argv) {
    const char *data=argc>1?argv[1]:getenv("OPENUG2_DATA");
    if(!data || !*data){fprintf(stderr,"Usage: lan_course_assets_test DATAROOT\n");return 2;}
    char root[1024],tracks[16][64];snprintf(root,sizeof root,"%s/TRACKS",data);
    World *catalog=calloc(1,sizeof *catalog);assert(catalog);int selected=0;
    int count=res_list_tracks(root,tracks,16,"",&selected);
    for(int i=0;i<count;i++)if(!strncmp(tracks[i],"STREAM",6))
        snprintf(catalog->neighborhood.rgn[catalog->neighborhood.nreg++].name,64,"%.63s",tracks[i]);
    world_load_events(catalog,root);
    int modes[]={N2_RACE_CIRCUIT,N2_RACE_SPRINT,N2_RACE_DRAG,N2_RACE_STREETX,N2_RACE_URL,N2_RACE_DRIFT};
    int failed=0;
    for(unsigned m=0;m<sizeof modes/sizeof *modes;m++) {
        unsigned eligible=0,passed=0,skipped=0,crossings=0;
        unsigned drift_eligible[2]={0},drift_passed[2]={0},drift_skipped[2]={0},drift_crossings[2]={0};
        for(int i=0;i<catalog->city.nev;i++) {
            const WEvent *e=&catalog->city.ev[i];
            if(e->info.kind!=modes[m] || e->id==4000 || e->id==4801 || !lan_event_supported(e->info.kind,e->info.downhill))continue;
            for(int reverse=0;reverse<=!!e->info.allows_reverse;reverse++) {
                eligible++;
                if(modes[m]==N2_RACE_DRIFT) {
                    int category=!!e->circuit;unsigned n=0;
                    drift_eligible[category]++;
                    if(replay(root,e,reverse,&n)){passed++;drift_passed[category]++;}
                    else {skipped++;drift_skipped[category]++;}
                    crossings+=n;drift_crossings[category]+=n;
                } else if(replay(root,e,reverse,&crossings))passed++;else skipped++;
            }
        }
        printf("%s eligible=%u passed=%u skipped=%u crossings=%u\n",n2_race_name(modes[m]),eligible,passed,skipped,crossings);
        if(modes[m]==N2_RACE_DRIFT)for(int category=0;category<2;category++)
            printf("Drift %s eligible=%u passed=%u skipped=%u crossings=%u\n",
                   category?"circuit":"downhill",drift_eligible[category],drift_passed[category],
                   drift_skipped[category],drift_crossings[category]);
        if(!passed || skipped)failed=1;
    }
    free(catalog);return failed;
}
