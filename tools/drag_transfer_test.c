/* Public lane selection and chassis transfer on an invented flat straight. */
#include "drag_lanes.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { COUNT=80 };
typedef struct {
    AiRoadNet net; AiTrafficNode nodes[COUNT]; AiEventLink links[COUNT][2];
    float xy[2*COUNT]; int next[COUNT];
} Fixture;
static void setup(Fixture *f) {
    memset(f,0,sizeof *f);
    f->net.n=COUNT;f->net.xy=f->xy;f->net.next=f->next;
    f->net.traffic_nodes=f->nodes;f->net.event_links=f->links;
    for(int i=0;i<COUNT;i++) {
        AiTrafficNode *n=&f->nodes[i];
        f->xy[2*i]=20.f*i;f->next[i]=i+1<COUNT?i+1:-1;
        f->links[i][0].target=f->links[i][1].target=-1;
        n->flags=1u<<27;n->distance=20.f*i;n->tangent_x=32766;
        n->width_negative=n->width_positive=2048;
        for(int k=0;k<4;k++) {
            n->lanes[k]=n->lanes[k+4]=1;
            n->slot_center[k]=n->slot_center[k+4]=(int8_t)(-96+64*k);
        }
    }
}
static void run(float kmh,int direction,int held,int longest,float lat) {
    Fixture f;setup(&f);
    DragLanes *road=drag_lanes_prepare(&f.net,0,NULL);assert(road);
    const PhysVehicle vehicle={.accel=1,.brake=1,.steer=.92f,.lat=lat,.pitch_load=1,.roll_load=1};
    float pace=kmh/3.6f,vel[2]={pace/PHYS_TICKRATE,0};
    float pos[3]={100,direction>0?6.f:-6.f,0},heading=0,speed=vel[0],steer=0;
    int release_slot=-1;DragLaneAim aim;
    /* At low speed allow the same travel distance for settling. */
    int settle=(int)fmaxf(240,80*PHYS_TICKRATE/pace);
    for(int tick=0;tick<held+settle;tick++) {
        int input=tick<held?direction:0;
        assert(drag_lanes_aim(road,pos,vel,1,pace,25,pos[0],6+tick/PHYS_TICKRATE,input,&aim));
        if(tick==held)release_slot=aim.selected;
        if(tick>=held)assert(aim.selected==release_slot);
        float cmd=phys_drag_steer(pos,vel,heading,steer,aim.target,&aim.lane,&PHYS_SURF_ROAD,&vehicle);
        steer=phys_steer_response(steer,cmd);
        phys_stage1_chassis_step(pos,vel,&heading,&speed,steer,0,&PHYS_SURF_ROAD,&vehicle);
        float norm=hypotf(vel[0],vel[1]);assert(isfinite(norm) && norm>0);
        vel[0]*=pace/(PHYS_TICKRATE*norm);vel[1]*=pace/(PHYS_TICKRATE*norm);
        speed=vel[0]*cosf(heading)+vel[1]*sinf(heading);
        assert(isfinite(pos[0]) && isfinite(pos[1]) && isfinite(heading));
    }
    if(held==1)assert(release_slot==(direction>0?3:4));
    if(held==longest)assert(release_slot==(direction>0?5:2));
    assert(fabsf(pos[1]+aim.offset)<.5f);
    drag_lanes_free(road);
}
int main(void) {
    const float speeds[]={40,80,120,200};
    for(int s=0;s<4;s++)for(int d=-1;d<=1;d+=2) {
        int longest=s?200:260;
        float lat=s?1.10f:.90f;
        run(speeds[s],d,1,longest,lat);
        for(int held=4;held<=longest;held+=4)run(speeds[s],d,held,longest,lat);
    }
    puts("drag transfer: PASS");return 0;
}
