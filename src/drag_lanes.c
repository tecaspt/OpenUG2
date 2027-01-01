#include "drag_lanes.h"
#include "drag_path.h"
#include "data_path.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* The original's prepared-route stations are local to the list. They do
 * not share an origin with the event spline or the traffic distances. */
typedef struct {
    int node;
    unsigned mask;
    float x,y,z,tx,ty,station,left,right,slope,grade,advance;
    float offset[4];
} LaneSample;

typedef struct {
    int count,capacity,reverse,fork;
    LaneSample *samples;
} LaneLine;

struct DragLanes {
    int count,index[4],active,selected,cached,end;
    LaneLine *lines[4];
    int direction,latched,exclude_low,exclude_high;
    DragLaneLimits limits;
    DragAimCurve curve;
};

static void free_line(LaneLine *line) {
    if(!line)return;
    free(line->samples);
    free(line);
}

void drag_lanes_free(DragLanes *road) {
    if(!road)return;
    for(int k=0;k<road->count;k++)free_line(road->lines[k]);
    free(road);
}

static float along(const LaneSample *a,float x,float y) {
    return (x-a->x)*a->tx+(y-a->y)*a->ty-a->advance;
}
static float across(const LaneSample *a,const float pos[3]) {
    return (pos[0]-a->x)*a->ty-(pos[1]-a->y)*a->tx;
}
static int reserve_samples(LaneLine *line,int extra) {
    if(extra<=line->capacity-line->count)return 1;
    if(extra>INT_MAX-line->count)return 0;
    int want=line->count+extra;
    if(want<64)want=64;
    else if(want<=INT_MAX/2)want*=2;
    if((size_t)want>SIZE_MAX/sizeof(LaneSample))return 0;
    LaneSample *p=realloc(line->samples,(size_t)want*sizeof *p);
    if(!p)return 0;
    line->samples=p;line->capacity=want;
    return 1;
}

static int sample_add(LaneLine *r,const AiRoadNet *net,int i,int join) {
    const AiTrafficNode *a=&net->traffic_nodes[i];
    int rev=r->reverse;
    /* 0x401aa0 uses the preceding node within this section in reverse. */
    const AiTrafficNode *dir=rev && i>a->road_start?a-1:a;
    float factor=(rev?-1.f:1.f)/32766.f;
    LaneSample s={.node=i,.x=net->xy[2*i],.y=net->xy[2*i+1],.z=a->height_eighths/8.f,
                  .slope=(rev?-1.f:1.f)*a->slope_lateral/128.f,
                  .grade=(rev?-1.f:1.f)*dir->slope_longitudinal/128.f,
                  .tx=dir->tangent_x*factor,.ty=dir->tangent_y*factor,
                  .left=(rev?a->width_positive:a->width_negative)/256.f,
                  .right=(rev?a->width_negative:a->width_positive)/256.f};
    if(!isfinite(s.x) || !isfinite(s.y) || !(s.tx || s.ty) || a->reversed!=rev ||
       s.left+s.right<2.f)return 0;
    for(int k=0;k<4;k++) {
        int raw=k+4*rev;
        if(a->lanes[raw])s.mask|=1u<<k;
        if(!ai_traffic_slot_raw_offset(a,raw,&s.offset[k]))return 0;
    }
    if(!s.mask)return 0;
    if(r->count) {
        const LaneSample *prev=&r->samples[r->count-1];
        s.station=prev->station+along(prev,s.x,s.y);
        if(!isfinite(s.station))return 0;
        /* Drag short joins retain the destination and drop prior entries
         * until the interval is at least three metres (0x422507). */
        if(join)while(r->count && s.station-r->samples[r->count-1].station<3.f)r->count--;
        if(!r->count)s.station=0;
        else if(s.station<=r->samples[r->count-1].station)return 0;
    }
    /* 0x418da0 fills each long gap at eight metre intervals. These
     * entries keep the preceding raw node and tangent. Only their station
     * and distance along that tangent change. Keep the final 8..16 metres
     * for the next authored sample. Decline gaps beyond a whole list. */
    int extra=0;
    if(r->count) {
        float gap=s.station-r->samples[r->count-1].station;
        if(gap>40.f*8.f)return 0;
        if(gap>=16.f)extra=(int)(gap/8.f)-1;
    }
    if(!reserve_samples(r,extra+1))return 0;
    if(extra) {
        LaneSample prior=r->samples[r->count-1];
        for(int k=1;k<=extra;k++) {
            LaneSample mid=prior;
            mid.station+=8*k;mid.advance+=8*k;
            r->samples[r->count++]=mid;
        }
    }
    r->samples[r->count++]=s;
    return 1;
}


/* Each player decision sees the preceding prepared chain. The same
 * directional joins produce the same line for slots on one fork arm.
 * Keep just the distinct chains. The four slot references are indices. */
static LaneLine *build_line(const AiRoadNet *net,int reverse,int slot) {
    const AiTrafficNode *nodes=net->traffic_nodes;
    int first=-1,last=-1,step=reverse?-1:1;
    const unsigned eligible=1u<<27;
    for(int i=0;i<net->n;i++) {
        int base=nodes[i].road_start;
        if(base<0 || base>i || (i>base && nodes[i-1].road_start!=base))return NULL;
        if(!(nodes[i].flags&eligible))continue;
        if(first<0)first=i;
        last=i;
    }
    if(first<0 || last<=first)return NULL;
    LaneLine *line=calloc(1,sizeof *line);
    if(!line)return NULL;
    line->reverse=reverse;line->fork=-1;
    int i=reverse?last:first,finish=reverse?first:last,join=0;
    for(;;) {
        if(!(nodes[i].flags&eligible) || !sample_add(line,net,i,join))goto fail;
        if(i==finish)break;
        int next=i+step;
        join=0;
        /* 0x41ec20 considers ordered, outgoing links. A conditional
         * branch tests the requested slot on its destination (0x40da10).
         * Mixed-direction and cyclic roads are not handled here. */
        for(int k=0;k<2;k++) {
            AiEventLink link=net->event_links[i][k];
            int dest=link.target;
            if(dest<0 || (int)((link.flags>>18)&1u)!=reverse)continue;
            /* Bit 23 changes orientation. Bit 26 requires a separate join
             * construction (0x422378). Neither occurs on the supported arms. */
            if(dest>=net->n || (link.flags&((1u<<23)|(1u<<26))))goto fail;
            unsigned type=link.flags&15u;
            if(type==4) {
                if(line->fork!=-1 && line->fork!=i)goto fail;
                line->fork=i;
                if(!nodes[dest].lanes[4*reverse+slot-2])continue;
            }
            if(type!=2 && type!=4 && type!=8)goto fail;
            if(reverse?dest>=i || dest<finish:dest<=i || dest>finish)goto fail;
            next=dest;join=1;break;
        }
        if(!join && (nodes[i].road_start!=nodes[next].road_start ||
           (reverse?net->next[next]!=i:net->next[i]!=next)))goto fail;
        i=next;
    }
    if(line->count>=2)return line;
fail:
    free_line(line);
    return NULL;
}

static int same_line(const LaneLine *a,const LaneLine *b) {
    if(a->count!=b->count)return 0;
    for(int k=0;k<a->count;k++)
        if(a->samples[k].node!=b->samples[k].node ||
           a->samples[k].station!=b->samples[k].station)return 0;
    return 1;
}

DragLanes *drag_lanes_prepare(const AiRoadNet *net,int reverse,const DragLaneLimits *limits) {
    if(!net || net->n<2 || !net->traffic_nodes || !net->xy || !net->next ||
       !net->event_links || (reverse!=0 && reverse!=1) ||
       (size_t)net->n>(SIZE_MAX-sizeof(LaneLine))/sizeof(LaneSample))return NULL;
    DragLanes *r=calloc(1,sizeof *r);
    if(!r)return NULL;
    r->selected=r->cached=-1;
    if(limits)r->limits=*limits;
    for(int k=0;k<4;k++) {
        LaneLine *line=build_line(net,reverse,k+2);
        if(!line){drag_lanes_free(r);return NULL;}
        int j=0;
        while(j<r->count && !same_line(line,r->lines[j]))j++;
        if(j<r->count)free_line(line);
        else r->lines[r->count++]=line;
        r->index[k]=j;
    }
    return r;
}

float drag_lanes_lookahead(const DragLanes *road,int performance,float speed,float prior) {
    return road?drag_aim_distance(&road->curve,performance,speed,prior):prior;
}

static void load_limits(DragLanes *road,const char *root,int event) {
    if(!root)return;
    char path[1024];
    int length=snprintf(path,sizeof path,"%s/speed2.exe",root);
    if(length<0 || (size_t)length>=sizeof path)return;
    FILE *f=n2_data_fopen(path,"rb");
    if(!f)return;
    if(!fseek(f,0,SEEK_END)) {
        long size=ftell(f);
        if(size>0 && size<=64*1024*1024 && !fseek(f,0,SEEK_SET)) {
            unsigned char *data=malloc((size_t)size);
            if(data && fread(data,1,(size_t)size,f)==(size_t)size) {
                drag_lane_limits_read(&road->limits,data,(size_t)size,event);
                drag_aim_curve_read(&road->curve,data,(size_t)size);
            }
            free(data);
        }
    }
    fclose(f);
}

DragLanes *drag_lanes_load(const char *root,const char *tracks,int event,int reverse) {
    if(!tracks || !((event>=4201 && event<=4203) || (event>=4211 && event<=4213) || (event>=4221 && event<=4223)))return NULL;
    AiRoadNet net={0};
    DragLanes *r=NULL;
    if(ai_roads_load_event(&net,tracks,event,reverse)) {
        r=drag_lanes_prepare(&net,reverse,NULL);
        if(r)load_limits(r,root,event);
    }
    ai_roads_free(&net);
    return r;
}


static float lane_offset(const LaneSample *a,int lane) {
    if(lane<2 || lane>5)return 0;
    return fminf(a->right-1,fmaxf(1-a->left,a->offset[lane-2]));
}

#define LANE_CAPTURE_M .5f

static PhysDragLane steering_lane(const LaneSample *a,int closest) {
    PhysDragLane lane={.tangent={a->tx,a->ty}};
    float gap=INFINITY;
    for(int k=0;k<4;k++) {
        if(!(a->mask&(1u<<k)) || k+2==closest)continue;
        float d=fabsf(a->offset[k]-a->offset[closest-2]);
        if(d>0 && d<gap)gap=d;
    }
    if(isfinite(gap))lane.room=fmaxf(0,gap*.5f-LANE_CAPTURE_M);
    return lane;
}

static int nearest_slot(const LaneSample *a,float side,int low,int high) {
    int selected=-1;
    float best=INFINITY;
    for(int k=0;k<4;k++) {
        if(!(a->mask&(1u<<k)) || (k+2>=low && k+2<=high))continue;
        float delta=fabsf(side-a->offset[k]);
        if(delta<best){best=delta;selected=k+2;}
    }
    return selected;
}

/* 0x4198c0 weights height to distinguish stacked roads. Project onto its
 * tangent, then find the nearest entry by station as in 0x428776. */
static int project(const LaneLine *road,int first,int last,const float pos[3],int slot,
                   float *station,float *cost_out) {
    float best=INFINITY;
    int index=first;
    for(int i=first;i<=last;i++) {
        const LaneSample *a=&road->samples[i];
        float offset=lane_offset(a,slot);
        float dx=pos[0]-a->x-a->advance*a->tx-a->ty*offset;
        float dy=pos[1]-a->y-a->advance*a->ty+a->tx*offset;
        float cost=fminf(hypotf(dx,dy),99999.f)+10*fabsf(pos[2]-a->z);
        if(cost<best){index=i;best=cost;}
    }
    const LaneSample *a=&road->samples[index];
    if(cost_out)*cost_out=best;
    if(station)*station=a->station+along(a,pos[0],pos[1]);
    return index;
}

static int closest_station(const LaneLine *road,int first,int last,float position) {
    int lo=first,hi=last;
    while(lo<hi) {
        int mid=lo+(hi-lo)/2;
        if(road->samples[mid].station<position)lo=mid+1;
        else hi=mid;
    }
    if(lo>first && position-road->samples[lo-1].station<=road->samples[lo].station-position)lo--;
    return lo;
}

/* A new list starts at the *raw* attachment, including when a generated
 * point wins. The next held input consults this window, not a fresh one
 * at the speed or the forward validation point of that next tick. */
static int raw_index(const LaneLine *line,int at) {
    while(at>0 && line->samples[at].advance>0)at--;
    return at;
}

/* Match the old raw tag in the new arm. If a short join discarded it,
 * 0x422507 keeps the first downstream destination. Generated entries
 * sharing a tag follow its raw entry in both travel directions. */
static int transferred_index(const LaneLine *line,int node) {
    int lo=0,hi=line->count;
    while(lo<hi) {
        int mid=lo+(hi-lo)/2;
        int other=line->samples[mid].node;
        if(line->reverse?other>node:other<node)lo=mid+1;
        else hi=mid;
    }
    return lo;
}

static int window_end(const LaneLine *line,int start,float speed) {
    float goal=line->samples[start].station+fmaxf(125,3*speed);
    int end=start;
    while(end+1<line->count && end-start<39 && (end-start<9 || line->samples[end].station<=goal))end++;
    return end;
}

/* 0x418ae0 and 0x411ce0 use the station just before a slot disappears.
 * The mask comes from a section header and is constant within it. */
static int held_slot(const LaneLine *r,const DragLaneLimits *limits,int first,int end,int at,
                     int from,float station,int direction) {
    const LaneSample *a=&r->samples[at];
    float cutoff[4]={99999,99999,99999,99999};
    for(int i=first;i<=end;i++) {
        if(i>first && r->samples[i].mask==r->samples[i-1].mask)continue;
        for(int k=0;k<4;k++)if(!(r->samples[i].mask&(1u<<k)) && cutoff[k]==99999)
            cutoff[k]=i>first?r->samples[i-1].station-r->samples[first].station:0.f;
    }
    int to=from;
    for(int step=0;step<4;step++) {
        int next=to+direction;
        if(next<2 || next>5 || !(a->mask&(1u<<(next-2))))break;
        /* Local controller kind 2 bypasses the generic 25 m test at
         * 0x412552. An open source still requires continuity (0x412610). */
        if((a->mask&(1u<<(to-2))) && (cutoff[next-2]-cutoff[to-2]<-.1f ||
           drag_lane_blocked(limits,r->reverse,station,to,next)))break;
        to=next;
    }
    return to;
}

/* A held direction tries successive legal slots. The latch only protects
 * the exclusion interval. A tap followed by neutral settles on the closest
 * eligible centre across that boundary. */
static int choose_slot(DragLanes *r,const LaneLine *line,int at,int end,int check,float side,int from,
                       float station,int direction) {
    const LaneSample *a=&line->samples[at];
    if(direction!=r->direction) {
        r->latched=0;
        if(direction)r->exclude_low=r->exclude_high=0;
        r->direction=direction;
    }
    if(from>=2 && (from<r->exclude_low || from>r->exclude_high) &&
       fabsf(side-a->offset[from-2])<LANE_CAPTURE_M) {
        r->exclude_low=r->exclude_high=0;
        r->latched=0;
    }
    if(direction && from>=2) {
        int selected=held_slot(line,&r->limits,at,end,check,from,station,direction);
        if(!r->latched && selected!=from) {
            r->exclude_low=direction>0?2:from;
            r->exclude_high=direction>0?from:5;
            r->latched=1;
        }
        return selected;
    }
    int selected=nearest_slot(a,side,r->exclude_low,r->exclude_high);
    if(selected<0) {
        r->exclude_low=r->exclude_high=0;
        selected=from;
    }
    return selected;
}


void drag_lanes_reset(DragLanes *r) {
    if(!r)return;
    r->active=r->end=0;r->selected=r->cached=-1;
    r->direction=r->latched=r->exclude_low=r->exclude_high=0;
}

static float step_offset(float old,float goal,float limit) {
    return old+fminf(limit,fmaxf(-limit,goal-old));
}

int drag_lanes_aim(DragLanes *r,const float pos[3],const float vel[2],float half_width,
                   float speed_mps,float look_m,float station,float seconds,int direction,DragLaneAim *aim) {
    if(!r || !pos || !vel || !aim || !isfinite(vel[0]) || !isfinite(vel[1]) ||
       !isfinite(seconds) || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2]) ||
       !isfinite(half_width) || half_width<=0 || !isfinite(speed_mps) ||
       !isfinite(look_m) || look_m<0 || !isfinite(station))return 0;
    float speed=fabsf(speed_mps),position=0;
    int at=r->cached,end=r->end;
    if(at<0) {
        /* Initial placement or recovery can be on either arm. During
         * ordinary travel stay on the preceding prepared chain. */
        float best=INFINITY;
        for(int i=0;i<r->count;i++) {
            const LaneLine *candidate=r->lines[i];
            float score,s;
            project(candidate,0,candidate->count-1,pos,-1,&s,&score);
            if(score<best){best=score;position=s;r->active=i;}
        }
        if(!isfinite(position) || !isfinite(best))return 0;
        const LaneLine *initial=r->lines[r->active];
        at=raw_index(initial,closest_station(initial,0,initial->count-1,position));
        end=window_end(initial,at,speed);
    }
    int prev=r->active;
    const LaneLine *line=r->lines[prev];
    project(line,at,end,pos,r->selected,&position,NULL);
    if(!isfinite(position) || position<line->samples[at].station-50.f || position>line->samples[end].station) {
        drag_lanes_reset(r);return 0;
    }
    const LaneSample *a=&line->samples[at];
    float side=across(a,pos);
    if(!isfinite(side) || side < -a->left-2*half_width || side>a->right+2*half_width) {
        drag_lanes_reset(r);return 0;
    }
    int from=nearest_slot(a,side,0,0);
    if(from<2 || from>5) {drag_lanes_reset(r);return 0;}
    int check=at;
    if(direction) {
        /* Only a held request enters 0x41d720. 0x419a34 tests each
         * entry against its own tangent. A single increment can miss
         * entries on a short join or a long filled chord. */
        check=project(line,at,end,pos,from,NULL,NULL);
        while(check<=end && along(&line->samples[check],pos[0],pos[1])>0)check++;
        if(check>end) {drag_lanes_reset(r);return 0;}
    }
    int selected=choose_slot(r,line,at,end,check,side,from,station,(direction>0)-(direction<0));
    if(selected<2 || selected>5) {drag_lanes_reset(r);return 0;}
    r->selected=selected;
    *aim=(DragLaneAim){.node=a->node,.validation_node=line->samples[check].node,
        .lane=steering_lane(a,from),.closest=from,.selected=selected,.position=position,.side=side,.offset=a->offset[selected-2]};
    /* Held steering sees the old chain. Attach there in the newly selected
     * slot before resolving the next branch (0x42879a, 0x4287ac). Beyond
     * the junction a forward walk cannot return to the other arm. */
    int next=r->index[selected-2];
    float start;
    project(line,at,end,pos,selected,&start,NULL);
    int raw=raw_index(line,closest_station(line,at,end,start));
    if(prev!=next && line->fork>=0) {
        int node=line->samples[raw].node;
        if(line->reverse?node>=line->fork:node<=line->fork) {
            /* The shared raw tag came from the old chain. Never reselect
             * the tag against the other arm in the same update. */
            const LaneLine *other=r->lines[next];
            raw=transferred_index(other,node);
            if(raw==other->count) {drag_lanes_reset(r);return 0;}
            r->active=next;line=other;
        }
    }
    r->cached=raw;
    r->end=window_end(line,raw,speed);
    int last=r->end;
    int attached=project(line,raw,last,pos,selected,NULL,NULL);
    /* The path uses prepared entries. The first point belongs to the entry
     * after the nearest one, even if we have not reached that nearest node.
     * Each new lateral value is an error relative to the selected lane. */
    const LaneSample *origin=&line->samples[attached];
    float error=across(origin,pos)-lane_offset(origin,selected);
    /* Measure the yaw budget about the requested centre line. A bend or
     * a widening fork can move that centre even with no steering input.
     * Use the same horizon as the aim, without the lateral approach to
     * the lane. The raw tangent remains usable at a closure or the end. */
    aim->lane.offset_error=error;
    if(aim->lane.room>0 && look_m>0) {
        float here=origin->station+along(origin,pos[0],pos[1]);
        int k=closest_station(line,attached,last,here+look_m);
        const LaneSample *b=&line->samples[k];
        if(b->mask&(1u<<(selected-2))) {
            float centre=lane_offset(b,selected);
            float dx=b->x+b->tx*b->advance+b->ty*centre-pos[0]+origin->ty*error;
            float dy=b->y+b->ty*b->advance-b->tx*centre-pos[1]-origin->tx*error;
            if(dx*origin->tx+dy*origin->ty>0) {
                float distance=hypotf(dx,dy);
                aim->lane.tangent[0]=dx/distance;
                aim->lane.tangent[1]=dy/distance;
            }
        }
    }
    float gradient=fmaxf(.25f,.75f-.005f*speed*2.237f);
    DragPathPoint path[20];
    int count=0;
    for(int k=attached<last?attached+1:last; k<=last && count<20; k++) {
        const LaneSample *b=&line->samples[k];
        float step=gradient*(k?b->station-line->samples[k-1].station:0);
        float centre=lane_offset(b,selected),margin=half_width+1;
        float low=fminf(0,margin-b->left-centre),high=fmaxf(0,b->right-centre-margin);
        float next=fmaxf(low,fminf(high,step_offset(error,0,step)));
        if(fabsf(next)>.001f && error*(next-error)>0)gradient=0;
        error=next;
        float lateral=centre+error;
        DragPathPoint q={{b->x+b->tx*b->advance+b->ty*lateral,
                          b->y+b->ty*b->advance-b->tx*lateral,
                          b->z+b->grade*b->advance+b->slope*lateral},k};
        if(drag_path_accept(path,count,pos,&q))path[count++]=q;
    }
    int target=drag_path_aim(path,count,pos,vel,look_m,seconds,aim->target);
    if(target<0)return 0;
    aim->target_node=line->samples[path[target].sample].node;
    return 1;
}
