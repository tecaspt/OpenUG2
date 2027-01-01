/* Race intro: hold state machine, then (with a game data root) selection, anchors, camera and car paths. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "race_intro.h"
#include "race_intro_motion.h"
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
        CHECK(race_intro_cues_enabled(&ri,0,ri.tick));
        CHECK(!race_intro_cues_enabled(&ri,0,-1));
        CHECK(hold(&ri)==first[i]);
        CHECK(!race_intro_cues_enabled(&ri,0,ri.tick));
        CHECK(!ri.running && race_intro_step(&ri)==RACE_INTRO_DONE);
        ri.a=ri.b+4;
        float travel=0;
        CHECK(race_intro_tail_tick(&ri,ri.tick,20,0,&travel)==ri.tick && travel==0);
        CHECK(race_intro_tail_tick(&ri,ri.tick+1,20,2,&travel)==ri.tick+1 && travel==40);
        CHECK(race_intro_tail_tick(&ri,ri.tick+2,-10,1,&travel)==ri.tick+2 && travel==40);
        CHECK(race_intro_tail_tick(&ri,ri.tick+3,1001,1,&travel)==ri.tick+3 && travel==40);
        CHECK(race_intro_tail_tick(&ri,ri.tick+4,1,1,&travel)==-1 && travel==41);
        travel=0;
        CHECK(race_intro_tail_tick(&ri,2*ri.a,0,1,&travel)==2*ri.a);
        CHECK(race_intro_tail_tick(&ri,2*ri.a+1,0,1,&travel)==-1);
        CHECK(race_intro_tail_tick(&ri,-1,50,1,&travel)==-1 && travel==0);
        race_intro_start(&ri,1);
        CHECK(!race_intro_cinematic(&ri) && hold(&ri)==again[i]);
        race_intro_start(&ri,0);
        for(int t=0;t<50;t++) CHECK(race_intro_step(&ri)==RACE_INTRO_CINEMATIC);
        race_intro_skip(&ri);
        CHECK(!race_intro_cues_enabled(&ri,1,ri.tick));
        CHECK(!race_intro_cinematic(&ri) && hold(&ri)==again[i]);
        race_intro_start(&ri,0);
        while(race_intro_step(&ri)==RACE_INTRO_CINEMATIC) {}
        CHECK(race_intro_cues_enabled(&ri,0,ri.tick));
        int at=ri.tick; race_intro_skip(&ri); CHECK(ri.tick==at && at==2*ri.c);   /* no countdown skip */
    }
    memset(&ri,0,sizeof ri);
    race_intro_start(&ri,0); CHECK(!race_intro_cinematic(&ri) && hold(&ri)==162);
    race_intro_start(&ri,1); CHECK(hold(&ri)==162);
}
static void motion(void) {
    const float tau=6.2831853071795864769f;
    float p[3]={0,0,0},r[4]={1,2,1,1}; RaceIntroMotion m={0};
    race_intro_motion_step(&m,0,p,0,1,r,0,0);
    CHECK(m.valid && m.delta[0]==0);
    p[0]=2; race_intro_motion_step(&m,1,p,0,1,r,0,0);
    CHECK(fabsf(m.delta[0]-2)<0.0001f && fabsf(m.delta[1]-1)<0.0001f);
    CHECK(fabsf(race_intro_motion_sample(&m,0,0.5f)-1)<0.0001f);
    p[0]=1; race_intro_motion_step(&m,2,p,0,1,r,0,0);
    CHECK(fabsf(m.delta[0]+1)<0.0001f);
    p[1]=1; race_intro_motion_step(&m,3,p,0,1,r,0,0);
    CHECK(m.delta[0]==0);
    p[0]+=0.05f; race_intro_motion_step(&m,4,p,0,1,r,0,0);
    CHECK(m.delta[0]==0);
    p[0]=0; race_intro_motion_step(&m,5,p,0,1,r,0,0);
    p[0]=0.1f; race_intro_motion_step(&m,6,p,0,1,r,0,0);
    CHECK(fabsf(m.delta[0]-0.1f)<0.00001f);
    p[0]=10; race_intro_motion_step(&m,6,p,0,1,r,0,1);
    CHECK(m.delta[0]==0);
    p[0]=20; race_intro_motion_step(&m,8,p,0,1,r,0,1);
    CHECK(m.delta[0]==0);
    race_intro_motion_step(&m,9,p,0,1,r,0,1);
    CHECK(fabsf(m.delta[0]-tau)<0.0001f && m.delta[2]==0 && fabsf(m.phase[0])<tau);
    CHECK(fabsf(m.slip[0]+tau)<.0001f && fabsf(m.slip[1]+tau*2)<.0001f && !m.slip[2] && !m.slip[3]);
    race_intro_motion_step(&m,10,p,0,1,r,1,1);
    CHECK(m.delta[0]==0 && fabsf(m.delta[2]-tau)<0.0001f);
    CHECK(!m.slip[0] && !m.slip[1] && fabsf(m.slip[2]+tau)<.0001f && m.slip[2]==m.slip[3]);
    race_intro_motion_step(&m,11,p,0,1,r,0.5f,1);
    CHECK(m.delta[0]==0 && m.delta[2]==0);
    CHECK(!m.slip[0] && !m.slip[2]);
    p[0]++; race_intro_motion_step(&m,12,p,0,1,r,0.5f,1);
    CHECK(fabsf(m.delta[0]-(1+tau))<0.0001f && fabsf(m.delta[2]-(1+tau))<0.0001f);
    CHECK(fabsf(m.slip[0]+tau)<.0001f && m.slip[0]==m.slip[2]);
    p[0]++; race_intro_motion_step(&m,13,p,0,1,r,NAN,1);
    CHECK(fabsf(m.delta[0]-1)<0.0001f);
    p[0]++; race_intro_motion_step(&m,14,p,0,1,r,-1,1);
    CHECK(fabsf(m.delta[0]-1)<0.0001f);
    r[0]=0; r[1]=NAN; p[0]++; race_intro_motion_step(&m,15,p,0,1,r,0,NAN);
    CHECK(m.delta[0]==0 && m.delta[1]==0 && fabsf(m.delta[2]-1)<0.0001f);
    r[0]=1; r[1]=2;
    p[0]++; race_intro_motion_step(&m,16,p,0,1,r,0.2f,1);
    CHECK(fabsf(m.delta[0]-(1+tau))<0.0001f && fabsf(m.delta[2]-(1+tau))<0.0001f);
    p[0]++; race_intro_motion_step(&m,17,p,0,1,r,0.8f,1);
    CHECK(fabsf(m.delta[0]-(1+tau))<0.0001f && fabsf(m.delta[2]-(1+tau))<0.0001f);
    p[0]--; race_intro_motion_step(&m,18,p,0,1,r,0.5f,1);
    CHECK(fabsf(m.delta[0]+1)<0.0001f && fabsf(m.delta[2]+1)<0.0001f);
    race_intro_motion_step(&m,19,p,0,0,r,0,1); CHECK(!m.valid && m.delta[2]==0);
    p[0]=NAN; race_intro_motion_step(&m,20,p,0,1,r,0,1); CHECK(!m.valid);
    p[0]=100; race_intro_motion_step(&m,21,p,0,1,r,0,1); CHECK(m.valid && m.delta[2]==0);
    race_intro_motion_step(&m,22,p,0,.25f,r,1,-1);
    CHECK(m.delta[0]==0 && fabsf(m.delta[3]+tau*.25f)<.0001f && fabsf(m.slip[3]-tau)<.0001f);
    float old=m.phase[0];
    p[0]+=7; race_intro_motion_step(&m,23,p,0,1,r,1,0);
    CHECK(fabsf(m.delta[0]-7)<.0001f && fabsf(m.phase[0])<tau);
    CHECK(!m.slip[0] && !m.slip[2]);
    float mid=race_intro_motion_sample(&m,0,.5f);
    CHECK(fabsf(sinf(mid)-sinf(old+3.5f))<.0001f && fabsf(cosf(mid)-cosf(old+3.5f))<.0001f);
    race_intro_motion_step(&m,24,p,0,.1f,r,0,1);
    old=m.phase[0];CHECK(m.slip[0]!=0);
    race_intro_motion_hold(&m);
    CHECK(!m.valid && !m.delta[0] && !m.slip[0] && race_intro_motion_sample(&m,0,.25f)==old);
    p[0]+=100;race_intro_motion_step(&m,25,p,0,1,r,1,0);
    CHECK(m.delta[0]==0 && m.phase[0]==old);

    /* A render may sample the same segment repeatedly, in any order. */
    RaceIntroMotion roll={0};
    float position[3]={0},radius[4]={2,.1f,0,NAN};
    race_intro_motion_step(&roll,0,position,0,1.f/60,radius,0,0);
    position[0]=1;
    race_intro_motion_step(&roll,1,position,0,1.f/60,radius,0,0);
    CHECK(fabsf(race_intro_motion_sample(&roll,0,1)-.5f)<1e-6f);
    CHECK(fabsf(race_intro_motion_sample(&roll,1,1)-fmodf(10.f,tau))<1e-5f);
    CHECK(!race_intro_motion_sample(&roll,2,1) && !race_intro_motion_sample(&roll,3,1));
    CHECK(!race_intro_motion_sample(&roll,-1,1) && !race_intro_motion_sample(&roll,4,1));
    CHECK(!race_intro_motion_sample(&roll,0,-.1f) && !race_intro_motion_sample(&roll,0,1.1f));
    CHECK(!race_intro_motion_sample(&roll,0,NAN));
    CHECK(fabsf(race_intro_motion_sample(&roll,0,.5f)-.25f)<1e-6f);
    CHECK(fabsf(race_intro_motion_sample(&roll,0,1)-.5f)<1e-6f);
    radius[0]=INFINITY;position[0]=2;
    race_intro_motion_step(&roll,2,position,0,1.f/60,radius,0,0);
    CHECK(!roll.delta[0] && fabsf(roll.phase[0]-.5f)<1e-6f);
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
static int load_fallback(RaceIntro *ri,const char *root,int event,int type,int cars,int slot,unsigned seed) {
    return race_intro_load_players(ri,root,event,type,cars,slot,NULL,0,seed);
}
static unsigned char *find_candidates(unsigned char *d,size_t n) {
    for(size_t at=0;at+8<=n;) {
        uint32_t tag=race_intro_u32(d+at),len=race_intro_u32(d+at+4); at+=8;
        if(len>n-at) return NULL;
        if(tag==0x37070 && len>=0x388) return d+at;
        if(tag&0x80000000u) { unsigned char *p=find_candidates(d+at,len); if(p) return p; }
        at+=len;
    }
    return NULL;
}
static uint32_t hash_name(const char *s) {
    uint32_t h=~0u;
    for(;*s;s++) h=h*33u+(unsigned char)*s;
    return h;
}
static int only_row(unsigned char *table,const char *name,int track) {
    uint32_t n=race_intro_u32(table),hash=hash_name(name);
    if(n>48) return -1;
    for(uint32_t i=0;i<n;i++) {
        unsigned char *r=table+0x1c+12*i;
        if(race_intro_u32(r)==hash && r[4]==track) {
            unsigned char *m=table+0x37c;
            m[0]=0xe8; m[1]=0xfd;
            memset(m+4,0,6); m[4+i/8]=(unsigned char)(1u<<(i%8));
            return (int)i;
        }
    }
    return -1;
}
static void selector_filters(const char *root) {
    char path[1024]; long len=0; static RaceIntro ri;
    snprintf(path,sizeof path,"%s/GLOBAL/InGameCommon.bun",root);
    unsigned char *d=n2_read_file(path,&len),*table=d&&len>0?find_candidates(d,(size_t)len):NULL;
    CHECK(table);
    if(!table) { free(d); return; }
    RaceIntroContext ctx={8,4,1,0,0,0};
    int row=only_row(table,"IntroNis27",0);
    CHECK(row>=32);
    CHECK(race_intro_select_players(&ri,d,(size_t)len,65000,1,4,&ctx,0) && ri.scene==27);
    CHECK(race_intro_reload(&ri,root,ri.scene,ri.track));
    race_intro_start(&ri,1);
    CHECK(ri.scene==27 && ri.track==0 && ri.tick==2*ri.c && !race_intro_cinematic(&ri));
    if(row>=0) {
        unsigned char *flags=table+0x1c+12*row+5, saved=*flags;
        *flags &= (unsigned char)~0x40u;
        CHECK(!race_intro_select_players(&ri,d,(size_t)len,65000,1,4,&ctx,0));
        *flags=saved;
    }
    ctx.slots=1; ctx.primary_slot=1;
    CHECK(!race_intro_select_players(&ri,d,(size_t)len,65000,1,4,&ctx,0));
    ctx.slots=8; ctx.primary_slot=4; ctx.suv_event=1;
    CHECK(!race_intro_select_players(&ri,d,(size_t)len,65000,1,4,&ctx,0));
    CHECK(only_row(table,"IntroNis12",2)>=0);
    CHECK(race_intro_select_players(&ri,d,(size_t)len,65000,2,4,&ctx,0) && ri.scene==12);
    ctx.suv_event=0; ctx.views=2; ctx.slots=3; ctx.primary_slot=1;
    CHECK(race_intro_select_players(&ri,d,(size_t)len,65000,1,4,&ctx,0) && ri.scene==12 && ri.track==2);
    CHECK(only_row(table,"IntroNis15",0)>=0);
    ctx.views=1; ctx.slots=2; ctx.primary_slot=2;
    CHECK(!race_intro_select_players(&ri,d,(size_t)len,65000,2,4,&ctx,0));
    ctx.hydraulics_level=2;
    CHECK(race_intro_select_players(&ri,d,(size_t)len,65000,2,4,&ctx,0) && ri.scene==15);
    ctx.views=2;
    CHECK(!race_intro_select_players(&ri,d,(size_t)len,65000,2,4,&ctx,0));
    free(d);
}
static void scenes(const char *root) {
    static RaceIntro ri;
    static const struct { int ev,type,cars,slot,scene,track,a,b,c; unsigned seed; } s[]={
        {4011,1,4,3,8,0,429,260,180,0},{4011,1,4,4,8,1,429,260,180,0},
        {4013,2,4,1,12,0,450,322,200,0},{4013,2,4,1,13,1,429,265,180,1},
        {4701,3,4,1,20,0,450,311,200,0},{4701,3,2,1,13,1,429,265,180,0}};
    for(unsigned i=0;i<sizeof s/sizeof *s;i++) {
        CHECK(load_fallback(&ri,root,s[i].ev,s[i].type,s[i].cars,s[i].slot,s[i].seed));
        CHECK(ri.scene==s[i].scene && ri.track==s[i].track);
        CHECK(ri.a==s[i].a && ri.b==s[i].b && ri.c==s[i].c);
        CHECK(ri.npath>=ri.cars && ri.camera.local && ri.camera.ticks==2*ri.c);
    }
    CHECK(!load_fallback(&ri,root,4174,6,4,1,0) && !ri.ready);
    CHECK(!load_fallback(&ri,root,4090,7,4,1,0));
    CHECK(!load_fallback(&ri,"/nonexistent",4011,1,4,3,0));

    CHECK(load_fallback(&ri,root,4011,1,4,3,0));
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
static void cue_clock(void) {
    RaceIntro ri={0}; NisEventTrack events; NisSceneCues cues;
    const char *text="EVENT: 1 CAR_HYDRAULIC_EXTEND 2 CAR_WHEEL_FR 1\nEVENT: 2 CAR_AUDIO_PATTERN 2 5 1\n";
    nis_events_parse(&events,text,strlen(text));
    ri.ready=1; ri.c=3; ri.b=5; race_intro_start(&ri,0);
    nis_scene_cues_sample(&events,ri.tick,&cues); CHECK(cues.car[1].extend[1]==0);
    race_intro_step(&ri); nis_scene_cues_sample(&events,ri.tick,&cues); CHECK(cues.car[1].extend[1]==0);
    race_intro_step(&ri); nis_scene_cues_sample(&events,ri.tick,&cues); CHECK(cues.car[1].extend[1]==1 && cues.car[1].pattern==0);
    race_intro_skip(&ri); nis_scene_cues_sample(&events,ri.tick,&cues); CHECK(cues.car[1].pattern==5);
    while(ri.running) race_intro_step(&ri);
    CHECK(race_intro_step(&ri)==RACE_INTRO_DONE);
    nis_scene_cues_sample(NULL,-1,&cues); CHECK(cues.car[1].pattern==0 && cues.car[1].extend[1]==0);
}
int main(int argc,char **argv) {
    machine();
    motion();
    cue_clock();
    if(argc>1 && argv[1][0]) { anchors(argv[1]); scenes(argv[1]); selector_filters(argv[1]); }
    else printf("race_intro_test: no data root, data checks skipped\n");
    printf("race_intro_test: %s\n",fails?"FAIL":"PASS");
    return fails!=0;
}
