#include "drag_lanes.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { N=13 };
typedef struct {
    AiRoadNet net; AiEventLink links[N][2];
    float xy[N*2]; int next[N]; AiTrafficNode node[N];
} RoadFixture;
static void fixture(RoadFixture *f,int reverse) {
    memset(f,0,sizeof *f);
    f->net.event_links=f->links;f->net.n=N;f->net.xy=f->xy;f->net.next=f->next;f->net.traffic_nodes=f->node;
    const int8_t centres[4]={-96,-32,32,96};
    for(int i=0;i<N;i++) {
        f->xy[2*i]=(float)(10*i);f->next[i]=i+1<N?i+1:-1;
        AiTrafficNode *n=&f->node[i];n->flags=1u<<27;f->links[i][0].target=f->links[i][1].target=-1;
        n->road_start=0;n->distance=(float)(10*i);
        n->tangent_x=32766;n->width_negative=n->width_positive=2048;n->reversed=reverse;
        for(int k=0;k<4;k++) {
            n->lanes[k]=n->lanes[k+4]=1;
            n->slot_center[k]=n->slot_center[k+4]=centres[k];
        }
    }
}
static int forward_aim(DragLanes *road,const float pos[3],float half_width,float speed,
                       float look,float station,int direction,DragLaneAim *out) {
    const float vel[2]={speed,0};
    return drag_lanes_aim(road,pos,vel,half_width,speed,look,station,6,direction,out);
}
static DragLaneAim aim(DragLanes *road,float x,float y,float look,float station,int direction) {
    float pos[3]={x,y,0};DragLaneAim result;
    assert(forward_aim(road,pos,1,15,look,station,direction,&result));
    return result;
}
static int close_to(float a,float b) { return fabsf(a-b)<.01f; }
static void directions(void) {
    for(int reverse=0;reverse<2;reverse++) {
        RoadFixture f;fixture(&f,reverse);
        DragLanes *road=drag_lanes_prepare(&f.net,reverse,NULL);assert(road);
        float sign=reverse?1.f:-1.f;
        DragLaneAim a=aim(road,50,sign*2,0,20,0);
        assert(a.closest==4 && a.selected==4 && close_to(a.offset,2));
        assert(close_to(a.lane.room,1.5f) && close_to(a.lane.offset_error,0));
        assert(close_to(a.target[0],50) && close_to(a.target[1],sign*2));
        drag_lanes_free(road);
        road=drag_lanes_prepare(&f.net,reverse,NULL);assert(road);
        a=aim(road,50,0,0,20,0);
        assert(a.closest==3 && a.selected==3); /* exact tie */
        drag_lanes_free(road);
        for(int i=0;i<N;i++)f.node[i].lanes[(reverse?4:0)+1]=0;
        road=drag_lanes_prepare(&f.net,reverse,NULL);assert(road);
        a=aim(road,50,0,0,20,0);
        assert(a.closest==4 && a.selected==4); /* closed slot is skipped */
        drag_lanes_free(road);
    }
}
static void lane_bend(void) {
    RoadFixture f;fixture(&f,0);
    /* Slot 2 moves a metre to the right over the next 20 metres.
     * A road bend must not consume lane-change steering authority. */
    f.node[6].slot_center[0]=-88;
    for(int i=7;i<N;i++)f.node[i].slot_center[0]=-80;
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,50,6,20,20,0);
    assert(a.selected==2 && a.lane.tangent[0]>.99f);
    assert(close_to(a.lane.tangent[1],-.05f));
    drag_lanes_reset(road);
    a=aim(road,50,-6,20,20,-1);
    /* The chord follows the destination centre, independent of how
     * far the driver has travelled across the intervening lanes. */
    assert(a.selected==2 && close_to(a.lane.offset_error,12));
    assert(close_to(a.lane.tangent[1],-.05f));
    drag_lanes_free(road);
}
static void steering(void) {
    RoadFixture f;fixture(&f,0);DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,50,2,0,20,1);
    assert(a.closest==3 && a.selected==5);
    assert(close_to(a.lane.room,1.5f) && close_to(a.lane.offset_error,-8));
    a=aim(road,50,2,0,20,1);assert(a.selected==5); /* no lane beyond edge */
    a=aim(road,50,2,0,20,0);assert(a.selected==4); /* origin excluded on release */
    a=aim(road,50,-1.5f,0,20,0);assert(a.selected==4); /* exactly .5 m stays excluded */
    a=aim(road,50,2,0,20,0);assert(a.selected==4);
    a=aim(road,50,-1.6f,0,20,0);assert(a.selected==4);
    a=aim(road,50,2,0,20,0);assert(a.selected==3); /* exclusion cleared */
    a=aim(road,50,2,0,20,-1);assert(a.selected==2);
    a=aim(road,50,2,0,20,1);assert(a.selected==5); /* change direction */
    drag_lanes_free(road);
}
static void restrictions_and_target(void) {
    RoadFixture f;fixture(&f,0);
    DragLaneLimits limits={.count=1,.event=999,.row={{3,4,0,10,30}}};
    DragLanes *road=drag_lanes_prepare(&f.net,0,&limits);assert(road);
    DragLaneAim a=aim(road,50,2,0,20,1);assert(a.selected==3);
    a=aim(road,50,2,0,31,1);assert(a.selected==5);
    drag_lanes_free(road);
    fixture(&f,0);
    f.node[6].slot_center[2]=64;
    for(int i=6;i<N;i++) {
        f.xy[2*i]=60;f.xy[2*i+1]=10.f*(i-6);
        f.node[i].tangent_x=0;f.node[i].tangent_y=32766;
    }
    road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    a=aim(road,50,-2,10,20,0);
    assert(a.selected==4 && a.target_node==6);
    float len=hypotf(14,2);
    assert(close_to(a.target[0],50+140/len) && close_to(a.target[1],-2+20/len));
    drag_lanes_free(road);
}
static void cutoff(void) {
    /* Controller 2 can move when both slots end at the same station,
     * or the target gains less than 25 m. A slot ending earlier is vetoed. */
    for(int variant=0;variant<3;variant++) {
        RoadFixture f;fixture(&f,0);
        int close=5+variant;
        for(int i=6;i<N;i++)f.node[i].lanes[1]=0; /* source cutoff 50 */
        for(int i=close;i<N;i++)f.node[i].lanes[2]=0; /* target 40, 50 or 60 */
        for(int i=0;i<N;i++)f.node[i].lanes[3]=0;
        DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
        DragLaneAim a=aim(road,30,2,0,20,1);
        assert(a.closest==3 && a.selected==(variant?4:3));
        drag_lanes_free(road);
    }
    RoadFixture f;fixture(&f,0);
    f.node[4].lanes[2]=0;
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,34.9f,2,0,20,1);
    assert(a.node==3 && a.validation_node==4 && a.selected==3);
    drag_lanes_free(road);
    fixture(&f,0);road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    a=aim(road,110,2,0,20,1);assert(a.selected==5); /* finite route tail */
    a=aim(road,110,2,0,20,0);assert(a.selected==4);
    float offroad[3]={110,100,0};DragLaneAim ignored;
    assert(!forward_aim(road,offroad,1,15,0,20,0,&ignored));
    a=aim(road,110,2,0,20,0);assert(a.selected==3); /* failed projection resets exclusion */
    drag_lanes_free(road);
}
static void prior_window(void) {
    /* At 30 m the closest generated entry has raw tag zero. From there
     * the 125 m list ends at 133 m, before the target disappears at 147.
     * Starting a fresh window at the validation sample would veto a legal
     * change. A faster preparation must affect only the following tick. */
    RoadFixture f;fixture(&f,0);
    for(int i=0;i<N;i++) {
        if(i)f.xy[2*i]=49+14*(i-1);
        f.node[i].lanes[3]=0;
        if(i>=8)f.node[i].lanes[2]=0;
    }
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    float p[3]={30,2,0};DragLaneAim a;
    assert(forward_aim(road,p,1,15,12,30,0,&a));
    assert(a.node==0 && a.closest==3 && a.selected==3);
    assert(forward_aim(road,p,1,60,12,30,1,&a));
    assert(a.node==0 && a.validation_node==0 && a.selected==4);
    assert(forward_aim(road,p,1,15,12,30,1,&a));
    assert(a.node==0 && a.selected==3);
    drag_lanes_free(road);

    /* The source can close between the cached and forward samples. An
     * open target then remains reachable even inside a veto interval. */
    fixture(&f,0);
    for(int i=0;i<N;i++) {
        if(i>=4)f.node[i].lanes[1]=0;
        f.node[i].lanes[3]=0;
    }
    DragLaneLimits limits={.count=1,.event=999,.row={{3,4,0,10,30}}};
    road=drag_lanes_prepare(&f.net,0,&limits);assert(road);
    a=aim(road,34.9f,2,0,20,1);
    assert(a.node==3 && a.validation_node==4 && a.closest==3 && a.selected==4);
    drag_lanes_free(road);
}
static void validation_and_recovery(void) {
    /* The lower entry is closest in 3D. In XY the car has already
     * passed two closely spaced entries on the raised stretch. */
    RoadFixture f;fixture(&f,0);
    f.xy[6]=21;f.xy[8]=22;f.xy[10]=25;
    for(int i=3;i<N;i++)f.node[i].height_eighths=48;
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,20,2,5,20,0);
    assert(a.node==2);
    a=aim(road,23,2,5,23,1);
    assert(a.node==2 && a.validation_node==5 && a.selected==5);
    drag_lanes_free(road);

    fixture(&f,0);road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    a=aim(road,100,2,5,100,1);assert(a.node==10 && a.selected==5);
    drag_lanes_reset(road);
    a=aim(road,10,2,5,10,0);assert(a.node==1 && a.selected==3);
    drag_lanes_free(road);
    drag_lanes_reset(NULL);
}
static void joining(void) {
    RoadFixture f;fixture(&f,0);
    f.links[5][0]=(AiEventLink){7,2};
    for(int i=6;i<N;i++)f.node[i].road_start=6;
    f.next[5]=-1;
    /* Enter one sample into the next road. A sub-three-metre join drops
     * the prior endpoint and retains the destination at its raw station. */
    f.xy[14]=52;
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,50,2,2,0,0);
    /* The next sample is generated at +8 from the destination. */
    assert(a.node==7 && a.target_node==7 && close_to(a.position,50));
    assert(close_to(a.target[0],52) && close_to(a.target[1],2));
    drag_lanes_free(road);
    f.links[5][0].target=-1;assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.links[5][0].target=N;assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.links[5][0].target=1;assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.links[5][0]=(AiEventLink){7,2|(1u<<18)};
    assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.links[5][1]=(AiEventLink){7,2};
    road=drag_lanes_prepare(&f.net,0,NULL);assert(road);drag_lanes_free(road);
    f.node[8].flags=0;assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.node[8].flags=1u<<27;f.links[5][1].flags=2|(1u<<23);
    assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.links[5][1].flags=2|(1u<<26);
    assert(!drag_lanes_prepare(&f.net,0,NULL));
    f.links[5][1].flags=2;
    memset(f.node[8].lanes,0,sizeof f.node[8].lanes);
    assert(!drag_lanes_prepare(&f.net,0,NULL));
}
/* A late move between arms must attach by position, not the old arm's index. */
static void neutral_at_end(void) {
    /* The last tangent is already behind the car but its height favours
     * the preceding entry. Neutral should keep the prior exclusion even
     * though a forward change lookup would run off the prepared list. */
    RoadFixture f;fixture(&f,0);
    f.node[12].tangent_x=0;f.node[12].tangent_y=32766;
    f.node[12].height_eighths=48;
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,109,2,0,109,1);
    assert(a.selected==5);
    a=aim(road,119,2,0,119,0);
    assert(a.closest==3 && a.selected==4);
    drag_lanes_free(road);
}
static void late_conditional_switch(void) {
    RoadFixture f;fixture(&f,0);
    f.xy[14]=52;
    for(int i=7;i<N;i++)f.node[i].road_start=7;
    f.links[5][0]=(AiEventLink){7,4};
    f.next[6]=-1;f.links[6][0]=(AiEventLink){8,2};
    f.node[7].lanes[0]=f.node[7].lanes[1]=0;
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim a=aim(road,40,2,0,40,0);
    assert(a.selected==3 && a.node==4);
    a=aim(road,50,2,0,50,0);
    assert(a.selected==3 && a.node==4); /* reattach there for the next update */
    a=aim(road,50,2,0,50,0);
    assert(a.selected==3 && a.node==5);
    a=aim(road,50,-2,0,50,0);
    assert(a.closest==4 && a.selected==4);
    a=aim(road,52,-2,0,52,0);
    assert(a.selected==4 && a.node==7);
    drag_lanes_free(road);
}
static void generated(void) {
    /* The 49 m chord's intermediate samples keep the earlier node tag.
     * The downstream tangent turns at the end of the chord. Using that
     * tangent half a chord early would change the nearest slot. */
    RoadFixture f;fixture(&f,0);
    for(int i=1;i<N;i++) {
        f.xy[2*i]+=39;
        f.node[i].tangent_x=32510;
        f.node[i].tangent_y=-4096;
        f.xy[2*i+1]=-1.25f*(i-1);
    }
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    DragLaneAim x=aim(road,25,-2,4,0,0);
    assert(x.node==0 && x.closest==4 && x.target_node==0);
    assert(close_to(x.position,25) && close_to(x.target[0],29));
    x=aim(road,44,-2,4,0,0);assert(x.node==0 && x.closest==4);
    x=aim(road,45,-2,4,0,0);assert(x.node==0 && x.closest==4); /* preceding attachment */
    x=aim(road,46,-2,4,0,0);assert(x.node==1 && x.closest==4);
    drag_lanes_free(road);
}
static void grade_and_range(void) {
    RoadFixture f;fixture(&f,0);
    const float mph[4]={0,50,100,120},step[4]={7.5f,5,2.5f,2.5f};
    for(int k=0;k<4;k++) {
        float p[3]={24,2,0};DragLaneAim a;
        DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
        assert(forward_aim(road,p,1,mph[k]/2.237f,4,0,1,&a));
        /* Node 2 is nearest. Slew over the full ten-metre spacing,
         * then consume four metres on the leg from the actual car. */
        float fwd=4/hypotf(6,step[k]);
        assert(a.selected==5 && a.target_node==3 && close_to(a.target[0],24+6*fwd) &&
               close_to(a.target[1],2-step[k]*fwd));
        drag_lanes_free(road);
    }
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    float p[3]={-50,10,0};DragLaneAim a;
    assert(forward_aim(road,p,1,0,4,0,0,&a) && close_to(a.target[0],-50+240/hypotf(60,4)));
    p[1]=nextafterf(10,INFINITY);assert(!forward_aim(road,p,1,0,4,0,0,&a));
    p[1]=0;p[0]=nextafterf(-50,-INFINITY);assert(!forward_aim(road,p,1,0,4,0,0,&a));
    p[0]=120;assert(forward_aim(road,p,1,0,4,0,0,&a));
    p[0]=nextafterf(120,INFINITY);assert(!forward_aim(road,p,1,0,4,0,0,&a));
    drag_lanes_free(road);
}
/* Find the split from its authored outgoing links. Check each selectable
 * centre on the approach, in both directions. The inactive arm must not
 * influence the target, even though its road covers the same stations. */
static void installed_split(const AiRoadNet *net,int reverse) {
    int fork=-1,turn=-1,through=-1,step=reverse?-1:1;
    assert(net->event_links);
    for(int i=0;i<net->n;i++)for(int j=0;j<2;j++) {
        const AiEventLink *link=&net->event_links[i][j];
        if(!(net->traffic_nodes[i].flags&(1u<<27)) || link->target<0 ||
           (int)((link->flags>>18)&1u)!=reverse || (link->flags&15u)!=4)continue;
        assert(fork<0);fork=i;turn=link->target;
    }
    assert(fork>=0 && fork+step>=0 && fork+step<net->n);
    for(int j=0;j<2;j++) {
        const AiEventLink *link=&net->event_links[fork+step][j];
        if(link->target>=0 && (int)((link->flags>>18)&1u)==reverse && (link->flags&15u)==2)
            through=link->target;
    }
    assert(through>=0 && turn!=through);
    int before=fork-2*step;
    assert(before>=0 && before<net->n);
    const AiTrafficNode *a=net->traffic_nodes+before;
    const AiTrafficNode *t=reverse?a-1:a;
    float dx=t->tangent_x*step/32766.f,dy=t->tangent_y*step/32766.f;
    float vel[2]={25*dx,25*dy};
    for(int k=0;k<4;k++) {
        int raw=k+4*reverse;
        float offset=0;
        assert(ai_traffic_slot_offset(a,raw,&offset));
        float p[3]={net->xy[2*before]+dy*offset,net->xy[2*before+1]-dx*offset,a->height_eighths/8.f};
        DragLanes *road=drag_lanes_prepare(net,reverse,NULL);assert(road);
        DragLaneAim x;
        assert(drag_lanes_aim(road,p,vel,1,25,180,0,6,0,&x));
        int dest=net->traffic_nodes[turn].lanes[raw]?turn:through;
        assert(dest>=0 && dest<net->n && net->traffic_nodes[dest].lanes[raw]);
        assert(x.node==before && x.selected==k+2 && x.target_node>=0 && x.target_node<net->n);
        assert(net->traffic_nodes[x.target_node].road_start==net->traffic_nodes[dest].road_start);
        drag_lanes_free(road);
    }
    /* The conditional arm replaces the fork tag with a short join.
     * Approach on the through arm, then cross onto the optional arm at
     * that exact tag, as can happen after contact with another car. */
    for(int k=0;k<4;k++) {
        int raw=k+4*reverse;
        if(!net->traffic_nodes[turn].lanes[raw])continue;
        int other=k<2?k+2:k-2;
        assert(!net->traffic_nodes[turn].lanes[other+4*reverse]);
        DragLanes *road=drag_lanes_prepare(net,reverse,NULL);assert(road);
        DragLaneAim x;
        for(int step_no=0;step_no<5;step_no++) {
            int at=step_no?fork:before;
            const AiTrafficNode *n=net->traffic_nodes+at;
            const AiTrafficNode *dir=reverse?n-1:n;
            float offset=0;
            int dest=step_no<3?other:k;
            assert(ai_traffic_slot_offset(n,dest+4*reverse,&offset));
            float p[3]={net->xy[2*at]+step*dir->tangent_y*offset/32766.f,
                        net->xy[2*at+1]-step*dir->tangent_x*offset/32766.f,n->height_eighths/8.f};
            assert(drag_lanes_aim(road,p,vel,1,25,100,0,6,0,&x));
            if(step_no==2)assert(x.node==fork && x.selected==other+2);
            if(step_no==3)assert(x.node==fork && x.selected==k+2);
            if(step_no==4)assert(x.node==turn && x.selected==k+2);
        }
        drag_lanes_free(road);
    }
}
static void installed(const char *tracks) {
    for(int family=4200;family<=4220;family+=10)for(int variant=1;variant<=3;variant++)
    for(int reverse=0;reverse<2;reverse++) {
        AiRoadNet net={0};assert(ai_roads_load_event(&net,tracks,family+variant,reverse)>0);
        DragLanes *road=drag_lanes_prepare(&net,reverse,NULL);assert(road);
        if(family==4200)installed_split(&net,reverse);
        int found=0;
        for(int i=0;i<net.n && !found;i++) {
            float p[3]={net.xy[2*i],net.xy[2*i+1],net.traffic_nodes[i].height_eighths/8.f};
            DragLaneAim a;
            if(forward_aim(road,p,1,15,10,0,0,&a) && a.closest>=2 && a.closest<=5 &&
               a.selected>=2 && a.selected<=5 && isfinite(a.position) && a.position>=0 &&
               isfinite(a.target[0]) && isfinite(a.target[1]))found=1;
        }
        assert(found);drag_lanes_free(road);ai_roads_free(&net);
    }
}
static void invalid(void) {
    RoadFixture f;fixture(&f,0);DragLaneAim a;float p[3]={0,0,0};
    assert(!drag_lanes_prepare(NULL,0,NULL));
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    assert(!forward_aim(NULL,p,1,15,10,0,0,&a));
    assert(!forward_aim(road,NULL,1,15,10,0,0,&a));
    assert(!forward_aim(road,p,1,15,10,0,0,NULL));
    const float valid[2]={1,0},invalid_v[2]={0,NAN};
    assert(!drag_lanes_aim(road,p,NULL,1,15,10,0,0,0,&a));
    assert(!drag_lanes_aim(road,p,invalid_v,1,15,10,0,0,0,&a));
    assert(!drag_lanes_aim(road,p,valid,1,15,10,0,NAN,0,&a));
    p[0]=NAN;assert(!forward_aim(road,p,1,15,10,0,0,&a));
    drag_lanes_free(road);
}
int main(int argc,char **argv) {
    assert(argc<=2);
    directions();lane_bend();steering();restrictions_and_target();cutoff();prior_window();validation_and_recovery();joining();late_conditional_switch();neutral_at_end();generated();grade_and_range();invalid();
    if(argc==2)installed(argv[1]);
    puts("drag lanes: PASS");return 0;
}
