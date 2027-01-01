#include "race_results_projection.h"
#include "asset_chunks.h"
#include "data_path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *read_file(const char *path,long *size) {
    FILE *f=n2_data_fopen(path,"rb");if(!f)return NULL;
    if(fseek(f,0,SEEK_END) || (*size=ftell(f))<=0 || fseek(f,0,SEEK_SET)) {fclose(f);return NULL;}
    unsigned char *data=malloc((size_t)*size);
    if(!data || fread(data,1,(size_t)*size,f)!=(size_t)*size){free(data);fclose(f);return NULL;}
    fclose(f);return data;
}
typedef struct { long begin,end;int count; } MarkerChunk;
static int marker_chunk(const unsigned char *data,uint32_t tag,long begin,long end,void *context) {
    (void)data;MarkerChunk *m=context;
    if(tag==0x34146){m->begin=begin;m->end=end;m->count++;}
    return tag>>28==8;
}
void race_results_projection_free(RaceResultsProjection *p) {
    if(!p)return;
    rr_drift_route_destroy(p->route);*p=(RaceResultsProjection){0};
}
int race_results_projection_init(RaceResultsProjection *p,const char *root,const char *region,
                                 int event,int reverse,int point_to_point,int laps,int count) {
    if(!p)return 0;
    race_results_projection_free(p);
    if(!root || !region || event<1 || event>UINT16_MAX || (reverse!=0 && reverse!=1) ||
       (point_to_point!=0 && point_to_point!=1) || laps<1 || count<1 || count>RR_MAX_CARS)return 0;
    char path[1024],name[64];long route_size=0,marker_size=0;
    if(snprintf(path,sizeof path,"%s/ROUTES%s/Paths%d.bin",root,region,event)>=(int)sizeof path)return 0;
    unsigned char *data=read_file(path,&route_size);if(!data)return 0;
    snprintf(name,sizeof name,"BARRIERS_%d",event);uint32_t hashes[2]={rr_drift_route_hash(name),0};
    snprintf(name,sizeof name,"PLAYER_BARRIERS_%d",event);hashes[1]=rr_drift_route_hash(name);
    p->route=rr_drift_route_create_package(data,(size_t)route_size,(uint16_t)event,reverse,hashes,2);
    free(data);if(!p->route)return 0;
    int ok=snprintf(path,sizeof path,"%s/ROUTES%s/TrackPosMarkersAll.bin",root,region)<(int)sizeof path;
    unsigned char *markers=ok?read_file(path,&marker_size):NULL;MarkerChunk chunk={0};
    ok=markers && asset_chunks_walk(markers,0,marker_size,marker_chunk,&chunk) && chunk.count==1 &&
       chunk.end-chunk.begin>=8 && (chunk.end-chunk.begin-8)%48==0;
    RrDriftRouteMarkers lines={0};
    if(ok)ok=rr_drift_route_markers(p->route,markers+chunk.begin+8,(size_t)(chunk.end-chunk.begin-8),
                                    (uint32_t)event,0,reverse,point_to_point,&lines) &&
             rr_drift_route_marker_array(&lines,reverse,point_to_point,&p->markers);
    free(markers);
    if(!ok){race_results_projection_free(p);return 0;}
    p->count=count;p->laps=laps;p->point_to_point=point_to_point;
    race_results_projection_start(p);
    return 1;
}
void race_results_projection_start(RaceResultsProjection *p) {
    if(!p || !p->route)return;
    for(int k=0;k<p->count;k++) {
        p->tracker[k]=(RrDriftTracker){.node=-1};
        p->crossing[k]=(RrDriftCrossingState){.lap=p->point_to_point?0:(uint8_t)-1,
            /* At GO the start is already the best marker. */
            .marker=p->point_to_point?0:-1,.maximum_marker=0};
        p->initialized[k]=0;p->previous[k]=0;p->progress[k]=0;
    }
}
static int projection_track(const RrDriftRoute *r,int initialized,const float xy[2],RrDriftTracker *t) {
    int ok=initialized?rr_drift_route_step((const float (*)[2])r->points,r->nodes,r->node_count,
               r->bounds,r->segments,r->segment_count,xy,0,r->length,r->loop,t):
             rr_drift_route_track((const float (*)[2])r->points,r->nodes,r->node_count,
               r->bounds,r->segments,r->segment_count,xy,-1,r->length,r->loop,t);
    return ok && t->node>=0;
}
int race_results_station_at(const RaceResultsProjection *p,int player,const float xy[2],float *station) {
    if(!p || !p->route || !xy || !station || p->count<1 || p->count>RR_MAX_CARS ||
       player<0 || player>=p->count || !isfinite(xy[0]) || !isfinite(xy[1]))return 0;
    RrDriftTracker tracker=p->tracker[player];
    if(!projection_track(p->route,p->initialized[player],xy,&tracker) || !isfinite(tracker.route_position))return 0;
    *station=tracker.route_position;return 1;
}
int race_results_projection_step(RaceResultsProjection *p,const float xy[RR_MAX_CARS][2]) {
    if(!p || !p->route || !xy)return 0;
    const RrDriftRoute *r=p->route;
    for(int k=0;k<p->count;k++) {
        RrDriftTracker *t=&p->tracker[k];
        if(!projection_track(r,p->initialized[k],xy[k],t))return 0;
        float current=t->progress*100;
        if(!p->initialized[k]) {
            int8_t lap;memcpy(&lap,&p->crossing[k].lap,1);
            if(!rr_drift_marker_progress(current,p->markers.percentage[p->markers.start_index],
                p->markers.percentage[p->markers.finish_index],r->loop,lap,&p->progress[k]))return 0;
            p->initialized[k]=1;
        } else if(!rr_drift_progress_step(&p->crossing[k],p->markers.percentage,p->markers.count,
                    p->markers.start_index,p->markers.finish_index,p->previous[k],current,r->loop,
                    r->length,0,&p->progress[k]))return 0;
        p->previous[k]=current;
    }
    return 1;
}
int race_results_capture(RaceResultsSnapshot *snapshot,const RrRound *round,
                         const RaceResultsProjection *p) {
    if(!snapshot || !round || !p || !p->route || round->count!=p->count ||
       !isfinite(round->seconds) || round->seconds<=0)return 0;
    RaceResultsSnapshot result={.round=*round,.valid=1};
    for(int k=0;k<p->count;k++) {
        if(!p->initialized[k] || !isfinite(p->progress[k]))return 0;
        result.progress[k]=p->progress[k];
    }
    *snapshot=result;return 1;
}
int race_results_project(const RaceResultsSnapshot *snapshot,int laps,RrRound *out) {
    if(!snapshot || !snapshot->valid || !out || laps<1)return 0;
    RrRound projected=snapshot->round;
    for(int k=0;k<projected.count;k++)if(!projected.done[k])projected.progress[k]=snapshot->progress[k];
    if(!rr_round_project(&projected,(float)laps))return 0;
    memcpy(projected.progress,snapshot->round.progress,sizeof projected.progress);
    *out=projected;return 1;
}
