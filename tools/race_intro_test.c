/* Race intro: hold state machine, then (with a game data root) selection, anchors, camera and car paths. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "race_intro.h"
#include "nfsu2.h"

static int fails;
#define CHECK(x) do { if(!(x)) { printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); fails++; } } while(0)
static int near3(const float *a,float x,float y,float z,float tol) {
    return fabsf(a[0]-x)<tol && fabsf(a[1]-y)<tol && fabsf(a[2]-z)<tol;
}
/* Ticks until GO, counting the tick that returns it. */
static int hold(RaceIntro *ri) {
    int n=0,s;
    do { s=race_intro_step(ri); n++; } while(s!=RACE_INTRO_GO && n<2000);
    return n;
}
static void machine(void) {
    static const int bc[4][2]={{260,180},{322,200},{265,180},{311,200}};
    static const int first[4]={520,644,530,622},again[4]={160,244,170,222};
    static RaceIntro ri;
    for(int i=0;i<4;i++) {
        ri.ready=1;ri.b=bc[i][0];ri.c=bc[i][1];
        race_intro_start(&ri,0);
        CHECK(race_intro_cinematic(&ri) && ri.tick==0);
        CHECK(hold(&ri)==first[i]);
        CHECK(!ri.running && race_intro_step(&ri)==RACE_INTRO_DONE);
        race_intro_start(&ri,1);
        CHECK(!race_intro_cinematic(&ri) && hold(&ri)==again[i]);
        race_intro_start(&ri,0);
        for(int t=0;t<50;t++) CHECK(race_intro_step(&ri)==RACE_INTRO_CINEMATIC);
        race_intro_skip(&ri);
        CHECK(!race_intro_cinematic(&ri) && hold(&ri)==again[i]);
        race_intro_start(&ri,0);
        while(race_intro_step(&ri)==RACE_INTRO_CINEMATIC) {}
        int at=ri.tick; race_intro_skip(&ri); CHECK(ri.tick==at && at==2*ri.c);   /* no countdown skip */
    }
    memset(&ri,0,sizeof ri);
    race_intro_start(&ri,0); CHECK(!race_intro_cinematic(&ri) && hold(&ri)==162);
    race_intro_start(&ri,1); CHECK(hold(&ri)==162);
}
static void anchors(const char *root) {
    static const struct { int ev; float x,y,z,yaw; } a[2]={
        {4011,-892.321f,-401.809f,21.527f,212.520f},{4012,464.164f,-406.351f,18.444f,237.876f}};
    char path[1024]; long len=0;
    snprintf(path,sizeof path,"%s/TRACKS/ROUTESL4RA/TrackPosMarkersAll.bin",root);
    unsigned char *d=n2_read_file(path,&len);
    CHECK(d);
    for(int i=0;d && i<2;i++) {
        NisAnchor an={{0,0,0},0};
        CHECK(race_intro_marker(d,(size_t)len,0,a[i].ev,0,&an));
        CHECK(near3(an.pos,a[i].x,a[i].y,a[i].z,0.002f));
        CHECK(fabsf(an.yaw*57.2957795f-a[i].yaw)<0.01f);
        CHECK(race_intro_marker(d,(size_t)len,0,a[i].ev,1,&an));
        CHECK(fabsf(fabsf(an.yaw*57.2957795f-a[i].yaw)-180)<0.01f);
        CHECK(!race_intro_marker(d,(size_t)len,0,1,0,&an));
    }
    free(d);
}
static void scenes(const char *root) {
    static RaceIntro ri;
    static const struct { int ev,type,cars,slot,scene,track,a,b,c; unsigned seed; } s[]={
        {4011,1,4,3,8,0,429,260,180,0},{4011,1,4,4,8,1,429,260,180,0},
        {4013,2,4,1,12,0,450,322,200,0},{4013,2,4,1,13,1,429,265,180,1},
        {4701,3,4,1,20,0,450,311,200,0},{4701,3,2,1,13,1,429,265,180,0}};
    for(unsigned i=0;i<sizeof s/sizeof *s;i++) {
        CHECK(race_intro_load(&ri,root,s[i].ev,s[i].type,s[i].cars,s[i].slot,s[i].seed));
        CHECK(ri.scene==s[i].scene && ri.track==s[i].track);
        CHECK(ri.a==s[i].a && ri.b==s[i].b && ri.c==s[i].c);
        CHECK(ri.npath>=ri.cars && ri.camera.local && ri.camera.ticks==2*ri.c);
    }
    CHECK(!race_intro_load(&ri,root,4174,6,4,1,0) && !ri.ready);
    CHECK(!race_intro_load(&ri,root,4090,7,4,1,0));
    CHECK(!race_intro_load(&ri,"/nonexistent",4011,1,4,3,0));

    CHECK(race_intro_load(&ri,root,4011,1,4,3,0));
    NisAnchor origin={{0,0,0},0}; NisFlyoverPose p;
    nis_scene_camera_sample(&ri.camera,0,&origin,&p);
    CHECK(near3(p.eye,-2.133f,2.668f,1.532f,0.002f) && near3(p.look,1.966f,-6.453f,-0.465f,0.002f));
    CHECK(fabsf(p.fov-0.75917f)<0.0002f);
    nis_scene_camera_sample(&ri.camera,358,&origin,&p);      /* frame 179 */
    CHECK(near3(p.eye,-1.752f,0.794f,1.446f,0.002f) && fabsf(p.fov-0.97886f)<0.0002f);

    float pos[3],yaw;
    race_intro_start(&ri,0);
    CHECK(race_intro_car_pose(&ri,0,pos,&yaw) && fabsf(pos[0]+1.31f)<0.02f && fabsf(pos[1]+16.87f)<0.02f);
    race_intro_skip(&ri);
    CHECK(race_intro_car_pose(&ri,0,pos,&yaw) && fabsf(pos[0]+1.99f)<0.02f && fabsf(pos[1]+2.80f)<0.02f);
    for(int k=0;k<4;k++) {
        static const float x[4]={-1.99f,1.46f,-5.04f,4.86f};
        CHECK(race_intro_car_pose(&ri,k,pos,&yaw) && fabsf(pos[0]-x[k])<0.02f);
        printf("car %d end (%.2f, %.2f) heading %.1f\n",k+1,pos[0],pos[1],yaw*57.2957795f);
    }
    CHECK(!race_intro_car_pose(&ri,6,pos,&yaw));
}
int main(int argc,char **argv) {
    machine();
    if(argc>1 && argv[1][0]) { anchors(argv[1]); scenes(argv[1]); }
    else printf("race_intro_test: no data root, data checks skipped\n");
    printf("race_intro_test: %s\n",fails?"FAIL":"PASS");
    return fails!=0;
}
