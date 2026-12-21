#include "drift_route_runtime.h"
#include "asset_chunks.h"
#include <stdlib.h>

typedef struct { long begin[5],end[5];int count[5]; } RrDriftPackage;
static int rr_drift_package_visit(const unsigned char *data,uint32_t tag,long begin,long end,void *context)
{
    (void)data;RrDriftPackage *p=context;int index=-1;
    if(tag==0x34148)index=0;
    else if(tag==0x34149)index=1;
    else if(tag==0x3414d)index=2;
    else if(tag==0x3414c)index=3;
    else if(tag==0x3414a)index=4;
    if(index>=0){p->begin[index]=begin;p->end[index]=end;p->count[index]++;}
    return tag>>28==8;
}

RrDriftRoute *rr_drift_route_create_package(const unsigned char *data,size_t size,
        uint16_t event_id,int reverse,const uint32_t *barrier_hashes,size_t barrier_count)
{
    if(!data || size>LONG_MAX)return NULL;
    RrDriftPackage p={0};
    if(!asset_chunks_walk(data,0,(long)size,rr_drift_package_visit,&p))return NULL;
    for(int i=0;i<4;i++)if(p.count[i]!=1)return NULL;
    if(p.count[4]>1)return NULL;
    if((p.end[3]-p.begin[3])%272)return NULL;
    for(long at=p.begin[3];at<p.end[3];at+=272)
        if(rr_drift_route_u16(data+at)==event_id) {
            RrDriftRoute *route=rr_drift_route_create(data+p.begin[0],(size_t)(p.end[0]-p.begin[0]),
                    data+p.begin[1],(size_t)(p.end[1]-p.begin[1]),
                    data+p.begin[2],(size_t)(p.end[2]-p.begin[2]),data+at,272,
                    event_id,reverse,barrier_hashes,barrier_count);
            if(!route)return NULL;
            route->region_bytes=(size_t)(p.end[4]-p.begin[4]);
            if(route->region_bytes) {
                const float origin[2]={0,0};size_t ignored;
                if(!rr_drift_wrong_way_region(data+p.begin[4],route->region_bytes,origin,&ignored) ||
                   !(route->regions=malloc(route->region_bytes))) {rr_drift_route_destroy(route);return NULL;}
                memcpy(route->regions,data+p.begin[4],route->region_bytes);
            }
            return route;
        }
    return NULL;
}

void rr_drift_route_destroy(RrDriftRoute *r)
{
    if(!r)return;
    if(r->buffers)for(int i=0;i<r->segment_count;i++) {
        free(r->buffers[i].controls);
        free(r->buffers[i].distances);
    }
    free(r->points);free(r->owners);free(r->nodes);free(r->bounds);free(r->graph);
    free(r->ids);free(r->templates);free(r->segments);free(r->buffers);free(r->attachments);
    free(r->regions);
    free(r);
}

RrDriftRoute *rr_drift_route_create(const unsigned char *node_data,size_t node_size,
        const unsigned char *segment_data,size_t segment_size,
        const unsigned char *group_data,size_t group_size,
        const unsigned char *outline,size_t outline_size,uint16_t event_id,int reverse,
        const uint32_t *barrier_hashes,size_t barrier_count)
{
    if(!node_data || !segment_data || !group_data || !outline || outline_size<272 ||
       node_size%24 || segment_size%220 || group_size%36 || node_size/24<2 ||
       segment_size/220<1 || node_size/24>32767 || segment_size/220>32767 ||
       group_size/36>32767 || (reverse!=0 && reverse!=1) ||
       (barrier_count && !barrier_hashes) || rr_drift_route_u16(outline)!=event_id ||
       outline[2]<2 || outline[2]>33)return NULL;
    RrDriftRoute *r=calloc(1,sizeof *r);
    if(!r)return NULL;
    r->node_count=(int)(node_size/24);r->segment_count=(int)(segment_size/220);
    int n=r->node_count,m=r->segment_count,groups=(int)(group_size/36);
    unsigned char *active=calloc((size_t)(groups?groups:1),1);
    r->points=calloc((size_t)n,sizeof *r->points);r->owners=calloc((size_t)n,sizeof *r->owners);
    r->nodes=calloc((size_t)n,sizeof *r->nodes);r->bounds=calloc((size_t)m,sizeof *r->bounds);
    r->graph=calloc((size_t)m,sizeof *r->graph);r->ids=calloc((size_t)m,sizeof *r->ids);
    r->templates=calloc((size_t)m,sizeof *r->templates);r->segments=calloc((size_t)m,sizeof *r->segments);
    r->buffers=calloc((size_t)m,sizeof *r->buffers);r->attachments=calloc((size_t)m,sizeof *r->attachments);
    int ok=active && r->points && r->owners && r->nodes && r->bounds && r->graph && r->ids &&
           r->templates && r->segments && r->buffers && r->attachments;
    if(ok)ok=rr_drift_route_barriers(group_data,group_size,barrier_hashes,barrier_count,active,(size_t)groups);
    for(int i=0;ok && i<n;i++) {
        ok=rr_drift_route_decode_node(node_data+24*i,24,n,m,&r->nodes[i]);
        r->points[i][0]=r->nodes[i].position[0];r->points[i][1]=r->nodes[i].position[1];
        r->owners[i]=r->nodes[i].segment;
    }
    for(int i=0;ok && i<m;i++) {
        const unsigned char *row=segment_data+220*i;
        ok=rr_drift_route_decode_segment(row,220,m,n,active,groups,&r->graph[i],&r->bounds[i],r->ids[i]);
        if(!ok)break;
        int begin=r->bounds[i].start,end=r->bounds[i].end;
        for(int j=begin;j<end;j++)if(r->nodes[j].segment!=i){ok=0;break;}
        r->templates[i].nodes=(const float (*)[2])(r->points+begin);
        r->templates[i].count=end-begin;
        for(int k=0;k<2;k++) {
            r->templates[i].start[k]=rr_drift_route_f32(row+0x88+4*k);
            r->templates[i].end[k]=rr_drift_route_f32(row+0x90+4*k);
            if(!isfinite(r->templates[i].start[k]) || !isfinite(r->templates[i].end[k]))ok=0;
        }
        r->buffers[i].capacity=end-begin+2;
        r->buffers[i].controls=calloc((size_t)r->buffers[i].capacity,sizeof *r->buffers[i].controls);
        r->buffers[i].distances=calloc((size_t)r->buffers[i].capacity,sizeof *r->buffers[i].distances);
        if(!r->buffers[i].controls || !r->buffers[i].distances)ok=0;
    }
    for(int i=0;ok && i<n;i++) {
        int owner=r->nodes[i].segment;
        if(i<r->bounds[owner].start || i>=r->bounds[owner].end)ok=0;
    }
    free(active);
    float poly[33][2];int count=outline[2];
    for(int i=0;i<count;i++) {
        poly[i][0]=rr_drift_route_f32(outline+8+8*i);
        poly[i][1]=rr_drift_route_f32(outline+12+8*i);
    }
    r->loop=outline[3]!=0;
    if(ok)ok=rr_drift_route_select_outline((const float (*)[2])r->points,r->owners,n,r->bounds,r->graph,m,
            (const float (*)[2])poly,count,reverse,r->loop,event_id,r->order,&r->order_count,
            RR_DRIFT_ROUTE_MAX_SELECTED) && r->order_count>0;
    RrDriftRouteControls *selected=ok?calloc((size_t)r->order_count,sizeof *selected):NULL;
    if(ok && !selected)ok=0;
    for(int i=0;ok && i<r->order_count;i++) {
        selected[i]=r->templates[r->order[i].segment];selected[i].direction=r->order[i].direction;
    }
    if(ok)ok=rr_drift_route_place_main(selected,r->order,r->order_count,r->loop,
            (const float (*)[2])r->points,r->nodes,n,r->bounds,r->segments,r->buffers,m,&r->length) &&
            isfinite(r->length) && r->length>0;
    free(selected);
    for(int i=0;ok && i<r->order_count;i++) {
        int index=r->order[i].segment,direction=r->order[i].direction;
        int entry=direction?r->bounds[index].end-1:r->bounds[index].start;
        r->attachments[index]=(RrDriftRouteAttachment){1,direction,r->nodes[entry].route_position};
    }
    r->path_count=1;r->paths[0]=(RrDriftAssembledPath){0,r->order_count,0,r->length,1};
    if(ok && outline[4])ok=rr_drift_route_expand_aux(r->graph,r->templates,m,(const float (*)[2])r->points,
            r->nodes,n,r->bounds,r->segments,r->buffers,r->attachments,event_id,r->length,r->loop,
            r->order,&r->order_count,RR_DRIFT_ROUTE_MAX_SELECTED,r->paths,&r->path_count,RR_DRIFT_ROUTE_MAX_PATHS);
    if(!ok){rr_drift_route_destroy(r);return NULL;}
    r->tracker.node=-1;
    return r;
}

int rr_drift_route_update(RrDriftRoute *r,const float position[2],float threshold)
{
    if(!r || !position || !isfinite(threshold))return 0;
    if(!r->tracker_initialized) {
        if(!rr_drift_route_track((const float (*)[2])r->points,r->nodes,r->node_count,r->bounds,r->segments,
                                 r->segment_count,position,-1,r->length,r->loop,&r->tracker))return 0;
        r->tracker_initialized=1;return 1;
    }
    return rr_drift_route_step((const float (*)[2])r->points,r->nodes,r->node_count,r->bounds,r->segments,
                               r->segment_count,position,threshold,r->length,r->loop,&r->tracker);
}

int rr_drift_route_region(const RrDriftRoute *r,const unsigned char **region)
{
    if(!r || !region || !r->tracker_initialized)return 0;
    size_t at;
    if(!rr_drift_wrong_way_region(r->regions,r->region_bytes,r->tracker.previous,&at))return 0;
    *region=at==SIZE_MAX?NULL:r->regions+at;
    return 1;
}

int rr_drift_route_marker(const RrDriftRoute *r,const unsigned char *rows,size_t bytes,
                          uint32_t hash,uint32_t track,uint32_t selector,float fallback,
                          RrDriftRouteMarkerResult *result)
{
    if(!r || !result || (bytes && !rows) || bytes%48 || !isfinite(fallback))return 0;
    if(fallback>100)fallback-=100;
    for(size_t at=0;at<bytes;at+=48) {
        const unsigned char *row=rows+at;
        if(rr_drift_route_u32(row+8)!=hash || (track && rr_drift_route_u32(row+36)!=track))continue;
        for(int i=0;i<3;i++)if(!isfinite(rr_drift_route_f32(row+16+4*i)))return 0;
    }
    RrDriftRouteMarker marker;
    if(bytes && rr_drift_marker_select(rows,bytes,hash,track,selector,&marker)) {
        RrDriftTracker tracker={.node=-1};
        if(!rr_drift_route_track((const float (*)[2])r->points,r->nodes,r->node_count,r->bounds,
                r->segments,r->segment_count,marker.position,-1,r->length,r->loop,&tracker))return 0;
        RrDriftRouteMarkerResult found={.percentage=tracker.progress*100,.found=1};
        for(int i=0;i<3;i++)found.position[i]=marker.position[i];
        if(!isfinite(found.percentage))return 0;
        *result=found;return 1;
    }
    if(fallback<0)return 0;
    *result=(RrDriftRouteMarkerResult){.percentage=fallback};return 1;
}

uint32_t rr_drift_route_hash(const char *name)
{
    uint32_t hash=UINT32_MAX;
    if(!name)return hash;
    for(const unsigned char *p=(const unsigned char *)name;*p;p++)hash=hash*33u+*p;
    return hash;
}

int rr_drift_route_markers(const RrDriftRoute *r,const unsigned char *rows,size_t bytes,
                           uint32_t track,uint32_t selector,int reverse,int separate_finish,
                           RrDriftRouteMarkers *result)
{
    if(!r || !result || (reverse!=0 && reverse!=1))return 0;
    RrDriftRouteMarkers markers={0};
    const char *start=reverse?"BackwardStartLine":"ForwardStartLine";
    const char *finish=reverse?"BackwardFinishLine":"ForwardFinishLine";
    if(!rr_drift_route_marker(r,rows,bytes,rr_drift_route_hash(start),track,reverse?selector:0,5,&markers.start))return 0;
    for(int i=0;i<2;i++) {
        const char *name=(i==reverse)?"SplitTimeBoundary1":"SplitTimeBoundary2";
        float offset=i?66.0f:33.0f;
        if(!rr_drift_route_marker(r,rows,bytes,rr_drift_route_hash(name),track,0,
                                  markers.start.percentage+offset,&markers.split[i]))return 0;
    }
    uint32_t extra_hash=rr_drift_route_hash("SplitTimeBoundary3");
    for(size_t at=0;at<bytes;at+=48) {
        const unsigned char *row=rows+at;
        if(rr_drift_route_u32(row+8)==extra_hash && (!track || rr_drift_route_u32(row+36)==track)) {
            if(!rr_drift_route_marker(r,rows,bytes,extra_hash,track,0,-1,&markers.extra_split))return 0;
            break;
        }
    }
    if(separate_finish) {
        uint32_t finish_selector=reverse?0:selector;
        if(!rr_drift_route_marker(r,rows,bytes,rr_drift_route_hash(finish),track,finish_selector,
                                  markers.start.percentage+95,&markers.finish))return 0;
        for(int i=0;i<2;i++) {
            double expected=(double)markers.start.percentage+(i?66.0:33.0);
            if(expected>100)expected-=100;
            if(expected==(double)markers.split[i].percentage) {
                double span=(double)markers.finish.percentage-markers.start.percentage;
                markers.split[i].percentage=(float)(markers.start.percentage+span*(i?(double).66f:(double).33f));
            }
        }
    } else markers.finish=markers.start;
    *result=markers;return 1;
}

int rr_drift_route_marker_array(const RrDriftRouteMarkers *markers,int reverse,int separate_finish,
                                RrDriftMarkerArray *result)
{
    if(!markers || !result || (reverse!=0 && reverse!=1))return 0;
    if(!isfinite(markers->start.percentage) || !isfinite(markers->finish.percentage) ||
       !isfinite(markers->split[0].percentage) || !isfinite(markers->split[1].percentage) ||
       (markers->extra_split.found && !isfinite(markers->extra_split.percentage)))return 0;
    RrDriftMarkerArray a={0};
    a.percentage[a.count++]=markers->start.percentage;
    if(reverse && markers->extra_split.found)a.percentage[a.count++]=markers->extra_split.percentage;
    a.percentage[a.count++]=markers->split[0].percentage;
    a.percentage[a.count++]=markers->split[1].percentage;
    if(!reverse && markers->extra_split.found)a.percentage[a.count++]=markers->extra_split.percentage;
    if(separate_finish){a.finish_index=a.count;a.percentage[a.count++]=markers->finish.percentage;}
    *result=a;return 1;
}
