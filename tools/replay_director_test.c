#include "replay_director.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned hash(const char *p){unsigned h=~0u;while(*p)h=h*33u+(unsigned char)*p++;return h;}
static int deny(void *p,const ReplayFrame *f,const NisFlyoverPose *pose){(void)p;(void)f;(void)pose;return 0;}
/* Every category this module names must exist in the player's own file, and a fast car must get one of its shots. */
static void installed(const char *root) {
    ReplayCameraData data={0};
    assert(replay_camera_load(&data,root));
    const char *names[]={"Speed","Corner","NOS","Jump","PowerSlide"};
    for(int i=0;i<5;i++) {
        size_t n=0;for(size_t k=0;k<data.count;k++)n+=!data.tracks[k].road && data.tracks[k].group==hash(names[i]);
        printf("replay-director-test: installed %s shots: %zu\n",names[i],n);assert(n);
    }
    ReplayFrame f={0};f.cars[1].flags=REPLAY_PRESENT;f.cars[1].speed=30.f/REPLAY_HZ;
    for(int w=0;w<4;w++)f.cars[1].fx.wheel[w].flags=1;
    ReplayDirector d;replay_director_reset(&d,0);
    replay_director_tick(&d,&data,&f,0,0,NULL,NULL);
    assert(d.active && !data.tracks[d.shot].road && data.tracks[d.shot].group==hash("Speed"));
    replay_camera_free(&data);
}
int main(void) {
    ReplayCameraKey key={0};key.enabled=2;key.curve.lens[0]=key.curve.lens[1]=35;
    key.curve.eye[0][0]=key.curve.eye[1][0]=-5;
    key.curve.eye[0][2]=key.curve.eye[1][2]=2;
    ReplayCameraTrack tracks[4];
    for(int i=0;i<4;i++)tracks[i]=(ReplayCameraTrack){.group=hash("Speed"),.duration=3,.count=1,.keys=&key};
    ReplayCameraData data={.tracks=tracks,.count=4};
    ReplayFrame f={0};f.cars[1].flags=REPLAY_PRESENT;f.cars[1].speed=20.f/REPLAY_HZ;
    for(int w=0;w<4;w++)f.cars[1].fx.wheel[w].flags=1;
    ReplayDirector d;replay_director_reset(&d,0);
    replay_director_tick(&d,&data,&f,0,0,NULL,NULL);
    assert(d.active && d.shot<4);size_t first=d.shot;
    NisFlyoverPose pose;assert(replay_director_pose(&d,&data,&f,&pose));
    assert(fabsf(pose.eye[0]+5)<.0001f && fabsf(pose.eye[2]-2)<.0001f);
    assert(replay_director_pose(&d,&data,&f,&pose));
    ReplayDirector saved=d;
    for(int i=0;i<20;i++)assert(replay_director_pose(&d,&data,&f,&pose));
    assert(!memcmp(&saved,&d,sizeof d)); /* render-only pause cannot advance choices */
    f.time=2.999;replay_director_tick(&d,&data,&f,0,2.999,NULL,NULL);assert(d.shot==first);
    for(int i=1;i<=12;i++) {
        f.time=i*3.;size_t previous=d.shot;
        size_t recent1=d.recent[1],recent2=d.recent[2];
        replay_director_tick(&d,&data,&f,0,3,NULL,NULL);
        assert(d.active && d.shot!=previous && d.shot!=recent1 && d.shot!=recent2);
    }
    replay_director_reset(&d,0);f.time=0;replay_director_tick(&d,&data,&f,0,0,NULL,NULL);assert(d.shot==first);
    for(int i=1;i<=5;i++) {
        replay_director_cycle(&d);assert(d.selector==i && d.option==i-1);
        assert(!replay_director_pose(&d,&data,&f,&pose));
        int option=d.option;f.time+=4;replay_director_tick(&d,&data,&f,0,4,NULL,NULL);assert(d.option==option);
    }
    replay_director_cycle(&d);assert(!d.selector);replay_director_tick(&d,&data,&f,0,0,NULL,NULL);assert(d.active);
    replay_director_reset(&d,0);f.time=0;replay_director_tick(&d,&data,&f,0,0,deny,NULL);assert(!d.active);
    int option=d.option;f.time=3;replay_director_tick(&d,&data,&f,0,3,deny,NULL);assert(d.option==option);
    replay_director_reset(&d,0);f.time=0;f.cars[1].speed=0;
    replay_director_tick(&d,&data,&f,0,0,NULL,NULL);assert(!d.active && d.initial);
    f.time=.5;f.cars[1].speed=20.f/REPLAY_HZ;
    replay_director_tick(&d,&data,&f,0,.5,NULL,NULL);assert(d.active && !d.initial);
    replay_director_reset(&d,0);d.option=0;replay_director_cycle(&d);assert(d.selector==2 && d.option==1);
    f.cars[1].speed=-1;replay_director_reset(&d,0);replay_director_tick(&d,&data,&f,0,0,NULL,NULL);assert(!d.active);
    if(getenv("DATA"))installed(getenv("DATA"));else puts("replay-director-test: installed shots SKIP (DATA not set)");
    puts("replay-director-test: duration, recent shots, manual/auto, pause, seek, visibility, reverse: ok");
    return 0;
}
