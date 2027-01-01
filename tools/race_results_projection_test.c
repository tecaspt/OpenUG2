#include "race_results_projection.h"
#include "asset_chunks.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void drag_log(const char *root,const char *logfile) {
    FILE *f=fopen(logfile,"r");assert(f);
    RaceResultsProjection projection={0};
    assert(race_results_projection_init(&projection,root,"L4RB",4201,0,1,1,4));
    float xy[RR_MAX_CARS][2]={{0}},prior[3][2]={{0}};double driven[3]={0};
    unsigned seen=0,have_prior=0;long tick=-1,last=-1;char line[512];
    while(fgets(line,sizeof line,f)) {
        long n;int id;float x,y;
        if(sscanf(line,"PLAYER,%ld,%*f,%*d,%*d,%*d,%*d,%f,%f",&n,&x,&y)==3) {
            if(n!=tick && seen==15) {assert(race_results_projection_step(&projection,(const float (*)[2])xy));last=tick;}
            tick=n;seen=1;xy[0][0]=x;xy[0][1]=y;
        } else if(sscanf(line,"CAR,%ld,%d,opponent,%f,%f",&n,&id,&x,&y)==4 && n==tick && id>=0 && id<3) {
            if(have_prior&(1u<<id))driven[id]+=hypot((double)x-prior[id][0],(double)y-prior[id][1]);
            prior[id][0]=x;prior[id][1]=y;have_prior|=1u<<id;
            xy[id+1][0]=x;xy[id+1][1]=y;seen|=1u<<(id+1);
        }
    }
    assert(!ferror(f));fclose(f);
    assert(tick==1953 && seen==15);assert(race_results_projection_step(&projection,(const float (*)[2])xy));last=tick;
    assert(last==1953);
    double course=projection.route->length*(projection.markers.percentage[projection.markers.finish_index]-
        projection.markers.percentage[projection.markers.start_index])*.01;
    printf("4201 source route %.3f m, start %.5f%%, finish %.5f%%, race %.3f m\n",
        projection.route->length,projection.markers.percentage[projection.markers.start_index],
        projection.markers.percentage[projection.markers.finish_index],course);
    RrRound round={.count=4,.seconds=27.35,.done={1,0,0,0},.failed={1,0,0,0},
                   .finish_time={27.35,0,0,0},.progress={2,1.1f,1.2f,1.3f}};
    RaceResultsSnapshot snapshot={0};assert(race_results_capture(&snapshot,&round,&projection));
    RrRound projected={0};assert(race_results_project(&snapshot,1,&projected));
    assert(projected.done[0] && projected.failed[0] && projected.finish_time[0]==27.35);
    for(int k=0;k<4;k++)assert(projected.progress[k]==round.progress[k]);
    const double expected[]={79.41,71.37,68.35};
    const double measured[]={615.790,679.733,702.342},along[]={589.553,656.051,685.067};
    const unsigned display_centis[]={7941,7136,6834};
    for(int k=1;k<4;k++) {
        assert(projected.done[k] && !projected.failed[k]);
        assert(fabs(projected.finish_time[k]-expected[k-1])<.15);
        assert(fabs(driven[k-1]-measured[k-1])<.05);
        assert(fabs(course*snapshot.progress[k]-along[k-1])<.05);
        printf("4201 opponent %d distance %.3f m fraction %.5f projected %.2f s\n",
            k,course*snapshot.progress[k],snapshot.progress[k],projected.finish_time[k]);
        unsigned centis=(unsigned)floor(projected.finish_time[k]*100+1e-6);
        assert(centis==display_centis[k-1]);
        printf("4201 opponent %d result display %u:%02u.%02u\n",
            k,centis/6000,centis/100%60,centis%100);
        printf("4201 opponent %d travelled from grid %.3f m\n",k,driven[k-1]);
    }
    round.seconds+=3;projection.progress[1]=.9f;
    assert(race_results_project(&snapshot,1,&projected));
    assert(fabs(projected.finish_time[1]-expected[0])<.15);
    RaceResultsSnapshot completed=snapshot;
    completed.round.done[2]=1;completed.round.finish_time[2]=25;
    completed.round.done[3]=completed.round.failed[3]=1;completed.round.finish_time[3]=20;
    assert(race_results_project(&completed,1,&projected));
    assert(projected.finish_time[2]==25 && !projected.failed[2]);
    assert(projected.finish_time[3]==20 && projected.failed[3]);
    RrRound unchanged=projected;
    assert(!race_results_project(&snapshot,0,&projected));
    assert(!memcmp(&projected,&unchanged,sizeof projected));
    race_results_projection_free(&projection);
}
static void circuit(const char *root) {
    RaceResultsProjection p={0};assert(race_results_projection_init(&p,root,"L4RA",4001,0,0,2,1));
    const RrDriftRoute *r=p.route;const RrDriftMarkerArray *m=&p.markers;
    float start=m->percentage[m->start_index],xy[RR_MAX_CARS][2]={{0}};
    int initialized=0,crossed=0;
    for(int pass=0;pass<4 && !crossed;pass++)for(int s=0;s<r->paths[0].count && !crossed;s++) {
        RrDriftRouteLink link=r->order[s];const RrDriftTrackerSegment *seg=&r->segments[link.segment];
        int steps=(seg->count-3)*4;
        for(int j=0;j<=steps;j++) {
            float t=1+(float)j/4;
            if(link.direction)t=(float)(seg->count-2)-(float)j/4;
            float pos[2],d[2];rr_drift_route_eval(seg->controls,seg->count,t,pos,d);
            xy[0][0]=pos[0];xy[0][1]=pos[1];
            assert(race_results_projection_step(&p,(const float (*)[2])xy));
            if(!initialized){assert(p.progress[0]<0);initialized=1;}
            int8_t lap;memcpy(&lap,&p.crossing[0].lap,1);
            if(lap>=1){crossed=1;break;}
        }
    }
    assert(crossed && p.progress[0]>=1 && p.progress[0]<1.1);
    RrRound round={.count=1,.seconds=90};RaceResultsSnapshot snap={0};RrRound result={0};
    assert(race_results_capture(&snap,&round,&p) && race_results_project(&snap,2,&result));
    assert(result.finish_time[0]>160 && result.finish_time[0]<180.1);
    printf("4001 start %.3f lap progress %.5f projected %.2f s\n",start,snap.progress[0],result.finish_time[0]);
    race_results_projection_free(&p);
}
typedef struct { const unsigned char *data;long begin,end; } TrackInfo;
static int find_track_info(const unsigned char *data,uint32_t tag,long begin,long end,void *context) {
    TrackInfo *info=context;
    if(tag==0x34201){info->data=data;info->begin=begin;info->end=end;}
    return tag>>28==8;
}
static void modes(const char *root) {
    char file[1024];snprintf(file,sizeof file,"%s/../GLOBAL/GLOBALB.BUN",root);
    FILE *f=fopen(file,"rb");assert(f && !fseek(f,0,SEEK_END));long bytes=ftell(f);assert(bytes>0);rewind(f);
    unsigned char *global=malloc((size_t)bytes);assert(global && fread(global,1,(size_t)bytes,f)==(size_t)bytes);fclose(f);
    TrackInfo info={0};assert(asset_chunks_walk(global,0,bytes,find_track_info,&info) && info.data);
    const struct {int event;const char *region;uint32_t flag;} cases[]={
        {4106,"L4RA",4}, {4603,"L4RF",2048}, {4701,"L4RG",8192}
    };
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        const unsigned char *row=NULL;
        for(long at=info.begin;at+296<=info.end;at+=296)if(rr_drift_route_u32(global+at+140)==(uint32_t)cases[i].event){row=global+at;break;}
        assert(row && (rr_drift_route_u32(row+148)&cases[i].flag));
        int point_to_point=row[133]!=0;
        int reversible=row[134]==1 && rr_drift_route_u16(row+138)==cases[i].event;
        for(int reverse=0;reverse<=reversible;reverse++) {
            RaceResultsProjection p={0};
            assert(race_results_projection_init(&p,root,cases[i].region,cases[i].event,reverse,point_to_point,2,1));
            int segment=p.route->order[0].segment,node=p.route->bounds[segment].start;
            float xy[RR_MAX_CARS][2]={{0}};xy[0][0]=p.route->points[node][0];xy[0][1]=p.route->points[node][1];
            assert(race_results_projection_step(&p,(const float (*)[2])xy));
            assert(isfinite(p.progress[0]));
            printf("event %d reverse %d point-to-point %d progress %.5f\n",cases[i].event,reverse,point_to_point,p.progress[0]);
            race_results_projection_free(&p);
        }
    }
    free(global);
}
static void drag_station(const char *root) {
    const char *regions[]={"L4RA","L4RB","L4RC","L4RD","L4RE","L4RF","L4RG"};
    for(int reverse=0;reverse<2;reverse++) {
        RaceResultsProjection p={0};int found=0;
        for(unsigned i=0;i<sizeof regions/sizeof regions[0] && !found;i++)
            found=race_results_projection_init(&p,root,regions[i],4212,reverse,1,1,1);
        assert(found);
        int segment=p.route->order[0].segment;
        const RrDriftTrackerSegment *seg=&p.route->segments[segment];
        for(int pass=0;pass<2;pass++) {
            float xy[RR_MAX_CARS][2]={{0}},derivative[2];
            rr_drift_route_eval(seg->controls,seg->count,1.f+pass*.25f,xy[0],derivative);
            RaceResultsProjection before=p;float station=-1;
            assert(race_results_station_at(&p,0,xy[0],&station));
            assert(!memcmp(&p,&before,sizeof p));
            assert(race_results_projection_step(&p,(const float (*)[2])xy));
            assert(isfinite(station) && fabsf(station-p.tracker[0].route_position)<1e-5f);
        }
        float xy[2]={NAN,0},station=123;
        assert(!race_results_station_at(&p,0,xy,&station) && station==123);
        xy[0]=0;assert(!race_results_station_at(&p,-1,xy,&station));
        assert(!race_results_station_at(&p,1,xy,&station));
        assert(!race_results_station_at(&p,0,xy,NULL));
        race_results_projection_free(&p);
        assert(!race_results_station_at(&p,0,xy,&station) && station==123);
    }
}
int main(int argc,char **argv) {
    assert(argc==3);
    if(argv[2][0])drag_log(argv[1],argv[2]);
    else puts("SKIP drag trace: RACE_RESULTS_LOG is unset");
    circuit(argv[1]);modes(argv[1]);drag_station(argv[1]);
    puts("race results projection: PASS");return 0;
}
