#include "replay_camera.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void word(unsigned char *p,unsigned n) {for(int i=0;i<4;i++)p[i]=(unsigned char)(n>>(8*i));}
static void number(unsigned char *p,float x) {unsigned n;memcpy(&n,&x,4);word(p,n);}
static int near(float a,float b) {return fabsf(a-b)<.0001f;}
static void sampler_test(void) {
    ReplayCameraKey keys[2]={0};ReplayCameraTrack t={42,2,2,0,keys};
    for(int i=0;i<2;i++) {keys[i].enabled=2;keys[i].curve.time=i*.5f;
        keys[i].curve.lens[0]=keys[i].curve.lens[1]=35;
        for(int e=0;e<2;e++) {keys[i].curve.eye[e][0]=1;keys[i].curve.eye[e][1]=2;
            keys[i].curve.eye[e][2]=3;keys[i].curve.look[e][0]=4;}}
    keys[0].curve.eye_space=2;keys[0].curve.look_space=0;
    keys[1].curve.eye_space=1;keys[1].curve.look_space=2;
    ReplayCameraTransform car={.pos={10,20,30},.forward={1,0,0},.left={0,1,0},.up={0,0,1}};
    ReplayCameraSampleState state={0};NisFlyoverPose p;
    assert(replay_camera_sample(&t,0,&car,&state,1,&p) && state.cut);
    assert(near(p.eye[0],11) && near(p.eye[1],18) && near(p.eye[2],33) && near(p.look[0],14));
    car.pos[0]=20;assert(replay_camera_sample(&t,.2f,&car,&state,1,&p) && !state.cut);
    assert(near(p.eye[0],11) && near(p.look[0],24));
    assert(replay_camera_sample(&t,.5f,&car,&state,0,&p) && state.cut);
    assert(near(p.eye[0],1) && near(p.look[0],24));
    car.pos[0]=30;assert(replay_camera_sample(&t,.75f,&car,&state,0,&p));assert(near(p.look[0],24));
    keys[1].enabled=0;assert(!replay_camera_sample(&t,.75f,&car,&state,0,&p));
    keys[1]=keys[0];keys[1].curve.time=.5f;keys[1].transition=1;
    memset(&state,0,sizeof state);assert(replay_camera_sample(&t,.2f,&car,&state,0,&p));
    assert(replay_camera_sample(&t,.6f,&car,&state,0,&p) && !state.cut);
    keys[1].curve.eye[0][0]+=1;
    memset(&state,0,sizeof state);assert(replay_camera_sample(&t,.2f,&car,&state,0,&p));
    assert(replay_camera_sample(&t,.6f,&car,&state,0,&p) && state.cut);
}
static void route_test(void) {
    unsigned char b[8+8+128+112+4]={0};word(b,0x34121);word(b+4,sizeof b-8);
    unsigned char *h=b+16;word(h,42u<<16);word(h+44,2u|(2u<<16));word(h+104,2);number(h+48,10);number(h+52,30);
    unsigned char *a=h+128,*c=a+56;number(a+12,10);number(c+4,10);number(c+12,30);
    word(a+20,24u<<16);word(c+20,24u<<16);
    ReplayCameraData d={0};assert(replay_camera_routes_read(&d,b,sizeof b));assert(d.road_count==1);
    float p[3]={2.5f,1,3},v[3]={1,0,0};ReplayCameraRoadHit hit;
    assert(replay_camera_find_route(&d,p,v,&hit));assert(hit.group==0x1002a && near(hit.progress,.25f) && near(hit.remaining,7.5f) && near(hit.distance,1));
    v[0]=-1;assert(replay_camera_find_route(&d,p,v,&hit) && hit.group==0x1002a && hit.reverse && near(hit.remaining,2.5f));
    word(h+44,1);assert(!replay_camera_routes_read(&d,b,sizeof b) && d.road_count==1);
    replay_camera_free(&d);
}
static void fixture_path(char *out,size_t cap,const char *root,const char *suffix) {
    int n=snprintf(out,cap,"%s/%s",root,suffix);assert(n>0 && (size_t)n<cap);
}
static void fixture_write(const char *path,const unsigned char *data,size_t size) {
    FILE *f=fopen(path,"wb");assert(f);
    assert(fwrite(data,1,size,f)==size && !fclose(f));
}
static void mixed_case_test(unsigned char *bytes,size_t size) {
    char root[1024],global[1200],common[1200],tracks[1200],shot[1200],route_dir[1200],route_file[1200];
    const char *tmp=getenv("TMPDIR");if(!tmp || !*tmp)tmp="build/scratch";
    int n=snprintf(root,sizeof root,"%s/replay-case-XXXXXX",tmp);
    assert(n>0 && (size_t)n<sizeof root && mkdtemp(root));
    fixture_path(global,sizeof global,root,"gLoBaL");assert(!mkdir(global,0700));
    fixture_path(common,sizeof common,global,"iNgAmEcOmMoN.BuN");
    fixture_write(common,bytes,size);
    fixture_path(tracks,sizeof tracks,root,"tRaCkS");assert(!mkdir(tracks,0700));
    fixture_path(shot,sizeof shot,tracks,"l4ra.bun");
    word(bytes+16,43);fixture_write(shot,bytes,size);word(bytes+16,42);
    fixture_path(route_dir,sizeof route_dir,tracks,"rOuTeSl4ra");assert(!mkdir(route_dir,0700));
    fixture_path(route_file,sizeof route_file,route_dir,"rOuTeSfReErOaM.bIn");
    unsigned char route[8+8+128+112+4]={0};word(route,0x34121);word(route+4,sizeof route-8);
    unsigned char *h=route+16;word(h,42u<<16);word(h+44,2u|(2u<<16));word(h+104,2);
    number(h+48,10);number(h+52,30);number(h+128+12,10);
    number(h+128+56+4,10);number(h+128+56+12,30);
    word(h+128+20,24u<<16);word(h+128+56+20,24u<<16);
    fixture_write(route_file,route,sizeof route);
    ReplayCameraData d={0};assert(replay_camera_load(&d,root));
    assert(d.count==2 && d.road_count==1);
    assert(d.tracks[0].group==42 && d.tracks[1].group==43);
    replay_camera_free(&d);
    assert(!unlink(route_file) && !rmdir(route_dir) && !unlink(shot) && !rmdir(tracks));
    assert(!unlink(common) && !rmdir(global) && !rmdir(root));
}
int main(int argc,char **argv) {
    sampler_test();route_test();
    unsigned char bytes[8+8+8+32+136]={0};
    word(bytes,0x8003b202u);word(bytes+4,sizeof bytes-8);
    word(bytes+8,0x3b210);word(bytes+12,sizeof bytes-16);
    word(bytes+16,42);word(bytes+20,1);
    number(bytes+24+12,3);bytes[24+16]=1;
    unsigned char *key=bytes+56;key[0]=1;number(key+72,35);number(key+76,35);
    number(key+104,2);number(key+108,2);key[112]=key[113]=12;
    ReplayCameraData d={0};assert(replay_camera_read(&d,bytes,sizeof bytes));
    assert(d.count==1 && d.tracks[0].group==42 && d.tracks[0].duration==3 && d.tracks[0].count==1);
    assert(d.tracks[0].keys[0].curve.focus_distance[0]==2 && d.tracks[0].keys[0].curve.aperture[1]==12);
    ReplayCameraTransform car={.forward={1,0,0},.left={0,1,0},.up={0,0,1}};
    ReplayCameraSampleState sample={0}; NisFlyoverPose pose;
    assert(replay_camera_sample(&d.tracks[0],0,&car,&sample,0,&pose));
    assert(pose.focus.center>2 && pose.focus.extent>0);
    d.tracks[0].keys[0].curve.aperture[0]=d.tracks[0].keys[0].curve.aperture[1]=37;
    assert(replay_camera_sample(&d.tracks[0],0,&car,&sample,0,&pose));
    assert(pose.focus.center==0 && pose.focus.extent==0);
    for(size_t n=1;n<sizeof bytes;n++) {
        ReplayCameraData broken={0};assert(!replay_camera_read(&broken,bytes,n));replay_camera_free(&broken);
    }
    number(key+72,0);assert(!replay_camera_read(&d,bytes,sizeof bytes));assert(d.count==1);
    number(key+72,35);mixed_case_test(bytes,sizeof bytes);
    replay_camera_free(&d);assert(!d.count && !d.tracks);
    for(int a=1;a<argc;a++) {
        if(!strncmp(argv[a],"--root=",7)) {
            assert(replay_camera_load(&d,argv[a]+7));size_t generic=0,road=0;
            for(size_t i=0;i<d.count;i++) {if(d.tracks[i].road)road++;else generic++;}
            assert(generic==60 && road==38 && d.road_count>1000);
            printf("replay camera root: %s: %zu generic, %zu road shots, %zu roads\n",argv[a]+7,generic,road,d.road_count);
            replay_camera_free(&d);continue;
        }
        FILE *f=fopen(argv[a],"rb");assert(f);assert(!fseek(f,0,SEEK_END));long len=ftell(f);assert(len>0);rewind(f);
        unsigned char *data=malloc((size_t)len);assert(data && fread(data,1,(size_t)len,f)==(size_t)len);fclose(f);
        assert(replay_camera_read(&d,data,(size_t)len));free(data);
        assert(d.count==60);size_t speed=0;
        for(size_t i=0;i<d.count;i++) if(d.tracks[i].group==0x3c7eeb0) {speed++;assert(d.tracks[i].duration==3);}
        assert(speed==36);printf("replay camera data: %s: %zu tracks, %zu speed shots\n",argv[a],d.count,speed);replay_camera_free(&d);
    }
    puts("replay-camera-test: parser bounds, 3D route, spaces, cuts, installed data: ok");return 0;
}
