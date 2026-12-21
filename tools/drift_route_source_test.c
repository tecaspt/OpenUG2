/* Compare sampled route spline lengths with the installed segment records. */
#include "asset_chunks.h"
#include "drift_route.h"
#include "drift_route_runtime.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { long node,node_end,segment,segment_end,group,group_end,outline,outline_end,region,region_end; int nodes,segments,groups,outlines,regions; } RouteLeaves;
typedef struct { long begin,end; int count; } MarkerLeaf;
static int visit_marker(const unsigned char *data,uint32_t tag,long begin,long end,void *context) {
    (void)data;MarkerLeaf *leaf=context;
    if(tag==0x34146){leaf->begin=begin;leaf->end=end;leaf->count++;}
    return tag>>28==8;
}
static int visit(const unsigned char *data,uint32_t tag,long begin,long end,void *context) {
    (void)data;RouteLeaves *r=context;
    if(tag==0x34148){r->node=begin;r->node_end=end;r->nodes++;}
    if(tag==0x34149){r->segment=begin;r->segment_end=end;r->segments++;}
    if(tag==0x3414d){r->group=begin;r->group_end=end;r->groups++;}
    if(tag==0x3414c){r->outline=begin;r->outline_end=end;r->outlines++;}
    if(tag==0x3414a){r->region=begin;r->region_end=end;r->regions++;}
    return tag>>28==8;
}
static unsigned u16(const unsigned char *p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static float f32(const unsigned char *p){float v;memcpy(&v,p,4);return v;}
static uint32_t name_hash(const char *s){uint32_t h=0xffffffffu;while(*s)h=h*33u+(unsigned char)*s++;return h;}
static unsigned char *read_file(const char *path,long *size) {
    FILE *f=fopen(path,"rb");if(!f)return NULL;
    if(fseek(f,0,SEEK_END) || (*size=ftell(f))<=0 || fseek(f,0,SEEK_SET)){fclose(f);return NULL;}
    unsigned char *b=malloc((size_t)*size);
    if(!b || fread(b,1,(size_t)*size,f)!=(size_t)*size){free(b);fclose(f);return NULL;}
    fclose(f);return b;
}
static int place_auxiliary(const unsigned char *data,const RouteLeaves *r,const float (*points)[2],
        RrDriftRouteNode *nodes,int n,RrDriftRouteBounds *bounds,int m,
        RrDriftTrackerSegment *segments,RrDriftRouteBuffer *buffers,
        const RrDriftRouteConnection *connection,float manager_length,int loop,float start) {
    int count=connection->path.count;
    RrDriftRouteControls *selected=calloc((size_t)count,sizeof *selected);
    RrDriftRouteLink *order=calloc((size_t)count,sizeof *order);
    int ok=selected && order;
    for(int i=0;ok && i<count;i++) {
        int index=connection->path.segments[i],begin=bounds[index].start,end=bounds[index].end;
        const unsigned char *row=data+r->segment+220*index;
        order[i]=(RrDriftRouteLink){index,connection->path.directions[i]};
        selected[i].nodes=points+begin;selected[i].count=end-begin;selected[i].direction=order[i].direction;
        for(int k=0;k<2;k++) {
            selected[i].start[k]=f32(row+0x88+4*k);
            selected[i].end[k]=f32(row+0x90+4*k);
        }
        buffers[index].capacity=selected[i].count+2;
        buffers[index].controls=calloc((size_t)buffers[index].capacity,sizeof *buffers[index].controls);
        buffers[index].distances=calloc((size_t)buffers[index].capacity,sizeof *buffers[index].distances);
        ok=buffers[index].controls && buffers[index].distances;
    }
    float scale=0,end=0;
    if(ok)ok=rr_drift_route_place_aux(selected,order,count,points,nodes,n,bounds,segments,buffers,m,
                                      manager_length,loop,start,connection->end,&scale,&end) &&
             isfinite(scale) && isfinite(end);
    for(int i=0;i<count;i++) {
        int index=connection->path.segments[i];
        free(buffers[index].controls);free(buffers[index].distances);
        buffers[index]=(RrDriftRouteBuffer){0};segments[index]=(RrDriftTrackerSegment){0};bounds[index].active=0;
    }
    free(selected);free(order);return ok;
}
static int place(const unsigned char *data,const RouteLeaves *r,const float (*points)[2],
                 RrDriftRouteNode *nodes,int n,RrDriftRouteBounds *bounds,int m,
                 const RrDriftRouteSegment *graph,const RrDriftRouteLink *order,int count,
                 int loop,int event,int auxiliary,int *starts,int *connections,int *placements,
                 int *expanded,int *extra_paths,float *length_out,int *order_out,int *paths_out) {
    RrDriftRouteControls *selected=calloc((size_t)count,sizeof *selected);
    RrDriftTrackerSegment *segments=calloc((size_t)m,sizeof *segments);
    RrDriftRouteBuffer *buffers=calloc((size_t)m,sizeof *buffers);
    int ok=selected && segments && buffers;
    for(int i=0;ok && i<count;i++) {
        int index=order[i].segment,begin=bounds[index].start,end=bounds[index].end;
        const unsigned char *row=data+r->segment+220*index;
        selected[i].nodes=points+begin;selected[i].count=end-begin;selected[i].direction=order[i].direction;
        for(int k=0;k<2;k++) {
            selected[i].start[k]=f32(row+0x88+4*k);
            selected[i].end[k]=f32(row+0x90+4*k);
        }
        buffers[index].capacity=selected[i].count+2;
        buffers[index].controls=calloc((size_t)buffers[index].capacity,sizeof *buffers[index].controls);
        buffers[index].distances=calloc((size_t)buffers[index].capacity,sizeof *buffers[index].distances);
        ok=buffers[index].controls && buffers[index].distances;
    }
    float length=0;
    if(ok)ok=rr_drift_route_place_main(selected,order,count,loop,points,nodes,n,bounds,
                                       segments,buffers,m,&length) && isfinite(length) && length>0;
    RrDriftRouteAttachment *attachments=calloc((size_t)m,sizeof *attachments);
    if(!attachments)ok=0;
    for(int i=0;ok && i<count;i++) {
        int index=order[i].segment,direction=order[i].direction;
        int entry=direction?bounds[index].end-1:bounds[index].start;
        attachments[index]=(RrDriftRouteAttachment){1,direction,nodes[entry].route_position};
    }
    for(int i=0;ok && auxiliary && i<count;i++) {
        int index=order[i].segment,group=order[i].direction?0:1;
        for(int j=0;j<4;j++) {
            RrDriftRouteLink link=graph[index].links[group][j];
            if(link.segment<0 || link.segment>=m || attachments[link.segment].active)continue;
            const unsigned char *row=data+r->segment+220*link.segment;
            float endpoint[2]={f32(row+0x88+8*link.direction),f32(row+0x8c+8*link.direction)};
            RrDriftTracker tracker={.node=-1};RrDriftRouteConnection connection;
            if(!rr_drift_route_track(points,nodes,n,bounds,segments,m,endpoint,-1,length,loop,&tracker)){ok=0;break;}
            (*starts)++;
            if(rr_drift_route_find_connection(graph,attachments,m,link.segment,link.direction,
                                               (uint16_t)event,15,9999999.0f,
                                               tracker.route_position,length,loop,&connection)) {
                (*connections)++;
                if(place_auxiliary(data,r,points,nodes,n,bounds,m,segments,buffers,&connection,
                                   length,loop,tracker.route_position))(*placements)++;
            }
        }
    }
    if(ok && auxiliary) {
        RrDriftRouteControls *templates=calloc((size_t)m,sizeof *templates);
        RrDriftRouteLink all_order[RR_DRIFT_ROUTE_MAX_SELECTED];
        RrDriftAssembledPath paths[RR_DRIFT_ROUTE_MAX_PATHS]={{0}};
        int all_count=count,path_count=1;
        if(!templates || count>RR_DRIFT_ROUTE_MAX_SELECTED)ok=0;
        for(int i=0;ok && i<count;i++)all_order[i]=order[i];
        paths[0]=(RrDriftAssembledPath){0,count,0,length,1};
        for(int i=0;ok && i<m;i++) {
            int begin=bounds[i].start,end=bounds[i].end;
            const unsigned char *row=data+r->segment+220*i;
            templates[i].nodes=points+begin;templates[i].count=end-begin;
            for(int k=0;k<2;k++) {
                templates[i].start[k]=f32(row+0x88+4*k);
                templates[i].end[k]=f32(row+0x90+4*k);
            }
            if(!buffers[i].controls) {
                buffers[i].capacity=templates[i].count+2;
                buffers[i].controls=calloc((size_t)buffers[i].capacity,sizeof *buffers[i].controls);
                buffers[i].distances=calloc((size_t)buffers[i].capacity,sizeof *buffers[i].distances);
                ok=buffers[i].controls && buffers[i].distances;
            }
        }
        if(ok)ok=rr_drift_route_expand_aux(graph,templates,m,points,nodes,n,bounds,segments,buffers,
                attachments,(uint16_t)event,length,loop,all_order,&all_count,RR_DRIFT_ROUTE_MAX_SELECTED,
                paths,&path_count,RR_DRIFT_ROUTE_MAX_PATHS);
        if(ok){(*expanded)++;*extra_paths+=path_count-1;*order_out=all_count;*paths_out=path_count;}
        free(templates);
    } else if(ok) {(*expanded)++;*order_out=count;*paths_out=1;}
    if(ok)*length_out=length;
    free(attachments);
    if(buffers)for(int i=0;i<m;i++){free(buffers[i].controls);free(buffers[i].distances);}
    free(selected);free(segments);free(buffers);return ok;
}
static int assemble(const unsigned char *data,size_t data_size,const RouteLeaves *r,int event,
                    int n,int m,int groups,const unsigned char *active,int *starts,int *connections,int *placements,
                    int *expanded,int *extra_paths,int *runtime_routes,const unsigned char *markers,size_t marker_bytes) {
    const unsigned char *outline=NULL;
    for(long at=r->outline;at+272<=r->outline_end;at+=272)
        if(rr_drift_route_u16(data+at)==event){outline=data+at;break;}
    if(!outline || outline[2]<2 || outline[2]>33)return 0;
    RrDriftRouteNode *nodes=calloc((size_t)n,sizeof *nodes);
    RrDriftRouteBounds *bounds=calloc((size_t)m,sizeof *bounds);
    RrDriftRouteSegment *segments=calloc((size_t)m,sizeof *segments);
    uint16_t (*ids)[7]=calloc((size_t)m,sizeof *ids);
    float (*points)[2]=calloc((size_t)n,sizeof *points);
    int *owners=calloc((size_t)n,sizeof *owners);
    RrDriftRouteLink *selected=calloc((size_t)m,sizeof *selected);
    int ok=nodes && bounds && segments && ids && points && owners && selected;
    for(int i=0;ok && i<n;i++) {
        ok=rr_drift_route_decode_node(data+r->node+24*i,24,n,m,&nodes[i]);
        points[i][0]=nodes[i].position[0];points[i][1]=nodes[i].position[1];owners[i]=nodes[i].segment;
    }
    for(int i=0;ok && i<m;i++)
        ok=rr_drift_route_decode_segment(data+r->segment+220*i,220,m,n,active,groups,
                                          &segments[i],&bounds[i],ids[i]);
    float poly[33][2];int count=outline[2],selected_count=0;
    for(int i=0;i<count;i++) {
        poly[i][0]=f32(outline+8+8*i);poly[i][1]=f32(outline+12+8*i);
    }
    char name[64];snprintf(name,sizeof name,"BARRIERS_%d",event);uint32_t hashes[2]={name_hash(name),0};
    snprintf(name,sizeof name,"PLAYER_BARRIERS_%d",event);hashes[1]=name_hash(name);
    static int validated_invalid=0;
    if(!validated_invalid) {
        validated_invalid=1;
        RrDriftRoute *bad=rr_drift_route_create(data+r->node,(size_t)(r->node_end-r->node),data+r->segment,
                (size_t)(r->segment_end-r->segment),data+r->group,(size_t)(r->group_end-r->group),
                outline,271,(uint16_t)event,0,hashes,2);
        if(bad){rr_drift_route_destroy(bad);ok=0;}
        bad=rr_drift_route_create(data+r->node,(size_t)(r->node_end-r->node),data+r->segment,
                (size_t)(r->segment_end-r->segment),data+r->group,(size_t)(r->group_end-r->group),
                outline,272,(uint16_t)(event+1),0,hashes,2);
        if(bad){rr_drift_route_destroy(bad);ok=0;}
        if(rr_drift_route_update(NULL,poly[0],0))ok=0;
        size_t bytes=(size_t)(r->node_end-r->node);
        unsigned char *invalid=malloc(bytes);
        if(!invalid)ok=0;
        else {
            memcpy(invalid,data+r->node,bytes);invalid[8]=invalid[9]=255;
            bad=rr_drift_route_create(invalid,bytes,data+r->segment,(size_t)(r->segment_end-r->segment),
                    data+r->group,(size_t)(r->group_end-r->group),outline,272,(uint16_t)event,0,hashes,2);
            if(bad){rr_drift_route_destroy(bad);ok=0;}
            free(invalid);
        }
        rr_drift_route_destroy(NULL);
    }
    for(int reverse=0;ok && reverse<2;reverse++) {
        float expected_length=0;int expected_order=0,expected_paths=0;
        ok=rr_drift_route_select_outline((const float (*)[2])points,owners,n,bounds,segments,m,
                                         (const float (*)[2])poly,count,reverse,outline[3]!=0,
                                         (uint16_t)event,selected,&selected_count,m) && selected_count>0;
        if(ok)ok=place(data,r,(const float (*)[2])points,nodes,n,bounds,m,segments,selected,selected_count,
                       outline[3]!=0,event,outline[4]!=0,starts,connections,placements,expanded,extra_paths,
                       &expected_length,&expected_order,&expected_paths);
        RrDriftRoute *runtime=ok?rr_drift_route_create(data+r->node,(size_t)(r->node_end-r->node),
                data+r->segment,(size_t)(r->segment_end-r->segment),data+r->group,(size_t)(r->group_end-r->group),
                outline,272,(uint16_t)event,reverse,hashes,2):NULL;
        RrDriftRoute *package=ok?rr_drift_route_create_package(data,data_size,(uint16_t)event,reverse,hashes,2):NULL;
        const float origin[2]={0,0};
        const unsigned char *found_region=NULL;size_t raw_region=SIZE_MAX;
        if(ok)ok=runtime && package && package->order_count==runtime->order_count &&
                 package->path_count==runtime->path_count && fabsf(package->length-runtime->length)<.01f &&
                 !rr_drift_route_region(package,&found_region) &&
                 rr_drift_route_update(package,origin,0) && rr_drift_route_region(package,&found_region) &&
                 rr_drift_wrong_way_region(data+r->region,(size_t)(r->region_end-r->region),origin,&raw_region) &&
                 ((raw_region==SIZE_MAX && !found_region) ||
                  (raw_region!=SIZE_MAX && found_region &&
                   rr_drift_route_u32(found_region)==rr_drift_route_u32(data+r->region+raw_region))) &&
                 !rr_drift_route_create_package(data,7,(uint16_t)event,reverse,hashes,2) &&
                 !rr_drift_route_create_package(data,data_size,0,reverse,hashes,2) &&
                 runtime->order_count==expected_order && runtime->path_count==expected_paths &&
                 fabsf(runtime->length-expected_length)<.01f &&
                 rr_drift_route_update(runtime,origin,1000000000) && runtime->tracker_initialized &&
                 rr_drift_route_update(runtime,poly[reverse?count-1:0],0) &&
                 runtime->tracker.node>=0 && isfinite(runtime->tracker.progress);
        for(long at=r->region;ok && at+0x44<=r->region_end;) {
            const unsigned char *row=data+at;int length=(int16_t)rr_drift_route_u16(row+0x42);
            if(length<0x44 || length>r->region_end-at){ok=0;break;}
            if(rr_drift_route_u32(row)==3) {
                float center[2]={(rr_drift_route_f32(row+0x20)+rr_drift_route_f32(row+0x28))*.5f,
                                 (rr_drift_route_f32(row+0x24)+rr_drift_route_f32(row+0x2c))*.5f};
                ok=rr_drift_wrong_way_region(data+r->region,(size_t)(r->region_end-r->region),center,&raw_region) &&
                   rr_drift_route_update(package,center,0) && rr_drift_route_region(package,&found_region) &&
                   ((raw_region==SIZE_MAX && !found_region) ||
                    (raw_region!=SIZE_MAX && found_region &&
                     rr_drift_route_u32(found_region)==rr_drift_route_u32(data+r->region+raw_region)));
                break;
            }
            at+=length;
        }
        if(ok) {
            RrDriftRouteMarkers actual;
            if(!rr_drift_route_markers(runtime,markers,marker_bytes,(uint32_t)event,0,reverse,1,&actual) ||
               !isfinite(actual.start.percentage) || !isfinite(actual.finish.percentage))ok=0;
            RrDriftMarkerArray actual_array;RrDriftCrossingState actual_state={0};float actual_progress;
            if(ok && (!rr_drift_route_marker_array(&actual,reverse,1,&actual_array) ||
               !rr_drift_progress_step(&actual_state,actual_array.percentage,actual_array.count,
                   actual_array.start_index,actual_array.finish_index,actual.start.percentage-1,
                   actual.start.percentage+1,runtime->loop,runtime->length,10,&actual_progress) ||
               !isfinite(actual_progress)))ok=0;
            unsigned char marker[48]={0};uint32_t marker_hash=0x1234,slot=2,track=42;
            float z=1;RrDriftRouteMarkerResult result;int prior=runtime->tracker.node;
            memcpy(marker+8,&marker_hash,4);memcpy(marker+12,&slot,4);memcpy(marker+36,&track,4);
            memcpy(marker+16,poly[0],8);memcpy(marker+24,&z,4);
            ok=rr_drift_route_marker(runtime,marker,sizeof marker,marker_hash,track,slot,-1,&result) &&
               result.found && result.position[2]==1 && isfinite(result.percentage) && runtime->tracker.node==prior &&
               rr_drift_route_marker(runtime,NULL,0,marker_hash,track,slot,105,&result) &&
               !result.found && result.percentage==5 && result.position[0]==0 &&
               !rr_drift_route_marker(runtime,NULL,0,marker_hash,track,slot,-1,&result) &&
               !rr_drift_route_marker(runtime,marker,47,marker_hash,track,slot,5,&result);
            float invalid=NAN;memcpy(marker+16,&invalid,4);
            if(rr_drift_route_marker(runtime,marker,sizeof marker,marker_hash,track,slot,5,&result))ok=0;
            RrDriftRouteMarkers named;
            if(!rr_drift_route_markers(runtime,NULL,0,track,slot,0,1,&named) ||
               named.start.percentage!=5 || named.finish.percentage!=100 ||
               fabsf(named.split[0].percentage-36.35f)>.0001f ||
               fabsf(named.split[1].percentage-67.7f)>.0001f ||
               !rr_drift_route_markers(runtime,NULL,0,track,slot,0,0,&named) ||
               named.finish.percentage!=named.start.percentage ||
               named.split[0].percentage!=38 || named.split[1].percentage!=71)ok=0;
            unsigned char rows[96]={0};uint32_t backward=rr_drift_route_hash("BackwardFinishLine"),one=1;
            memcpy(rows+8,&backward,4);memcpy(rows+12,&one,4);memcpy(rows+36,&track,4);
            memcpy(rows+16,poly[0],8);
            memcpy(rows+48+8,&backward,4);memcpy(rows+48+12,&slot,4);memcpy(rows+48+36,&track,4);
            memcpy(rows+48+16,poly[count-1],8);
            if(backward!=name_hash("BackwardFinishLine") ||
               !rr_drift_route_markers(runtime,rows,sizeof rows,track,slot,1,1,&named) ||
               !named.finish.found || named.finish.position[0]!=poly[0][0] || named.finish.position[1]!=poly[0][1])ok=0;
            uint32_t forward=rr_drift_route_hash("ForwardStartLine");
            memcpy(rows+8,&forward,4);memcpy(rows+48+8,&forward,4);
            if(!rr_drift_route_markers(runtime,rows,sizeof rows,track,slot,0,0,&named) ||
               !named.start.found || named.start.position[0]!=poly[0][0] || named.start.position[1]!=poly[0][1])ok=0;
            backward=rr_drift_route_hash("BackwardStartLine");
            memcpy(rows+8,&backward,4);memcpy(rows+48+8,&backward,4);
            if(!rr_drift_route_markers(runtime,rows,sizeof rows,track,slot,1,0,&named) ||
               !named.start.found || named.start.position[0]!=poly[count-1][0] ||
               named.start.position[1]!=poly[count-1][1])ok=0;
            uint32_t split1=rr_drift_route_hash("SplitTimeBoundary1"),split2=rr_drift_route_hash("SplitTimeBoundary2");
            if(split1!=0xe5fae1cfu || split2!=0xe5fae1d0u)ok=0;
            memcpy(rows+8,&split1,4);memcpy(rows+48+8,&split2,4);
            if(!rr_drift_route_markers(runtime,rows,sizeof rows,track,0,0,0,&named) ||
               !named.split[0].found || !named.split[1].found ||
               named.split[0].position[0]!=poly[0][0] || named.split[1].position[0]!=poly[count-1][0] ||
               !rr_drift_route_markers(runtime,rows,sizeof rows,track,0,1,0,&named) ||
               named.split[0].position[0]!=poly[count-1][0] || named.split[1].position[0]!=poly[0][0])ok=0;
            uint32_t split3=rr_drift_route_hash("SplitTimeBoundary3");
            memcpy(rows+8,&split3,4);
            if(split3!=0xe5fae1d1u ||
               !rr_drift_route_markers(runtime,rows,sizeof rows,track,0,0,0,&named) ||
               !named.extra_split.found || named.extra_split.position[0]!=poly[0][0])ok=0;
            RrDriftRouteMarkers ordered={.start={.percentage=1},.finish={.percentage=5},
                .split={{.percentage=2},{.percentage=3}},.extra_split={.percentage=4,.found=1}};
            RrDriftMarkerArray array;
            if(!rr_drift_route_marker_array(&ordered,0,1,&array) || array.count!=5 ||
               array.start_index!=0 || array.finish_index!=4 || array.percentage[1]!=2 || array.percentage[3]!=4 ||
               !rr_drift_route_marker_array(&ordered,1,1,&array) || array.count!=5 ||
               array.percentage[1]!=4 || array.percentage[2]!=2 || array.finish_index!=4 ||
               !rr_drift_route_marker_array(&ordered,0,0,&array) || array.finish_index!=0 || array.count!=4)ok=0;
            ordered.extra_split.found=0;
            if(!rr_drift_route_marker_array(&ordered,1,1,&array) || array.count!=4 ||
               array.finish_index!=3 || array.percentage[1]!=2)ok=0;
        }
        if(ok)(*runtime_routes)++;
        rr_drift_route_destroy(package);
        rr_drift_route_destroy(runtime);
    }
    free(nodes);free(bounds);free(segments);free(ids);free(points);free(owners);free(selected);
    return ok;
}
static int check_file(const char *path,int *vectors,int *node_vectors,int *active_groups,int *tracker_vectors,int *routes,int *starts,int *connections,int *placements,int *expanded,int *extra_paths,int *runtime_routes,float *worst) {
    long size;unsigned char *b=read_file(path,&size);if(!b)return 1;
    RouteLeaves r={0};int failures=0;
    if(!asset_chunks_walk(b,0,size,visit,&r)){free(b);return 1;}
    if(!r.nodes && !r.segments){free(b);return 0;}
    if(r.nodes!=1 || r.segments!=1 || r.groups!=1 || r.outlines!=1 || r.regions!=1 || (r.outline_end-r.outline)%272 || (r.node_end-r.node)%24 ||
       (r.segment_end-r.segment)%220 || (r.group_end-r.group)%36){free(b);return 1;}
    const float origin[2]={0,0};size_t region_at;
    if(!rr_drift_wrong_way_region(b+r.region,(size_t)(r.region_end-r.region),origin,&region_at))failures++;
    int node_count=(int)((r.node_end-r.node)/24);
    int segment_count=(int)((r.segment_end-r.segment)/220),group_count=(int)((r.group_end-r.group)/36);
    unsigned char *active=calloc((size_t)group_count,1);
    if(group_count && !active){free(b);return 1;}
    const char *leaf=strrchr(path,'/');int event=0;char name[64];
    if(!leaf || sscanf(leaf+1,"Paths%d.bin",&event)!=1 || event<=0){free(active);free(b);return 1;}
    snprintf(name,sizeof name,"BARRIERS_%d",event);uint32_t hashes[2]={name_hash(name),0};
    snprintf(name,sizeof name,"PLAYER_BARRIERS_%d",event);hashes[1]=name_hash(name);
    if(!rr_drift_route_barriers(b+r.group,(size_t)(r.group_end-r.group),hashes,2,active,(size_t)group_count)) {
        free(active);free(b);return 1;
    }
    for(int i=0;i<group_count;i++)*active_groups+=active[i]!=0;
    char marker_path[1024];size_t prefix=(size_t)(leaf-path+1);long marker_size=0;
    unsigned char *marker_data=NULL;MarkerLeaf marker_leaf={0};
    if(prefix+sizeof "TrackPosMarkersAll.bin"<=sizeof marker_path) {
        memcpy(marker_path,path,prefix);strcpy(marker_path+prefix,"TrackPosMarkersAll.bin");
        marker_data=read_file(marker_path,&marker_size);
    }
    if(!marker_data || !asset_chunks_walk(marker_data,0,marker_size,visit_marker,&marker_leaf) ||
       marker_leaf.count!=1 || marker_leaf.end-marker_leaf.begin<8 ||
       (marker_leaf.end-marker_leaf.begin-8)%48) {
        fprintf(stderr,"drift route: invalid marker file for %s\n",path);failures++;
    } else if(!assemble(b,(size_t)size,&r,event,node_count,segment_count,group_count,active,starts,connections,placements,expanded,extra_paths,runtime_routes,
                        marker_data+marker_leaf.begin+8,(size_t)(marker_leaf.end-marker_leaf.begin-8))) {
        fprintf(stderr,"drift route: cannot assemble %s\n",path);failures++;
    } else (*routes)++;
    free(marker_data);
    for(int i=0;i<node_count;i++) {
        RrDriftRouteNode decoded;
        if(!rr_drift_route_decode_node(b+r.node+24*i,24,node_count,segment_count,&decoded))failures++;
        (*node_vectors)++;
    }
    for(long off=r.segment;off<r.segment_end;off+=220) {
        RrDriftRouteSegment decoded;RrDriftRouteBounds bounds;uint16_t ids[7];
        if(!rr_drift_route_decode_segment(b+off,220,segment_count,node_count,active,group_count,&decoded,&bounds,ids)) {
            fprintf(stderr,"drift route: invalid segment in %s\n",path);failures++;continue;
        }
        if(decoded.barrier_blocked){fprintf(stderr,"drift route: unexpected event barrier in %s\n",path);failures++;}
        int begin=(int)u16(b+off+28),end=(int)u16(b+off+30),n=end-begin;
        if(begin<0 || n<2 || end>node_count || n>4096){failures++;continue;}
        float (*nodes)[2]=malloc((size_t)n*sizeof *nodes),(*controls)[2]=malloc((size_t)(n+2)*sizeof *controls);
        float *distances=malloc((size_t)(n+2)*sizeof *distances);
        if(!nodes || !controls || !distances){free(nodes);free(controls);free(distances);failures++;break;}
        for(int i=0;i<n;i++){nodes[i][0]=f32(b+r.node+24*(begin+i));nodes[i][1]=f32(b+r.node+24*(begin+i)+4);}
        float start[2]={f32(b+off+0x88),f32(b+off+0x8c)},end_pos[2]={f32(b+off+0x90),f32(b+off+0x94)};
        float expected=f32(b+off+0x64);
        int ok=rr_drift_route_prepare((const float (*)[2])nodes,n,start,end_pos,NULL,NULL,controls,n+2) &&
            rr_drift_route_distances((const float (*)[2])controls,n+2,16,distances);
        float error=ok?fabsf((distances[n]-distances[1])-expected):INFINITY;
        if(ok && distances[n]>distances[1]) {
            RrDriftRouteNode *local=calloc((size_t)n,sizeof *local);
            if(!local){free(nodes);free(controls);free(distances);failures++;break;}
            for(int i=0;i<n;i++) {
                local[i].segment=0;local[i].lower_gate=255;
                for(int j=0;j<3;j++)local[i].links[j]=-1;
            }
            RrDriftRouteBounds one=bounds;one.start=0;one.end=n;one.active=1;
            RrDriftTrackerSegment prepared={(const float (*)[2])controls,distances,n+2,0,1};
            RrDriftTracker tracker={.node=-1};int middle=n/2;
            if(!rr_drift_route_track((const float (*)[2])nodes,local,n,&one,&prepared,1,
                                     nodes[middle],middle,distances[n]-distances[1],0,&tracker) ||
               hypotf(tracker.projected[0]-nodes[middle][0],tracker.projected[1]-nodes[middle][1])>.01f) {
                fprintf(stderr,"drift route: tracker mismatch in %s segment %ld\n",path,(off-r.segment)/220);
                failures++;
            }
            (*tracker_vectors)++;
            free(local);
        }
        if(!isfinite(error) || error>=.01f){fprintf(stderr,"drift route: %s segment %ld error %.6f\n",path,(off-r.segment)/220,error);failures++;}
        if(error>*worst)*worst=error;
        (*vectors)++;free(nodes);free(controls);free(distances);
    }
    free(active);free(b);return failures;
}
int main(int argc,char **argv) {
    const char *root=argc>1?argv[1]:"data";char tracks[1024];
    if(snprintf(tracks,sizeof tracks,"%s/TRACKS",root)>=(int)sizeof tracks)return 1;
    DIR *dirs=opendir(tracks);if(!dirs){fprintf(stderr,"drift route: cannot open %s\n",tracks);return 1;}
    struct dirent *d;int vectors=0,node_vectors=0,active_groups=0,tracker_vectors=0,routes=0,starts=0,connections=0,placements=0,expanded=0,extra_paths=0,runtime_routes=0,failures=0;float worst=0;
    while((d=readdir(dirs))) {
        if(strncmp(d->d_name,"ROUTES",6))continue;
        char dirpath[1024];if(snprintf(dirpath,sizeof dirpath,"%s/%s",tracks,d->d_name)>=(int)sizeof dirpath){failures++;continue;}
        DIR *files=opendir(dirpath);if(!files){failures++;continue;}
        struct dirent *f;
        while((f=readdir(files))) {
            size_t len=strlen(f->d_name);
            if(strncmp(f->d_name,"Paths",5) || len<9 || strcmp(f->d_name+len-4,".bin"))continue;
            char path[1024];if(snprintf(path,sizeof path,"%s/%s",dirpath,f->d_name)>=(int)sizeof path){failures++;continue;}
            failures+=check_file(path,&vectors,&node_vectors,&active_groups,&tracker_vectors,&routes,&starts,&connections,&placements,&expanded,&extra_paths,&runtime_routes,&worst);
        }
        closedir(files);
    }
    closedir(dirs);
    if(vectors!=2923){fprintf(stderr,"drift route: expected 2923 vectors, got %d\n",vectors);failures++;}
    if(node_vectors!=18064 || active_groups!=3763){fprintf(stderr,"drift route: got %d nodes and %d active groups\n",node_vectors,active_groups);failures++;}
    if(tracker_vectors!=2923){fprintf(stderr,"drift route: got %d tracker vectors\n",tracker_vectors);failures++;}
    if(routes!=105){fprintf(stderr,"drift route: assembled %d routes\n",routes);failures++;}
    if(starts!=284 || connections!=284){fprintf(stderr,"drift route: found %d/%d auxiliary connections\n",connections,starts);failures++;}
    if(placements!=284){fprintf(stderr,"drift route: placed %d auxiliary paths\n",placements);failures++;}
    if(expanded!=210 || extra_paths!=332){fprintf(stderr,"drift route: expanded %d routes with %d added paths\n",expanded,extra_paths);failures++;}
    if(runtime_routes!=210){fprintf(stderr,"drift route: built %d runtime routes\n",runtime_routes);failures++;}
    printf("drift route source: %d segments, %d nodes, %d active groups, %d tracker vectors, %d routes, %d/%d auxiliary connections, %d placements, %d expansions, %d added paths, %d runtime routes, %d failures, max error %.6f m\n",vectors,node_vectors,active_groups,tracker_vectors,routes,connections,starts,placements,expanded,extra_paths,runtime_routes,failures,worst);
    return failures?1:0;
}
