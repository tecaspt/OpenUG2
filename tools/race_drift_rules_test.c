#include "race_rules.h"
#include "race.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int near(float a,float b){return fabsf(a-b)<.0002f;}
static void put_word(unsigned char *p,uint32_t word) {
    for(int k=0;k<4;k++)p[k]=(unsigned char)(word>>(8*k));
}
static void test_downhill(void) {
    enum { ROW = 52, SIZE = RR_DOWNHILL_COURSES*ROW };
    unsigned char fixture[2*SIZE]={0};
    for(int k=0;k<RR_DOWNHILL_COURSES;k++) {
        unsigned char *row=fixture+k*ROW;
        put_word(row,RR_DOWNHILL_FIRST+k);
        for(int i=0;i<12;i++) {
            float value=1000.f+100*k+10*i;
            uint32_t bits;
            memcpy(&bits,&value,sizeof bits);
            put_word(row+4+4*i,bits);
        }
    }
    RrDownhillData data;
    assert(!rr_downhill_parse(fixture,SIZE-1,&data) && !data.loaded);
    assert(rr_downhill_parse(fixture,SIZE,&data));
    memcpy(fixture+SIZE,fixture,SIZE);
    RrDownhillData ambiguous;
    assert(!rr_downhill_parse(fixture,sizeof fixture,&ambiguous) && !ambiguous.loaded);
    char names[RR_RACER_NAME_COUNT][32];
    for(int k=0;k<RR_RACER_NAME_COUNT;k++)snprintf(names[k],32,"Driver %d",k);
    RrDownhillRivals rivals;
    rr_downhill_init(&rivals,&data,4176,1,0,1,2,names,7);
    assert(rivals.count==3 && rivals.score[0]==1250);
    assert(near(rivals.score[1],1187.5f) && near(rivals.score[2],1125));
    for(int k=0;k<rivals.count;k++)for(int j=0;j<k;j++)
        assert(strcmp(rivals.name[k],rivals.name[j]));
    assert(rr_downhill_place(&rivals,0)==4);
    assert(rr_downhill_place(&rivals,1150)==3);
    assert(rr_downhill_place(&rivals,1200)==2);
    assert(rr_downhill_place(&rivals,1251)==1);
    assert(rivals.score[0]==1250);
    rr_downhill_init(&rivals,&data,4176,2,0,1,2,names,7);
    assert(!rivals.count);
    rr_downhill_init(&rivals,&data,4176,1,1,1,2,names,7);
    assert(!rivals.count);
    rr_downhill_init(&rivals,&data,4180,1,0,1,2,names,7);
    assert(!rivals.count);
    /* a folder without a readable program still gives everybody rivals, in rising difficulty */
    assert(!rr_downhill_load("/nonexistent",&data) && data.loaded);
    for(int course=0;course<RR_DOWNHILL_COURSES;course++)for(int car=0;car<4;car++) {
        const float *row=data.score[course][car];
        assert(row[0]>=10000 && row[0]<row[1] && row[1]<row[2] && row[2]<=RR_SCORE_LIMIT);
        assert(!car || row[1]<data.score[course][car-1][1]);
    }
    rr_downhill_init(&rivals,&data,4174,1,0,0,1,names,7);assert(rivals.count==3 && rivals.score[0]==60000);
    const char *exe=getenv("OPENUG2_DRIFT_EXE");
    const char *root=getenv("OPENUG2_DATA");
    if(exe && *exe && root && *root) {
        assert(rr_downhill_load(root,&data) && rr_racer_names_load(root,names));
        rr_downhill_init(&rivals,&data,4174,1,0,0,1,names,7);
        assert(rivals.count==3 && rivals.score[0]==60000);
        puts("race_drift_rules_test: original downhill executable rows and installed names PASS");
    }
}
int main(void) {
    assert(rr_drift_angle(0,-.001f,.001f)==0 && rr_drift_angle(5,5,7.07f)>.78f);   /* standing still is no slide */
    test_downhill();
    /* A missing collision index and no traffic supply neutral inputs. Compare
       the actual scoring update with the legacy path over repeated ticks. */
    RrDrift legacy_neutral={0},supplied_neutral={0};
    for(int tick=0;tick<300;tick++) {
        float velocity[2]={tick<180?.4f:-.4f,.16f};
        RrDriftInputs neutral=rr_drift_inputs_default();
        race_drift_step_class(&legacy_neutral,velocity,0,0,0,0,1.0f/60,0);
        race_drift_step_supplied(&supplied_neutral,velocity,0,1.0f/60,&neutral);
        assert(legacy_neutral.bank==supplied_neutral.bank &&
               legacy_neutral.chain==supplied_neutral.chain &&
               legacy_neutral.raw_chain==supplied_neutral.raw_chain &&
               legacy_neutral.state==supplied_neutral.state &&
               legacy_neutral.directional_active==supplied_neutral.directional_active);
    }
    const uint16_t events[]={4001,4003,4104,4083};
    assert(rr_drift_route_segment_allowed(NULL,0,0,4001));
    assert(rr_drift_route_segment_allowed(events,4,0,4083));
    assert(!rr_drift_route_segment_allowed(events,4,0,4002));
    assert(!rr_drift_route_segment_allowed(events,0,4,4001));
    assert(rr_drift_route_segment_allowed(events,0,4,4002));
    assert(rr_drift_route_segment_allowed(events,4,4,4001));
    unsigned char segment_record[220]={0},barrier[1]={1};uint16_t decoded_ids[7];
    RrDriftRouteSegment decoded;RrDriftRouteBounds decoded_bounds;
    float unit=1;memcpy(segment_record+0x64,&unit,4);
    segment_record[0x1e]=2;segment_record[0x20]=2;segment_record[0x22]=1;segment_record[0x24]=1;segment_record[0x26]=1;
    segment_record[0xac]=1;segment_record[0xae]=0xa1;segment_record[0xaf]=0x0f;segment_record[0xbc]=1;
    assert(rr_drift_route_decode_segment(segment_record,sizeof segment_record,2,2,barrier,1,&decoded,&decoded_bounds,decoded_ids));
    assert(decoded.barrier_blocked && decoded.links[0][0].segment==1 && decoded.links[0][0].direction==1);
    assert(decoded.event_ids[0]==4001 && decoded_bounds.start==0 && decoded_bounds.end==2);
    segment_record[0x26]=2;
    assert(!rr_drift_route_decode_segment(segment_record,sizeof segment_record,2,2,barrier,1,&decoded,&decoded_bounds,decoded_ids));
    assert(!rr_drift_route_decode_segment(segment_record,219,2,2,barrier,1,&decoded,&decoded_bounds,decoded_ids));
    unsigned char node_record[24]={0};RrDriftRouteNode decoded_node;
    node_record[8]=1;node_record[10]=5;node_record[11]=20;
    for(int k=0;k<3;k++){node_record[12+2*k]=255;node_record[13+2*k]=255;}
    assert(rr_drift_route_decode_node(node_record,sizeof node_record,2,2,&decoded_node));
    assert(decoded_node.segment==1 && decoded_node.links[0]==-1 && decoded_node.lower_gate==5);
    node_record[12]=2;node_record[13]=0;
    assert(!rr_drift_route_decode_node(node_record,sizeof node_record,2,2,&decoded_node));
    unsigned char group_records[72]={0},group_active[2]={9,9};uint32_t group_hash=0x12345678;
    group_records[0x11]=1;group_records[0x14]=0x78;group_records[0x15]=0x56;
    group_records[0x16]=0x34;group_records[0x17]=0x12;group_records[36+0x11]=1;
    assert(rr_drift_route_barriers(group_records,sizeof group_records,&group_hash,1,group_active,2));
    assert(group_active[0]==1 && group_active[1]==0);
    group_records[0x11]=5;group_active[0]=9;
    assert(!rr_drift_route_barriers(group_records,sizeof group_records,&group_hash,1,group_active,2) && group_active[0]==9);
    unsigned char marker_rows[3*48]={0};RrDriftRouteMarker marker;
    for(int k=0;k<3;k++){marker_rows[48*k+8]=7;marker_rows[48*k+36]=3;}
    marker_rows[48+12]=2;marker_rows[96+12]=2;marker_rows[96+16]=0;marker_rows[96+17]=0;marker_rows[96+18]=0x80;marker_rows[96+19]=0x3f;
    assert(rr_drift_marker_select(marker_rows,sizeof marker_rows,7,3,2,&marker) && marker.slot==2 && marker.position[0]==1);
    assert(rr_drift_marker_select(marker_rows,sizeof marker_rows,7,3,9,&marker) && marker.slot==0);
    assert(!rr_drift_marker_select(marker_rows,sizeof marker_rows,7,4,0,&marker));
    assert(rr_drift_route_alternative(2.49f,5,20)==RR_DRIFT_ROUTE_KEEP);
    assert(rr_drift_route_alternative(2.5f,5,20)==RR_DRIFT_ROUTE_LINKS);
    assert(rr_drift_route_alternative(9.99f,5,20)==RR_DRIFT_ROUTE_LINKS);
    assert(rr_drift_route_alternative(10,5,20)==RR_DRIFT_ROUTE_SEARCH);
    assert(rr_drift_route_alternative(100,255,1)==RR_DRIFT_ROUTE_KEEP);
    assert(rr_drift_route_alternative_cost(3,40)==4);
    assert(rr_drift_route_alternative_cost(3,-60)==9);
    assert(rr_drift_route_delta(90,10,100,1)==-20);
    assert(rr_drift_route_delta(10,90,100,1)==20);
    assert(rr_drift_route_delta(50,0,100,1)==50);
    assert(rr_drift_route_delta(90,10,100,0)==80);
    assert(rr_drift_route_delta_with_half(.75f,0,1,1,1)==.75f);
    assert(rr_drift_route_delta(.75f,0,1,1)==-.25f);
    RrDriftRouteCandidate best={.node=0,.valid=1,.distance=10,.position=90};
    const RrDriftRouteCandidate alternatives[]={
        {.node=1,.valid=1,.distance=3,.position=10},
        {.node=2,.valid=1,.distance=1,.position=15,.lower_gate=255},
        {.node=3,.valid=1,.distance=2,.position=12}};
    best=rr_drift_route_choose_candidate(best,alternatives,3,100,1);
    assert(best.node==3 && best.distance==3);
    const float nodes[3][2]={{-1,0},{0,0},{1,0}},left_query[2]={-.8f,.5f},right_query[2]={.8f,1};
    int nearest;float interval_distance;
    assert(rr_drift_route_nearest_node(nodes,0,3,1,left_query,&nearest,&interval_distance));
    assert(nearest==0 && near(interval_distance,.5f));
    assert(rr_drift_route_nearest_node(nodes,0,3,1,right_query,&nearest,&interval_distance));
    assert(nearest==2 && near(interval_distance,1));
    assert(!rr_drift_route_nearest_node(nodes,0,1,0,left_query,&nearest,&interval_distance));
    int endpoint=-1;assert(near(rr_drift_route_interval(nodes[1],nodes[1],right_query,&endpoint),sqrtf(1.64f)) && endpoint==0);
    const float search_points[3][2]={{100,0},{20,0},{1,0}},origin[2]={0,0};
    RrDriftRouteBounds bounds[2]={
        {.start=0,.end=2,.active=1,.minimum={0,0},.maximum={100,0}},
        {.start=2,.end=3,.active=0,.minimum={1,0},.maximum={1,0}}};
    assert(rr_drift_route_nearest_active(search_points,3,bounds,2,origin,5,&nearest,&interval_distance));
    assert(nearest==1 && interval_distance==20);
    bounds[1].active=1;
    assert(rr_drift_route_nearest_active(search_points,3,bounds,2,origin,5,&nearest,&interval_distance));
    assert(nearest==2 && interval_distance==1);
    const float prior[2]={0,0},moved[2]={8,8},limit[2]={128,0},beyond[2]={128.01f,0};
    assert(rr_drift_route_update_due(moved,prior,16));
    assert(!rr_drift_route_update_due(moved,prior,16.01f));
    assert(rr_drift_route_reacquire(prior,prior,0));
    assert(!rr_drift_route_reacquire(limit,prior,1));
    assert(rr_drift_route_reacquire(beyond,prior,1));
    const float outline_start[2]={0,0},outline_forward[2]={5,0},outline_back[2]={-5,0};
    int first,second;
    assert(rr_drift_route_outline_pair(4,0,0,&first,&second) && first==0 && second==1);
    assert(rr_drift_route_outline_pair(4,0,2,&first,&second) && first==2 && second==3);
    assert(rr_drift_route_outline_pair(4,1,0,&first,&second) && first==3 && second==2);
    assert(rr_drift_route_outline_pair(4,1,2,&first,&second) && first==1 && second==0);
    assert(!rr_drift_route_outline_pair(4,1,3,&first,&second));
    assert(!rr_drift_route_outline_pair(1,0,0,&first,&second));
    const float direction_nodes[3][2]={{0,0},{2,0},{2,2}},zero_nodes[2][2]={{0,0},{0,0}};
    int direction;
    assert(rr_drift_route_initial_direction(outline_start,outline_forward,direction_nodes,3,0,&direction) && direction==0);
    assert(rr_drift_route_initial_direction(outline_start,outline_back,direction_nodes,3,0,&direction) && direction==1);
    assert(rr_drift_route_initial_direction(outline_start,outline_forward,direction_nodes,3,2,&direction) && direction==1);
    assert(rr_drift_route_initial_direction(outline_start,outline_start,zero_nodes,2,0,&direction) && direction==0);
    assert(!rr_drift_route_initial_direction(outline_start,outline_forward,direction_nodes,3,3,&direction));
    RrDriftRouteSegment route[4]={0};
    for(int n=0;n<4;n++)for(int g=0;g<2;g++)for(int k=0;k<4;k++)route[n].links[g][k].segment=-1;
    route[0].cost=1;route[1].cost=9;route[2].cost=2;route[3].cost=1;
    route[0].links[1][0]=(RrDriftRouteLink){1,0};route[0].links[1][1]=(RrDriftRouteLink){2,0};
    route[1].links[1][0]=(RrDriftRouteLink){3,0};route[2].links[1][0]=(RrDriftRouteLink){3,0};
    route[2].event_ids=events;route[2].allow_count=4;
    RrDriftRoutePath path;
    assert(rr_drift_route_find_path(route,4,0,0,3,4001,10,100,&path));
    assert(path.count==3 && path.segments[1]==2 && path.cost==4);
    assert(rr_drift_route_find_path(route,4,0,0,3,4002,10,100,&path));
    assert(path.count==3 && path.segments[1]==1 && path.cost==11);
    route[2].barrier_blocked=1;
    assert(rr_drift_route_find_path(route,4,0,0,3,4001,10,100,&path) && path.segments[1]==1);
    route[2].barrier_blocked=0;
    assert(rr_drift_route_find_path(route,4,0,0,3,4001,10,3,&path) && path.cost==4);
    assert(!rr_drift_route_find_path(route,4,0,0,3,4001,1,100,&path));
    route[1].cost=2;
    assert(rr_drift_route_find_path(route,4,0,0,3,4001,10,100,&path) && path.segments[1]==1);
    route[0].links[1][1].direction=1;route[2].links[0][0]=(RrDriftRouteLink){3,0};
    route[1].barrier_blocked=1;
    assert(rr_drift_route_find_path(route,4,0,0,3,4001,10,100,&path) && path.directions[1]==1);
    RrDriftRouteSegment branch[4]={0};RrDriftRouteAttachment attach[4]={0};
    for(int i=0;i<4;i++)for(int g=0;g<2;g++)for(int j=0;j<4;j++)branch[i].links[g][j].segment=-1;
    branch[0].cost=10;branch[2].cost=2;
    branch[0].links[1][0]=(RrDriftRouteLink){1,0};
    branch[0].links[1][1]=(RrDriftRouteLink){2,0};
    branch[2].links[1][0]=(RrDriftRouteLink){3,0};
    attach[1]=(RrDriftRouteAttachment){1,0,14};
    attach[3]=(RrDriftRouteAttachment){1,0,16};
    RrDriftRouteConnection connection;
    assert(rr_drift_route_find_connection(branch,attach,4,0,0,4001,15,1000,10,100,0,&connection));
    assert(connection.path.count==2 && connection.path.segments[1]==2 && connection.path.cost==12 && connection.end==16);
    attach[3].entry=15.9f;
    assert(!rr_drift_route_find_connection(branch,attach,4,0,0,4001,15,1000,10,100,0,&connection));
    attach[3].entry=0;
    assert(rr_drift_route_find_connection(branch,attach,4,0,0,4001,15,1000,10,20,1,&connection) && connection.end==20);
    attach[3].direction=1;
    assert(!rr_drift_route_find_connection(branch,attach,4,0,0,4001,15,1000,10,20,1,&connection));
    RrDriftRouteLink selection[5];int selection_count=0;
    assert(rr_drift_route_append_path(selection,&selection_count,5,0,&path));
    assert(selection_count==3 && selection[1].segment==2 && selection[1].direction==1);
    RrDriftRoutePath extension={.segments={3,4,0},.directions={0,1,0},.count=3};
    assert(!rr_drift_route_append_path(selection,&selection_count,5,0,&extension));
    assert(selection_count==4 && selection[3].segment==4 && selection[3].direction==1);
    selection_count=3;
    assert(rr_drift_route_append_path(selection,&selection_count,5,1,&extension));
    assert(selection_count==4 && selection[3].segment==4);
    selection_count=3;
    assert(!rr_drift_route_append_path(selection,&selection_count,3,1,&extension));
    assert(selection_count==3);
    const float route_points[4][2]={{0,0},{1,0},{2,0},{3,0}};
    const int owners[4]={0,0,1,1};
    const RrDriftRouteBounds route_bounds[2]={
        {.start=0,.end=2,.minimum={0,0},.maximum={1,0}},
        {.start=2,.end=4,.minimum={2,0},.maximum={3,0}}};
    const float route_outline[3][2]={{0,0},{2,0},{3,0}};
    RrDriftRouteSegment simple[2]={0};
    for(int n=0;n<2;n++)for(int g=0;g<2;g++)for(int k=0;k<4;k++)simple[n].links[g][k].segment=-1;
    simple[0].cost=simple[1].cost=1;
    simple[0].links[1][0]=(RrDriftRouteLink){1,0};
    simple[1].links[0][0]=(RrDriftRouteLink){0,1};
    assert(rr_drift_route_select_outline(route_points,owners,4,route_bounds,simple,2,route_outline,3,0,0,4001,selection,&selection_count,5));
    assert(selection_count==2 && selection[0].segment==0 && selection[1].segment==1 && selection[1].direction==0);
    assert(rr_drift_route_select_outline(route_points,owners,4,route_bounds,simple,2,route_outline,3,1,0,4001,selection,&selection_count,5));
    assert(selection_count==2 && selection[0].segment==1 && selection[1].segment==0 && selection[1].direction==1);
    simple[1].barrier_blocked=1;
    assert(!rr_drift_route_select_outline(route_points,owners,4,route_bounds,simple,2,route_outline,3,0,0,4001,selection,&selection_count,5));
    /* A better linked node changes the links consulted later in the same pass. */
    const float refine_points[6][2]={{0,0},{10,0},{0,5},{10,5},{0,6.5f},{10,6.5f}};
    RrDriftRouteNode refine_nodes[6]={0};
    RrDriftRouteBounds refine_bounds[3]={
        {.start=0,.end=2,.active=1,.minimum={0,0},.maximum={10,0}},
        {.start=2,.end=4,.active=1,.minimum={0,5},.maximum={10,5}},
        {.start=4,.end=6,.active=1,.minimum={0,6.5f},.maximum={10,6.5f}}};
    for(int i=0;i<6;i++) {
        refine_nodes[i].segment=i/2;
        refine_nodes[i].lower_gate=10;refine_nodes[i].upper_gate=100;
        for(int j=0;j<3;j++)refine_nodes[i].links[j]=-1;
    }
    refine_nodes[0].links[0]=2;refine_nodes[2].links[1]=4;
    const float refine_query[2]={5,6};RrDriftRouteCandidate refined;
    assert(rr_drift_route_refine(refine_points,refine_nodes,6,refine_bounds,3,refine_query,0,100,0,&refined));
    assert(refined.node==4 && near(refined.distance,1.5f));
    refine_nodes[0].links[0]=3;refine_nodes[3].lower_gate=255;
    refine_nodes[2].links[1]=-1;
    const float near_first[2]={1,6};
    assert(rr_drift_route_refine(refine_points,refine_nodes,6,refine_bounds,3,near_first,0,100,0,&refined));
    assert(refined.node==2);
    refine_nodes[0].upper_gate=10;
    assert(rr_drift_route_refine(refine_points,refine_nodes,6,refine_bounds,3,refine_query,0,100,0,&refined));
    assert(refined.node==4);
    /* Route-opposed heading and motion, with the retail angular boundaries. */
    assert(!rr_drift_wrong_way_geometry(0,20023,32768,11,4,0));
    assert(rr_drift_wrong_way_geometry(0,20024,20024,11,4,0));
    assert(!rr_drift_wrong_way_geometry(0,20024,20023,11,4,0));
    assert(!rr_drift_wrong_way_geometry(0,32768,32768,11,3,0));
    assert(rr_drift_wrong_way_geometry(0,32768,32768,10,3,1));
    assert(!rr_drift_wrong_way_geometry(0,32768,32768,10,4,0));
    assert(rr_drift_wrong_way_geometry(0,18204,18204,-11,0,1));
    assert(!rr_drift_wrong_way_geometry(0,18203,32768,-11,4,1));
    assert(rr_drift_wrong_way_geometry(65530,20018,20018,11,4,0));
    RrDriftWrongWay wrong;
    assert(rr_drift_wrong_way(1,-1,0,0,0,32768,32768,11,4,0,&wrong) && wrong.flag && !wrong.reset_requested);
    assert(rr_drift_wrong_way(1,0,0,0,0,32768,32768,11,4,0,&wrong) && !wrong.flag);
    assert(rr_drift_wrong_way(1,1,0,0,32768,32768,32768,11,4,0,&wrong) && !wrong.flag && wrong.direction_overridden);
    assert(rr_drift_wrong_way(1,2,1,0,0,32768,32768,11,4,0,&wrong) && !wrong.flag && wrong.reset_requested);
    assert(rr_drift_wrong_way(1,3,0,0,0,32768,32768,11,4,0,&wrong) && wrong.flag && wrong.reset_requested);
    assert(rr_drift_wrong_way(0,3,0,0,0,32768,32768,11,4,0,&wrong) && !wrong.flag && wrong.reset_requested);
    assert(rr_drift_region_reset(3,0,0,99,0x728558d7u)==RR_DRIFT_RESET_NONE);
    assert(rr_drift_region_reset(3,0,0,99,0)==RR_DRIFT_RESET_POSE);
    assert(rr_drift_region_reset(2,0,0,99,0)==RR_DRIFT_RESET_PENDING);
    assert(rr_drift_region_reset(2,5,0,4,0)==RR_DRIFT_RESET_NONE);
    assert(rr_drift_region_reset(2,5,1,5,0)==RR_DRIFT_RESET_NONE);
    assert(rr_drift_region_reset(2,5,1,4,0)==RR_DRIFT_RESET_PENDING);
    assert(!rr_drift_ground_reset_pending(1,4,1,10.25f,10));
    assert(rr_drift_ground_reset_pending(1,4,1,10.251f,10));
    assert(!rr_drift_ground_reset_pending(0,4,1,11,10));
    assert(!rr_drift_ground_reset_pending(1,3,1,11,10));
    assert(!rr_drift_ground_reset_pending(1,4,0,11,10));
    int requested=0;
    assert(!rr_drift_delayed_reset(20099,100,&requested) && !requested);
    assert(rr_drift_delayed_reset(20100,100,&requested) && requested);
    assert(!rr_drift_delayed_reset(20101,100,&requested));
    requested=0;
    assert(rr_drift_delayed_reset(19899,UINT32_MAX-100,&requested) && requested);
    assert(!rr_drift_reset_cooldown(100,0,1));
    assert(!rr_drift_reset_cooldown(100,INT32_MAX,1));
    assert(rr_drift_reset_cooldown(4099,100,1));
    assert(!rr_drift_reset_cooldown(4100,100,1));
    assert(rr_drift_reset_cooldown(3898,UINT32_MAX-100,1));
    int32_t countdown;int timer_active;
    assert(rr_drift_countdown_start(&countdown,1.5f) && countdown==6000);
    assert(rr_drift_countdown_step(&countdown,1,&timer_active) && timer_active && countdown==2000);
    assert(rr_drift_countdown_step(&countdown,.5f,&timer_active) && !timer_active && countdown==0);
    countdown=INT32_MAX;assert(rr_drift_countdown_step(&countdown,1,&timer_active) && !timer_active && countdown==INT32_MAX);
    assert(!rr_drift_countdown_start(&countdown,NAN));
    float samples[3]={0};RrDriftSampleWindow sample_window={.values=samples,.capacity=3};
    assert(rr_drift_sample_push(&sample_window,1) && sample_window.count==1 && near(sample_window.average,1));
    assert(rr_drift_sample_push(&sample_window,2) && rr_drift_sample_push(&sample_window,3) && near(sample_window.average,2));
    assert(rr_drift_sample_push(&sample_window,7) && sample_window.count==3 && near(sample_window.average,4));
    assert(!rr_drift_sample_push(&sample_window,NAN) && near(sample_window.average,4));
    float quiet_samples[2]={0};RrDriftSampleWindow quiet_window={.values=quiet_samples,.capacity=2};
    assert(rr_drift_sample_push(&quiet_window,.1f) && !rr_drift_stalled_reset_pending(1,0,&quiet_window,50));
    assert(rr_drift_sample_push(&quiet_window,.1f) && rr_drift_stalled_reset_pending(1,0,&quiet_window,50));
    assert(!rr_drift_stalled_reset_pending(1,1,&quiet_window,50));
    assert(!rr_drift_stalled_reset_pending(1,0,&quiet_window,49.9f));
    assert(rr_drift_sample_push(&quiet_window,.3f) && !rr_drift_stalled_reset_pending(1,0,&quiet_window,50));
    assert(rr_drift_route_reset_pending(25,1,1,0,0,0,0,0));
    assert(!rr_drift_route_reset_pending(24,1,1,0,0,0,0,0));
    assert(!rr_drift_route_reset_pending(25,1,1,0,1,0,0,0));
    assert(!rr_drift_route_reset_pending(25,0,1,0,0,0,5000,0));
    assert(rr_drift_route_reset_pending(24,0,0,0,0,0,5001,0));
    assert(!rr_drift_route_reset_pending(24,0,0,0,0,0,5001,1));
    const float reset_tangent[2]={1,0},reset_reverse[2]={-2,0},reset_slow[2]={-1,0};
    assert(rr_drift_start_reset_pending(1,0,4,50,.1f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(0,0,4,50,.1f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(1,1,4,50,.1f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(1,0,3,50,.1f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(1,0,4,50,.5f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(1,0,4,50,.3f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(1,0,4,50,.2f,100,reset_tangent,reset_reverse));
    assert(!rr_drift_start_reset_pending(1,0,4,50,.1f,100,reset_tangent,reset_slow));
    RrDriftCrossing crossing;
    assert(rr_drift_marker_crossing(49,51,50,0,100,10,&crossing) && crossing.forward && !crossing.backward && crossing.estimated_ticks==400);
    assert(rr_drift_marker_crossing(51,49,50,0,100,10,&crossing) && !crossing.forward && crossing.backward && crossing.estimated_ticks==-399);
    assert(rr_drift_marker_crossing(99,1,0,1,100,1,&crossing) && crossing.forward && crossing.estimated_ticks==0);
    assert(rr_drift_marker_crossing(49,76,50,0,100,10,&crossing) && !crossing.forward && !crossing.backward);
    assert(rr_drift_marker_crossing(49,75,50,0,100,10,&crossing) && crossing.forward);
    assert(rr_drift_marker_crossing(50,50,50,0,100,10,&crossing) && !crossing.forward && !crossing.backward);
    RrDriftCrossingState crossing_state={0};RrDriftCrossing forward_cross={.forward=1},backward_cross={.backward=1};
    assert(rr_drift_crossing_apply(&crossing_state,2,2,&forward_cross) && crossing_state.lap==1 &&
           crossing_state.maximum_lap==1 && crossing_state.marker==7 && crossing_state.new_lap && crossing_state.new_marker);
    assert(rr_drift_crossing_apply(&crossing_state,2,2,&backward_cross) && crossing_state.lap==0);
    assert(rr_drift_crossing_apply(&crossing_state,2,2,&backward_cross) && crossing_state.lap==0);
    assert(rr_drift_crossing_apply(&crossing_state,1,2,&forward_cross) && crossing_state.marker==1);
    const float marker_values[3]={20,50,80};float stepped_progress;
    crossing_state=(RrDriftCrossingState){0};
    assert(rr_drift_progress_step(&crossing_state,marker_values,3,0,1,49,51,0,100,10,&stepped_progress) &&
           crossing_state.lap==1 && crossing_state.new_lap && near(stepped_progress,1.0333333f));
    assert(rr_drift_progress_step(&crossing_state,marker_values,3,0,1,51,49,0,100,10,&stepped_progress) &&
           crossing_state.lap==0 && !crossing_state.new_lap && near(stepped_progress,.9666667f));
    unsigned char regions[200]={0};float polygon[4][2]={{0,0},{10,0},{10,10},{0,10}};
    for(int i=0;i<2;i++) {
        unsigned char *row=regions+i*100;row[0]=i?0:3;row[0x40]=4;row[0x42]=100;
        memcpy(row+0x28,polygon[2],8);memcpy(row+0x44,polygon,sizeof polygon);
    }
    size_t region_at;const float inside_region[2]={5,5},outside_region[2]={11,5},left_edge[2]={0,5},right_edge[2]={10,5};
    assert(rr_drift_wrong_way_region(regions,sizeof regions,inside_region,&region_at) && region_at==100);
    assert(rr_drift_wrong_way_region(regions,sizeof regions,outside_region,&region_at) && region_at==SIZE_MAX);
    assert(rr_drift_wrong_way_region(regions,sizeof regions,left_edge,&region_at) && region_at==100);
    assert(rr_drift_wrong_way_region(regions,sizeof regions,right_edge,&region_at) && region_at==SIZE_MAX);
    regions[0x42]=0;
    assert(!rr_drift_wrong_way_region(regions,sizeof regions,inside_region,&region_at));
    const float curve[4][2]={{0,0},{1,0},{2,1},{3,1}};
    float tangent[2];rr_drift_route_tangent(curve,.5f,0,tangent);
    assert(near(tangent[0],.62469506f) && near(tangent[1],.78086881f));
    rr_drift_route_tangent(curve,.5f,1,tangent);
    assert(near(tangent[0],-.62469506f) && near(tangent[1],-.78086881f));
    const float flat[4][2]={{1,2},{1,2},{1,2},{1,2}};
    rr_drift_route_tangent(flat,0,0,tangent);
    assert(tangent[0]==1 && tangent[1]==0);
    const float line[4][2]={{0,0},{10,0},{20,0},{30,0}};
    const float interior[2]={15,5},outside[2]={-5,0};float parameter;
    assert(rr_drift_route_find_parameter(line,4,interior,1,.05f,&parameter) && near(parameter,1.5f));
    assert(rr_drift_route_find_parameter(line,4,outside,0,.05f,&parameter) && near(parameter,-.5f));
    const float curve_query[2]={1.25f,.7f};
    assert(rr_drift_route_find_parameter(curve,4,curve_query,1.2f,.0001f,&parameter) && fabsf(parameter-1.5f)<.001f);
    assert(rr_drift_route_find_parameter(flat,4,interior,1,.05f,&parameter) && parameter==1);
    assert(!rr_drift_route_find_parameter(line,1,interior,1,.05f,&parameter));
    const float prepare_nodes[3][2]={{0,0},{2,1},{4,1}},start[2]={-.1f,0},end[2]={4.1f,1};
    const float previous[2]={-3,2},next[2]={7,3};float controls[5][2];
    assert(rr_drift_route_prepare(prepare_nodes,3,start,end,NULL,NULL,controls,5));
    assert(near(controls[0][0],-2.1f) && controls[0][1]==-1 && near(controls[4][0],6.1f));
    assert(rr_drift_route_prepare(prepare_nodes,3,start,end,previous,next,controls,5));
    assert(controls[0][0]==-3 && controls[4][1]==3 && controls[2][0]==2);
    assert(!rr_drift_route_prepare(prepare_nodes,3,start,end,NULL,NULL,controls,4));
    const float left_nodes[2][2]={{-4,-2},{-1,0}},right_nodes[2][2]={{6,2},{10,5}};
    RrDriftRouteControls selected[3]={
        {left_nodes,2,0,{-4,-2},{-1,0}},
        {prepare_nodes,3,0,{0,0},{4,1}},
        {right_nodes,2,0,{6,2},{10,5}}
    };
    assert(rr_drift_route_prepare_selected(selected,3,1,0,controls,5));
    assert(controls[0][0]==-3 && controls[0][1]==-2 && controls[4][0]==8 && controls[4][1]==4);
    selected[0].direction=1;selected[1].direction=1;selected[2].direction=1;
    assert(rr_drift_route_prepare_selected(selected,3,1,0,controls,5));
    assert(controls[0][0]==-4 && controls[0][1]==-3 && controls[4][0]==7 && controls[4][1]==3);
    selected[0].direction=0;selected[1].direction=0;selected[2].direction=0;
    float edge_controls[4][2];
    assert(rr_drift_route_prepare_selected(selected,3,0,0,edge_controls,4));
    assert(edge_controls[0][0]==-7 && edge_controls[3][0]==1);
    assert(rr_drift_route_prepare_selected(selected,3,0,1,edge_controls,4));
    assert(edge_controls[0][0]==-8 && edge_controls[0][1]==-5);
    assert(!rr_drift_route_prepare_selected(selected,3,3,0,controls,5));
    float prepared_curve[6][2],position[2],derivative[2];
    assert(rr_drift_route_prepare(curve,4,curve[0],curve[3],NULL,NULL,prepared_curve,6));
    assert(rr_drift_route_find_parameter((const float (*)[2])prepared_curve,6,curve_query,2.2f,.0001f,&parameter));
    rr_drift_route_eval((const float (*)[2])prepared_curve,6,parameter,position,derivative);
    assert(fabsf(parameter-2.5f)<.001f && near(derivative[0],1) && near(derivative[1],1.25f));
    float prepared_distances[6],segment_progress,marker_progress;
    assert(rr_drift_route_distances((const float (*)[2])prepared_curve,6,16,prepared_distances));
    float route_length=prepared_distances[4]-prepared_distances[1];
    assert(rr_drift_route_progress(prepared_distances,6,parameter,1,0,route_length,&segment_progress));
    assert(segment_progress>0 && segment_progress<1);
    const float track_points[3][2]={{0,0},{10,0},{20,0}};
    const float track_controls[5][2]={{-10,0},{0,0},{10,0},{20,0},{30,0}};
    const float track_distances[5]={0,10,20,30,40};
    RrDriftRouteNode track_nodes[3]={0};
    for(int i=0;i<3;i++) {
        track_nodes[i].segment=0;track_nodes[i].lower_gate=255;
        for(int j=0;j<3;j++)track_nodes[i].links[j]=-1;
    }
    RrDriftRouteBounds track_bounds={.start=0,.end=3,.active=1,.minimum={0,0},.maximum={20,0}};
    RrDriftTrackerSegment track_segment={track_controls,track_distances,5,0,1};
    RrDriftTracker tracker={.node=-1};const float track_query[2]={5,2};
    assert(rr_drift_route_track(track_points,track_nodes,3,&track_bounds,&track_segment,1,track_query,-1,20,0,&tracker));
    assert(tracker.node==0 && near(tracker.parameter,1.5f) && near(tracker.projected[0],5));
    assert(near(tracker.progress,.25f) && near(tracker.route_position,5) && near(tracker.tangent[0],1));
    track_segment.base=20;track_segment.scale=-1;
    assert(rr_drift_route_track(track_points,track_nodes,3,&track_bounds,&track_segment,1,track_query,-1,20,0,&tracker));
    assert(near(tracker.progress,.75f) && near(tracker.tangent[0],-1));
    const float small_move[2]={5.5f,2},boundary_move[2]={6,2};
    assert(rr_drift_route_step(track_points,track_nodes,3,&track_bounds,&track_segment,1,small_move,1,20,0,&tracker));
    assert(tracker.previous[0]==5 && near(tracker.progress,.75f));
    assert(rr_drift_route_step(track_points,track_nodes,3,&track_bounds,&track_segment,1,boundary_move,1,20,0,&tracker));
    assert(tracker.previous[0]==6 && near(tracker.progress,.7f));
    track_segment.count=4;
    assert(!rr_drift_route_track(track_points,track_nodes,3,&track_bounds,&track_segment,1,track_query,-1,20,0,&tracker));
    track_segment.count=5;
    track_bounds.active=0;tracker.node=-1;
    assert(rr_drift_route_track(track_points,track_nodes,3,&track_bounds,&track_segment,1,track_query,-1,20,0,&tracker));
    assert(tracker.node==-1 && tracker.tangent[0]==1 && tracker.progress==0 && tracker.projected[1]==2);
    track_bounds.active=1;tracker=(RrDriftTracker){.node=-1};
    const float origin_query[2]={0,0};
    assert(rr_drift_route_step(track_points,track_nodes,3,&track_bounds,&track_segment,1,origin_query,0,20,0,&tracker));
    assert(tracker.node==0 && near(tracker.projected[0],0));
    const float place_points[4][2]={{0,0},{10,0},{10,0},{20,0}};
    RrDriftRouteNode place_nodes[4]={0};
    for(int i=0;i<4;i++) {
        place_nodes[i].segment=i/2;place_nodes[i].lower_gate=255;
        for(int j=0;j<3;j++)place_nodes[i].links[j]=-1;
    }
    RrDriftRouteBounds place_bounds[2]={
        {.start=0,.end=2,.minimum={0,0},.maximum={10,0}},
        {.start=2,.end=4,.minimum={10,0},.maximum={20,0}}};
    RrDriftRouteControls place_selected[2]={
        {place_points,2,0,{0,0},{10,0}},
        {place_points+2,2,0,{10,0},{20,0}}};
    RrDriftRouteLink place_order[2]={{0,0},{1,0}};
    float place_controls[2][4][2],place_distances[2][4],placed_length;
    RrDriftRouteBuffer place_buffers[2]={
        {place_controls[0],place_distances[0],4},{place_controls[1],place_distances[1],4}};
    RrDriftTrackerSegment place_segments[2]={0};
    assert(rr_drift_route_place_main(place_selected,place_order,2,0,place_points,place_nodes,4,
                                     place_bounds,place_segments,place_buffers,2,&placed_length));
    assert(near(placed_length,20) && near(place_nodes[0].route_position,0));
    assert(near(place_nodes[1].route_position,10) && near(place_nodes[2].route_position,10));
    assert(near(place_nodes[3].route_position,20));
    place_selected[0]=(RrDriftRouteControls){place_points+2,2,1,{10,0},{20,0}};
    place_selected[1]=(RrDriftRouteControls){place_points,2,1,{0,0},{10,0}};
    place_order[0]=(RrDriftRouteLink){1,1};place_order[1]=(RrDriftRouteLink){0,1};
    assert(rr_drift_route_place_main(place_selected,place_order,2,0,place_points,place_nodes,4,
                                     place_bounds,place_segments,place_buffers,2,&placed_length));
    assert(near(placed_length,20) && near(place_nodes[3].route_position,0));
    assert(near(place_nodes[2].route_position,10) && near(place_nodes[1].route_position,10));
    assert(near(place_nodes[0].route_position,20));
    const float aux_points[5][2]={{0,0},{20,0},{5,0},{10,5},{15,0}};
    RrDriftRouteNode aux_nodes[5]={0};
    for(int i=0;i<5;i++) {
        aux_nodes[i].segment=i<2?0:1;aux_nodes[i].lower_gate=255;
        for(int j=0;j<3;j++)aux_nodes[i].links[j]=-1;
    }
    RrDriftRouteBounds aux_bounds[2]={
        {.start=0,.end=2,.minimum={0,0},.maximum={20,0}},
        {.start=2,.end=5,.minimum={5,0},.maximum={15,5}}};
    RrDriftRouteControls main_path={aux_points,2,0,{0,0},{20,0}};
    RrDriftRouteControls aux_path={aux_points+2,3,0,{5,0},{15,0}};
    RrDriftRouteLink main_order={0,0},aux_order={1,0};
    float aux_controls[2][5][2],aux_distances[2][5],aux_scale,aux_end;
    RrDriftRouteBuffer aux_buffers[2]={
        {aux_controls[0],aux_distances[0],5},{aux_controls[1],aux_distances[1],5}};
    RrDriftTrackerSegment aux_segments[2]={0};
    assert(rr_drift_route_place_main(&main_path,&main_order,1,0,aux_points,aux_nodes,5,
                                     aux_bounds,aux_segments,aux_buffers,2,&placed_length));
    assert(rr_drift_route_place_aux(&aux_path,&aux_order,1,aux_points,aux_nodes,5,
                                    aux_bounds,aux_segments,aux_buffers,2,placed_length,0,5,15,&aux_scale,&aux_end));
    assert(aux_scale>0 && aux_scale<1 && near(aux_end,15));
    assert(aux_bounds[0].active && aux_bounds[1].active && near(aux_nodes[2].route_position,5));
    assert(near(aux_nodes[4].route_position,15));
    const float wave_points[9][2]={{0,0},{5,0},{5,0},{15,0},{15,0},{20,0},{5,0},{10,5},{15,0}};
    RrDriftRouteNode wave_nodes[9]={0};
    for(int i=0;i<9;i++) {
        wave_nodes[i].segment=i<2?0:i<4?1:i<6?2:3;wave_nodes[i].lower_gate=255;
        for(int j=0;j<3;j++)wave_nodes[i].links[j]=-1;
    }
    RrDriftRouteBounds wave_bounds[4]={
        {.start=0,.end=2,.minimum={0,0},.maximum={5,0}},
        {.start=2,.end=4,.minimum={5,0},.maximum={15,0}},
        {.start=4,.end=6,.minimum={15,0},.maximum={20,0}},
        {.start=6,.end=9,.minimum={5,0},.maximum={15,5}}};
    RrDriftRouteControls wave_templates[4]={
        {wave_points,2,0,{0,0},{5,0}}, {wave_points+2,2,0,{5,0},{15,0}},
        {wave_points+4,2,0,{15,0},{20,0}}, {wave_points+6,3,0,{5,0},{15,0}}};
    RrDriftRouteSegment wave_graph[4]={0};
    for(int i=0;i<4;i++)for(int g=0;g<2;g++)for(int j=0;j<4;j++)wave_graph[i].links[g][j].segment=-1;
    wave_graph[3].cost=14;
    wave_graph[0].links[1][0]=(RrDriftRouteLink){3,0};
    wave_graph[3].links[1][0]=(RrDriftRouteLink){2,0};
    float wave_controls[4][5][2],wave_distances[4][5];
    RrDriftRouteBuffer wave_buffers[4];RrDriftTrackerSegment wave_segments[4]={0};
    for(int i=0;i<4;i++)wave_buffers[i]=(RrDriftRouteBuffer){wave_controls[i],wave_distances[i],5};
    RrDriftRouteLink wave_order[RR_DRIFT_ROUTE_MAX_SELECTED]={{0,0},{1,0},{2,0}};
    assert(rr_drift_route_place_main(wave_templates,wave_order,3,0,wave_points,wave_nodes,9,
                                     wave_bounds,wave_segments,wave_buffers,4,&placed_length));
    RrDriftRouteAttachment wave_attach[4]={0};
    for(int i=0;i<3;i++)wave_attach[i]=(RrDriftRouteAttachment){1,0,wave_nodes[wave_bounds[i].start].route_position};
    RrDriftAssembledPath wave_paths[RR_DRIFT_ROUTE_MAX_PATHS]={{0,3,0,20,1}};
    int wave_order_count=3,wave_path_count=1;
    assert(rr_drift_route_expand_aux(wave_graph,wave_templates,4,wave_points,wave_nodes,9,wave_bounds,
                                     wave_segments,wave_buffers,wave_attach,4001,placed_length,0,wave_order,
                                     &wave_order_count,RR_DRIFT_ROUTE_MAX_SELECTED,wave_paths,&wave_path_count,
                                     RR_DRIFT_ROUTE_MAX_PATHS));
    assert(wave_path_count==2 && wave_order_count==4 && wave_order[3].segment==3);
    assert(wave_bounds[3].active && near(wave_paths[1].start,5) && near(wave_paths[1].end,15));
    assert(rr_drift_marker_progress(100*segment_progress,0,100,0,0,&marker_progress));
    assert(near(marker_progress,segment_progress));
    float distances[4];assert(rr_drift_route_distances(line,4,16,distances));
    assert(near(distances[0],0) && near(distances[1],10) && near(distances[3],30));
    RrDriftRoutePlacement placement;float node_positions[2];
    assert(rr_drift_route_place(distances,4,0,100,2,node_positions,&placement));
    assert(placement.origin==10 && placement.base==100 && placement.scale==2 && placement.end==120);
    assert(node_positions[0]==100 && node_positions[1]==120);
    assert(rr_drift_route_place(distances,4,1,100,2,node_positions,&placement));
    assert(placement.base==120 && placement.scale==-2 && node_positions[0]==120 && node_positions[1]==100);
    assert(!rr_drift_route_place(distances,3,0,100,2,node_positions,&placement));
    float progress;
    assert(rr_drift_route_progress(distances,4,1.5f,1,0,20,&progress) && near(progress,.25f));
    assert(rr_drift_route_progress(distances,4,1.5f,-1,20,20,&progress) && near(progress,.75f));
    assert(!rr_drift_route_progress(distances,4,1.5f,1,0,0,&progress));
    assert(rr_drift_marker_progress(50,20,80,0,1,&progress) && near(progress,1.5f));
    assert(rr_drift_marker_progress(100,20,80,0,0,&progress) && near(progress,1.0f/3));
    assert(rr_drift_marker_progress(50,80,20,0,0,&progress) && near(progress,.5f));
    assert(rr_drift_marker_progress(20,30,30,1,0,&progress) && near(progress,.9f));
    assert(rr_drift_marker_progress(90,30,30,1,0,&progress) && near(progress,.6f));
    assert(rr_drift_route_distances(curve,4,16,distances));
    assert(distances[2]-distances[1]>sqrtf(2) && distances[3]>distances[2]);
    assert(rr_drift_object_factor(2,0)==1.0f);
    assert(rr_drift_object_factor(2,1)==1.25f);
    assert(rr_drift_object_factor(2,2)==1.5f);
    assert(isnan(rr_drift_object_factor(2,3)));
    assert(rr_drift_object_factor(1,3)==1.0f);
    RrDrift d={0}; d.state=RR_DRIFT_IDLE; RrDriftInputs i=rr_drift_inputs_default();
    i.angle=.5f;i.speed=20;
    assert(near(rr_drift_angle_factor(&d,&i),2.88f)); /* 0x56ca38 */
    i.angle=5*.01745329238474369f-.00001f;assert(rr_drift_angle_factor(&d,&i)==0);
    i.angle=5*.01745329238474369f;assert(rr_drift_angle_factor(&d,&i)==0);
    i.angle=.5f;i.speed=13.88888931274414f;assert(rr_drift_angle_factor(&d,&i)==0);
    i.speed=12; d.state=RR_DRIFT_ACTIVE;assert(rr_drift_angle_factor(&d,&i)>0);
    i.angular_state=-.2f;assert(rr_drift_angle_factor(&d,&i)==0);
    i.angular_state=0;i.vehicle_class=3;i.speed=7;assert(rr_drift_angle_factor(&d,&i)>0);
    const float thresholds[2][4]={{13.88888931274414f,12.5f,11.111111640930176f,8.333333969116211f},
                                  {11.111111640930176f,9.722222328186035f,8.333333969116211f,6.94444465637207f}};
    for(int table=0;table<2;table++)for(int k=0;k<4;k++) {
        d.state=table?RR_DRIFT_ACTIVE:RR_DRIFT_IDLE;i.vehicle_class=k;i.angular_state=0;
        i.speed=thresholds[table][k];assert(rr_drift_angle_factor(&d,&i)==0);
        i.speed+=.001f;assert(rr_drift_angle_factor(&d,&i)>0);
    }
    i.wheel_nonunit_count=3;i.wheel_reference_speed=80;i.speed=10;
    assert(near(rr_drift_wheel_factor(&i),1.5f));
    i.wheel_nonunit_count=1;assert(rr_drift_wheel_factor(&i)==1);
    float traffic[]={1,20};i.traffic_distances=traffic;i.traffic_count=2;
    i.speed=44.4444465637207f;assert(near(rr_drift_proximity_factor(&i,1),2));
    assert(rr_drift_proximity_factor(&i,0)==1);
    d=(RrDrift){0};i=rr_drift_inputs_default();i.angle=.5f;i.speed=20;
    rr_drift_step_inputs(&d,&i,.1f);
    assert(d.state==RR_DRIFT_STARTING && near(d.chain,34.56f) && near(d.raw_chain,34.56f) && !d.bonus_active);
    RrDrift bonus={0};RrDriftInputs bonus_input=i;
    bonus_input.wheel_nonunit_count=3;bonus_input.wheel_reference_speed=80;
    rr_drift_step_inputs(&bonus,&bonus_input,.1f);
    assert(bonus.bonus_active && near(bonus.chain,3*d.chain));
    bonus_input.wheel_nonunit_count=0;rr_drift_step_inputs(&bonus,&bonus_input,.1f);
    assert(!bonus.bonus_active);
    RrDrift scaled={0}; RrDriftInputs scaled_input=i;
    scaled_input.object_factor=rr_drift_object_factor(2,1);
    rr_drift_step_inputs(&scaled,&scaled_input,.1f);
    assert(near(scaled.chain,43.2f));
    rr_drift_step_inputs(&d,&i,.1f);
    assert(d.state==RR_DRIFT_ACTIVE && near(d.chain,69.12f) && near(d.raw_chain,69.12f));
    i.angle=0;rr_drift_step_inputs(&d,&i,.1f);
    assert(near(d.chain,103.68f)); /* input retained for one scheduler interval */
    rr_drift_step_inputs(&d,&i,.1f);assert(near(d.chain,103.68f));
    rr_drift_step_inputs(&d,&i,.1001f);
    assert(d.state==RR_DRIFT_BANKED && d.bank==103 && d.banked_chains==1);
    assert(near(d.best_score,103.68f) && near(d.longest_seconds,.5001f));
    rr_drift_bank(&d);assert(d.bank==103);
    d.state=RR_DRIFT_ACTIVE;d.chain=999;d.duration=10;
    rr_drift_cancel(&d);
    assert(near(d.best_score,103.68f) && near(d.longest_seconds,.5001f) && d.bank==103);
    d=(RrDrift){0};i=rr_drift_inputs_default();i.angle=.5f;i.speed=20;
    i.scoring_multiplier=2;rr_drift_step_inputs(&d,&i,.1f);
    assert(near(d.chain,69.12f) && near(d.raw_chain,34.56f)); /* 0x56c7a7 cap */
    d=(RrDrift){0};i=rr_drift_inputs_default();i.angle=.5f;i.speed=20;i.other_present=1;
    i.other_eligible=1;i.other_distance=30;rr_drift_step_inputs(&d,&i,.1f);assert(d.chain==0);
    i.other_distance=29;i.edge_zone_factor=2;rr_drift_step_inputs(&d,&i,.1f);
    assert(near(d.chain,69.12f));
    i.wall_cancel=1;rr_drift_step_inputs(&d,&i,.1f);assert(d.chain==0 && d.cancelled_chains==1);
    RrDrift directional={0}; RrDriftInputs direction_input=rr_drift_inputs_default();
    direction_input.angle=.5f;direction_input.speed=20;direction_input.directional_trigger=1;
    rr_drift_step_inputs(&directional,&direction_input,.1f);
    assert(directional.directional_active && directional.chain==0);
    rr_drift_step_inputs(&directional,&direction_input,3.01f);
    assert(directional.directional_active && directional.chain==0);
    rr_drift_step_inputs(&directional,&direction_input,1.0f);
    assert(!directional.directional_active && directional.chain>0);
    direction_input.directional_trigger=0;rr_drift_step_inputs(&directional,&direction_input,.1f);
    assert(!directional.directional_active && directional.directional_elapsed==0);
    RrDrift reverse={0};float backwards[2]={-20,5};
    rr_drift_step_class(&reverse,backwards,0,0,1,0,.1f,0);
    assert(reverse.directional_active && reverse.chain==0);
    uint32_t stamp=0;float remaining=0;
    rr_drift_directional_tick(&stamp,&remaining,100,1);
    assert(stamp==100 && remaining==-1);
    rr_drift_directional_tick(&stamp,&remaining,4100,1);
    assert(stamp==100 && near(remaining,3));
    rr_drift_directional_tick(&stamp,&remaining,16099,1);
    assert(stamp==100 && remaining>0);
    rr_drift_directional_tick(&stamp,&remaining,16101,1);
    assert(stamp==0 && remaining<0);
    stamp=INT32_MAX;rr_drift_directional_tick(&stamp,&remaining,50,1);
    assert(stamp==50 && remaining==-1);
    stamp=UINT32_MAX-100;rr_drift_directional_tick(&stamp,&remaining,3899,1);
    assert(stamp==UINT32_MAX-100 && near(remaining,3));
    rr_drift_directional_tick(&stamp,&remaining,51,0);
    assert(stamp==0 && remaining==-1);
    /* A support mask is not the retail wheel surface query. */
    RrDrift supported={0},unsupported={0};float sliding[2]={20,10};
    rr_drift_step_class(&supported,sliding,0,0,1,0,.1f,0);
    rr_drift_step_class(&unsupported,sliding,0,0,0,0,.1f,0);
    assert(supported.chain>0 && near(supported.chain,unsupported.chain));
    RrDrift recovery={.initialized=1,.state=RR_DRIFT_ACTIVE,.bank=75,.chain=120,.speed_multiplier=4};
    rr_drift_cancel(&recovery);
    assert(recovery.state==RR_DRIFT_CANCELLED && recovery.bank==75 && recovery.speed_multiplier==1 && recovery.cancelled_chains==1);
    rr_drift_cancel(&recovery);assert(recovery.cancelled_chains==1);
    recovery=(RrDrift){.initialized=1,.state=RR_DRIFT_STARTING,.bank=75,.chain=20,.raw_chain=10};
    rr_drift_cancel(&recovery);
    assert(recovery.state==RR_DRIFT_IDLE && recovery.chain==0 && recovery.raw_chain==0 && recovery.bank==75);
    assert(rr_drift_class_from_performance(0)==3);
    assert(rr_drift_class_from_performance(272.99f)==3);
    assert(rr_drift_class_from_performance(273)==3);
    assert(rr_drift_class_from_performance(273.01f)==2);
    assert(rr_drift_class_from_performance(401)==2);
    assert(rr_drift_class_from_performance(401.01f)==1);
    assert(rr_drift_class_from_performance(500)==1);
    assert(rr_drift_class_from_performance(500.01f)==0);
    assert(rr_drift_class_from_performance(NAN)==-1);
    static const int first_threshold[4]={350,300,250,200};
    for(int k=0;k<4;k++) {
        RrDrift probe={.state=RR_DRIFT_ACTIVE,.chain=(float)first_threshold[k]};
        assert(rr_drift_multiplier_step(&probe,k,20,.1f)==1);
        probe.chain+=1;assert(rr_drift_multiplier_step(&probe,k,20,.1f)==2);
    }
    RrDrift mul={.state=RR_DRIFT_ACTIVE,.chain=350};
    assert(rr_drift_multiplier_step(&mul,0,20,.1f)==1);
    mul.chain=350.01f;
    assert(rr_drift_multiplier_step(&mul,0,20,.1f)==2);
    mul.chain=1400.01f;assert(rr_drift_multiplier_step(&mul,0,20,.1f)==3);
    assert(rr_drift_multiplier_step(&mul,0,5,.1f)==2);
    assert(rr_drift_multiplier_step(&mul,0,20,1.5f)==2);
    assert(rr_drift_multiplier_step(&mul,0,20,.01f)==1);
    assert(rr_drift_multiplier_step(&mul,0,20,1.51f)==1);
    assert(rr_drift_multiplier_step(&mul,0,20,.1f)==2);
    RrDrift automatic={.initialized=1,.state=RR_DRIFT_ACTIVE,.chain=351};
    RrDriftInputs auto_input=rr_drift_inputs_default();auto_input.angle=.5f;auto_input.speed=20;
    rr_drift_step_inputs(&automatic,&auto_input,.1f);
    assert(automatic.speed_multiplier==2 && automatic.multiplier==2 && automatic.chain>400);
    RrDriftCollisionEvent event={0};
    assert(rr_drift_collision_event_active(0));
    assert(rr_drift_collision_event_active(1199));
    assert(!rr_drift_collision_event_active(1200));
    assert(!rr_drift_collision_event_active(1201));
    assert(rr_drift_surface_near_vertical(0));
    assert(rr_drift_surface_near_vertical(-.099f));
    assert(!rr_drift_surface_near_vertical(.1f));
    assert(!rr_drift_surface_near_vertical(-.1f));
    assert(!rr_drift_surface_near_vertical(NAN));
    assert(!rr_drift_contact_vehicle_allows(0,0,1,.91f));
    assert(rr_drift_contact_vehicle_allows(1,0,1,.91f));
    assert(rr_drift_contact_vehicle_allows(0,1,1,.91f));
    assert(rr_drift_contact_vehicle_allows(0,0,0,.91f));
    assert(rr_drift_contact_vehicle_allows(0,0,1,.9f));
    assert(!rr_drift_contact_vehicle_allows(0,0,0,NAN));
    const float impulse_a[3]={3,4,0}, impulse_b[3]={-3,-4,0}, invalid[3]={NAN,0,0};
    assert(rr_drift_collision_accumulate(&event,impulse_a));
    assert(rr_drift_collision_accumulate(&event,impulse_b));
    assert(event.magnitude==10 && event.vector[0]==0 && event.vector[1]==0);
    assert(!rr_drift_collision_accumulate(&event,invalid) && event.magnitude==10);
    RrDriftContactRecord record={0};
    assert(rr_drift_contact_record(&record,.1f,event.magnitude,0,0));
    assert(record.severity==10);
    assert(!rr_drift_contact_record(&record,.1f,2.99f,0,0));
    assert(!rr_drift_contact_record(&record,.101f,3,0,0));
    assert(rr_drift_contact_record(&record,.1f,3,0,0));
    assert(record.valid && record.age==0 && record.type==3 && !record.special);
    assert(rr_drift_contact_record(&record,0,4,1,1));
    assert(record.type==0 && record.special && record.severity==4);
    RrDriftContact contact={0};
    assert(!rr_drift_contact_cancel(&contact,.1f,2,2,0));
    assert(!rr_drift_contact_cancel(&contact,.1f,.2f,3,0));
    assert(!rr_drift_contact_cancel(&contact,.2f,2,3,0));
    assert(!rr_drift_contact_cancel(&contact,.5f,2,3,0));
    assert(rr_drift_contact_cancel(&contact,.1f,.21f,3,0));
    assert(!rr_drift_contact_cancel(&contact,.2f,1,3,0));
    assert(!rr_drift_contact_cancel(&contact,.6f,1,3,0));
    assert(rr_drift_contact_cancel(&contact,.1f,1,0,1));
    RrDrift host={0};const float velocity[2]={20,15};
    rr_drift_step(&host,velocity,0,1,1,1,.1f);
    assert(host.chain>0 && host.cancelled_chains==0); /* a contact boolean has no strength */
    /* Wall contact: impulse of 0x5af0e0, then event, record and latch. */
    const float out[2]={-1,0},side[2]={0,1};const float tick=1.0f/60;
    float square=rr_drift_wall_impulse(2,0,2,2.2f,1,0,0,out,1);
    assert(near(square,1.05f*2*2));                       /* flat nose: whole mass */
    assert(near(rr_drift_wall_impulse(2,0,1.4f,2.2f,1,0,0,out,1),1.05f*2*1.85f));
    assert(near(rr_drift_wall_impulse(.01f,0,2,2.2f,1,0,0,out,1),.6f));  /* minimum */
    assert(rr_drift_wall_impulse(.01f,0,2,2.2f,1,0,0,out,0)<.03f);
    assert(rr_drift_wall_impulse(2,5,2,2.2f,1,0,0,out,1)>square);        /* friction */
    float corner=rr_drift_wall_impulse(2,0,2,2.2f,1,-.3f,0,side,1);
    assert(corner>0 && corner<square*.8f);                /* off centre: part of it turns the car */
    assert(near(corner,rr_drift_wall_impulse(2,0,2,2.2f,1,3.14159265f-.3f,0,side,1))); /* same slope, tail first */
    /* Turning away from the wall lowers the speed of the corner, turning in raises it. */
    assert(rr_drift_wall_impulse(2,0,2,2.2f,1,-.3f,.5f,side,1)<corner);
    assert(rr_drift_wall_impulse(2,0,2,2.2f,1,-.3f,-.5f,side,1)>corner);
    assert(rr_drift_wall_impulse(2,0,2,2.2f,1,-.3f,5,side,1)==0);
    assert(rr_drift_wall_impulse(-1,0,2,2.2f,1,0,0,out,1)==0 && rr_drift_wall_impulse(NAN,0,2,2.2f,1,0,0,out,1)==0);
    RrDriftWall wall={0};
    assert(!rr_drift_wall_step(&wall,2.99f,tick));
    assert(rr_drift_wall_step(&wall,.02f,tick));          /* one touch, summed: 3.01 */
    assert(!rr_drift_wall_step(&wall,9,tick));            /* consumed */
    wall=(RrDriftWall){0};rr_drift_wall_step(&wall,1,tick);
    for(int k=0;k<8;k++)assert(!rr_drift_wall_step(&wall,.1f,tick));
    for(int k=0;k<60;k++)assert(!rr_drift_wall_step(&wall,5,tick)); /* scraping on: event too old */
    for(int k=0;k<20;k++)assert(!rr_drift_wall_step(&wall,0,tick));
    assert(rr_drift_wall_step(&wall,5,tick));             /* a new touch after 0.3 s */
    for(int k=0;k<20;k++)assert(!rr_drift_wall_step(&wall,0,tick));
    assert(!rr_drift_wall_step(&wall,5,tick));            /* new event, but within 0.5 s of the last record */
    for(int k=0;k<31;k++)assert(!rr_drift_wall_step(&wall,0,tick));
    assert(rr_drift_wall_step(&wall,5,tick));
    /* The whole path, from a host contact to the lost chain; the bank stays. */
    for(int hard=0;hard<2;hard++) {
        RrDrift car={0};
        for(int k=0;k<60;k++)rr_drift_step(&car,velocity,0,.4f,1,0,tick);
        assert(car.state==RR_DRIFT_ACTIVE && car.chain>0);car.bank=75;
        rr_drift_wall_hit(&car,hard?6:.5f,10,1.4f,2.2f,1,.3f,0,side);
        rr_drift_step(&car,velocity,0,.4f,1,1,tick);
        assert(car.bank==75 && car.cancelled_chains==(unsigned)hard && (car.state==RR_DRIFT_CANCELLED)==hard);
        assert(car.wall.pending==0);
    }
    RrDrift downhill={0};
    for(int k=0;k<60;k++)rr_drift_step(&downhill,velocity,0,.4f,1,0,tick);
    rr_drift_traffic_hit(&downhill,2.9f);rr_drift_step(&downhill,velocity,0,.4f,1,1,tick);
    assert(downhill.cancelled_chains==0);
    rr_drift_traffic_hit(&downhill,2.9f);rr_drift_step(&downhill,velocity,0,.4f,1,1,tick);
    assert(downhill.cancelled_chains==1);
    RrDrift slow0={0},slow3={0};const float slow[2]={8,4};
    rr_drift_step_class(&slow0,slow,0,0,1,0,.1f,0);
    rr_drift_step_class(&slow3,slow,0,0,1,0,.1f,3);
    assert(slow0.chain==0 && slow3.chain>0);
    RaceDrift legacy={0};const float per_tick[2]={8.0f/60,4.0f/60};
    race_drift_step_class(&legacy,per_tick,0,0,1,0,.1f,3);
    assert(near(legacy.chain,slow3.chain));
    assert(race_drift_source_opponent_factor(1,0)==1);
    assert(race_drift_source_opponent_factor(1,1)==1.25f);
    assert(race_drift_source_opponent_factor(1,2)==1.5f);
    assert(race_drift_source_opponent_factor(0,2)==1);
    assert(race_drift_source_opponent_factor(1,3)==1);
    RaceDrift opponent_scaled={0};
    race_drift_step_factors(&opponent_scaled,per_tick,0,0,1,0,.1f,3,
                           race_drift_source_opponent_factor(1,2));
    assert(near(opponent_scaled.chain,slow3.chain*1.5f));
    float points[3]={100,500,300};assert(rr_points_place(points,3,0)==3);
    puts("race_drift_rules_test: PASS (retail factors and points states)");return 0;
}
