#include "crash_camera.h"
#include "gps_retail.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#expr); return 0; \
} } while (0)

static int close_to(float a, float b, float tolerance) {
    return isfinite(a) && fabsf(a-b)<=tolerance;
}

static int eye_tests(void) {
    RoadSegment r={.x=10, .y=20, .z=30, .length=20,
                   .left_width=6, .right_width=8, .dir_x=1,
                   .slope_lateral=32, .slope_longitudinal=-16};
    float p[3];
    CHECK(crash_camera_eye(&r,4,-1,p));
    CHECK(close_to(p[0],14,0.0001f) && close_to(p[1],24,0.0001f));
    CHECK(close_to(p[2],29.5f,0.0001f));
    CHECK(crash_camera_eye(&r,4,1,p));
    CHECK(close_to(p[0],14,0.0001f) && close_to(p[1],14,0.0001f));
    CHECK(close_to(p[2],32,0.0001f));
    r.dir_x=0; r.dir_y=1;
    CHECK(crash_camera_eye(&r,0,-1,p));
    CHECK(close_to(p[0],6,0.0001f) && close_to(p[1],20,0.0001f));
    CHECK(close_to(p[2],30,0.0001f));
    CHECK(crash_camera_eye(&r,20,1,p));
    CHECK(close_to(p[0],16,0.0001f) && close_to(p[1],40,0.0001f));
    CHECK(close_to(p[2],30,0.0001f));

    const float sentinel[3]={12.25f,-2.5f,99};
    memcpy(p,sentinel,sizeof p);
    CHECK(!crash_camera_eye(NULL,0,1,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    CHECK(!crash_camera_eye(&r,0,0,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    CHECK(!crash_camera_eye(&r,0,2,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    CHECK(!crash_camera_eye(&r,-0.01f,1,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    CHECK(!crash_camera_eye(&r,20.01f,1,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    CHECK(!crash_camera_eye(&r,NAN,1,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    r.x=NAN;
    CHECK(!crash_camera_eye(&r,0,1,p));
    CHECK(memcmp(p,sentinel,sizeof p)==0);
    r.x=10;
    CHECK(!crash_camera_eye(&r,0,1,NULL));
    return 1;
}

static int frame_tests(void) {
    const float eye[3]={10,20,30};
    float player[3]={110,20,30};
    CamPose a, b;
    const float deg=57.29577951308232f;
    CHECK(crash_camera_frame(eye,player,-1,&a));
    for (int i=0;i<3;i++) CHECK(close_to(a.eye[i],eye[i],0.00001f));
    float dx=a.look[0]-a.eye[0], dy=a.look[1]-a.eye[1], dz=a.look[2]-a.eye[2];
    CHECK(close_to(sqrtf(dx*dx+dy*dy+dz*dz),1,0.0001f));
    CHECK(close_to(atan2f(dy,dx)*deg,4.0333f,0.02f));
    CHECK(close_to(atan2f(dz,hypotf(dx,dy))*deg,2.014f,0.02f));
    CHECK(a.up[0]==0 && a.up[1]==0 && a.up[2]==1);
    CHECK(a.view==CAM_FAR && a.fov_bau==3640 && a.hide_car==0);
    CHECK(crash_camera_frame(eye,player,1,&b));
    CHECK(close_to(atan2f(b.look[1]-b.eye[1],b.look[0]-b.eye[0])*deg,-4.0333f,0.02f));
    CHECK(close_to(atan2f(b.look[2]-b.eye[2],hypotf(b.look[0]-b.eye[0],b.look[1]-b.eye[1]))*deg,2.014f,0.02f));
    player[0]=20;
    CHECK(crash_camera_frame(eye,player,-1,&b));
    for (int i=0;i<3;i++) CHECK(close_to(a.look[i]-a.eye[i],b.look[i]-b.eye[i],0.00001f));
    player[2]=40;
    CHECK(crash_camera_frame(eye,player,-1,&b));
    CHECK(atan2f(b.look[2]-b.eye[2],hypotf(b.look[0]-b.eye[0],b.look[1]-b.eye[1]))*deg>40);
    player[2]=20;
    CHECK(crash_camera_frame(eye,player,-1,&b));
    CHECK(atan2f(b.look[2]-b.eye[2],hypotf(b.look[0]-b.eye[0],b.look[1]-b.eye[1]))*deg < -40);

    CamPose sentinel;
    memset(&sentinel,0x5a,sizeof sentinel);
    memcpy(&b,&sentinel,sizeof b);
    CHECK(!crash_camera_frame(NULL,player,-1,&b));
    CHECK(memcmp(&b,&sentinel,sizeof b)==0);
    CHECK(!crash_camera_frame(eye,NULL,-1,&b));
    CHECK(memcmp(&b,&sentinel,sizeof b)==0);
    CHECK(!crash_camera_frame(eye,player,0,&b));
    CHECK(memcmp(&b,&sentinel,sizeof b)==0);
    CHECK(!crash_camera_frame(eye,player,2,&b));
    CHECK(memcmp(&b,&sentinel,sizeof b)==0);
    CHECK(!crash_camera_frame(eye,eye,-1,&b));
    CHECK(memcmp(&b,&sentinel,sizeof b)==0);
    player[1]=NAN;
    CHECK(!crash_camera_frame(eye,player,-1,&b));
    CHECK(memcmp(&b,&sentinel,sizeof b)==0);
    player[1]=20;
    CHECK(!crash_camera_frame(eye,player,-1,NULL));
    return 1;
}

static void straight_path(CrashRoadSample *path, size_t count, float spacing) {
    for (size_t i=0;i<count;i++) {
        float x=(float)i*spacing;
        path[i]=(CrashRoadSample){
            .road={.x=x, .length=spacing, .left_width=6, .right_width=6, .dir_x=1},
            .station=x
        };
    }
}

static int pick_tests(void) {
    CrashRoadSample path[8];
    CrashCameraShot shot;
    const float player[3]={0,0,0}, left[3]={1,-1,0}, right[3]={1,1,0}, tie[3]={1,0,0};

    /* The shortest inclusive range can end exactly at 75 metres. */
    straight_path(path,5,18.75f);
    CHECK(crash_camera_pick(path,5,player,left,&shot));
    CHECK(shot.first==0 && shot.last==4 && shot.chosen==4 && shot.side==-1);
    CHECK(shot.eye[0]==75 && shot.eye[1]==4 && shot.eye[2]==1);
    path[4].station=74.99f;
    CHECK(!crash_camera_pick(path,5,player,left,&shot));
    straight_path(path,4,25);
    CHECK(!crash_camera_pick(path,4,player,left,&shot));

    /* Nearest is just behind. Six samples remain up to the first
     * qualifying endpoint. Both the endpoint and a later sample exist. */
    const float past[3]={0.1f,0,0};
    straight_path(path,8,15);
    CHECK(crash_camera_pick(path,8,past,left,&shot));
    CHECK(shot.first==1 && shot.last==6 && shot.chosen==4 && shot.eye[0]==60);
    CHECK(crash_camera_pick(path,8,player,tie,&shot));
    CHECK(shot.first==0 && shot.last==5 && shot.chosen==3 && shot.side==1);
    CHECK(shot.eye[1]==-4);

    /* A nearer XY point belongs to a different deck. */
    path[0].road.z=25;
    CHECK(crash_camera_pick(path,8,player,tie,&shot));
    CHECK(shot.first==1 && shot.last==6 && shot.chosen==4);

    /* The preferred eye misses the final intervening width. When both
     * sides miss, the game still changes sides only once. */
    straight_path(path,5,18.75f);
    path[3].road.right_width=2;
    CHECK(crash_camera_pick(path,5,player,right,&shot));
    CHECK(shot.side==-1 && shot.eye[1]==4);
    path[3].road.left_width=2;
    CHECK(crash_camera_pick(path,5,player,left,&shot));
    CHECK(shot.side==1 && shot.eye[1]==-4);
    path[3].road.left_width=3;
    CHECK(crash_camera_pick(path,5,player,left,&shot));
    CHECK(shot.side==-1); /* Endpoint of the width counts as a crossing. */

    /* Both early samples are ahead. A one metre rise changes which is
     * nearest under the linear score, but not under a squared XY score. */
    straight_path(path,8,15);
    path[0].road.x=2;
    path[1].road.x=5;
    CHECK(crash_camera_pick(path,8,player,left,&shot));
    CHECK(shot.first==0);
    path[0].road.z=1; /* 2 + 10 exceeds the next sample's 5. */
    CHECK(crash_camera_pick(path,8,player,left,&shot));
    CHECK(shot.first==1 && shot.last==6 && shot.chosen==4);

    path[0].road.z=22; /* Height cannot cause the next samples to be skipped. */
    CHECK(crash_camera_pick(path,8,player,left,&shot));
    CHECK(shot.first==1);

    /* From 220 m the scan advances three entries. Both skipped samples
     * would otherwise be nearer than the next one visited. */
    straight_path(path,8,18.75f);
    path[0].road.x=220;
    path[1].road.x=1;
    path[2].road.x=2;
    path[3].road.x=5;
    CHECK(crash_camera_pick(path,8,player,left,&shot));
    CHECK(shot.first==3 && shot.last==7 && shot.chosen==7);
    path[1].road.z=NAN; /* Even a skipped sample must be validated. */
    CHECK(!crash_camera_pick(path,8,player,left,&shot));

    straight_path(path,5,18.75f);
    CrashCameraShot sentinel;
    memset(&shot,0x5a,sizeof shot);
    memcpy(&sentinel,&shot,sizeof shot);
    CHECK(!crash_camera_pick(NULL,5,player,left,&shot));
    CHECK(!crash_camera_pick(path,0,player,left,&shot));
    CHECK(!crash_camera_pick(path,41,player,left,&shot));
    CHECK(!crash_camera_pick(path,5,NULL,left,&shot));
    CHECK(!crash_camera_pick(path,5,player,NULL,&shot));
    CHECK(!crash_camera_pick(path,5,player,left,NULL));
    path[0].road.dir_x=0;
    CHECK(!crash_camera_pick(path,5,player,left,&shot));
    path[0].road.dir_x=1;
    path[1].station=0;
    CHECK(!crash_camera_pick(path,5,player,left,&shot));
    path[1].station=NAN;
    CHECK(!crash_camera_pick(path,5,player,left,&shot));
    CHECK(memcmp(&shot,&sentinel,sizeof shot)==0);
    return 1;
}

static int retain_tests(void) {
    CrashRoadSample path[2]={
        {.road={.length=20,.left_width=2,.right_width=4,.dir_x=1},
         .along=8,.station=100,.step={31,0,1}},
        {.road={.x=1000,.length=20,.left_width=2,.right_width=4,.dir_x=1},
         .along=0,.station=200,.step={31,1,1}}
    };
    size_t first=99;
    float player[3]={108,0,0};
    CHECK(crash_camera_retain(path,2,player,1,&first));
    CHECK(first==0); /* Station 200 equals the upper endpoint. */
    player[0]=108.01f;
    CHECK(!crash_camera_retain(path,2,player,1,&first));
    CHECK(first==0);
    player[0]=-42;
    CHECK(crash_camera_retain(path,2,player,1,&first));
    CHECK(first==0); /* Station 50 equals the lower endpoint. */
    player[0]=-42.01f;
    CHECK(!crash_camera_retain(path,2,player,1,&first));

    path[0].along=0; path[0].station=100;
    player[0]=0; player[1]=-5;
    CHECK(crash_camera_retain(path,1,player,1,&first)); /* right edge + half width */
    player[1]=-5.01f;
    CHECK(!crash_camera_retain(path,1,player,1,&first));
    player[1]=3;
    CHECK(crash_camera_retain(path,1,player,1,&first)); /* left edge + half width */
    player[1]=3.01f;
    CHECK(!crash_camera_retain(path,1,player,1,&first));

    /* Direction chooses line[0] or line[1]. The extra offset then changes
     * the ranked sample independently, while width checks still use raw XY. */
    path[0].station=100; path[1].station=110;
    path[0].road.x=path[1].road.x=0;
    path[0].road.line[0]=0; path[0].road.line[1]=-96;
    path[1].road.line[0]=path[1].road.line[1]=0;
    path[0].step.direction=1; path[0].adjustment=0;
    path[1].step.direction=1; path[1].adjustment=2;
    player[0]=player[1]=0;
    CHECK(crash_camera_retain(path,2,player,1,&first) && first==0);
    path[0].step.direction=0;
    CHECK(crash_camera_retain(path,2,player,1,&first) && first==1);
    player[1]=2;
    CHECK(crash_camera_retain(path,2,player,1,&first) && first==0);
    player[1]=0;
    path[0].step.direction=1; path[0].adjustment=3;
    CHECK(crash_camera_retain(path,2,player,1,&first) && first==1);

    size_t sentinel=77;
    CHECK(!crash_camera_retain(NULL,1,player,1,&sentinel));
    CHECK(!crash_camera_retain(path,0,player,1,&sentinel));
    CHECK(!crash_camera_retain(path,2,player,-1,&sentinel));
    CHECK(!crash_camera_retain(path,2,NULL,1,&sentinel));
    CHECK(!crash_camera_retain(path,2,player,1,NULL));
    CHECK(sentinel==77);
    CHECK(!crash_camera_retain(path,2,player,NAN,&sentinel));
    path[1].step.direction=2;
    CHECK(!crash_camera_retain(path,2,player,1,&sentinel));
    path[1].step.direction=1;
    path[1].station=path[0].station;
    CHECK(!crash_camera_retain(path,2,player,1,&sentinel));
    path[1].station=110;
    path[0].adjustment=NAN;
    CHECK(!crash_camera_retain(path,2,player,1,&sentinel));
    CHECK(sentinel==77);
    return 1;
}

static int curve_tests(void) {
    RoadSegment roads[4];
    for (int i=0;i<4;i++) {
        roads[i]=(RoadSegment){.x=24.0f*i, .length=24, .dir_x=1,
            .left_width=8, .right_width=4, .connection={UINT16_MAX,UINT16_MAX}};
    }
    RoadSector sector={.id=31, .segment_count=4};
    GpsRetailNetwork n={.roads={&sector,roads,1,4}};
    CrashRoadSample path[CRASH_ROAD_CAP];
    GpsRetailStep start={31,1,1};
    /* A 24 m span with a transverse starting derivative of 18 m.
     * The next span takes its direction from the sample at 16 m. */
    roads[0].dir_x=0; roads[0].dir_y=1;
    CHECK(crash_camera_road(&n,start,0,0,path)==7);
    CHECK(path[0].adjustment==0 && path[3].adjustment==0 && path[6].adjustment==0);
    CHECK(close_to(path[1].adjustment,8.0f/3,0.00001f));
    CHECK(close_to(path[2].adjustment,4.0f/3,0.00001f));
    CHECK(close_to(path[4].adjustment,-8.0f/(3*sqrtf(37)),0.00001f));
    CHECK(crash_camera_road(&n,start,8,0,path)==6);
    CHECK(path[0].adjustment==0 && path[1].adjustment==0 && path[3].adjustment==0);

    /* In reverse the opposite direction comes from this origin. */
    roads[3].dir_x=0; roads[3].dir_y=1;
    CHECK(crash_camera_road(&n,(GpsRetailStep){31,3,0},0,0,path)==7);
    CHECK(close_to(path[1].adjustment,8.0f/3,0.00001f));
    CHECK(close_to(path[2].adjustment,4.0f/3,0.00001f));

    /* Both endpoint derivatives are horizontal. Interpolate between
     * offsets +2 and -2 m, preserving the original line at the endpoints. */
    roads[0].dir_x=1; roads[0].dir_y=0;
    roads[1].line[0]=32;
    roads[2].line[0]=roads[3].line[0]=-32;
    roads[3].dir_x=1; roads[3].dir_y=0;
    CHECK(crash_camera_road(&n,start,0,0,path)==7);
    CHECK(close_to(path[1].adjustment,-28.0f/27,0.00001f));
    CHECK(close_to(path[2].adjustment,-80.0f/27,0.00001f));
    CHECK(path[0].adjustment==0 && path[3].adjustment==0);
    return 1;
}

static int road_tests(void) {
    RoadSegment roads[6];
    for (int i=0;i<6;i++) {
        roads[i]=(RoadSegment){.x=20.0f*i, .length=20, .dir_x=1,
            .left_width=7, .right_width=5, .connection={UINT16_MAX,UINT16_MAX}};
    }
    RoadSector sectors[2]={
        {.id=31, .segment_count=3},
        {.id=12, .first_segment=3, .segment_count=3}
    };
    GpsRetailConnection join={.index={0,1}, .sector={12,31}, .flags=7, .raw_flags=2};
    GpsRetailNetwork n={.roads={sectors,roads,2,6}, .connections=&join, .connection_count=1};
    GpsRetailStep start={31,0,1};
    CrashRoadSample path[CRASH_ROAD_CAP];
    CHECK(crash_camera_road(&n,start,0,0,path)==5);
    CHECK(path[1].station==8 && path[2].station==20 && path[4].station==40);
    CHECK(crash_camera_road(&n,start,8,0,path)==4 && path[0].along==8 && path[0].station==0);
    CHECK(path[1].road.x==20 && path[1].station==12);
    CHECK(!crash_camera_road(&n,start,16,0,path));
    CHECK(!crash_camera_road(&n,start,1,0,path));
    CHECK(!crash_camera_road(&n,start,NAN,0,path));
    CHECK(!crash_camera_road(&n,(GpsRetailStep){0,0,1},0,0,path));
    CHECK(!crash_camera_road(&n,(GpsRetailStep){31,3,1},0,0,path));

    /* A mandatory link in the second slot skips a junction marker
     * behind, at or just in front of this road's origin. */
    roads[1].connection[1]=0;
    for (int dx=-1;dx<=2;dx++) {
        roads[3].x=roads[1].x+dx;
        roads[4].x=42;
        roads[5].x=64;
        CHECK(crash_camera_road(&n,start,0,0,path)==7);
        CHECK(path[3].station==28 && path[4].station==42 && path[4].road.x==42);
        CHECK(path[6].station==64 && path[6].along==0);
    }
    /* A three metre projection already counts. GPS's remapped type
     * must not change the result of the event walker. */
    roads[3].x=23;
    join.raw_flags=8;
    CHECK(crash_camera_road(&n,start,0,0,path)==8);
    CHECK(path[3].station==23 && path[3].road.x==23);
    join.raw_flags=0;
    CHECK(crash_camera_road(&n,start,0,0,path)==8 && path[3].step.sector==12);
    join.raw_flags=1;
    CHECK(crash_camera_road(&n,start,0,0,path)==5 && path[4].step.sector==31);
    join.raw_flags=4;
    CHECK(crash_camera_road(&n,start,0,0,path)==5 && path[4].step.sector==31);
    join.raw_flags=1u<<18;
    CHECK(crash_camera_road(&n,start,0,0,path)==5 && path[4].step.sector==31);
    join.raw_flags=2u | (1u<<18);
    CHECK(crash_camera_road(&n,start,0,0,path)==5 && path[4].road.x==40);
    join.raw_flags=3;
    CHECK(crash_camera_road(&n,start,0,0,path)==3);
    join.raw_flags=2; join.index[0]=-1;
    CHECK(crash_camera_road(&n,start,0,0,path)==3);
    join.index[0]=0; join.sector[0]=31;
    CHECK(crash_camera_road(&n,start,0,0,path)==3);

    /* A direction flip uses the previous point's tangent and grade
     * and this point's opposite crossfall and widths. */
    join.raw_flags=2u | (1u<<23); join.sector[0]=12; join.index[0]=2;
    roads[3].x=80; roads[4].x=60; roads[5].x=40;
    roads[3].dir_x=roads[4].dir_x=-1;
    roads[4].slope_longitudinal=8;
    roads[5].slope_lateral=-4;
    CHECK(crash_camera_road(&n,start,0,0,path)==9);
    CHECK(path[4].road.x==40 && path[4].road.dir_x==1);
    CHECK(path[4].road.left_width==5 && path[4].road.right_width==7);
    CHECK(path[4].road.slope_lateral==4 && path[4].road.slope_longitudinal==-8);
    CHECK(path[5].along==8 && path[5].station==48 && path[8].station==80);
    roads[4].slope_longitudinal=INT8_MIN;
    CHECK(crash_camera_road(&n,start,0,0,path)==3);

    join.raw_flags=2u | (1u<<26); join.index[0]=0;
    roads[3].x=32; roads[3].y=16;
    CHECK(crash_camera_road(&n,start,0,0,path)>=5);
    CHECK(path[4].station==40 && path[4].road.x==32); /* 12, 16, 20 triangle */
    roads[1].connection[1]=UINT16_MAX;
    roads[1].x=800;
    CHECK(crash_camera_road(&n,start,0,0,path)==CRASH_ROAD_CAP);
    CHECK(path[CRASH_ROAD_CAP-1].station==8*(CRASH_ROAD_CAP-1));

    RoadSegment long_road[16];
    for (int i=0;i<16;i++)
        long_road[i]=(RoadSegment){.x=12.5f*i,.dir_x=1,.connection={UINT16_MAX,UINT16_MAX}};
    RoadSector straight={.id=31,.segment_count=16};
    GpsRetailNetwork run={.roads={&straight,long_road,1,16}};
    CHECK(crash_camera_road(&run,start,0,0,path)==12);
    CHECK(path[11].station==137.5f);
    CHECK(crash_camera_road(&run,start,0,75,path)==14);
    CHECK(path[13].station==162.5f);
    CHECK(!crash_camera_road(&run,start,0,NAN,path));
    CHECK(!crash_camera_road(&run,start,0,-1,path));
    return 1;
}

static int tracker_tests(void) {
    RoadSegment roads[25];
    for (int i=0;i<25;i++)
        roads[i]=(RoadSegment){.x=16*i,.dir_x=1,.length=16,.left_width=6,.right_width=6,
                               .connection={UINT16_MAX,UINT16_MAX},.flags=1u<<27,.race_distance=16*i};
    RoadSector straight={.id=31,.segment_count=25,.flags=0x40,.has_lanes=1,
                         .min_x=0,.max_x=384,.min_y=-6,.max_y=6};
    GpsRetailNetwork n={.roads={&straight,roads,1,25}};
    CrashRoadTracker t={0};
    CrashRoadMotion m={{320,0,0},{-10,0,0},10,320,0,0};
    const float west[2]={-1,0}, east[2]={1,0};
    CHECK(crash_camera_track(&n,&t,&m,10,west,1,0)==CRASH_TRACK_NEW);
    CHECK(t.count==17 && t.path[0].step.sector==31 && t.path[0].step.segment==20);
    CHECK(!t.path[0].step.direction && t.path[16].station==128);

    /* A checkpoint truncates both signs towards zero. The front of the
     * existing line survives the tail refit even on the next update. */
    t.path[1].adjustment=-.021f;
    t.path[3].adjustment=.021f;
    CHECK(crash_camera_track(&n,&t,&m,10,west,1,1)==CRASH_TRACK_KEPT);
    CHECK(t.path[1].adjustment==-.015625f && t.path[3].adjustment==.015625f);
    m.player[0]=m.race_distance=313;
    CHECK(crash_camera_track(&n,&t,&m,10,west,1,0)==CRASH_TRACK_KEPT);
    CHECK(t.count==18 && t.path[0].along==8 && t.path[0].station==0);
    CHECK(t.path[0].adjustment==-.015625f && t.path[17].station==136);
    m.velocity[0]=-80;
    CHECK(crash_camera_track(&n,&t,&m,80,west,1,0)==CRASH_TRACK_KEPT);
    CHECK(t.count==22 && t.path[21].station==168);
    m.velocity[0]=-10;
    CHECK(crash_camera_track(&n,&t,&m,10,west,1,0)==CRASH_TRACK_KEPT);
    CHECK(t.count==22 && t.path[21].station==168);

    /* Reversing travel rebuilds the line. This end is a dead end. */
    m.velocity[0]=20;
    CHECK(crash_camera_track(&n,&t,&m,20,east,1,0)==CRASH_TRACK_NEW);
    CHECK(t.path[0].step.direction==1 && t.path[0].step.segment==20);
    CHECK(t.count==9 && t.path[8].step.segment==24);
    CHECK(crash_camera_track(&n,&t,&m,20,east,1,0)==CRASH_TRACK_KEPT && t.count==9);
    m.player[1]=7;
    CHECK(crash_camera_track(&n,&t,&m,20,east,1,0)==CRASH_TRACK_KEPT);
    m.player[1]=7.1f;
    CHECK(crash_camera_track(&n,&t,&m,20,east,1,0)==CRASH_TRACK_NEW);
    CHECK(!crash_camera_track(NULL,&t,&m,20,east,1,0) && !t.count);
    CHECK(!crash_camera_track(&n,NULL,&m,20,east,1,0));
    CHECK(!crash_camera_track(&n,&t,NULL,20,east,1,0) && !t.count);
    CHECK(!crash_camera_track(&n,&t,&m,20,NULL,1,0) && !t.count);
    CHECK(!crash_camera_track(&n,&t,&m,-1,east,1,0) && !t.count);
    CHECK(!crash_camera_track(&n,&t,&m,20,east,NAN,0) && !t.count);
    t.count=CRASH_ROAD_CAP+1;
    CHECK(!crash_camera_track(&n,&t,&m,20,east,1,1) && !t.count);
    m.velocity[0]=NAN;
    CHECK(!crash_camera_track(&n,&t,&m,20,east,1,0) && !t.count);
    return 1;
}

static int signpost_tests(void) {
    RoadSegment roads[]={
        {.y=10,.dir_y=1,.length=20,.left_width=6,.right_width=6},
        {.x=4,.dir_x=1,.length=19,.left_width=6,.right_width=7},
        {.x=24,.dir_x=1,.length=20,.left_width=3,.right_width=4,
         .flags=1u<<27,.race_distance=990}
    };
    RoadSector sectors[]={{.id=11,.segment_count=1},
                          {.id=7,.first_segment=1,.segment_count=2}};
    GpsRetailConnection sign={.choice_sector={11,7},.choice_index={0,1},
                              .race_distance=990};
    GpsRetailNetwork n={.roads={sectors,roads,2,3},.connections=&sign,.connection_count=1};
    CrashRoadMotion m={.velocity={5,0,0},.forward_mps=5,.race_distance=10,.loop_length=1000};
    GpsRetailStep current={11,0,1},out={0};
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_CHANGE);
    CHECK(out.sector==7 && out.segment==1 && out.direction==1);
    CHECK(crash_camera_signpost(&n,out,&m,&out)==CRASH_ROAD_KEEP);

    /* A sign can clear the existing approach even if no road can be
     * retained. The rear limit uses the preceding road's length. */
    m.player[0]=-0.01f;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_RELOCATE);
    CHECK(out.sector==7 && out.segment==1 && out.direction==1);
    m.player[0]=0;
    current.direction=0;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_CHANGE);
    CHECK(out.direction==0);
    current.direction=1;
    roads[2].flags=0;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_RELOCATE);
    roads[2].flags=1u<<27;
    roads[2].race_distance=110;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_RELOCATE);
    roads[2].race_distance=109.99f;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_CHANGE);
    m.player[1]=6;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    m.player[1]=0;
    m.player[2]=5;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_CHANGE);
    m.player[2]=5.01f;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    m.player[2]=0;
    roads[2].y=-8.01f;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_RELOCATE);
    roads[2].y=-8;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_CHANGE);
    roads[2].y=0;
    m.velocity[1]=5;  /* Equal alignment favours the first choice. */
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    m.velocity[1]=0;
    m.forward_mps=1;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    m.forward_mps=5;
    m.loop_length=0;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    m.reverse=1;
    sign.race_distance=310;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    sign.race_distance=309.9f;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_CHANGE);
    sign.race_distance=10;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    sign.race_distance=20;
    sign.choice_index[0]=-1;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    sign.choice_index[0]=0;
    roads[0].y=0;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    roads[0].y=10;
    m.player[0]=NAN;
    CHECK(crash_camera_signpost(&n,current,&m,&out)==CRASH_ROAD_KEEP);
    m.player[0]=0;
    CHECK(crash_camera_signpost(&n,current,NULL,&out)==CRASH_ROAD_KEEP);
    CHECK(crash_camera_signpost(&n,current,&m,NULL)==CRASH_ROAD_KEEP);
    CHECK(crash_camera_signpost(NULL,current,&m,&out)==CRASH_ROAD_KEEP);
    return 1;
}

static int direction_tests(void) {
    RoadSector sector={.id=7,.segment_count=2};
    RoadSegment roads[2]={{.dir_x=1},{.dir_y=1}};
    GpsRetailNetwork n={.roads={&sector,roads,1,2}};
    GpsRetailStep at={7,0,1};
    CrashRoadMotion m={.velocity={-5,0,10}};
    const float east[2]={1,0}, west[2]={-1,0};
    CHECK(crash_camera_direction(&n,at,&m,4.47f,east)==1);
    CHECK(crash_camera_direction(&n,at,&m,4.48f,east)==0);
    CHECK(crash_camera_direction(&n,at,&m,0,west)==0);
    /* At low speed use the body's XY components without normalizing away grade. */
    CHECK(crash_camera_direction(&n,at,&m,0,(float[]){-.707f,.5f})==1);
    CHECK(crash_camera_direction(&n,at,&m,0,(float[]){-.708f,.5f})==0);
    at=(GpsRetailStep){7,1,0}; /* Reverse uses the previous road's tangent. */
    CHECK(crash_camera_direction(&n,at,&m,0,east)==1);
    CHECK(crash_camera_direction(&n,at,&m,6,east)==0);
    m.velocity[0]=0;
    CHECK(crash_camera_direction(&n,at,&m,6,west)==1);
    CHECK(crash_camera_direction(&n,at,&m,NAN,east)==-1);
    CHECK(crash_camera_direction(&n,at,&m,0,NULL)==-1);
    at.direction=2;
    CHECK(crash_camera_direction(&n,at,&m,0,east)==-1);
    return 1;
}

static int locate_tests(void) {
    RoadSector sectors[2]={
        {.id=12,.flags=0x40,.has_lanes=1,.min_x=-300,.min_y=-20,.max_x=300,.max_y=20,.segment_count=1},
        {.id=7,.flags=0x40,.has_lanes=1,.min_x=-300,.min_y=-20,.max_x=300,.max_y=20,.first_segment=4,.segment_count=1}
    };
    RoadSegment point={.x=-10,.length=200,.left_width=20,.right_width=20,
                       .dir_x=1,.flags=1u<<27,.race_distance=500};
    RoadSegment roads[5]={point,point,point,point,point};
    GpsRetailNetwork n={.roads={sectors,roads,2,5}};
    CrashRoadMotion m={.race_distance=500};
    GpsRetailStep out={0};

    /* The earlier ID wins a tie even when it comes later in the file. */
    CHECK(crash_camera_locate(&n,-1,1,&m,&out));
    CHECK(out.sector==7 && out.segment==0 && out.direction==1);
    roads[0].x=-1;
    CHECK(crash_camera_locate(&n,-1,0,&m,&out) && out.sector==12 && !out.direction);
    sectors[0].type=1;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==7);
    sectors[0].type=0; sectors[0].flags=0;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==7);
    sectors[0].flags=0x40; roads[0].flags=0;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==7);
    roads[0].flags=1u<<27;

    /* The nearest nominee fails on the exact width, length and height
     * boundaries. The runner-up in its sector must not replace it. */
    roads[1].x=-2; sectors[0].segment_count=2;
    roads[0].right_width=5; m.player[1]=-5;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==7);
    m.player[1]=0; roads[0].length=1;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==7);
    roads[0].length=10; roads[0].z=4; roads[1].x=-6;
    CHECK(crash_camera_locate(&n,-1,0,&m,&out) && out.sector==7);
    roads[0].z=3.99f;
    CHECK(crash_camera_locate(&n,-1,0,&m,&out) && out.sector==12);

    /* A distant inactive point skips two closer ones in both searches. */
    sectors[0].segment_count=4;
    roads[0]=point; roads[0].x=-220; roads[0].flags=0;
    roads[1].x=-1; roads[2].x=-2; roads[3].x=-5;
    CHECK(crash_camera_locate(&n,12,1,&m,&out) && out.sector==12 && out.segment==3);
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==12 && out.segment==3);

    /* At score 100 the closer lane-less sector wins the relaxed search.
     * At 99 the strict search succeeds and takes priority. */
    sectors[0].segment_count=1; sectors[1].has_lanes=0;
    roads[0]=point; roads[0].x=-100;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==7);
    roads[0].x=-99;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==12);

    /* The local probe keeps the previous road through the full 5 m margin. */
    sectors[1].has_lanes=1; roads[0].x=-15; roads[0].length=10;
    CHECK(crash_camera_locate(&n,12,1,&m,&out) && out.sector==12);
    roads[0].x=-15.01f;
    CHECK(crash_camera_locate(&n,12,1,&m,&out) && out.sector==7);

    /* Isolate the relaxed cap with a valid directory and use a station
     * difference large enough to dominate the spatial distance. */
    n.roads.sector_count=1; sectors[0].has_lanes=0;
    roads[0].race_distance=500+50+999998;
    CHECK(crash_camera_locate(&n,-1,1,&m,&out) && out.sector==12);
    roads[0].race_distance+=1;
    out=(GpsRetailStep){99,99,1};
    CHECK(!crash_camera_locate(&n,-1,1,&m,&out));
    roads[0]=point; sectors[0].segment_count=6;
    CHECK(!crash_camera_locate(&n,-1,1,&m,&out));
    sectors[0].segment_count=1; n.roads.sector_count=2; sectors[1].id=12;
    CHECK(!crash_camera_locate(&n,-1,1,&m,&out));
    sectors[1].id=7;
    CHECK(!crash_camera_locate(&n,-2,1,&m,&out));
    CHECK(!crash_camera_locate(&n,-1,2,&m,&out));
    CHECK(out.sector==99 && out.segment==99 && out.direction==1);
    return 1;
}

static int observed_signposts(const GpsRetailNetwork *network) {
    CHECK(network->connection_count==444);
    const GpsRetailConnection *sign=&network->connections[398];
    CHECK(close_to(sign->race_distance,2675.5669f,0.001f));
    CHECK(sign->choice_sector[0]==660 && sign->choice_index[0]==3);
    CHECK(sign->choice_sector[1]==661 && sign->choice_index[1]==2);
    /* Consecutive inputs at the start of five real road changes.
     * The road before the active point is 19.9375 m long. */
    const CrashRoadMotion approach[][2]={
        {{{-135.017f,89.070f,1.069f},{23,2.119f,0},23.095f,2819.0791f,3001.135f,0},
         {{-134.531f,89.115f,1.066f},{23.057f,2.124f,0},23.152f,2818.6008f,3001.135f,0}},
        {{{-134.175f,88.244f,1.114f},{6.734f,0.752f,0},6.777f,2818.4673f,3001.135f,0},
         {{-134.055f,88.258f,1.112f},{6.681f,0.747f,0},6.723f,2818.3499f,3001.135f,0}},
        {{{-134.217f,88.327f,1.119f},{3.209f,0.379f,0},3.232f,2818.4888f,3001.135f,0},
         {{-134.150f,88.335f,1.118f},{3.16f,0.374f,0},3.182f,2818.4224f,3001.135f,0}},
        {{{-135.633f,91.415f,1.240f},{5.137f,1.138f,0},5.262f,2819.1128f,3001.135f,0},
         {{-135.522f,91.440f,1.239f},{5.114f,1.131f,0},5.238f,2818.9988f,3001.135f,0}},
        {{{-132.448f,84.307f,1.101f},{5.754f,-0.141f,0},5.757f,2817.7610f,3001.135f,0},
         {{-132.279f,84.303f,1.097f},{5.674f,-0.142f,0},5.677f,2817.6016f,3001.135f,0}}
    };
    GpsRetailStep current={476,6,1},out={0};
    for (size_t i=0;i<sizeof approach/sizeof approach[0];i++) {
        CHECK(crash_camera_signpost(network,current,&approach[i][0],&out)==CRASH_ROAD_RELOCATE);
        CHECK(crash_camera_locate(network,-1,1,&approach[i][0],&out));
        CHECK(out.sector==476 && out.segment==6 && out.direction==1);
        CHECK(crash_camera_signpost(network,current,&approach[i][1],&out)==CRASH_ROAD_CHANGE);
        CHECK(out.sector==661 && out.segment==1 && out.direction==1);
    }
    /* Backing along the same street did not take the signpost. */
    CrashRoadMotion backing={{-126.072f,86.644f,1.045f},{15.456f,0.063f,0},
                             -15.459f,2811.0303f,3001.135f,0};
    CHECK(crash_camera_signpost(network,current,&backing,&out)==CRASH_ROAD_KEEP);

    /* Reversing past the speed threshold changed both direction and point. */
    CrashRoadMotion fast={{-288.385f,83.609f,8.581f},{4.509f,.026f,.008f},
                          -4.509f,2972.45239f,3001.135f,0};
    GpsRetailStep west={655,4,0};
    CHECK(crash_camera_direction(network,west,&fast,4.50939f,(float[]){-.99993f,-.005648f})==1);
    CHECK(crash_camera_locate(network,655,1,&fast,&out) && out.sector==655 && out.segment==3);

    /* Braking below the threshold brought the direction back to the
     * car's heading. The known sector took priority over a closer road. */
    CrashRoadMotion slow={{-109.660f,84.778f,1.640f},{4.264f,1.074f,.133f},
                          -4.270f,2794.26245f,3001.135f,0};
    GpsRetailStep east={661,1,1};
    CHECK(crash_camera_direction(network,east,&slow,4.39928f,(float[]){-.999986f,-.005042f})==0);
    CHECK(crash_camera_locate(network,661,0,&slow,&out) && out.sector==661 && out.segment==1);
    CHECK(crash_camera_locate(network,-1,0,&slow,&out) && out.sector==476 && out.segment==7);

    /* On the curb the measured lateral offset exceeded the right width.
     * The wider search still recovered the observed origin. */
    CrashRoadMotion curb={{-188.831f,75.217f,5.25f},{16.505f,.163f,-1.393f},
                          16.563f,2873.35474f,3001.135f,0};
    CHECK(crash_camera_locate(network,-1,1,&curb,&out) && out.sector==476 && out.segment==3);
    return 1;
}

/* Circuit 4014 forward, with the approach observed or inferred at the
 * last frame before impact. Use the installed roads for every sample. */
static int observed_cuts(const GpsRetailNetwork *network) {
    CHECK(network->connection_count==444);
    /* Event type 7 and GPS type 4 at the first junction. */
    const GpsRetailConnection *branch=&network->connections[411];
    CHECK(branch->sector[1]==476 && branch->index[1]==6);
    CHECK((branch->raw_flags&15)==7 && (branch->flags&15)==4);

    CrashRoadSample path[CRASH_ROAD_CAP];
    /* Two consecutive observations straddle the right edge plus half
     * the body width while driving towards lower road indices. */
    const RoadSector *tracking_sector=NULL;
    for(size_t i=0;i<network->roads.sector_count;i++)
        if(network->roads.sectors[i].id==475) tracking_sector=&network->roads.sectors[i];
    CHECK(tracking_sector && tracking_sector->segment_count>11);
    size_t tracking_n=crash_camera_road(network,(GpsRetailStep){475,11,0},16,18.3f,path);
    CHECK(tracking_n>0 && path[0].step.sector==475 && path[0].step.segment==11 &&
          path[0].step.direction==0 && path[0].along==16);
    const RoadSegment *previous=&network->roads.segments[tracking_sector->first_segment+10];
    CHECK(path[0].road.dir_x==-previous->dir_x && path[0].road.dir_y==-previous->dir_y);
    path[0].adjustment=3.40625f;
    size_t retained=99;
    const float tracked_in[3]={-512.204773f,16.773712f,12.475733f};
    const float tracked_out[3]={-511.801086f,16.528336f,12.478574f};
    CHECK(crash_camera_retain(path,tracking_n,tracked_in,0.84307674f,&retained));
    CHECK(retained==0);
    CHECK(!crash_camera_retain(path,tracking_n,tracked_out,0.84307674f,&retained));
    CHECK(retained==0);
    /* Reacquiring the same origin changed its two curve offsets. */
    tracking_n=crash_camera_road(network,(GpsRetailStep){475,11,0},0,17.889f,path);
    CHECK(tracking_n==14);
    CHECK(close_to(path[1].adjustment,-0.1816483f,0.0002f));
    CHECK(close_to(path[2].adjustment,2.171989f,0.0002f));
    CHECK(close_to(path[4].adjustment,2.2491708f,0.0002f));

    /* Driving west from the grid skips the short connecting point.
     * The next sector travelled 18.1292 m from the previous origin. */
    size_t n=crash_camera_road(network,(GpsRetailStep){476,2,0},0,0,path);
    CHECK(n==14);
    CHECK(path[0].along==0 && path[1].along==8 && path[2].along==0);
    CHECK(close_to(path[2].station,20.618f,0.001f));
    CHECK(close_to(path[4].station-path[2].station,18.1292f,0.0001f));
    CHECK(close_to(path[6].station,61.305f,0.001f));
    CHECK(close_to(path[8].station,84.404f,0.001f));

    static const struct {
        GpsRetailStep start;
        float along, player[3], velocity[3], eye[3], forward[3];
    } cuts[] = {
        {{476,3,1},16, {-188.8671f,84.052666f,5.1526785f}, {13.206862f,-3.3600159f,-1.1101069f},
            {-132.03314f,92.357498f,1.6250029f}, {-0.97235304f,-0.21284528f,0.096054986f}},
        {{661,1,1},0, {-128.24838f,91.988838f,1.0521864f}, {11.992805f,3.1225343f,0.13324621f},
            {-51.537949f,108.72444f,3.3920901f}, {-0.95959204f,-0.28134188f,0.0054564541f}},
        {{476,3,1},16, {-186.49876f,86.42572f,4.9928713f}, {15.08639f,2.3946376f,-1.3411859f},
            {-114.32735f,95.613838f,1.9525166f}, {-0.97776794f,-0.19517517f,0.076659679f}},
        {{476,5,1},0, {-155.25887f,87.540268f,2.2731647f}, {14.922951f,1.633691f,-0.64567095f},
            {-103.31177f,100.03329f,2.2081914f}, {-0.95279229f,-0.3014383f,0.036358468f}},
        {{661,1,1},0, {-107.18231f,94.589378f,1.5063541f}, {20.614458f,-1.1325654f,0.12251464f},
            {-45.477211f,103.50309f,3.7670894f}, {-0.97721839f,-0.21223445f,-0.00097918487f}},
        {{661,1,1},0, {-105.97448f,95.173576f,1.5827897f}, {20.194605f,-0.17726186f,0.13940334f},
            {-45.477219f,103.5031f,3.7670896f}, {-0.97860622f,-0.20574169f,-0.00048804237f}},
        {{476,3,1},8, {-198.69556f,83.428253f,5.9442363f}, {10.369083f,-1.2622206f,-0.74076378f},
            {-132.03314f,92.357506f,1.6250019f}, {-0.97456235f,-0.20115635f,0.098815553f}}
    };
    float position_error=0, direction_error=0;
    for (size_t i=0;i<sizeof cuts/sizeof cuts[0];i++) {
        n=crash_camera_road(network,cuts[i].start,cuts[i].along,
                            hypotf(cuts[i].velocity[0],cuts[i].velocity[1]),path);
        CrashCameraShot shot;
        CamPose pose;
        CHECK(crash_camera_pick(path,n,cuts[i].player,cuts[i].velocity,&shot));
        CHECK(shot.side==-1);
        CHECK(crash_camera_frame(shot.eye,cuts[i].player,shot.side,&pose));
        for (int j=0;j<3;j++) {
            float forward=pose.look[j]-pose.eye[j];
            CHECK(close_to(shot.eye[j],cuts[i].eye[j],0.00005f));
            CHECK(close_to(forward,cuts[i].forward[j],0.00002f));
            position_error=fmaxf(position_error,fabsf(shot.eye[j]-cuts[i].eye[j]));
            direction_error=fmaxf(direction_error,fabsf(forward-cuts[i].forward[j]));
        }
    }
    printf("Circuit camera: 7 cuts, maximum component errors %.8f m and %.8f forward\n",
           position_error,direction_error);
    return 1;
}

int main(int argc, char **argv) {
    if (!eye_tests() || !frame_tests() || !pick_tests() || !retain_tests() ||
        !curve_tests() || !road_tests() || !tracker_tests() ||
        !signpost_tests() || !direction_tests() || !locate_tests()) return 1;
    if (argc>1) {
        GpsRetailNetwork network={0};
        if (!gps_retail_load(&network,argv[1])) {
            fputs("failed to read the Circuit road network\n",stderr);
            return 1;
        }
        int ok=observed_signposts(&network) && observed_cuts(&network);
        gps_retail_free(&network);
        if (!ok) return 1;
    }
    puts("crash_camera_test: PASS");
    return 0;
}
