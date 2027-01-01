/* Source-traced route primitives used by drift scoring. */
#ifndef OPENUG2_DRIFT_ROUTE_H
#define OPENUG2_DRIFT_ROUTE_H
#include <math.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Segment event filter at 0x5d4f60. Both counts refer to the same ID list;
 * a nonempty allowlist takes precedence over a denylist. */
static inline int rr_drift_route_segment_allowed(const uint16_t *ids,unsigned allow,
        unsigned deny,uint16_t event_id) {
    unsigned n=allow?allow:deny;
    if(n && !ids)return 0;
    for(unsigned i=0;i<n;i++)if(ids[i]==event_id)return allow!=0;
    return allow==0;
}
enum { RR_DRIFT_ROUTE_KEEP, RR_DRIFT_ROUTE_LINKS, RR_DRIFT_ROUTE_SEARCH };
/* Node +0x0a/+0x0b gates at 0x5d9f06; distance is to its adjacent interval. */
static inline int rr_drift_route_alternative(float distance,uint8_t lower,uint8_t upper) {
    if(lower==255 || !isfinite(distance) || distance<0)return RR_DRIFT_ROUTE_KEEP;
    if(distance*2>=upper)return RR_DRIFT_ROUTE_SEARCH;
    return distance*2>=lower?RR_DRIFT_ROUTE_LINKS:RR_DRIFT_ROUTE_KEEP;
}
/* Candidate cost at 0x5d9f6b/0x5da046; caller supplies wrapped route delta. */
static inline float rr_drift_route_alternative_cost(float distance,float route_delta) {
    return distance+1+fmaxf(0,(fabsf(route_delta)-40)*.25f);
}
/* 0x5d5cd0 reads the wrap threshold and length independently. */
static inline float rr_drift_route_delta_with_half(float a,float b,float length,float half,int loop) {
    float delta=a-b;
    if(loop) {
        if(delta < -half)delta+=length;
        else if(delta > half)delta-=length;
    }
    return delta;
}
static inline float rr_drift_route_delta(float a,float b,float length,int loop) {
    return rr_drift_route_delta_with_half(a,b,length,length*.5f,loop);
}
typedef struct { int node,valid; float distance,position; uint8_t lower_gate; } RrDriftRouteCandidate;
/* Compare prepared alternatives in encounter order as in 0x5d9f6b/0x5da046. */
static inline RrDriftRouteCandidate rr_drift_route_choose_candidate(RrDriftRouteCandidate best,
        const RrDriftRouteCandidate *candidates,int count,float length,int loop) {
    for(int i=0;i<count;i++) {
        RrDriftRouteCandidate c=candidates[i];
        if(!c.valid || c.lower_gate==255)continue;
        float delta=rr_drift_route_delta(best.position,c.position,length,loop);
        float cost=rr_drift_route_alternative_cost(c.distance,delta);
        if(cost<best.distance){c.distance=cost;best=c;}
    }
    return best;
}
/* XY interval distance and nearest endpoint from 0x5d4e30. */
static inline float rr_drift_route_interval(const float a[2],const float b[2],
        const float query[2],int *endpoint) {
    float dx=b[0]-a[0],dy=b[1]-a[1];
    float qx=query[0]-a[0],qy=query[1]-a[1];
    float before=qx*dx+qy*dy,after=dx*dx+dy*dy-before;
    if(before<=0){*endpoint=0;return hypotf(qx,qy);}
    if(after<=0){*endpoint=1;return hypotf(query[0]-b[0],query[1]-b[1]);}
    *endpoint=before>after;
    return fabsf(qx*dy-qy*dx)/hypotf(dx,dy);
}
/* Local node refinement at 0x5d5a00; end is exclusive. */
static inline int rr_drift_route_nearest_node(const float (*points)[2],int start,int end,
        int current,const float query[2],int *selected,float *distance) {
    if(!points || !query || !selected || !distance || start<0 || end-start<2 ||
       current<start || current>=end)return 0;
    float best=9999999.0f;int node=-1,endpoint;
    if(current>start) {
        float prior=rr_drift_route_interval(points[current-1],points[current],query,&endpoint);
        if(prior<best){best=prior;node=current-1+endpoint;}
    }
    if(current+1<end) {
        float next=rr_drift_route_interval(points[current],points[current+1],query,&endpoint);
        if(next<best){best=next;node=current+endpoint;}
    }
    *selected=node;*distance=best;return node>=0;
}
typedef struct { int start,end,active; float minimum[2],maximum[2]; } RrDriftRouteBounds;
/* Position-change gate at 0x5da330 and cached-node refresh at 0x5d9e73. */
static inline int rr_drift_route_update_due(const float current[2],const float previous[2],float threshold) {
    return fabsf(current[0]-previous[0])+fabsf(current[1]-previous[1])>=threshold;
}
static inline int rr_drift_route_reacquire(const float current[2],const float previous[2],int cached) {
    return !cached || hypotf(current[0]-previous[0],current[1]-previous[1])>128;
}
/* Active-route branch of 0x5d57a0, with caller-supplied selected segments in
 * retail order. The first encountered node in an intersecting box establishes the best
 * distance even when it exceeds the initial search radius. */
static inline int rr_drift_route_nearest_active(const float (*points)[2],int point_count,
        const RrDriftRouteBounds *segments,int segment_count,const float query[2],float radius,
        int *selected,float *distance) {
    if(!points || point_count<=0 || !segments || segment_count<0 || !query || !selected ||
       !distance || !isfinite(radius) || !isfinite(query[0]) || !isfinite(query[1]))return 0;
    float best=radius==-1?100000000.0f:radius;int node=-1;
    for(int s=0;s<segment_count;s++) {
        const RrDriftRouteBounds *segment=&segments[s];
        if(!segment->active || segment->start<0 || segment->end>point_count ||
           segment->start>=segment->end)continue;
        if(query[0]<segment->minimum[0]-best || query[0]>segment->maximum[0]+best ||
           query[1]<segment->minimum[1]-best || query[1]>segment->maximum[1]+best)continue;
        for(int i=segment->start;i<segment->end;i++) {
            float d=hypotf(points[i][0]-query[0],points[i][1]-query[1]);
            if(node<0 || d<best){best=d;node=i;}
        }
    }
    if(node<0)return 0;
    *selected=node;*distance=best;return 1;
}
enum { RR_DRIFT_ROUTE_MAX_SEGMENTS=16 };
typedef struct { int segment,direction; } RrDriftRouteLink;
typedef struct {
    float cost;
    const uint16_t *event_ids;
    unsigned allow_count,deny_count;
    int barrier_blocked;
    RrDriftRouteLink links[2][4]; /* absent links use segment -1 */
} RrDriftRouteSegment;
static inline uint16_t rr_drift_route_u16(const unsigned char *p) {
    return (uint16_t)((unsigned)p[0]|(unsigned)p[1]<<8);
}
static inline uint32_t rr_drift_route_u32(const unsigned char *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
/* Clear and set 0x3414d active bytes as in 0x5d4fe0/0x5d5010. */
static inline int rr_drift_route_barriers(const unsigned char *rows,size_t bytes,
        const uint32_t *hashes,size_t hash_count,unsigned char *active,size_t capacity) {
    if(!rows || bytes%36 || bytes/36>capacity || (hash_count && !hashes) ||
       (bytes && !active))return 0;
    size_t count=bytes/36;
    for(size_t i=0;i<count;i++)if(rows[36*i+0x11]>4)return 0;
    for(size_t i=0;i<count;i++) {
        const unsigned char *row=rows+36*i;active[i]=0;
        for(unsigned j=0;j<row[0x11];j++)for(size_t k=0;k<hash_count;k++)
            if(rr_drift_route_u32(row+0x14+4*j)==hashes[k])active[i]=1;
    }
    return 1;
}
static inline float rr_drift_route_f32(const unsigned char *p) {
    float v;memcpy(&v,p,sizeof v);return v;
}
typedef struct { uint32_t hash,slot,track; float position[3]; } RrDriftRouteMarker;
/* Rows exclude the chunk's leading filler; selector 0 retains the first
 * name/track match, otherwise the last matching slot wins if present. */
static inline int rr_drift_marker_select(const unsigned char *rows,size_t bytes,uint32_t hash,
        uint32_t track,uint32_t selector,RrDriftRouteMarker *out) {
    if(!rows || bytes%48 || !out || sizeof(float)!=4)return 0;
    const unsigned char *chosen=NULL;
    for(size_t i=0;i<bytes/48;i++) {
        const unsigned char *row=rows+48*i;
        if(rr_drift_route_u32(row+8)!=hash || (track && rr_drift_route_u32(row+36)!=track))continue;
        if(!chosen || (selector && rr_drift_route_u32(row+12)==selector))chosen=row;
    }
    if(!chosen)return 0;
    RrDriftRouteMarker m={0};m.hash=hash;m.slot=rr_drift_route_u32(chosen+12);m.track=rr_drift_route_u32(chosen+36);
    for(int i=0;i<3;i++){m.position[i]=rr_drift_route_f32(chosen+16+4*i);if(!isfinite(m.position[i]))return 0;}
    *out=m;return 1;
}
typedef struct {
    float position[2],route_position;
    int segment,links[3];
    uint8_t lower_gate,upper_gate;
} RrDriftRouteNode;

/* Local and alternate node selection in 0x5d9ef3-0x5da0b3. The caller
 * supplies the initial cached node, prepared-segment flags and positions. */
static inline int rr_drift_route_refine(const float (*points)[2],const RrDriftRouteNode *nodes,
        int node_count,const RrDriftRouteBounds *segments,int segment_count,
        const float query[2],int initial,float length,int loop,RrDriftRouteCandidate *out) {
    if(!points || !nodes || node_count<=0 || !segments || segment_count<=0 || !query ||
       !out || initial<0 || initial>=node_count || !isfinite(length) || length<0 ||
       !isfinite(query[0]) || !isfinite(query[1]))return 0;
    int segment=nodes[initial].segment,selected;float distance;
    if(segment<0 || segment>=segment_count || !segments[segment].active ||
       segments[segment].start<0 || segments[segment].end<segments[segment].start || segments[segment].end>node_count ||
       !rr_drift_route_nearest_node(points,segments[segment].start,segments[segment].end,
                                    initial,query,&selected,&distance))return 0;
    RrDriftRouteCandidate best={selected,1,distance,nodes[selected].route_position,
                                nodes[selected].lower_gate};
    int action=rr_drift_route_alternative(distance,nodes[selected].lower_gate,nodes[selected].upper_gate);
    int nearest=-1;float unused;
    if(action==RR_DRIFT_ROUTE_SEARCH &&
       !rr_drift_route_nearest_active(points,node_count,segments,segment_count,query,128,&nearest,&unused))
        action=RR_DRIFT_ROUTE_KEEP;
    int count=action==RR_DRIFT_ROUTE_LINKS?3:action==RR_DRIFT_ROUTE_SEARCH?1:0;
    for(int i=0;i<count;i++) {
        int candidate=action==RR_DRIFT_ROUTE_SEARCH?nearest:nodes[best.node].links[i];
        if(candidate<0 || candidate>=node_count ||
           (action==RR_DRIFT_ROUTE_SEARCH && nodes[candidate].lower_gate==255))continue;
        segment=nodes[candidate].segment;
        if(segment<0 || segment>=segment_count || !segments[segment].active ||
           segments[segment].start<0 || segments[segment].end<segments[segment].start || segments[segment].end>node_count ||
           !rr_drift_route_nearest_node(points,segments[segment].start,segments[segment].end,
                                        candidate,query,&selected,&distance) ||
           nodes[selected].lower_gate==255)continue;
        RrDriftRouteCandidate c={selected,1,distance,nodes[selected].route_position,
                                 nodes[selected].lower_gate};
        best=rr_drift_route_choose_candidate(best,&c,1,length,loop);
    }
    *out=best;return 1;
}
/* Decode a 0x34148 node; route_position is rewritten during retail setup. */
static inline int rr_drift_route_decode_node(const unsigned char *row,size_t row_size,
        int node_count,int segment_count,RrDriftRouteNode *out) {
    if(!row || row_size<24 || sizeof(float)!=4 || node_count<=0 || segment_count<=0 || !out)return 0;
    RrDriftRouteNode n={0};
    n.position[0]=rr_drift_route_f32(row);n.position[1]=rr_drift_route_f32(row+4);
    n.segment=rr_drift_route_u16(row+8);n.lower_gate=row[10];n.upper_gate=row[11];
    n.route_position=rr_drift_route_f32(row+20);
    if(n.segment>=segment_count || !isfinite(n.position[0]) || !isfinite(n.position[1]) ||
       !isfinite(n.route_position))return 0;
    for(int i=0;i<3;i++) {
        n.links[i]=(int16_t)rr_drift_route_u16(row+12+2*i);
        if(n.links[i] < -1 || n.links[i]>=node_count)return 0;
    }
    *out=n;return 1;
}
/* Decode one 0x34149 record. barrier_active is the caller's 0x3414d state;
 * ids is caller-owned storage and must outlive the decoded segment. */
static inline int rr_drift_route_decode_segment(const unsigned char *row,size_t row_size,int segment_count,
        int node_count,const unsigned char *barrier_active,int barrier_count,
        RrDriftRouteSegment *out,RrDriftRouteBounds *bounds,uint16_t ids[7]) {
    if(!row || row_size<220 || sizeof(float)!=4 || segment_count<=0 || node_count<=0 ||
       barrier_count<0 || !out || !bounds || !ids)return 0;
    RrDriftRouteSegment s={0};RrDriftRouteBounds b={0};uint16_t event_ids[7]={0};
    b.start=rr_drift_route_u16(row+0x1c);b.end=rr_drift_route_u16(row+0x1e);
    if(b.start>=b.end || b.end>node_count || b.end-b.start!=rr_drift_route_u16(row+0x20))return 0;
    for(int k=0;k<2;k++) {
        b.minimum[k]=rr_drift_route_f32(row+0x98+4*k);
        b.maximum[k]=rr_drift_route_f32(row+0xa0+4*k);
        if(!isfinite(b.minimum[k]) || !isfinite(b.maximum[k]) || b.minimum[k]>b.maximum[k])return 0;
    }
    s.cost=rr_drift_route_f32(row+0x64);
    if(!isfinite(s.cost) || s.cost<0)return 0;
    for(int g=0;g<2;g++) {
        unsigned n=row[0x22+g];if(n>4)return 0;
        for(int i=0;i<4;i++) {
            s.links[g][i].segment=-1;
            if((unsigned)i<n) {
                const unsigned char *link=row+0x24+g*0x20+i*8;
                int target=rr_drift_route_u16(link),direction=link[2];
                if(target>=segment_count || direction>1)return 0;
                s.links[g][i]=(RrDriftRouteLink){target,direction};
            }
        }
    }
    s.allow_count=row[0xac];s.deny_count=row[0xad];
    if(s.allow_count>7 || s.deny_count>7)return 0;
    unsigned n=s.allow_count?s.allow_count:s.deny_count;
    for(unsigned i=0;i<n;i++)event_ids[i]=rr_drift_route_u16(row+0xae + 2*i);
    int refs=(int16_t)rr_drift_route_u16(row+0xbc);
    if(refs<0 || refs>15 || (refs && !barrier_active))return 0;
    for(int i=0;i<refs;i++) {
        int index=(int16_t)rr_drift_route_u16(row+0xbe + 2*i);
        if(index<0 || index>=barrier_count)return 0;
        if(barrier_active[index])s.barrier_blocked=1;
    }
    memcpy(ids,event_ids,sizeof event_ids);s.event_ids=ids;*out=s;*bounds=b;return 1;
}
typedef struct {
    int segments[RR_DRIFT_ROUTE_MAX_SEGMENTS];
    int directions[RR_DRIFT_ROUTE_MAX_SEGMENTS];
    int count;
    float cost;
} RrDriftRoutePath;
/* Outline pair ordering in 0x5e5c2e: reverse traversal starts with the
 * final point and walks back, regardless of the loop flag. */
static inline int rr_drift_route_outline_pair(int count,int reverse,int pair,int *first,int *second) {
    if(count<2 || pair<0 || pair>=count-1 || !first || !second)return 0;
    *first=reverse?count-1-pair:pair;
    *second=reverse?count-2-pair:pair+1;
    return 1;
}
/* Initial direction in 0x5e5c9e: normalize the outline and node edges,
 * substituting (1,0) for a zero vector, then test their dot product. */
static inline int rr_drift_route_initial_direction(const float outline_a[2],const float outline_b[2],
        const float (*nodes)[2],int count,int nearest,int *direction) {
    if(!outline_a || !outline_b || !nodes || count<2 || nearest<0 || nearest>=count || !direction)return 0;
    float a[2],b[2];
    int from=nearest==count-1?nearest-1:nearest;
    for(int k=0;k<2;k++) {
        a[k]=outline_b[k]-outline_a[k];b[k]=nodes[from+1][k]-nodes[from][k];
        if(!isfinite(a[k]) || !isfinite(b[k]))return 0;
    }
    float al=hypotf(a[0],a[1]),bl=hypotf(b[0],b[1]);
    if(!isfinite(al) || !isfinite(bl))return 0;
    if(al==0){a[0]=1;a[1]=0;}else {a[0]/=al;a[1]/=al;}
    if(bl==0){b[0]=1;b[1]=0;}else {b[0]/=bl;b[1]/=bl;}
    *direction=a[0]*b[0]+a[1]*b[1]>0?0:1;
    return 1;
}
typedef struct {
    const RrDriftRouteSegment *segments;
    int count,target,max_depth,found;
    uint16_t event_id;
    RrDriftRoutePath current,best;
} RrDriftRouteSearch;
/* Target-segment branch of 0x5d53d0: caller supplies resolved links and the
 * current barrier state; equal-cost paths retain the first one encountered. */
static inline void rr_drift_route_visit(RrDriftRouteSearch *s,int index,int direction,int depth) {
    if(index<0 || index>=s->count || s->current.count>=RR_DRIFT_ROUTE_MAX_SEGMENTS)return;
    const RrDriftRouteSegment *seg=&s->segments[index];
    if(seg->barrier_blocked || !isfinite(seg->cost) || seg->cost<0 ||
       !rr_drift_route_segment_allowed(seg->event_ids,seg->allow_count,seg->deny_count,s->event_id))return;
    for(int i=0;i<s->current.count;i++)if(s->current.segments[i]==index && index!=s->target)return;
    float previous_cost=s->current.cost,cost=previous_cost+seg->cost;
    /* Retail accepts the target before testing the non-target cost bound. */
    if(!isfinite(cost) || (index!=s->target && cost>s->best.cost))return;
    int at=s->current.count++;
    s->current.segments[at]=index;s->current.directions[at]=!!direction;s->current.cost=cost;
    if(index==s->target) {
        if(!s->found || cost<s->best.cost){s->best=s->current;s->found=1;}
    } else if(depth<s->max_depth) {
        int group=direction?0:1;
        for(int i=0;i<4;i++)rr_drift_route_visit(s,seg->links[group][i].segment,
                                                 seg->links[group][i].direction,depth+1);
    }
    s->current.count=at;s->current.cost=previous_cost;
}
static inline int rr_drift_route_find_path(const RrDriftRouteSegment *segments,int count,
        int start,int direction,int target,uint16_t event_id,int max_depth,float max_cost,
        RrDriftRoutePath *out) {
    if(!segments || count<=0 || !out || start<0 || start>=count || target<0 || target>=count ||
       max_depth<0 || !isfinite(max_cost))return 0;
    RrDriftRouteSearch s={0};s.segments=segments;s.count=count;s.target=target;
    s.event_id=event_id;s.max_depth=max_depth;s.best.cost=max_cost;
    rr_drift_route_visit(&s,start,direction,0);
    if(!s.found)return 0;
    *out=s.best;return 1;
}
typedef struct { int active,direction; float entry; } RrDriftRouteAttachment;
typedef struct { RrDriftRoutePath path; float end; } RrDriftRouteConnection;
typedef struct {
    const RrDriftRouteSegment *segments;
    const RrDriftRouteAttachment *attachments;
    int count,max_depth,loop,found;
    uint16_t event_id;
    float start,length;
    RrDriftRoutePath current;
    RrDriftRouteConnection best;
} RrDriftConnectionSearch;
/* Null-target branch of 0x5d53d0: reach a compatible prepared segment. */
static inline void rr_drift_connection_visit(RrDriftConnectionSearch *s,int index,int direction,int depth) {
    if(index<0 || index>=s->count || (direction!=0 && direction!=1) ||
       s->current.count>=RR_DRIFT_ROUTE_MAX_SEGMENTS)return;
    const RrDriftRouteSegment *seg=&s->segments[index];
    if(seg->barrier_blocked || !isfinite(seg->cost) || seg->cost<0 ||
       !rr_drift_route_segment_allowed(seg->event_ids,seg->allow_count,seg->deny_count,s->event_id))return;
    for(int i=0;i<s->current.count;i++)if(s->current.segments[i]==index)return;
    const RrDriftRouteAttachment *attachment=&s->attachments[index];
    if(attachment->active) {
        if(attachment->direction!=direction || !isfinite(attachment->entry) || s->current.cost<=0)return;
        float end=attachment->entry;
        if(end==0) {if(!s->loop)return;end=s->length;}
        if(end<s->start || (end-s->start)/(double)s->current.cost<.5)return;
        if(!s->found || s->current.cost<s->best.path.cost) {
            s->best.path=s->current;s->best.end=end;s->found=1;
        }
        return;
    }
    float cost=s->current.cost+seg->cost;
    if(!isfinite(cost) || cost>s->best.path.cost)return;
    int at=s->current.count++;
    float previous=s->current.cost;
    s->current.segments[at]=index;s->current.directions[at]=direction;s->current.cost=cost;
    if(depth<s->max_depth) {
        int group=direction?0:1;
        for(int i=0;i<4;i++)rr_drift_connection_visit(s,seg->links[group][i].segment,
                                                       seg->links[group][i].direction,depth+1);
    }
    s->current.count=at;s->current.cost=previous;
}
static inline int rr_drift_route_find_connection(const RrDriftRouteSegment *segments,
        const RrDriftRouteAttachment *attachments,int count,int start_segment,int direction,
        uint16_t event_id,int max_depth,float max_cost,float start,float length,int loop,
        RrDriftRouteConnection *out) {
    if(!segments || !attachments || count<=0 || start_segment<0 || start_segment>=count ||
       (direction!=0 && direction!=1) || max_depth<0 || !isfinite(max_cost) || max_cost<0 ||
       !isfinite(start) || !isfinite(length) || length<=0 || !out)return 0;
    RrDriftConnectionSearch s={0};s.segments=segments;s.attachments=attachments;s.count=count;
    s.event_id=event_id;s.max_depth=max_depth;s.loop=loop;s.start=start;s.length=length;
    s.best.path.cost=max_cost;
    rr_drift_connection_visit(&s,start_segment,direction,0);
    if(!s.found)return 0;
    *out=s.best;return 1;
}
/* Append a path to the current route at 0x5e5e04. The last selected segment
 * and, on loops, the first are skipped; any other repeated segment fails.
 * As in retail, a failure can leave earlier entries from this path appended. */
static inline int rr_drift_route_append_path(RrDriftRouteLink *selected,int *count,int capacity,
        int loop,const RrDriftRoutePath *path) {
    if(!selected || !count || !path || capacity<0 || *count<0 || *count>capacity ||
       path->count<0 || path->count>RR_DRIFT_ROUTE_MAX_SEGMENTS)return 0;
    for(int i=0;i<path->count;i++) {
        int segment=path->segments[i],direction=path->directions[i];
        if(segment<0 || (direction!=0 && direction!=1))return 0;
        if((*count>0 && selected[*count-1].segment==segment) ||
           (loop && *count>0 && selected[0].segment==segment))continue;
        for(int j=0;j<*count;j++)if(selected[j].segment==segment)return 0;
        if(*count==capacity)return 0;
        selected[(*count)++]=(RrDriftRouteLink){segment,direction};
    }
    return 1;
}

/* Select the main route through the outline's successive pairs (0x5e5bb0).
 * Node owners and graph links are supplied from the decoded route records.
 * As with the underlying append, failure can leave a partial selection. */
static inline int rr_drift_route_select_outline(const float (*points)[2],const int *owners,int point_count,
        const RrDriftRouteBounds *bounds,const RrDriftRouteSegment *segments,int segment_count,
        const float (*outline)[2],int outline_count,int reverse,int loop,uint16_t event_id,
        RrDriftRouteLink *selected,int *selected_count,int capacity) {
    if(!points || !owners || point_count<=0 || !bounds || !segments || segment_count<=0 ||
       !outline || outline_count<2 || !selected || !selected_count || capacity<=0)return 0;
    *selected_count=0;
    for(int pair=0;pair<outline_count-1;pair++) {
        int first,second,nearest[2]={-1,-1};
        if(!rr_drift_route_outline_pair(outline_count,reverse,pair,&first,&second))return 0;
        const float *query[2]={outline[first],outline[second]};
        for(int q=0;q<2;q++) {
            float best=100000000.0f;
            for(int s=0;s<segment_count;s++) {
                RrDriftRouteBounds b=bounds[s];
                b.active=1;
                int candidate;float distance;
                if(rr_drift_route_nearest_active(points,point_count,&b,1,query[q],best,&candidate,&distance) &&
                   (nearest[q]<0 || distance<best)) {
                    nearest[q]=candidate;best=distance;
                }
            }
            if(nearest[q]<0 || owners[nearest[q]]<0 || owners[nearest[q]]>=segment_count)return 0;
        }
        int start=owners[nearest[0]],target=owners[nearest[1]],direction;
        if(pair==0) {
            int begin=bounds[start].start,end=bounds[start].end;
            if(begin<0 || end>point_count || end-begin<2 || nearest[0]<begin || nearest[0]>=end ||
               !rr_drift_route_initial_direction(query[0],query[1],points+begin,end-begin,nearest[0]-begin,&direction))return 0;
        } else {
            if(*selected_count==0)return 0;
            direction=selected[*selected_count-1].direction;
        }
        RrDriftRoutePath path;
        if(!rr_drift_route_find_path(segments,segment_count,start,direction,target,event_id,10,9999999.0f,&path) ||
           !rr_drift_route_append_path(selected,selected_count,capacity,loop,&path))return 0;
    }
    return 1;
}

/* Geometric tail of 0x600710, after route/region selection. Angles are
 * unsigned 16-bit turns; the caller must supply the route direction and the
 * vehicle heading and motion directions from the same tracking state. */
static inline int rr_drift_wrong_way_geometry(uint16_t route,uint16_t heading,
        uint16_t motion,float forward_mph,int vehicle_state,int previous) {
    unsigned h=(uint16_t)(route-heading),m=(uint16_t)(route-motion);
    if(h>32768)h=65536-h;
    if(m>32768)m=65536-m;
    unsigned margin=previous?1820u:0u;
    if(h+margin<20024u)return 0;
    if(fabsf(forward_mph)<=10.0f)return !!previous;
    if(m+margin<20024u)return 0;
    return previous || vehicle_state>=4;
}
/* Region dispatch in 0x600710. region_type -1 denotes no matching region;
 * callers perform the reset side effect and provide its result. */
typedef struct { int flag,reset_requested,direction_overridden; } RrDriftWrongWay;
static inline int rr_drift_wrong_way(int route_available,int region_type,int reset_succeeded,
        uint16_t route,uint16_t region_direction,uint16_t heading,uint16_t motion,
        float forward_mph,int vehicle_state,int previous,RrDriftWrongWay *out) {
    if(!out || region_type < -1 || !isfinite(forward_mph))return 0;
    RrDriftWrongWay result={0};
    if(region_type==2 || region_type==3)result.reset_requested=1;
    if(!route_available || region_type==0 || (result.reset_requested && reset_succeeded)) {
        *out=result;return 1;
    }
    if(region_type==1){route=region_direction;result.direction_overridden=1;}
    result.flag=rr_drift_wrong_way_geometry(route,heading,motion,forward_mph,vehicle_state,previous);
    *out=result;return 1;
}
enum { RR_DRIFT_RESET_NONE, RR_DRIFT_RESET_PENDING, RR_DRIFT_RESET_POSE };
/* Supplied query result for 0x5ecba0, before its pending-reset write. */
static inline int rr_drift_ground_reset_pending(int participant_flag,int vehicle_count,
        int query_ok,float ground_height,float vehicle_height) {
    if(!isfinite(ground_height) || !isfinite(vehicle_height))return 0;
    return participant_flag && vehicle_count==4 && query_ok &&
           (double)ground_height>(double)vehicle_height+.25;
}
/* Slot +8 of 0x7857e8 requests one reset after its five-second delay. */
static inline int rr_drift_delayed_reset(uint32_t now,uint32_t start,int *already_requested) {
    if(!already_requested || *already_requested)return 0;
    uint32_t difference=now-start;int32_t signed_difference;
    memcpy(&signed_difference,&difference,sizeof signed_difference);
    if((double)signed_difference*(double).00025f<5.0)return 0;
    *already_requested=1;return 1;
}
/* Vehicle reset cooldown test 0x5ebfa0; the caller owns the timestamp. */
static inline int rr_drift_reset_cooldown(uint32_t now,uint32_t stamp,float duration) {
    if(stamp==0 || stamp==INT32_MAX || !isfinite(duration))return 0;
    uint32_t difference=now-stamp;int32_t signed_difference;
    memcpy(&signed_difference,&difference,sizeof signed_difference);
    return (double)signed_difference*(double).00025f<(double)duration;
}
typedef struct { float *values,sum,average; unsigned capacity,count,next; } RrDriftSampleWindow;
/* Countdown operations 0x401840 and 0x577310 for finite nonnegative time. */
static inline int rr_drift_countdown_start(int32_t *ticks,float seconds) {
    if(!ticks || !isfinite(seconds) || seconds<0 || (double)seconds*4000+.5>INT32_MAX)return 0;
    *ticks=(int32_t)((double)seconds*4000+.5);return 1;
}
static inline int rr_drift_countdown_step(int32_t *ticks,float seconds,int *active) {
    if(!ticks || !active || !isfinite(seconds) || seconds<0 || (double)seconds*4000>INT32_MAX)return 0;
    if(*ticks==0 || *ticks==INT32_MAX){*active=0;return 1;}
    uint32_t difference=(uint32_t)*ticks-(uint32_t)((double)seconds*4000);int32_t result;
    memcpy(&result,&difference,sizeof result);
    *ticks=result<0?0:result;*active=*ticks!=0 && *ticks!=INT32_MAX;
    return 1;
}
/* Bounded supplied-storage form of the rolling sample update at 0x576970. */
static inline int rr_drift_sample_push(RrDriftSampleWindow *w,float sample) {
    if(!w || !w->values || !w->capacity || w->capacity>255 || w->count>w->capacity ||
       w->next>=w->capacity || !isfinite(sample) || !isfinite(w->sum) ||
       !isfinite(w->values[w->next]))return 0;
    float sum=(float)((double)w->sum+sample-w->values[w->next]);
    if(!isfinite(sum))return 0;
    unsigned count=w->count<w->capacity?w->count+1:w->count;
    w->values[w->next]=sample;w->next=(w->next+1)%w->capacity;
    w->sum=sum;w->count=count;w->average=(float)((double)sum/count);
    return 1;
}
/* Final supplied-input gates at 0x42c3f2-0x42c448. */
static inline int rr_drift_stalled_reset_pending(int eligible,int cooldown,
        const RrDriftSampleWindow *w,float distance) {
    return eligible && !cooldown && w && w->capacity && w->count==w->capacity &&
           isfinite(w->average) && isfinite(distance) && w->average<.2f && distance>=50;
}
/* Supplied query results and tracker separation for 0x6048a0-0x60496d. */
static inline int rr_drift_route_reset_pending(uint32_t frame,int physics_selector,int cached_region,
        int at_position,int at_x_plus_one,int at_y_plus_one,float route_distance,int distance_override) {
    if(!isfinite(route_distance) || route_distance<0)return 0;
    if(((frame+7u)&31u)==0 && physics_selector && cached_region &&
       !at_position && !at_x_plus_one && !at_y_plus_one)return 1;
    return route_distance>5000 && !distance_override;
}
/* Open-route start-boundary check in 0x60267e-0x602719, for finite inputs. */
static inline int rr_drift_start_reset_pending(int route_ready,int loop,int race_state,
        float start_percent,float progress,float route_length,const float tangent[2],const float velocity[2]) {
    if(!tangent || !velocity || !isfinite(start_percent) || !isfinite(progress) || !isfinite(route_length) ||
       !isfinite(tangent[0]) || !isfinite(tangent[1]) || !isfinite(velocity[0]) || !isfinite(velocity[1]))return 0;
    if(!route_ready || loop || race_state!=4)return 0;
    double delta=(double)start_percent-(double)progress*100.0;
    if(!(delta>0))return 0;
    if(!((double)route_length*(float)delta*(double).01f>30.0))return 0;
    return -((double)tangent[0]*velocity[0]+(double)tangent[1]*velocity[1])>1.0;
}
/* Decision portion of 0x5fbe00 for supplied type-2 or type-3 regions. */
static inline int rr_drift_region_reset(int type,float threshold,int vehicle_ready,
        float vehicle_value,uint32_t tag) {
    if((type!=2 && type!=3) || !isfinite(threshold) || !isfinite(vehicle_value))return RR_DRIFT_RESET_NONE;
    if(threshold!=0 && (!vehicle_ready || !(vehicle_value<threshold)))return RR_DRIFT_RESET_NONE;
    if(type==3)return tag==0x728558d7u?RR_DRIFT_RESET_NONE:RR_DRIFT_RESET_POSE;
    return RR_DRIFT_RESET_PENDING;
}
/* First containing region in [first, end), in type order. Records are
 * the bounded 0x3414a payload. SIZE_MAX means no match. */
static inline int rr_route_region(const unsigned char *records,size_t bytes,
        unsigned first,unsigned end,const float point[2],size_t *offset) {
    if((bytes && !records) || !point || !offset || !isfinite(point[0]) || !isfinite(point[1]))return 0;
    *offset=SIZE_MAX;
    for(unsigned type=first;type<end;type++)for(size_t at=0;at<bytes;) {
        if(bytes-at<0x44)return 0;
        const unsigned char *row=records+at;
        int size=(int16_t)rr_drift_route_u16(row+0x42);
        int count=(int16_t)rr_drift_route_u16(row+0x40);
        if(size<0x44 || (size_t)size>bytes-at || count<0 || (size_t)count>((size_t)size-0x44)/8)return 0;
        if(rr_drift_route_u32(row)==type) {
            float lo[2],hi[2];
            for(int k=0;k<2;k++) {
                lo[k]=rr_drift_route_f32(row+0x20+4*k);hi[k]=rr_drift_route_f32(row+0x28+4*k);
                if(!isfinite(lo[k]) || !isfinite(hi[k]) || lo[k]>hi[k])return 0;
            }
            if(point[0]>=lo[0] && point[0]<=hi[0] && point[1]>=lo[1] && point[1]<=hi[1]) {
                int inside=0;
                for(int i=0,j=count-1;i<count;j=i++) {
                    float ax=rr_drift_route_f32(row+0x44+8*i),ay=rr_drift_route_f32(row+0x48+8*i);
                    float bx=rr_drift_route_f32(row+0x44+8*j),by=rr_drift_route_f32(row+0x48+8*j);
                    if(!isfinite(ax) || !isfinite(ay) || !isfinite(bx) || !isfinite(by))return 0;
                    if((ay<=point[1] && point[1]<by) || (by<=point[1] && point[1]<ay)) {
                        double cross=(double)ax+((double)point[1]-ay)*((double)bx-ax)/((double)by-ay);
                        if(cross>point[0])inside=!inside;
                    }
                }
                if(inside){*offset=at;return 1;}
            }
        }
        at+=(size_t)size;
    }
    return 1;
}
/* Wrong-way checks query types 0 through 3 in sequence (0x5ded10). */
static inline int rr_drift_wrong_way_region(const unsigned char *records,size_t bytes,
        const float point[2],size_t *offset) {
    return rr_route_region(records,bytes,0,4,point,offset);
}
/* Default route spline derivative, 0x56ffa0 and 0x570640. Four XY
 * control points and the selected interval parameter come from the tracker. */
static inline void rr_drift_route_tangent(const float p[4][2],float t,int reverse,float out[2]) {
    float t2=t*t;
    for(int k=0;k<2;k++)out[k]=
        (-.5f+2*t-1.5f*t2)*p[0][k]+(-5*t+4.5f*t2)*p[1][k]+
        (.5f+4*t-4.5f*t2)*p[2][k]+(-t+1.5f*t2)*p[3][k];
    float length=hypotf(out[0],out[1]);
    if(length>0){out[0]/=length;out[1]/=length;}
    else {out[0]=1;out[1]=0;}
    if(reverse){out[0]=-out[0];out[1]=-out[1];}
}
/* XY controls from 0x5d5090. Optional endpoints come from neighboring
 * segments; otherwise retail extrapolates from the stored segment ends. */
static inline int rr_drift_route_prepare(const float (*nodes)[2],int count,
        const float start[2],const float end[2],const float *previous,const float *next,
        float (*controls)[2],int capacity) {
    if(!nodes || count<2 || !start || !end || !controls || capacity<0 || count>capacity-2)return 0;
    for(int k=0;k<2;k++) {
        controls[0][k]=previous?previous[k]:start[k]-(nodes[1][k]-nodes[0][k]);
        controls[count+1][k]=next?next[k]:end[k]+nodes[count-1][k]-nodes[count-2][k];
    }
    for(int i=0;i<count;i++)for(int k=0;k<2;k++)controls[i+1][k]=nodes[i][k];
    return 1;
}
typedef struct {
    const float (*nodes)[2];
    int count,direction;
    float start[2],end[2];
} RrDriftRouteControls;
/* Neighbor-derived endpoints in 0x5e48e2. Direction 0 traverses from
 * start to end; direction 1 traverses from end to start. */
static inline int rr_drift_route_prepare_selected(const RrDriftRouteControls *segments,
        int count,int selected,int loop,float (*controls)[2],int capacity) {
    if(!segments || count<=0 || selected<0 || selected>=count || !controls)return 0;
    const RrDriftRouteControls *cur=&segments[selected];
    if(!cur->nodes || cur->count<2 || (cur->direction!=0 && cur->direction!=1))return 0;
    float start_control[2],end_control[2];
    const float *start_override=NULL,*end_override=NULL;
    for(int side=0;side<2;side++) {
        if(!loop && ((side==0 && selected==0) || (side==1 && selected==count-1)))continue;
        int index=side==0?(selected?selected-1:count-1):(selected+1==count?0:selected+1);
        const RrDriftRouteControls *neighbor=&segments[index];
        if(!neighbor->nodes || neighbor->count<2 || (neighbor->direction!=0 && neighbor->direction!=1))return 0;
        int first=side==0?neighbor->direction:!neighbor->direction;
        int a=first?1:neighbor->count-2,b=first?0:neighbor->count-1;
        int use_start=side==0?!cur->direction:cur->direction;
        float *out=use_start?start_control:end_control;
        const float *endpoint=use_start?cur->start:cur->end;
        for(int k=0;k<2;k++)out[k]=endpoint[k]+neighbor->nodes[a][k]-neighbor->nodes[b][k];
        if(use_start)start_override=out;else end_override=out;
    }
    return rr_drift_route_prepare(cur->nodes,cur->count,cur->start,cur->end,
                                  start_override,end_override,controls,capacity);
}
/* Open-route mode of 0x5774c0. The supplied XY points are the prepared spline
 * controls, including route-specific endpoints. The retail search evaluates
 * position and an unnormalized derivative and extrapolates beyond either end. */
static inline void rr_drift_route_eval(const float (*points)[2],int count,float t,
        float position[2],float derivative[2]) {
    int interval=(int)floorf(t);float u=t-interval,u2=u*u,u3=u2*u;
    float p[4][2];
    for(int j=0;j<4;j++) {
        int at=interval+j-1;
        for(int k=0;k<2;k++) {
            if(at<0)p[j][k]=points[0][k]+at*(points[1][k]-points[0][k]);
            else if(at>=count)p[j][k]=points[count-1][k]+(at-count+1)*(points[count-1][k]-points[count-2][k]);
            else p[j][k]=points[at][k];
        }
    }
    for(int k=0;k<2;k++) {
        position[k]=(-.5f*u+u2-.5f*u3)*p[0][k]+(1-2.5f*u2+1.5f*u3)*p[1][k]+
            (.5f*u+2*u2-1.5f*u3)*p[2][k]+(-.5f*u2+.5f*u3)*p[3][k];
        derivative[k]=(-.5f+2*u-1.5f*u2)*p[0][k]+(-5*u+4.5f*u2)*p[1][k]+
            (.5f+4*u-4.5f*u2)*p[2][k]+(-u+1.5f*u2)*p[3][k];
    }
}
/* XY specialization of 0x5778d0; retail route setup requests 16 samples
 * per interval and stores each accumulated value in the control's W lane. */
static inline int rr_drift_route_distances(const float (*controls)[2],int count,
        int samples,float *distances) {
    if(!controls || count<2 || count>1000000 || !distances || samples<=0 || samples>4096)return 0;
    float total=0;
    for(int i=0;i<count;i++) {
        distances[i]=total;
        if(i+1<count) {
            float previous[2],derivative[2];rr_drift_route_eval(controls,count,(float)i,previous,derivative);
            for(int j=1;j<=samples;j++) {
                float current[2];rr_drift_route_eval(controls,count,(float)i+(float)j/samples,current,derivative);
                total+=hypotf(current[0]-previous[0],current[1]-previous[1]);
                previous[0]=current[0];previous[1]=current[1];
            }
        }
    }
    return 1;
}
typedef struct { float origin,base,scale,end; } RrDriftRoutePlacement;
/* Segment placement and per-node progress at 0x5d52c0. distances includes
 * both endpoint controls, with one interior entry for each source node. */
static inline int rr_drift_route_place(const float *distances,int count,int reverse,
        float start,float scale,float *node_positions,RrDriftRoutePlacement *placement) {
    if(!distances || count<4 || !node_positions || !placement ||
       (reverse!=0 && reverse!=1) || !isfinite(start) || !isfinite(scale))return 0;
    for(int i=1;i<count-1;i++)if(!isfinite(distances[i]) ||
       (i>1 && distances[i]<distances[i-1]))return 0;
    float origin=distances[1],end=start+(distances[count-2]-origin)*scale;
    if(!isfinite(end))return 0;
    RrDriftRoutePlacement p={origin,reverse?end:start,reverse?-scale:scale,end};
    for(int i=1;i<count-1;i++)node_positions[i-1]=(distances[i]-origin)*p.scale+p.base;
    *placement=p;return 1;
}
static inline float rr_drift_route_scalar(const float *values,int count,float t) {
    int interval=(int)floorf(t);float u=t-interval,u2=u*u,u3=u2*u,p[4];
    for(int j=0;j<4;j++) {
        int at=interval+j-1;
        if(at<0)p[j]=values[0]+at*(values[1]-values[0]);
        else if(at>=count)p[j]=values[count-1]+(at-count+1)*(values[count-1]-values[count-2]);
        else p[j]=values[at];
    }
    return (-.5f*u+u2-.5f*u3)*p[0]+(1-2.5f*u2+1.5f*u3)*p[1]+
        (.5f*u+2*u2-1.5f*u3)*p[2]+(-.5f*u2+.5f*u3)*p[3];
}
/* 0x5da1bf-0x5da225; values are the sampled W controls. */
static inline int rr_drift_route_progress(const float *values,int count,float t,float scale,
        float base,float length,float *progress) {
    if(!values || count<2 || !progress || !isfinite(t) || fabsf(t)>1000000 ||
       !isfinite(scale) || !isfinite(base) || !isfinite(length) || length<=0)return 0;
    float value=(base+(rr_drift_route_scalar(values,count,t)-rr_drift_route_scalar(values,count,1))*scale)/length;
    if(!isfinite(value))return 0;
    *progress=value;return 1;
}
/* Marker-relative progress from 0x5ee9b0, followed by the lap addition at
 * 0x5f7e5f. Positions and markers use the route tracker's percent scale. */
static inline int rr_drift_marker_progress(float position,float start,float end,int loop,
        int lap,float *progress) {
    if(!progress || !isfinite(position) || !isfinite(start) || !isfinite(end))return 0;
    float value;
    if(start!=end) {
        value=(position-start)/(end-start);
        if(value>1)value-=1;
    } else {
        value=position-end;
        if(loop) {
            if(value < -50)value+=100;
            else if(value > 50)value-=100;
        }
        if(value<0)value+=100;
        value*=.009999999776482582f;
    }
    value+=lap;
    if(!isfinite(value))return 0;
    *progress=value;return 1;
}
typedef struct { int forward,backward; int32_t estimated_ticks; } RrDriftCrossing;
/* Marker crossing test and time estimate at 0x5ee150, for finite values. */
static inline int rr_drift_marker_crossing(float previous,float current,float marker,int loop,
        float route_length,float forward_speed,RrDriftCrossing *out) {
    if(!out || !isfinite(previous) || !isfinite(current) || !isfinite(marker) ||
       !isfinite(route_length) || !isfinite(forward_speed))return 0;
    double prior=(double)previous-marker,delta=(double)current-marker;
    if(loop) {
        if(prior < -50)prior+=100;else if(prior>50)prior-=100;
        if(delta < -50)delta+=100;else if(delta>50)delta-=100;
    }
    float stored_delta=(float)delta;
    RrDriftCrossing result={0};
    if(!isfinite(stored_delta))return 0;
    if(fabsf(stored_delta)>25){*out=result;return 1;}
    if(prior<0 && stored_delta>=0)result.forward=1;
    else if(prior>=0 && stored_delta<0)result.backward=1;
    else {*out=result;return 1;}
    float distance=(float)((double)route_length*stored_delta*(double).01f);
    double ticks=forward_speed>1 ? (double)distance/forward_speed*4000+.5 : .5;
    if(!isfinite(distance) || ticks<INT32_MIN || ticks>INT32_MAX)return 0;
    result.estimated_ticks=(int32_t)ticks;*out=result;return 1;
}
typedef struct {
    uint8_t lap,maximum_lap;
    int16_t marker,maximum_marker;
    int new_lap,new_marker;
} RrDriftCrossingState;
/* Apply one detected crossing from 0x5f7ccb-0x5f7e31. Event flags are
 * cleared by the caller before iterating the update's marker array. */
static inline int rr_drift_crossing_apply(RrDriftCrossingState *state,int marker_index,
        int finish_index,const RrDriftCrossing *crossing) {
    if(!state || !crossing || marker_index<0 || marker_index>127 || finish_index<0 || finish_index>127 ||
       (crossing->forward && crossing->backward))return 0;
    int8_t lap,maximum;memcpy(&lap,&state->lap,1);memcpy(&maximum,&state->maximum_lap,1);
    if(crossing->forward) {
        if(marker_index==finish_index) {
            state->lap++;memcpy(&lap,&state->lap,1);
            if(lap>maximum){state->maximum_lap=state->lap;state->new_lap=1;}
        }
        state->marker=(int16_t)(marker_index+5*(int)lap);
        if(state->marker>state->maximum_marker){state->maximum_marker=state->marker;state->new_marker=1;}
    } else if(crossing->backward && marker_index==finish_index) {
        state->lap--;memcpy(&lap,&state->lap,1);
        if((int)lap<(int)maximum-1)state->lap=(uint8_t)(state->maximum_lap-1u);
    }
    return 1;
}
/* Supplied marker array and previous/current percentages for 0x5f7c30. */
static inline int rr_drift_progress_step(RrDriftCrossingState *state,const float *markers,int count,
        int start_index,int finish_index,float previous,float current,int loop,
        float route_length,float forward_speed,float *progress) {
    if(!state || !markers || !progress || count<=0 || count>128 || start_index<0 || start_index>=count ||
       finish_index<0 || finish_index>=count)return 0;
    RrDriftCrossingState next=*state;next.new_lap=next.new_marker=0;
    for(int i=0;i<count;i++) {
        RrDriftCrossing crossing;
        if(!rr_drift_marker_crossing(previous,current,markers[i],loop,route_length,forward_speed,&crossing) ||
           !rr_drift_crossing_apply(&next,i,finish_index,&crossing))return 0;
    }
    int8_t lap;memcpy(&lap,&next.lap,1);float value;
    if(!rr_drift_marker_progress(current,markers[start_index],markers[finish_index],loop,lap,&value))return 0;
    *state=next;*progress=value;return 1;
}
static inline int rr_drift_route_find_parameter(const float (*points)[2],int count,
        const float query[2],float seed,float tolerance,float *result) {
    if(!points || count<2 || !query || !result || !isfinite(seed) || fabsf(seed)>1000000 ||
       !isfinite(tolerance) || tolerance<=0 || !isfinite(query[0]) || !isfinite(query[1]))return 0;
    for(int i=0;i<count;i++)if(!isfinite(points[i][0]) || !isfinite(points[i][1]))return 0;
    float t=seed,limit=1,previous_step=0,previous_error=0;
    for(int i=0;i<998;i++) {
        float position[2],derivative[2];rr_drift_route_eval(points,count,t,position,derivative);
        float length=hypotf(derivative[0],derivative[1]);
        if(!(length>0) || !isfinite(length))break;
        float error=((query[0]-position[0])*derivative[0]+(query[1]-position[1])*derivative[1])/length;
        if(!isfinite(error) || fabsf(error)<tolerance)break;
        float slope=previous_step==0?length:-(error-previous_error)/previous_step;
        if(slope==0 || !isfinite(slope))break;
        float step=fmaxf(-limit,fminf(limit,error/slope));
        if(fabsf(t+step)>1000000)break;
        t+=step;
        if(step*previous_step<0)limit*=.5f;
        previous_step=step;previous_error=error;
    }
    *result=t;return 1;
}

typedef struct {
    const float (*controls)[2];
    const float *distances;
    int count;
    float base,scale;
} RrDriftTrackerSegment;
typedef struct {
    int node;
    float previous[2],projected[2],tangent[2];
    float parameter,route_position,progress;
} RrDriftTracker;
/* One supplied-data tracker update from 0x5d9e30. Initialize node to -1.
 * Segment controls, placement and active flags must be prepared by the caller. */
static inline int rr_drift_route_track(const float (*points)[2],const RrDriftRouteNode *nodes,
        int node_count,const RrDriftRouteBounds *bounds,const RrDriftTrackerSegment *segments,
        int segment_count,const float query[2],int explicit_node,float length,int loop,
        RrDriftTracker *state) {
    if(!points || !nodes || node_count<=0 || !bounds || !segments || segment_count<=0 ||
       !query || !state || !isfinite(query[0]) || !isfinite(query[1]) ||
       !isfinite(length) || length<=0 || explicit_node < -1 || explicit_node>=node_count)return 0;
    int initial=explicit_node;
    if(initial<0) {
        int cached=state->node>=0 && state->node<node_count;
        if(rr_drift_route_reacquire(query,state->previous,cached)) {
            float distance;
            if(!rr_drift_route_nearest_active(points,node_count,bounds,segment_count,query,-1,&initial,&distance)) {
                *state=(RrDriftTracker){.node=-1,.previous={query[0],query[1]},
                    .projected={query[0],query[1]},.tangent={1,0}};
                return 1;
            }
        } else initial=state->node;
    }
    RrDriftRouteCandidate selected;
    if(!rr_drift_route_refine(points,nodes,node_count,bounds,segment_count,query,initial,length,loop,&selected))return 0;
    int segment=nodes[selected.node].segment;
    const RrDriftTrackerSegment *s=&segments[segment];
    int span=bounds[segment].end-bounds[segment].start;
    if(!s->controls || !s->distances || s->count<2 || span>INT_MAX-2 ||
       s->count!=span+2 ||
       !isfinite(s->base) || !isfinite(s->scale))return 0;
    float seed=selected.node==state->node && state->parameter!=0 ? state->parameter :
               (float)(selected.node-bounds[segment].start+1);
    float parameter,position[2],derivative[2],progress;
    if(!rr_drift_route_find_parameter(s->controls,s->count,query,seed,.05f,&parameter) ||
       !rr_drift_route_progress(s->distances,s->count,parameter,s->scale,s->base,length,&progress))return 0;
    rr_drift_route_eval(s->controls,s->count,parameter,position,derivative);
    float magnitude=hypotf(derivative[0],derivative[1]);
    if(!isfinite(magnitude) || !isfinite(position[0]) || !isfinite(position[1]))return 0;
    if(magnitude>0){derivative[0]/=magnitude;derivative[1]/=magnitude;}
    else {derivative[0]=1;derivative[1]=0;}
    if(s->scale<0){derivative[0]=-derivative[0];derivative[1]=-derivative[1];}
    float route_position=s->base+(rr_drift_route_scalar(s->distances,s->count,parameter)-
                                   rr_drift_route_scalar(s->distances,s->count,1))*s->scale;
    RrDriftTracker next={.node=selected.node,.previous={query[0],query[1]},
        .projected={position[0],position[1]},.tangent={derivative[0],derivative[1]},
        .parameter=parameter,.route_position=route_position,.progress=progress};
    *state=next;return 1;
}

/* Apply the 0x5da330 position-change gate before a supplied-data update. */
static inline int rr_drift_route_step(const float (*points)[2],const RrDriftRouteNode *nodes,
        int node_count,const RrDriftRouteBounds *bounds,const RrDriftTrackerSegment *segments,
        int segment_count,const float query[2],float threshold,float length,int loop,
        RrDriftTracker *state) {
    if(!query || !state || !isfinite(query[0]) || !isfinite(query[1]) ||
       !isfinite(threshold) || !isfinite(state->previous[0]) || !isfinite(state->previous[1]))return 0;
    if(!rr_drift_route_update_due(query,state->previous,threshold))return 1;
    return rr_drift_route_track(points,nodes,node_count,bounds,segments,segment_count,
                                query,-1,length,loop,state);
}

typedef struct {
    float (*controls)[2];
    float *distances;
    int capacity;
} RrDriftRouteBuffer;
/* A pass of 0x5e48b0 using caller-owned buffers and decoded nodes.
 * A failure can leave earlier selected segments prepared. */
static inline int rr_drift_route_place_path(const RrDriftRouteControls *selected,
        const RrDriftRouteLink *order,int selected_count,int path_loop,int manager_loop,const float (*points)[2],
        RrDriftRouteNode *nodes,int node_count,RrDriftRouteBounds *bounds,
        RrDriftTrackerSegment *segments,RrDriftRouteBuffer *buffers,int segment_count,
        int clear_existing,float manager_length,float scale,float *route_length) {
    if(!selected || !order || selected_count<=0 || !points || !nodes || node_count<=0 ||
       !bounds || !segments || !buffers || segment_count<=0 || !route_length ||
       !isfinite(manager_length) || manager_length<=0 || !isfinite(scale) || scale<0)return 0;
    for(int i=0;i<selected_count;i++) {
        int index=order[i].segment;
        if(index<0 || index>=segment_count || order[i].direction!=selected[i].direction ||
           (order[i].direction!=0 && order[i].direction!=1) || !selected[i].nodes ||
           bounds[index].start<0 || bounds[index].end<bounds[index].start || bounds[index].end>node_count ||
           bounds[index].end-bounds[index].start!=selected[i].count || selected[i].count<2 ||
           !buffers[index].controls || !buffers[index].distances ||
           buffers[index].capacity<2 || selected[i].count>buffers[index].capacity-2)return 0;
        for(int j=0;j<i;j++)if(order[j].segment==index)return 0;
        for(int j=bounds[index].start;j<bounds[index].end;j++)if(nodes[j].segment!=index)return 0;
    }
    if(clear_existing)for(int i=0;i<segment_count;i++)bounds[i].active=0;
    float end=0;
    for(int i=0;i<selected_count;i++) {
        int index=order[i].segment,n=selected[i].count;
        const float *endpoint=selected[i].direction?selected[i].end:selected[i].start;
        RrDriftTracker tracker={.node=-1};
        bounds[index].active=0;
        if(!rr_drift_route_track(points,nodes,node_count,bounds,segments,segment_count,
                                 endpoint,-1,manager_length,manager_loop,&tracker) ||
           !rr_drift_route_prepare_selected(selected,selected_count,i,path_loop,buffers[index].controls,
                                            buffers[index].capacity) ||
           !rr_drift_route_distances((const float (*)[2])buffers[index].controls,n+2,16,
                                     buffers[index].distances))return 0;
        float origin=buffers[index].distances[1];
        end=tracker.route_position+(buffers[index].distances[n]-origin)*scale;
        if(!isfinite(end))return 0;
        float base=selected[i].direction?end:tracker.route_position;
        float signed_scale=selected[i].direction?-scale:scale;
        for(int j=0;j<n;j++)
            nodes[bounds[index].start+j].route_position=
                base+(buffers[index].distances[j+1]-origin)*signed_scale;
        segments[index]=(RrDriftTrackerSegment){(const float (*)[2])buffers[index].controls,
                                                buffers[index].distances,n+2,base,signed_scale};
        bounds[index].active=1;
    }
    *route_length=end;return 1;
}
static inline int rr_drift_route_place_main(const RrDriftRouteControls *selected,
        const RrDriftRouteLink *order,int selected_count,int loop,const float (*points)[2],
        RrDriftRouteNode *nodes,int node_count,RrDriftRouteBounds *bounds,
        RrDriftTrackerSegment *segments,RrDriftRouteBuffer *buffers,int segment_count,
        float *route_length) {
    return rr_drift_route_place_path(selected,order,selected_count,loop,loop,points,nodes,node_count,
                                     bounds,segments,buffers,segment_count,1,1,1,route_length);
}
/* Two auxiliary passes at 0x5e60a6-0x5e60f3. The caller supplies the
 * attachment positions and already prepared main/earlier auxiliary paths. */
static inline int rr_drift_route_place_aux(const RrDriftRouteControls *selected,
        const RrDriftRouteLink *order,int selected_count,const float (*points)[2],
        RrDriftRouteNode *nodes,int node_count,RrDriftRouteBounds *bounds,
        RrDriftTrackerSegment *segments,RrDriftRouteBuffer *buffers,int segment_count,
        float manager_length,int manager_loop,float start,float target,float *scale_out,float *end_out) {
    if(!isfinite(start) || !isfinite(target) || target<start || !scale_out || !end_out)return 0;
    float end;
    if(!rr_drift_route_place_path(selected,order,selected_count,0,manager_loop,points,nodes,node_count,bounds,
                                  segments,buffers,segment_count,0,manager_length,1,&end) || end<=start)return 0;
    float scale=(target-start)/(end-start);
    if(!isfinite(scale) || !rr_drift_route_place_path(selected,order,selected_count,0,manager_loop,points,nodes,
            node_count,bounds,segments,buffers,segment_count,0,manager_length,scale,&end))return 0;
    *scale_out=scale;*end_out=end;return 1;
}
enum { RR_DRIFT_ROUTE_MAX_PATHS=16, RR_DRIFT_ROUTE_MAX_SELECTED=128 };
typedef struct { int offset,count; float start,end,scale; } RrDriftAssembledPath;
/* First and later auxiliary waves at 0x5e5f19-0x5e6148. The caller supplies
 * a placed main path, attachment metadata and a buffer for each segment. */
static inline int rr_drift_route_expand_aux(const RrDriftRouteSegment *graph,
        const RrDriftRouteControls *templates,int segment_count,const float (*points)[2],
        RrDriftRouteNode *nodes,int node_count,RrDriftRouteBounds *bounds,
        RrDriftTrackerSegment *segments,RrDriftRouteBuffer *buffers,
        RrDriftRouteAttachment *attachments,uint16_t event_id,float length,int loop,
        RrDriftRouteLink *order,int *order_count,int order_capacity,
        RrDriftAssembledPath *paths,int *path_count,int path_capacity) {
    if(!graph || !templates || segment_count<=0 || !points || !nodes || node_count<=0 ||
       !bounds || !segments || !buffers || !attachments || !order || !order_count ||
       !paths || !path_count || *order_count<0 || *order_count>order_capacity ||
       *order_count>RR_DRIFT_ROUTE_MAX_SELECTED || *path_count<1 || *path_count>path_capacity ||
       *path_count>RR_DRIFT_ROUTE_MAX_PATHS || !isfinite(length) || length<=0)return 0;
    for(int p=0;p<*path_count && p<RR_DRIFT_ROUTE_MAX_PATHS;p++) {
        int offset=paths[p].offset,count=paths[p].count;
        if(offset<0 || count<0 || offset>*order_count || count>*order_count-offset)return 0;
        for(int i=0;i<count;i++) {
            RrDriftRouteLink parent=order[offset+i];
            if(parent.segment<0 || parent.segment>=segment_count ||
               (parent.direction!=0 && parent.direction!=1))return 0;
            int group=parent.direction?0:1;
            for(int j=0;j<4 && *path_count<RR_DRIFT_ROUTE_MAX_PATHS;j++) {
                RrDriftRouteLink link=graph[parent.segment].links[group][j];
                if(link.segment<0)continue;
                if(link.segment>=segment_count || (link.direction!=0 && link.direction!=1))return 0;
                if(bounds[link.segment].active)continue;
                const float *endpoint=link.direction?templates[link.segment].end:templates[link.segment].start;
                RrDriftTracker tracker={.node=-1};RrDriftRouteConnection connection;
                if(!rr_drift_route_track(points,nodes,node_count,bounds,segments,segment_count,
                                         endpoint,-1,length,loop,&tracker))return 0;
                if(!rr_drift_route_find_connection(graph,attachments,segment_count,link.segment,
                        link.direction,event_id,15,9999999.0f,tracker.route_position,length,loop,&connection))continue;
                int n=connection.path.count;
                if(n<=0 || n>RR_DRIFT_ROUTE_MAX_SEGMENTS || *path_count>=path_capacity ||
                   n>order_capacity-*order_count || n>RR_DRIFT_ROUTE_MAX_SELECTED-*order_count)return 0;
                RrDriftRouteControls selected[RR_DRIFT_ROUTE_MAX_SEGMENTS];
                RrDriftRouteLink branch[RR_DRIFT_ROUTE_MAX_SEGMENTS];
                for(int k=0;k<n;k++) {
                    int index=connection.path.segments[k];
                    branch[k]=(RrDriftRouteLink){index,connection.path.directions[k]};
                    selected[k]=templates[index];selected[k].direction=branch[k].direction;
                }
                float scale,end;
                if(!rr_drift_route_place_aux(selected,branch,n,points,nodes,node_count,bounds,
                        segments,buffers,segment_count,length,loop,tracker.route_position,
                        connection.end,&scale,&end))return 0;
                int first=*order_count;
                for(int k=0;k<n;k++) {
                    int index=branch[k].segment;
                    order[(*order_count)++]=branch[k];
                    int entry=branch[k].direction?bounds[index].end-1:bounds[index].start;
                    attachments[index]=(RrDriftRouteAttachment){1,branch[k].direction,nodes[entry].route_position};
                }
                paths[(*path_count)++]=(RrDriftAssembledPath){first,n,tracker.route_position,connection.end,scale};
            }
        }
    }
    return 1;
}

#endif
